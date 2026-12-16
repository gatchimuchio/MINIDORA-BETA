#include "grounding.h"
#include "condition.h"
#include "knowledge.h"

#include <stdio.h>
#include <string.h>

typedef struct {
    MdGrounding *grounding;
    MdKnowledge *pack;
    const char *date, *domain;
    MdWriter sources;
    size_t matches;
    bool conflict, invalid, condition_unknown;
} Candidates;

static const char *text(const MdJson *j, int node) {
    if (node < 0 || j->nodes[node].kind != MD_JSON_STRING || !j->nodes[node].text_len ||
        memchr(j->nodes[node].text,'\0',j->nodes[node].text_len)) return NULL;
    return j->nodes[node].text;
}

static const char *named(const MdJson *j, int obj, const char *name) {
    return text(j,md_json_get(j,obj,name));
}

static bool typed_value(const MdJson *j, int value) {
    const char *type = named(j,value,"種別");
    if (!type) return false;
    int64_t integer;
    if (!strcmp(type,"整数")) return md_integer_term(j,value,&integer);
    if (!strcmp(type,"定義")) return named(j,value,"値") != NULL;
    if (!strcmp(type,"概念")) {
        const char *id = named(j,value,"識別");
        return id && md_identifier(id,strlen(id));
    }
    if (strcmp(type,"数量")) return false;
    const char *unit = named(j,value,"単位ID");
    int amount = md_json_get(j,value,"値");
    if (!unit || !md_identifier(unit,strlen(unit))) return false;
    if (md_integer_term(j,amount,&integer)) return true;
    const char *number_type = named(j,amount,"種別");
    const char *num = named(j,amount,"分子"), *den = named(j,amount,"分母");
    if (!number_type || strcmp(number_type,"有理数") || !num || !den || den[0] == '0') return false;
    const char *digits = *num == '-' ? num+1 : num;
    return *digits && strspn(digits,"0123456789") == strlen(digits) &&
           strspn(den,"0123456789") == strlen(den);
}

typedef struct {
    const char *date;
    MdTruth truth;
    bool valid;
} SharedCondition;

static bool date_term(void *opaque, const char *type, const char *id, size_t length,
                      MdTruth *presence, bool *known, int64_t *value) {
    const SharedCondition *condition = opaque;
    *presence = MD_TRUTH_UNKNOWN;
    *known = false;
    if (strcmp(type,"束縛変数") || length != 14 || memcmp(id,"knowledge.date",length)) return true;
    if (!condition->date || strlen(condition->date) != 10) return true;
    int64_t number = 0;
    for (size_t i = 0; i < 10; ++i) {
        if (i == 4 || i == 7) continue;
        char digit = condition->date[i];
        if (digit < '0' || digit > '9') return true;
        number = number * 10 + (int64_t)(digit - '0');
    }
    *value = number;
    *presence = MD_TRUTH_TRUE;
    *known = true;
    return true;
}

static bool check_condition(void *opaque, const char *wire, size_t offset, size_t length,
                            MdKnowledgeStatus applicability) {
    (void)offset;
    SharedCondition *condition = opaque;
    if (applicability != MD_KNOW_OK) return true;
    MdJson j;
    if (!md_json_parse(&j,wire,length)) return false;
    const char *type = named(&j,0,"種別");
    int body = md_json_get(&j,0,"本体");
    if (!type || strcmp(type,"条件") ||
        !md_condition_eval(&j,md_json_get(&j,body,"式"),date_term,condition,NULL,&condition->truth))
        return false;
    condition->valid = true;
    return true;
}

static bool evaluate_conditions(Candidates *items, const MdJson *j, int refs, MdTruth *truth) {
    *truth = MD_TRUTH_TRUE;
    if (refs < 0 || j->nodes[refs].kind != MD_JSON_ARRAY) return false;
    size_t count = 0;
    for (int ref = j->nodes[refs].child; ref >= 0; ref = j->nodes[ref].next) {
        const char *name = text(j,ref);
        if (!name || !md_identifier(name,strlen(name)) || ++count > 16) return false;
        SharedCondition condition = {items->date,MD_TRUTH_UNKNOWN,false};
        MdKnowledgeStatus status = md_knowledge_lookup_id(items->pack,name,items->grounding->generation,
                                                            items->date,items->domain,check_condition,&condition);
        if (status == MD_KNOW_IO || status == MD_KNOW_INVALID || status == MD_KNOW_LIMIT)
            return false;
        *truth = md_truth_and(*truth,condition.valid ? condition.truth : MD_TRUTH_UNKNOWN);
    }
    return true;
}

