#include "special_csv.h"

#include "../common/json.h"

#include <stdlib.h>
#include <string.h>

static size_t digits(const char *s, size_t n, size_t at) {
    while (at < n && s[at] >= '0' && s[at] <= '9') ++at;
    return at;
}

static MdCsvKind number_spelling(const char *s, size_t n) {
    if (!n) return MD_CSV_EMPTY;
    size_t first = s[0] == '+' || s[0] == '-' ? 1u : 0u;
    size_t at = digits(s,n,first);
    bool integral = at > first;
    if (at == n) return integral ? MD_CSV_INTEGER_TEXT : MD_CSV_TEXT;
    if (s[at] == '/' && integral) {
        size_t denominator = at+1;
        if (denominator == n || digits(s,n,denominator) != n) return MD_CSV_TEXT;
        while (denominator < n && s[denominator] == '0') ++denominator;
        return denominator < n ? MD_CSV_RATIONAL_TEXT : MD_CSV_TEXT;
    }
    bool dot = s[at] == '.';
    if (dot) {
        size_t fraction = at+1;
        at = digits(s,n,fraction);
        if (!integral && at == fraction) return MD_CSV_TEXT;
    } else if (!integral) return MD_CSV_TEXT;
    if (at == n) return MD_CSV_DECIMAL_TEXT;
    if (s[at] != 'e' && s[at] != 'E') return MD_CSV_TEXT;
    ++at;
    if (at < n && (s[at] == '+' || s[at] == '-')) ++at;
    return at < n && digits(s,n,at) == n ? MD_CSV_DECIMAL_TEXT : MD_CSV_TEXT;
}

static bool separator(char ch) {
    return ch == ',' || ch == '\r' || ch == '\n';
}

static bool field_byte(const char *s, size_t at, size_t end, bool quoted) {
    unsigned char ch = (unsigned char)s[at];
    if (ch < 0x20u) return ch == '\t' || (quoted && (ch == '\r' || ch == '\n'));
    return ch != 0x7fu && (ch != 0xc2u || at+1 == end ||
                           (unsigned char)s[at+1] >= 0xa0u);
}

static bool scan_cell(const char *s, size_t end, size_t *at, MdCsvCell *cell) {
    size_t first = *at;
    if (*at < end && s[*at] == '"') {
        size_t inner = ++*at, escapes = 0;
        while (*at < end) {
            if (s[*at] == '"') {
                if (*at+1 < end && s[*at+1] == '"') {
                    *at += 2;
                    ++escapes;
                    continue;
                }
                size_t bytes = *at-inner;
                ++*at;
                if (*at < end && !separator(s[*at])) return false;
                *cell = (MdCsvCell){.begin=first,.end=*at,.decoded_bytes=bytes-escapes,
                    .kind=escapes ? MD_CSV_TEXT : number_spelling(s+inner,bytes),.quoted=true};
                return true;
            }
            if (!field_byte(s,*at,end,true)) return false;
            ++*at;
        }
        return false;
    }
    while (*at < end && !separator(s[*at])) {
        if (s[*at] == '"' || !field_byte(s,*at,end,false)) return false;
        ++*at;
    }
    size_t bytes = *at-first;
    *cell = (MdCsvCell){.begin=first,.end=*at,.decoded_bytes=bytes,.kind=number_spelling(s+first,bytes)};
    return true;
}

static MdCsvStatus save_cell(MdCsvTable *table, size_t *capacity, size_t count,
                             MdCsvCell cell) {
    if (count == MD_CSV_CELL_LIMIT) return MD_CSV_LIMIT;
    if (count == *capacity) {
        size_t grown = *capacity ? *capacity*2u : 32u;
        MdCsvCell *cells = realloc(table->cells,grown*sizeof(*cells));
        if (!cells) return MD_CSV_NO_MEMORY;
        table->cells = cells;
        *capacity = grown;
    }
    table->cells[count] = cell;
    return MD_CSV_OK;
}

