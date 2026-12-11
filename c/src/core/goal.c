#include "goal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { NODE_LIMIT = 3*MD_GOAL_STEP_LIMIT+1 };

#define GOAL_STORAGE_LIMIT ((size_t)NODE_LIMIT*((size_t)MD_RECORD_LIMIT+1u))

struct MdGoalStorage {
    char *bytes;
    size_t used, capacity;
    bool failed;
};

typedef enum {
    GOAL_ADD, GOAL_SUBTRACT, GOAL_MULTIPLY, GOAL_DIVIDE,
    GOAL_EQUAL, GOAL_NOT_EQUAL, GOAL_LESS, GOAL_LESS_EQUAL, GOAL_GREATER, GOAL_GREATER_EQUAL,
    GOAL_AND, GOAL_OR, GOAL_NOT, GOAL_JOIN, GOAL_SELECT, GOAL_READ, GOAL_SPECIALIZED
} GoalOperation;

typedef struct {
    const char *name;
    int rule, operands[3];
    size_t arity;
    GoalOperation operation;
    bool visiting, resolving, required, observed, input_invalid, input_changed, input_bound;
    MdGoalValue value;
} GoalNode;

typedef struct {
    GoalNode nodes[NODE_LIMIT];
    int order[MD_GOAL_STEP_LIMIT];
    size_t count, steps;
    MdGoalStorage storage;
    const MdJson *program, *current, *previous;
    int rules, inputs, previous_inputs;
    bool typed, selective;
    MdGoalRead reader;
    MdGoalExecute execute;
    void *context;
    MdWriter *proof;
    unsigned completed, available, extra, maximum, extensions;
    int stopped;
} Goal;

static bool storage_reserve(MdGoalStorage *storage,size_t amount)
{
    if (!storage || storage->failed || storage->used>GOAL_STORAGE_LIMIT ||
        amount>GOAL_STORAGE_LIMIT-storage->used) {
        if (storage) storage->failed=true;
        return false;
    }
    size_t needed=storage->used+amount;
    if (needed<=storage->capacity) return true;
    size_t capacity=storage->capacity ? storage->capacity : 2048u;
    while (capacity<needed) {
        if (capacity>GOAL_STORAGE_LIMIT/2u) {capacity=GOAL_STORAGE_LIMIT;break;}
        capacity*=2u;
    }
    char *grown=realloc(storage->bytes,capacity);
    if (!grown) {storage->failed=true;return false;}
    storage->bytes=grown;
    storage->capacity=capacity;
    return true;
}

static bool storage_copy(MdGoalStorage *storage,const char *bytes,size_t length,size_t *offset)
{
    if (!storage || !offset || (!bytes && length) || length>(size_t)MD_RECORD_LIMIT ||
        !storage_reserve(storage,length+1u)) {
        if (storage) storage->failed=true;
        return false;
    }
    *offset=storage->used;
    if (length) memcpy(storage->bytes+storage->used,bytes,length);
    storage->bytes[storage->used+length]='\0';
    storage->used+=length+1u;
    return true;
}

bool md_goal_value_set(MdGoalStorage *storage,MdGoalValue *out,MdGoalValueKind kind,
                       const char *bytes,size_t length)
{
    size_t offset;
    if (!out || kind==MD_GOAL_MISSING || !storage_copy(storage,bytes,length,&offset)) return false;
    *out=(MdGoalValue){.kind=kind,.data_offset=offset,.data_bytes=length};
    return true;
}

static const char *value_data(const MdGoalStorage *storage,const MdGoalValue *value)
{
    return storage && value && value->data_offset<=storage->used &&
           value->data_bytes<=storage->used-value->data_offset ?
           storage->bytes+value->data_offset : "";
}

const char *md_goal_value_data(const MdGoalStorage *storage,const MdGoalValue *value)
{
    return value_data(storage,value);
}

static const char *value_unit(const MdGoalStorage *storage,const MdGoalValue *value)
{
    return storage && value && value->unit_offset<=storage->used &&
           value->unit_bytes<=storage->used-value->unit_offset ?
           storage->bytes+value->unit_offset : "";
}

static bool set_unit(MdGoalStorage *storage,MdGoalValue *value,const char *unit,size_t length)
{
    if (!value || !storage_copy(storage,unit,length,&value->unit_offset)) return false;
    value->unit_bytes=length;
    return true;
}

static void storage_release(Goal *goal)
{
    if (goal) {free(goal->storage.bytes);free(goal);}
}

static bool type(const MdJson *j,int n,MdJsonKind k)
{
    return j && n>=0 && (size_t)n<j->count && j->nodes[n].kind==k;
}

static size_t members(const MdJson *j,int n)
{
    size_t count=0;
    for (int i=j->nodes[n].child;i>=0;i=j->nodes[i].next) ++count;
    return count;
}

static const char *string(const MdJson *j,int n)
{
    return type(j,n,MD_JSON_STRING) && !memchr(j->nodes[n].text,0,j->nodes[n].text_len) ?
           j->nodes[n].text : NULL;
}

static const char *name(const MdJson *j,int n)
{
    const char *text=string(j,n);
    if (!text || !*text || j->nodes[n].text_len>64u) return NULL;
    for (const unsigned char *p=(const unsigned char *)text;*p;++p)
        if (*p<32u || *p==127u) return NULL;
    return text;
}

