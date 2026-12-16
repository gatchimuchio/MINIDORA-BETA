#include "../internal.h"
#include "../core/language.h"
#include "../core/document.h"
#include "../core/knowledge.h"
#include "../core/web_receipt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *string_field(const MdJson *j, int object, const char *name) {
    int i = md_json_get(j,object,name);
    if (i < 0 || j->nodes[i].kind != MD_JSON_STRING) return NULL;
    const MdJsonNode *s = &j->nodes[i];
    return memchr(s->text,'\0',s->text_len) ? NULL : s->text;
}

typedef enum { DISPLAY_INLINE, DISPLAY_QUOTATION, DISPLAY_PROSE, DISPLAY_CODE } DisplayMode;

static void write_display(MdWriter *w, const char *text, DisplayMode layout, bool cell);

static bool render_value(MdWriter *w, const MdJson *j, int node) {
    const char *type = string_field(j,node,"種別");
    if (!type) return false;
    if (!strcmp(type,"数量")) {
        const char *unit = string_field(j,node,"単位ID");
        int number = md_json_get(j,node,"値");
        /* The quantity schema admits one numeric value and one unit. */
        const char *number_type = string_field(j,number,"種別");
        if (!unit || !number_type || (strcmp(number_type,"整数") && strcmp(number_type,"有理数") && strcmp(number_type,"有限十進")) ||
            !render_value(w,j,number)) return false;
        md_write(w," ");
        write_display(w,unit,DISPLAY_INLINE,false);
        return w->ok;
    }
    if (!strcmp(type,"有理数")) {
        const char *num = string_field(j,node,"分子"), *den = string_field(j,node,"分母");
        if (!num || !den) return false;
        write_display(w,num,DISPLAY_INLINE,false);
        md_write(w,"/");
        write_display(w,den,DISPLAY_INLINE,false);
        return w->ok;
    }
    const char *key = !strcmp(type,"概念") ? "識別" :
                      (!strcmp(type,"整数") || !strcmp(type,"定義") || !strcmp(type,"有限十進")) ? "値" : NULL;
    const char *value = key ? string_field(j,node,key) : NULL;
    if (!value) return false;
    write_display(w,value,DISPLAY_INLINE,false);
    return w->ok;
}

