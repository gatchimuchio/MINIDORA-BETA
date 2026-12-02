#include "goal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { GOAL_LIMIT = 16, NODE_LIMIT = 3*GOAL_LIMIT+1 };
typedef struct {
    const char *name;
    int rule, left, right;
    MdMathOperation operation;
    bool visiting, required;
    char value[1536];
} Quantity;

typedef struct {
    Quantity nodes[NODE_LIMIT];
    int order[GOAL_LIMIT];
    size_t count, steps;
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

static bool name_ok(const char *s,size_t bytes)
{
    if (!s || !bytes || bytes>64) return false;
    for (size_t i=0;i<bytes;++i) if ((unsigned char)s[i]<32 || s[i]==127) return false;
    return true;
}

static const char *name(const MdJson *j,int n)
{
    return type(j,n,MD_JSON_STRING) && name_ok(j->nodes[n].text,j->nodes[n].text_len)
         ? j->nodes[n].text : NULL;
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
    g->nodes[i]=(Quantity){.name=label,.rule=-1,.left=-1,.right=-1};
    return i;
}

/* Discover only producers reachable from the requested quantity. A shared
   intermediate appears once in dependency order, regardless of declaration order. */
static const char *require(Goal *g,const MdJson *j,int rules,int node)
{
    static const char *const kinds[]={"加算","減算","乗算","除算"};
    if (node<0) return "GOAL_DEFINITION_INVALID";
    Quantity *q=&g->nodes[node];
    if (q->required) return NULL;
    if (q->visiting) return "GOAL_DEPENDENCY_CYCLE";
    q->visiting=true;
    q->rule=md_json_get(j,rules,q->name);
    if (q->rule>=0) {
        if (!type(j,q->rule,MD_JSON_ARRAY) || members(j,q->rule)!=3) return "GOAL_DEFINITION_INVALID";
        int a=j->nodes[q->rule].child,b=j->nodes[a].next,c=j->nodes[b].next;
        const char *op=name(j,a);
        size_t k=0;
        while (k<4 && (!op || strcmp(op,kinds[k]))) ++k;
        if (k==4) return "GOAL_OPERATION_UNAVAILABLE";
        q->operation=(MdMathOperation)k;
        q->left=slot(g,name(j,b));
        q->right=slot(g,name(j,c));
        const char *stop=require(g,j,rules,q->left);
        if (!stop) stop=require(g,j,rules,q->right);
        if (stop) return stop;
        if (g->steps>=GOAL_LIMIT) return "GOAL_DEFINITION_INVALID";
        g->order[g->steps++]=node;
    }
    q->required=true;
    q->visiting=false;
    return NULL;
}

static bool number(const MdJson *j,int n,char *out,size_t cap)
{
    if (n<0 || type(j,n,MD_JSON_NULL)) { out[0]=0; return true; }
    return (type(j,n,MD_JSON_NUMBER) || type(j,n,MD_JSON_STRING)) &&
           md_math_canonicalize_text(j->nodes[n].text,j->nodes[n].text_len,out,cap);
}

static const char *bind_inputs(Goal *g,const MdJson *j,int inputs,const MdJson *prior,int old)
{
    bool changed=false;
    for (size_t i=0;i<g->count;++i) {
        Quantity *q=&g->nodes[i];
        int n=md_json_get(j,inputs,q->name);
        if (q->rule>=0) {
            if (n>=0) return "GOAL_DEFINITION_INVALID";
            continue;
        }
        if (!number(j,n,q->value,sizeof q->value)) return "GOAL_INPUT_INVALID";
        if (prior) {
            char earlier[1536];
            if (!number(prior,md_json_get(prior,old,q->name),earlier,sizeof earlier))
                return "GOAL_INPUT_INVALID";
            changed|=strcmp(q->value,earlier)!=0;
        }
    }
    return prior && !changed ? "GOAL_INPUT_UNCHANGED" : NULL;
}

static const char *compute(Goal *g,Quantity *q)
{
    char operands[3200];
    int len=snprintf(operands,sizeof operands,"{\"values\":[%s,%s]}",g->nodes[q->left].value,g->nodes[q->right].value);
    MdJson values;
    if (len<=0 || (size_t)len>=sizeof operands || !md_json_parse(&values,operands,(size_t)len))
        return "ARITHMETIC_RESOURCE_LIMIT";
    MdMathResult answer;
    if (md_math_calculate(&values,md_json_get(&values,0,"values"),q->operation,&answer)!=MD_OK)
        return "ARITHMETIC_RESOURCE_LIMIT";
    if (!answer.adopted) return answer.reason;
    memcpy(q->value,answer.value,strlen(answer.value)+1);
    return NULL;
}

bool md_goal_revision_accepted(const char *reason)
{
    static const char *const valid[]={"GOAL_RESULT_VERIFIED","GOAL_INPUT_MISSING","GOAL_BUDGET_EXHAUSTED",
        "GOAL_VALIDATION_FAILED","ARITHMETIC_DIVISION_BY_ZERO","ARITHMETIC_RESOURCE_LIMIT"};
    for (size_t i=0;i<sizeof valid/sizeof *valid;++i) if (reason && !strcmp(reason,valid[i])) return true;
    return false;
}

MdStatus md_goal_evaluate(const MdJson *program,int definition,const MdJson *current,int update,
                          const MdJson *previous,int previous_inputs,MdMathResult *result)
{
    *result=(MdMathResult){.reason="GOAL_DEFINITION_INVALID"};
    if (!type(program,definition,MD_JSON_OBJECT) || !type(current,update,MD_JSON_OBJECT)) return MD_OK;
    int check=md_json_get(program,definition,"検算"),limit=md_json_get(program,definition,"最大作用数");
    if (members(program,definition)!=6u+(size_t)(check>=0)+(size_t)(limit>=0) ||
        (previous && members(current,update)!=2)) return MD_OK;
    int rules=md_json_get(program,definition,"作用"),inputs=md_json_get(current,update,"入力");
    unsigned soft,extra,version,maximum=GOAL_LIMIT;
    const char *target=name(program,md_json_get(program,definition,"目的"));
    if (!target || !type(program,rules,MD_JSON_OBJECT) || members(program,rules)>GOAL_LIMIT ||
        !type(current,inputs,MD_JSON_OBJECT) || members(current,inputs)>NODE_LIMIT ||
        !natural(program,md_json_get(program,definition,"初期予算"),GOAL_LIMIT,&soft) ||
        !natural(program,md_json_get(program,definition,"予算増分"),GOAL_LIMIT,&extra) ||
        (limit>=0 && !natural(program,limit,GOAL_LIMIT,&maximum)) ||
        !natural(current,md_json_get(current,update,"入力版"),1000000000u,&version) || !version) return MD_OK;
    int old=previous ? md_json_get(previous,previous_inputs,"入力") : -1;
    if (previous) {
        unsigned prior_version;
        if (!type(previous,old,MD_JSON_OBJECT) ||
            !natural(previous,md_json_get(previous,previous_inputs,"入力版"),1000000000u,&prior_version) ||
            version<=prior_version) {result->reason="GOAL_VERSION_STALE";return MD_OK;}
    }
    char expected[1536];
    if (check>=0 && (!number(program,check,expected,sizeof expected) || !expected[0])) return MD_OK;
    Goal *g=calloc(1,sizeof *g);
    if (!g) return MD_ERROR;
    int root=slot(g,target);
    const char *stop=require(g,program,rules,root);
    if (!stop) stop=bind_inputs(g,current,inputs,previous,old);
    unsigned completed=0,available=soft<maximum ? soft : maximum,extensions=0;
    MdWriter proof={result->evidence,0,sizeof result->evidence,true};
    char tag[128];
    snprintf(tag,sizeof tag,"[{\"入力版\":%u,\"初期予算\":%u,\"予算増分\":%u,\"最大作用数\":%u,\"達成した中間状態\":[",version,soft,extra,maximum);
    md_write(&proof,tag);
    for (size_t i=0;!stop && i<g->steps;++i) {
        Quantity *q=&g->nodes[g->order[i]];
        if (!g->nodes[q->left].value[0] || !g->nodes[q->right].value[0]) { stop="GOAL_INPUT_MISSING";break; }
        /* Only computed goal ancestors advance this counter. A budget increment
           cannot create a second chance for a failed or unrelated operation. */
        if (completed==available && completed && extra && available<maximum) {
            unsigned room=maximum-available;
            available+=extra<room ? extra : room;
            ++extensions;
        }
        if (completed>=available) { stop="GOAL_BUDGET_EXHAUSTED"; break; }
        stop=compute(g,q);
        if (stop) break;
        if (completed++) md_write(&proof,",");
        md_write(&proof,"{\"成果名\":"); md_quote_n(&proof,q->name,strlen(q->name));
        md_write(&proof,",\"読取\":[");
        md_quote_n(&proof,g->nodes[q->left].name,strlen(g->nodes[q->left].name));md_write(&proof,",");
        md_quote_n(&proof,g->nodes[q->right].name,strlen(g->nodes[q->right].name));
        md_write(&proof,"],\"値\":");md_write(&proof,q->value);md_write(&proof,"}");
    }
    snprintf(tag,sizeof tag,"],\"予算拡張数\":%u,\"不足入力\":[",extensions);
    md_write(&proof,tag);
    bool separator=false;
    for (size_t i=0;i<g->count;++i) {
        const Quantity *q=&g->nodes[i];
        if (!q->required || q->rule>=0 || q->value[0]) continue;
        if (separator) md_write(&proof,",");
        md_quote_n(&proof,q->name,strlen(q->name));
        separator=true;
    }
    md_write(&proof,"]}]");
    const char *answer=g->nodes[root].value;
    if (!stop && !answer[0]) stop="GOAL_INPUT_MISSING";
    if (!stop && check>=0 && strcmp(answer,expected)) stop="GOAL_VALIDATION_FAILED";
    if (!proof.ok || proof.len>2800) {
        result->evidence[0]=0;
        stop="SPECIALIZED_RESOURCE_LIMIT";
    }
    if (!stop) {
        memcpy(result->value,answer,strlen(answer)+1);
        result->adopted=true;
    }
    result->reason=stop ? stop : "GOAL_RESULT_VERIFIED";
    free(g);
    return MD_OK;
}
