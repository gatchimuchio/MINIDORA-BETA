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
                *cell = (MdCsvCell){first,*at,bytes-escapes,
                    escapes ? MD_CSV_TEXT : number_spelling(s+inner,bytes),true};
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
    *cell = (MdCsvCell){first,*at,bytes,number_spelling(s+first,bytes),false};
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
        *table = (MdCsvTable){0};
    }
}
