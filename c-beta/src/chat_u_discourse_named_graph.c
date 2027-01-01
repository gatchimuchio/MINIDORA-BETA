/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_discourse_private.h"
#define NG_CAP 256u
#define NG_DEPTH 16u
#define NG_BUDGET 8192u
/* Language-specific surfaces map to typed, directed source relations.
 * A stated chain is not a new direct causal or temporal assertion. */
typedef enum{NG_NONE,NG_CAUSE,NG_ORDER,NG_CONTAIN,NG_REQUIRE} NgKind;
typedef enum{NG_CHAIN,NG_REACH,NG_DIRECT,NG_INVERSE} NgOp;
typedef struct{const char*surface;NgKind kind;bool reverse;} NgSurface;
typedef struct{NDSpan from,to;size_t unit,paragraph;NgKind kind;} NgEdge;
typedef struct{NgEdge edge[NG_CAP];size_t n;bool limited;} NgGraph;
typedef struct{NgKind kind;NgOp op;NDSpan operands;const char*split;} NgQuery;
typedef struct{NDSpan node[NG_DEPTH+1];size_t edge[NG_DEPTH],n;} NgPath;
static const NgSurface surfaces[]={
 {" was caused by ",NG_CAUSE,true},{" is caused by ",NG_CAUSE,true},{" resulted from ",NG_CAUSE,true},
 {" caused ",NG_CAUSE,false},{" resulted in ",NG_CAUSE,false},{" led to ",NG_CAUSE,false},
 {" a causé ",NG_CAUSE,false},{" résulte de ",NG_CAUSE,true},{" causó ",NG_CAUSE,false},
 {" fue causado por ",NG_CAUSE,true},{" fue causada por ",NG_CAUSE,true},
 {" verursachte ",NG_CAUSE,false},{" wurde verursacht durch ",NG_CAUSE,true},
 {" occurred before ",NG_ORDER,false},{" occurred after ",NG_ORDER,true},
 {" happened before ",NG_ORDER,false},{" happened after ",NG_ORDER,true},
 {" preceded ",NG_ORDER,false},{" was preceded by ",NG_ORDER,true},
 {" précède ",NG_ORDER,false},{" a précédé ",NG_ORDER,false},{" precedió a ",NG_ORDER,false},
 {" ocurrió antes de ",NG_ORDER,false},{" ocurrió después de ",NG_ORDER,true},
 {" geschah vor ",NG_ORDER,false},{" geschah nach ",NG_ORDER,true},
 {" is located within ",NG_CONTAIN,false},{" is contained in ",NG_CONTAIN,false},
 {" is inside ",NG_CONTAIN,false},{" contains ",NG_CONTAIN,true},
 {" est situé dans ",NG_CONTAIN,false},{" est située dans ",NG_CONTAIN,false},
 {" está dentro de ",NG_CONTAIN,false},{" contiene ",NG_CONTAIN,true},
 {" befindet sich in ",NG_CONTAIN,false},{" enthält ",NG_CONTAIN,true},
 {" requires ",NG_REQUIRE,false},{" depends on ",NG_REQUIRE,false},
 {" is required by ",NG_REQUIRE,true},{" is a prerequisite for ",NG_REQUIRE,true},
 {" nécessite ",NG_REQUIRE,false},{" dépend de ",NG_REQUIRE,false},
 {" requiere ",NG_REQUIRE,false},{" depende de ",NG_REQUIRE,false},
 {" benötigt ",NG_REQUIRE,false},{" hängt ab von ",NG_REQUIRE,false}
};
/* Explicit whole coordinate labels only. Negation, conjunction, modal
 * clauses and unresolved pronouns are not nominal graph endpoints. */