static bool natural(const MdJson *j,int n,unsigned limit,unsigned *out)
{
    if (!type(j,n,MD_JSON_NUMBER)) return false;
    unsigned v=0;
    for (size_t i=0;i<j->nodes[n].text_len;++i) {
        unsigned digit=(unsigned char)j->nodes[n].text[i]-(unsigned)'0';
        if (digit>9 || v>limit/10 || (v==limit/10 && digit>limit%10)) return false;
        v=v*10+digit;
    }
    *out=v;
    return true;
}

static int slot(Goal *g,const char *label)
{
    if (!label) return -1;
    for (size_t i=0;i<g->count;++i) if (!strcmp(g->nodes[i].name,label)) return (int)i;
    if (g->count>=NODE_LIMIT) return -1;
    int i=(int)g->count++;
    g->nodes[i]=(GoalNode){.name=label,.rule=-1};
    return i;
}

/* Validate the reachable graph before executing it. Unrelated producers
   cannot consume resources or block an already available result. */
static const char *require(Goal *g,const MdJson *j,int rules,int node)
{
    static const struct { const char *id; GoalOperation operation; size_t arity; } kinds[]={
        {"加算",GOAL_ADD,2},{"減算",GOAL_SUBTRACT,2},{"乗算",GOAL_MULTIPLY,2},{"除算",GOAL_DIVIDE,2},
        {"一致",GOAL_EQUAL,2},{"不一致",GOAL_NOT_EQUAL,2},
        {"より小さい",GOAL_LESS,2},{"以下",GOAL_LESS_EQUAL,2},
        {"より大きい",GOAL_GREATER,2},{"以上",GOAL_GREATER_EQUAL,2},
        {"かつ",GOAL_AND,2},{"または",GOAL_OR,2},{"否定",GOAL_NOT,1},
        {"連結",GOAL_JOIN,2},{"選択",GOAL_SELECT,3},{"読取",GOAL_READ,2},
        {"専門実行",GOAL_SPECIALIZED,2}
    };
    if (node<0) return "GOAL_DEFINITION_INVALID";
    GoalNode *q=&g->nodes[node];
    if (q->required) return NULL;
    if (q->visiting) return "GOAL_DEPENDENCY_CYCLE";
    q->visiting=true;
    q->rule=md_json_get(j,rules,q->name);
    if (q->rule>=0) {
        if (!type(j,q->rule,MD_JSON_ARRAY) || members(j,q->rule)<2u ||
            (!g->typed && members(j,q->rule)!=3u)) return "GOAL_DEFINITION_INVALID";
        int head=j->nodes[q->rule].child;
        const char *op=name(j,head);
        size_t count=g->typed ? sizeof kinds/sizeof *kinds : 4u, k=0;
        while (k<count && (!op || strcmp(op,kinds[k].id))) ++k;
        if (k==count) return "GOAL_OPERATION_UNAVAILABLE";
        q->operation=kinds[k].operation;
        q->arity=kinds[k].arity;
        if (members(j,q->rule)!=q->arity+1u) return "GOAL_DEFINITION_INVALID";
        if (q->operation==GOAL_SELECT || q->operation==GOAL_AND || q->operation==GOAL_OR)
            g->selective=true;
        int operand=j->nodes[head].next;
        for (size_t i=0;i<q->arity;++i,operand=j->nodes[operand].next) {
            q->operands[i]=slot(g,name(j,operand));
            bool deferred=(q->operation==GOAL_SELECT && i>0u) ||
                          ((q->operation==GOAL_AND || q->operation==GOAL_OR) && i==1u);
            if (deferred) continue;
            const char *stop=require(g,j,rules,q->operands[i]);
            if (stop) return stop;
        }
        if (g->steps>=MD_GOAL_STEP_LIMIT) return "GOAL_DEFINITION_INVALID";
        g->order[g->steps++]=node;
    }
    q->required=true;
    q->visiting=false;
    return NULL;
}

static bool literal(MdGoalStorage *storage,MdGoalValue *out,const char *s,size_t n)
{
    char canonical[1536];
    if (!md_math_canonicalize_text(s,n,canonical,sizeof canonical)) return false;
    return md_goal_value_set(storage,out,MD_GOAL_NUMBER,canonical,strlen(canonical));
}

static bool prose(MdGoalStorage *storage,MdGoalValue *out,const MdJson *j,int n)
{
    const char *text=string(j,n);
    if (!text || j->nodes[n].text_len>(size_t)MD_RECORD_LIMIT) return false;
    return md_goal_value_set(storage,out,MD_GOAL_TEXT,text,j->nodes[n].text_len);
}

static bool json_value(MdGoalStorage *storage,MdGoalValue *out,const MdJson *j,int n)
{
    char json[MD_RECORD_LIMIT+1u];
    MdWriter writer={json,0,sizeof json,true};
    md_write_json(&writer,j,n);
    if (!writer.ok || writer.len>(size_t)MD_RECORD_LIMIT) {
        storage->failed=true;
        return false;
    }
    return md_goal_value_set(storage,out,MD_GOAL_JSON,json,writer.len);
}

static bool boolean(MdGoalStorage *storage,MdGoalValue *out,bool value)
{
    return md_goal_value_set(storage,out,MD_GOAL_BOOLEAN,value ? "1" : "0",1u);
}