MdCsvStatus md_csv_parse(const char *source, size_t length, size_t begin,
                         size_t end, MdCsvTable *out) {
    if (!out) return MD_CSV_INVALID;
    *out = (MdCsvTable){.fault=begin};
    if (!source || begin >= end || end > length) return MD_CSV_INVALID;
    if (end-begin > MD_CSV_SOURCE_LIMIT) return MD_CSV_LIMIT;
    if (!md_utf8_valid(source+begin,end-begin)) return MD_CSV_INVALID;
    size_t at = begin;
    if (end-at >= 3 && !memcmp(source+at,"\xef\xbb\xbf",3)) at += 3;
    if (at == end) {
        out->fault = at;
        return MD_CSV_INVALID;
    }
    MdCsvTable table = {.source=source,.length=length,.begin=begin,.end=end};
    size_t count = 0, capacity = 0;
    MdCsvStatus status = MD_CSV_OK;
    while (at < end) {
        size_t columns = 0, row_begin = at;
        if (table.rows == MD_CSV_ROW_LIMIT) {
            status = MD_CSV_LIMIT;
            break;
        }
        for (;;) {
            if (columns == MD_CSV_COLUMN_LIMIT) {
                status = MD_CSV_LIMIT;
                break;
            }
            MdCsvCell cell;
            if (!scan_cell(source,end,&at,&cell)) {
                status = MD_CSV_INVALID;
                break;
            }
            status = save_cell(&table,&capacity,count,cell);
            if (status != MD_CSV_OK) break;
            ++count;
            ++columns;
            if (at == end || source[at] != ',') break;
            ++at;
        }
        if (status != MD_CSV_OK) break;
        if (table.rows && columns != table.columns) {
            at = row_begin;
            status = MD_CSV_NOT_RECTANGULAR;
            break;
        }
        if (at < end && source[at] == '\r') {
            if (at+1 == end || source[at+1] != '\n') {
                status = MD_CSV_INVALID;
                break;
            }
            ++at;
        }
        if (at < end) ++at;
        table.columns = columns;
        ++table.rows;
    }
    if (status == MD_CSV_OK) *out = table;
    else {
        free(table.cells);
        out->fault = at;
    }
    return status;
}

const MdCsvCell *md_csv_cell(const MdCsvTable *table, size_t row, size_t column) {
    if (!table || !table->cells || row >= table->rows || column >= table->columns)
        return NULL;
    return &table->cells[row*table->columns+column];
}

bool md_csv_decode(const MdCsvTable *table, const MdCsvCell *cell, char *out, size_t cap) {
    if (!out || !cap) return false;
    out[0] = '\0';
    if (!table || !table->source || !cell || table->end > table->length ||
        cell->begin < table->begin || cell->end > table->end || cell->begin > cell->end ||
        cell->decoded_bytes >= cap) return false;
    if (table->decoded) {
        size_t offset = cell->decoded_offset;
        if (offset >= table->decoded_size || cell->decoded_bytes >= table->decoded_size-offset)
            return false;
        memcpy(out,table->decoded+offset,cell->decoded_bytes);
        out[cell->decoded_bytes] = '\0';
        return true;
    }
    const char *s = table->source;
    size_t at = cell->begin, end = cell->end;
    if (cell->quoted) {
        if (end-at < 2 || s[at] != '"' || s[end-1] != '"') return false;
        ++at;
        --end;
    }
    size_t written = 0;
    while (at < end && written < cell->decoded_bytes) {
        char ch = s[at++];
        if (ch == '"') {
            if (!cell->quoted || at == end || s[at] != '"') break;
            ++at;
        }
        out[written++] = ch;
    }
    if (at != end || written != cell->decoded_bytes) {
        out[0] = '\0';
        return false;
    }
    out[written] = '\0';
    return true;
}

void md_csv_release(MdCsvTable *table) {
    if (table) {
        free(table->cells);
        free(table->decoded);
        *table = (MdCsvTable){0};
    }
}

typedef struct {
    const char *text;
    size_t bytes, position;
} CsvKey;

typedef struct {
    CsvKey *keys;
    char *decoded;
    size_t count;
} CsvIndex;

static int compare_key(const CsvKey *left, const CsvKey *right) {
    size_t common = left->bytes < right->bytes ? left->bytes : right->bytes;
    int order = memcmp(left->text,right->text,common);
    if (order) return order;
    return (left->bytes > right->bytes)-(left->bytes < right->bytes);
}

static int compare_positioned_key(const void *a, const void *b) {
    const CsvKey *left = a, *right = b;
    int order = compare_key(left,right);
    if (order) return order;
    return (left->position > right->position)-(left->position < right->position);
}

static void index_release(CsvIndex *index) {
    free(index->keys);
    free(index->decoded);
    *index = (CsvIndex){0};
}

enum { JSON_TABLE_COLUMN_LIMIT = 256 };

