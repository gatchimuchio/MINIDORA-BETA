#include "goal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { NODE_LIMIT = 3*MD_GOAL_STEP_LIMIT+1 };

typedef enum {
    GOAL_ADD, GOAL_SUBTRACT, GOAL_MULTIPLY, GOAL_DIVIDE,
    GOAL_EQUAL, GOAL_JOIN, GOAL_SELECT, GOAL_READ
} GoalOperation;

typedef struct {
    const char *name;
    int rule, operands[3];
    size_t arity;
    GoalOperation operation;
    bool visiting, required, observed, input_invalid, input_changed;
    MdGoalValue value;
} GoalNode;

typedef struct {
    GoalNode nodes[NODE_LIMIT];
    int order[MD_GOAL_STEP_LIMIT];
    size_t count, steps;
    bool typed, selective;
    MdGoalRead reader;
    void *context;
    MdWriter *proof;
    unsigned completed, available, extra, maximum, extensions;
    int stopped;
} Goal;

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
        {"一致",GOAL_EQUAL,2},{"連結",GOAL_JOIN,2},{"選択",GOAL_SELECT,3},{"読取",GOAL_READ,2}
    };
    if (node<0) return "GOAL_DEFINITION_INVALID";
    GoalNode *q=&g->nodes[node];
    if (q->required) return NULL;
    if (q->visiting) return "GOAL_DEPENDENCY_CYCLE";
    q->visiting=true;
    q->rule=md_json_get(j,rules,q->name);
    if (q->rule>=0) {
        if (!type(j,q->rule,MD_JSON_ARRAY) || members(j,q->rule)<3u ||
            (!g->typed && members(j,q->rule)!=3u)) return "GOAL_DEFINITION_INVALID";
        int head=j->nodes[q->rule].child;
        const char *op=name(j,head);
        size_t count=g->typed ? sizeof kinds/sizeof *kinds : 4u, k=0;
        while (k<count && (!op || strcmp(op,kinds[k].id))) ++k;
        if (k==count) return "GOAL_OPERATION_UNAVAILABLE";
        q->operation=kinds[k].operation;
        q->arity=kinds[k].arity;
        if (members(j,q->rule)!=q->arity+1u) return "GOAL_DEFINITION_INVALID";
        if (q->operation==GOAL_SELECT) g->selective=true;
        int operand=j->nodes[head].next;
        for (size_t i=0;i<q->arity;++i,operand=j->nodes[operand].next) {
            q->operands[i]=slot(g,name(j,operand));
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

static bool literal(MdGoalValue *out,const char *s,size_t n)
{
    if (!md_math_canonicalize_text(s,n,out->data,sizeof out->data)) return false;
    out->kind=MD_GOAL_NUMBER;
    return true;
}

static bool prose(MdGoalValue *out,const MdJson *j,int n)
{
    const char *text=string(j,n);
    if (!text || j->nodes[n].text_len>=sizeof out->data) return false;
    memcpy(out->data,text,j->nodes[n].text_len+1u);
    out->kind=MD_GOAL_TEXT;
    return true;
}

static bool json_value(MdGoalValue *out,const MdJson *j,int n)
{
    MdWriter writer={out->data,0,sizeof out->data,true};
    md_write_json(&writer,j,n);
    if (!writer.ok || writer.len>=sizeof out->data) return false;
    out->data[writer.len]='\0';
    out->kind=MD_GOAL_JSON;
    return true;
}

static void boolean(MdGoalValue *out,bool value)
{
    out->kind=MD_GOAL_BOOLEAN;
    out->data[0]=value ? '1' : '0';
    out->data[1]='\0';
}

static bool boolean_node(MdGoalValue *out,const MdJson *j,int n)
{
    if (!type(j,n,MD_JSON_TRUE) && !type(j,n,MD_JSON_FALSE)) return false;
    boolean(out,type(j,n,MD_JSON_TRUE));
    return true;
}

bool md_goal_read_value(const MdJson *j,int n,bool typed_result,MdGoalValue *out)
{
    if (type(j,n,MD_JSON_STRING)) return prose(out,j,n);
    if (type(j,n,MD_JSON_NUMBER)) return literal(out,j->nodes[n].text,j->nodes[n].text_len);
    if (boolean_node(out,j,n)) return true;
    if (!typed_result || (!type(j,n,MD_JSON_OBJECT) && !type(j,n,MD_JSON_ARRAY) && !type(j,n,MD_JSON_NULL))) return false;
    if (!type(j,n,MD_JSON_OBJECT)) return json_value(out,j,n);
    const char *tag=string(j,md_json_get(j,n,"種別"));
    if (!tag) return json_value(out,j,n);
    if (!strcmp(tag,"文")) return prose(out,j,md_json_get(j,n,"本文"));
    if (!strcmp(tag,"真偽")) return boolean_node(out,j,md_json_get(j,n,"値"));
    if (!strcmp(tag,"整数") || !strcmp(tag,"有限十進")) {
        int index=md_json_get(j,n,"値");
        const char *number=string(j,index);
        return number && literal(out,number,j->nodes[index].text_len);
    }
    if (!strcmp(tag,"有理数")) {
        const char *top=string(j,md_json_get(j,n,"分子"));
        const char *bottom=string(j,md_json_get(j,n,"分母"));
        if (!top || !bottom) return false;
        char fraction[1536];
        int bytes=snprintf(fraction,sizeof fraction,"%s/%s",top,bottom);
        return bytes>0 && (size_t)bytes<sizeof fraction && literal(out,fraction,(size_t)bytes);
    }
    if (!strcmp(tag,"数量")) {
        if (members(j,n)!=3u) return false;
        int amount_node=md_json_get(j,n,"値"), unit_node=md_json_get(j,n,"単位ID");
        const char *unit=string(j,unit_node);
        MdGoalValue amount={0};
        if (!unit || j->nodes[unit_node].text_len>=sizeof out->unit ||
            !md_identifier(unit,j->nodes[unit_node].text_len) ||
            !md_goal_read_value(j,amount_node,true,&amount) || amount.kind!=MD_GOAL_NUMBER) return false;
        out->kind=MD_GOAL_QUANTITY;
        memcpy(out->data,amount.data,strlen(amount.data)+1u);
        memcpy(out->unit,unit,j->nodes[unit_node].text_len+1u);
        return true;
    }
    return json_value(out,j,n);
}

static bool input_value(const MdJson *j,int n,bool typed,MdGoalValue *out)
{
    *out=(MdGoalValue){0};
    if (n<0) return true;
    if (type(j,n,MD_JSON_NULL)) return typed ? md_goal_read_value(j,n,true,out) : true;
    if (type(j,n,MD_JSON_NUMBER))
        return literal(out,j->nodes[n].text,j->nodes[n].text_len);
    if (type(j,n,MD_JSON_STRING)) {
        if (literal(out,j->nodes[n].text,j->nodes[n].text_len)) return true;
        return typed && prose(out,j,n);
    }
    if (!typed) return false;
    if (boolean_node(out,j,n)) return true;
    if (type(j,n,MD_JSON_ARRAY)) return md_goal_read_value(j,n,true,out);
    if (!type(j,n,MD_JSON_OBJECT)) return false;
    const char *tag=string(j,md_json_get(j,n,"種別"));
    if (!tag) return md_goal_read_value(j,n,true,out);
    if (strcmp(tag,"資料") && strcmp(tag,"判断")) return md_goal_read_value(j,n,true,out);
    if (members(j,n)!=2u) return false;
    MdGoalValueKind kind=!strcmp(tag,"資料") ? MD_GOAL_DOCUMENT : MD_GOAL_JUDGMENT;
    int id_node=md_json_get(j,n,"識別");
    const char *id=string(j,id_node);
    if (!kind || !id || !md_identifier(id,j->nodes[id_node].text_len)) return false;
    out->kind=kind;
    memcpy(out->data,id,j->nodes[id_node].text_len+1u);
    return true;
}

static bool equal(const MdGoalValue *a,const MdGoalValue *b)
{
    return a->kind==b->kind &&
           (a->kind!=MD_GOAL_QUANTITY || !strcmp(a->unit,b->unit)) &&
           !strcmp(a->data,b->data);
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

static const char *bind_inputs(Goal *g,const MdJson *j,int inputs,const MdJson *prior,int old)
{
    bool changed=false;
    for (size_t i=0;i<g->count;++i) {
        GoalNode *q=&g->nodes[i];
        int n=md_json_get(j,inputs,q->name);
        if (q->rule>=0) {
            if (n>=0) return "GOAL_DEFINITION_INVALID";
            continue;
        }
        q->input_invalid=!input_value(j,n,g->typed,&q->value);
        if (q->input_invalid && !g->selective) return "GOAL_INPUT_INVALID";
        if (prior) {
            MdGoalValue earlier;
            bool earlier_invalid=!input_value(prior,md_json_get(prior,old,q->name),g->typed,&earlier);
            if (earlier_invalid && !g->selective) return "GOAL_INPUT_INVALID";
            q->input_changed=q->input_invalid!=earlier_invalid ||
                             (!q->input_invalid && !earlier_invalid && !equal(&q->value,&earlier));
            changed|=q->input_changed;
        }
    }
    return prior && !changed ? "GOAL_INPUT_UNCHANGED" : NULL;
}

static void write_value(MdWriter *w,const MdGoalValue *value)
{
    switch (value->kind) {
    case MD_GOAL_NUMBER: md_write(w,value->data); break;
    case MD_GOAL_BOOLEAN:
        md_write(w,value->data[0]=='1' ? "{\"種別\":\"真偽\",\"値\":true}" : "{\"種別\":\"真偽\",\"値\":false}");
        break;
    case MD_GOAL_TEXT:
        md_write(w,"{\"種別\":\"文\",\"本文\":");md_quote_n(w,value->data,strlen(value->data));md_write(w,"}");
        break;
    case MD_GOAL_DOCUMENT: case MD_GOAL_JUDGMENT:
        md_write(w,value->kind==MD_GOAL_DOCUMENT ? "{\"種別\":\"資料\",\"識別\":" : "{\"種別\":\"判断\",\"識別\":");
        md_quote_n(w,value->data,strlen(value->data));md_write(w,"}");
        break;
    case MD_GOAL_QUANTITY:
        md_write(w,"{\"種別\":\"数量\",\"値\":");md_write(w,value->data);
        md_write(w,",\"単位ID\":");md_quote_n(w,value->unit,strlen(value->unit));md_write(w,"}");
        break;
    case MD_GOAL_JSON: md_write(w,value->data); break;
    default: w->ok=false;
    }
}

static const char *arithmetic(GoalNode *q,const MdGoalValue *a,const MdGoalValue *b)
{
    static const MdMathOperation operations[]={MD_MATH_ADD,MD_MATH_SUBTRACT,MD_MATH_MULTIPLY,MD_MATH_DIVIDE};
    bool aq=a->kind==MD_GOAL_QUANTITY,bq=b->kind==MD_GOAL_QUANTITY;
    MdGoalValueKind output=MD_GOAL_NUMBER;
    const char *unit=NULL;
    if (!numeric_kind(a->kind) || !numeric_kind(b->kind)) return "GOAL_OPERATION_TYPE_MISMATCH";
    if (q->operation==GOAL_ADD || q->operation==GOAL_SUBTRACT) {
        if (aq!=bq || (aq && strcmp(a->unit,b->unit))) return "GOAL_OPERATION_TYPE_MISMATCH";
        if (aq) { output=MD_GOAL_QUANTITY;unit=a->unit; }
    } else if (q->operation==GOAL_MULTIPLY) {
        if (aq && bq) return "GOAL_OPERATION_TYPE_MISMATCH";
        if (aq || bq) { output=MD_GOAL_QUANTITY;unit=aq ? a->unit : b->unit; }
    } else if (q->operation==GOAL_DIVIDE) {
        if (!aq && bq) return "GOAL_OPERATION_TYPE_MISMATCH";
        if (aq && bq) {
            if (strcmp(a->unit,b->unit)) return "GOAL_OPERATION_TYPE_MISMATCH";
        } else if (aq) { output=MD_GOAL_QUANTITY;unit=a->unit; }
    }
    char operands[3200];
    int len=snprintf(operands,sizeof operands,"{\"values\":[%s,%s]}",a->data,b->data);
    MdJson values;
    if (len<=0 || (size_t)len>=sizeof operands || !md_json_parse(&values,operands,(size_t)len))
        return "ARITHMETIC_RESOURCE_LIMIT";
    MdMathResult answer;
    if (md_math_calculate(&values,md_json_get(&values,0,"values"),operations[q->operation],&answer)!=MD_OK)
        return "ARITHMETIC_RESOURCE_LIMIT";
    if (!answer.adopted) return answer.reason;
    q->value.kind=output;
    if (unit) memcpy(q->value.unit,unit,strlen(unit)+1u);
    memcpy(q->value.data,answer.value,strlen(answer.value)+1u);
    return NULL;
}

static MdStatus produce(Goal *g,GoalNode *q,int used[2],MdWriter *evidence,const char **reason)
{
    const MdGoalValue *a=&g->nodes[used[0]].value,*b=&g->nodes[used[1]].value;
    switch (q->operation) {
    case GOAL_ADD: case GOAL_SUBTRACT: case GOAL_MULTIPLY: case GOAL_DIVIDE:
        *reason=arithmetic(q,a,b);
        break;
    case GOAL_EQUAL:
        if (a->kind!=b->kind || !scalar_kind(a->kind) ||
            (a->kind==MD_GOAL_QUANTITY && strcmp(a->unit,b->unit))) *reason="GOAL_OPERATION_TYPE_MISMATCH";
        else boolean(&q->value,equal(a,b));
        break;
    case GOAL_JOIN:
        if (a->kind!=MD_GOAL_TEXT || b->kind!=MD_GOAL_TEXT) *reason="GOAL_OPERATION_TYPE_MISMATCH";
        else {
            size_t left=strlen(a->data),right=strlen(b->data);
            if (left+right>=sizeof q->value.data) *reason="SPECIALIZED_RESOURCE_LIMIT";
            else {
                memcpy(q->value.data,a->data,left);
                memcpy(q->value.data+left,b->data,right+1u);
                q->value.kind=MD_GOAL_TEXT;
            }
        }
        break;
    case GOAL_SELECT: q->value=*b; break;
    case GOAL_READ:
        if (b->kind!=MD_GOAL_TEXT) *reason="GOAL_OPERATION_TYPE_MISMATCH";
        else if (a->kind==MD_GOAL_JSON) {
            MdJson document;
            int selected;
            size_t bytes=strlen(a->data);
            if (!md_json_parse_document(&document,a->data,bytes,NULL)) *reason="GOAL_READ_TYPE_UNAVAILABLE";
            else if (md_json_pointer(&document,b->data,strlen(b->data),&selected)!=MD_POINTER_OK)
                *reason="GOAL_READ_UNAVAILABLE";
            else if (!md_goal_read_value(&document,selected,true,&q->value))
                *reason="GOAL_READ_TYPE_UNAVAILABLE";
            else {
                md_write(evidence,"{\"JSONポインター\":");
                md_quote_n(evidence,b->data,strlen(b->data));
                md_write(evidence,"}");
            }
        } else if (a->kind!=MD_GOAL_DOCUMENT && a->kind!=MD_GOAL_JUDGMENT)
            *reason="GOAL_OPERATION_TYPE_MISMATCH";
        else if (!g->reader) *reason="GOAL_READ_UNAVAILABLE";
        else return g->reader(g->context,a->kind,a->data,b->data,&q->value,evidence,reason);
    }
    return MD_OK;
}

static MdStatus advance(Goal *g,GoalNode *q,int used[2],const char **reason)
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
    md_quote_n(proof,g->nodes[used[0]].name,strlen(g->nodes[used[0]].name));
    md_write(proof,",");
    md_quote_n(proof,g->nodes[used[1]].name,strlen(g->nodes[used[1]].name));
    md_write(proof,"],\"値\":");write_value(proof,&q->value);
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
    if (q->value.kind) return MD_OK;
    if (q->rule<0) {
        *reason=q->input_invalid ? "GOAL_CONDITIONAL_INPUT_INVALID" : "GOAL_INPUT_MISSING";
        g->stopped=index;
        return MD_OK;
    }
    int used[2]={q->operands[0],q->operands[1]};
    MdStatus status=resolve(g,used[0],reason);
    if (status!=MD_OK || *reason) return status;
    if (q->operation==GOAL_SELECT) {
        const MdGoalValue *condition=&g->nodes[used[0]].value;
        if (condition->kind!=MD_GOAL_BOOLEAN) {
            *reason="GOAL_OPERATION_TYPE_MISMATCH";
            g->stopped=index;
            return MD_OK;
        }
        used[1]=q->operands[condition->data[0]=='1' ? 1 : 2];
    }
    status=resolve(g,used[1],reason);
    if (status!=MD_OK || *reason) return status;
    status=advance(g,q,used,reason);
    if (*reason) g->stopped=index;
    return status;
}

bool md_goal_revision_accepted(const char *reason)
{
    static const char *const valid[]={
        "GOAL_RESULT_VERIFIED","GOAL_INPUT_MISSING","GOAL_BUDGET_EXHAUSTED","GOAL_VALIDATION_FAILED",
        "ARITHMETIC_DIVISION_BY_ZERO","ARITHMETIC_RESOURCE_LIMIT",
        "GOAL_READ_UNAVAILABLE","GOAL_READ_TYPE_UNAVAILABLE","GOAL_OPERATION_TYPE_MISMATCH"
    };
    for (size_t i=0;i<sizeof valid/sizeof *valid;++i) if (reason && !strcmp(reason,valid[i])) return true;
    return false;
}

MdStatus md_goal_evaluate(const MdJson *program,int definition,const MdJson *current,int update,
                          const MdJson *previous,int previous_inputs,bool typed,
                          MdGoalRead reader,void *context,MdMathResult *result,MdGoalValueKind *kind)
{
    *result=(MdMathResult){.reason="GOAL_DEFINITION_INVALID"};
    *kind=MD_GOAL_MISSING;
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
    MdGoalValue expected;
    if (check>=0 && (!input_value(program,check,typed,&expected) || !expected.kind ||
                     !result_kind(expected.kind))) return MD_OK;
    Goal *g=calloc(1,sizeof *g);
    if (!g) return MD_ERROR;
    MdWriter proof={result->evidence,0,sizeof result->evidence,true};
    g->typed=typed;
    g->reader=reader;
    g->context=context;
    g->proof=&proof;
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
    if (state!=MD_OK) {free(g);return state;}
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
    if (!stop && check>=0 && !equal(answer,&expected)) stop="GOAL_VALIDATION_FAILED";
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
    if (!stop) {
        MdWriter value={result->value,0,sizeof result->value,true};
        write_value(&value,answer);
        if (!value.ok) stop="SPECIALIZED_RESOURCE_LIMIT";
        else {
            *kind=answer->kind;
            result->adopted=true;
        }
    }
    result->reason=stop ? stop : "GOAL_RESULT_VERIFIED";
    free(g);
    return MD_OK;
}