static bool label(NDSpan s){
 if(!ud_span(s)||s.z-s.a>192||!ud_safe(s))return false;
 NDWord w[32];size_t n=nd_words(s,w,32);
 if(!n||n>16||w[0].s.a!=s.a||w[n-1].s.z!=s.z)return false;
 for(size_t j=0;j<n;j++){
  if(n==1&&ND_IS(w[j].key,"a","an","the"))return false;
  if(ND_IS(w[j].key,"he","she","it","they","we","you","i","this","that","these","those",
   "not","no","never","neither","nor","and","or","only","unless","except","but",
   "is","are","was","were","be","been","has","have","had","will","can","must","should",
   "caused","requires","depends","preceded","contains","occurred","happened","resulted",
   "led","by","then","because","before","after","if","said","says","claimed",
   "ne","pas","nicht","kein","keine","ningún","ninguna","sin","aucun","aucune"))return false;
  if(j)for(const char*p=w[j-1].s.z;p<w[j].s.a;p++)if(!isspace((unsigned char)*p))return false;
 }
 return true;
}
static bool parse(const UdUnit*u,size_t unit,NgEdge*out){
 if(!u->safe)return false;
 NDSpan s=u->content;bool found=false;
 for(size_t j=0;j<sizeof surfaces/sizeof *surfaces;j++){
  const NgSurface*m=surfaces+j;size_t n=strlen(m->surface);
  for(const char*p=s.a;s.z-p>(ptrdiff_t)n;p++){
   if(!nd_eq((NDSpan){p,p+n},m->surface))continue;
   NDSpan a=nd_trim((NDSpan){s.a,p}),b=nd_trim((NDSpan){p+n,s.z});
   if(!label(a)||!label(b)||ud_exact(a,b))continue;
   NgEdge e={m->reverse?b:a,m->reverse?a:b,unit,u->paragraph,m->kind};
   if(found){
    if(e.kind!=out->kind||!ud_exact(e.from,out->from)||!ud_exact(e.to,out->to))return false;
   }else{*out=e;found=true;}
  }
 }
 return found;
}
static NgGraph observe(const UdDoc*d,NgKind kind){
 NgGraph g={0};
 for(size_t j=0;j<d->n;j++){
  NgEdge e={0};if(!parse(d->v+j,j,&e)||e.kind!=kind)continue;
  bool repeat=false;
  for(size_t k=0;k<g.n;k++)if(g.edge[k].paragraph==e.paragraph&&ud_exact(g.edge[k].from,e.from)&&ud_exact(g.edge[k].to,e.to)){repeat=true;break;}
  if(repeat)continue;
  if(g.n==NG_CAP){g.limited=true;break;}
  g.edge[g.n++]=e;
 }
 return g;
}
typedef struct{const char*text;NgKind kind;NgOp op;const char*split;} NgRequest;
static const NgRequest requests[]={
 {"what is the stated causal chain from",NG_CAUSE,NG_CHAIN," to "},
 {"list the stated causal chain from",NG_CAUSE,NG_CHAIN," to "},
 {"is there a stated causal chain from",NG_CAUSE,NG_REACH," to "},
 {"what is the stated temporal chain from",NG_ORDER,NG_CHAIN," to "},
 {"is there a stated temporal chain from",NG_ORDER,NG_REACH," to "},
 {"what is the stated containment chain from",NG_CONTAIN,NG_CHAIN," to "},
 {"is there a stated containment chain from",NG_CONTAIN,NG_REACH," to "},
 {"what is the stated prerequisite chain from",NG_REQUIRE,NG_CHAIN," to "},
 {"is there a stated prerequisite chain from",NG_REQUIRE,NG_REACH," to "},
 {"what is the stated direct cause of",NG_CAUSE,NG_INVERSE,NULL},
 {"what is the stated direct consequence of",NG_CAUSE,NG_DIRECT,NULL},
 {"what is the stated direct successor of",NG_ORDER,NG_DIRECT,NULL},
 {"what is the stated direct predecessor of",NG_ORDER,NG_INVERSE,NULL},
 {"what is the stated direct container of",NG_CONTAIN,NG_DIRECT,NULL},
 {"what is the stated direct content of",NG_CONTAIN,NG_INVERSE,NULL},
 {"what is the stated direct prerequisite of",NG_REQUIRE,NG_DIRECT,NULL},
 {"what is the stated direct dependent of",NG_REQUIRE,NG_INVERSE,NULL},
 {"quelle est la chaîne causale de",NG_CAUSE,NG_CHAIN," à "},
 {"quelle est la chaîne temporelle de",NG_ORDER,NG_CHAIN," à "},
 {"cuál es la cadena causal de",NG_CAUSE,NG_CHAIN," a "},
 {"¿cuál es la cadena causal de",NG_CAUSE,NG_CHAIN," a "},
 {"welche kausalkette führt von",NG_CAUSE,NG_CHAIN," zu "}
};
static NgQuery query(const char*q){
 NgQuery x={0};NDSpan s=ud_str(q),rest={0};
 for(size_t j=0;j<sizeof requests/sizeof *requests;j++){
  const NgRequest*p=requests+j;
  if(ud_lead(s,p->text,&rest)&&ud_span(rest)){x=(NgQuery){p->kind,p->op,rest,p->split};break;}
 }
 return x;
}
static bool has(const NgGraph*g,NDSpan s){
 for(size_t j=0;j<g->n;j++)if(ud_exact(g->edge[j].from,s)||ud_exact(g->edge[j].to,s))return true;
 return false;
}
static bool operands(const NgGraph*g,const NgQuery*q,NDSpan*a,NDSpan*b){
 if(!q->split){*a=ud_strip(q->operands);return has(g,*a);}
 NDSpan s=q->operands;size_t n=strlen(q->split),hits=0;
 for(const char*p=s.a;s.z-p>(ptrdiff_t)n;p++){
  if(!nd_eq((NDSpan){p,p+n},q->split))continue;
  NDSpan x=ud_strip((NDSpan){s.a,p}),y=ud_strip((NDSpan){p+n,s.z});
  if(!has(g,x)||!has(g,y)||ud_exact(x,y))continue;
  *a=x;*b=y;hits++;
 }
 return hits==1;
}
static bool emit(const UdDoc*d,const NgGraph*g,const NgPath*p,NgOp op,UdResult*r){
 if(!p->n)return true;
 ChatBuf value={0},proof={0};bool used[UD_MAX]={0},ok=true;
 for(size_t j=0;j<p->n;j++)used[g->edge[p->edge[j]].unit]=true;
 for(size_t j=0;j<d->n&&ok;j++)if(used[j])ok=ud_join(&proof,d->v[j].raw);
 if(ok&&op==NG_REACH)ok=cb_add(&value,"一致");
 else if(ok&&(op==NG_DIRECT||op==NG_INVERSE))ok=cb_addn(&value,p->node[p->n].a,(size_t)(p->node[p->n].z-p->node[p->n].a));
 else if(ok)for(size_t j=0;j<=p->n&&ok;j++){
  NDSpan s=p->node[j];ok=(!j||cb_add(&value," -> "))&&cb_addn(&value,s.a,(size_t)(s.z-s.a));
 }
 if(ok)ok=ud_offer(r,d,value.s,proof.s,"明示関係グラフの原文根拠",op==NG_REACH);
 free(value.s);free(proof.s);return ok;
}
static bool seen(const NgPath*p,NDSpan s){
 for(size_t j=0;j<=p->n;j++)if(ud_exact(p->node[j],s))return true;
 return false;
}
static bool walk(const UdDoc*d,const NgGraph*g,const NgQuery*q,NDSpan goal,size_t paragraph,
                 NgPath*p,size_t*budget,bool*incomplete,UdResult*r){
 if(r->conflict||(q->op==NG_REACH&&r->value))return true;
 if(p->n&&ud_exact(p->node[p->n],goal))return emit(d,g,p,q->op,r);
 NDSpan here=p->node[p->n];
 for(size_t j=0;j<g->n&&!r->conflict;j++){
  const NgEdge*e=g->edge+j;
  if(e->paragraph!=paragraph||!ud_exact(e->from,here)||seen(p,e->to))continue;
  if(!*budget||p->n==NG_DEPTH){*incomplete=true;return true;}
  --*budget;p->edge[p->n]=j;p->node[++p->n]=e->to;
  bool ok=walk(d,g,q,goal,paragraph,p,budget,incomplete,r);p->n--;
  if(!ok)return false;
  if(q->op==NG_REACH&&r->value)break;
 }
 return true;
}
bool ud_named_graph(const UdDoc*d,const char*question,UdResult*r,bool*owned){
 NgQuery q=query(question);*owned=q.kind!=NG_NONE;if(!*owned)return true;
 NgGraph g=observe(d,q.kind);NDSpan a={0},b={0};
 if(g.limited||!operands(&g,&q,&a,&b))return true;
 if(q.op==NG_DIRECT||q.op==NG_INVERSE){
  for(size_t j=0;j<g.n&&!r->conflict;j++){
   const NgEdge*e=g.edge+j;bool inverse=q.op==NG_INVERSE;
   NDSpan from=inverse?e->to:e->from,to=inverse?e->from:e->to;
   if(!ud_exact(a,from))continue;
   NgPath p={.node={from,to},.edge={j},.n=1};
   if(!emit(d,&g,&p,q.op,r))return false;
  }
  return true;
 }
 bool incomplete=false;size_t budget=NG_BUDGET;
 /* Scope is paragraph-local. Same spelling in a different paragraph is
  * not enough to compose its relation into the current proof. */
 for(size_t j=0;j<g.n&&!r->conflict;j++){
  if(!ud_exact(g.edge[j].from,a))continue;
  bool repeat=false;
  for(size_t k=0;k<j;k++)if(g.edge[k].paragraph==g.edge[j].paragraph&&ud_exact(g.edge[k].from,a)){repeat=true;break;}
  if(repeat)continue;
  NgPath p={.node={g.edge[j].from},.n=0};
  if(!walk(d,&g,&q,b,g.edge[j].paragraph,&p,&budget,&incomplete,r))return false;
  if(q.op==NG_REACH&&r->value)break;
 }
 if(incomplete&&q.op!=NG_REACH&&!r->conflict){
  free(r->value);free(r->proof);r->value=r->proof=NULL;r->polar=false;
 }
 return true;
}
bool reading_u_named_graph_status(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,
 Evidence*e,bool*polar,bool*owned,bool*conflict){
 if(!k||!b||!q||!e||e->n||!polar||!owned||!conflict)return false;
 *polar=*owned=*conflict=false;
 if(strlen(q)>CHAT_QUERY_MAX||!chat_utf8(q)||query(q).kind==NG_NONE)return true;
 *owned=true;if(i&&i->hard_limited)return true;
 UdDoc doc={0};UdResult r={0};bool ok=ud_build(&doc,k,b,i);
 if(ok)ok=ud_named_graph(&doc,q,&r,owned);
 if(ok){
  *conflict=r.conflict;
  if(r.value&&!r.conflict){
   ok=evidence_add(e,r.value,"提示資料（明示関係グラフ）",r.proof,"universal-named-graph-v1");
   if(ok)*polar=r.polar;
  }
 }
 free(r.value);free(r.proof);ud_free(&doc);return ok;
}