static bool render_quantity(MdWriter *w, const MdJson *j, int block, int value, bool english) {
    const char *unit = string_field(j,value,"単位ID");
    int amount = md_json_get(j,value,"値");
    const char *type = string_field(j,amount,"種別");
    if (!unit || !type || (strcmp(type,"整数") && strcmp(type,"有理数") && strcmp(type,"有限十進")))
        return false;
    static const struct { const char *id, *ja, *en; } labels[] = {
        {"item","個","items"}, {"flat-item","枚","items"}, {"long-item","本","items"},
        {"volume","冊","volumes"}, {"person","人","people"},
        {"second","秒","s"}, {"minute","分","min"}, {"hour","時間","h"},
        {"yen","円","yen"}, {"dollar","ドル","dollars"}
    };
    const char *label = unit;
    bool suffix = false;
    for (size_t i = 0; i < sizeof labels / sizeof *labels; ++i) {
        if (strcmp(unit,labels[i].id)) continue;
        label = english ? labels[i].en : labels[i].ja;
        suffix = !english;
        break;
    }
    if (english && !strcmp(unit,"item")) {
        const char *target = string_field(j,block,"計数対象");
        size_t length = target ? strspn(target,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") : 0;
        if (length && !target[length]) label = target;
    }
    int capability = md_json_get(j,block,"専門能力");
    if (capability >= 0 || !strncmp(unit,"unit.",5u)) label = md_knowledge_unit_symbol(unit);
    if (!render_value(w,j,amount)) return false;
    if (!suffix) md_write(w," ");
    write_display(w,label,DISPLAY_INLINE,false);
    return w->ok;
}

static bool node_is(const MdJson *j, int node, MdJsonKind kind) {
    return node >= 0 && j->nodes[node].kind == kind;
}

static const char *node_string(const MdJson *j, int node) {
    if (!node_is(j,node,MD_JSON_STRING)) return NULL;
    const MdJsonNode *value = &j->nodes[node];
    return memchr(value->text,'\0',value->text_len) ? NULL : value->text;
}

static const char *number_text(const MdJson *j, int node) {
    if (!node_is(j,node,MD_JSON_NUMBER)) return NULL;
    const char *text = j->nodes[node].text;
    return strlen(text) != strspn(text,"0123456789") ? NULL : text;
}

/* Display controls as visible escapes without touching the source or its byte
   offsets. Quoted material may span lines, each inside the quote marker. */
static void write_display(MdWriter *w, const char *text, DisplayMode layout, bool cell) {
    const unsigned char *p = (const unsigned char *)text;
    for (; *p && w->ok; ++p) {
        unsigned ch = *p;
        bool c1 = ch == 0xc2 && p[1] >= 0x80 && p[1] <= 0x9f;
        if (c1) ch = *++p;
        if (layout==DISPLAY_CODE && ch=='\r') {
            if (p[1]=='\n') ++p;
            md_write(w,"\n");
        } else if (layout==DISPLAY_CODE && ch=='\t') {
            md_write(w,"\t");
        } else if (layout != DISPLAY_INLINE && ch == '\n') {
            md_write(w,layout == DISPLAY_QUOTATION ? "\n> " : "\n");
        } else if (cell && ch == '|') {
            md_write(w,"\\|");
        } else if (ch == '\n') {
            md_write(w,"\\n");
        } else if (ch == '\r') {
            md_write(w,"\\r");
        } else if (ch == '\t') {
            md_write(w,"\\t");
        } else if (ch < 0x20 || ch == 0x7f || c1) {
            char encoded[7];
            (void)snprintf(encoded,sizeof(encoded),"\\u%04x",ch);
            md_write(w,encoded);
        } else {
            const char unit[] = {(char)ch,'\0'};
            md_write(w,unit);
        }
    }
}

typedef struct {
    const char *meaning, *en;
} LocalLabel;

static const char *localized_label(const char *value, bool english, const LocalLabel *labels,
                                   size_t length) {
    if (english)
        for (size_t i = 0; i < length; ++i)
            if (!strcmp(value,labels[i].meaning)) return labels[i].en;
    return value;
}

static void write_label(MdWriter *w, const char *value, bool english, const LocalLabel *labels,
                        size_t length) {
    write_display(w,localized_label(value,english,labels,length),DISPLAY_INLINE,false);
}

static const LocalLabel language_term_roles[] = {
    {"主体","subject"}, {"対象","object"}, {"相手","recipient"}, {"着点","destination"},
    {"活動場所","activity location"}, {"所在","location"}, {"連体参照","adnominal reference"},
    {"話題","topic"}, {"会話相手","interlocutor"}, {"情報源","source"}
};

static bool write_language_term_groups(MdWriter *w, const MdJson *j, int block, bool english) {
    static const struct { const char *field, *ja, *en; } groups[] = {
        {"未変換語","未変換語","untranslated terms"},
        {"語義未確定","語義未確定","unresolved senses"}
    };
    bool opened = false;
    for (size_t group = 0; group < sizeof groups / sizeof *groups; ++group) {
        int terms = md_json_get(j,block,groups[group].field);
        if (terms < 0) continue;
        if (!node_is(j,terms,MD_JSON_ARRAY)) return false;
        int item = j->nodes[terms].child;
        if (item < 0) continue;
        md_write(w,opened ? (english ? ", " : "、") : (english ? " (" : "（"));
        write_display(w,english ? groups[group].en : groups[group].ja,DISPLAY_INLINE,false);
        md_write(w,english ? ": " : "：");
        bool first = true;
        for (; item >= 0; item = j->nodes[item].next) {
            const char *role = string_field(j,item,"役割");
            const char *term = string_field(j,item,"原語");
            if (!role || !term || !*term) return false;
            if (!first) md_write(w,english ? ", " : "、");
            first = false;
            write_label(w,role,english,language_term_roles,
                        sizeof language_term_roles / sizeof *language_term_roles);
            md_write(w,english ? " \"" : "「");
            write_display(w,term,DISPLAY_INLINE,false);
            md_write(w,english ? "\"" : "」");
        }
        opened = true;
    }
    if (opened) md_write(w,english ? ")" : "）");
    return w->ok;
}

static const LocalLabel evidence_labels[] = {
    {"観測","observed"}, {"資料記載","stated in source"}, {"導出","derived"}, {"推定","estimated"},
    {"仮定","assumed"}, {"未知","unknown"}, {"確定","confirmed"}, {"未確認","unverified"}
};

static const LocalLabel result_states[] = {
    {"回答確定","complete"}, {"確認待ち","pending clarification"}, {"部分確定","partially complete"},
    {"局所停止","stopped"}, {"失敗","failed"}, {"継続","in progress"}
};

static bool write_source(MdWriter *w, const MdJson *j, int source, bool english) {
    bool any = false;
    const char *const fields[] = {"資料ID","名称","箇所","URL"};
    for (size_t i = 0; i < sizeof(fields) / sizeof(*fields); ++i) {
        const char *value = string_field(j,source,fields[i]);
        if (!value || !*value) continue;
        md_write(w,any ? " " : english ? "Source " : "出典 ");
        write_display(w,value,DISPLAY_INLINE,false);
        any = true;
    }
    return any;
}

static bool write_byte_range(MdWriter *w, const char *start, const char *end) {
    if (!start || !end) return false;
    md_write(w,"[");
    md_write(w,start);
    md_write(w,", ");
    md_write(w,end);
    md_write(w,")");
    return w->ok;
}

static bool write_byte_span(MdWriter *w, const MdJson *j, int span) {
    return write_byte_range(w,number_text(j,md_json_get(j,span,"開始")),
                           number_text(j,md_json_get(j,span,"終了")));
}

static bool write_equivalent_ranges(MdWriter *w, const MdJson *j, int block, bool english) {
    int legacy = md_json_get(j,block,"同内容の原文位置");
    int compact = md_json_get(j,block,"同内容の範囲列");
    if (legacy >= 0 && compact >= 0) return false;
    int equivalents = compact >= 0 ? compact : legacy;
    if (equivalents < 0) return true;
    if (!node_is(j,equivalents,MD_JSON_ARRAY)) return false;

    md_write(w,english ? "\nEquivalent source bytes " : "\n同内容の原文バイト ");
    int first = j->nodes[equivalents].child;
    for (int item = first; item >= 0; item = j->nodes[item].next) {
        if (item != first) md_write(w,", ");
        if (compact < 0) {
            if (!write_byte_span(w,j,item)) return false;
            continue;
        }
        int next = j->nodes[item].next;
        const char *start = number_text(j,item), *end = number_text(j,next);
        if (!start || !end) return false;
        size_t start_digits = strlen(start), end_digits = strlen(end);
        if (start_digits > end_digits || (start_digits == end_digits && strcmp(start,end) >= 0) ||
            !write_byte_range(w,start,end)) return false;
        item = next;
    }
    return w->ok;
}

static bool write_document_read_state(MdWriter *w,const char *state,bool english)
{
    static const struct { const char *state,*ja,*en; } states[]={
        {"no-text","抽出できる文字なし","no extractable text"},
        {"read-failed","読み取り失敗","read failed"},
        {"limit","読み取り上限","read limit reached"},
        {"inactive","無効化済み","no longer active"},
        {"missing","未取得","not retained"},
        {"ocr-only","OCRのみ","OCR only"},
        {"invalid","資料形式が不正","invalid document"},
        {"encrypted","暗号化","encrypted"}
    };
    for (size_t i=0;i<sizeof states/sizeof *states;++i) {
        if (strcmp(state,states[i].state)) continue;
        md_write(w,english ? states[i].en : states[i].ja);
        return true;
    }
    return false;
}

static void write_projection_page(MdWriter *w,const MdJson *j,int projection,bool english)
{
    const char *page = number_text(j,md_json_get(j,projection,"ページ"));
    const char *sheet = string_field(j,projection,"シート");
    if (page || sheet) {
        md_write(w,page ? (english ? " / Page " : " / ページ ") :
                         (english ? " / Worksheet " : " / シート "));
        write_display(w,page ? page : sheet,DISPLAY_INLINE,false);
    }
    const char *state=string_field(j,projection,"読取状態");
    if (state) {
        md_write(w," / ");
        if (!write_document_read_state(w,state,english)) w->ok=false;
    }
}

static bool write_ocr_position(MdWriter *w,const MdJson *j,int projection,
                               const MdJson *range,int origin,bool english)
{
    MdDocumentProjection layout;
    if (projection >= 0 && md_document_projection_read(j,projection,&layout) && layout.ocr.count) {
        const char *a = number_text(range,md_json_get(range,origin,"開始"));
        const char *b = number_text(range,md_json_get(range,origin,"終了"));
        if (!a || !b) return false;
        unsigned long begin = strtoul(a,NULL,10), end = strtoul(b,NULL,10);
        for (size_t i=0;i<layout.ocr.count;++i) {
            const MdOcrLine *line = &layout.ocr.line[i];
            if (line->end <= begin || line->begin >= end) continue;
            char coords[144];
            snprintf(coords,sizeof coords,english ? " / OCR line %zu (%zu,%zu) %zux%zu px" :
                     " / OCR %zu行目 左上(%zu,%zu) 幅%zu 高さ%zu px",i+1u,line->x,line->y,line->width,line->height);
            md_write(w,coords);
        }
    }
    return w->ok;
}

static bool write_quote(MdWriter *w, const MdJson *j, int block, bool english) {
    const char *text = string_field(j,block,"本文"), *id = string_field(j,block,"資料ID");
    int origin = md_json_get(j,block,"原文位置");
    const char *source = string_field(j,block,"出所");
    if (!text || !id || !*id) return false;
    md_write(w,english ? "Quotation from " : "資料の引用 ");
    write_display(w,id,DISPLAY_INLINE,false);
    md_write(w,english ? " bytes " : " バイト ");
    if (!write_byte_span(w,j,origin)) return false;
    if (source) {
        md_write(w," ");
        write_display(w,source,DISPLAY_INLINE,false);
    }
    int citation = md_json_get(j,block,"出典");
    if (citation >= 0) {
        md_write(w,"\n");
        if (!write_source(w,j,citation,english)) return false;
    }
    if (!write_equivalent_ranges(w,j,block,english)) return false;
    int projection=md_json_get(j,block,"資料構造");
    write_projection_page(w,j,projection,english);
    if (!write_ocr_position(w,j,projection,j,origin,english)) return false;
    md_write(w,"\n> ");
    write_display(w,text,DISPLAY_QUOTATION,false);
    return w->ok;
}

static bool write_condition(MdWriter *w, const MdJson *j, int block, bool english) {
    static const LocalLabel labels[] = {
        {"真","satisfied"}, {"偽","unsatisfied"}, {"矛盾","conflicting"}, {"未知","unknown"},
        {"成立","satisfied"}, {"不成立","unsatisfied"}, {"競合","conflicting"}
    };
    const char *id = string_field(j,block,"識別"), *value = string_field(j,block,"評価");
    if (!value) return false;
    md_write(w,english ? "Condition" : "条件");
    if (id) {
        md_write(w," ");
        write_display(w,id,DISPLAY_INLINE,false);
    }
    md_write(w,english ? ": " : "：");
    write_label(w,value,english,labels,sizeof(labels) / sizeof(*labels));
    return w->ok;
}

static bool write_proposition(MdWriter *w, const MdJson *j, int block, bool english) {
    static const LocalLabel labels[] = {
        {"支持","supported"}, {"反証","refuted"}, {"競合","conflicting"}, {"未知","unknown"}
    };
    int atom = md_json_get(j,block,"命題"), roles = md_json_get(j,atom,"役割");
    const char *relation = string_field(j,atom,"関係"), *polarity = string_field(j,atom,"極性");
    const char *verdict = string_field(j,block,"支持");
    if (!relation || !polarity || !node_is(j,roles,MD_JSON_OBJECT) || !verdict ||
        (strcmp(polarity,"肯定") && strcmp(polarity,"否定"))) return false;
    md_write(w,english ? "Relation " : "関係 ");
    if (!strcmp(polarity,"否定")) md_write(w,english ? "not " : "否定 ");
    write_display(w,relation,DISPLAY_INLINE,false);
    md_write(w,english ? " (" : "（");
    for (int role = j->nodes[roles].child; role >= 0; role = j->nodes[role].next) {
        if (role != j->nodes[roles].child) md_write(w,english ? ", " : "、");
        write_display(w,j->nodes[role].key,DISPLAY_INLINE,false);
        md_write(w,"=");
        const char *term = string_field(j,role,"表記");
        if (term) write_display(w,term,DISPLAY_INLINE,false);
        else if (!render_value(w,j,role)) {
            term = string_field(j,role,"識別");
            if (!term) return false;
            write_display(w,term,DISPLAY_INLINE,false);
        }
    }
    md_write(w,english ? "): " : "）：");
    write_label(w,verdict,english,labels,sizeof(labels) / sizeof(*labels));
    return w->ok;
}

enum { MAX_BLOCK_DEPTH = 12, TEXT_CAP = MD_WIRE_CAP * 2 };

static bool write_equation(MdWriter *w, const MdJson *j, int block, bool english) {
    const char *op = string_field(j,block,"演算");
    if (!op) return false;
    bool whole = !strcmp(op,"全体量");
    const char *sign = !strcmp(op,"加算") ? " + " : !strcmp(op,"減算") ? " − " :
                       !strcmp(op,"乗算") ? " × " : whole ? (english ? " (including " : "（うち ") : NULL;
    int args = md_json_get(j,block,"被演算子");
    if (!sign || !node_is(j,args,MD_JSON_ARRAY)) return false;
    size_t count = 0, limit = !strcmp(op,"加算") ? MD_QUANTITY_TERM_LIMIT : 2u;
    for (int value = j->nodes[args].child; value >= 0; value = j->nodes[value].next) {
        if (count >= limit) return false;
        if (count) md_write(w,sign);
        if (!render_value(w,j,value)) return false;
        ++count;
    }
    if (count < 2u) return false;
    if (whole) md_write(w,english ? ")" : "）");
    else md_write(w," = ");
    return whole ? w->ok : render_value(w,j,md_json_get(j,block,"結果"));
}

static bool render_knowledge_value(MdWriter *w, const MdJson *j, int query, int value,
                                   bool english);
static bool write_guidance_comparison(MdWriter *w,const MdJson *j,int blocks,bool english)
{
    int block=node_is(j,blocks,MD_JSON_ARRAY) ? j->nodes[blocks].child : -1;
    int value=md_json_get(j,block,"値"), bounds=md_json_get(j,value,"範囲変化");
    int evidence=md_json_get(j,value,"根拠");
    if (!node_is(j,bounds,MD_JSON_ARRAY) || !node_is(j,evidence,MD_JSON_ARRAY)) return false;
    size_t printed=0;
    for (int item=j->nodes[bounds].child;item>=0;item=j->nodes[item].next) {
        const char *edge=string_field(j,item,"端");
        bool lower=edge && !strcmp(edge,"下限");
        if (!edge || (!lower && strcmp(edge,"上限"))) return false;
        if (printed++) md_write(w,english ? ", " : "、");
        md_write(w,lower ? (english ? "Lower bound " : "下限 ") : (english ? "upper bound " : "上限 "));
        int rounded=md_json_get(j,item,"整数丸め");
        int exact=md_json_get(j,item,"厳密値");
        if (!render_value(w,j,rounded>=0 ? rounded : exact)) return false;
        md_write(w,"%");
    }
    if (printed!=2u) return false;
    for (int item=j->nodes[evidence].child;item>=0;item=j->nodes[item].next) {
        int source=md_json_get(j,item,"原文");
        const char *label=string_field(j,source,"出所");
        if (!label) label=string_field(j,source,"資料ID");
        const char *date=number_text(j,md_json_get(j,item,"発表日"));
        if (!label || !date || strlen(date)!=8u) return false;
        char iso[11];
        memcpy(iso,date,4);
        iso[4]='-';memcpy(iso+5,date+4,2);
        iso[7]='-';memcpy(iso+8,date+6,2);
        iso[10]='\0';
        md_write(w,english ? "\nSource " : "\n出典 ");
        md_write(w,iso);
        md_write(w," ");
        write_display(w,label,DISPLAY_INLINE,false);
    }
    return w->ok;
}

static bool write_block(MdWriter *w, const MdJson *j, int block, bool english, unsigned depth);

static bool joins_shared_subject(const MdJson *j, int previous, int current, bool english) {
    const char *before_type = string_field(j,previous,"種別");
    const char *after_type = string_field(j,current,"種別");
    if (!english || !before_type || strcmp(before_type,"文") || !after_type ||
        strcmp(after_type,"文") || !node_is(j,md_json_get(j,current,"共通主語"),MD_JSON_TRUE)) return false;
    const char *relation = string_field(j,md_json_get(j,current,"接続"),"関係");
    MdLanguageLink link = relation && !strcmp(relation,"並列") ? MD_LANGUAGE_LINK_AND :
                          relation && !strcmp(relation,"順序") ? MD_LANGUAGE_LINK_THEN : MD_LANGUAGE_LINK_NONE;
    const char *word = link == MD_LANGUAGE_LINK_AND ? "and" :
                       link == MD_LANGUAGE_LINK_THEN ? "then" : NULL;
    const char *before = string_field(j,previous,"本文"), *after = string_field(j,current,"本文");
    size_t bytes = word ? strlen(word) : 0u, before_bytes = before ? strlen(before) : 0u;
    return bytes && before_bytes && before[before_bytes-1u] == '.' && after &&
           !strncmp(after,word,bytes) && after[bytes] == ' ';
}

static bool write_sequence(MdWriter *w, const MdJson *j, int array, bool english, bool list,
                           unsigned depth) {
    if (!node_is(j,array,MD_JSON_ARRAY) || j->nodes[array].child < 0) return false;
    int previous = -1;
    for (int block = j->nodes[array].child; block >= 0; block = j->nodes[block].next) {
        if (previous >= 0) {
            if (!list && joins_shared_subject(j,previous,block,english) && w->len && w->buf[w->len-1u] == '.') {
                w->buf[w->len-1u] = ',';
                md_write(w," ");
            } else md_write(w,"\n");
        }
        if (list) {
            for (unsigned indent = 1; indent < depth; ++indent) md_write(w,"  ");
            md_write(w,"- ");
        }
        if (!write_block(w,j,block,english,depth)) return false;
        previous = block;
    }
    return w->ok;
}

static const LocalLabel table_labels[] = {
    {"抜粋","Passage"}, {"行の完全一致","Exact line comparison"}, {"左","Left"}, {"右","Right"},
    {"共通","Shared"}, {"左のみ","Left only"}, {"右のみ","Right only"},
    {"意味内容の比較","Meaning comparison"}, {"内容一致","Same content"},
    {"肯否の違い","Polarity differs"}, {"表記一致","Exact wording"}, {"比較不能","Cannot compare"},
    {"整理区分","Grouping"}, {"群","Group"}, {"内容","Content"}, {"独立内容","Distinct content"},
    {"述語と役割は一致・一部条件は未確定","Predicate and roles match, some details are unspecified"},
    {"肯否の違い・一部条件は未確定","Polarity differs, some details are unspecified"}
};

static bool write_table(MdWriter *w, const MdJson *j, int block, bool english, unsigned depth) {
    int header = md_json_get(j,block,"見出し"), rows = md_json_get(j,block,"行");
    if (!node_is(j,header,MD_JSON_ARRAY) || !node_is(j,rows,MD_JSON_ARRAY)) return false;
    size_t columns = 0;
    for (int field = j->nodes[header].child; field >= 0; field = j->nodes[field].next) {
        const char *label = node_string(j,field);
        if (!label) return false;
        md_write(w,"| ");
        bool verbatim = node_is(j,md_json_get(j,block,"見出し原文"),MD_JSON_TRUE);
        write_display(w,verbatim ? label : localized_label(label,english,table_labels,
                      sizeof(table_labels)/sizeof(*table_labels)),DISPLAY_INLINE,true);
        md_write(w," ");
        ++columns;
    }
    if (columns == 0) return false;
    md_write(w,"|\n");
    for (size_t i = 0; i < columns; ++i) md_write(w,"| --- ");
    md_write(w,"|");
    for (int row = j->nodes[rows].child; row >= 0; row = j->nodes[row].next) {
        if (!node_is(j,row,MD_JSON_ARRAY)) return false;
        md_write(w,"\n");
        size_t cells = 0;
        for (int cell = j->nodes[row].child; cell >= 0; cell = j->nodes[cell].next) {
            char value[TEXT_CAP] = "";
            MdWriter item = {value,0,sizeof(value),true};
            if (!write_block(&item,j,cell,english,depth)) {
                if (!item.ok) w->ok = false;
                return false;
            }
            md_write(w,"| ");
            write_display(w,value,DISPLAY_INLINE,true);
            md_write(w," ");
            ++cells;
        }
        if (cells != columns) return false;
        md_write(w,"|");
    }
    return w->ok;
}

static void write_discourse_reference(MdWriter *w, const char *value, bool english) {
    md_write(w,english ? "“" : "「");
    write_display(w,value,DISPLAY_INLINE,false);
    md_write(w,english ? "”" : "」");
}

static bool write_discourse(MdWriter *w, const MdJson *j, int block, bool english) {
    int frame = md_json_get(j,block,"会話記述");
    const char *act = string_field(j,block,"発話行為");
    const char *topic = string_field(j,frame,"話題");
    const char *focus = string_field(j,frame,"焦点");
    const char *previous = string_field(j,frame,"前焦点");
    const char *statement = string_field(j,frame,"発話");
    const char *question = string_field(j,frame,"質問");
    const char *response = string_field(j,frame,"応答");
    const char *time = string_field(j,frame,"時点");
    const char *subject = string_field(j,frame,"主語");
    if (!act || !topic || !focus || !statement) return false;
    if (!strcmp(act,"近況")) {
        if (subject && strcmp(subject,"未特定") && strcmp(subject,"話者") &&
            strcmp(subject,"話者集団") && strcmp(subject,"聞き手")) return false;
        const char *time_label = time ? md_language_time_label(time,strlen(time),english) : NULL;
        if (time && !time_label) return false;
        if (english) {
            const char *state=string_field(j,frame,"状態英語");
            const char *tense=string_field(j,frame,"時制");
            int negative=md_json_get(j,frame,"否定");
            if (!state || !tense || negative<0 ||
                (j->nodes[negative].kind!=MD_JSON_TRUE && j->nodes[negative].kind!=MD_JSON_FALSE))
                return false;
            bool negated=j->nodes[negative].kind==MD_JSON_TRUE;
            bool group=subject && !strcmp(subject,"話者集団");
            bool addressee=subject && !strcmp(subject,"聞き手");
            md_write(w,"You said ");
            md_write(w,group ? "your group " : addressee ? "I " : "you ");
            if (negated) {
                md_write(w,!strcmp(tense,"過去") ? "didn't feel " :
                           !strcmp(tense,"未来") ? "won't feel " :
                           group ? "doesn't feel " : "don't feel ");
                md_write(w,state);
                if (time_label) { md_write(w," "); md_write(w,time_label); }
                md_write(w,". Would you like to say more about the situation?");
            } else if (!strcmp(tense,"過去")) {
                md_write(w,"felt ");
                md_write(w,state);
                if (time_label) { md_write(w," "); md_write(w,time_label); }
                md_write(w,". Would you like to share more about that?");
            } else if (!strcmp(tense,"未来")) {
                md_write(w,"will feel ");
                md_write(w,state);
                if (time_label) { md_write(w," "); md_write(w,time_label); }
                md_write(w,". What are you hoping for?");
            } else if (!strcmp(tense,"現在")) {
                md_write(w,group ? "feels " : "feel ");
                md_write(w,state);
                if (time_label) { md_write(w," "); md_write(w,time_label); }
                md_write(w,". Would you like to say more about it?");
            } else return false;
        } else {
            if (time_label) {
                write_display(w,time_label,DISPLAY_INLINE,false);
                md_write(w,"、");
            }
            if (subject && !strcmp(subject,"話者集団")) md_write(w,"皆さんは");
            else if (subject && !strcmp(subject,"聞き手")) md_write(w,"私は");
            write_discourse_reference(w,focus,english);
            md_write(w,"なんですね。よければ、そのことについてもう少し聞かせてください。");
        }
    } else if (!strcmp(act,"話題復帰") || !strcmp(act,"話題開始")) {
        const char *remark=string_field(j,frame,"付記");
        bool resumed=!strcmp(act,"話題復帰");
        if (english) md_write(w,resumed ? "Earlier you said " : "Let's talk about ");
        write_discourse_reference(w,statement,english);
        md_write(w,english ? "." : resumed ? "と話していましたね。" : "について話しましょう。");
        if (remark) {
            if (english) md_write(w," You just added ");
            else md_write(w,"今回は");
            write_discourse_reference(w,remark,english);
            md_write(w,english ? "." : "と付け加えました。");
        }
    } else if (!strcmp(act,"選択") || !strcmp(act,"活動")) {
        bool selected = !strcmp(act,"選択");
        if (english) md_write(w,selected ? "You mentioned " : "You said ");
        else if (selected) md_write(w,"先ほどの発言は");
        write_discourse_reference(w,statement,english);
        if (selected) md_write(w,english ? "." : "です。");
        else {
            const char *detail=string_field(j,frame,"返信焦点");
            if (detail) {
                md_write(w,english ? ". What would you like to tell me about " :
                                     "と話してくれましたね。");
                write_discourse_reference(w,detail,english);
                md_write(w,english ? "?" : "について、どんなことを話したいですか？");
            } else md_write(w,english ? ". Which part would you like to discuss?" :
                                       "と話してくれましたね。どのあたりをもう少し話したいですか？");
        }
    } else if (!strcmp(act,"相談")) {
        if (response) {
            if (english) {
                md_write(w,"You asked ");
                write_discourse_reference(w,question ? question : topic,english);
                md_write(w," about ");
                write_discourse_reference(w,topic,english);
                md_write(w,". You described the situation as ");
                write_discourse_reference(w,response,english);
                md_write(w,". What would you most like to change?");
            } else {
                write_discourse_reference(w,question ? question : topic,english);
                md_write(w,"という相談ですね。");
                write_discourse_reference(w,topic,english);
                md_write(w,"について、");
                write_discourse_reference(w,response,english);
                md_write(w,"という状況を受け取りました。まず何が変わるとよさそうですか？");
            }
        } else if (question) {
            if (english) {
                md_write(w,"You asked ");
                write_discourse_reference(w,question,english);
                md_write(w," about ");
                write_discourse_reference(w,topic,english);
                md_write(w,". Useful advice depends on the situation. Tell me about one recent example: what happened, and what would you like to change?");
            } else {
                write_discourse_reference(w,question,english);
                md_write(w,"という相談ですね。");
                write_discourse_reference(w,topic,english);
                md_write(w,"については状況によって答えが変わるので、最近の場面を一つ教えてください。何が起きて、どう変わるとよさそうですか？");
            }
        } else {
            if (english) md_write(w,"For ");
            write_discourse_reference(w,topic,english);
            md_write(w,english ? ", start with one recent situation. What happened, and what would you like to change?" :
                                "について、最近の場面を一つ選んでみましょう。何が起きて、どう変わるとよさそうですか？");
        }
    } else if (!strcmp(act,"焦点") && previous) {
        if (english) md_write(w,"For ");
        write_discourse_reference(w,topic,english);
        if (strcmp(topic,previous)) {
            md_write(w,english ? ", you previously mentioned " : "の相談で、先ほどの");
            write_discourse_reference(w,previous,english);
            md_write(w,english ? " and then " : "に続いて");
        } else md_write(w,english ? ", you mentioned " : "の中でも");
        write_discourse_reference(w,focus,english);
        md_write(w,english ? ". What happened in one specific situation?" :
                            "が気になっているのですね。具体的な場面を一つ教えてください。");
    } else return false;
    return w->ok;
}

static bool write_document_table_evidence(MdWriter *w,const MdJson *j,int evidence,bool english)
{
    if (!node_is(j,evidence,MD_JSON_ARRAY)) return false;
    for (int i=j->nodes[evidence].child;i>=0;i=j->nodes[i].next) {
        int ref=md_json_get(j,i,"参照"), projection=md_json_get(j,ref,"資料構造");
        const char *source=string_field(j,ref,"出所");
        const char *page=number_text(j,md_json_get(j,projection,"ページ"));
        const char *line=number_text(j,md_json_get(j,i,"行"));
        const char *excerpt=string_field(j,i,"本文");
        md_write(w,"\n");
        if (!write_source(w,j,ref,english)) return false;
        if (source && *source) {
            md_write(w," ");
            write_display(w,source,DISPLAY_INLINE,false);
        }
        if (page) {
            md_write(w,english ? " / page " : " / ページ ");
            md_write(w,page);
        }
        if (line) {
            md_write(w,english ? " / line " : " / 行 ");
            md_write(w,line);
        }
        int span=md_json_get(j,ref,"原文位置");
        if (span>=0) {
            md_write(w,english ? " / bytes " : " / バイト ");
            if (!write_byte_span(w,j,span)) return false;
        }
        if (excerpt && *excerpt) {
            md_write(w,"\n> ");
            write_display(w,excerpt,DISPLAY_QUOTATION,false);
        }
    }
    return w->ok;
}

static bool write_document_table_sum(MdWriter *w,const MdJson *j,int value,bool english)
{
    int condition=md_json_get(j,value,"資料条件"), columns=md_json_get(j,value,"指定列");
    const char *scope=string_field(j,value,"集計範囲"), *outcome=string_field(j,value,"集計結果");
    const char *field=string_field(j,condition,"項目"), *state=string_field(j,condition,"状態");
    if (!scope || !outcome || !field || !state || !node_is(j,columns,MD_JSON_ARRAY)) return false;
    int first=j->nodes[columns].child;
    if (first<0) return false;
    const char *filter_column=node_string(j,first), *amount_column=node_string(j,j->nodes[first].next);
    if (!filter_column || !amount_column) return false;
    bool filtered=!strcmp(scope,"資料条件による絞込");
    if (filtered!=(!strcmp(state,"確定")) || (!filtered && strcmp(scope,"条件なしの独立集計")))
        return false;
    if (filtered) {
        const char *filter=string_field(j,condition,"値");
        if (!filter || !*filter) return false;
        md_write(w,english ? "Filtered by " : "絞り込み条件 ");
        write_display(w,filter_column,DISPLAY_INLINE,false);
        md_write(w," = ");
        write_display(w,filter,DISPLAY_INLINE,false);
        md_write(w,english ? " (document field " : "（資料の項目 ");
        write_display(w,field,DISPLAY_INLINE,false);
        md_write(w,english ? ")" : "）");
    } else {
        static const struct { const char *state,*ja,*en; } reasons[]={
            {"競合","資料間で値が競合しています。","The documents give conflicting values."},
            {"読み取り不能","該当する資料を読み取れませんでした。","The relevant source could not be read."},
            {"項目なし","資料に該当項目の記載がありません。","The field does not appear in the documents."},
            {"資料なし","条件を確認できる資料がありません。","No source document is available for the condition."},
            {"項目未確定","資料の項目の値を確定できません。","The document field has no confirmed value."}
        };
        const char *why=NULL;
        for (size_t i=0;i<sizeof reasons/sizeof *reasons;++i) {
            if (strcmp(state,reasons[i].state)) continue;
            why=english ? reasons[i].en : reasons[i].ja;
            break;
        }
        if (!why) return false;
        md_write(w,english ? "Independent total across all attached rows.\nDocument field " :
                             "添付表全体の独立集計です。\n資料の項目 ");
        write_display(w,field,DISPLAY_INLINE,false);
        md_write(w,english ? ". " : "。");
        md_write(w,why);
    }

    md_write(w,"\n");
    if (!strcmp(outcome,"合計")) {
        md_write(w,english ? "Sum of " : "合計 ");
        write_display(w,amount_column,DISPLAY_INLINE,false);
        md_write(w," = ");
        if (!render_value(w,j,md_json_get(j,value,"合計"))) return false;
        const char *unit=string_field(j,value,"単位ID");
        if (unit) {
            md_write(w," ");
            write_display(w,md_knowledge_unit_symbol(unit),DISPLAY_INLINE,false);
        }
    } else if (!strcmp(outcome,"一致行なし")) {
        md_write(w,english ? "There are zero matching rows." : "一致する行は0件です。");
    } else if (!strcmp(outcome,"空欄のみ")) {
        md_write(w,english ? "The selected numeric column contains only blanks." :
                             "対象行の数値列は空欄だけです。");
    } else return false;

    static const struct { const char *key,*ja,*en; } counts[]={
        {"資料数","資料 ","Documents "},{"全行数","全行 ","All rows "},
        {"対象行数","対象行 ","Selected rows "},{"数値件数","数値 ","Numeric values "},
        {"空欄件数","空欄 ","Blanks "}
    };
    md_write(w,"\n");
    for (size_t i=0;i<sizeof counts/sizeof *counts;++i) {
        const char *count=number_text(j,md_json_get(j,value,counts[i].key));
        if (!count) return false;
        if (i) md_write(w,english ? ", " : "、");
        md_write(w,english ? counts[i].en : counts[i].ja);
        md_write(w,count);
    }
    return write_document_table_evidence(w,j,md_json_get(j,condition,"根拠"),english);
}

static bool write_block(MdWriter *w, const MdJson *j, int block, bool english, unsigned depth) {
    if (depth > MAX_BLOCK_DEPTH) return false;
    const char *type = string_field(j,block,"種別");
    if (!type) return false;
    const char *relation = string_field(j,md_json_get(j,block,"接続"),"関係");
    if (relation) {
        MdLanguageLink link = !strcmp(relation,"並列") ? MD_LANGUAGE_LINK_AND :
                              !strcmp(relation,"対比") ? MD_LANGUAGE_LINK_BUT :
                              !strcmp(relation,"順序") ? MD_LANGUAGE_LINK_THEN :
                              !strcmp(relation,"選言") ? MD_LANGUAGE_LINK_OR : MD_LANGUAGE_LINK_NONE;
        const char *word = md_language_link_word(link,english);
        const char *body = string_field(j,block,"本文");
        bool body_has_link = false;
        if (word && body) {
            size_t bytes = strlen(word);
            bool starts_with_word = !strncmp(body,word,bytes);
            if (english && !starts_with_word && body[0] == word[0]+('a'-'A'))
                starts_with_word = !strncmp(body+1,word+1,bytes-1u);
            if (starts_with_word) {
                const char *tail = body+bytes;
                body_has_link = !*tail || (english ? *tail == ' ' || *tail == ',' :
                                           !strncmp(tail,"、",strlen("、")));
            }
        }
        if (word && !body_has_link) {
            md_write(w,word);
            md_write(w,"\n");
        }
    }
    const char *certainty = string_field(j,block,"認識種別");
    if (!certainty) certainty = string_field(j,block,"確実性");
    if (certainty) {
        md_write(w,english ? "[" : "［");
        write_label(w,certainty,english,evidence_labels,sizeof(evidence_labels) / sizeof(*evidence_labels));
        md_write(w,english ? "] " : "］");
    }
    if (!strcmp(type,"創作")) {
        const char *text=string_field(j,block,english ? "英語本文" : "本文");
        if (!text) return false;
        write_display(w,text,DISPLAY_PROSE,false);
        return w->ok;
    }
    if (!strcmp(type,"会話")) return write_discourse(w,j,block,english);
    if (!strcmp(type,"主体記憶")) {
        const char *outcome=string_field(j,block,"判定"), *source=string_field(j,block,"根拠会話");
        if(!outcome)return false;
        if(!source) {
            int share=md_json_get(j,block,"共有");
            if(share<0)return false;
            bool enabled=j->nodes[share].kind==MD_JSON_TRUE;
            md_write(w,english ? (enabled?"Cross-conversation memory is enabled.":"Cross-conversation memory is disabled.") :
                                  (enabled?"会話をまたぐ記憶はオンです。":"会話をまたぐ記憶はオフです。"));
        } else {
            const char *subject=string_field(j,block,"主語"),*object=string_field(j,block,"対象");
            if(!subject||!object)return false;
            int neg=md_json_get(j,block,"否定");
            if(neg<0)return false;
            bool negative=j->nodes[neg].kind==MD_JSON_TRUE;
            md_write(w,english ? "Recorded premise (" : "記録された前提（");md_write(w,source);
            md_write(w,english ? ") " : "）「");md_write(w,subject);
            md_write(w,english ? (negative?" is not ":" is ") : "は");md_write(w,object);
            if(!english)md_write(w,negative ? "ではない」" : "である」");
            md_write(w,!strcmp(outcome,"ACTOR_MEMORY_REFUTED") ? (english?" — contradicted.":"と矛盾します。") :
                       !strcmp(outcome,"ACTOR_MEMORY_SUPPORTED") ? (english?" — supported.":"を支持します。") :
                       !strcmp(outcome,"ACTOR_MEMORY_CORRECTED") ? (english?" — corrected.":"を訂正しました。") :
                       (english?" — recorded.":"を記録しました。"));
        }
        return w->ok;
    }
    if (!strcmp(type,"文") || !strcmp(type,"部分文")) {
        const char *text = english ? string_field(j,block,"英語本文") : NULL;
        if (!text) text = string_field(j,block,"本文");
        if (!text) return false;
        if (!strcmp(type,"部分文")) md_write(w,english ? "[Partial translation] " : "［部分訳］ ");
        write_display(w,text,DISPLAY_PROSE,false);
        if (!write_language_term_groups(w,j,block,english)) return false;
        return w->ok;
    }
    if (!strcmp(type,"ラベル")) {
        const char *label = string_field(j,block,"値");
        if (!label) return false;
        write_label(w,label,english,table_labels,sizeof(table_labels)/sizeof(*table_labels));
        return w->ok;
    }
    if (!strcmp(type,"値")) {
        int value = md_json_get(j,block,"値"), query = md_json_get(j,block,"知識照会");
        if (query >= 0) return render_knowledge_value(w,j,query,value,english);
        const char *value_type = string_field(j,value,"種別");
        if (value_type && !strcmp(value_type,"真偽")) {
            int flag=md_json_get(j,value,"値");
            if (!node_is(j,flag,MD_JSON_TRUE) && !node_is(j,flag,MD_JSON_FALSE)) return false;
            bool yes=node_is(j,flag,MD_JSON_TRUE);
            md_write(w,english ? (yes ? "true" : "false") : (yes ? "真" : "偽"));
            return w->ok;
        }
        return value_type && !strcmp(value_type,"数量") ? render_quantity(w,j,block,value,english) :
                                                         render_value(w,j,value);
    }
    if (!strcmp(type,"式")) return write_equation(w,j,block,english);
    if (!strcmp(type,"条件")) return write_condition(w,j,block,english);
    if (!strcmp(type,"命題")) return write_proposition(w,j,block,english);
    if (!strcmp(type,"出典")) return write_source(w,j,block,english);
    if (!strcmp(type,"出典定義") || !strcmp(type,"出典引用")) {
        bool cite=!strcmp(type,"出典引用");
        int entry=cite ? md_json_get(j,block,"採用箇所") : block;
        const char *kind=string_field(j,entry,"種別");
        if (cite && kind && !strcmp(kind,"引用")) return write_quote(w,j,entry,english);
        const char *passage=string_field(j,entry,"本文"), *source=string_field(j,entry,"出所");
        const char *title=string_field(j,entry,"見出し"), *date=string_field(j,entry,"取得時点");
        if (!passage || !source || !title || !date) return false;
        if (cite) md_write(w,english ? "\"" : "「");
        write_display(w,passage,DISPLAY_INLINE,false);
        if (cite) md_write(w,english ? "\"" : "」");
        md_write(w,english ? "\nSource: " : "\n出典　");write_display(w,title,DISPLAY_INLINE,false);
        md_write(w," (");write_display(w,date,DISPLAY_INLINE,false);md_write(w,") ");
        write_display(w,source,DISPLAY_INLINE,false);
        return w->ok;
    }
    if (!strcmp(type,"引用")) return write_quote(w,j,block,english);
    if (!strcmp(type,"未変換")) {
        md_write(w,english ? "Source passage left unresolved\n" : "変換できなかった原文\n");
        int original = md_json_get(j,block,"原文");
        return write_quote(w,j,original,english);
    }
    if (!strcmp(type,"JSON")) {
        int value = md_json_get(j,block,"値");
        if (value<0) return false;
        if (node_is(j,value,MD_JSON_OBJECT) || node_is(j,value,MD_JSON_ARRAY)) {
            if (md_json_get(j,value,"資料条件")>=0 && md_json_get(j,value,"集計範囲")>=0)
                return write_document_table_sum(w,j,value,english);
            int artifact = md_json_get(j,value,"成果資材");
            if (artifact >= 0) {
                const char *format = string_field(j,artifact,"形式");
                const char *bytes = number_text(j,md_json_get(j,artifact,"バイト数"));
                const char *hash = string_field(j,artifact,"SHA256");
                if (!format || !bytes || !hash) return false;
                const char *status = string_field(j,value,"実行状態");
                if (status) { md_write(w,status); md_write(w,"\n"); }
                md_write(w,format);
                md_write(w,english ? " artifact (" : " の成果物（");
                md_write(w,bytes);
                md_write(w,english ? " bytes)\nSHA-256 " : " バイト）\nSHA-256 ");
                md_write(w,hash);
                md_write(w,english ? "\nUse 'Save the result' to save it to an authorized outbox." :
                                     "\n許可済みの保存先へ出力するには「この結果を保存して」と入力してください。");
            } else md_write_json(w,j,value);
        } else md_write_json(w,j,value);
        return w->ok;
    }
    if (!strcmp(type,"一覧")) return write_sequence(w,j,md_json_get(j,block,"項目"),english,true,depth + 1);
    if (!strcmp(type,"表")) return write_table(w,j,block,english,depth + 1);
    return false;
}

static bool display_limit(const MdJson *j, int body, size_t *limit) {
    *limit = TEXT_CAP - 1;
    int node = md_json_get(j,md_json_get(j,body,"表示制約"),"最大バイト");
    if (node < 0) return true;
    const char *text = number_text(j,node);
    if (!text) return false;
    size_t value = 0;
    for (; *text; ++text) {
        size_t digit = (size_t)(*text - '0');
        if (value > (*limit - digit) / 10) return true;
        value = value * 10 + digit;
    }
    *limit = value;
    return true;
}

static bool write_news(MdWriter *w, const MdJson *j, int blocks, bool english)
{
    int block = node_is(j,blocks,MD_JSON_ARRAY) ? j->nodes[blocks].child : -1;
    int value = md_json_get(j,block,"値"), articles = md_json_get(j,value,"記事");
    if (block < 0 || j->nodes[block].next >= 0 || !node_is(j,articles,MD_JSON_ARRAY) ||
        j->nodes[articles].child < 0) return false;
    unsigned number = 0;
    for (int i = j->nodes[articles].child; i >= 0; i = j->nodes[i].next) {
        int excerpt = md_json_get(j,i,"本文抜粋");
        const char *published = string_field(j,i,"掲載日時"), *source = string_field(j,excerpt,"出所");
        const char *text = string_field(j,excerpt,"本文");
        if (!published || !source || !text) return false;
        char label[20];
        int n = snprintf(label,sizeof label,"%u. ",++number);
        if (n <= 0 || (size_t)n >= sizeof label) return false;
        if (number > 1u) md_write(w,"\n\n");
        md_write(w,label);
        write_display(w,text,DISPLAY_QUOTATION,false);
        md_write(w,english ? "\n   Published " : "\n   掲載 ");
        write_display(w,published,DISPLAY_INLINE,false);
        md_write(w,"  ");
        write_display(w,source,DISPLAY_INLINE,false);
    }
    return w->ok;
}

static bool write_field_review(MdWriter *w,const MdJson *j,int blocks,bool english);

static bool write_code_repair(MdWriter *w,const MdJson *j,int blocks,bool english)
{
    int b=node_is(j,blocks,MD_JSON_ARRAY) ? j->nodes[blocks].child : -1;
    int data=md_json_get(j,b,"値"), result=md_json_get(j,data,"結果");
    int after=md_json_get(j,md_json_get(j,data,"検算"),"修正後");
    const char *old=string_field(j,result,"元比較"), *replacement=string_field(j,result,"修正比較");
    const char *code=string_field(j,result,"コード"), *line=number_text(j,md_json_get(j,result,"行"));
    if (!code || !old || !replacement || !line || !node_is(j,after,MD_JSON_ARRAY)) return false;
    unsigned count=0;
    for (int i=j->nodes[after].child;i>=0;i=j->nodes[i].next) ++count;
    if (!count) return false;
    char summary[240];
    int written=snprintf(summary,sizeof summary,english ?
        "Line %s: change %s to %s. All %u supplied cases passed after the change.\n\n" :
        "%s行目の比較を %s から %s に変更すると、指定された試験%u件すべてに合格します。\n\n",
        line,old,replacement,count);
    if (written<0 || (size_t)written>=sizeof summary) return false;
    md_write(w,summary);
    write_display(w,code,DISPLAY_CODE,false);
    return w->ok;
}

static bool write_purpose_review(MdWriter *w, const MdJson *j, int blocks, bool english) {
    int block = node_is(j,blocks,MD_JSON_ARRAY) ? j->nodes[blocks].child : -1;
    int value = md_json_get(j,block,"値"), docs = md_json_get(j,value,"資料");
    const char *purpose = string_field(j,value,"用途"), *query = string_field(j,value,"検索語");
    if (block < 0 || j->nodes[block].next >= 0 || !purpose || !query ||
        !node_is(j,docs,MD_JSON_ARRAY) || j->nodes[docs].child < 0) return false;
    md_write(w,english ? "Profile " : "用途 ");
    write_display(w,purpose,DISPLAY_INLINE,false);
    if (*query) {
        md_write(w,english ? " — search for " : "　検索語 ");
        write_display(w,query,DISPLAY_INLINE,false);
    }
    for (int doc = j->nodes[docs].child; doc >= 0; doc = j->nodes[doc].next) {
        int excerpts = md_json_get(j,doc,"抜粋"), more = md_json_get(j,doc,"続き");
        md_write(w,"\n\n");
        if (!write_source(w,j,doc,english) || !node_is(j,excerpts,MD_JSON_ARRAY) ||
            (!node_is(j,more,MD_JSON_TRUE) && !node_is(j,more,MD_JSON_FALSE))) return false;
        if (j->nodes[excerpts].child < 0)
            md_write(w,english ? "\nNo matching passages." : "\n該当する箇所はありません。");
        for (int item = j->nodes[excerpts].child; item >= 0; item = j->nodes[item].next) {
            const char *line = number_text(j,md_json_get(j,item,"行"));
            const char *text = string_field(j,item,"本文");
            if (!line || !text) return false;
            md_write(w,english ? "\nLine " : "\n");
            md_write(w,line);
            md_write(w,english ? ", bytes " : " 行目、原文バイト ");
            if (!write_byte_span(w,j,item)) return false;
            md_write(w,"\n");
            write_display(w,text,DISPLAY_QUOTATION,false);
        }
        if (node_is(j,more,MD_JSON_TRUE))
            md_write(w,english ? "\nAdditional passages omitted." : "\nこのほかにも該当する箇所があります。");
    }
    return w->ok;
}

static bool write_choice_citation(MdWriter *w,const MdJson *j,int evidence)
{
    const char *citation=string_field(j,evidence,"出所");
    const char *id=string_field(j,evidence,"資料ID");
    if (!id) return false;
    write_display(w,citation ? citation : id,DISPLAY_INLINE,false);
    return w->ok;
}

static bool write_choice_proof(MdWriter *w,const MdJson *j,int evidence)
{
    int facts=md_json_get(j,evidence,"関係根拠");
    if (facts<0) return write_choice_citation(w,j,evidence);
    if (!node_is(j,facts,MD_JSON_ARRAY) || j->nodes[facts].child<0) return false;
    for (int fact=j->nodes[facts].child;fact>=0;fact=j->nodes[fact].next) {
        if (fact!=j->nodes[facts].child) md_write(w,", ");
        if (!write_choice_citation(w,j,fact)) return false;
    }
    return w->ok;
}

static bool write_independent_sources(MdWriter *w,const MdJson *j,int candidates,bool english)
{
    if (!node_is(j,candidates,MD_JSON_ARRAY)) return false;
    for (int c=j->nodes[candidates].child;c>=0;c=j->nodes[c].next) {
        const char *label=string_field(j,c,"記号");
        const char *count=number_text(j,md_json_get(j,c,"独立支持数"));
        int documents=md_json_get(j,c,"独立根拠"), opposite=md_json_get(j,c,"反証");
        if (!label || !count) return false;
        md_write(w,"\n");
        if (documents>=0) {
            if (!node_is(j,documents,MD_JSON_ARRAY) || j->nodes[documents].child<0) return false;
            md_write(w,english ? "Direct support " : "直接支持 ");
            write_display(w,label,DISPLAY_INLINE,false);
            md_write(w," ("); md_write(w,count); md_write(w,english ? " sources) " : " 件) ");
            for (int doc=j->nodes[documents].child;doc>=0;doc=j->nodes[doc].next) {
                if (doc!=j->nodes[documents].child) md_write(w,", ");
                if (!write_choice_citation(w,j,doc)) return false;
            }
        } else if (opposite<0) {
            md_write(w,english ? "Unconfirmed " : "未確認 ");
            write_display(w,label,DISPLAY_INLINE,false);
        }
        if (opposite>=0) {
            if (documents>=0) md_write(w,"\n");
            md_write(w,english ? "Refutation " : "反証 ");
            write_display(w,label,DISPLAY_INLINE,false);
            md_write(w," ");
            if (!write_choice_proof(w,j,opposite)) return false;
        }
    }
    return w->ok;
}

static bool write_evidence_choice(MdWriter *w,const MdJson *j,int body,int blocks,bool english)
{
    int block=node_is(j,blocks,MD_JSON_ARRAY) ? j->nodes[blocks].child : -1;
    int result=md_json_get(j,block,"値");
    const char *label=string_field(j,result,"選択"), *option=string_field(j,result,"選択肢");
    int saved=md_json_get(j,body,"選択問題"), candidates=md_json_get(j,saved,"候補");
    if (!label || !option || !node_is(j,candidates,MD_JSON_ARRAY)) return false;
    md_write(w,label);
    md_write(w,") ");
    write_display(w,option,DISPLAY_QUOTATION,false);
    const char *mode=string_field(j,saved,"候補判定");
    if (mode && !strcmp(mode,"独立資料")) return write_independent_sources(w,j,candidates,english);
    for (int c=j->nodes[candidates].child;c>=0;c=j->nodes[c].next) {
        const char *candidate=string_field(j,c,"記号");
        if (!candidate) return false;
        bool selected=!strcmp(label,candidate);
        int evidence=md_json_get(j,c,selected ? "支持" : "反証");
        md_write(w,"\n");
        if (evidence<0 && !selected && mode && !strcmp(mode,"関係")) {
            md_write(w,english ? "Unconfirmed " : "未確認 ");
            write_display(w,candidate,DISPLAY_INLINE,false);
            continue;
        }
        md_write(w,english ? (selected ? "Support " : "Refutation ") : (selected ? "支持 " : "反証 "));
        write_display(w,candidate,DISPLAY_INLINE,false);
        md_write(w," ");
        if (!write_choice_proof(w,j,evidence)) return false;
    }
    return w->ok;
}

static bool write_algebra_root(MdWriter *w,const MdJson *j,int root)
{
    const char *form=string_field(j,root,"表示");
    if (!form) return false;
    if (!strcmp(form,"RATIONAL")) return render_value(w,j,md_json_get(j,root,"値"));
    bool complex=!strcmp(form,"COMPLEX");
    if (!complex && strcmp(form,"RADICAL")) return false;
    int sign_node=md_json_get(j,root,"符号");
    if (!node_is(j,sign_node,MD_JSON_NUMBER)) return false;
    const char *sign=j->nodes[sign_node].text;
    if (strcmp(sign,"-1") && strcmp(sign,"1")) return false;
    md_write(w,"(");
    if (!render_value(w,j,md_json_get(j,root,"分子中心"))) return false;
    md_write(w,sign[0]=='-' ? " − " : " + ");
    if (complex) md_write(w,"i");
    md_write(w,"√(");
    if (!render_value(w,j,md_json_get(j,root,"根号内"))) return false;
    md_write(w,")) / (");
    if (!render_value(w,j,md_json_get(j,root,"分母"))) return false;
    md_write(w,")");
    return w->ok;
}

static bool write_algebra(MdWriter *w,const MdJson *j,int body,int blocks,bool english)
{
    int proof=md_json_get(j,body,"計算根拠"), result=md_json_get(j,body,"成果");
    bool detailed=proof<0;
    if (detailed) {
        if (!node_is(j,blocks,MD_JSON_ARRAY) || j->nodes[blocks].child<0) return false;
        int expanded=md_json_get(j,j->nodes[blocks].child,"値");
        result=md_json_get(j,expanded,"結果");
        proof=md_json_get(j,expanded,"計算根拠");
    }
    const char *operation=string_field(j,proof,"演算");
    if (!operation) return false;
    if (!strcmp(operation,"evaluate")) {
        if (!render_value(w,j,result)) return false;
        int terms=md_json_get(j,proof,"項");
        if (!node_is(j,terms,MD_JSON_ARRAY)) return false;
        if (detailed && j->nodes[terms].child>=0) {
            md_write(w,english ? "\nContributions by term" : "\n項ごとの寄与");
            for (int term=j->nodes[terms].child;term>=0;term=j->nodes[term].next) {
                md_write(w,"\n");
                if (!render_value(w,j,md_json_get(j,term,"係数"))) return false;
                md_write(w," × (");
                if (!render_value(w,j,md_json_get(j,term,"単項値"))) return false;
                md_write(w,") = ");
                if (!render_value(w,j,md_json_get(j,term,"寄与"))) return false;
            }
        }
    } else if (!strcmp(operation,"solve-linear") || !strcmp(operation,"solve-quadratic")) {
        int roots=md_json_get(j,proof,"解");
        if (!node_is(j,roots,MD_JSON_ARRAY)) return false;
        int first=j->nodes[roots].child;
        if (first<0) {
            const char *type=string_field(j,proof,"解の種類");
            if (!type) return false;
            if (strstr(type,"ALL_REAL") || strstr(type,"INFINITE") || !strcmp(type,"IDENTITY"))
                md_write(w,english ? "All real values are solutions." : "すべての実数が解です。");
            else md_write(w,english ? "There is no solution." : "解はありません。");
        }
        for (int root=first;root>=0;root=j->nodes[root].next) {
            if (root!=first) md_write(w,", ");
            if (!write_algebra_root(w,j,root)) return false;
            const char *multiplicity=number_text(j,md_json_get(j,root,"重複度"));
            if (multiplicity && strcmp(multiplicity,"1")) {
                md_write(w,english ? " (multiplicity " : "（重複度 ");
                md_write(w,multiplicity);
                md_write(w,english ? ")" : "）");
            }
        }
        int discriminant=md_json_get(j,proof,"判別式");
        if (detailed && discriminant>=0) {
            md_write(w,english ? "\nDiscriminant " : "\n判別式 ");
            if (!render_value(w,j,discriminant)) return false;
        }
    } else {
        const char *formula=string_field(j,proof,"標準式");
        if (!formula) return false;
        write_display(w,formula,DISPLAY_INLINE,false);
        if (!strcmp(operation,"integrate")) {
            const char *variable=string_field(j,proof,"対象変数");
            if (!variable) return false;
            md_write(w,english ? " + C  (C is independent of " : " + C（Cは ");
            write_display(w,variable,DISPLAY_INLINE,false);
            md_write(w,english ? ")" : " に依存しない任意項）");
        }
    }
    if (detailed)
        md_write(w,english ? "\nRecomputed from the saved input." : "\n保存した入力から再計算しました。");
    return w->ok;
}

static bool write_math_report_reference(MdWriter *w,const MdJson *j,int value,int reference,
                                        const char *judgment,bool english)
{
    if (!judgment) return false;
    int result=md_json_get(j,value,"結果");
    if (result>=0) {
        if (string_field(j,result,"種別")) {
            if (!render_value(w,j,result)) return false;
        } else md_write_json(w,j,result);
        md_write(w,"\n");
    }
    md_write(w,english ? "The exact result and verification are available in the saved report. Read it with --read-binary-result " :
                         "厳密な結果と検算を記録しました。取得するには --read-binary-result ");
    md_write(w,judgment);
    const char *bytes=number_text(j,md_json_get(j,reference,"バイト数"));
    if (bytes) {
        md_write(w," (");
        md_write(w,bytes);
        md_write(w,english ? " bytes)" : " バイト)");
    }
    return w->ok;
}

static bool write_table_join(MdWriter *w,const MdJson *j,int value,int reference,
                             const char *judgment,bool english)
{
    const char *matched=number_text(j,md_json_get(j,value,"件数"));
    const char *left=number_text(j,md_json_get(j,value,"左未一致件数"));
    const char *right=number_text(j,md_json_get(j,value,"右未一致件数"));
    if (!matched || !left || !right) return false;
    if (english) {
        md_write(w,"Matched rows: ");
        md_write(w,matched);
        md_write(w,". Unmatched rows: ");
        md_write(w,left);
        md_write(w," left, ");
        md_write(w,right);
        md_write(w," right.");
    } else {
        md_write(w,matched);
        md_write(w,"行を結合しました。未一致は左に");
        md_write(w,left);
        md_write(w,"行、右に");
        md_write(w,right);
        md_write(w,"行あります。");
    }
    if (md_json_get(j,value,"結合方法")>=0) {
        md_write(w,english ? "\nThe join compares the decoded text in the selected key columns." :
                             "\n左右の指定列で、復号した文字列が等しい行を結合しています。");
    }
    if (reference>=0) {
        if (!judgment) return false;
        md_write(w,english ? "\nRead the table and source evidence with --read-binary-result " :
                             "\n結合表と原文の根拠を取得するには --read-binary-result ");
        md_write(w,judgment);
    } else {
        int report=md_json_get(j,value,"報告");
        int table=md_json_get(j,report>=0 ? report : value,"表");
        if (table>=0) {
            md_write(w,"\n");
            md_write_json(w,j,table);
        }
        if (report>=0) {
            struct JoinSection { const char *field, *ja, *en; } sections[]={
                {"結合元行","結合した元のデータ行（0から数えます）", "Matched source data rows (starting at 0)"},
                {"左のみ","左の未一致キー","Unmatched keys on the left"},
                {"右のみ","右の未一致キー","Unmatched keys on the right"}
            };
            for (size_t i=0; i<sizeof sections/sizeof *sections && w->ok; ++i) {
                int entries=md_json_get(j,report,sections[i].field);
                if (!node_is(j,entries,MD_JSON_ARRAY) || j->nodes[entries].child<0) continue;
                md_write(w,"\n");
                md_write(w,english ? sections[i].en : sections[i].ja);
                md_write(w,"\n");
                if (!i) md_write_json(w,j,entries);
                else {
                    for (int item=j->nodes[entries].child; item>=0 && w->ok; item=j->nodes[item].next) {
                        if (item!=j->nodes[entries].child) md_write(w,", ");
                        md_write_json(w,j,md_json_get(j,item,"キー"));
                    }
                }
            }
        }
    }
    return w->ok;
}

static bool write_table_group_maximum(MdWriter *w,const MdJson *j,int value,bool english)
{
    int keys=md_json_get(j,value,"首位キー"), maximum=md_json_get(j,value,"最高平均");
    if (!node_is(j,keys,MD_JSON_ARRAY) || j->nodes[keys].child<0) return false;
    md_write(w,english ? "The groups with the highest mean are " : "平均値が最も高いグループは");
    int first=j->nodes[keys].child;
    for (int key=first;key>=0;key=j->nodes[key].next) {
        if (!node_is(j,key,MD_JSON_STRING)) return false;
        if (key!=first) md_write(w,english ? ", " : "、");
        const MdJsonNode *label=&j->nodes[key];
        if (strlen(label->text)!=label->text_len) md_write_json(w,j,key);
        else write_discourse_reference(w,label->text,english);
    }
    md_write(w,english ? ". The mean is " : "です。平均値は");
    if (!render_value(w,j,maximum)) return false;
    const char *unit=string_field(j,value,"単位ID");
    if (unit) {
        md_write(w," ");
        write_display(w,unit,DISPLAY_INLINE,false);
    }
    md_write(w,english ? "." : "です。");
    return w->ok;
}

static bool write_science_amount(MdWriter *w,const MdJson *j,int amount);

static bool write_science_result_value(MdWriter *w,const MdJson *j,int value)
{
    if (value<0) return false;
    if (node_is(j,value,MD_JSON_ARRAY)) {
        md_write(w,"[");
        for (int c=j->nodes[value].child;c>=0;c=j->nodes[c].next) {
            if (c!=j->nodes[value].child) md_write(w,", ");
            if (!write_science_result_value(w,j,c)) return false;
        }
        md_write(w,"]");
    } else if (node_is(j,value,MD_JSON_STRING)) {
        const char *text=node_string(j,value);
        if (!text) return false;
        write_display(w,text,DISPLAY_INLINE,false);
    } else if (string_field(j,value,"種別")) {
        const char *unit=string_field(j,value,"単位ID");
        if (unit && !strcmp(unit,"unit.one")) return render_value(w,j,md_json_get(j,value,"値"));
        return write_science_amount(w,j,value);
    } else {
        md_write_json(w,j,value);
    }
    return w->ok;
}

static bool write_science_result(MdWriter *w,const MdJson *j,int value,bool english)
{
    const char *field=string_field(j,value,"結果項目");
    int result=md_json_get(j,value,"結果");
    int selected=field ? md_json_get(j,result,field) : -1;
    if (selected<0) return false;
    write_display(w,field,DISPLAY_INLINE,false);
    md_write(w," ");
    if (!write_science_result_value(w,j,selected)) return false;

    static const LocalLabel labels[]={
        {"適用条件","Conditions"}, {"前提","Assumptions"},
        {"出力尺度","Scale"}, {"比の順序","Ratio order"},
        {"近似条件","Approximation"}, {"入力精度","Input precision"}, {"精度","Precision"}
    };
    for (size_t i=0;i<sizeof labels/sizeof *labels;++i) {
        const char *condition=string_field(j,result,labels[i].meaning);
        if (!condition || !*condition) continue;
        md_write(w,"\n");
        md_write(w,english ? labels[i].en : labels[i].meaning);
        md_write(w," ");
        write_display(w,condition,DISPLAY_INLINE,false);
    }
    int evidence=md_json_get(j,value,"検算");
    if (node_is(j,evidence,MD_JSON_ARRAY)) {
        for (int i=j->nodes[evidence].child;i>=0;i=j->nodes[i].next) {
            const char *source=string_field(j,i,"出所");
            if (!source) source=string_field(j,i,"URL");
            if (!source || !*source) continue;
            md_write(w,english ? "\nSource " : "\n出典 ");
            write_display(w,source,DISPLAY_INLINE,false);
        }
    }
    int origin=md_json_get(j,value,"根拠");
    const char *source=string_field(j,origin,"出所");
    if (!source) source=string_field(j,origin,"資料ID");
    if (source && *source) {
        md_write(w,english ? "\nInput reference " : "\n入力の参照 ");
        write_display(w,source,DISPLAY_INLINE,false);
    }
    return w->ok;
}

static char *render_blocks(const MdJson *j, int body, int blocks, const char *state, bool english) {
    char text[TEXT_CAP] = "";
    MdWriter w = {text,0,sizeof(text),true};
    size_t limit;
    if (!display_limit(j,body,&limit)) return NULL;
    if (strcmp(state,"回答確定") && strcmp(state,"応答")) {
        md_write(&w,english ? "Status: " : "状態：");
        write_label(&w,state,english,result_states,sizeof(result_states) / sizeof(*result_states));
        md_write(&w,"\n");
    }
    const char *id = string_field(j,md_json_get(j,body,"専門能力"),"識別");
    int first=node_is(j,blocks,MD_JSON_ARRAY) ? j->nodes[blocks].child : -1;
    int value=md_json_get(j,first,"値");
    bool source_incomplete=node_is(j,md_json_get(j,body,"元成果未完了"),MD_JSON_TRUE);
    if (source_incomplete)
        md_write(&w,english ?
            "The source result is incomplete. The following extraction uses only content shown in that result; unshown content remains unverified.\n\n" :
            "元の結果は未完了です。以下はその結果で表示された範囲だけからの抽出で、未表示部分は未確認です。\n\n");
    int reference=md_json_get(j,value,"記録参照");
    const char *judgment=string_field(j,value,"元判断");
    if (reference<0) {
        reference=md_json_get(j,value,"記録出力");
        judgment=string_field(j,0,"識別");
    }
    const char *name=string_field(j,reference,"名称");
    bool valid;
    if (name && !strcmp(name,"math-report.jsonl"))
        valid=write_math_report_reference(&w,j,value,reference,judgment,english);
    else if (id && !strcmp(id,"json-table-inner-join"))
        valid=write_table_join(&w,j,value,reference,judgment,english);
    else if (id && !strcmp(id,"table-group-mean-maximum"))
        valid=write_table_group_maximum(&w,j,value,english);
    else if (id && !strcmp(id,"dated-news-evidence")) valid = write_news(&w,j,blocks,english);
    else if (id && !strcmp(id,"short-notice-translation")) {
        int block=node_is(j,blocks,MD_JSON_ARRAY)?j->nodes[blocks].child:-1;
        const char *translation=string_field(j,md_json_get(j,block,"値"),"訳文");
        valid=translation!=NULL;
        if(valid) write_display(&w,translation,DISPLAY_QUOTATION,false);
    }
    else if (id && !strcmp(id,"document-field-review")) valid = write_field_review(&w,j,blocks,english);
    else if (id && !strcmp(id,"document-guidance-comparison"))
        valid=write_guidance_comparison(&w,j,blocks,english);
    else if (id && !strcmp(id,"exact-scientific-model") && string_field(j,value,"結果項目")) {
        MdWriter projected=w;
        if (write_science_result(&projected,j,value,english)) {
            w=projected;
            valid=true;
        } else {
            w.buf[w.len]='\0';
            valid=write_sequence(&w,j,blocks,english,false,0);
        }
    }
    else if (id && !strcmp(id,"evidence-choice") &&
             node_is(j,md_json_get(j,body,"選択問題"),MD_JSON_OBJECT))
        valid=write_evidence_choice(&w,j,body,blocks,english);
    else if (id && !strcmp(id,"finite-function-boundary-repair")) valid = write_code_repair(&w,j,blocks,english);
    else if (id && !strcmp(id,"purpose-document-review")) valid = write_purpose_review(&w,j,blocks,english);
    else if (id && !strcmp(id,"exact-polynomial-algebra")) valid = write_algebra(&w,j,body,blocks,english);
    else valid = write_sequence(&w,j,blocks,english,false,0);
    const char *selection = string_field(j,body,"選択範囲");
    int one = node_is(j,blocks,MD_JSON_ARRAY) ? j->nodes[blocks].child : -1;
    const char *type = string_field(j,one,"種別");
    bool json = type && !strcmp(type,"JSON") && j->nodes[one].next < 0;
    if (!source_incomplete && !json && selection && !strcmp(selection,"一部"))
        md_write(&w,english ? "\nSelected passages from the source." : "\n資料から選んだ箇所を示しています。");
    if (!w.ok || w.len > limit)
        return md_copy(english ? "The complete result does not fit the text limit." :
                                 "意味と根拠を保ったまま指定の表示上限には収まりません。");
    return valid ? md_copy(text) : NULL;
}



typedef struct {
    const char *generation, *evidence, *original, *english;
} LocalizedDefinition;

static const LocalizedDefinition localized_definitions[] = {
#include "../../data/knowledge/presentation_en.inc"
};

static const char *lookup_definition(const char *generation, const char *evidence,
                                     const char *original) {
    if (!evidence) return NULL;
    for (size_t i = 0; i < sizeof localized_definitions / sizeof *localized_definitions; ++i) {
        const LocalizedDefinition *row = &localized_definitions[i];
        if (!strcmp(row->generation,generation) && !strcmp(row->evidence,evidence) &&
            !strcmp(row->original,original)) return row->english;
    }
    return NULL;
}

static const char *english_definition(const MdJson *j, int query, const char *original) {
    const char *generation = string_field(j,query,"知識世代");
    int candidates = md_json_get(j,query,"候補");
    if (!generation || !node_is(j,candidates,MD_JSON_ARRAY)) return NULL;
    const char *selected = NULL;
    for (int i = j->nodes[candidates].child; i >= 0; i = j->nodes[i].next) {
        const char *applies = string_field(j,i,"適用");
        if (!applies || strcmp(applies,"適用")) continue;
        const char *text = lookup_definition(generation,string_field(j,i,"識別"),original);
        if (!text || (selected && strcmp(selected,text))) return NULL;
        selected = text;
    }
    return selected;
}

static void write_knowledge_notes(MdWriter *w, const MdJson *j, int query, bool english) {
    if (english) return;
    int candidates=md_json_get(j,query,"候補");
    if (!node_is(j,candidates,MD_JSON_ARRAY)) return;
    for (int i=j->nodes[candidates].child;i>=0;i=j->nodes[i].next) {
        const char *applies=string_field(j,i,"適用");
        const char *note=string_field(j,i,"適用注記");
        if (!applies || strcmp(applies,"適用") || !note || !*note) continue;
        bool duplicate=false;
        for (int p=j->nodes[candidates].child;p>=0 && p!=i;p=j->nodes[p].next) {
            const char *prior_applies=string_field(j,p,"適用");
            const char *prior_note=string_field(j,p,"適用注記");
            if (prior_applies && !strcmp(prior_applies,"適用") && prior_note && !strcmp(prior_note,note)) {
                duplicate=true;
                break;
            }
        }
        if (duplicate) continue;
        md_write(w,"\n補足: ");
        write_display(w,note,DISPLAY_PROSE,false);
    }
}

static bool render_knowledge_value(MdWriter *w, const MdJson *j, int query, int value,
                                   bool english) {
    const char *type = string_field(j,value,"種別");
    if (type && !strcmp(type,"一覧")) {
        const char *relation=string_field(j,query,"関係ID");
        if (relation && !strcmp(relation,"part-of"))
            md_write(w,english ? "The documented components are:\n" : "資料に基づく構成要素は次のとおりです。\n");
        return write_sequence(w,j,md_json_get(j,value,"項目"),english,true,0);
    }
    if (!english || !type || strcmp(type,"定義")) {
        if (!render_value(w,j,value)) return false;
        write_knowledge_notes(w,j,query,english);
        return w->ok;
    }
    const char *original = string_field(j,value,"値");
    if (!original) return false;
    const char *localized = english_definition(j,query,original);
    if (!localized) md_write(w,"[Original definition. English display unavailable.] ");
    write_display(w,localized ? localized : original,DISPLAY_INLINE,false);
    return w->ok;
}


static bool write_knowledge_sources(MdWriter *w, const MdJson *j, int sources, int shown, bool english) {
    if (!node_is(j,sources,MD_JSON_ARRAY)) return false;
    for (int i = j->nodes[sources].child; i >= 0; i = j->nodes[i].next) {
        const char *applies = string_field(j,i,"適用");
        if (!applies || strcmp(applies,"適用")) continue;
        int citation = md_json_get(j,i,"出所");
        const char *location = string_field(j,citation,"箇所"), *url = string_field(j,citation,"URL");
        if (!url) return false;
        bool duplicate = false;
        for (int p = shown < 0 ? -1 : j->nodes[shown].child; p >= 0; p = j->nodes[p].next) {
            const char *status = string_field(j,p,"適用");
            int earlier = md_json_get(j,p,"出所");
            const char *prior_url = string_field(j,earlier,"URL"), *prior_location = string_field(j,earlier,"箇所");
            if (status && !strcmp(status,"適用") && prior_url && !strcmp(url,prior_url) &&
                ((!location && !prior_location) || (location && prior_location && !strcmp(location,prior_location))))
                duplicate = true;
        }
        for (int p = j->nodes[sources].child; p >= 0 && p != i; p = j->nodes[p].next) {
            const char *status = string_field(j,p,"適用");
            int earlier = md_json_get(j,p,"出所");
            const char *prior_url = string_field(j,earlier,"URL"), *prior_location = string_field(j,earlier,"箇所");
            if (status && !strcmp(status,"適用") && prior_url && !strcmp(url,prior_url) &&
                ((!location && !prior_location) || (location && prior_location && !strcmp(location,prior_location))))
                duplicate = true;
        }
        if (duplicate) continue;
        md_write(w,english ? "\nSource " : "\n出典 ");
        if (location) {
            md_write(w,location);
            md_write(w," ");
        }
        md_write(w,url);
    }
    return w->ok;
}

static char *render_knowledge(const MdJson *j, int body, bool english, const char *reason) {
    if (!strcmp(reason,"WEB_DISCLOSURE_WITHHELD"))
        return english ? "The disclosure check withheld this public lookup. Local information remains available." :
                         "外部への送信を保留しました。会話内の資料は引き続き利用できます。";
    if (!strcmp(reason,"DEFINITION_SOURCE_NEEDED"))
        return english ? "I have no verified source passage for that definition." :
                         "この語の定義を裏付ける本文はまだ確認できていません。";
    if (!strcmp(reason,"TOPIC_SOURCE_NEEDED"))
        return english ? "I have not obtained an exact-title source passage for this topic yet." :
                         "この話題に一致する出典本文はまだ取得できていません。";
    if (!strcmp(reason,"KNOWLEDGE_TOPIC_UNAVAILABLE"))
        return md_copy(english ? "The knowledge pack has no available entry for this topic and request." :
                                 "この話題と依頼に合う基盤知識の項目が見つかりません。");
    if (!strcmp(reason,"KNOWLEDGE_UNKNOWN"))
        return md_copy(english ? "The knowledge pack has no matching entry." :
                                 "基盤知識に該当する項目がありません。");
    if (!strcmp(reason,"KNOWLEDGE_EXPIRED"))
        return md_copy(english ? "The available entries had already expired at the given date." :
                                 "指定時点では、該当する根拠が失効しています。");
    if (!strcmp(reason,"KNOWLEDGE_OUT_OF_SCOPE"))
        return md_copy(english ? "The available entries do not apply at the given date or scope." :
                                 "該当する根拠は、指定時点または適用域の範囲外です。");
    if (!strcmp(reason,"KNOWLEDGE_NOT_CONFIGURED"))
        return md_copy(english ? "This session has no configured knowledge pack." :
                                 "この会話には基盤知識の資材が設定されていません。");
    if (!strcmp(reason,"KNOWLEDGE_GENERATION_UNAVAILABLE"))
        return md_copy(english ? "The requested knowledge generation is unavailable." :
                                 "指定した基盤知識の世代を利用できません。");
    if (!strcmp(reason,"KNOWLEDGE_CONDITIONS_UNRESOLVED"))
        return md_copy(english ? "The available evidence has unresolved applicability conditions." :
                                 "基盤知識の根拠を適用する条件が確定していません。");
    if (!strcmp(reason,"KNOWLEDGE_CONFLICT"))
        return md_copy(english ? "The applicable knowledge entries disagree." :
                                 "適用できる基盤知識の根拠が一致しません。");
    if (!strcmp(reason,"KNOWLEDGE_RESOURCE_LIMIT"))
        return md_copy(english ? "This lookup exceeded the knowledge resource limit." :
                                 "基盤知識の照会が処理上限に達しました。");
    if (strcmp(reason,"KNOWLEDGE_SELECTED"))
        return md_copy(english ? "The knowledge pack could not be read for this lookup." :
                                 "照会に必要な基盤知識の資材を読み取れませんでした。");

    int query = md_json_get(j,body,"知識照会");
    const char *concept = string_field(j,query,"概念ID"), *relation = string_field(j,query,"関係ID");
    int sources = md_json_get(j,query,"候補");
    if (!concept || !relation || sources < 0 || j->nodes[sources].kind != MD_JSON_ARRAY) return NULL;
    char text[8192] = "";
    MdWriter w = {text,0,sizeof(text),true};
    int explanation = md_json_get(j,body,"説明根拠");
    int detail_query = md_json_get(j,explanation,"知識照会");
    if (explanation >= 0) {
        bool cause = !strcmp(relation,"contributing-cause");
        md_write(&w,english ? (cause ? "A contributing process is the following.\n" :
                                      "The source identifies the following earlier process.\n") :
                              (cause ? "寄与する過程の一つです。\n" :
                                       "資料に記載されている先行過程です。\n"));
        if (!render_knowledge_value(&w,j,detail_query,md_json_get(j,explanation,"成果"),english)) return NULL;
    } else {
        /* Concept and relation IDs select the result; they are not display text. */
        if (!render_knowledge_value(&w,j,query,md_json_get(j,body,"成果"),english)) return NULL;
    }
    if (!write_knowledge_sources(&w,j,sources,-1,english) ||
        (explanation >= 0 && !write_knowledge_sources(&w,j,md_json_get(j,detail_query,"候補"),sources,english)))
        return NULL;
    return md_copy(text);
}

static char *render_relation(const MdJson *j, int body, bool english, bool supported) {
    int atom = md_json_get(j,body,"照会命題");
    const char *predicate = string_field(j,atom,"関係");
    const char *polarity = string_field(j,atom,"極性");
    int roles = md_json_get(j,atom,"役割");
    if (!predicate || !polarity || roles < 0 || j->nodes[roles].kind != MD_JSON_OBJECT) return NULL;
    char text[2048] = "";
    MdWriter w = {text,0,sizeof(text),true};
    const char *subject = string_field(j,md_json_get(j,roles,"subject"),"識別");
    const char *concept = string_field(j,md_json_get(j,roles,"object"),"識別");
    if (!subject) subject = string_field(j,md_json_get(j,roles,"subject"),"表記");
    if (!concept) concept = string_field(j,md_json_get(j,roles,"object"),"表記");
    if (!strcmp(predicate,"is-a") && subject && concept) {
        bool member = supported == !strcmp(polarity,"肯定");
        md_write(&w,english ? "Under the conversation's assumptions, " : "この会話の仮定では、");
        write_display(&w,subject,DISPLAY_INLINE,false);
        md_write(&w,english ? (member ? " belongs to the category " : " does not belong to the category ") : "は");
        write_display(&w,concept,DISPLAY_INLINE,false);
        md_write(&w,english ? "." : member ? "に該当します。" : "に該当しません。");
        return w.ok ? md_copy(text) : NULL;
    }
    static const struct {
        const char *id,*en_positive,*en_negative,*ja_particle,*ja_positive,*ja_negative;
    } binary_relations[]={
        {"part-of"," is part of "," is not part of ","は","の一部です。","の一部ではありません。"},
        {"contributing-cause"," is a contributing cause of "," is not a contributing cause of ",
         "は","の一因です。","の一因ではありません。"},
        {"prior-process"," is a prior process to "," is not a prior process to ",
         "は","に先行する過程です。","に先行する過程ではありません。"},
        {"opposite"," is opposite to "," is not opposite to ","は","の反対です。","の反対ではありません。"}
    };
    for (size_t i=0;i<sizeof binary_relations/sizeof *binary_relations;++i) {
        if (strcmp(predicate,binary_relations[i].id) || !subject || !concept) continue;
        bool relation_holds=supported==!strcmp(polarity,"肯定");
        int knowledge=md_json_get(j,body,"知識照会");
        int sources=md_json_get(j,knowledge,"候補");
        bool sourced=node_is(j,sources,MD_JSON_ARRAY) && j->nodes[sources].child>=0;
        if (sourced) md_write(&w,english ? "The source supports that " : "資料の記載に基づくと、");
        else md_write(&w,english ? "Under the conversation's assumptions, " : "この会話の仮定では、");
        write_display(&w,subject,DISPLAY_INLINE,false);
        if (english) {
            md_write(&w,relation_holds ? binary_relations[i].en_positive : binary_relations[i].en_negative);
            write_display(&w,concept,DISPLAY_INLINE,false);
            md_write(&w,".");
        } else {
            md_write(&w,binary_relations[i].ja_particle);
            write_display(&w,concept,DISPLAY_INLINE,false);
            md_write(&w,relation_holds ? binary_relations[i].ja_positive : binary_relations[i].ja_negative);
        }
        if (sourced && !write_knowledge_sources(&w,j,sources,-1,english)) return NULL;
        return w.ok ? md_copy(text) : NULL;
    }
    md_write(&w,english ? "The conversation's assumptions support " : "この会話の仮定は、");
    if (english && !supported) md_write(&w,"the opposite of ");
    if (strcmp(polarity,"肯定")) md_write(&w,english ? "not " : "否定 ");
    md_write(&w,predicate);
    md_write(&w,english ? " (" : "（");
    for (int i = j->nodes[roles].child; i >= 0; i = j->nodes[i].next) {
        if (i != j->nodes[roles].child) md_write(&w,english ? ", " : "、");
        const char *value = string_field(j,i,"識別");
        if (!value) value = string_field(j,i,"表記");
        if (!value) value = string_field(j,i,"値");
        if (!value) return NULL;
        write_display(&w,j->nodes[i].key,DISPLAY_INLINE,false);
        md_write(&w,"=");
        write_display(&w,value,DISPLAY_INLINE,false);
    }
    md_write(&w,english ? ")." : supported ? "）を支持します。" : "）の反対を支持します。");
    return w.ok ? md_copy(text) : NULL;
}

static char *render_body_with_report(const MdJson *j,int root,bool english,const void *report,size_t size,
                                     const MdReportView parts[MD_COMPOUND_LIMIT]);

static char *render_compound(const MdJson *j,int body,bool english,const MdReportView reports[MD_COMPOUND_LIMIT]) {
    int result = md_json_get(j,body,"成果");
    int parts = md_json_get(j,result,"部分");
    if (parts < 0 || j->nodes[parts].kind != MD_JSON_ARRAY) return NULL;
    struct { const char *name; char *text; } children[MD_COMPOUND_LIMIT]={0};
    size_t count=0, bytes=0;
    const char *separator=english ? ": " : "：";
    char *text=NULL;
    for (int k = j->nodes[parts].child; k >= 0; k = j->nodes[k].next) {
        const char *name = string_field(j,k,"部分ID");
        int child = md_json_get(j,k,"判断");
        const char *reason = string_field(j,md_json_get(j,child,"本体"),"理由");
        if (count==MD_COMPOUND_LIMIT || !name || !reason || !strcmp(reason,"COMPOUND_RESULT")) goto done;
        MdReportView report=reports ? reports[count] : (MdReportView){0};
        char *answer=render_body_with_report(j,child,english,report.data,report.size,NULL);
        if (!answer) goto done;
        children[count].name=name;
        children[count++].text=answer;
        bytes+=strlen(name)+strlen(separator)+strlen(answer)+(count>1u);
    }
    const char *save=string_field(j,body,"保存状態");
    const char *notice=NULL;
    if (count && save) {
        if (!strcmp(save,"項目未確定"))
            notice=english ? "Saving requires every result to be confirmed." :
                             "全項目が確定するまで、まとめて保存はできません。";
        else if (!strcmp(save,"許可なし"))
            notice=english ? "An authorized outbox is required to save these results." :
                             "まとめて保存するには許可済みの出力先が必要です。";
        else if (!strcmp(save,"出力上限"))
            notice=english ? "The complete result exceeds the file output limit." :
                             "全項目を含めると保存容量の上限を超えます。";
        if (notice) bytes+=strlen(notice)+1u;
    }
    if (count && (text=malloc(bytes+1u))) {
        MdWriter writer={text,0,bytes+1u,true};
        for (size_t i=0;i<count;++i) {
            if (i) md_write(&writer,"\n");
            md_write(&writer,children[i].name);
            md_write(&writer,separator);
            md_write(&writer,children[i].text);
        }
        if (notice) {
            md_write(&writer,"\n");
            md_write(&writer,notice);
        }
        if (!writer.ok) { free(text);text=NULL; }
    }
done:
    for (size_t i=0;i<count;++i) free(children[i].text);
    return text;
}

static char *render_ambiguous_reference(const MdJson *j, int body, bool english, bool pending) {
    char text[MD_WIRE_CAP] = "";
    MdWriter w = {text,0,sizeof(text),true};
    if (pending) md_write(&w,english ? "More than one question is pending. Include the question ID in your reply." :
                                       "未回答の質問が複数あります。返答するときは質問IDも指定してください。");
    else md_write(&w,english ? "The reference matches multiple results. Which result did you mean?" :
                               "指示語に当てはまる結果が複数あります。どの結果を指していますか。");
    int candidates = md_json_get(j,body,"参照候補");
    if (node_is(j,candidates,MD_JSON_ARRAY) && j->nodes[candidates].child >= 0) {
        md_write(&w,english ? "\nCandidates: " : "\n候補：");
        for (int i = j->nodes[candidates].child; i >= 0; i = j->nodes[i].next) {
            const char *id = node_string(j,i);
            if (!id) return NULL;
            if (i != j->nodes[candidates].child) md_write(&w,english ? ", " : "、");
            write_display(&w,id,DISPLAY_INLINE,false);
        }
    }
    return w.ok ? md_copy(text) : NULL;
}

static char *render_dialogue_question(const MdJson *j, int question, bool english) {
    const char *id = string_field(j,question,"識別");
    const char *type = string_field(j,question,"対象種別");
    int choices = md_json_get(j,question,"候補");
    if (!id || !type || !node_is(j,choices,MD_JSON_ARRAY)) return NULL;
    char text[MD_WIRE_CAP] = "";
    MdWriter w = {text,0,sizeof(text),true};
    if (!strcmp(type,"資料"))
        md_write(&w,english ? "Which source document should I use?" : "どの資料を使いますか？");
    else if (!strcmp(type,"判断"))
        md_write(&w,english ? "Which earlier result should I use?" : "どの前の結果を使いますか？");
    else if (!strcmp(type,"意味"))
        md_write(&w,english ? "Which interpretation did you intend?" : "どの解釈を意図しましたか？");
    else if (!strcmp(type,"言語"))
        md_write(&w,english ? "Which language should I translate into?" : "何語に翻訳しますか？");
    else if (!strcmp(type,"文章"))
        md_write(&w,english ? "What should this draft communicate?" : "この文書で何を伝えますか？");
    else if (!strcmp(type,"相談")) md_write(&w,"");
    else md_write(&w,english ? "Which item are you referring to?" : "どの対象を指していますか？");
    md_write(&w,english ? "\nQuestion ID " : "\n質問ID ");
    write_display(&w,id,DISPLAY_INLINE,false);
    int labels=md_json_get(j,question,"候補表示");
    int label=node_is(j,labels,MD_JSON_ARRAY) ? j->nodes[labels].child : -1;
    size_t number = 0;
    for (int i = j->nodes[choices].child; i >= 0; i = j->nodes[i].next) {
        const char *name = node_string(j,i);
        if (!name) return NULL;
        char ordinal[32];
        int length = snprintf(ordinal,sizeof(ordinal),"\n%zu. ",++number);
        if (length < 1 || (size_t)length >= sizeof(ordinal)) return NULL;
        md_write(&w,ordinal);
        if (!strcmp(type,"意味")) {
            if (!node_is(j,label,MD_JSON_OBJECT)) return NULL;
            const char *purpose=string_field(j,label,"目的");
            const char *target=string_field(j,label,"対象");
            const char *operation=string_field(j,label,"処理");
            if (!purpose || !target || !operation) return NULL;
            md_write(&w,english ? "purpose: " : "目的: ");
            write_display(&w,purpose,DISPLAY_INLINE,false);
            md_write(&w,english ? "; target: " : "、対象: ");
            write_display(&w,target,DISPLAY_INLINE,false);
            md_write(&w,english ? "; operation: " : "、処理: ");
            write_display(&w,operation,DISPLAY_INLINE,false);
            label=j->nodes[label].next;
        } else if (!strcmp(type,"言語") && (!strcmp(name,"ja") || !strcmp(name,"en")))
            name = !strcmp(name,"ja") ? (english ? "Japanese" : "日本語") : (english ? "English" : "英語");
        if (strcmp(type,"意味")) write_display(&w,name,DISPLAY_INLINE,false);
    }
    return w.ok ? md_copy(text) : NULL;
}

typedef struct {
    const MdJsonNode *nodes;
    size_t count;
} DocumentNodes;

static bool document_node_is(const DocumentNodes *j,int node,MdJsonKind kind)
{
    return node>=0 && (size_t)node<j->count && j->nodes[node].kind==kind;
}

static int document_field(const DocumentNodes *j,int object,const char *name)
{
    if (!document_node_is(j,object,MD_JSON_OBJECT)) return -1;
    size_t length=strlen(name);
    for (int item=j->nodes[object].child;item>=0;item=j->nodes[item].next) {
        const MdJsonNode *entry=&j->nodes[item];
        if (entry->key_len==length && !memcmp(entry->key,name,length)) return item;
    }
    return -1;
}

static const char *document_string(const DocumentNodes *j,int object,const char *name)
{
    int item=document_field(j,object,name);
    if (!document_node_is(j,item,MD_JSON_STRING)) return NULL;
    const MdJsonNode *entry=&j->nodes[item];
    return memchr(entry->text,'\0',entry->text_len) ? NULL : entry->text;
}

static const char *document_number(const DocumentNodes *j,int item)
{
    if (!document_node_is(j,item,MD_JSON_NUMBER)) return NULL;
    const MdJsonNode *entry=&j->nodes[item];
    return entry->text_len==strspn(entry->text,"0123456789") ? entry->text : NULL;
}

static bool write_document_verdict(MdWriter *w,const char *judgment,bool english,bool member)
{
    if (!strcmp(judgment,"支持")) md_write(w,english ? (member ? "Supports the claim." : "The specified documents support the claim.") :
                                                  (member ? "命題を支持します。" : "指定資料はこの命題を支持します。"));
    else if (!strcmp(judgment,"反証")) md_write(w,english ? (member ? "Refutes the claim." : "The specified documents refute the claim.") :
                                                       (member ? "命題を反証します。" : "指定資料はこの命題を反証します。"));
    else if (!strcmp(judgment,"矛盾")) md_write(w,english ? (member ? "Supports and refutes the claim." : "The specified documents support and refute the claim.") :
                                                       (member ? "支持と反証の両方があります。" : "指定資料から支持と反証の両方が得られました。"));
    else if (!strcmp(judgment,"未確定")) md_write(w,english ? (member ? "Leaves the claim unresolved." : "The specified documents leave the claim unresolved.") :
                                                         (member ? "この命題は未確定です。" : "指定資料では、この命題を確定できませんでした。"));
    else return false;
    return w->ok;
}

static bool write_document_relation(MdWriter *w,const DocumentNodes *j,int relation,bool english,bool member)
{
    const char *judgment=document_string(j,relation,"判定");
    if (!judgment) return false;
    if (member) {
        const char *title=document_string(j,relation,"出所");
        if (!title) return false;
        md_write(w,"\n");
        write_display(w,title,DISPLAY_INLINE,false);
        md_write(w," — ");
        if (!strcmp(judgment,"未評価")) {
            md_write(w,english ? "Could not evaluate this document." : "この資料は評価できませんでした。");
            return w->ok;
        }
    }
    if (!write_document_verdict(w,judgment,english,member)) return false;
    const char *unread=document_number(j,document_field(j,relation,"未抽出文数"));
    if (unread && strcmp(unread,"0")) {
        md_write(w,english ? "\nThe verdict covers the statements that could be read. Unread statements (" :
                             "\n判定は読み取れた記載に基づきます。未抽出の文が");
        md_write(w,unread);
        md_write(w,english ? ")." : "件あります。");
    }
    int declarations=document_field(j,relation,"宣言根拠");
    if (!document_node_is(j,declarations,MD_JSON_ARRAY)) return false;
    int sources=document_field(j,relation,"資料出典");
    if (sources>=0 && !document_node_is(j,sources,MD_JSON_ARRAY)) return false;
    const char *signs[]={"支持","反証","共通根拠"};
    const char *translated[]={"Support","Refutation","Shared evidence"};
    for (size_t s=0;s<sizeof signs/sizeof *signs;++s) {
        int proof=document_field(j,relation,signs[s]);
        if (!document_node_is(j,proof,MD_JSON_ARRAY)) return false;
        for (int fact=j->nodes[proof].child;fact>=0;fact=j->nodes[fact].next) {
            const char *id=document_string(j,fact,"資料ID"), *title=NULL;
            if (!id) return false;
            for (int i=j->nodes[declarations].child;i>=0;i=j->nodes[i].next) {
                const char *declared=document_string(j,i,"資料ID");
                if (declared && !strcmp(id,declared)) { title=document_string(j,i,"出所"); break; }
            }
            if (!title && sources>=0) {
                for (int i=j->nodes[sources].child;i>=0;i=j->nodes[i].next) {
                    const char *named=document_string(j,i,"資料ID");
                    if (named && !strcmp(id,named)) {title=document_string(j,i,"出所");break;}
                }
            }
            const char *target=document_string(j,relation,"照会資料");
            if (!title && target && !strcmp(id,target)) title=document_string(j,relation,"出所");
            md_write(w,"\n");
            md_write(w,english ? translated[s] : signs[s]);
            md_write(w," ");
            write_display(w,title ? title : id,DISPLAY_INLINE,false);
            md_write(w,english ? " bytes " : " 原文バイト ");
            int spans=document_field(j,fact,"原文位置列");
            if (!document_node_is(j,spans,MD_JSON_ARRAY) || j->nodes[spans].child<0) return false;
            for (int pos=j->nodes[spans].child;pos>=0;) {
                if (pos!=j->nodes[spans].child) md_write(w,", ");
                const char *begin=document_number(j,pos);
                pos=j->nodes[pos].next;
                const char *end=document_number(j,pos);
                if (!begin || !end) return false;
                md_write(w,begin); md_write(w,"–"); md_write(w,end);
                pos=j->nodes[pos].next;
            }
        }
    }
    int missing=document_field(j,relation,"不足候補");
    if (missing>=0) {
        if (!document_node_is(j,missing,MD_JSON_ARRAY)) return false;
        for (int row=j->nodes[missing].child;row>=0;row=j->nodes[row].next) {
            const char *source=document_string(j,row,"出所"), *truth=document_string(j,row,"前件判定");
            const char *excerpt=document_string(j,row,"原文");
            if (!source || !truth) return false;
            md_write(w,english ? "\nPremise to check for this rule " : "\n規則の前件の確認候補 ");
            write_display(w,source,DISPLAY_INLINE,false);
            md_write(w," ");
            if (english) md_write(w,!strcmp(truth,"反証") ? "refuted" : !strcmp(truth,"矛盾") ? "conflicting" : "unresolved");
            else write_display(w,truth,DISPLAY_INLINE,false);
            if (excerpt) { md_write(w," "); write_display(w,excerpt,DISPLAY_INLINE,false); }
        }
    }
    if (document_node_is(j,document_field(j,relation,"不足候補制限"),MD_JSON_TRUE))
        md_write(w,english ? "\nThe confirmation candidates reached the display limit." :
                             "\n前件の確認候補が表示上限に達しました。");
    return w->ok;
}

static char *escape_document_json(const char *compact,size_t bounded)
{
    size_t capacity=6u*bounded+1u;
    char *output=malloc(capacity);
    if (!output) return NULL;
    MdWriter safe={output,0,capacity,true};
    for (const unsigned char *p=(const unsigned char *)compact;*p && safe.ok;++p) {
        char bytes[3]={(char)*p,'\0','\0'};
        bool c1=*p==0xc2u && p[1]>=0x80u && p[1]<=0x9fu;
        if (c1) bytes[1]=(char)*++p;
        /* Legal JSON whitespace outside strings is part of its framing. */
        if (c1 || *p==0x7fu) write_display(&safe,bytes,DISPLAY_INLINE,false);
        else md_write(&safe,bytes);
    }
    if (safe.ok) return output;
    free(output);
    return NULL;
}

static char *render_document_relation_json(const MdJson *j,int relation)
{
    if (!node_is(j,relation,MD_JSON_OBJECT)) return NULL;
    /* A two-byte JSON escape may become a six-byte Unicode escape when
       writing the parsed record. The outer record bounds this expansion. */
    char compact[3u*MD_RECORD_LIMIT+1u]="";
    MdWriter json={compact,0,sizeof compact,true};
    md_write_json(&json,j,relation);
    if (!json.ok) return NULL;
    if (!strpbrk(compact,"\x7f\xc2")) return md_copy(compact);

    /* Any remaining terminal controls occur within JSON strings. Quoting
       these bytes preserves the values read by a JSON consumer. */
    return escape_document_json(compact,json.len<MD_RECORD_LIMIT ? json.len : MD_RECORD_LIMIT);
}

static const char *rendered_trace_operation(const char *operation,bool english)
{
    static const struct { const char *id,*label; } operations[]={
        {"資料前提","Document premise"}, {"条件適用","Apply condition"},
        {"連言導入","Conjunction introduction"}, {"連言除去","Conjunction elimination"},
        {"選言導入","Disjunction introduction"}, {"仮定","Assumption"},
        {"場合の仮定","Case assumption"}, {"含意導入","Implication introduction"},
        {"場合分け","Proof by cases"}, {"全称具体化","Universal instantiation"},
        {"存在の局所証人","Local existential witness"}, {"存在導入","Existential introduction"},
        {"全称導入","Universal introduction"}, {"否定変換","Negation conversion"}
    };
    if (!operation) return NULL;
    for (size_t i=0;i<sizeof operations/sizeof *operations;++i)
        if (!strcmp(operation,operations[i].id)) return english ? operations[i].label : operations[i].id;
    return NULL;
}

static bool write_document_excerpt(MdWriter *w,const DocumentNodes *j,int relation,const char *document,
                                   int start,const char *raw,bool table)
{
    if (!document) return false;
    unsigned long index=strtoul(document,NULL,10);
    int source=document_field(j,relation,"資料出典");
    if (!index || !document_node_is(j,source,MD_JSON_ARRAY)) return false;
    int item=j->nodes[source].child;
    for (unsigned long i=1;i<index && item>=0;++i) item=j->nodes[item].next;
    const char *citation=document_string(j,item,"出所");
    const char *begin=document_number(j,start);
    if (!citation || !begin) return false;
    int finish=j->nodes[start].next;
    const char *end=document_number(j,finish);
    if (!end || !raw || j->nodes[finish].next>=0 || strtoul(begin,NULL,10)>=strtoul(end,NULL,10)) return false;
    write_display(w,citation,DISPLAY_INLINE,table);
    md_write(w," ["); md_write(w,begin); md_write(w,", "); md_write(w,end); md_write(w,")");
    md_write(w," "); write_display(w,raw,DISPLAY_INLINE,table);
    return w->ok;
}

static bool write_trace_source(MdWriter *w,const DocumentNodes *j,int relation,int location,const char *raw,bool table)
{
    if (!document_node_is(j,location,MD_JSON_ARRAY)) return false;
    int position=j->nodes[location].child;
    return position>=0 && write_document_excerpt(w,j,relation,document_number(j,position),
                                                 j->nodes[position].next,raw,table);
}

static bool write_trace_step(MdWriter *w,const DocumentNodes *j,int relation,int step,
                             unsigned long index,bool english,bool table)
{
    const char *number=document_number(j,document_field(j,step,"工程"));
    const char *operation=rendered_trace_operation(document_string(j,step,"作用"),english);
    const char *formula=document_string(j,step,"命題");
    int parents=document_field(j,step,"依存工程"), source=document_field(j,step,"前提資料");
    int scope=document_field(j,step,"仮定範囲");
    const char *opening=document_number(j,scope);
    if (!number || strtoul(number,NULL,10)!=index || !operation || !formula ||
        !document_node_is(j,parents,MD_JSON_ARRAY) ||
        (scope>=0 && (!opening || !strtoul(opening,NULL,10) || strtoul(opening,NULL,10)>=index))) return false;
    md_write(w,table ? "\n| " : "\n"); md_write(w,number);
    md_write(w,table ? " | " : ". "); md_write(w,operation);
    md_write(w,table ? " | " : "　"); write_display(w,formula,DISPLAY_INLINE,table);
    if (table) md_write(w," | ");
    int parent=j->nodes[parents].child;
    if (!table && parent>=0) md_write(w,english ? " (depends on " : "（依存工程 ");
    for (;parent>=0;parent=j->nodes[parent].next) {
        const char *value=document_number(j,parent);
        if (!value) return false;
        unsigned long dependency=strtoul(value,NULL,10);
        if (!dependency || dependency>=index) return false;
        md_write(w,value);
        if (j->nodes[parent].next>=0) md_write(w,", ");
    }
    if (!table && j->nodes[parents].child>=0) md_write(w,english ? ")" : "）");
    if (table) md_write(w," | ");
    if (source>=0) {
        if (!table) md_write(w,"　");
        if (!write_trace_source(w,j,relation,source,document_string(j,step,"原文"),table)) return false;
    }
    if (table) md_write(w," | ");
    if (opening) {
        if (!table) md_write(w,english ? " (assumption scope " : "（仮定範囲 ");
        md_write(w,opening);
        if (!table) md_write(w,english ? ")" : "）");
    }
    if (table) md_write(w," |");
    return w->ok;
}

static bool write_document_trace(MdWriter *w,const DocumentNodes *j,int relation,bool english,bool table)
{
    int graph=document_field(j,relation,"導出");
    if (graph<0) {
        if (!document_node_is(j,document_field(j,relation,"工程制限"),MD_JSON_TRUE)) return false;
        md_write(w,english ? "\nThe complete derivation exceeds the recording limits." :
                           "\n導出の全工程は記録上限を超えています。");
        return w->ok;
    }
    const char *support=document_number(j,document_field(j,graph,"支持根"));
    const char *refute=document_number(j,document_field(j,graph,"反証根"));
    int rows=document_field(j,graph,"工程");
    if (!support || !refute || !document_node_is(j,rows,MD_JSON_ARRAY)) return false;
    unsigned long pos=strtoul(support,NULL,10),neg=strtoul(refute,NULL,10),count=0;
    if (!pos && !neg) {
        if (j->nodes[rows].child>=0) return false;
        md_write(w,english ? "\nThere is no supporting or refuting derivation." :
                           "\n支持・反証いずれの導出も成立していません。");
        return w->ok;
    }
    if (pos) { md_write(w,english ? "\nSupport root: " : "\n支持の終点 "); md_write(w,support); }
    if (neg) { md_write(w,english ? "\nRefutation root: " : "\n反証の終点 "); md_write(w,refute); }
    if (table) md_write(w,english ? "\n\n| Step | Operation | Proposition | Dependencies | Premise source | Scope |" :
                                    "\n\n| 工程 | 作用 | 命題 | 依存工程 | 前提資料 | 仮定範囲 |");
    if (table) md_write(w,"\n| --- | --- | --- | --- | --- | --- |");
    for (int row=j->nodes[rows].child;row>=0;row=j->nodes[row].next)
        if (!write_trace_step(w,j,relation,row,++count,english,table)) return false;
    return w->ok && pos<=count && neg<=count;
}

static bool write_document_explanation(MdWriter *w,const DocumentNodes *j,int relation,bool english)
{
    int explanation=document_field(j,relation,"資料説明");
    if (explanation<0) return true;
    if (!document_node_is(j,explanation,MD_JSON_OBJECT)) return false;
    if (document_field(j,explanation,"導出")>=0 || document_node_is(j,document_field(j,explanation,"工程制限"),MD_JSON_TRUE)) {
        md_write(w,english ? "\nDerivation evidence" : "\n導出の根拠");
        if (!write_document_trace(w,j,explanation,english,false)) return false;
    }
    int unused=document_field(j,explanation,"未採用原文");
    if (unused<0) return w->ok;
    if (!document_node_is(j,unused,MD_JSON_ARRAY)) return false;
    static const LocalLabel labels[]={
        {"見出し","heading"}, {"解釈不能","could not interpret"},
        {"後続例外の作用域未確定","scope of the following exception is unresolved"},
        {"例外節を採用しない","exception clause was not adopted"},
        {"例外付き記載を採用しない","statement with an exception was not adopted"}
    };
    for (int item=j->nodes[unused].child;item>=0;item=j->nodes[item].next) {
        int position=document_field(j,item,"原文位置");
        const char *document=document_number(j,document_field(j,item,"資料番号"));
        const char *classification=document_string(j,item,"分類"), *raw=document_string(j,item,"原文");
        if (!classification || !document_node_is(j,position,MD_JSON_ARRAY)) return false;
        md_write(w,english ? "\nUnused source text (" : "\n未採用原文（");
        write_label(w,classification,english,labels,sizeof labels/sizeof *labels);
        md_write(w,english ? ") " : "） ");
        if (!write_document_excerpt(w,j,explanation,document,j->nodes[position].child,raw,false)) return false;
    }
    return w->ok;
}

static const char *document_report_unavailable(bool english)
{
    return english ? "The original document or assessment is unavailable, so its saved evidence cannot be displayed." :
                     "元資料または元判断を参照できないため、保存済みの根拠を表示できません。";
}

static bool write_document_text(MdWriter *w,const DocumentNodes *j,int relation,bool english,const char *format)
{
    int members=document_field(j,relation,"資料別判定");
    bool missing_report=document_node_is(j,document_field(j,relation,"記録出力"),MD_JSON_OBJECT);
    bool trace_limit=document_node_is(j,document_field(j,relation,"工程制限"),MD_JSON_TRUE);
    bool explanation_limit=document_node_is(j,document_field(j,relation,"資料説明制限"),MD_JSON_TRUE);
    bool only_verdict=members<0 && document_field(j,relation,"宣言根拠")<0;
    if (missing_report || (only_verdict && (trace_limit || explanation_limit))) {
        const char *label=document_string(j,relation,"判定");
        if (!label) return false;
        if (!strcmp(label,"資料別")) md_write(w,english ? "Assessment by document" : "資料ごとの判定");
        else if (!write_document_verdict(w,label,english,false)) return false;
        if (missing_report) {
            md_write(w,"\n"); md_write(w,document_report_unavailable(english));
            return w->ok;
        }
        if (trace_limit && !write_document_trace(w,j,relation,english,false)) return false;
    } else if (members<0) {
        if (!write_document_relation(w,j,relation,english,false)) return false;
        if (format && (!strcmp(format,"表") || !strcmp(format,"手順"))) {
            if (!write_document_trace(w,j,relation,english,!strcmp(format,"表"))) return false;
        } else if (!write_document_explanation(w,j,relation,english)) return false;
    } else {
        if (!document_node_is(j,members,MD_JSON_ARRAY) || j->nodes[members].child<0) return false;
        md_write(w,english ? "Assessment by document" : "資料ごとの判定");
        for (int row=j->nodes[members].child;row>=0;row=j->nodes[row].next)
            if (!write_document_relation(w,j,row,english,true) ||
                !write_document_explanation(w,j,row,english)) return false;
    }
    if (explanation_limit)
        md_write(w,english ? "\nThe document explanation exceeds the recording limits." :
                            "\n資料の説明は記録上限を超えています。");
    return w->ok;
}

static char *format_document_text(const MdWriter *text,const char *format)
{
    const char *prefix=format && !strcmp(format,"箇条書き") ? "- " :
                       format && !strcmp(format,"引用") ? "> " : NULL;
    if (!prefix) return md_copy(text->buf);
    size_t capacity=text->len+3u;
    for (size_t i=0;i+1u<text->len;++i)
        if (text->buf[i]=='\n') capacity+=2u;
    if (capacity>text->cap) return NULL;
    char *formatted=malloc(capacity);
    if (!formatted) return NULL;
    MdWriter out={formatted,0,capacity,true};
    md_write(&out,prefix);
    for (const char *at=text->buf;*at && out.ok;++at) {
        char byte[]={*at,'\0'};
        md_write(&out,byte);
        if (*at=='\n' && at[1]) md_write(&out,prefix);
    }
    if (out.ok) return formatted;
    free(formatted);
    return NULL;
}

static char *render_document_text(const DocumentNodes *j,int relation,bool english,const char *format)
{
    const size_t limit=MD_STRUCTURED_REPORT_LIMIT+1u;
    size_t capacity=TEXT_CAP<limit ? TEXT_CAP : limit;
    char *output=malloc(capacity);
    if (!output) return NULL;
    for (;;) {
        output[0]='\0';
        MdWriter text={output,0,capacity,true};
        bool rendered=write_document_text(&text,j,relation,english,format);
        if (rendered && text.ok) {
            bool prefixed=format && (!strcmp(format,"箇条書き") || !strcmp(format,"引用"));
            size_t needed=text.len+1u;
            if (prefixed) {
                size_t lines=0;
                for (size_t i=0;i+1u<text.len;++i)
                    if (text.buf[i]=='\n') ++lines;
                if (text.len>limit-3u || lines>(limit-text.len-3u)/2u) {
                    free(output);
                    return NULL;
                }
                needed=text.len+3u+2u*lines;
            }
            if (needed>limit) {
                free(output);
                return NULL;
            }
            if (needed>capacity) {
                char *larger=realloc(output,needed);
                if (!larger) {
                    free(output);
                    return NULL;
                }
                output=larger;
                capacity=needed;
                text.buf=output;
                text.cap=capacity;
            }
            if (!prefixed) return output;
            char *formatted=format_document_text(&text,format);
            free(output);
            return formatted;
        }
        if (text.ok || capacity>=limit) {
            free(output);
            return NULL;
        }
        size_t next=capacity>limit/2u ? limit : capacity*2u;
        char *larger=realloc(output,next);
        if (!larger) {
            free(output);
            return NULL;
        }
        output=larger;
        capacity=next;
    }
}

char *md_output_document_relation(const MdJson *j,int relation,bool english,const char *format)
{
    if (format && !strcmp(format,"JSON")) return render_document_relation_json(j,relation);
    DocumentNodes view={j->nodes,j->count};
    return render_document_text(&view,relation,english,format);
}

static bool write_field_review_value(MdWriter *w,const DocumentNodes *j,int value,bool english)
{
    int docs=document_field(j,value,"資料"), fields=document_field(j,value,"項目");
    if (!document_node_is(j,docs,MD_JSON_ARRAY) || !document_node_is(j,fields,MD_JSON_ARRAY)) return false;
    const char *names[2];
    size_t n=0;
    for (int i=j->nodes[docs].child;i>=0;i=j->nodes[i].next) {
        const char *name=document_string(j,i,"名称"), *id=document_string(j,i,"資料ID");
        const char *sha=document_string(j,i,"SHA256"), *page=document_number(j,document_field(j,i,"ページ"));
        const char *pages=document_number(j,document_field(j,i,"ページ数"));
        if (n==2 || !name || !id || !sha) return false;
        if (n) md_write(w,"\n");
        names[n++]=name;
        md_write(w,english ? "Source " : "出典 ");
        write_display(w,id,DISPLAY_INLINE,false);
        md_write(w," ");
        write_display(w,name,DISPLAY_INLINE,false);
        if (page) {
            md_write(w,english ? " page " : " ページ ");
            md_write(w,page);
        }
        if (pages) {
            md_write(w,english ? "  PDF page count " : "  PDFページ数 ");
            md_write(w,pages);
        }
        md_write(w,"  SHA-256 ");
        md_write(w,sha);
        int unverified=document_field(j,i,"未確認ページ");
        const char *read_state=document_string(j,i,"資料状態");
        if (read_state) {
            if (page || pages || unverified>=0) return false;
            md_write(w,english ? "\n  Unreadable source (" : "\n  読み取り不能の資料（");
            if (!write_document_read_state(w,read_state,english)) return false;
            md_write(w,english ? ")" : "）");
        }
        if (unverified>=0) {
            if (!pages || !document_node_is(j,unverified,MD_JSON_ARRAY)) return false;
            for (int p=j->nodes[unverified].child;p>=0;p=j->nodes[p].next) {
                const char *number=document_number(j,document_field(j,p,"ページ"));
                const char *state=document_string(j,p,"状態");
                if (!number || !state) return false;
                md_write(w,english ? "\n  Unverified page " : "\n  未確認ページ ");
                md_write(w,number);
                md_write(w,"  ");
                if (!write_document_read_state(w,state,english))
                    write_display(w,state,DISPLAY_INLINE,false);
            }
        }
    }
    if (n!=2) return false;
    static const LocalLabel states[]={{"一致","same"},{"相違","different"},{"先のみ","first document only"},
        {"後のみ","second document only"},{"両方記載なし","not found in either document"},{"未確定","unresolved"}};
    for (int i=j->nodes[fields].child;i>=0;i=j->nodes[i].next) {
        const char *label=document_string(j,i,"項目名"), *state=document_string(j,i,"比較");
        int sides=document_field(j,i,"各資料");
        if (!label || !state || !document_node_is(j,sides,MD_JSON_ARRAY)) return false;
        md_write(w,"\n\n");
        write_display(w,label,DISPLAY_INLINE,false);
        md_write(w,"  ");
        write_label(w,state,english,states,sizeof states/sizeof *states);
        n=0;
        for (int k=j->nodes[sides].child;k>=0;k=j->nodes[k].next) {
            if (n==2) return false;
            md_write(w,"\n  ");
            write_display(w,names[n++],DISPLAY_INLINE,false);
            int hits=document_field(j,k,"証拠");
            if (!document_node_is(j,hits,MD_JSON_ARRAY)) return false;
            if (j->nodes[hits].child<0) {
                const char *gaps=document_number(j,document_field(j,k,"未確定件数"));
                if (!gaps) return false;
                if (strcmp(gaps,"0")) md_write(w,english ? "  unreadable source" : "  原資料の記載を読み取れません");
                else md_write(w,english ? "  no explicit value in the retained text" : "  読み取った本文に該当する記載なし");
            }
            for (int h=j->nodes[hits].child;h>=0;h=j->nodes[h].next) {
                const char *line=document_number(j,document_field(j,h,"行")), *passage=document_string(j,h,"本文");
                const char *begin=document_number(j,document_field(j,h,"開始"));
                const char *end=document_number(j,document_field(j,h,"終了"));
                const char *page=document_number(j,document_field(j,h,"ページ"));
                const char *id=document_string(j,h,"資料ID");
                int status=document_field(j,h,"状態");
                bool unresolved=document_node_is(j,status,MD_JSON_STRING) &&
                                !strcmp(j->nodes[status].text,"unresolved-value");
                if (!line || (status>=0 && !unresolved) ||
                    (!passage && (!unresolved || document_field(j,h,"本文")>=0))) return false;
                if (page) {
                    if (!id) return false;
                    md_write(w,english ? "  page " : "  ページ ");
                    md_write(w,page);
                    md_write(w," (");
                    write_display(w,id,DISPLAY_INLINE,false);
                    md_write(w,")");
                }
                md_write(w,english ? "  line " : "  ");
                md_write(w,line);
                md_write(w,english ? ", bytes " : "行目、バイト ");
                if (!write_byte_range(w,begin,end)) return false;
                if (passage) {
                    md_write(w,"  ");
                    write_display(w,passage,DISPLAY_QUOTATION,false);
                }
                if (unresolved)
                    md_write(w,english ? "  value unresolved" : "  値を確定できません");
            }
        }
        if (n!=2) return false;
    }
    return w->ok;
}

static bool write_field_review(MdWriter *w,const MdJson *j,int blocks,bool english)
{
    int entry=node_is(j,blocks,MD_JSON_ARRAY) ? j->nodes[blocks].child : -1;
    DocumentNodes view={j->nodes,j->count};
    return write_field_review_value(w,&view,md_json_get(j,entry,"値"),english);
}

static char *render_wide_document(const char *json,size_t size,bool envelope,bool english,
                                  const char *format,bool field_review)
{
    size_t limit=MD_STRUCTURED_REPORT_LIMIT;
    if (!json || !size || size>limit) return NULL;
    bool as_json=format && !strcmp(format,"JSON");
    size_t capacity=size<MD_JSON_STRUCTURED_REPORT_NODE_LIMIT ? size : MD_JSON_STRUCTURED_REPORT_NODE_LIMIT;
    MdJsonNode *nodes=malloc(capacity*sizeof(*nodes));
    MdJsonSpan *spans=as_json ? malloc(capacity*sizeof(*spans)) : NULL;
    char *arena=malloc(size+1u);
    char *result=NULL;
    MdJsonStorage stored={.nodes=nodes,.spans=spans,.arena=arena,.node_cap=capacity,.arena_cap=size+1u,
                          .byte_cap=limit,.depth_limit=MD_JSON_WIDE_DEPTH_LIMIT};
    if (!nodes || (as_json && !spans) || !arena ||
        md_json_parse_document_into(&stored,json,size,NULL)!=MD_JSON_PARSE_OK) goto release;
    DocumentNodes view={stored.nodes,stored.count};
    int relation=0;
    if (envelope) {
        const char *version=document_number(&view,document_field(&view,0,"版"));
        const char *owner=document_string(&view,0,"判断ID");
        if (!version || strcmp(version,"1") || !owner || !*owner) goto release;
        relation=document_field(&view,0,field_review ? "報告" : "資料横断");
    }
    if (!document_node_is(&view,relation,MD_JSON_OBJECT)) goto release;
    if (as_json) {
        MdJsonSpan raw=spans[relation];
        size_t bytes=raw.end-raw.begin;
        char *literal=malloc(bytes+1u);
        if (!literal) goto release;
        memcpy(literal,json+raw.begin,bytes);
        literal[bytes]='\0';
        if (strpbrk(literal,"\x7f\xc2")) {
            result=escape_document_json(literal,bytes);
            free(literal);
        } else result=literal;
    } else {
        /* A large sealed result can expand into repeated citations and visible
           control escapes. Keep its output capacity independent of wire size. */
        size_t output_cap=MD_STRUCTURED_DISPLAY_EXPANSION*size+TEXT_CAP;
        if (output_cap<=MD_BINARY_OUTPUT_LIMIT) output_cap=MD_BINARY_OUTPUT_LIMIT+1u;
        char *output=malloc(output_cap);
        if (!output) goto release;
        output[0]='\0';
        MdWriter text={output,0,output_cap,true};
        bool rendered=field_review ? write_field_review_value(&text,&view,relation,english) :
                                     write_document_text(&text,&view,relation,english,format);
        if (rendered) result=format_document_text(&text,format);
        free(output);
    }
release:
    free(arena);
    free(spans);
    free(nodes);
    return result;
}

char *md_output_document_relation_wide(const char *relation,size_t size,bool english,const char *format)
{
    return render_wide_document(relation,size,false,english,format,false);
}

enum { SEARCH_MATCHED, SEARCH_SHOWN, SEARCH_DOCUMENTS, SEARCH_UNREADABLE, SEARCH_READ, SEARCH_COUNTS };
typedef struct { const char *term; size_t count[SEARCH_COUNTS]; } LineSearchSummary;

static bool search_count(const MdJson *j,int object,const char *key,size_t *out)
{
    const char *text=number_text(j,md_json_get(j,object,key));
    if (!text || !*text) return false;
    size_t value=0;
    for (;*text;++text) {
        size_t digit=(size_t)(*text-'0');
        if (value>(SIZE_MAX-digit)/10u) return false;
        value=value*10u+digit;
    }
    *out=value;
    return true;
}

static bool line_search_summary(const MdJson *j,int value,LineSearchSummary *summary)
{
    const char *granularity=string_field(j,value,"検索単位");
    summary->term=string_field(j,value,"検索語");
    if (!granularity || strcmp(granularity,"行") || !summary->term || !summary->term[0]) return false;
    const char *const keys[]={"一致行数","表示行数","資料件数","確認不能数","確認済資料数"};
    for (size_t i=0;i<SEARCH_COUNTS;++i)
        if (!search_count(j,value,keys[i],&summary->count[i])) return false;
    return summary->count[SEARCH_SHOWN]<=summary->count[SEARCH_MATCHED] &&
           summary->count[SEARCH_UNREADABLE]<=summary->count[SEARCH_DOCUMENTS] &&
           summary->count[SEARCH_READ]==summary->count[SEARCH_DOCUMENTS]-summary->count[SEARCH_UNREADABLE];
}

static bool search_report_line(const char *report,size_t size,size_t *offset,MdJson *j)
{
    if (*offset>=size) return false;
    const char *start=report+*offset;
    const char *end=memchr(start,'\n',size-*offset);
    if (!end || !md_json_parse(j,start,(size_t)(end-start))) return false;
    *offset=(size_t)(end-report)+1u;
    return true;
}

static bool write_line_search_summary(MdWriter *w,const LineSearchSummary *summary,bool english)
{
    md_write(w,english ? "Search “" : "検索語「");
    write_display(w,summary->term,DISPLAY_INLINE,false);
    const size_t *counts=summary->count;
    char label[256];
    int n=snprintf(label,sizeof label,english ?
        "”\nMatching lines %zu. Showing %zu. Documents checked %zu of %zu." :
        "」\n一致 %zu 行、表示 %zu 行。確認済み資料 %zu 件、全 %zu 件。",
        counts[SEARCH_MATCHED],counts[SEARCH_SHOWN],counts[SEARCH_READ],counts[SEARCH_DOCUMENTS]);
    if (n<0 || (size_t)n>=sizeof label) return false;
    md_write(w,label);
    if (!counts[SEARCH_READ])
        md_write(w,english ? "\nNone of the documents could be checked." : "\n確認できた資料がありません。");
    else if (!counts[SEARCH_MATCHED])
        md_write(w,english ? "\nNo matching lines in the documents checked." :
                             "\n確認できた資料に一致行はありません。");
    if (counts[SEARCH_SHOWN]<counts[SEARCH_MATCHED])
        md_write(w,english ? "\nThe report lists the lines within the per-original and line size limits." :
                             "\n原本ごとの表示上限と行の長さの上限に収まる行を表示します。");
    return w->ok;
}

static bool write_line_search_match(MdWriter *w,const MdJson *document,int projection,
                                   const MdJson *match,const char *id,bool english)
{
    const char *source=string_field(match,0,"資料ID"), *text=string_field(match,0,"本文");
    const char *line=number_text(match,md_json_get(match,0,"行"));
    int span=md_json_get(match,0,"原文位置");
    if (!source || strcmp(source,id) || !line || !text || !*text) return false;
    md_write(w,english ? "\nLine " : "\n行 ");
    md_write(w,line);
    md_write(w,english ? " / bytes " : " / バイト ");
    if (!write_byte_span(w,match,span)) return false;
    if (!write_ocr_position(w,document,projection,match,span,english)) return false;
    md_write(w,"\n> ");
    write_display(w,text,DISPLAY_QUOTATION,false);
    return w->ok;
}

static bool write_line_search_report(MdWriter *w,const char *report,size_t size,const char *owner,
                                     const LineSearchSummary *summary,bool english)
{
    MdJson doc, match;
    size_t offset=0, matched=0, shown=0, unreadable=0;
    LineSearchSummary header;
    const char *id;
    if (!owner || !search_report_line(report,size,&offset,&doc) ||
        !(id=string_field(&doc,0,"判断ID")) || strcmp(id,owner) ||
        !line_search_summary(&doc,md_json_get(&doc,0,"報告"),&header) ||
        strcmp(header.term,summary->term)) return false;
    const char *version=number_text(&doc,md_json_get(&doc,0,"版"));
    if (!version || strcmp(version,"1")) return false;
    for (size_t i=0;i<SEARCH_COUNTS;++i)
        if (header.count[i]!=summary->count[i]) return false;

    for (size_t i=0;i<summary->count[SEARCH_DOCUMENTS];++i) {
        if (!search_report_line(report,size,&offset,&doc)) return false;
        int source=md_json_get(&doc,0,"資料"), projection=md_json_get(&doc,source,"資料構造");
        id=string_field(&doc,source,"資料ID");
        const char *attribution=string_field(&doc,source,"出所");
        const char *state=string_field(&doc,0,"確認状態");
        size_t local_matches, local_shown, long_lines;
        if (!id || !state || !search_count(&doc,0,"一致行数",&local_matches) ||
            !search_count(&doc,0,"表示行数",&local_shown) || !search_count(&doc,0,"長すぎる行数",&long_lines) ||
            local_matches>summary->count[SEARCH_MATCHED]-matched ||
            local_shown>summary->count[SEARCH_SHOWN]-shown ||
            local_shown>local_matches || long_lines>local_matches-local_shown) return false;
        bool readable=!strcmp(state,"確認済");
        if (!readable && (strcmp(state,"読み取り不能") || local_matches)) return false;
        matched+=local_matches;
        shown+=local_shown;
        if (!readable) ++unreadable;
        md_write(w,"\n\n");
        if (!write_source(w,&doc,source,english)) return false;
        if (attribution && *attribution) {
            md_write(w," ");
            write_display(w,attribution,DISPLAY_INLINE,false);
        }
        write_projection_page(w,&doc,projection,english);
        if (!readable) md_write(w,english ? " / Unreadable" : " / 読み取り不能");
        else {
            char note[160];
            int n=snprintf(note,sizeof note,english ?
                "\nMatching lines %zu. Showing %zu. Lines over the size limit %zu." :
                "\n一致 %zu 行、表示 %zu 行、長さの上限を超えた行 %zu 行。",
                local_matches,local_shown,long_lines);
            if (n<0 || (size_t)n>=sizeof note) return false;
            md_write(w,note);
        }
        for (size_t k=0;k<local_shown;++k) {
            if (!search_report_line(report,size,&offset,&match) ||
                !write_line_search_match(w,&doc,projection,&match,id,english)) return false;
        }
    }
    return w->ok && offset==size && matched==summary->count[SEARCH_MATCHED] &&
           shown==summary->count[SEARCH_SHOWN] && unreadable==summary->count[SEARCH_UNREADABLE];
}

static char *render_line_search(const MdJson *j,int root,int blocks,bool english,const void *report,size_t size)
{
    int first=node_is(j,blocks,MD_JSON_ARRAY) ? j->nodes[blocks].child : -1;
    int value=md_json_get(j,first,"値");
    LineSearchSummary summary;
    if (!line_search_summary(j,value,&summary) || size>MD_BINARY_OUTPUT_LIMIT) return NULL;
    size_t cap=TEXT_CAP+6u*size;
    char *text=malloc(cap);
    if (!text) return NULL;
    text[0]='\0';
    MdWriter w={text,0,cap,true};
    bool ok=write_line_search_summary(&w,&summary,english);
    if (ok && report && size)
        ok=write_line_search_report(&w,report,size,string_field(j,root,"識別"),&summary,english);
    else if (ok)
        md_write(&w,english ? "\nThe line report is unavailable." : "\n行本文の報告を読み出せません。");
    if (ok && w.ok) return text;
    free(text);
    return NULL;
}

static char *render_speech_output(const MdJson *j,int blocks,bool english)
{
    if (!node_is(j,blocks,MD_JSON_ARRAY)) return NULL;
    int block=j->nodes[blocks].child;
    const char *kind=string_field(j,block,"種別");
    if (!kind || strcmp(kind,"JSON") || j->nodes[block].next>=0) return NULL;
    int value=md_json_get(j,block,"値");
    int output=md_json_get(j,value,"記録出力");
    const char *source=string_field(j,value,"元判断");
    const char *state=string_field(j,value,"保存状態");
    const char *name=string_field(j,output,"名称");
    const char *bytes=number_text(j,md_json_get(j,output,"バイト数"));
    const char *hash=string_field(j,output,"SHA256");
    const char *judgment=string_field(j,0,"識別");
    if (!source || !state || !name || strcmp(name,"answer.wav") || !bytes || !hash || !judgment) return NULL;

    char text[TEXT_CAP]="";
    MdWriter w={text,0,sizeof text,true};
    md_write(&w,english ? "Recorded answer.wav from response " : "応答 ");
    write_display(&w,source,DISPLAY_INLINE,false);
    md_write(&w,english ? " (" : " の音声を answer.wav として記録しました（");
    md_write(&w,bytes);
    md_write(&w,english ? " bytes).\nSHA-256 " : " バイト）。\nSHA-256 ");
    write_display(&w,hash,DISPLAY_INLINE,false);
    md_write(&w,english ? "\nRead the WAV with --read-binary-result " :
                         "\nWAVを取り出すには --read-binary-result ");
    write_display(&w,judgment,DISPLAY_INLINE,false);
    if (!strcmp(state,"送出予定"))
        md_write(&w,english ? "\nThe save request has been queued. Check its outcome." :
                             "\n保存要求を受け付けました。作用結果で保存の成否を確認できます。");
    else if (!strcmp(state,"許可なし"))
        md_write(&w,english ? "\nSaving requires permission for the destination in this conversation." :
                             "\n保存先への書き出しには、この会話での許可が必要です。");
    else if (!strcmp(state,"要求なし"))
        md_write(&w,english ? "\nUse 'Save the result' to save it to an authorized outbox." :
                             "\n許可済みの保存先へ出力するには「この結果を保存して」と入力してください。");
    else return NULL;
    return w.ok ? md_copy(text) : NULL;
}

static void write_science_label(MdWriter *w,const char *label,bool english)
{
    static const LocalLabel labels[]={
        {"無記憶過程","the same memoryless process"},
        {"モル反応熱","molar reaction enthalpy"},
        {"向き","field direction"}, {"外向き","outward"}, {"内向き","inward"},
        {"分布的発散","distributional divergence including the origin"}
    };
    write_label(w,label,english,labels,sizeof labels/sizeof *labels);
}

static bool write_science_amount(MdWriter *w,const MdJson *j,int amount)
{
    const char *type=string_field(j,amount,"種別");
    if (!type || strcmp(type,"数量")) return render_value(w,j,amount);
    const char *unit=string_field(j,amount,"単位ID");
    if (!unit || !render_value(w,j,md_json_get(j,amount,"値"))) return false;
    md_write(w," ");
    write_display(w,md_knowledge_unit_symbol(unit),DISPLAY_INLINE,false);
    return w->ok;
}

static bool write_science_candidate(MdWriter *w,const MdJson *j,int item,bool english)
{
    int conditions=md_json_get(j,item,"前提"), calculation=md_json_get(j,item,"計算");
    const char *option=string_field(j,item,"選択肢");
    if (!node_is(j,conditions,MD_JSON_ARRAY) || j->nodes[conditions].child<0) return false;
    md_write(w,english ? "\n- Assuming " : "\n- ");
    for (int i=j->nodes[conditions].child;i>=0;i=j->nodes[i].next) {
        const char *role=string_field(j,i,"役割");
        int assumption=md_json_get(j,i,"値");
        if (!role || assumption<0) return false;
        write_science_label(w,role,english);
        if (!node_is(j,assumption,MD_JSON_TRUE)) {
            md_write(w," = ");
            const char *named=node_string(j,assumption);
            if (named) write_science_label(w,named,english);
            else if (!write_science_amount(w,j,assumption)) return false;
        }
        if (j->nodes[i].next>=0) md_write(w,english ? " and " : "、");
    }
    md_write(w,english ? ", " : "の場合、");
    if (calculation>=0) {
        if (!node_is(j,calculation,MD_JSON_OBJECT)) return false;
        int pi=md_json_get(j,calculation,"πの係数"), probability=md_json_get(j,calculation,"確率");
        if (pi>=0) {
            if (!write_science_amount(w,j,pi)) return false;
            md_write(w," × π");
        } else if (probability>=0) {
            md_write(w,english ? "probability is " : "確率は ");
            if (!write_science_amount(w,j,probability)) return false;
        } else return false;
        md_write(w,english ? ". " : "。");
    }
    if (option) {
        md_write(w,english ? "Choice " : "選択肢 ");
        write_display(w,option,DISPLAY_INLINE,false);
        md_write(w,english ? " matches." : " が一致します。");
    } else {
        md_write(w,english ? "The choice is unresolved under these premises." : "この前提での選択肢は未確定です。");
    }
    return w->ok;
}

static char *render_science_conditions(const MdJson *j,int blocks,bool english)
{
    int block=node_is(j,blocks,MD_JSON_ARRAY) ? j->nodes[blocks].child : -1;
    int result=md_json_get(j,md_json_get(j,block,"値"),"結果");
    int missing=md_json_get(j,result,"必要条件"), alternatives=md_json_get(j,result,"条件付き候補");
    if (!node_is(j,missing,MD_JSON_ARRAY) || !node_is(j,alternatives,MD_JSON_ARRAY)) return NULL;
    char text[TEXT_CAP];
    MdWriter w={text,0,sizeof text,true};
    md_write(&w,english ? "The choice depends on the following premises." : "選択肢を確定するには、次の前提が必要です。");
    for (int i=j->nodes[missing].child;i>=0;i=j->nodes[i].next) {
        const char *name=node_string(j,i);
        if (!name) return NULL;
        md_write(&w,"\n- ");
        write_science_label(&w,name,english);
    }
    int amount=md_json_get(j,result,"反応量");
    if (amount>=0) {
        md_write(&w,english ? "\n\nCalculated amount reacting " : "\n\n計算できた反応量は ");
        if (!write_science_amount(&w,j,amount)) return NULL;
        md_write(&w,english ? "." : " です。");
    }
    if (j->nodes[alternatives].child>=0)
        md_write(&w,english ? "\n\nConditional results" : "\n\n前提ごとの計算結果");
    for (int i=j->nodes[alternatives].child;i>=0;i=j->nodes[i].next)
        if (!write_science_candidate(&w,j,i,english)) return NULL;
    return w.ok ? md_copy(text) : NULL;
}

static bool text_has_prefix(const char *text,const char *prefix)
{
    return text && prefix && strncmp(text,prefix,strlen(prefix))==0;
}

static const char *meaning_not_bound_text(bool english)
{
    return english ?
        "I couldn't pin down the intent. Tell me the subject and what you'd like me to do, such as explain, translate, or summarize it." :
        "入力の意図を一つに絞れません。説明・翻訳・要約など、対象と希望する処理を教えてください。";
}

static char *render_chat_history_status(const MdJson *j,int blocks,bool english)
{
    int block=node_is(j,blocks,MD_JSON_ARRAY) ? j->nodes[blocks].child : -1;
    if (block<0 || strcmp(string_field(j,block,"種別") ? string_field(j,block,"種別") : "",
                           "会話処理状況")) return NULL;
    const char *state=string_field(j,block,"状態"), *reason=string_field(j,block,"理由");
    if (!state) return NULL;
    const char *original=string_field(j,block,"元依頼");
    char text[TEXT_CAP];
    MdWriter w={text,0,sizeof text,true};
    bool partial=!strcmp(state,"部分確定") || (reason &&
                  (strstr(reason,"PARTIAL") || strstr(reason,"SUSPEND")));
    md_write(&w,english ? "The previous turn was not confirmed as a complete answer. " :
                          "前回の処理は回答として確定していません。");
    if (original && *original) {
        md_write(&w,english ? "The prior request was “" : "前回の依頼「");
        write_display(&w,original,DISPLAY_INLINE,false);
        md_write(&w,english ? "”. " : "」");
    }
    if (partial) {
        md_write(&w,english ? "Only part of the result was settled; the unresolved part remains unanswered." :
                              "一部だけが確定し、未確定部分は回答されていません。");
    } else if (reason && !strcmp(reason,"CAPABILITY_UNAVAILABLE")) {
        md_write(&w,meaning_not_bound_text(english));
    } else if (reason && (text_has_prefix(reason,"CHAT_LANGUAGE_UNSUPPORTED") ||
                          text_has_prefix(reason,"CHAT_TARGET_UNSUPPORTED"))) {
        md_write(&w,english ? "The input could not be connected to a supported meaning and operation." :
                              "入力の意味を対応可能な処理に結び付けられませんでした。");
    } else if (reason && (text_has_prefix(reason,"CHAT_TARGET") ||
                          text_has_prefix(reason,"CONTEXT_REFERENCE"))) {
        md_write(&w,english ? "The referenced subject or information could not be resolved." :
                              "参照先または必要な情報を確定できませんでした。");
    } else if (reason && (!strcmp(reason,"WEB_NOT_ALLOWED") || strstr(reason,"PERMISSION") ||
                          strstr(reason,"NOT_ALLOWED"))) {
        md_write(&w,english ? "The required permission was not available, so the action was not performed." :
                              "必要な許可を確認できず、作用は実行されていません。");
    } else if (text_has_prefix(reason,"WEB_")) {
        md_write(&w,english ? "Required external information was not obtained, so a grounded answer was not confirmed." :
                              "必要な外部情報を取得できず、根拠付きの回答を確定できませんでした。");
    } else {
        md_write(&w,english ? "The recorded processing conditions were not met, so the request remains incomplete." :
                              "記録された処理条件が満たされず、依頼は未完了です。");
    }
    md_write(&w,english ? " The original request remains unanswered." : " 元の依頼への回答はまだありません。");
    return w.ok ? md_copy(text) : NULL;
}

static char *render_body_with_report(const MdJson *j,int root,bool english,const void *report,size_t size,
                                     const MdReportView parts[MD_COMPOUND_LIMIT]) {
    int body=md_json_get(j,root,"本体");
    const char *state = string_field(j,body,"状態");
    const char *reason = string_field(j,body,"理由");
    if (!state || !reason) return NULL;
    if (!strcmp(reason,"ACTOR_MEMORY_MISSING_PREMISE"))
        return md_copy(english?"No recorded premise is available in this scope.":"この範囲で使える前提が記録されていません。");
    if (!strcmp(reason,"ACTOR_MEMORY_MISSING_ANTECEDENT"))
        return md_copy(english?"Which subject in this scope do you mean?":"この範囲のどの対象を指していますか。");
    if (!strcmp(reason,"ACTOR_MEMORY_CONFLICT"))
        return md_copy(english?"The recorded premises conflict or identify multiple sources.":"記録された前提が食い違うか、訂正元が複数あります。");
    const char *locale = string_field(j,md_json_get(j,body,"表示制約"),"言語");
    if (locale && (!strcmp(locale,"en") || !strcmp(locale,"ja"))) english = !strcmp(locale,"en");
    if (!strcmp(reason,"RELATION_DOCUMENT_DISPLAY_BUDGET_TOO_SMALL"))
        return md_copy(english ? "The full assessment exceeds the character limit. Choose a higher limit." :
                                 "判定全体が指定の文字数を超えます。上限を増やしてください。");
    if (!strcmp(reason,"RELATION_DOCUMENT_REPORT_UNAVAILABLE"))
        return md_copy(document_report_unavailable(english));
    int relation=md_json_get(j,body,"資料横断");
    if (relation>=0) {
        const char *format=string_field(j,body,"資料表示形式");
        return report ? render_wide_document(report,size,true,english,format,false) :
                        md_output_document_relation(j,relation,english,format);
    }
    int blocks = md_json_get(j,body,"成果ブロック");
    if (!strcmp(reason,"CHAT_REDISPLAYED")) {
        char *status=render_chat_history_status(j,blocks,english);
        if (status) return status;
    }
    if (!strcmp(reason,"DOCUMENT_FIELDS_COMPARED") && node_is(j,blocks,MD_JSON_ARRAY)) {
        int value=md_json_get(j,j->nodes[blocks].child,"値");
        if (md_json_get(j,value,"記録出力")>=0)
            return report ? render_wide_document(report,size,true,english,NULL,true) :
                            md_copy(document_report_unavailable(english));
    }
    if (!strcmp(reason,"SCIENCE_CHOICE_CONDITIONAL")) return render_science_conditions(j,blocks,english);
    if (!strcmp(reason,"SCIENCE_QUESTION_AMBIGUOUS"))
        return md_copy(english ? "This question matches more than one scientific model. Please specify the intended quantity or condition." :
                                 "この質問には複数の科学モデルが当てはまります。求める量か条件を絞ってください。");
    if (!strcmp(reason,"SPEECH_OUTPUT_READY")) return render_speech_output(j,blocks,english);
    if (!strcmp(reason,"SPEECH_SOURCE_UNAVAILABLE"))
        return md_copy(english ? "There is no available response matching that reference in this conversation." :
                                 "この会話で音声にできる応答を参照先から特定できません。");
    if (!strcmp(reason,"SPEECH_OUTPUT_UNAVAILABLE"))
        return md_copy(english ? "The voice for this response is unavailable in this environment." :
                                 "この環境では応答の言語に対応する音声を利用できません。");
    if (!strcmp(reason,"SPEECH_OUTPUT_LIMIT"))
        return md_copy(english ? "The response exceeds the supported speech output limit." :
                                 "応答が音声出力の上限を超えています。");
    if (!strcmp(reason,"SPEECH_SOURCE_CHANGED"))
        return md_copy(english ? "The source response has changed. Request a new WAV from the current response." :
                                 "音声の元になった応答が変わりました。現在の応答からWAVを作り直せます。");
    if (!strcmp(reason,"DOCUMENT_LINE_SEARCHED")) return render_line_search(j,root,blocks,english,report,size);
    if (!strcmp(reason,"DOCUMENT_SEARCH_SOURCE_CHANGED"))
        return md_copy(english ? "The saved search no longer matches the available sources. Run the search again." :
                                 "検索結果の資料が変わりました。現在の資料で検索し直せます。");
    int question = md_json_get(j,body,"質問");
    int saved_choice=md_json_get(j,body,"選択問題");
    const char *choice_mode=string_field(j,saved_choice,"候補判定");
    if (blocks<0 && choice_mode && !strcmp(choice_mode,"独立資料")) {
        char note[TEXT_CAP]="";
        MdWriter w={note,0,sizeof note,true};
        if (!strcmp(reason,"RESEARCH_EVIDENCE_CONFLICT"))
            md_write(&w,english ? "The available evidence leaves competing claims." : "資料の根拠が競合するため、候補を確定できません。");
        else md_write(&w,english ? "More independent evidence is needed to select a choice." :
                                   "候補を選ぶには、別の出所から直接裏付ける資料が必要です。");
        return write_independent_sources(&w,j,md_json_get(j,saved_choice,"候補"),english) ? md_copy(note) : NULL;
    }
    if (blocks >= 0) {
        char *result = render_blocks(j,body,blocks,state,english);
        if (!result || question < 0) return result;
        char *prompt = render_dialogue_question(j,question,english);
        if (!prompt) { free(result); return NULL; }
        size_t bytes = strlen(result)+strlen(prompt)+3u;
        char *combined = malloc(bytes);
        if (combined) (void)snprintf(combined,bytes,"%s\n\n%s",result,prompt);
        free(prompt);
        free(result);
        return combined;
    }
    if (question >= 0) return render_dialogue_question(j,question,english);
    if (!strcmp(reason,"DIALOGUE_MULTIPLE_QUESTIONS"))
        return render_ambiguous_reference(j,body,english,true);
    if (!strcmp(reason,"DIALOGUE_QUESTION_MISSING"))
        return md_copy(english ? "No pending question matches this reply." :
                                 "この返答に対応する未回答の質問が見つかりません。");
    if (!strcmp(reason,"DIALOGUE_CORRECTION_UNCHANGED"))
        return md_copy(english ? "The original and replacement references are the same." :
                                 "差し替え前と差し替え後の参照先が同じです。");
    if (!strcmp(reason,"DIALOGUE_CORRECTION_TARGET_MISSING"))
        return md_copy(english ? "The replacement or the result to revise is unavailable in this conversation." :
                                 "差し替え先、または訂正する結果をこの会話で特定できません。");
    if (!strcmp(reason,"DIALOGUE_CORRECTION_PREMISE_CONFLICT"))
        return md_copy(english ? "The stated previous amount differs from the amount recorded for that group." :
                                 "指定された訂正前の数量が、この群の記録と一致しません。");
    if (!strcmp(reason,"DIALOGUE_CORRECTION_AMBIGUOUS"))
        return md_copy(english ? "Several results use that reference. Which result should be revised?" :
                                 "同じ参照先を使った結果が複数あります。どの結果を訂正しますか？");
    if (!strcmp(reason,"DIALOGUE_CORRECTION_UNAVAILABLE"))
        return md_copy(english ? "This result could not be recomputed with the replacement." :
                                 "指定の参照先に差し替えて、この結果を再計算できません。");
    if (!strcmp(reason,"CHAT_COMPARISON_UNAVAILABLE"))
        return md_copy(english ? "There is no supported common basis for comparing these inputs." :
                                 "指定された対象を比較できる共通の基準が見つかりません。");
    if (!strcmp(reason,"DIALOGUE_SELECTION_INVALID"))
        return md_copy(english ? "That choice is unavailable for this question." :
                                 "その選択肢はこの質問には使えません。");
    if (!strcmp(reason,"DIALOGUE_TOPIC_CHANGED"))
        return md_copy(english ? "The conversation has moved to a new topic." :
                                 "新しい話題に切り替えました。");
    if (!strcmp(reason,"DIALOGUE_TOPIC_IN_GROUP"))
        return md_copy(english ? "A topic change needs its own request." :
                                 "話題の切り替えは一つの依頼として指定してください。");
    if (!strcmp(reason,"CHAT_LANGUAGE_REQUIRED"))
        return md_copy(english ? "Which language should I translate into?" : "何語に翻訳しますか？");
    if (!strcmp(reason,"CHAT_DRAFT_TRANSLATION_REQUIRED"))
        return md_copy(english ? "I could not translate the supplied message into the requested language." :
                                 "指定された言語に伝達内容を翻訳できませんでした。");
    if (!strcmp(reason,"CHAT_DRAFT_CONTEXT_REQUIRED"))
        return md_copy(english ? "What is the draft for, or who will read it?" :
                                 "起草する文の目的、または読者を教えてください。");
    if (!strcmp(reason,"CHAT_PROHIBITION_UNSUPPORTED"))
        return md_copy(english ? "I could not verify that the requested exclusion is satisfied." :
                                 "指定された禁止事項を満たせるか確認できません。");
    if (!strcmp(reason,"CHAT_PROHIBITION_CONFLICT"))
        return md_copy(english ? "The requested exclusion conflicts with the text to be preserved." :
                                 "変更せずに残す必要がある内容と、指定の禁止事項が競合しています。");
    if (!strcmp(reason,"CHAT_LANGUAGE_INPUT_INVALID"))
        return md_copy(english ? "This text cannot be used for the requested language operation." :
                                 "この本文は指定された言語操作の入力として扱えません。");
    if (!strcmp(reason,"CHAT_LANGUAGE_UNSUPPORTED"))
        return md_copy(english ? "No passage could be converted with the supported language rules." :
                                 "現在の言語規則で変換できる箇所がありません。");
    if (!strcmp(reason,"CHAT_TARGET_UNSUPPORTED"))
        return md_copy(english ? "This result does not identify a single passage the operation can use." :
                                 "参照した結果から、この操作に使う一つの文章を確定できません。");
    if (!strcmp(reason,"WEB_SELECTION_UNAVAILABLE"))
        return md_copy(english ? "That candidate is not available in the permitted discovery results." :
                                 "許可範囲の探索結果にその候補がありません。");
    if (!strcmp(reason,"SOURCE_CONTEXT_INVALID"))
        return md_copy(english ? "I couldn't find a preceding ordered acquisition to resume." :
                                 "続行できる直前の連続取得を確認できませんでした。");
    if (!strcmp(reason,"NO_PENDING_DIRECT_URL"))
        return md_copy(english ? "The preceding acquisition has no URLs left to fetch." :
                                 "前回の取得に未接続のURLは残っていません。");
    if (!strcmp(reason,"WEB_CONTINUATION_ALREADY_OBSERVED"))
        return md_copy(english ? "The next URL was already observed. The acquisition stopped there." :
                                 "次のURLはすでに観測済みです。そこで取得を停止しました。");
    if (!strcmp(reason,"WEB_CONTINUATION_SOURCE_FAILED"))
        return md_copy(english ? "The preceding acquisition attempt failed, so the sequence stopped." :
                                 "前回の取得処理が失敗したため、続行を停止しました。");
    if (!strcmp(reason,"WEB_START_LIMIT"))
        return md_copy(english ? "The request reached its limit for new connections." :
                                 "今回の依頼で接続を開始できる回数の上限に達しました。");
    if (!strcmp(reason,"WEB_NOT_ALLOWED"))
        return md_copy(english ? "This request has no grant for that web host." : "この取得先ホストは許可されていません。");
    if (!strcmp(reason,"WEB_OUTCOME_UNKNOWN"))
        return md_copy(english ? "The previous acquisition outcome is unknown. No new request was issued." :
                                 "前回の取得結果が不明です。再取得は行いませんでした。");
    if (!strcmp(reason,"WEB_CACHED"))
        return md_copy(english ? "The acquired source in this conversation was reused." :
                                 "会話内で取得済みの資料を参照しました。");
    if (!strcmp(reason,"WEB_COMPOUND_ACQUIRED"))
        return md_copy(english ? "The source was acquired for this request." : "この依頼の資料を取得しました。");
    if (!strcmp(reason,"WEB_SOURCE_REQUIRED"))
        return md_copy(english ? "Acquisition is required to continue this part." :
                                 "この項目を進めるには原典の取得が必要です。");
    if (!strcmp(reason,"WEB_RESOURCE_LIMIT"))
        return md_copy(english ? "The acquisition reached its data limit." : "取得できるデータ量の上限に達しました。");
    if (!strcmp(reason,"WEB_RATE_LIMIT"))
        return md_copy(english ? "The source declined the request because of its rate limit." :
                                 "取得先のアクセス回数制限により保留しました。");
    if (!strcmp(reason,"WEB_RETRY_OBSERVED"))
        return md_copy(english ? "The source reported a temporary failure with Retry-After." :
                                 "取得先から一時的な失敗とRetry-Afterを受け取りました。");
    if (!strcmp(reason,"WEB_REDIRECT_RETRY_DEFERRED"))
        return md_copy(english ? "The redirect response instructed us to wait before continuing." :
                                 "転送元の応答に含まれる待機指示に従って取得を保留しました。");
    if (!strcmp(reason,"WEB_RETRY_DEFERRED")) {
        int retry=md_json_get(j,body,"再取得判断");
        const char *source=string_field(j,retry,"元受領ID");
        char message[256];
        int length=snprintf(message,sizeof message,english ?
            "Acquisition is on hold for this host. Receipt %s." :
            "このホストへの再取得を保留しました。元の受領記録は %s です。",source ? source : "");
        return length>=0 && (size_t)length<sizeof message ? md_copy(message) : NULL;
    }
    if (!strcmp(reason,"WEB_SOURCE_UNAVAILABLE"))
        return md_copy(english ? "No usable source was acquired." : "使える原典を取得できませんでした。");
    if (!strcmp(reason,"WEB_EVIDENCE_EXPIRED"))
        return md_copy(english ? "The earlier web source is outside its reuse period. Name the subject to request a fresh source." :
                                 "前に取得したWeb資料は再利用できる期間を過ぎています。新しい資料を取得するため、主題を指定してください。");
    if (!strcmp(reason,"CHAT_CONTEXT_UNAVAILABLE"))
        return md_copy(english ? "I couldn't link that question to a clear earlier topic. Please name the subject or statement you want to discuss." :
                                 "質問を前の話題に結び付けられませんでした。説明してほしい対象や発言を教えてください。");
    if (!strcmp(reason,"CHAT_TARGET_MISSING"))
        return md_copy(english ? "Which document, text, or preceding result should I use?" :
                                 "どの資料、文章、または前の結果を使いますか？");
    if (!strcmp(reason,"CHAT_EXPLANATION_FOCUS_REQUIRED"))
        return md_copy(english ? "Which part of that explanation would you like me to expand?" :
                                 "どの部分をもう少し詳しく説明しましょうか？");
    if (!strcmp(reason,"CHAT_TARGET_PARTIAL"))
        return md_copy(english ? "The referenced result is only partially resolved." :
                                 "参照した結果には未確定の部分があります。");
    if (!strcmp(reason,"CHAT_INPUT_CONSTRAINT_UNRESOLVED"))
        return md_copy(english ? "I understood the main request, but not one of its added instructions. Please clarify just that part." :
                                 "依頼の中心は分かりましたが、追加指示の一部を確定できません。該当部分だけ言い換えてください。");
    if (!strcmp(reason,"CHAT_CONSTRAINT_UNAVAILABLE") || !strcmp(reason,"CHAT_RESOURCE_LIMIT"))
        return md_copy(english ? "The requested presentation or amount exceeded the supported range." :
                                 "指定された形式または分量は、現在扱える範囲を超えています。");
    if (!strcmp(reason,"CHAT_NO_EXTRACT"))
        return md_copy(english ? "No complete passage fits the request." :
                                 "依頼に合うまとまった箇所を見つけられません。");
    if (!strcmp(reason,"WEB_CLAIM_REGISTERED"))
        return md_copy(english ? "The source's explicit claim was recorded with its source and conditions." :
                                 "取得資料の明示された主張を、原典位置と適用条件付きで記録しました。");
    if (!strcmp(reason,"DOCUMENT_REGISTERED"))
        return md_copy(english ? "The document is available as source material." : "資料を参照できるように登録しました。");
    if (!strcmp(reason,"DOCUMENT_UNREADABLE_REGISTERED"))
        return md_copy(english ? "The attachment's identity was recorded. Its contents could not be read." :
                                 "資料の識別情報を記録しました。本文は読み取れませんでした。");
    if (!strcmp(reason,"TRANSLATION_PRIOR_REQUIRED"))
        return md_copy(english ? "This conversation has no matching confirmed translation to revise." : "この会話で文体を変える確定訳を特定できません。");
    if (!strcmp(reason,"TRANSLATION_UNRESOLVED"))
        return md_copy(english ? "I could not establish the meaning of the full source text." : "対応する語義と文型から原文全体の意味を確定できません。");
    if (!strcmp(reason,"DOCUMENT_REVIEW_SOURCES_UNREADABLE"))
        return md_copy(english ? "Neither source has readable text to compare." :
                                 "2つの資料とも、比較に使える本文を読み取れませんでした。");
    if (!strcmp(reason,"DOCUMENT_REVIEW_FIELDS_REQUIRED"))
        return md_copy(english ? "No labeled fields were found in the available text. Specify the fields to compare." :
                                 "読み取った本文に項目名付きの記載が見つかりませんでした。比較する項目名を指定してください。");
    if (!strcmp(reason,"DOCUMENT_REVIEW_FIELD_LIMIT"))
        return md_copy(english ? "The documents contain more than 16 distinct field labels. Specify the fields to compare." :
                                 "資料の項目名が16件を超えています。比較する項目名を指定してください。");
    if (!strcmp(reason,"DOCUMENT_REVIEW_PAIR_REQUIRED"))
        return md_copy(english ? "Attach the two documents to compare in this conversation." : "この会話に比較する資料を2件添付してください。");
    if (!strcmp(reason,"DOCUMENT_REVIEW_PAIR_AMBIGUOUS"))
        return md_copy(english ? "More than two documents are available. Attach the intended pair in a new topic." : "この話題には資料が3件以上あります。比較する2件を新しい話題に添付してください。");
    if (!strcmp(reason,"DOCUMENT_REVIEW_NO_PREVIOUS"))
        return md_copy(english ? "There is no earlier document comparison in this topic." : "この話題に以前の資料比較はありません。");
    if (!strcmp(reason,"HYPOTHESIS_OBSERVATION_REQUIRED"))
        return md_copy(english ? "The observation needs unambiguous support before possible explanations can be considered." :
                                 "仮説候補を挙げるには、観測した関係が明確に支持されている必要があります。");
    if (!strcmp(reason,"HYPOTHESIS_RULE_REQUIRED"))
        return md_copy(english ? "No active rule supplies a possible explanation for this observation." :
                                 "この観測に対応する仮説候補を、登録済みの規則から見つけられませんでした。");
    if (!strcmp(reason,"RESEARCH_MORE_EVIDENCE"))
        return md_copy(english ? "Some choices still lack support or refutation. Add evidence and recheck the same question." :
                                 "支持または反証が未確認の選択肢があります。根拠資料を追加して同じ問題を再判定できます。");
    if (!strcmp(reason,"RESEARCH_EVIDENCE_CONFLICT"))
        return md_copy(english ? "The sources conflict or support several choices. The decision is on hold." :
                                 "根拠が競合するか、複数の候補が支持されています。採否を保留しました。");
    if (!strcmp(reason,"RESEARCH_NO_SUPPORTED_CHOICE"))
        return md_copy(english ? "The available evidence refutes every choice." :
                                 "確認した根拠はすべての選択肢を反証しています。");
    if (!strcmp(reason,"RESEARCH_QUESTION_UNAVAILABLE"))
        return md_copy(english ? "No previous choice question is available in this topic." :
                                 "この話題で再判定する選択問題を特定できません。");
    if (!strcmp(reason,"RESEARCH_SCOPE_UNRESOLVED"))
        return md_copy(english ? "The subject identity, reference time, or applicable conditions are missing or conflicting. The decision is on hold." :
                                 "対象の識別、基準時点、適用条件のいずれかが不足または競合しているため、判定を保留しました。");
    if (!strcmp(reason,"RESEARCH_FORM_UNRESOLVED"))
        return md_copy(english ? "I could not identify the question and its labelled choices." :
                                 "問題文と記号付きの選択肢を特定できません。");
    if (!strcmp(reason,"RESEARCH_SOURCE_UNRESOLVED") || !strcmp(reason,"RESEARCH_SOURCE_UNAVAILABLE"))
        return md_copy(english ? "The source could not be used for this assessment." :
                                 "指定の根拠資料をこの判定に使用できません。");
    if (!strcmp(reason,"DOCUMENT_RANGE_PERIOD_UNRESOLVED"))
        return md_copy(english ? "Specify the year of the guidance to compare." : "比較する見通しの対象年を指定してください。");
    if (!strcmp(reason,"DOCUMENT_RANGE_HISTORY_MISSING"))
        return md_copy(english ? "Two dated ranges for the same issuer, metric and year are required." :
                                 "同じ発表主体・指標・対象年について、発表日の異なる二つの範囲が必要です。");
    if (!strcmp(reason,"DOCUMENT_RANGE_UNCERTAIN") || !strcmp(reason,"DOCUMENT_RANGE_NOT_COMPARABLE") ||
        !strcmp(reason,"DOCUMENT_RANGE_INVALID") || !strcmp(reason,"DOCUMENT_RANGE_CONFLICT"))
        return md_copy(english ? "The attached sources do not establish comparable ranges." :
                                 "添付資料から比較可能な範囲を確定できません。発表日・指標・単位を確認してください。");
    if (!strcmp(reason,"DOCUMENT_NOT_AVAILABLE"))
        return md_copy(english ? "There is no matching document to cite." : "照会対象の資料を特定できません。");
    if (!strcmp(reason,"FICTION_SOURCE_UNAVAILABLE"))
        return md_copy(english ? "Which story would you like to revise? This topic has no saved story brief." :
                               "どの物語を書き直しますか。この話題には再利用できる物語の設定がありません。");
    if (!strcmp(reason,"FICTION_CONSTRAINT_UNRESOLVED"))
        return md_copy(english ? "Which story constraints should I use? I can use one protagonist, one setting, up to three props, and one to eight sentences." :
                    "物語の条件を確認させてください。主人公と舞台は各一つ、小道具は三つまで、本文は一文から八文で指定できます。");
    if (!strcmp(reason,"DIALOGUE_TOPIC_NOT_FOUND"))
        return md_copy(english ? "I couldn't find that topic in the confirmed statements in this conversation." :
                                 "この会話で確定した発言には、指定された話題が見つかりませんでした。");
    if (!strcmp(reason,"DISCOURSE_RELATION_SUBJECT_UNRESOLVED"))
        return md_copy(english ? "Which subject does the pronoun refer to? Give the name in your premise or question." :
                                 "その代名詞が指す対象を特定できません。前提や質問に対象の名前を添えてください。");
    if (!strcmp(reason,"DIALOGUE_TOPIC_AMBIGUOUS"))
        return md_copy(english ? "Several earlier statements match. Quote the full statement you want to return to." :
                                 "この話題に合う発言が複数あります。戻りたい発言の全文を「」に入れて指定してください。");
    if (!strcmp(reason,"DIALOGUE_TOPIC_SELECTOR_INCOMPLETE") || !strcmp(reason,"DIALOGUE_TOPIC_REMARK_LIMIT"))
        return md_copy(english ? "Give the topic name and put any new remark after it in a short sentence." :
                                 "戻りたい話題の名前を指定してください。付け加える内容があれば、その後に短い文で書いてください。");
    if (!strcmp(reason,"CONTEXT_REFERENCE_UNAVAILABLE"))
        return md_copy(english ? "No available result matches that reference." : "その指示語が示す利用可能な結果がありません。");
    if (!strcmp(reason,"CONTEXT_REFERENCE_AMBIGUOUS"))
        return render_ambiguous_reference(j,body,english,false);
    if (!strcmp(reason,"EFFECT_SEPARATE_REQUEST_REQUIRED"))
        return md_copy(english ? "Request the local save in its own turn after the result is available." :
                                 "成果が確定したあと、保存を単独の入力で指定してください。");
    if (!strcmp(reason,"EFFECT_RESULT_LIMIT"))
        return md_copy(english ? "The selected result exceeds the authorized save size." :
                                 "指定した成果が保存できるサイズの上限を超えました。");
    if (!strcmp(reason,"EFFECT_RESULT_UNAVAILABLE"))
        return md_copy(english ? "The selected result is unavailable for saving in this conversation." :
                                 "この会話で保存可能な確定成果を特定できませんでした。");
    if (!strcmp(reason,"ARITHMETIC_DIVISION_BY_ZERO"))
        return md_copy(english ? "The divisor is zero." : "0で割ることはできません。");
    if (!strcmp(reason,"ARITHMETIC_RESOURCE_LIMIT"))
        return md_copy(english ? "The exact calculation exceeded the processing limit." :
                                 "正確な計算に必要な処理量が上限を超えました。");
    if (!strcmp(reason,"ARITHMETIC_NUMBER_UNAVAILABLE"))
        return md_copy(english ? "One of the inputs could not be read as an exact number." :
                                 "指定された値の一部を正確な数として読み取れませんでした。");
    if (!strcmp(reason,"CSV_RESOURCE_LIMIT"))
        return md_copy(english ? "The CSV exceeds the table output limit." :
                                 "CSVは表として出力できる上限を超えています。");
    if (!strcmp(reason,"GOAL_INPUT_MISSING")) {
        int progress=md_json_get(j,body,"目的進展");
        int step=node_is(j,progress,MD_JSON_ARRAY) ? j->nodes[progress].child : -1;
        int missing=md_json_get(j,step,"不足入力");
        if (node_is(j,missing,MD_JSON_ARRAY) && j->nodes[missing].child>=0) {
            char message[4096];
            MdWriter out={message,0,sizeof message,true};
            md_write(&out,english ? "Supply these values with a new input revision: " : "新しい入力版で次の値を指定してください。");
            for (int i=j->nodes[missing].child;i>=0;i=j->nodes[i].next) {
                if (!node_is(j,i,MD_JSON_STRING)) return NULL;
                if (i!=j->nodes[missing].child) md_write(&out,english ? ", " : "、");
                write_display(&out,j->nodes[i].text,DISPLAY_INLINE,false);
            }
            if (out.ok) return md_copy(message);
        }
    }
    static const struct { const char *reason, *en, *ja; } specialized_errors[] = {
        {"GOAL_DEFINITION_INVALID","Check the goal, rules, input revision and budgets.","目的・作用・入力版・予算の定義を確認してください。"},
        {"GOAL_DEPENDENCY_CYCLE","The goal depends on a cycle of results.","目的までの計算に循環した依存関係があります。"},
        {"GOAL_OPERATION_UNAVAILABLE","The required operation is unavailable for this calculation.","この目的に必要な作用は計算の対象外です。"},
        {"GOAL_INPUT_INVALID","A required input has an invalid numeric value.","目的に必要な入力を正確な数値として読み取れません。"},
        {"GOAL_CONDITIONAL_INPUT_INVALID","The selected branch has an input with an unsupported type.","選択した分岐に必要な入力を対応する型として読み取れません。"},
        {"GOAL_INPUT_MISSING","A required value is missing. Supply the updated inputs with a new revision.","必要な数値が不足しています。入力版を進めて数値を指定してください。"},
        {"GOAL_INPUT_UNCHANGED","The inputs used by the goal are unchanged.","目的の計算に使う入力は前回と同じです。"},
        {"GOAL_VERSION_STALE","Supply a newer input revision.","前回より新しい入力版を指定してください。"},
        {"GOAL_BUDGET_EXHAUSTED","The declared step budget was exhausted.","指定された作用予算に達したため、計算を保留しました。"},
        {"GOAL_VALIDATION_FAILED","The computed result did not pass the requested check.","計算結果が指定された検算値と一致しませんでした。"},
        {"GOAL_PRIOR_REQUIRED","Start or select a goal in this conversation first.","この会話で再開する段階計算を特定できません。"},
        {"GOAL_READ_UNAVAILABLE","The goal is waiting for a readable source value.","目的に必要な参照値が読めるまで保留します。"},
        {"GOAL_READ_TYPE_UNAVAILABLE","The selected source contains a value type the goal cannot read.","参照先の値は段階計算で読める型の範囲外です。"},
        {"GOAL_OPERATION_TYPE_MISMATCH","The values do not match the operation's input types.","作用に必要な値の型が揃っていません。"},
        {"NEWS_RESULT_UNAVAILABLE","There is no available article list in this conversation.",
         "この会話で参照できる記事一覧がありません。"},
        {"CONVERSATION_PREMISE_NEGATED","You negated the premise. What would you like help with?",
                                            "その状況には当てはまらないのですね。相談したい内容を教えてください。"},
        {"NEWS_ARTICLE_NUMBER_REQUIRED","Choose an article number from the results.",
         "記事一覧から読む記事の番号を指定してください。"},
        {"CONTEXT_SELECTION_AMBIGUOUS","The previous result contains more than one selectable list. Specify which result to use.",
         "直前の結果に選択対象の一覧が複数あります。どの結果を使うか指定してください。"},
        {"CONTEXT_SELECTION_ITEM_REQUIRED","The previous result contains multiple items. Specify the item number.",
         "直前の結果に項目が複数あります。選ぶ番号を指定してください。"},
        {"CONTEXT_SELECTION_EMPTY","The previous result has no items to select.",
         "直前の結果に選択できる項目はありません。"},
        {"CONTEXT_SELECTION_ITEM_NOT_FOUND","That item number is not in the previous result.",
         "指定した番号は直前の結果にありません。"},
        {"NEWS_ARTICLE_NOT_FOUND","The selected article number is absent.",
         "指定された番号の記事がありません。"},
        {"NEWS_NO_VERIFIED_ARTICLE","No acquired article in this conversation has a verified publication timestamp for that day in Japan.",
         "この会話で取得済みの本文に、日本時間の指定日に掲載されたと確認できる記事はありません。"},
        {"NEWS_CLOCK_UNAVAILABLE","The date of this request could not be established.",
         "依頼時点の日付を確定できませんでした。"},
        {"NEWS_DATE_INVALID","Use a valid publication date.",
         "掲載日を有効な日付で指定してください。"},
        {"RELATION_DOCUMENT_UNAVAILABLE","Attach every named source in this conversation and specify one for the question.",
         "指定した資料をこの会話に添付し、問いの対象となる資料を指定してください。"},
        {"RELATION_DOCUMENT_FORMULA_UNSUPPORTED","A quantified statement in the document could not be interpreted. No verdict was adopted from a subset of the document.",
         "資料の量化を含む記載を解釈できず、本文の一部から結論を出すことは保留しました。"},
        {"RELATION_DOCUMENT_FORMAL_UNREAD","Every selected premise document must contain interpretable text with a compatible scope.",
                                            "選択した前提資料をすべて解釈できませんでした。本文と識別の宣言を確認してください。"},
        {"RELATION_DOCUMENT_UNIQUE_AMBIGUOUS","More than one text document is available. Specify its name.",
                                              "利用できるテキスト資料が複数あります。資料名を指定してください。"},
        {"RELATION_DOCUMENT_NONE_REGISTERED","Attach a text document in this conversation before asking for an assessment.",
                                             "判定する前に、この会話にテキスト資料を添付してください。"},
        {"RELATION_DOCUMENT_AMBIGUOUS","More than one attached document matches a name. Use distinct document names.",
         "同じ名前に複数の添付資料が一致します。資料名を分けて指定してください。"},
        {"RELATION_DOCUMENT_SCOPE_UNRESOLVED","The query document needs consistent identity, time and condition declarations.",
         "照会資料の識別体系・対象識別子・時点・適用条件を確認してください。"},
        {"RELATION_DOCUMENT_QUERY_UNRESOLVED","The claim must identify a declared subject in the named document.",
         "照会資料が明示した対象を、問いの中で指定してください。"},
        {"RELATION_DOCUMENT_DISPLAY_CONFLICT","The display formats conflict. Choose one format.",
         "表示形式の指定が競合しています。形式を一つ指定してください。"},
        {"RELATION_DOCUMENT_DISPLAY_UNSUPPORTED","The specified display format is unavailable for this document assessment.",
         "この資料照会では指定された表示形式を使えません。"},
        {"RELATION_DOCUMENT_TRACE_UNAVAILABLE","No derivation was recorded for this assessment.",
         "この判定には導出工程が記録されていません。"},
        {"RELATION_DOCUMENT_DISPLAY_BUDGET_UNAVAILABLE","A display within the requested character limit is unavailable for this assessment.",
         "この資料判定では、指定文字数に収まる表示は利用できません。"},
        {"SPECIALIZED_RESOURCE_LIMIT","The result and its evidence exceed the output limit.",
         "結果と根拠を合わせると、出力できる上限を超えます。"},
        {"JSON_SOURCE_INVALID","The selected material could not be read as a JSON document.",
         "指定した資料をJSONとして読み取れませんでした。"},
        {"JSON_POINTER_INVALID","The JSON pointer syntax is invalid.",
         "JSONポインターの記法を確認してください。"},
        {"JSON_POINTER_NOT_FOUND","No value exists at that JSON pointer.",
         "指定したJSONポインターに値がありません。"},
        {"JSON_POINTER_NOT_NUMERIC","The selected JSON value is not a number.",
         "指定位置にあるJSON値は数値型ではありません。"},
        {"JSON_TABLE_INVALID","The JSON table must have unique column names and rectangular rows of strings.",
         "JSON表の列名と行を確認してください。列名は重複せず、各行の値は文字列である必要があります。"},
        {"INVALID_JSON_DOCUMENT","The comparison input is not a valid JSON document.",
         "比較する入力を有効なJSON文書として読み取れません。"},
        {"JSON_COMPARE_SHAPE","Provide one JSON object containing exactly left and right.",
         "左の値をleft、右の値をrightに入れたJSONオブジェクトを指定してください。"},
        {"DUPLICATE_JSON_KEY","A decoded JSON object key occurs more than once.",
         "JSONオブジェクトに復号後の同じキーが複数あります。"},
        {"EXPONENT_LIMIT","An exponent in a matched number exceeds the supported limit.",
         "比較対象となった数値の指数が扱える上限を超えています。"},
        {"MATH_SCALAR_LIMIT","A matched number has more digits or bytes than can be compared.",
         "比較対象となった数値の桁数または入力の長さが上限を超えています。"},
        {"MATH_NUMBER_LIMIT","A matched number exceeds the exact comparison range.",
         "比較対象となった数値が厳密に比較できる範囲を超えています。"},
        {"DOCUMENT_NAME_AMBIGUOUS","More than one attached document has that name.",
         "同じ名前の添付資料が複数あります。特定するには資料IDを指定してください。"},
        {"TABLE_GROUP_PRIOR_UNAVAILABLE","There is no usable group summary in this topic.",
         "この話題で使える群別統計がありません。表の列を指定して集計してください。"},
        {"TABLE_GROUP_MEAN_UNIT_MISMATCH","The group means use different units.",
         "グループ間で平均値の単位が一致していません。"},
        {"CSV_COLUMN_NOT_FOUND","A specified column header is missing.",
         "指定した列の見出しがありません。"},
        {"CSV_DUPLICATE_COLUMN","The CSV contains duplicate column headers.",
         "CSVに同じ見出しの列があります。"},
        {"CSV_DUPLICATE_KEY","A join key appears more than once in one source.",
         "同じ資料に結合キーが重複しています。"},
        {"CSV_COMPARE_HEADER_MISMATCH","Both tables must have the same decoded column names in the same order.",
         "左右の表で、復号後の列名を同じ順序にそろえてください。"},
        {"CSV_COMPARE_DELIMITER","The attached text must identify one left and one right CSV table.",
         "添付した文書で比較する左のCSV表と右のCSV表を一つずつ指定してください。"},
        {"CSV_LINE_ENDING","A CSV record must end with LF or CRLF.",
         "CSVの行末にはLFまたはCRLFを使用してください。"},
        {"TABLE_DIFF_RESULT_UNAVAILABLE","No usable table comparison is available in this topic.",
         "この話題で使える表の比較結果が見つかりません。"},
        {"CSV_STATISTICS_UNIT_MISMATCH","Unitless and measured values are mixed in one group.",
         "同じグループに単位のない値と単位付きの値が混在しています。"},
        {"CSV_STATISTICS_SAME_COLUMN","Choose distinct columns for grouping and numeric values.",
         "グループ分けと数値集計には別の列を指定してください。"},
        {"CSV_EMPTY_DATA","There are no data rows to summarize.",
         "集計できるデータ行がありません。"},
        {"ANALYSIS_INPUT_INVALID","The referenced data does not have the requested numeric structure.",
         "資料に必要な数値配列や行列がありません。"},
        {"STATISTICS_VALUE_INVALID","One of the values could not be read as an exact number.",
         "正確な数として読み取れない値があります。"},
        {"STATISTICS_EMPTY","There are no values to summarize.","集計する値がありません。"},
        {"LINEAR_SHAPE_INVALID","The coefficient matrix and constants have inconsistent shapes.",
         "係数行列と定数列の形が一致していません。"},
        {"LINEAR_VALUE_INVALID","A coefficient or constant is not an exact number.",
         "正確な数として読み取れない係数または定数があります。"},
        {"DISTRIBUTION_PRIOR_UNAVAILABLE","There is no available previous distribution with values in this topic.",
                                          "この話題には、値を含む利用可能な前回の分布がありません。"},
        {"ALGEBRA_INPUT_INVALID","The expression or its operand is invalid.",
                                  "数式または演算の指定を読み取れません。"},
        {"ALGEBRA_RESOURCE_LIMIT","The exact calculation or its proof reached the processing limit.",
                                   "厳密計算または根拠の表示が処理上限に達しました。"},
        {"ALGEBRA_BINDINGS_INCOMPLETE","Provide an exact value for each variable used in the expression.",
                                       "式で使う各変数に代入する値を指定してください。"},
        {"ALGEBRA_OPERATION_UNSUPPORTED","This operation requires a polynomial of the requested degree.",
                                           "指定の演算に対応する次数の多項式を入力してください。"},
        {"ALGEBRA_ZERO_DIVISOR","The expression contains division by zero.",
                                 "式にゼロで割る演算が含まれています。"},
        {"ALGEBRA_VERIFICATION_FAILED","The exact result could not be verified.",
                                        "厳密計算の結果を検算で確認できませんでした。"},
        {"CODE_ARGUMENTS_INVALID","The function input does not match the requested operation.",
         "関数の引数、検算例、または生成仕様が指定形式に合いません。"},
        {"CODE_REPAIR_NO_MISMATCH","The original function already passes every supplied case.","元の関数は指定された全試験に合格しています。"},
        {"CODE_REPAIR_NO_JUSTIFIED_EDIT","No single integer boundary change is supported by the supplied cases.","指定試験から整数境界の修正箇所を確定できません。境界値とその前後で、他の引数をそろえた例が必要です。"},
        {"CODE_REPAIR_AMBIGUOUS","More than one boundary change satisfies all supplied cases.","指定試験を満たす境界が複数あります。区別できる試験例が必要です。"},
        {"CODE_REPAIR_BASELINE_FAILED","The original function could not return a value for every case.","元の関数で値を計算できない試験がありました。"},
        {"CODE_UNSUPPORTED","This function uses syntax outside the finite function grammar.",
         "指定された関数は有限関数として扱える文法の範囲外です。"},
        {"CODE_DOMAIN_ERROR","The function could not be evaluated for these arguments.",
         "指定された引数では関数の値を計算できません。"},
        {"CODE_ASSERTION_FAILED","The function's assertion was not satisfied.",
         "関数内の検証条件が満たされませんでした。"},
        {"CODE_RESOURCE_LIMIT","The function evaluation reached its processing limit.",
         "関数の処理量が上限に達しました。"}
    };
    for (size_t i = 0; i < sizeof specialized_errors/sizeof *specialized_errors; ++i)
        if (!strcmp(reason,specialized_errors[i].reason))
            return md_copy(english ? specialized_errors[i].en : specialized_errors[i].ja);
    if (!strcmp(reason,"CSV_NOT_RECTANGULAR"))
        return md_copy(english ? "The CSV rows have different numbers of columns." :
                                 "CSVの行によって列数が異なります。");
    if (!strcmp(reason,"CSV_INVALID"))
        return md_copy(english ? "The selected material is not valid CSV." :
                                 "選んだ資料を有効なCSVとして解析できませんでした。");
    if (!strcmp(reason,"CSV_READ_FAILED"))
        return md_copy(english ? "CSV processing failed." : "CSVの処理に失敗しました。");
    if (!strcmp(reason,"CONVERSION_SOURCE_NOT_FOUND"))
        return md_copy(english ? "The specified quantity was not found in the selected material." :
                                 "指定した数量は、その資料の中に確認できませんでした。");
    if (!strcmp(reason,"CONVERSION_SOURCE_AMBIGUOUS"))
        return md_copy(english ? "The specified quantity has several occurrences in the material." :
                                 "指定した数量が資料内に複数あります。該当箇所を絞ってください。");
    if (!strcmp(reason,"CONVERSION_DIMENSIONS_DIFFER"))
        return md_copy(english ? "The two units have no verified common dimension." :
                                 "両方の単位に共通する換算根拠を確認できませんでした。");
    if (!strcmp(reason,"CONVERSION_RESOURCE_LIMIT"))
        return md_copy(english ? "The exact conversion exceeded the processing limit." :
                                 "正確な換算に必要な処理量が上限を超えました。");
    if (!strcmp(reason,"CONVERSION_NUMBER_UNAVAILABLE"))
        return md_copy(english ? "The value could not be read as an exact number." :
                                 "指定された値を正確な数として読み取れませんでした。");
    if (!strncmp(reason,"CONVERSION_",11))
        return md_copy(english ? "No applicable exact conversion was confirmed for the specified units." :
                                 "指定された単位の組み合わせに適用できる正確な換算を確認できませんでした。");
    if (!strncmp(reason,"KNOWLEDGE_",10)) return render_knowledge(j,body,english,reason);
    if (!strcmp(reason,"ARITHMETIC_RESULT_UNAVAILABLE"))
        return md_copy(english ? "The referenced result has no selected exact scalar." :
                                 "参照先に、計算に使える確定した数値がありません。");
    if (!strcmp(reason,"ARITHMETIC_RESULT_AMBIGUOUS"))
        return md_copy(english ? "Several results are available. Specify the judgment to use." :
                                 "使える判断が複数あります。使う判断のIDを指定してください。");
    if (!strcmp(reason,"ARTIFACT_SOURCE_UNAVAILABLE"))
        return md_copy(english ? "Specify an available asset or an accepted result in this conversation." :
                                 "利用できる資料か、この会話で確定した成果物を指定してください。");
    if (!strcmp(reason,"GRAPHICS_INPUT_INVALID") || !strcmp(reason,"GRAPHICS_FORMAT_UNAVAILABLE"))
        return md_copy(english ? "The supplied image, chart data or geometry could not be processed." :
                                 "画像形式、表データ、または指定した描画範囲を処理できませんでした。");
    if (!strcmp(reason,"WASM_CAPABILITY_DENIED"))
        return md_copy(english ? "The module requests an operation outside the virtual execution boundary." :
                                 "このモジュールには仮想実行の許可範囲を超える操作があります。");
    if (!strcmp(reason,"WASM_INPUT_UNAVAILABLE"))
        return md_copy(english ? "The original CSV input for this module is unavailable or no longer matches." :
                                 "元のCSV資料に戻れないか、集計時の入力と一致しません。" );
    if (!strcmp(reason,"WASM_MODULE_INVALID") || !strcmp(reason,"WASM_CSV_INVALID"))
        return md_copy(english ? "The WASM module or its CSV input is invalid." :
                                 "WASMモジュールまたはCSV入力を処理できませんでした。");
    if (!strcmp(reason,"DECISION_RESULT_UNAVAILABLE") || !strcmp(reason,"DECISION_INPUT_INVALID"))
        return md_copy(english ? "Specify a usable definition or an earlier result of the same operation." :
                                 "処理に使う定義か、同じ処理の前の結果を指定してください。");
    static const struct {const char *reason,*en,*ja;} attachment_holds[]={
        {"DECISION_ATTACHMENT_AMBIGUOUS","Attach only the document to use for the update.","更新の根拠となる資料を一つ指定してください。"},
        {"DECISION_ATTACHMENT_FORMAT","Use readable text, a CSV table, an XLSX sheet range, or a PDF/image OCR projection.","読める文字資料、CSV表、XLSXのシート範囲、またはPDF／画像のOCR投影を指定してください。"},
        {"DECISION_ATTACHMENT_TARGET","Specify a candidate and field from the previous comparison.","前回の比較にある候補と項目を指定してください。"},
        {"DECISION_ATTACHMENT_CANDIDATE","The document does not identify the specified candidate.","指定された候補名を資料で確認できません。"},
        {"DECISION_ATTACHMENT_FIELD_MISSING","The field is missing from the candidate's section.","候補の記載範囲に指定の項目が見つかりません。"},
        {"DECISION_ATTACHMENT_SCOPE","The field cannot be assigned to the candidate unambiguously.","どの候補の項目値か一つに確定できません。"},
        {"DECISION_ATTACHMENT_VALUE","Supply a definite numeric value or a yes/no value for the field.","項目の値を、確定した数値または有無で示してください。"},
        {"DECISION_ATTACHMENT_SCALE","The value's type or unit is incompatible with the comparison.","項目値の種類か単位が元の比較条件と合いません。"},
        {"DECISION_ATTACHMENT_CONFLICT","The document gives conflicting values for the same candidate and field.","同じ候補の同じ項目に異なる値が記載されています。"},
    };
    for (size_t i=0;i<sizeof attachment_holds/sizeof *attachment_holds;++i)
        if (!strcmp(reason,attachment_holds[i].reason))
            return md_copy(english ? attachment_holds[i].en : attachment_holds[i].ja);
    if (!strcmp(reason,"EFFECT_AUTHORITY_REQUIRED"))
        return md_copy(english ? "The action has no grant for the configured outbox and conversation." :
                                 "この作用を行う出力先と会話の許可を確認できません。");
    if (!strcmp(reason,"COMPOUND_RESULT")) return render_compound(j,body,english,parts);
    if (!strcmp(reason,"DEPENDENCY_UNAVAILABLE"))
        return md_copy(english ? "The preceding result is unavailable." :
                                 "先に必要な結果が確定していないため、保留します。");
    if (!strcmp(reason,"RELATION_MATERIAL_REGISTERED"))
        return md_copy(english ? "Relation or rule registered as a conversation assumption." :
                                 "関係または規則を、この会話の仮定として登録しました。");
    if (!strcmp(reason,"ASSUMPTION_CORRECTED"))
        return md_copy(english ? "Correction recorded and its dependent judgments reviewed." :
                                 "訂正を記録し、依存する判断を見直しました。");
    if (!strcmp(reason,"RELATION_SUPPORTED") || !strcmp(reason,"RELATION_REFUTED"))
        return render_relation(j,body,english,!strcmp(reason,"RELATION_SUPPORTED"));
    if (!strcmp(reason,"RELATION_CONFLICT"))
        return md_copy(english ? "Equally ranked proofs disagree. The relation remains unresolved." :
                                 "同じ優先度で相反する根拠があるため、この関係の判断を保留します。");
    if (!strcmp(reason,"RELATION_UNKNOWN"))
        return md_copy(english ? "The conversation has no applicable proof for this relation." :
                                 "この会話には、この関係を判断できる根拠がありません。");
    if (!strcmp(reason,"RELATION_RESOURCE_LIMIT"))
        return md_copy(english ? "Relation inference reached the resource limit." :
                                 "関係の推論が処理上限に達しました。");
    if (!strcmp(reason,"ASSUMPTION_REGISTERED"))
        return md_copy(english ? "Assumption registered for this conversation." :
                                 "この会話の仮定として登録しました。");
    if (!strcmp(reason,"CONDITION_REGISTERED")) {
        int result = md_json_get(j,body,"成果");
        const char *id = string_field(j,result,"識別");
        if (!id) return md_copy(english ? "Condition registered." : "条件式を登録しました。");
        char rendered[MD_ID_LIMIT+96];
        int n = snprintf(rendered,sizeof(rendered),english ? "Condition %s registered." : "条件式 %s を登録しました。",id);
        if (n < 0 || (size_t)n >= sizeof(rendered)) return NULL;
        return md_copy(rendered);
    }
    if (!strcmp(reason,"RECORD_CANCELLED"))
        return md_copy(english ? "Record and dependent effects cancelled." :
                                 "記録を取り消し、依存する結果を失効させました。");
    if (!strcmp(reason,"CONDITION_FALSE"))
        return md_copy(english ? "The condition was not satisfied." : "条件が成立しなかったため、結果を採用しません。");
    if (!strcmp(reason,"CONDITION_UNKNOWN"))
        return md_copy(english ? "Evidence for the condition is missing." : "条件の根拠が不足しているため保留しました。");
    if (!strcmp(reason,"CONDITION_CONFLICT"))
        return md_copy(english ? "Conflicting evidence prevents a decision." : "条件の根拠が競合しているため保留しました。");
    if (!strcmp(reason,"CONDITION_EVALUATION_TRUE"))
        return md_copy(english ? "Yes. The condition is satisfied." : "はい。条件は成立します。");
    if (!strcmp(reason,"CONDITION_EVALUATION_FALSE"))
        return md_copy(english ? "No. The condition is not satisfied." : "いいえ。条件は成立しません。");
    if (!strcmp(reason,"CONDITION_EVALUATION_UNKNOWN"))
        return md_copy(english ? "The evidence needed to evaluate the condition is missing." :
                                 "条件を判断するための根拠が不足しています。");
    if (!strcmp(reason,"CONDITION_EVALUATION_CONFLICT"))
        return md_copy(english ? "Conflicting evidence prevents evaluating the condition." :
                                 "条件に関する根拠が競合しています。");
    if (!strcmp(state,"回答確定")) {
        int result = md_json_get(j,body,"成果");
        const char *type = string_field(j,result,"種別");
        const char *value = string_field(j,result,"値");
        if (!type || strcmp(type,"整数") || !value) return NULL;
        char rendered[96];
        int n = snprintf(rendered,sizeof(rendered),english ? "Result: %s" : "結果は%sです。",value);
        if (n < 0 || (size_t)n >= sizeof(rendered)) return NULL;
        return md_copy(rendered);
    }
    if (!strcmp(reason,"MEANING_NOT_BOUND"))
        return md_copy(meaning_not_bound_text(english));
    if (!strcmp(reason,"CONDITIONS_OR_CONSTRAINTS_NOT_BOUND"))
        return md_copy(english ? "The required conditions or constraints are unresolved." :
                                 "条件または制約が未解決のため、結果を確定できません。");
    if (!strcmp(reason,"QUANTITY_PREMISE_REQUIRED"))
        return md_copy(english ? "I couldn't establish the premises or scope needed to answer this quantity question." :
                                 "この数量の答えに必要な前提や対象範囲を確定できませんでした。");
    if (!strcmp(reason,"QUANTITY_RELATION_CONFLICT"))
        return md_copy(english ? "The specified part is larger than the stated whole." :
                                 "示された部分の数量が全体の数量を超えています。");
    if (!strcmp(reason,"EXACT_INTEGER_RANGE_EXCEEDED"))
        return md_copy(english ? "The result exceeds the supported exact integer range." :
                                 "正確に扱える整数範囲を超えました。");
    return md_copy(english ? "This operation is unavailable in this build." :
                             "この構築版では、その操作は利用できません。");
}

static char *render_web(const MdJson *j, int body, bool english) {
    const char *status = string_field(j,body,"結果状態");
    if (!status) return NULL;
    if (!strcmp(status,"候補のみ")) {
        int entries=md_json_get(j,body,"候補");
        if (!node_is(j,entries,MD_JSON_ARRAY)) return NULL;
        /* Display escapes occupy at most six bytes per decoded byte. */
        size_t capacity=j->used*6u+128u;
        char *list=malloc(capacity);
        if (!list) return NULL;
        MdWriter w={list,0,capacity,true};
        const char *receipt=string_field(j,0,"識別");
        md_write(&w,english ? "Candidates discovered" : "原典候補を表示します");
        if (receipt && !strncmp(receipt,"web-receipt-",12u)) {
            md_write(&w,english ? " (" : "（");
            write_display(&w,receipt,false,false);
            md_write(&w,english ? ")" : "）");
        }
        md_write(&w,english ? ".\n" : "。\n");
        for (int i = j->nodes[entries].child; i >= 0; i = j->nodes[i].next) {
            const char *number = number_text(j,md_json_get(j,i,"番号"));
            const char *url = string_field(j,i,"URL"), *name = string_field(j,i,"名称");
            if (!number || !url) { free(list);return NULL; }
            md_write(&w,number);
            md_write(&w,". ");
            if (name && *name) {
                write_display(&w,name,false,false);
                md_write(&w," ");
            }
            write_display(&w,url,false,false);
            md_write(&w,"\n");
        }
        if (w.ok) return list;
        free(list);
        return NULL;
    }
    const char *source = string_field(j,body,"最終URL");
    const char *requested = string_field(j,body,"要求URL");
    if (!source || !*source) source = requested;
    if (!source) return NULL;
    const char *document = string_field(j,body,"資料ID");
    const char *message = english ?
        (!strcmp(status,"本文取得済") ? "Retrieved source text." :
         !strcmp(status,"未接続") ? "The web transport is unavailable." :
         !strcmp(status,"期限超過") ? "The acquisition deadline expired." :
         !strcmp(status,"通信失敗") ? "The connection failed." :
         !strcmp(status,"HTTP失敗") ? "The server did not return a successful document." :
         !strcmp(status,"不許可") || !strcmp(status,"転送不許可") ? "The destination is outside the permitted acquisition." :
         !strcmp(status,"上限超過") ? "The source exceeded the acquisition limit." :
         "No supported complete source text was acquired.") : status;
    const char *stage=string_field(j,body,"取得段階");
    const char *retry_receipt=NULL;
    if (stage && !strcmp(stage,"redirect-cycle"))
        message=english ? "The redirect leads back to an observed URL." : "転送が取得経路上のURLへ戻るため停止しました。";
    else if (stage && !strcmp(stage,"redirect-retry")) {
        int prior=md_json_get(j,body,"再取得判断");
        retry_receipt=string_field(j,prior,"元受領ID");
        if (retry_receipt)
            message=english ? "The redirect target is still on hold from an earlier response." :
                              "転送先には以前の応答による待機が適用されているため、転送を保留しました。";
        else
            message=english ? "The redirect is deferred by a retry instruction." :
                              "再取得の待機指示に従って転送を保留しました。";
    }
    else if (stage && !strcmp(stage,"redirect-pending"))
        message=english ? "An earlier attempt at the redirect target has an unknown outcome." :
                          "転送先への以前の取得結果が不明なため停止しました。";
    else if (stage && !strcmp(stage,"redirect-location"))
        message=english ? "The server did not supply a usable HTTPS redirect target." :
                          "有効なHTTPSの転送先を確認できませんでした。";
    else if (stage && !strcmp(stage,"redirect-limit"))
        message=english ? "The connection budget was exhausted before the redirect." :
                          "接続回数の上限に達したため転送せずに停止しました。";
    char text[2000];
    int retry = md_json_get(j,body,"Retry-After");
    const char *directive=string_field(j,retry,"原値");
    const char *kind=string_field(j,retry,"種別");
    int n = retry_receipt ? snprintf(text,sizeof text,english ? "%s %s (Receipt %s)" :
                                     "%s %s（元の受領記録 %s）",message,source,retry_receipt) :
            kind ? snprintf(text,sizeof text,english ? "%s %s (Retry-After %s)" :
                            "%s %s（Retry-After %s）",message,source,directive ? directive : kind) :
            snprintf(text,sizeof text,"%s %s%s%s",message,source,document ? " " : "",document ? document : "");
    return n >= 0 && (size_t)n < sizeof(text) ? md_copy(text) : NULL;
}

char *md_output_render_with_report(const char *decision,bool english,const void *report,size_t size,
                                   const MdReportView parts[MD_COMPOUND_LIMIT]) {
    MdJson j;
    size_t bytes=strlen(decision);
    if (bytes>MD_JSON_LIMIT) {
        char *arena=NULL;
        if (!md_web_receipt_parse(&j,decision,&arena)) return NULL;
        char *rendered=render_web(&j,md_json_get(&j,0,"本体"),english);
        free(arena);
        return rendered;
    }
    if (!md_json_parse(&j,decision,bytes)) return NULL;
    const char *kind = string_field(&j,0,"種別");
    int v = md_json_get(&j,0,"版");
    int body = md_json_get(&j,0,"本体");
    if (!kind || v < 0 || j.nodes[v].kind != MD_JSON_NUMBER ||
        strcmp(j.nodes[v].text,"1") || body < 0 || j.nodes[body].kind != MD_JSON_OBJECT) return NULL;
    if (!strcmp(kind,"判断")) return render_body_with_report(&j,0,english,report,size,parts);
    if (strcmp(kind,"作用結果")) return NULL;
    const char *method = string_field(&j,body,"手段");
    if (method && !strcmp(method,"https-get.v1")) return render_web(&j,body,english);
    const char *result = string_field(&j,body,"結果状態"), *id = string_field(&j,body,"作用ID");
    if (!result || !id) return NULL;
    const char *mode=string_field(&j,body,"観測区分");
    const char *format = mode && !strcmp(mode,"前提失効保留") ?
                         (english ? "The original premise changed. The action is on hold (%s)." : "元の前提が失効したため作用を保留しました（%s）。") :
                         !strcmp(result,"成功") ? (english ? "Action succeeded (%s)." : "作用が成功しました（%s）。") :
                         !strcmp(result,"失敗") ? (english ? "Action failed (%s)." : "作用が失敗しました（%s）。") :
                         !strcmp(result,"取消") ? (english ? "Action cancelled (%s)." : "作用を取り消しました（%s）。") :
                         (english ? "The effect outcome is unknown (%s)." : "作用の結果は不明です（%s）。");
    char text[192];
    int n = snprintf(text,sizeof(text),format,id);
    return n >= 0 && (size_t)n < sizeof(text) ? md_copy(text) : NULL;
}

char *md_output_render(const char *decision,bool english)
{
    return md_output_render_with_report(decision,english,NULL,0,NULL);
}
