/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_discourse_private.h"
typedef struct {size_t from,to;bool cause;} UdLink;
typedef struct {UdLink v[UD_MAX];size_t n;} UdLinks;
typedef struct {size_t node[UD_MAX],n;} UdPath;
typedef enum {UP_NONE,UP_TERMINAL,UP_COUNT,UP_INTERVAL,UP_FIRST,UP_POLAR,UP_DISTANCE} UdPathKind;
typedef struct {UdPathKind kind;NDSpan first,second;bool cause,reverse;size_t steps;} UdPathQuery;
/* An explicit event-to-event graph, not a bare text-position heuristic.
 * Direction is preserved even if the explanatory sentence is narrated late. */
static UdLinks links(const UdDoc*d){
 UdLinks g={0};
 for(size_t j=1;j<d->n;j++){
  const UdUnit*a=d->v+j-1,*b=d->v+j;
  if(!a->safe||!b->safe||a->paragraph!=b->paragraph)continue;
  UdLink edge={j-1,j,false};
  switch(b->marker){
   case UD_EFFECT:edge.cause=true;break;
   case UD_REASON:edge=(UdLink){j,j-1,true};break;
   case UD_BEFORE:edge=(UdLink){j,j-1,false};break;
   case UD_AFTER:case UD_LAST:break;
   default:continue;
  }
  g.v[g.n++]=edge;
 }
 return g;
}
static size_t adjacent(const UdLinks*g,size_t node,bool cause,bool reverse,size_t out[2]){
 size_t n=0;for(size_t j=0;j<g->n;j++){
  const UdLink*x=g->v+j;
  if(x->cause!=cause||(reverse?x->to:x->from)!=node)continue;
  if(n<2)out[n++]=reverse?x->from:x->to;
 }
 return n;
}
static bool path_add(UdPath*p,size_t node){
 if(p->n==UD_MAX)return false;
 for(size_t j=0;j<p->n;j++)if(p->node[j]==node)return false;
 p->node[p->n++]=node;return true;
}
static NDSpan reference_span(NDSpan s){
 s=ud_strip(s);
 if(ud_span(s)&&s.z-s.a>1&&*s.a=='"'&&s.z[-1]=='"'){s.a++;s.z--;}
 return ud_strip(s);
}
static bool split_anchor(const UdDoc*d,NDSpan s,const char*sep,NDSpan*a,NDSpan*b){
 size_t n=strlen(sep),hits=0;
 for(const char*p=s.a;p+n<s.z;p++)if(nd_eq((NDSpan){p,p+n},sep)){
  NDSpan x=reference_span((NDSpan){s.a,p}),y=reference_span((NDSpan){p+n,s.z});
  if(ud_unique(d,x)==UD_NO||ud_unique(d,y)==UD_NO)continue;
  *a=x;*b=y;hits++;
 }
 return hits==1;
}
static UdPathQuery path_query(const UdDoc*d,NDSpan s){
 s=ud_strip(s);NDSpan rest={0};UdPathQuery q={0};
 if(!ud_span(s))return q;
 /* Terminal closure, accumulated chain not a single link. */
 static const struct {const char*text;bool cause,reverse;} terminal[]={
  {"what ultimately happened as a result of",true,false},{"what ultimately happened because of",true,false},
  {"what was the final consequence of",true,false},{"what was the ultimate result of",true,false},
  {"what was the original cause of",true,true},{"what was the initial cause of",true,true},{"what was the root cause of",true,true},
  {"what was the original reason for",true,true},{"what ultimately happened after",false,false},
  {"what happened in the end after",false,false},{"what was the first event before",false,true}
 };
 for(size_t j=0;j<sizeof terminal/sizeof *terminal;j++)if(ud_lead(s,terminal[j].text,&rest)&&ud_span(rest)){
  q=(UdPathQuery){.kind=UP_TERMINAL,.first=reference_span(rest),.cause=terminal[j].cause,.reverse=terminal[j].reverse};return q;
 }
 static const struct {const char*text;UdPathKind kind;} interval[]={
  {"what happened between",UP_INTERVAL},{"what events happened between",UP_INTERVAL},{"what occurred between",UP_INTERVAL},
  {"how many events are described between",UP_COUNT},{"how many events happened between",UP_COUNT},
  {"which happened first",UP_FIRST},{"which occurred first",UP_FIRST},{"which happened last",UP_FIRST}
 };
 for(size_t j=0;j<sizeof interval/sizeof *interval;j++)if(ud_lead(s,interval[j].text,&rest)&&ud_span(rest)){
  if(split_anchor(d,rest," and ",&q.first,&q.second)||split_anchor(d,rest," or ",&q.first,&q.second)){
   q.kind=interval[j].kind;q.reverse=ud_exact(ud_str(interval[j].text),ud_str("which happened last"));return q;
  }
 }
 if(ud_lead(s,"did",&rest)&&ud_span(rest)){
  if(split_anchor(d,rest," happen before ",&q.first,&q.second)||split_anchor(d,rest," occur before ",&q.first,&q.second)){
   q.kind=UP_POLAR;return q;
  }
  if(split_anchor(d,rest," happen after ",&q.first,&q.second)||split_anchor(d,rest," occur after ",&q.first,&q.second)){
   q.kind=UP_POLAR;q.reverse=true;return q;
  }
 }
 /* A bounded ordinal step request. Step count is preserved separately from
  * temporal direction and the source event anchor. */
 if(ud_lead(s,"what happened",&rest)&&ud_span(rest)){
  NDWord w[ND_WORD_LIMIT];size_t n=nd_words(rest,w,ND_WORD_LIMIT);
  if(n>=4&&ND_IS(w[1].key,"step","steps")&&ND_IS(w[2].key,"after","before")){
   static const char*const names[]={"","one","two","three","four","five","six","seven","eight","nine","ten"};
   size_t count=0;
   for(size_t j=1;j<sizeof names/sizeof *names;j++)if(nd_eq(w[0].s,names[j]))count=j;
   if(!count){
    char*end=NULL;unsigned long x=strtoul(w[0].key,&end,10);
    if(end&&!*end&&x>0&&x<=32)count=(size_t)x;
   }
   if(count){q.kind=UP_DISTANCE;q.steps=count;q.reverse=!strcmp(w[2].key,"before");q.first=reference_span((NDSpan){w[3].s.a,rest.z});return q;}
  }
 }
 return q;
}
static size_t operand(const UdDoc*d,NDSpan s){
 if(ud_exact(s,ud_str("that"))||ud_exact(s,ud_str("this"))||ud_exact(s,ud_str("that event")))return ud_history_anchor(d);
 return ud_unique(d,s);
}
static bool emit_path(const UdDoc*d,const UdPath*p,const char*value,const char*kind,bool polar,UdResult*r){
 if(p->n<2||!value||!*value)return true;
 ChatBuf proof={0};bool included[UD_MAX]={0};
 for(size_t j=0;j<p->n;j++)included[p->node[j]]=true;
 bool ok=true;for(size_t j=0;j<d->n&&ok;j++)if(included[j])ok=ud_join(&proof,d->v[j].raw);
 if(ok)ok=ud_offer(r,d,value,proof.s,kind,polar);
 free(proof.s);return ok;
}
static bool terminal_walk(const UdDoc*d,const UdLinks*g,const UdPathQuery*q,UdPath*p,UdResult*r){
 size_t out[2],n=adjacent(g,p->node[p->n-1],q->cause,q->reverse,out);
 if(r->conflict)return true;
 if(n>1&&q->kind==UP_TERMINAL){r->conflict=true;return true;}
 if((q->kind==UP_DISTANCE&&p->n==q->steps+1)||(q->kind==UP_TERMINAL&&!n&&p->n>=3)){
  char*v=nd_slice(d->v[p->node[p->n-1]].content);if(!v)return false;
  bool ok=emit_path(d,p,v,q->cause?"因果連鎖の端点":"順序連鎖の端点",false,r);free(v);return ok;
 }
 if(p->n>=UD_MAX)return true;
 for(size_t j=0;j<n;j++){
  if(!path_add(p,out[j]))continue;
  bool ok=terminal_walk(d,g,q,p,r);p->n--;if(!ok)return false;
 }
 return true;
}
static bool find_path(const UdLinks*g,size_t start,size_t goal,bool reverse,UdPath*p){
 if(start==goal)return true;
 size_t out[2],n=adjacent(g,start,false,reverse,out);
 for(size_t j=0;j<n;j++){
  if(!path_add(p,out[j]))continue;
  if(find_path(g,out[j],goal,reverse,p))return true;
  p->n--;
 }
 return false;
}
bool ud_paths(const UdDoc*d,const char*question,UdResult*r){
 UdPathQuery q=path_query(d,ud_str(question));if(!q.kind)return true;
 size_t a=operand(d,q.first);if(a==UD_NO||!d->v[a].safe)return true;
 UdLinks g=links(d);UdPath p={.node={a},.n=1};
 if(q.kind==UP_TERMINAL||q.kind==UP_DISTANCE)return terminal_walk(d,&g,&q,&p,r);
 size_t b=operand(d,q.second);if(b==UD_NO||a==b||!d->v[b].safe)return true;
 bool forward=find_path(&g,a,b,false,&p);
 if(!forward){p=(UdPath){.node={b},.n=1};if(!find_path(&g,b,a,false,&p))return true;}
 if(p.n<2)return true;
 if(q.kind==UP_POLAR)return emit_path(d,&p,forward!=q.reverse?"一致":"矛盾","明示順序の比較",true,r);
 if(q.kind==UP_FIRST){
  size_t v=q.reverse?p.node[p.n-1]:p.node[0];char*x=nd_slice(d->v[v].content);
  if(!x)return false;
  bool ok=emit_path(d,&p,x,"明示順序の端点比較",false,r);free(x);return ok;
 }
 if(q.kind==UP_COUNT){
  char x[32];snprintf(x,sizeof x,"%zu",p.n-2);return emit_path(d,&p,x,"明示順序の中間事象数",false,r);
 }
 if(p.n<=2)return true; /* empty interval is not an event answer */
 ChatBuf value={0};bool ok=true;
 for(size_t j=1;j+1<p.n&&ok;j++)ok=(!value.n||cb_add(&value,"; "))&&cb_addn(&value,d->v[p.node[j]].content.a,(size_t)(d->v[p.node[j]].content.z-d->v[p.node[j]].content.a));
 if(ok)ok=emit_path(d,&p,value.s,"明示順序の区間",false,r);
 free(value.s);return ok;
}