static bool collect(void *opaque, const char *wire, size_t offset, size_t length,
                    MdKnowledgeStatus applicability) {
    Candidates *items = opaque;
    MdJson j;
    if (!md_json_parse(&j,wire,length)) {
        items->invalid = true;
        return false;
    }
    int id = md_json_get(&j,0,"識別"), body = md_json_get(&j,0,"本体");
    int source = md_json_get(&j,body,"出所"), value = md_json_get(&j,body,"値");
    const char *url = named(&j,source,"URL");
    if (!text(&j,id) || !url || strncmp(url,"https://",8) || !typed_value(&j,value)) {
        items->invalid = true;
        return false;
    }
    int condition_refs = md_json_get(&j,body,"適用条件");
    MdTruth conditions = MD_TRUTH_TRUE;
    if (applicability == MD_KNOW_OK &&
        !evaluate_conditions(items,&j,condition_refs,&conditions)) {
        items->invalid = true;
        return false;
    }
    if (applicability == MD_KNOW_OK && conditions != MD_TRUTH_TRUE)
        items->condition_unknown |= conditions != MD_TRUTH_FALSE;
    if (applicability == MD_KNOW_OK && conditions == MD_TRUTH_TRUE) {
        char normalized[sizeof(items->grounding->value)];
        MdWriter w = {normalized,0,sizeof(normalized),true};
        md_write_json(&w,&j,value);
        if (!w.ok) return false;
        if (!items->matches) memcpy(items->grounding->value,normalized,w.len+1);
        else if (strcmp(items->grounding->value,normalized)) items->conflict = true;
        ++items->matches;
    }
    MdWriter *w = &items->sources;
    if (w->len > 1) md_write(w,",");
    md_write(w,"{\"識別\":");
    md_write_json(w,&j,id);
    md_write(w,",\"出所\":");
    md_write_json(w,&j,source);
    md_write(w,applicability == MD_KNOW_OK && conditions == MD_TRUTH_TRUE ? ",\"適用\":\"適用\"" :
               applicability == MD_KNOW_EXPIRED ? ",\"適用\":\"失効\"" :
               applicability == MD_KNOW_OK && conditions != MD_TRUTH_FALSE ? ",\"適用\":\"条件未確定\"" :
                                                                           ",\"適用\":\"適用外\"");
    if (condition_refs >= 0) {
        md_write(w,",\"適用条件\":");
        md_write_json(w,&j,condition_refs);
    }
    int note = md_json_get(&j,body,"適用注記");
    if (note >= 0) {
        md_write(w,",\"適用注記\":");
        md_write_json(w,&j,note);
    }
    char position[96];
    int n = snprintf(position,sizeof(position),",\"資材位置\":{\"開始\":%zu,\"バイト数\":%zu}}",offset,length);
    if (n <= 0 || (size_t)n >= sizeof(position)) return false;
    md_write(w,position);
    return w->ok;
}

static const char *reason(MdKnowledgeStatus status) {
    switch (status) {
    case MD_KNOW_OK: return "KNOWLEDGE_SELECTED";
    case MD_KNOW_UNKNOWN: return "KNOWLEDGE_UNKNOWN";
    case MD_KNOW_EXPIRED: return "KNOWLEDGE_EXPIRED";
    case MD_KNOW_OUT_OF_SCOPE: return "KNOWLEDGE_OUT_OF_SCOPE";
    case MD_KNOW_LIMIT: return "KNOWLEDGE_RESOURCE_LIMIT";
    case MD_KNOW_IO:
    case MD_KNOW_INVALID: return "KNOWLEDGE_READ_FAILED";
    }
    return "KNOWLEDGE_READ_FAILED";
}