static bool boolean_node(MdGoalStorage *storage,MdGoalValue *out,const MdJson *j,int n)
{
    if (!type(j,n,MD_JSON_TRUE) && !type(j,n,MD_JSON_FALSE)) return false;
    return boolean(storage,out,type(j,n,MD_JSON_TRUE));
}

bool md_goal_read_value(MdGoalStorage *storage,const MdJson *j,int n,bool typed_result,
                        MdGoalValue *out)
{
    if (type(j,n,MD_JSON_STRING)) return prose(storage,out,j,n);
    if (type(j,n,MD_JSON_NUMBER)) return literal(storage,out,j->nodes[n].text,j->nodes[n].text_len);
    if (boolean_node(storage,out,j,n)) return true;
    if (!typed_result || (!type(j,n,MD_JSON_OBJECT) && !type(j,n,MD_JSON_ARRAY) && !type(j,n,MD_JSON_NULL))) return false;
    if (!type(j,n,MD_JSON_OBJECT)) return json_value(storage,out,j,n);
    const char *tag=string(j,md_json_get(j,n,"種別"));
    if (!tag) return json_value(storage,out,j,n);
    if (!strcmp(tag,"文")) return prose(storage,out,j,md_json_get(j,n,"本文"));
    if (!strcmp(tag,"真偽")) return boolean_node(storage,out,j,md_json_get(j,n,"値"));
    if (!strcmp(tag,"整数") || !strcmp(tag,"有限十進")) {
        int index=md_json_get(j,n,"値");
        const char *number=string(j,index);
        return number && literal(storage,out,number,j->nodes[index].text_len);
    }
    if (!strcmp(tag,"有理数")) {
        const char *top=string(j,md_json_get(j,n,"分子"));
        const char *bottom=string(j,md_json_get(j,n,"分母"));
        if (!top || !bottom) return false;
        char fraction[1536];
        int bytes=snprintf(fraction,sizeof fraction,"%s/%s",top,bottom);
        return bytes>0 && (size_t)bytes<sizeof fraction && literal(storage,out,fraction,(size_t)bytes);
    }
    if (!strcmp(tag,"数量")) {
        if (members(j,n)!=3u) return false;
        int amount_node=md_json_get(j,n,"値"), unit_node=md_json_get(j,n,"単位ID");
        const char *unit=string(j,unit_node);
        MdGoalValue amount={0};
        size_t unit_bytes=unit_node>=0 ? j->nodes[unit_node].text_len : 0u;
        if (!unit || unit_bytes>=96u || !md_identifier(unit,unit_bytes) ||
            !md_goal_read_value(storage,j,amount_node,true,&amount) || amount.kind!=MD_GOAL_NUMBER) return false;
        *out=amount;
        out->kind=MD_GOAL_QUANTITY;
        return set_unit(storage,out,unit,unit_bytes);
    }
    return json_value(storage,out,j,n);
}

static bool input_value(Goal *g,const MdJson *j,int n,bool typed,MdGoalValue *out)
{
    *out=(MdGoalValue){0};
    if (n<0) return true;
    if (type(j,n,MD_JSON_NULL)) return typed ? md_goal_read_value(&g->storage,j,n,true,out) : true;
    if (type(j,n,MD_JSON_NUMBER))
        return literal(&g->storage,out,j->nodes[n].text,j->nodes[n].text_len);
    if (type(j,n,MD_JSON_STRING)) {
        if (literal(&g->storage,out,j->nodes[n].text,j->nodes[n].text_len)) return true;
        return typed && prose(&g->storage,out,j,n);
    }
    if (!typed) return false;
    if (boolean_node(&g->storage,out,j,n)) return true;
    if (type(j,n,MD_JSON_ARRAY)) return md_goal_read_value(&g->storage,j,n,true,out);
    if (!type(j,n,MD_JSON_OBJECT)) return false;
    const char *tag=string(j,md_json_get(j,n,"種別"));
    if (!tag) return md_goal_read_value(&g->storage,j,n,true,out);
    if (strcmp(tag,"資料") && strcmp(tag,"判断")) return md_goal_read_value(&g->storage,j,n,true,out);
    if (members(j,n)!=2u) return false;
    MdGoalValueKind kind=!strcmp(tag,"資料") ? MD_GOAL_DOCUMENT : MD_GOAL_JUDGMENT;
    int id_node=md_json_get(j,n,"識別");
    const char *id=string(j,id_node);
    if (!kind || !id || !md_identifier(id,j->nodes[id_node].text_len)) return false;
    return md_goal_value_set(&g->storage,out,kind,id,j->nodes[id_node].text_len);
}

static bool same_bytes(const char *left,size_t left_bytes,const char *right,size_t right_bytes)
{
    return left_bytes==right_bytes && (!left_bytes || !memcmp(left,right,left_bytes));
}

static bool equal(const Goal *g,const MdGoalValue *a,const MdGoalValue *b)
{
    return a->kind==b->kind &&
           (a->kind!=MD_GOAL_QUANTITY ||
            same_bytes(value_unit(&g->storage,a),a->unit_bytes,
                       value_unit(&g->storage,b),b->unit_bytes)) &&
           same_bytes(value_data(&g->storage,a),a->data_bytes,
                      value_data(&g->storage,b),b->data_bytes);
}

static bool scalar_kind(MdGoalValueKind kind)
{
    return kind==MD_GOAL_NUMBER || kind==MD_GOAL_TEXT || kind==MD_GOAL_BOOLEAN ||
           kind==MD_GOAL_QUANTITY;
}

