#include "special_chart.h"
#include "special_math.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const MdCsvTable *table;
    MdKnowledge *knowledge;
    size_t column;
    MdChartValueCell value_cell;
    void *value_context;
    const size_t *rows;
    char target[64];
    char text[MD_TEXT_LIMIT+1], literal[1536];
} Observations;

typedef struct {
    char *label;
    char exact[1536], display[1600];
} GroupLabel;

static MdGraphicsStatus csv_status(MdCsvStatus status)
{
    switch (status) {
        case MD_CSV_OK: return MD_GRAPHICS_OK;
        case MD_CSV_LIMIT: return MD_GRAPHICS_LIMIT;
        case MD_CSV_NO_MEMORY: return MD_GRAPHICS_NO_MEMORY;
        default: return MD_GRAPHICS_INVALID;
    }
}

/* These are the whitespace code points that can appear in a validated CSV
   field. Only an entirely white value counts as missing. */
static size_t whitespace(const char *s,size_t n)
{
    if (!n) return 0;
    const unsigned char *p = (const unsigned char *)s;
    if (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') return 1;
    if (n >= 2 && p[0] == 0xc2u && p[1] == 0xa0u) return 2;
    if (n < 3) return 0;
    if ((p[0] == 0xe1u && p[1] == 0x9au && p[2] == 0x80u) ||
        (p[0] == 0xe2u && p[1] == 0x80u && ((p[2] >= 0x80u && p[2] <= 0x8au) ||
            p[2] == 0xa8u || p[2] == 0xa9u || p[2] == 0xafu)) ||
        (p[0] == 0xe2u && p[1] == 0x81u && p[2] == 0x9fu) ||
        (p[0] == 0xe3u && p[1] == 0x80u && p[2] == 0x80u)) return 3;
    return 0;
}

static void text_bounds(const char *text,size_t n,size_t *first,size_t *last)
{
    size_t size;
    *first = 0;
    while ((size=whitespace(text+*first,n-*first))) *first += size;
    *last = *first;
    for (size_t at=*first;at<n;) {
        size = whitespace(text+at,n-at);
        if (size) at += size;
        else *last = ++at;
    }
}

static bool unit_id(const Observations *source,const char *text,size_t length,char out[64])
{
    /* Japanese yen's displayed label is a currency identity. It does not
       supply or imply an exchange rate. */
    if ((length == 3 && !memcmp(text,"JPY",3)) ||
        (length == sizeof "円"-1u && !memcmp(text,"円",length))) {
        memcpy(out,"JPY",sizeof "JPY");
        return true;
    }
    return md_knowledge_unit(source->knowledge,text,length,out);
}

static MdGraphicsStatus read_cell(Observations *source,size_t row,char unit[64],
                                  const char **text,size_t *bytes,char typed[1536])
{
    const MdCsvTable *table=source->table;
    const MdCsvCell *cell=source->value_cell ?
        source->value_cell(source->value_context,row,&table) :
        md_csv_cell(table,row,source->column);
    if (!cell) return MD_GRAPHICS_INVALID;
    if (cell->decoded_bytes >= sizeof source->text) return MD_GRAPHICS_LIMIT;
    if (!md_csv_decode(table,cell,source->text,sizeof source->text)) return MD_GRAPHICS_INVALID;
    size_t start,end;
    text_bounds(source->text,cell->decoded_bytes,&start,&end);
    *text = source->text+start;
    *bytes = end-start;
    unit[0] = '\0';
    if (!*bytes || md_math_canonicalize_text(*text,*bytes,typed,1536u)) return MD_GRAPHICS_OK;
    for (size_t split=end;split>start+1u && end-split<63u;) {
        --split;
        if (((unsigned char)source->text[split]&0xc0u) == 0x80u ||
            whitespace(source->text+split,end-split)) continue;
        if (!unit_id(source,source->text+split,end-split,unit)) continue;
        size_t first,last;
        text_bounds(*text,split-start,&first,&last);
        if (md_math_canonicalize_text(*text+first,last-first,typed,1536u)) {
            *text += first;
            *bytes = last-first;
            return MD_GRAPHICS_OK;
        }
    }
    return MD_GRAPHICS_INVALID;
}

static bool exact_literal(const MdJson *j,int object,char *out,size_t cap)
{
    int integer = md_json_get(j,object,"値");
    if (integer >= 0 && j->nodes[integer].kind == MD_JSON_STRING) {
        size_t bytes = j->nodes[integer].text_len;
        if (!bytes || bytes >= cap) return false;
        memcpy(out,j->nodes[integer].text,bytes+1);
        return true;
    }
    int n = md_json_get(j,object,"分子"), d = md_json_get(j,object,"分母");
    if (n < 0 || d < 0 || j->nodes[n].kind != MD_JSON_STRING || j->nodes[d].kind != MD_JSON_STRING)
        return false;
    int written = snprintf(out,cap,"%s/%s",j->nodes[n].text,j->nodes[d].text);
    return written > 0 && (size_t)written < cap;
}

static bool read_observation(void *context,size_t index,const char **text,size_t *bytes)
{
    Observations *source = context;
    char unit[64], typed[1536];
    if (read_cell(source,source->rows[index],unit,text,bytes,typed) != MD_GRAPHICS_OK || !*bytes)
        return false;
    if (!strcmp(unit,source->target)) return true;
    MdJson j;
    MdMathResult converted;
    if (!md_json_parse(&j,typed,strlen(typed)) ||
        md_math_convert(source->knowledge,&j,0,unit,source->target,&converted) != MD_OK ||
        !converted.adopted || !md_json_parse(&j,converted.value,strlen(converted.value)) ||
        !exact_literal(&j,md_json_get(&j,0,"値"),source->literal,sizeof source->literal)) return false;
    *text = source->literal;
    *bytes = strlen(*text);
    return true;
}

static bool mean_display(void *context,size_t index,const char **text,size_t *bytes)
{
    GroupLabel *labels = context;
    *text = labels[index].exact;
    *bytes = strlen(*text);
    return true;
}

static MdGraphicsStatus discover_values(Observations *source,bool present[MD_CSV_ROW_LIMIT])
{
    bool first = true, mixed = false;
    for (size_t row=1;row<source->table->rows;++row) {
        char unit[64], typed[1536];
        const char *text;
        size_t bytes;
        MdGraphicsStatus status = read_cell(source,row,unit,&text,&bytes,typed);
        if (status != MD_GRAPHICS_OK) return status;
        if (!bytes) continue;
        present[row] = true;
        if (first) {
            memcpy(source->target,unit,strlen(unit)+1u);
            first = false;
        } else if (strcmp(source->target,unit)) {
            if (!source->target[0] || !unit[0]) return MD_GRAPHICS_INVALID;
            mixed = true;
        }
    }
    if (first) return MD_GRAPHICS_INVALID;
    if (mixed) memcpy(source->target,"unit.metre",sizeof "unit.metre");
    return MD_GRAPHICS_OK;
}

static MdGraphicsStatus chart_group(Observations *source,GroupLabel *label,MdGraphicsBar *bar,
                                    size_t key,size_t first,size_t count,size_t missing)
{
    const MdCsvCell *cell = md_csv_cell(source->table,first,key);
    if (!cell || cell->decoded_bytes > MD_TEXT_LIMIT) return MD_GRAPHICS_LIMIT;
    label->label = malloc(cell->decoded_bytes+1u);
    if (!label->label) return MD_GRAPHICS_NO_MEMORY;
    if (!md_csv_decode(source->table,cell,label->label,cell->decoded_bytes+1u)) return MD_GRAPHICS_INVALID;
    MdMathResult mean;
    MdStatus code = md_math_mean_values(count,read_observation,source,&mean);
    if (code != MD_OK) return code == MD_ERROR ? MD_GRAPHICS_NO_MEMORY : MD_GRAPHICS_INVALID;
    if (!mean.adopted) return !strcmp(mean.reason,"ARITHMETIC_RESOURCE_LIMIT") ?
        MD_GRAPHICS_LIMIT : MD_GRAPHICS_INVALID;
    MdJson value;
    if (!md_json_parse(&value,mean.value,strlen(mean.value)) ||
        !exact_literal(&value,0,label->exact,sizeof label->exact)) return MD_GRAPHICS_INVALID;
    const char *unit = source->target[0] ? md_knowledge_unit_symbol(source->target) : "";
    int length = snprintf(label->display,sizeof label->display,"%s%s%s",label->exact,*unit ? " " : "",unit);
    if (length < 0 || (size_t)length >= sizeof label->display) return MD_GRAPHICS_LIMIT;
    *bar = (MdGraphicsBar){label->label,label->display,0,count,missing};
    return MD_GRAPHICS_OK;
}

static MdGraphicsStatus chart(const MdCsvTable *table,size_t key,Observations *source,
                              bool values,const char *title,MdGraphicsBytes *out)
{
    if (!out) return MD_GRAPHICS_INVALID;
    *out = (MdGraphicsBytes){0};
    if (!table) return MD_GRAPHICS_INVALID;
    MdCsvGroups groups = {0};
    MdGraphicsStatus status = csv_status(md_csv_group(table,key,&groups));
    if (status != MD_GRAPHICS_OK) return status;
    bool present[MD_CSV_ROW_LIMIT] = {0};
    status = discover_values(source,present);
    if (status != MD_GRAPHICS_OK) { md_csv_groups_release(&groups); return status; }
    GroupLabel *labels = calloc(MD_GRAPHICS_GROUP_LIMIT,sizeof(*labels));
    if (!labels) { md_csv_groups_release(&groups); return MD_GRAPHICS_NO_MEMORY; }
    MdGraphicsBar bars[MD_GRAPHICS_GROUP_LIMIT];
    size_t rows[MD_CSV_ROW_LIMIT], count = 0, omitted = 0;
    source->rows = rows;
    for (size_t i=0;status == MD_GRAPHICS_OK && i<groups.count;++i) {
        const MdCsvGroup *group = &groups.groups[i];
        size_t used = 0;
        for (size_t n=0;n<group->count;++n) {
            size_t row = groups.rows[group->offset+n];
            if (present[row]) rows[used++] = row;
        }
        if (values && (used!=1u || group->count!=1u)) { status=MD_GRAPHICS_INVALID; break; }
        if (!used) { omitted += group->count; continue; }
        if (count == MD_GRAPHICS_GROUP_LIMIT) { status = MD_GRAPHICS_LIMIT; break; }
        status = chart_group(source,&labels[count],&bars[count],key,groups.rows[group->offset],
                             used,group->count-used);
        ++count;
    }
    if (status == MD_GRAPHICS_OK) {
        int positions[MD_GRAPHICS_GROUP_LIMIT];
        MdStatus geometry = md_math_signed_scale(count,mean_display,labels,positions);
        if (geometry == MD_OK) {
            for (size_t i=0;i<count;++i) bars[i].permille = positions[i];
            status = md_graphics_chart_with_omitted(title,bars,count,omitted,out);
        } else status = geometry == MD_ERROR ? MD_GRAPHICS_NO_MEMORY : MD_GRAPHICS_LIMIT;
    }
    for (size_t i=0;i<count;++i) free(labels[i].label);
    free(labels);
    md_csv_groups_release(&groups);
    return status;
}

MdGraphicsStatus md_chart_from_csv(const MdCsvTable *table,size_t key,size_t amount,
                                   const char *title,MdKnowledge *knowledge,MdGraphicsBytes *out)
{
    if (!table || key==amount || amount>=table->columns || !out) return MD_GRAPHICS_INVALID;
    Observations source={.table=table,.knowledge=knowledge,.column=amount};
    return chart(table,key,&source,false,title,out);
}

MdGraphicsStatus md_chart_from_index(const MdCsvTable *index,size_t key,MdChartValueCell value,
                                     void *context,bool unique_values,const char *title,
                                     MdKnowledge *knowledge,MdGraphicsBytes *out)
{
    if (!value) return MD_GRAPHICS_INVALID;
    Observations source={.table=index,.knowledge=knowledge,.value_cell=value,.value_context=context};
    return chart(index,key,&source,unique_values,title,out);
}