MdStatus md_ground_knowledge(MdKnowledge *pack, const MdJson *request, int operation,
                             MdGrounding *grounding) {
    const char *names[] = {"概念ID","関係ID","知識世代","時点","適用域"};
    const char *fields[5] = {0};
    size_t keys = 1;
    for (size_t i = 0; i < 5; ++i) {
        int at = md_json_get(request,operation,names[i]);
        if (i >= 2 && at < 0) continue;
        fields[i] = text(request,at);
        if (!fields[i] || (i != 3 && !md_identifier(fields[i],strlen(fields[i])))) return MD_REJECTED;
        ++keys;
    }
    for (int at = request->nodes[operation].child; at >= 0; at = request->nodes[at].next)
        if (keys-- == 0) return MD_REJECTED;
    if (keys != 0) return MD_REJECTED;

    grounding->concept = fields[0];
    grounding->relation = fields[1];
    grounding->generation = fields[2] ? fields[2] : (pack ? md_knowledge_generation(pack) : NULL);
    grounding->conditions_unresolved = false;
    Candidates items = {0};
    items.grounding = grounding;
    items.pack = pack;
    items.date = fields[3];
    items.domain = fields[4];
    items.sources = (MdWriter){grounding->sources,0,sizeof(grounding->sources),true};
    md_write(&items.sources,"[");
    if (!pack) {
        grounding->reason = "KNOWLEDGE_NOT_CONFIGURED";
    } else if (strcmp(grounding->generation,md_knowledge_generation(pack))) {
        grounding->reason = "KNOWLEDGE_GENERATION_UNAVAILABLE";
    } else {
        MdKnowledgeStatus status = md_knowledge_lookup(pack,fields[0],fields[1],grounding->generation,
                                                        fields[3],fields[4],collect,&items);
        if (status == MD_KNOW_OK && !items.matches) status = MD_KNOW_OUT_OF_SCOPE;
        if (items.invalid) status = MD_KNOW_INVALID;
        if (status == MD_KNOW_IO || status == MD_KNOW_INVALID || status == MD_KNOW_LIMIT) {
            items.sources = (MdWriter){grounding->sources,0,sizeof(grounding->sources),true};
            md_write(&items.sources,"[");
        }
        grounding->reason = status == MD_KNOW_OK && items.conflict ? "KNOWLEDGE_CONFLICT" :
                            status == MD_KNOW_OUT_OF_SCOPE && items.condition_unknown ?
                                "KNOWLEDGE_CONDITIONS_UNRESOLVED" : reason(status);
        grounding->adopted = status == MD_KNOW_OK && !items.conflict && items.matches != 0;
        grounding->conditions_unresolved = items.condition_unknown;
    }
    md_write(&items.sources,"]");
    if (!items.sources.ok) {
        memcpy(grounding->sources,"[]",3);
        grounding->adopted = false;
        grounding->reason = "KNOWLEDGE_RESOURCE_LIMIT";
    }
    return MD_OK;
}

typedef struct {
    Candidates evidence;
    MdWriter items;
    char identifiers[16][64];
    size_t count;
    bool label_missing;
} InverseItems;

static bool collect_inverse_item(void *opaque,const char *wire,size_t offset,size_t length,
                                 MdKnowledgeStatus applicability)
{
    InverseItems *inverse=opaque;
    MdJson json;
    if (!md_json_parse(&json,wire,length)) {
        inverse->evidence.invalid=true;
        return false;
    }
    int body=md_json_get(&json,0,"本体");
    const char *concept=named(&json,body,"概念ID");
    if (!concept || !md_identifier(concept,strlen(concept))) {
        inverse->evidence.invalid=true;
        return false;
    }
    size_t matches=inverse->evidence.matches;
    if (!collect(&inverse->evidence,wire,offset,length,applicability)) return false;
    if (inverse->evidence.matches==matches) return true;
    for (size_t i=0;i<inverse->count;++i)
        if (!strcmp(inverse->identifiers[i],concept)) return true;
    if (inverse->count==sizeof inverse->identifiers/sizeof *inverse->identifiers) return false;
    char japanese[201],english[201];
    if (!md_knowledge_concept_alias(inverse->evidence.pack,concept,false,japanese,sizeof japanese) ||
        !md_knowledge_concept_alias(inverse->evidence.pack,concept,true,english,sizeof english)) {
        inverse->label_missing=true;
        return false;
    }
    if (inverse->count) md_write(&inverse->items,",");
    md_write(&inverse->items,"{\"種別\":\"文\",\"本文\":");
    md_quote_n(&inverse->items,japanese,strlen(japanese));
    md_write(&inverse->items,",\"英語本文\":");
    md_quote_n(&inverse->items,english,strlen(english));
    md_write(&inverse->items,"}");
    if (!inverse->items.ok) return false;
    memcpy(inverse->identifiers[inverse->count],concept,strlen(concept)+1u);
    ++inverse->count;
    return true;
}