static bool result_kind(MdGoalValueKind kind)
{
    return scalar_kind(kind) || kind==MD_GOAL_JSON;
}

static bool numeric_kind(MdGoalValueKind kind)
{
    return kind==MD_GOAL_NUMBER || kind==MD_GOAL_QUANTITY;
}

static bool comparable_scalar(const Goal *g,const MdGoalValue *left,const MdGoalValue *right)
{
    return left->kind==right->kind && scalar_kind(left->kind) &&
           (left->kind!=MD_GOAL_QUANTITY ||
            same_bytes(value_unit(&g->storage,left),left->unit_bytes,
                       value_unit(&g->storage,right),right->unit_bytes));
}

static const char *bind_inputs(Goal *g,const MdJson *j,int inputs,const MdJson *prior,int old)
{
    bool changed=false;
    for (size_t i=0;i<g->count;++i) {
        GoalNode *q=&g->nodes[i];
        if ((g->selective && !q->required) || q->input_bound) continue;
        int n=md_json_get(j,inputs,q->name);
        if (q->rule>=0) {
            if (n>=0) return "GOAL_DEFINITION_INVALID";
            q->input_bound=true;
            continue;
        }
        q->input_invalid=!input_value(g,j,n,g->typed,&q->value);
        if (q->input_invalid && !g->selective) return "GOAL_INPUT_INVALID";
        if (prior) {
            MdGoalValue earlier;
            bool earlier_invalid=!input_value(g,prior,md_json_get(prior,old,q->name),g->typed,&earlier);
            if (earlier_invalid && !g->selective) return "GOAL_INPUT_INVALID";
            q->input_changed=q->input_invalid!=earlier_invalid ||
                             (!q->input_invalid && !earlier_invalid && !equal(g,&q->value,&earlier));
            changed|=q->input_changed;
        }
        q->input_bound=true;
    }
    return prior && !changed && !g->selective ? "GOAL_INPUT_UNCHANGED" : NULL;
}

static void write_bytes(MdWriter *w,const char *bytes,size_t length)
{
    if (!w->ok) return;
    if (w->len>=w->cap || length>=w->cap-w->len) {w->ok=false;return;}
    if (length) memcpy(w->buf+w->len,bytes,length);
    w->len+=length;
    w->buf[w->len]='\0';
}

static void write_value(const Goal *g,MdWriter *w,const MdGoalValue *value)
{
    const char *data=value_data(&g->storage,value);
    const char *unit=value_unit(&g->storage,value);
    switch (value->kind) {
    case MD_GOAL_NUMBER: write_bytes(w,data,value->data_bytes); break;
    case MD_GOAL_BOOLEAN:
        md_write(w,data[0]=='1' ? "{\"種別\":\"真偽\",\"値\":true}" : "{\"種別\":\"真偽\",\"値\":false}");
        break;
    case MD_GOAL_TEXT:
        md_write(w,"{\"種別\":\"文\",\"本文\":");md_quote_n(w,data,value->data_bytes);md_write(w,"}");
        break;
    case MD_GOAL_DOCUMENT: case MD_GOAL_JUDGMENT:
        md_write(w,value->kind==MD_GOAL_DOCUMENT ? "{\"種別\":\"資料\",\"識別\":" : "{\"種別\":\"判断\",\"識別\":");
        md_quote_n(w,data,value->data_bytes);md_write(w,"}");
        break;
    case MD_GOAL_QUANTITY:
        md_write(w,"{\"種別\":\"数量\",\"値\":");write_bytes(w,data,value->data_bytes);
        md_write(w,",\"単位ID\":");md_quote_n(w,unit,value->unit_bytes);md_write(w,"}");
        break;
    case MD_GOAL_JSON: write_bytes(w,data,value->data_bytes); break;
    default: w->ok=false;
    }
}