static bool indexed_table_valid(const MdCsvTable *table) {
    if (!table || !table->source || !table->cells || !table->rows || !table->columns)
        return false;
    size_t width_limit = table->decoded ? JSON_TABLE_COLUMN_LIMIT : MD_CSV_COLUMN_LIMIT;
    size_t source_limit = table->decoded ? MD_JSON_LIMIT : MD_CSV_SOURCE_LIMIT;
    return table->rows <= MD_CSV_ROW_LIMIT && table->columns <= width_limit &&
        table->rows*table->columns <= MD_CSV_CELL_LIMIT && table->begin < table->end &&
        table->end <= table->length && table->end-table->begin <= source_limit;
}

static const MdCsvCell *indexed_cell(const MdCsvTable *table, bool header,
                                    size_t column, size_t at) {
    return header ? md_csv_cell(table,0,at) : md_csv_cell(table,at+1,column);
}

static MdCsvStatus build_index(const MdCsvTable *table, bool header,
                               size_t column, CsvIndex *out) {
    if (!indexed_table_valid(table) || (!header && column >= table->columns))
        return MD_CSV_INVALID;
    size_t count = header ? table->columns : table->rows-1;
    if (!count) return MD_CSV_OK;
    size_t source_bytes = table->end-table->begin, remaining = source_bytes;
    for (size_t i=0;i<count;++i) {
        const MdCsvCell *cell = indexed_cell(table,header,column,i);
        if (cell->decoded_bytes > remaining) return MD_CSV_INVALID;
        remaining -= cell->decoded_bytes;
    }
    size_t bytes = source_bytes-remaining+count;
    CsvIndex index = {malloc(count*sizeof(*index.keys)),malloc(bytes),count};
    if (!index.keys || !index.decoded) {
        index_release(&index);
        return MD_CSV_NO_MEMORY;
    }
    char *destination = index.decoded;
    for (size_t i=0;i<count;++i) {
        const MdCsvCell *cell = indexed_cell(table,header,column,i);
        if (!md_csv_decode(table,cell,destination,cell->decoded_bytes+1)) {
            index_release(&index);
            return MD_CSV_INVALID;
        }
        index.keys[i] = (CsvKey){destination,cell->decoded_bytes,header ? i : i+1};
        destination += cell->decoded_bytes+1;
    }
    qsort(index.keys,count,sizeof(*index.keys),compare_positioned_key);
    *out = index;
    return MD_CSV_OK;
}

static bool has_duplicate_key(const CsvIndex *index) {
    for (size_t i=1;i<index->count;++i)
        if (!compare_key(index->keys+i-1,index->keys+i)) return true;
    return false;
}

static MdCsvStatus build_header_index(const MdCsvTable *table, CsvIndex *index) {
    MdCsvStatus status = build_index(table,true,0,index);
    if (status == MD_CSV_OK && has_duplicate_key(index)) status = MD_CSV_DUPLICATE_COLUMN;
    return status;
}

static MdCsvStatus check_header(const MdCsvTable *table, size_t key, bool require_name) {
    if (!indexed_table_valid(table) || key >= table->columns) return MD_CSV_INVALID;
    CsvIndex index = {0};
    MdCsvStatus status = build_header_index(table,&index);
    index_release(&index);
    if (status == MD_CSV_OK && require_name && !table->decoded && !md_csv_cell(table,0,key)->decoded_bytes)
        status = MD_CSV_INVALID;
    return status;
}

typedef struct {
    MdJson json;
    MdJsonSpan spans[MD_JSON_NODES];
} JsonTableInput;

static MdCsvStatus json_table_row(const JsonTableInput *input, int row,
                                  MdCsvTable *table, size_t *capacity, size_t *cells) {
    const MdJson *json = &input->json;
    table->fault = table->begin+input->spans[row].begin;
    if (json->nodes[row].kind != MD_JSON_ARRAY) return MD_CSV_INVALID;
    size_t columns = 0;
    for (int element = json->nodes[row].child; element >= 0; element = json->nodes[element].next) {
        if (columns == table->columns) return MD_CSV_NOT_RECTANGULAR;
        const MdJsonNode *node = &json->nodes[element];
        MdJsonSpan span = input->spans[element];
        table->fault = table->begin+span.begin;
        if (node->kind != MD_JSON_STRING) return MD_CSV_INVALID;
        MdCsvCell cell = {
            .begin=table->begin+span.begin,.end=table->begin+span.end,
            .decoded_bytes=node->text_len,.kind=number_spelling(node->text,node->text_len),
            .quoted=true,.decoded_offset=(size_t)(node->text-json->arena)
        };
        MdCsvStatus status = save_cell(table,capacity,*cells,cell);
        if (status != MD_CSV_OK) return status;
        ++columns;
        ++*cells;
    }
    if (columns != table->columns) return MD_CSV_NOT_RECTANGULAR;
    ++table->rows;
    return MD_CSV_OK;
}