MdStatus md_ground_knowledge_inverse(MdKnowledge *pack,const char *concept,const char *relation,
                                     const char *generation,const char *as_of,const char *domain,
                                     MdGrounding *grounding)
{
    if (!grounding || !concept || !relation || !md_identifier(concept,strlen(concept)) ||
        !md_identifier(relation,strlen(relation))) return MD_REJECTED;
    grounding->concept=concept;
    grounding->relation=relation;
    grounding->generation=generation ? generation : (pack ? md_knowledge_generation(pack) : NULL);
    grounding->adopted=false;
    grounding->conditions_unresolved=false;
    grounding->value[0]='\0';
    InverseItems inverse={0};
    inverse.evidence.grounding=grounding;
    inverse.evidence.pack=pack;
    inverse.evidence.date=as_of;
    inverse.evidence.domain=domain;
    inverse.evidence.sources=(MdWriter){grounding->sources,0,sizeof grounding->sources,true};
    md_write(&inverse.evidence.sources,"[");
    char value[sizeof grounding->value];
    MdWriter items={value,0,sizeof value,true};
    md_write(&items,"{\"種別\":\"一覧\",\"項目\":[");
    inverse.items=items;
    MdKnowledgeStatus status;
    if (!pack) {
        grounding->reason="KNOWLEDGE_NOT_CONFIGURED";
        md_write(&inverse.evidence.sources,"]");
        return MD_OK;
    }
    if (!grounding->generation || strcmp(grounding->generation,md_knowledge_generation(pack))) {
        status=MD_KNOW_OUT_OF_SCOPE;
    } else {
        status=md_knowledge_lookup_inverse(pack,concept,relation,grounding->generation,
                                           as_of,domain,collect_inverse_item,&inverse);
    }
    if (inverse.label_missing || inverse.evidence.invalid) status=MD_KNOW_INVALID;
    if (status==MD_KNOW_OK && !inverse.evidence.matches) status=MD_KNOW_OUT_OF_SCOPE;
    if (status==MD_KNOW_OK && inverse.count) {
        md_write(&inverse.items,"]}");
        if (inverse.items.ok) memcpy(grounding->value,value,inverse.items.len+1u);
        else status=MD_KNOW_LIMIT;
    }
    if (status==MD_KNOW_IO || status==MD_KNOW_INVALID || status==MD_KNOW_LIMIT) {
        inverse.evidence.sources=(MdWriter){grounding->sources,0,sizeof grounding->sources,true};
        md_write(&inverse.evidence.sources,"[");
        grounding->value[0]='\0';
    }
    md_write(&inverse.evidence.sources,"]");
    if (!inverse.evidence.sources.ok) {
        memcpy(grounding->sources,"[]",3);
        grounding->value[0]='\0';
        grounding->reason="KNOWLEDGE_RESOURCE_LIMIT";
        return MD_OK;
    }
    grounding->reason=status==MD_KNOW_OUT_OF_SCOPE && inverse.evidence.condition_unknown ?
                       "KNOWLEDGE_CONDITIONS_UNRESOLVED" : reason(status);
    grounding->adopted=status==MD_KNOW_OK && !inverse.evidence.conflict && inverse.evidence.matches!=0;
    grounding->conditions_unresolved=inverse.evidence.condition_unknown;
    return MD_OK;
}

void md_write_grounding(MdWriter *w, const MdGrounding *grounding) {
    md_write(w,",\"知識照会\":{\"概念ID\":");
    md_quote_n(w,grounding->concept,strlen(grounding->concept));
    md_write(w,",\"関係ID\":");
    md_quote_n(w,grounding->relation,strlen(grounding->relation));
    if (grounding->generation) {
        md_write(w,",\"知識世代\":");
        md_quote_n(w,grounding->generation,strlen(grounding->generation));
    }
    md_write(w,",\"候補\":");
    md_write(w,grounding->sources);
    md_write(w,"}");
}