static const char *arithmetic(Goal *g,GoalNode *q,const MdGoalValue *a,const MdGoalValue *b)
{
    static const MdMathOperation operations[]={MD_MATH_ADD,MD_MATH_SUBTRACT,MD_MATH_MULTIPLY,MD_MATH_DIVIDE};
    bool aq=a->kind==MD_GOAL_QUANTITY,bq=b->kind==MD_GOAL_QUANTITY;
    MdGoalValueKind output=MD_GOAL_NUMBER;
    char unit[96];
    size_t unit_bytes=0;
    const MdGoalValue *unit_value_source=NULL;
    if (aq) unit_value_source=a;
    else if (bq) unit_value_source=b;
    if (unit_value_source) {
        unit_bytes=unit_value_source->unit_bytes;
        if (unit_bytes>=sizeof unit) return "GOAL_OPERATION_TYPE_MISMATCH";
        memcpy(unit,value_unit(&g->storage,unit_value_source),unit_bytes);
        unit[unit_bytes]='\0';
    }
    if (!numeric_kind(a->kind) || !numeric_kind(b->kind)) return "GOAL_OPERATION_TYPE_MISMATCH";
    if (q->operation==GOAL_ADD || q->operation==GOAL_SUBTRACT) {
        if (aq!=bq || (aq && !same_bytes(value_unit(&g->storage,a),a->unit_bytes,
                                          value_unit(&g->storage,b),b->unit_bytes)))
            return "GOAL_OPERATION_TYPE_MISMATCH";
        if (aq) output=MD_GOAL_QUANTITY;
    } else if (q->operation==GOAL_MULTIPLY) {
        if (aq && bq) return "GOAL_OPERATION_TYPE_MISMATCH";
        if (aq || bq) output=MD_GOAL_QUANTITY;
    } else if (q->operation==GOAL_DIVIDE) {
        if (!aq && bq) return "GOAL_OPERATION_TYPE_MISMATCH";
        if (aq && bq) {
            if (!same_bytes(value_unit(&g->storage,a),a->unit_bytes,
                            value_unit(&g->storage,b),b->unit_bytes)) return "GOAL_OPERATION_TYPE_MISMATCH";
        } else if (aq) output=MD_GOAL_QUANTITY;
    }
    char operands[3200];
    int len=snprintf(operands,sizeof operands,"{\"values\":[%.*s,%.*s]}",
                     (int)a->data_bytes,value_data(&g->storage,a),
                     (int)b->data_bytes,value_data(&g->storage,b));
    MdJson values;
    if (len<=0 || (size_t)len>=sizeof operands || !md_json_parse(&values,operands,(size_t)len))
        return "ARITHMETIC_RESOURCE_LIMIT";
    MdMathResult answer;
    if (md_math_calculate(&values,md_json_get(&values,0,"values"),operations[q->operation],&answer)!=MD_OK)
        return "ARITHMETIC_RESOURCE_LIMIT";
    if (!answer.adopted) return answer.reason;
    if (!md_goal_value_set(&g->storage,&q->value,output,answer.value,strlen(answer.value)) ||
        (output==MD_GOAL_QUANTITY && !set_unit(&g->storage,&q->value,unit,unit_bytes)))
        return "SPECIALIZED_RESOURCE_LIMIT";
    return NULL;
}