static MdCsvStatus load_json_table(const JsonTableInput *input, MdCsvTable *table) {
    const MdJson *json = &input->json;
    int first = json->nodes[0].child;
    int second = first >= 0 ? json->nodes[first].next : -1;
    if (json->nodes[0].kind != MD_JSON_OBJECT || second < 0 || json->nodes[second].next >= 0)
        return MD_CSV_INVALID;
    int columns = md_json_get(json,0,"columns"), rows = md_json_get(json,0,"rows");
    if (columns < 0 || rows < 0 || json->nodes[columns].kind != MD_JSON_ARRAY ||
        json->nodes[rows].kind != MD_JSON_ARRAY) return MD_CSV_INVALID;
    table->fault = table->begin+input->spans[columns].begin;
    for (int column = json->nodes[columns].child; column >= 0; column = json->nodes[column].next)
        if (++table->columns > JSON_TABLE_COLUMN_LIMIT) return MD_CSV_LIMIT;
    if (!table->columns) return MD_CSV_INVALID;

    table->decoded = malloc(json->used);
    if (!table->decoded) return MD_CSV_NO_MEMORY;
    memcpy(table->decoded,json->arena,json->used);
    table->decoded_size = json->used;
    size_t capacity = 0, cells = 0;
    MdCsvStatus status = json_table_row(input,columns,table,&capacity,&cells);
    for (int row = json->nodes[rows].child; row >= 0 && status == MD_CSV_OK; row = json->nodes[row].next) {
        if (table->rows == MD_CSV_ROW_LIMIT) return MD_CSV_LIMIT;
        status = json_table_row(input,row,table,&capacity,&cells);
    }
    if (status != MD_CSV_OK) return status;

    CsvIndex header = {0};
    status = build_header_index(table,&header);
    index_release(&header);
    table->fault = status == MD_CSV_OK ? 0 : table->begin+input->spans[columns].begin;
    return status;
}

MdCsvStatus md_json_table_parse(const char *source, size_t length, size_t begin,
                                size_t end, MdCsvTable *out) {
    if (!out) return MD_CSV_INVALID;
    *out = (MdCsvTable){.fault=begin};
    if (!source || begin >= end || end > length) return MD_CSV_INVALID;
    if (end-begin > MD_JSON_LIMIT) return MD_CSV_LIMIT;

    JsonTableInput *input = malloc(sizeof *input);
    if (!input) return MD_CSV_NO_MEMORY;
    MdCsvTable table = {.source=source,.length=length,.begin=begin,.end=end,.fault=begin};
    MdCsvStatus status = md_json_parse_document(&input->json,source+begin,end-begin,input->spans) ?
                         load_json_table(input,&table) : MD_CSV_INVALID;
    free(input);
    if (status == MD_CSV_OK) *out = table;
    else {
        out->fault = table.fault;
        md_csv_release(&table);
    }
    return status;
}

MdCsvStatus md_csv_column(const MdCsvTable *table, const char *name,
                          size_t bytes, size_t *column) {
    if (!name || !column || bytes > MD_CSV_SOURCE_LIMIT) return MD_CSV_INVALID;
    CsvIndex header = {0};
    MdCsvStatus status = build_header_index(table,&header);
    if (status == MD_CSV_OK) {
        CsvKey requested = {name,bytes,0};
        status = MD_CSV_COLUMN_NOT_FOUND;
        for (size_t i=0;i<header.count;++i) {
            if (compare_key(&requested,&header.keys[i])) continue;
            *column = header.keys[i].position;
            status = MD_CSV_OK;
            break;
        }
    }
    index_release(&header);
    return status;
}

