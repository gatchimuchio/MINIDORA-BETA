#ifndef MD_SPECIAL_CSV_H
#define MD_SPECIAL_CSV_H

#include <stdbool.h>
#include <stddef.h>

#define MD_CSV_ROW_LIMIT 4097u
#define MD_CSV_COLUMN_LIMIT 128u
#define MD_CSV_CELL_LIMIT 16384u
#define MD_CSV_SOURCE_LIMIT 1048576u
#define MD_JSON_TABLE_SOURCE_LIMIT 256000u
#define MD_JSON_TABLE_NODE_LIMIT 32768u

typedef enum {
    MD_CSV_OK, MD_CSV_INVALID, MD_CSV_NOT_RECTANGULAR,
    MD_CSV_LIMIT, MD_CSV_NO_MEMORY, MD_CSV_COLUMN_NOT_FOUND,
    MD_CSV_DUPLICATE_COLUMN, MD_CSV_DUPLICATE_KEY, MD_CSV_EMPTY_DATA
} MdCsvStatus;

typedef enum {
    MD_CSV_EMPTY, MD_CSV_TEXT, MD_CSV_INTEGER_TEXT,
    MD_CSV_DECIMAL_TEXT, MD_CSV_RATIONAL_TEXT
} MdCsvKind;

typedef struct {
    size_t begin, end, decoded_bytes;
    MdCsvKind kind;
    bool quoted;
    size_t decoded_offset;
} MdCsvCell;

typedef struct {
    const char *source;
    size_t length, begin, end;
    size_t rows, columns, fault;
    MdCsvCell *cells;
    char *decoded;
    size_t decoded_size;
} MdCsvTable;

/* RFC 4180 quoting with CRLF or LF records, UTF-8, an optional initial
   BOM and literal tabs. The table borrows the source until release.
   Release the table before reusing its output parameter. Row 0 is an ordinary row.
   Cell ranges are absolute bytes [begin,end), including outer quotes.
   Kinds describe spellings. A consumer chooses whether a value is numeric
   in its operation and can always recover the exact decoded text. */
MdCsvStatus md_csv_parse(const char *source, size_t length, size_t begin,
                         size_t end, MdCsvTable *out);
/* Read the named JSON string table schema {"columns":[...],"rows":[[...],...]}.
   Row 0 contains decoded column labels. Values are owned by the table and
   their ranges still refer to the original UTF-8 source, including quotes.
   JSON admission uses the common document parser's byte and node limits. */
MdCsvStatus md_json_table_parse(const char *source, size_t length, size_t begin,
                                size_t end, MdCsvTable *out);
/* The wide document APIs share the byte and node budget above. The pair
   requires exactly {"left":table,"right":table}, using distinct outputs.
   On failure outputs own no data and store the same absolute fault offset.
   Each table borrows the original source and owns its decoded cells independently. */
MdCsvStatus md_json_table_parse_wide(const char *source, size_t length, size_t begin,
                                     size_t end, MdCsvTable *out);
MdCsvStatus md_json_table_pair_parse(const char *source, size_t length, size_t begin,
                                     size_t end, MdCsvTable *left, MdCsvTable *right);
const MdCsvCell *md_csv_cell(const MdCsvTable *table, size_t row, size_t column);
/* The destination has room for decoded_bytes + 1 and is separate from the source. */
bool md_csv_decode(const MdCsvTable *table, const MdCsvCell *cell,
                   char *out, size_t cap);
void md_csv_release(MdCsvTable *table);

typedef struct {
    size_t offset, count;
} MdCsvGroup;

typedef struct {
    size_t count, row_count;
    MdCsvGroup *groups;
    size_t *rows;
} MdCsvGroups;

typedef struct {
    size_t left_row, right_row;
} MdCsvPair;

typedef struct {
    size_t count, unmatched_left_count, unmatched_right_count;
    MdCsvPair *pairs;
    size_t *unmatched_left, *unmatched_right;
} MdCsvJoin;

/* These operations use row 0 as a unique header. Keys are exact decoded UTF-8
   bytes, including empty values. Use md_csv_cell on the corresponding input
   table to retrieve the original positions for any returned data row. */
MdCsvStatus md_csv_column(const MdCsvTable *table, const char *name,
                          size_t bytes, size_t *column);
/* Groups and member rows follow first appearance. A header alone has no data. */
MdCsvStatus md_csv_group(const MdCsvTable *table, size_t key_column,
                         MdCsvGroups *out);
void md_csv_groups_release(MdCsvGroups *groups);
/* Keys are unique on both sides. CSV key headers must be nonempty.
   Pairs follow left row order; each unmatched list follows its source order.
   Join and group outputs must be released before reuse. */
MdCsvStatus md_csv_inner_join(const MdCsvTable *left, size_t left_key,
                              const MdCsvTable *right, size_t right_key,
                              MdCsvJoin *out);
void md_csv_join_release(MdCsvJoin *join);

#endif