static MdStatus produce(Goal *g,GoalNode *q,int used[2],MdWriter *evidence,const char **reason)
{
    const MdGoalValue *a=&g->nodes[used[0]].value;
    const MdGoalValue *b=used[1]>=0 ? &g->nodes[used[1]].value : NULL;
    switch (q->operation) {
    case GOAL_ADD: case GOAL_SUBTRACT: case GOAL_MULTIPLY: case GOAL_DIVIDE:
        *reason=arithmetic(g,q,a,b);
        break;
    case GOAL_EQUAL: case GOAL_NOT_EQUAL:
        if (!b || !comparable_scalar(g,a,b))
            *reason="GOAL_OPERATION_TYPE_MISMATCH";
        else if (!boolean(&g->storage,&q->value,
                          equal(g,a,b)==(q->operation==GOAL_EQUAL))) *reason="SPECIALIZED_RESOURCE_LIMIT";
        break;
    case GOAL_LESS: case GOAL_LESS_EQUAL: case GOAL_GREATER: case GOAL_GREATER_EQUAL: {
        if (!b || !numeric_kind(a->kind) || !numeric_kind(b->kind) || a->kind!=b->kind ||
            (a->kind==MD_GOAL_QUANTITY && !same_bytes(value_unit(&g->storage,a),a->unit_bytes,
                                                       value_unit(&g->storage,b),b->unit_bytes))) {
            *reason="GOAL_OPERATION_TYPE_MISMATCH";
            break;
        }
        int order;
        if (!md_math_compare_literals(value_data(&g->storage,a),a->data_bytes,
                                      value_data(&g->storage,b),b->data_bytes,&order))
            *reason="ARITHMETIC_RESOURCE_LIMIT";
        else {
            bool value=q->operation==GOAL_LESS ? order<0 :
                       q->operation==GOAL_LESS_EQUAL ? order<=0 :
                       q->operation==GOAL_GREATER ? order>0 : order>=0;
            if (!boolean(&g->storage,&q->value,value)) *reason="SPECIALIZED_RESOURCE_LIMIT";
        }
        break;
    }
    case GOAL_AND: case GOAL_OR:
        if (a->kind!=MD_GOAL_BOOLEAN || (b && b->kind!=MD_GOAL_BOOLEAN))
            *reason="GOAL_OPERATION_TYPE_MISMATCH";
        else if (!b) q->value=*a;
        else if (!boolean(&g->storage,&q->value,
                          q->operation==GOAL_AND ? value_data(&g->storage,a)[0]=='1' &&
                                                   value_data(&g->storage,b)[0]=='1' :
                                                   value_data(&g->storage,a)[0]=='1' ||
                                                   value_data(&g->storage,b)[0]=='1'))
            *reason="SPECIALIZED_RESOURCE_LIMIT";
        break;
    case GOAL_NOT:
        if (a->kind!=MD_GOAL_BOOLEAN) *reason="GOAL_OPERATION_TYPE_MISMATCH";
        else if (!boolean(&g->storage,&q->value,value_data(&g->storage,a)[0]!='1'))
            *reason="SPECIALIZED_RESOURCE_LIMIT";
        break;
    case GOAL_JOIN:
        if (!b || a->kind!=MD_GOAL_TEXT || b->kind!=MD_GOAL_TEXT) *reason="GOAL_OPERATION_TYPE_MISMATCH";
        else {
            if (a->data_bytes>(size_t)MD_RECORD_LIMIT-b->data_bytes) *reason="SPECIALIZED_RESOURCE_LIMIT";
            else {
                size_t length=a->data_bytes+b->data_bytes;
                char joined[MD_RECORD_LIMIT+1u];
                memcpy(joined,value_data(&g->storage,a),a->data_bytes);
                memcpy(joined+a->data_bytes,value_data(&g->storage,b),b->data_bytes);
                joined[length]='\0';
                if (!md_goal_value_set(&g->storage,&q->value,MD_GOAL_TEXT,joined,length))
                    *reason="SPECIALIZED_RESOURCE_LIMIT";
            }
        }
        break;
    case GOAL_SELECT: if (b) q->value=*b; else *reason="GOAL_OPERATION_TYPE_MISMATCH"; break;
    case GOAL_READ:
        if (!b || b->kind!=MD_GOAL_TEXT) *reason="GOAL_OPERATION_TYPE_MISMATCH";
        else if (a->kind==MD_GOAL_JSON) {
            MdJson document;
            int selected;
            const char *json=value_data(&g->storage,a);
            size_t path_bytes=b->data_bytes;
            char path[MD_RECORD_LIMIT+1u];
            memcpy(path,value_data(&g->storage,b),path_bytes);
            path[path_bytes]='\0';
            if (!md_json_parse_document(&document,json,a->data_bytes,NULL)) *reason="GOAL_READ_TYPE_UNAVAILABLE";
            else if (memchr(path,0,path_bytes) ||
                     md_json_pointer(&document,path,path_bytes,&selected)!=MD_POINTER_OK)
                *reason="GOAL_READ_UNAVAILABLE";
            else if (!md_goal_read_value(&g->storage,&document,selected,true,&q->value))
                *reason="GOAL_READ_TYPE_UNAVAILABLE";
            else {
                md_write(evidence,"{\"JSONポインター\":");
                md_quote_n(evidence,path,path_bytes);
                md_write(evidence,"}");
            }
        } else if (a->kind!=MD_GOAL_DOCUMENT && a->kind!=MD_GOAL_JUDGMENT)
            *reason="GOAL_OPERATION_TYPE_MISMATCH";
        else if (!g->reader) *reason="GOAL_READ_UNAVAILABLE";
        else {
            char id[MD_ID_LIMIT+1u],path[MD_RECORD_LIMIT+1u];
            if (!a->data_bytes || a->data_bytes>MD_ID_LIMIT || b->data_bytes>MD_RECORD_LIMIT ||
                memchr(value_data(&g->storage,a),0,a->data_bytes) ||
                memchr(value_data(&g->storage,b),0,b->data_bytes)) {
                *reason="GOAL_OPERATION_TYPE_MISMATCH";
                break;
            }
            memcpy(id,value_data(&g->storage,a),a->data_bytes);id[a->data_bytes]='\0';
            memcpy(path,value_data(&g->storage,b),b->data_bytes);path[b->data_bytes]='\0';
            return g->reader(g->context,&g->storage,a->kind,id,path,&q->value,evidence,reason);
        }
        break;
    case GOAL_SPECIALIZED:
        if (!b || a->kind!=MD_GOAL_TEXT || b->kind!=MD_GOAL_JSON ||
            !a->data_bytes || a->data_bytes>MD_ID_LIMIT ||
            memchr(value_data(&g->storage,a),0,a->data_bytes))
            *reason="GOAL_OPERATION_TYPE_MISMATCH";
        else if (!g->execute) *reason="GOAL_CAPABILITY_UNAVAILABLE";
        else {
            char id[MD_ID_LIMIT+1u];
            memcpy(id,value_data(&g->storage,a),a->data_bytes);id[a->data_bytes]='\0';
            MdStatus status=g->execute(g->context,&g->storage,id,b,&q->value,evidence,reason);
            if (status==MD_OK && !*reason && (!q->value.kind || !result_kind(q->value.kind)))
                *reason="GOAL_CAPABILITY_OUTPUT_INVALID";
            return status;
        }
        break;
    }
    return MD_OK;
}

static MdStatus advance(Goal *g,GoalNode *q,int used[2],size_t read_count,const char **reason)
{
    if (g->completed==g->available && g->completed && g->extra && g->available<g->maximum) {
        unsigned room=g->maximum-g->available;
        g->available+=g->extra<room ? g->extra : room;
        ++g->extensions;
    }
    if (g->completed>=g->available) {
        *reason="GOAL_BUDGET_EXHAUSTED";
        return MD_OK;
    }
    char metadata[1536];
    MdWriter evidence={metadata,0,sizeof metadata,true};
    MdStatus status=produce(g,q,used,&evidence,reason);
    if (status!=MD_OK || *reason) return status;
    MdWriter *proof=g->proof;
    if (g->completed++) md_write(proof,",");
    md_write(proof,"{\"成果名\":");md_quote_n(proof,q->name,strlen(q->name));
    md_write(proof,",\"読取\":[");
    for (size_t i=0;i<read_count;++i) {
        if (i) md_write(proof,",");
        md_quote_n(proof,g->nodes[used[i]].name,strlen(g->nodes[used[i]].name));
    }
    md_write(proof,"],\"値\":");write_value(g,proof,&q->value);
    if (evidence.len) {
        md_write(proof,",\"読取根拠\":");
        md_write(proof,metadata);
    }
    if (!evidence.ok) proof->ok=false;
    md_write(proof,"}");
    return MD_OK;
}