MdCsvStatus md_csv_group(const MdCsvTable *table, size_t key_column, MdCsvGroups *out) {
    if (!out) return MD_CSV_INVALID;
    *out = (MdCsvGroups){0};
    MdCsvStatus status = check_header(table,key_column,false);
    if (status != MD_CSV_OK) return status;
    if (table->rows == 1) return MD_CSV_EMPTY_DATA;

    CsvIndex index = {0};
    status = build_index(table,false,key_column,&index);
    if (status != MD_CSV_OK) return status;
    MdCsvGroup *runs = calloc(index.count,sizeof(*runs));
    MdCsvGroups groups = {.row_count=index.count};
    if (!runs) {
        status = MD_CSV_NO_MEMORY;
        goto done;
    }
    for (size_t start=0;start<index.count;) {
        const CsvKey *key = &index.keys[start];
        size_t end = start+1;
        while (end < index.count && !compare_key(key,&index.keys[end])) ++end;
        runs[key->position-1] = (MdCsvGroup){start,end-start};
        ++groups.count;
        start = end;
    }
    groups.groups = malloc(groups.count*sizeof(*groups.groups));
    groups.rows = malloc(groups.row_count*sizeof(*groups.rows));
    if (!groups.groups || !groups.rows) {
        status = MD_CSV_NO_MEMORY;
        goto done;
    }
    size_t offset = 0, group = 0;
    for (size_t i=0;i<index.count;++i) {
        const MdCsvGroup *run = &runs[i];
        if (!run->count) continue;
        groups.groups[group++] = (MdCsvGroup){offset,run->count};
        for (size_t j=0;j<run->count;++j)
            groups.rows[offset++] = index.keys[run->offset+j].position;
    }
done:
    free(runs);
    index_release(&index);
    if (status == MD_CSV_OK) *out = groups;
    else md_csv_groups_release(&groups);
    return status;
}

void md_csv_groups_release(MdCsvGroups *groups) {
    if (!groups) return;
    free(groups->groups);
    free(groups->rows);
    *groups = (MdCsvGroups){0};
}

static MdCsvStatus join_indices(const CsvIndex *left, const CsvIndex *right,
                                MdCsvJoin *out) {
    if (has_duplicate_key(left) || has_duplicate_key(right)) return MD_CSV_DUPLICATE_KEY;
    if (!left->count && !right->count) return MD_CSV_OK;
    size_t *matched = calloc(left->count+right->count,sizeof(*matched));
    if (!matched) return MD_CSV_NO_MEMORY;
    size_t *left_match = matched, *right_match = matched+left->count;
    MdCsvJoin join = {0};
    size_t i = 0, j = 0;
    while (i < left->count && j < right->count) {
        const CsvKey *l = &left->keys[i], *r = &right->keys[j];
        int order = compare_key(l,r);
        if (!order) {
            left_match[l->position-1] = r->position;
            right_match[r->position-1] = l->position;
            ++join.count;
        }
        if (order <= 0) ++i;
        if (order >= 0) ++j;
    }
    join.unmatched_left_count = left->count-join.count;
    join.unmatched_right_count = right->count-join.count;
    if (join.count) join.pairs = malloc(join.count*sizeof(*join.pairs));
    if (join.unmatched_left_count)
        join.unmatched_left = malloc(join.unmatched_left_count*sizeof(*join.unmatched_left));
    if (join.unmatched_right_count)
        join.unmatched_right = malloc(join.unmatched_right_count*sizeof(*join.unmatched_right));
    if ((join.count && !join.pairs) || (join.unmatched_left_count && !join.unmatched_left) ||
        (join.unmatched_right_count && !join.unmatched_right)) {
        free(matched);
        md_csv_join_release(&join);
        return MD_CSV_NO_MEMORY;
    }
    size_t pair = 0, unmatched = 0;
    for (i=0;i<left->count;++i) {
        if (left_match[i]) join.pairs[pair++] = (MdCsvPair){i+1,left_match[i]};
        else join.unmatched_left[unmatched++] = i+1;
    }
    unmatched = 0;
    for (j=0;j<right->count;++j)
        if (!right_match[j]) join.unmatched_right[unmatched++] = j+1;
    free(matched);
    *out = join;
    return MD_CSV_OK;
}

MdCsvStatus md_csv_inner_join(const MdCsvTable *left, size_t left_key,
                              const MdCsvTable *right, size_t right_key, MdCsvJoin *out) {
    if (!out) return MD_CSV_INVALID;
    *out = (MdCsvJoin){0};
    MdCsvStatus status = check_header(left,left_key,true);
    if (status == MD_CSV_OK) status = check_header(right,right_key,true);
    CsvIndex l = {0}, r = {0};
    if (status == MD_CSV_OK) status = build_index(left,false,left_key,&l);
    if (status == MD_CSV_OK) status = build_index(right,false,right_key,&r);
    if (status == MD_CSV_OK) status = join_indices(&l,&r,out);
    index_release(&l);
    index_release(&r);
    return status;
}

void md_csv_join_release(MdCsvJoin *join) {
    if (!join) return;
    free(join->pairs);
    free(join->unmatched_left);
    free(join->unmatched_right);
    *join = (MdCsvJoin){0};
}