static MdStatus resolve(Goal *g,int index,const char **reason)
{
    GoalNode *q=&g->nodes[index];
    q->observed=true;
    if (q->resolving) {
        *reason="GOAL_DEPENDENCY_CYCLE";
        g->stopped=index;
        return MD_OK;
    }
    if (q->value.kind) return MD_OK;
    if (q->rule<0) {
        *reason=q->input_invalid ? "GOAL_CONDITIONAL_INPUT_INVALID" : "GOAL_INPUT_MISSING";
        g->stopped=index;
        return MD_OK;
    }
    q->resolving=true;
    int used[2]={q->operands[0],q->arity>1u ? q->operands[1] : -1};
    MdStatus status=resolve(g,used[0],reason);
    if (status!=MD_OK || *reason) goto done;
    if (q->operation==GOAL_SELECT) {
        const MdGoalValue *condition=&g->nodes[used[0]].value;
        if (condition->kind!=MD_GOAL_BOOLEAN) {
            *reason="GOAL_OPERATION_TYPE_MISMATCH";
            g->stopped=index;
            goto done;
        }
        used[1]=q->operands[value_data(&g->storage,condition)[0]=='1' ? 1 : 2];
    } else if (q->operation==GOAL_NOT) {
        status=advance(g,q,used,1u,reason);
        if (*reason) g->stopped=index;
        goto done;
    } else if (q->operation==GOAL_AND || q->operation==GOAL_OR) {
        const MdGoalValue *condition=&g->nodes[used[0]].value;
        if (condition->kind!=MD_GOAL_BOOLEAN) {
            *reason="GOAL_OPERATION_TYPE_MISMATCH";
            g->stopped=index;
            goto done;
        }
        bool value=value_data(&g->storage,condition)[0]=='1';
        if ((q->operation==GOAL_AND && !value) || (q->operation==GOAL_OR && value)) {
            used[1]=-1;
            status=advance(g,q,used,1u,reason);
            if (*reason) g->stopped=index;
            goto done;
        }
    }
    if (q->operation==GOAL_SELECT || q->operation==GOAL_AND || q->operation==GOAL_OR) {
        const char *stop=require(g,g->program,g->rules,used[1]);
        if (!stop) stop=bind_inputs(g,g->current,g->inputs,g->previous,g->previous_inputs);
        if (stop) {
            *reason=stop;
            g->stopped=index;
            goto done;
        }
    }
    status=resolve(g,used[1],reason);
    if (status!=MD_OK || *reason) goto done;
    status=advance(g,q,used,2u,reason);
    if (*reason) g->stopped=index;
done:
    q->resolving=false;
    return status;
}

bool md_goal_revision_accepted(const char *reason)
{
    static const char *const valid[]={
        "GOAL_RESULT_VERIFIED","GOAL_INPUT_MISSING","GOAL_INPUT_UNCHANGED",
        "GOAL_BUDGET_EXHAUSTED","GOAL_VALIDATION_FAILED",
        "ARITHMETIC_DIVISION_BY_ZERO","ARITHMETIC_RESOURCE_LIMIT","SPECIALIZED_RESOURCE_LIMIT",
        "GOAL_READ_UNAVAILABLE","GOAL_READ_TYPE_UNAVAILABLE","GOAL_OPERATION_TYPE_MISMATCH",
        "GOAL_CAPABILITY_UNAVAILABLE","GOAL_CAPABILITY_INAPPLICABLE","GOAL_CAPABILITY_NOT_ADOPTED"
    };
    for (size_t i=0;i<sizeof valid/sizeof *valid;++i) if (reason && !strcmp(reason,valid[i])) return true;
    return false;
}

static void write_goal_output(const Goal *g,const MdGoalValue *answer,MdWriter *output)
{
    if (answer->kind==MD_GOAL_JSON) {
        md_write(output,"{\"種別\":\"JSON\",\"値\":");
        write_value(g,output,answer);
        md_write(output,"}");
    } else if (answer->kind==MD_GOAL_TEXT) write_value(g,output,answer);
    else {
        md_write(output,"{\"種別\":\"値\",\"値\":");
        write_value(g,output,answer);
        md_write(output,"}");
    }
}

MdStatus md_goal_evaluate(const MdJson *program,int definition,const MdJson *current,int update,
                          const MdJson *previous,int previous_inputs,bool typed,
                          MdGoalRead reader,MdGoalExecute execute,void *context,
                          MdMathResult *result,MdWriter *output)
{
    *result=(MdMathResult){.reason="GOAL_DEFINITION_INVALID"};
    if (!output || !output->buf || !output->ok || output->len>=output->cap) return MD_REJECTED;
    if (!type(program,definition,MD_JSON_OBJECT) || !type(current,update,MD_JSON_OBJECT)) return MD_OK;
    int check=md_json_get(program,definition,"検算"),limit=md_json_get(program,definition,"最大作用数");
    if (members(program,definition)!=6u+(size_t)(check>=0)+(size_t)(limit>=0) ||
        (previous && members(current,update)!=2u)) return MD_OK;
    int rules=md_json_get(program,definition,"作用"),inputs=md_json_get(current,update,"入力");
    unsigned soft,extra,version,maximum=MD_GOAL_STEP_LIMIT;
    const char *target=name(program,md_json_get(program,definition,"目的"));
    if (!target || !type(program,rules,MD_JSON_OBJECT) || members(program,rules)>MD_GOAL_STEP_LIMIT ||
        !type(current,inputs,MD_JSON_OBJECT) || members(current,inputs)>NODE_LIMIT ||
        !natural(program,md_json_get(program,definition,"初期予算"),MD_GOAL_STEP_LIMIT,&soft) ||
        !natural(program,md_json_get(program,definition,"予算増分"),MD_GOAL_STEP_LIMIT,&extra) ||
        (limit>=0 && !natural(program,limit,MD_GOAL_STEP_LIMIT,&maximum)) ||
        !natural(current,md_json_get(current,update,"入力版"),1000000000u,&version) || !version) return MD_OK;
    int old=previous ? md_json_get(previous,previous_inputs,"入力") : -1;
    if (previous) {
        unsigned prior_version;
        if (!type(previous,old,MD_JSON_OBJECT) ||
            !natural(previous,md_json_get(previous,previous_inputs,"入力版"),1000000000u,&prior_version) ||
            version<=prior_version) {result->reason="GOAL_VERSION_STALE";return MD_OK;}
    }
    Goal *g=calloc(1,sizeof *g);
    if (!g) return MD_ERROR;
    MdGoalValue expected={0};
    if (check>=0 && (!input_value(g,program,check,typed,&expected) || !expected.kind ||
                     !result_kind(expected.kind))) {
        if (g->storage.failed) result->reason="SPECIALIZED_RESOURCE_LIMIT";
        storage_release(g);
        return MD_OK;
    }
    MdWriter proof={result->evidence,0,sizeof result->evidence,true};
    g->typed=typed;
    g->reader=reader;
    g->execute=execute;
    g->context=context;
    g->proof=&proof;
    g->program=program;
    g->current=current;
    g->previous=previous;
    g->rules=rules;
    g->inputs=inputs;
    g->previous_inputs=old;
    g->available=soft<maximum ? soft : maximum;
    g->extra=extra;
    g->maximum=maximum;
    g->stopped=-1;
    int root=slot(g,target);
    const char *stop=require(g,program,rules,root);
    if (!stop) stop=bind_inputs(g,current,inputs,previous,old);
    char tag[128];
    snprintf(tag,sizeof tag,"[{\"入力版\":%u,\"初期予算\":%u,\"予算増分\":%u,\"最大作用数\":%u,\"達成した中間状態\":[",version,soft,extra,maximum);
    md_write(&proof,tag);
    MdStatus state=MD_OK;
    if (!stop && g->selective) {
        size_t first_step=proof.len;
        state=resolve(g,root,&stop);
        if (state==MD_OK && previous) {
            bool relevant_change=false;
            for (size_t i=0;i<g->count;++i)
                if (g->nodes[i].observed && g->nodes[i].input_changed) relevant_change=true;
            if (!relevant_change) {
                stop="GOAL_INPUT_UNCHANGED";
                proof.len=first_step;
                proof.ok=true;
                g->extensions=0;
                g->stopped=-1;
            }
        }
    }
    else {
        /* The established eager network executes reachable producers in this
           order, including any progress before a later read is held. */
        for (size_t i=0;!stop && state==MD_OK && i<g->steps;++i)
            state=resolve(g,g->order[i],&stop);
    }
    if (state!=MD_OK) {storage_release(g);return state;}
    snprintf(tag,sizeof tag,"],\"予算拡張数\":%u,\"不足入力\":[",g->extensions);
    md_write(&proof,tag);
    bool separator=false;
    for (size_t i=0;i<g->count;++i) {
        const GoalNode *q=&g->nodes[i];
        if (!q->required || q->rule>=0 || q->value.kind ||
            (g->selective && (!q->observed || (stop && !strcmp(stop,"GOAL_INPUT_UNCHANGED"))))) continue;
        if (separator) md_write(&proof,",");
        md_quote_n(&proof,q->name,strlen(q->name));
        separator=true;
    }
    md_write(&proof,"]");
    const MdGoalValue *answer=&g->nodes[root].value;
    if (!stop && !answer->kind) stop="GOAL_INPUT_MISSING";
    if (!stop && !result_kind(answer->kind)) stop="GOAL_OPERATION_TYPE_MISMATCH";
    if (!stop && check>=0 && !equal(g,answer,&expected)) stop="GOAL_VALIDATION_FAILED";
    if (g->typed && stop && g->stopped>=0 &&
        (!strcmp(stop,"GOAL_READ_UNAVAILABLE") || !strcmp(stop,"GOAL_READ_TYPE_UNAVAILABLE") ||
         !strcmp(stop,"GOAL_OPERATION_TYPE_MISMATCH"))) {
        const char *step=g->nodes[g->stopped].name;
        md_write(&proof,",\"保留段階\":");md_quote_n(&proof,step,strlen(step));
    }
    md_write(&proof,"}]");
    if (!proof.ok || proof.len>2800u) {
        result->evidence[0]=0;
        stop="SPECIALIZED_RESOURCE_LIMIT";
    }
    if (g->storage.failed) stop="SPECIALIZED_RESOURCE_LIMIT";
    if (!stop) {
        size_t begin=output->len;
        write_goal_output(g,answer,output);
        if (!output->ok) {
            output->len=begin;
            output->buf[begin]='\0';
            output->ok=true;
            stop="SPECIALIZED_RESOURCE_LIMIT";
        } else result->adopted=true;
    }
    result->reason=stop ? stop : "GOAL_RESULT_VERIFIED";
    storage_release(g);
    return MD_OK;
}

