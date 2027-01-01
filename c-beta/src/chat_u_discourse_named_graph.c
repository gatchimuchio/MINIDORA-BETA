/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_discourse_private.h"
#define NG_CAP 256u
#define NG_DEPTH 16u
#define NG_BUDGET 8192u
/* Language-specific surfaces map to typed, directed source relations.
 * A stated chain is not a new direct causal or temporal assertion. */
typedef enum{NG_NONE,NG_CAUSE,NG_ORDER,NG_CONTAIN,NG_REQUIRE,NG_GREATER,NG_LONGER,NG_OLDER} NgKind;
typedef enum{NG_CHAIN,NG_REACH,NG_DIRECT,NG_INVERSE,NG_EDGE_TEST,NG_LIST,NG_INVERSE_LIST,NG_CHOICE_HIGH,NG_CHOICE_LOW,NG_CLOSURE,NG_CLOSURE_INVERSE,NG_CLOSURE_COUNT,NG_CLOSURE_INVERSE_COUNT,NG_DISTANCE,NG_COMMON,NG_COMMON_COUNT,NG_COMMON_INVERSE,NG_COMMON_INVERSE_COUNT} NgOp;
typedef struct{const char*surface;NgKind kind;bool reverse;} NgSurface;
typedef struct{NDSpan from,to;size_t unit,paragraph;NgKind kind;bool contested;} NgEdge;
typedef struct{NgEdge edge[NG_CAP];size_t n;bool limited;} NgGraph;
typedef struct{NgKind kind;NgOp op;NDSpan operands;const char*split;bool ordinary,reverse;} NgQuery;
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
 {" benötigt ",NG_REQUIRE,false},{" hängt ab von ",NG_REQUIRE,false},
 {" is greater than ",NG_GREATER,false},{" is less than ",NG_GREATER,true},
 {" is longer than ",NG_LONGER,false},{" is shorter than ",NG_LONGER,true},
 {" is older than ",NG_OLDER,false},{" is younger than ",NG_OLDER,true},
 {" est supérieur à ",NG_GREATER,false},{" est inférieur à ",NG_GREATER,true},
 {" es mayor que ",NG_GREATER,false},{" es menor que ",NG_GREATER,true},
 {" ist größer als ",NG_GREATER,false},{" ist kleiner als ",NG_GREATER,true}
};
/* Negative relations are separately observed. No negative edge is ever
 * inserted into the positive reachability graph. */
static const NgSurface denied_surfaces[]={
 {" did not cause ",NG_CAUSE,false},{" does not cause ",NG_CAUSE,false},
 {" did not result from ",NG_CAUSE,true},{" was not caused by ",NG_CAUSE,true},
 {" did not result in ",NG_CAUSE,false},{" did not lead to ",NG_CAUSE,false},
 {" did not occur before ",NG_ORDER,false},{" did not occur after ",NG_ORDER,true},
 {" did not happen before ",NG_ORDER,false},{" did not happen after ",NG_ORDER,true},
 {" did not precede ",NG_ORDER,false},{" was not preceded by ",NG_ORDER,true},
 {" is not inside ",NG_CONTAIN,false},{" is not contained in ",NG_CONTAIN,false},
 {" is not located within ",NG_CONTAIN,false},{" does not contain ",NG_CONTAIN,true},
 {" does not require ",NG_REQUIRE,false},{" does not depend on ",NG_REQUIRE,false},
 {" is not required by ",NG_REQUIRE,true},{" is not a prerequisite for ",NG_REQUIRE,true},
 {" is not greater than ",NG_GREATER,false},{" is not less than ",NG_GREATER,true},
 {" is not longer than ",NG_LONGER,false},{" is not shorter than ",NG_LONGER,true},
 {" is not older than ",NG_OLDER,false},{" is not younger than ",NG_OLDER,true}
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
   "both","each","either","another","former","latter","same","other","such","aforementioned",
   "eux","elles","ceux","celles","ambos","ambas","estos","estas","aquellos","aquellas","beide","beiden",
   "is","are","was","were","be","been","has","have","had","will","can","must","should",
   "caused","requires","depends","preceded","contains","occurred","happened","resulted",
   "led","by","then","because","before","after","if","said","says","claimed",
   "ne","pas","nicht","kein","keine","ningún","ninguna","sin","aucun","aucune"))return false;
  if(j)for(const char*p=w[j-1].s.z;p<w[j].s.a;p++)if(!isspace((unsigned char)*p))return false;
 }
 return true;
}
static bool parse_surface(const UdUnit*u,size_t unit,NgEdge*out,const NgSurface*table,size_t count){
 if(!u->safe)return false;
 NDSpan s=u->content;bool found=false;
 for(size_t j=0;j<count;j++){
  const NgSurface*m=table+j;size_t n=strlen(m->surface);
  for(const char*p=s.a;s.z-p>(ptrdiff_t)n;p++){
   if(!nd_eq((NDSpan){p,p+n},m->surface))continue;
   NDSpan a=nd_trim((NDSpan){s.a,p}),b=nd_trim((NDSpan){p+n,s.z});
   if(!label(a)||!label(b)||ud_exact(a,b))continue;
   NgEdge e={m->reverse?b:a,m->reverse?a:b,unit,u->paragraph,m->kind,false};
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
  NgEdge e={0};if(!parse_surface(d->v+j,j,&e,surfaces,sizeof surfaces/sizeof *surfaces)||e.kind!=kind)continue;
  bool repeat=false;
  for(size_t k=0;k<g.n;k++)if(g.edge[k].paragraph==e.paragraph&&ud_exact(g.edge[k].from,e.from)&&ud_exact(g.edge[k].to,e.to)){repeat=true;break;}
  if(repeat)continue;
  if(g.n==NG_CAP){g.limited=true;break;}
  g.edge[g.n++]=e;
 }
 /* Compare full directed coordinates in the same source world only.
  * A standalone denial is not evidence of a positive relation. */
 if(!g.limited)for(size_t j=0;j<d->n;j++){
  NgEdge n={0};
  if(!parse_surface(d->v+j,j,&n,denied_surfaces,sizeof denied_surfaces/sizeof *denied_surfaces)||n.kind!=kind)continue;
  for(size_t k=0;k<g.n;k++){
   NgEdge*e=g.edge+k;
   if(e->paragraph==n.paragraph&&ud_exact(e->from,n.from)&&ud_exact(e->to,n.to))e->contested=true;
  }
 }
 return g;
}
typedef struct{const char*text;NgKind kind;NgOp op;const char*split;} NgRequest;
static const NgRequest requests[]={
 {"list the common reachable nodes in the stated causal graph of",NG_CAUSE,NG_COMMON," and "},
 {"how many common reachable nodes are in the stated causal graph of",NG_CAUSE,NG_COMMON_COUNT," and "},
 {"list the common predecessors in the stated causal graph of",NG_CAUSE,NG_COMMON_INVERSE," and "},
 {"how many common predecessors are in the stated causal graph of",NG_CAUSE,NG_COMMON_INVERSE_COUNT," and "},
 {"list the common reachable nodes in the stated temporal graph of",NG_ORDER,NG_COMMON," and "},
 {"how many common reachable nodes are in the stated temporal graph of",NG_ORDER,NG_COMMON_COUNT," and "},
 {"list the common predecessors in the stated temporal graph of",NG_ORDER,NG_COMMON_INVERSE," and "},
 {"how many common predecessors are in the stated temporal graph of",NG_ORDER,NG_COMMON_INVERSE_COUNT," and "},
 {"list the common reachable nodes in the stated containment graph of",NG_CONTAIN,NG_COMMON," and "},
 {"how many common reachable nodes are in the stated containment graph of",NG_CONTAIN,NG_COMMON_COUNT," and "},
 {"list the common predecessors in the stated containment graph of",NG_CONTAIN,NG_COMMON_INVERSE," and "},
 {"how many common predecessors are in the stated containment graph of",NG_CONTAIN,NG_COMMON_INVERSE_COUNT," and "},
 {"list the common reachable nodes in the stated prerequisite graph of",NG_REQUIRE,NG_COMMON," and "},
 {"how many common reachable nodes are in the stated prerequisite graph of",NG_REQUIRE,NG_COMMON_COUNT," and "},
 {"list the common predecessors in the stated prerequisite graph of",NG_REQUIRE,NG_COMMON_INVERSE," and "},
 {"how many common predecessors are in the stated prerequisite graph of",NG_REQUIRE,NG_COMMON_INVERSE_COUNT," and "},
 {"list the common reachable nodes in the stated magnitude graph of",NG_GREATER,NG_COMMON," and "},
 {"how many common reachable nodes are in the stated magnitude graph of",NG_GREATER,NG_COMMON_COUNT," and "},
 {"list the common predecessors in the stated magnitude graph of",NG_GREATER,NG_COMMON_INVERSE," and "},
 {"how many common predecessors are in the stated magnitude graph of",NG_GREATER,NG_COMMON_INVERSE_COUNT," and "},
 {"list the common reachable nodes in the stated length graph of",NG_LONGER,NG_COMMON," and "},
 {"how many common reachable nodes are in the stated length graph of",NG_LONGER,NG_COMMON_COUNT," and "},
 {"list the common predecessors in the stated length graph of",NG_LONGER,NG_COMMON_INVERSE," and "},
 {"how many common predecessors are in the stated length graph of",NG_LONGER,NG_COMMON_INVERSE_COUNT," and "},
 {"list the common reachable nodes in the stated age graph of",NG_OLDER,NG_COMMON," and "},
 {"how many common reachable nodes are in the stated age graph of",NG_OLDER,NG_COMMON_COUNT," and "},
 {"list the common predecessors in the stated age graph of",NG_OLDER,NG_COMMON_INVERSE," and "},
 {"how many common predecessors are in the stated age graph of",NG_OLDER,NG_COMMON_INVERSE_COUNT," and "},
 {"list all nodes reachable by stated causal relations from",NG_CAUSE,NG_CLOSURE,NULL},
 {"how many distinct nodes are reachable by stated causal relations from",NG_CAUSE,NG_CLOSURE_COUNT,NULL},
 {"list all predecessors in the stated causal graph of",NG_CAUSE,NG_CLOSURE_INVERSE,NULL},
 {"how many distinct predecessors are in the stated causal graph of",NG_CAUSE,NG_CLOSURE_INVERSE_COUNT,NULL},
 {"what is the shortest stated causal distance from",NG_CAUSE,NG_DISTANCE," to "},
 {"list all direct and indirect stated consequences of",NG_CAUSE,NG_CLOSURE,NULL},
 {"list all direct and indirect stated causes of",NG_CAUSE,NG_CLOSURE_INVERSE,NULL},
 {"list all nodes reachable by stated temporal relations from",NG_ORDER,NG_CLOSURE,NULL},
 {"how many distinct nodes are reachable by stated temporal relations from",NG_ORDER,NG_CLOSURE_COUNT,NULL},
 {"list all predecessors in the stated temporal graph of",NG_ORDER,NG_CLOSURE_INVERSE,NULL},
 {"how many distinct predecessors are in the stated temporal graph of",NG_ORDER,NG_CLOSURE_INVERSE_COUNT,NULL},
 {"what is the shortest stated temporal distance from",NG_ORDER,NG_DISTANCE," to "},
 {"list all direct and indirect stated successors of",NG_ORDER,NG_CLOSURE,NULL},
 {"list all direct and indirect stated predecessors of",NG_ORDER,NG_CLOSURE_INVERSE,NULL},
 {"list all nodes reachable by stated containment relations from",NG_CONTAIN,NG_CLOSURE,NULL},
 {"how many distinct nodes are reachable by stated containment relations from",NG_CONTAIN,NG_CLOSURE_COUNT,NULL},
 {"list all predecessors in the stated containment graph of",NG_CONTAIN,NG_CLOSURE_INVERSE,NULL},
 {"how many distinct predecessors are in the stated containment graph of",NG_CONTAIN,NG_CLOSURE_INVERSE_COUNT,NULL},
 {"what is the shortest stated containment distance from",NG_CONTAIN,NG_DISTANCE," to "},
 {"list all direct and indirect stated containers of",NG_CONTAIN,NG_CLOSURE,NULL},
 {"list all direct and indirect stated contents of",NG_CONTAIN,NG_CLOSURE_INVERSE,NULL},
 {"list all nodes reachable by stated prerequisite relations from",NG_REQUIRE,NG_CLOSURE,NULL},
 {"how many distinct nodes are reachable by stated prerequisite relations from",NG_REQUIRE,NG_CLOSURE_COUNT,NULL},
 {"list all predecessors in the stated prerequisite graph of",NG_REQUIRE,NG_CLOSURE_INVERSE,NULL},
 {"how many distinct predecessors are in the stated prerequisite graph of",NG_REQUIRE,NG_CLOSURE_INVERSE_COUNT,NULL},
 {"what is the shortest stated prerequisite distance from",NG_REQUIRE,NG_DISTANCE," to "},
 {"list all direct and indirect stated prerequisites of",NG_REQUIRE,NG_CLOSURE,NULL},
 {"list all direct and indirect stated dependents of",NG_REQUIRE,NG_CLOSURE_INVERSE,NULL},
 {"list all nodes reachable by stated magnitude relations from",NG_GREATER,NG_CLOSURE,NULL},
 {"how many distinct nodes are reachable by stated magnitude relations from",NG_GREATER,NG_CLOSURE_COUNT,NULL},
 {"list all predecessors in the stated magnitude graph of",NG_GREATER,NG_CLOSURE_INVERSE,NULL},
 {"how many distinct predecessors are in the stated magnitude graph of",NG_GREATER,NG_CLOSURE_INVERSE_COUNT,NULL},
 {"what is the shortest stated magnitude distance from",NG_GREATER,NG_DISTANCE," to "},
 {"list all nodes reachable by stated length relations from",NG_LONGER,NG_CLOSURE,NULL},
 {"how many distinct nodes are reachable by stated length relations from",NG_LONGER,NG_CLOSURE_COUNT,NULL},
 {"list all predecessors in the stated length graph of",NG_LONGER,NG_CLOSURE_INVERSE,NULL},
 {"how many distinct predecessors are in the stated length graph of",NG_LONGER,NG_CLOSURE_INVERSE_COUNT,NULL},
 {"what is the shortest stated length distance from",NG_LONGER,NG_DISTANCE," to "},
 {"list all nodes reachable by stated age relations from",NG_OLDER,NG_CLOSURE,NULL},
 {"how many distinct nodes are reachable by stated age relations from",NG_OLDER,NG_CLOSURE_COUNT,NULL},
 {"list all predecessors in the stated age graph of",NG_OLDER,NG_CLOSURE_INVERSE,NULL},
 {"how many distinct predecessors are in the stated age graph of",NG_OLDER,NG_CLOSURE_INVERSE_COUNT,NULL},
 {"what is the shortest stated age distance from",NG_OLDER,NG_DISTANCE," to "},
 {"what is the stated causal chain from",NG_CAUSE,NG_CHAIN," to "},
 {"list the stated causal chain from",NG_CAUSE,NG_CHAIN," to "},
 {"is there a stated causal chain from",NG_CAUSE,NG_REACH," to "},
 {"what is the stated temporal chain from",NG_ORDER,NG_CHAIN," to "},
 {"is there a stated temporal chain from",NG_ORDER,NG_REACH," to "},
 {"what is the stated containment chain from",NG_CONTAIN,NG_CHAIN," to "},
 {"is there a stated containment chain from",NG_CONTAIN,NG_REACH," to "},
 {"what is the stated prerequisite chain from",NG_REQUIRE,NG_CHAIN," to "},
 {"is there a stated prerequisite chain from",NG_REQUIRE,NG_REACH," to "},
 {"what is the stated magnitude chain from",NG_GREATER,NG_CHAIN," to "},
 {"what is the stated length chain from",NG_LONGER,NG_CHAIN," to "},
 {"what is the stated age chain from",NG_OLDER,NG_CHAIN," to "},
 {"what is the stated direct cause of",NG_CAUSE,NG_INVERSE,NULL},
 {"what is the stated direct consequence of",NG_CAUSE,NG_DIRECT,NULL},
 {"what is the stated direct successor of",NG_ORDER,NG_DIRECT,NULL},
 {"what is the stated direct predecessor of",NG_ORDER,NG_INVERSE,NULL},
 {"what is the stated direct container of",NG_CONTAIN,NG_DIRECT,NULL},
 {"what is the stated direct content of",NG_CONTAIN,NG_INVERSE,NULL},
 {"what is the stated direct prerequisite of",NG_REQUIRE,NG_DIRECT,NULL},
 {"what is the stated direct dependent of",NG_REQUIRE,NG_INVERSE,NULL},
 {"list all stated direct causes of",NG_CAUSE,NG_INVERSE_LIST,NULL},
 {"list all stated direct consequences of",NG_CAUSE,NG_LIST,NULL},
 {"list all stated direct predecessors of",NG_ORDER,NG_INVERSE_LIST,NULL},
 {"list all stated direct successors of",NG_ORDER,NG_LIST,NULL},
 {"list all stated direct contents of",NG_CONTAIN,NG_INVERSE_LIST,NULL},
 {"list all stated direct containers of",NG_CONTAIN,NG_LIST,NULL},
 {"list all stated direct prerequisites of",NG_REQUIRE,NG_LIST,NULL},
 {"list all stated direct dependents of",NG_REQUIRE,NG_INVERSE_LIST,NULL},
 {"quelle est la chaîne causale de",NG_CAUSE,NG_CHAIN," à "},
 {"quelle est la chaîne temporelle de",NG_ORDER,NG_CHAIN," à "},
 {"cuál es la cadena causal de",NG_CAUSE,NG_CHAIN," a "},
 {"¿cuál es la cadena causal de",NG_CAUSE,NG_CHAIN," a "},
 {"welche kausalkette führt von",NG_CAUSE,NG_CHAIN," zu "}
};
/* Ordinary questions are not an exclusive syntax. Only a bound proof or
 * conflict claims their coordinate; otherwise the established providers
 * retain their chance to interpret the request. */
static const NgRequest ordinary_requests[]={
 {"what caused",NG_CAUSE,NG_INVERSE,NULL},{"what was the cause of",NG_CAUSE,NG_INVERSE,NULL},
 {"what resulted from",NG_CAUSE,NG_DIRECT,NULL},{"what was the result of",NG_CAUSE,NG_DIRECT,NULL},
 {"what happened before",NG_ORDER,NG_INVERSE,NULL},{"what occurred before",NG_ORDER,NG_INVERSE,NULL},
 {"what happened after",NG_ORDER,NG_DIRECT,NULL},{"what occurred after",NG_ORDER,NG_DIRECT,NULL},
 {"what contains",NG_CONTAIN,NG_DIRECT,NULL},{"what is inside",NG_CONTAIN,NG_INVERSE,NULL},
 {"what is required by",NG_REQUIRE,NG_LIST,NULL},{"what depends on",NG_REQUIRE,NG_INVERSE,NULL},
 {"did",NG_CAUSE,NG_EDGE_TEST," cause "},{"did",NG_ORDER,NG_REACH," occur before "},
 {"did",NG_ORDER,NG_REACH," happen before "},{"is",NG_CONTAIN,NG_REACH," inside "},
 {"does",NG_REQUIRE,NG_EDGE_TEST," require "},{"does",NG_REQUIRE,NG_EDGE_TEST," depend on "},
 {"is",NG_GREATER,NG_REACH," greater than "},{"is",NG_LONGER,NG_REACH," longer than "},{"is",NG_OLDER,NG_REACH," older than "},
 {"qu'est-ce qui a causé",NG_CAUSE,NG_INVERSE,NULL},{"qué causó",NG_CAUSE,NG_INVERSE,NULL},
 {"¿qué causó",NG_CAUSE,NG_INVERSE,NULL},{"was verursachte",NG_CAUSE,NG_INVERSE,NULL}
};
static bool split_present(NDSpan s,const char*split){
 if(!split)return true;
 size_t n=strlen(split);
 for(const char*p=s.a;s.z-p>(ptrdiff_t)n;p++)
  if(nd_eq((NDSpan){p,p+n},split))return true;
 return false;
}
static NgQuery query(const char*q){
 NgQuery x={0};NDSpan s=ud_str(q),rest={0};
 for(size_t j=0;j<sizeof requests/sizeof *requests;j++){
  const NgRequest*p=requests+j;
  if(ud_lead(s,p->text,&rest)&&ud_span(rest))
   return (NgQuery){.kind=p->kind,.op=p->op,.operands=rest,.split=p->split};
 }
 for(size_t j=0;j<sizeof ordinary_requests/sizeof *ordinary_requests;j++){
  const NgRequest*p=ordinary_requests+j;
  if(ud_lead(s,p->text,&rest)&&ud_span(rest)&&split_present(rest,p->split))
   return (NgQuery){.kind=p->kind,.op=p->op,.operands=rest,.split=p->split,.ordinary=true};
 }
 /* Comparison is an operation on an explicitly named finite set, not
  * the first recognized pair or the greatest numeric token in the text. */
 if(ud_lead(s,"which of",&rest)){
  static const struct{const char*tail;NgKind kind;NgOp op;} choices[]={
   {"is greater",NG_GREATER,NG_CHOICE_HIGH},{"is greatest",NG_GREATER,NG_CHOICE_HIGH},
   {"is the greatest",NG_GREATER,NG_CHOICE_HIGH},{"is less",NG_GREATER,NG_CHOICE_LOW},
   {"is smallest",NG_GREATER,NG_CHOICE_LOW},{"is the smallest",NG_GREATER,NG_CHOICE_LOW},
   {"is longer",NG_LONGER,NG_CHOICE_HIGH},{"is longest",NG_LONGER,NG_CHOICE_HIGH},
   {"is the longest",NG_LONGER,NG_CHOICE_HIGH},{"is shorter",NG_LONGER,NG_CHOICE_LOW},
   {"is shortest",NG_LONGER,NG_CHOICE_LOW},{"is the shortest",NG_LONGER,NG_CHOICE_LOW},
   {"is older",NG_OLDER,NG_CHOICE_HIGH},{"is oldest",NG_OLDER,NG_CHOICE_HIGH},
   {"is the oldest",NG_OLDER,NG_CHOICE_HIGH},{"is younger",NG_OLDER,NG_CHOICE_LOW},
   {"is youngest",NG_OLDER,NG_CHOICE_LOW},{"is the youngest",NG_OLDER,NG_CHOICE_LOW}
  };
  for(size_t j=0;j<sizeof choices/sizeof *choices;j++){
   NDSpan a={0};
   if(ud_trail(rest,choices[j].tail,&a)&&ud_span(a))
    return (NgQuery){.kind=choices[j].kind,.op=choices[j].op,.operands=a,.ordinary=true};
  }
 }
 if(ud_lead(s,"what does",&rest)){
  NDSpan a={0};
  if(ud_trail(rest,"depend on",&a)||ud_trail(rest,"require",&a))
   return (NgQuery){.kind=NG_REQUIRE,.op=NG_LIST,.operands=a,.ordinary=true};
 }
 if(ud_lead(s,"did",&rest)){
  const char*after[]={" occur after "," happen after "};
  for(size_t j=0;j<sizeof after/sizeof *after;j++)
   if(split_present(rest,after[j]))
    return (NgQuery){.kind=NG_ORDER,.op=NG_REACH,.operands=rest,.split=after[j],.ordinary=true,.reverse=true};
 }
 if(ud_lead(s,"is",&rest)){
  static const struct {const char*split;NgKind kind;} reverse[]={
   {" less than ",NG_GREATER},{" shorter than ",NG_LONGER},{" younger than ",NG_OLDER}
  };
  for(size_t j=0;j<sizeof reverse/sizeof *reverse;j++)if(split_present(rest,reverse[j].split))
   return (NgQuery){.kind=reverse[j].kind,.op=NG_REACH,.operands=rest,.split=reverse[j].split,.ordinary=true,.reverse=true};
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
 for(size_t j=0;j<p->n;j++){
  const NgEdge*e=g->edge+p->edge[j];
  if(e->contested){r->conflict=true;return true;}
  used[e->unit]=true;
 }
 for(size_t j=0;j<d->n&&ok;j++)if(used[j])ok=ud_join(&proof,d->v[j].raw);
 if(ok&&(op==NG_REACH||op==NG_EDGE_TEST))ok=cb_add(&value,"一致");
 else if(ok&&(op==NG_DIRECT||op==NG_INVERSE))ok=cb_addn(&value,p->node[p->n].a,(size_t)(p->node[p->n].z-p->node[p->n].a));
 else if(ok)for(size_t j=0;j<=p->n&&ok;j++){
  NDSpan s=p->node[j];ok=(!j||cb_add(&value," -> "))&&cb_addn(&value,s.a,(size_t)(s.z-s.a));
 }
 if(ok)ok=ud_offer(r,d,value.s,proof.s,"明示関係グラフの原文根拠",op==NG_REACH||op==NG_EDGE_TEST);
 free(value.s);free(proof.s);return ok;
}
static bool has_contested(const NgGraph*g){
 for(size_t j=0;j<g->n;j++)if(g->edge[j].contested)return true;
 return false;
}
static bool seen(const NgPath*p,NDSpan s){
 for(size_t j=0;j<=p->n;j++)if(ud_exact(p->node[j],s))return true;
 return false;
}
static bool walk(const UdDoc*d,const NgGraph*g,const NgQuery*q,NDSpan goal,size_t paragraph,
                 NgPath*p,size_t*budget,bool*incomplete,UdResult*r){
 if(r->conflict||(q->op==NG_REACH&&r->value&&!has_contested(g)))return true;
 if(p->n&&ud_exact(p->node[p->n],goal))return emit(d,g,p,q->op,r);
 NDSpan here=p->node[p->n];
 for(size_t j=0;j<g->n&&!r->conflict;j++){
  const NgEdge*e=g->edge+j;
  if(e->paragraph!=paragraph||!ud_exact(e->from,here)||seen(p,e->to))continue;
  if(!*budget||p->n==NG_DEPTH){*incomplete=true;return true;}
  --*budget;p->edge[p->n]=j;p->node[++p->n]=e->to;
  bool ok=walk(d,g,q,goal,paragraph,p,budget,incomplete,r);p->n--;
  if(!ok)return false;
  if(q->op==NG_REACH&&r->value&&!has_contested(g))break;
 }
 return true;
}
/* Collect all distinct stated immediate neighbors; paragraph identity is
 * retained, and repeated evidence cannot duplicate an output item. */
static bool neighbors(const UdDoc*d,const NgGraph*g,const NgQuery*q,NDSpan a,UdResult*r){
 bool inverse=q->op==NG_INVERSE||q->op==NG_INVERSE_LIST;
 bool list=q->op==NG_LIST||q->op==NG_INVERSE_LIST;
 size_t indices[NG_CAP],n=0,scope=0;
 for(size_t j=0;j<g->n;j++){
  const NgEdge*e=g->edge+j;
  NDSpan from=inverse?e->to:e->from,to=inverse?e->from:e->to;
  if(!ud_exact(a,from))continue;
  if(e->contested){r->conflict=true;return true;}
  if(!list){
   NgPath p={.node={from,to},.edge={j},.n=1};
   if(!emit(d,g,&p,q->op,r))return false;
   if(r->conflict)break;
   continue;
  }
  if(!n)scope=e->paragraph;
  else if(scope!=e->paragraph){r->conflict=true;return true;}
  bool repeat=false;
  for(size_t k=0;k<n;k++){
   const NgEdge*old=g->edge+indices[k];
   if(ud_exact(to,inverse?old->from:old->to)){repeat=true;break;}
  }
  if(!repeat)indices[n++]=j;
 }
 if(!list||!n)return true;
 ChatBuf value={0},proof={0};bool ok=true;
 for(size_t j=0;j<n&&ok;j++){
  const NgEdge*e=g->edge+indices[j];NDSpan to=inverse?e->from:e->to;
  NDSpan raw=d->v[e->unit].raw;
  if(value.n+(size_t)(to.z-to.a)+2>UD_PROOF||proof.n+(size_t)(raw.z-raw.a)+1>UD_PROOF){
   free(value.s);free(proof.s);return true;
  }
  ok=(!j||cb_add(&value,", "))&&cb_addn(&value,to.a,(size_t)(to.z-to.a))&&ud_join(&proof,raw);
 }
 if(ok)ok=ud_offer(r,d,value.s,proof.s,"明示関係の直接対象集合",false);
 free(value.s);free(proof.s);return ok;
}
static bool reach(const UdDoc*d,const NgGraph*g,const NgQuery*q,NDSpan a,NDSpan b,UdResult*r,bool*incomplete){
 size_t budget=NG_BUDGET;
 for(size_t j=0;j<g->n&&!r->conflict;j++){
  if(!ud_exact(g->edge[j].from,a))continue;
  bool repeat=false;
  for(size_t k=0;k<j;k++)if(g->edge[k].paragraph==g->edge[j].paragraph&&ud_exact(g->edge[k].from,a)){repeat=true;break;}
  if(repeat)continue;
  NgPath p={.node={g->edge[j].from},.n=0};
  if(!walk(d,g,q,b,g->edge[j].paragraph,&p,&budget,incomplete,r))return false;
  if(q->op==NG_REACH&&r->value&&!has_contested(g))break;
 }
 return true;
}
static void clear_value(UdResult*r){
 free(r->value);free(r->proof);r->value=r->proof=NULL;r->polar=false;
}
/* Negative assertions remain observations, not positive graph edges.
 * A denial of an endpoint relation conflicts with a proved transitive path
 * in the same paragraph. A denial of a direct causal edge does not negate
 * a causal chain. Never turn an absent edge into a negative answer. */
static NgGraph observe_denied(const UdDoc*d,NgKind kind){
 NgGraph g={0};
 for(size_t j=0;j<d->n;j++){
  NgEdge e={0};
  if(!parse_surface(d->v+j,j,&e,denied_surfaces,sizeof denied_surfaces/sizeof *denied_surfaces)||e.kind!=kind)continue;
  if(g.n==NG_CAP){g.limited=true;break;}
  g.edge[g.n++]=e;
 }
 return g;
}
static bool strict_kind(NgKind k){
 return k==NG_ORDER||k==NG_CONTAIN||k==NG_GREATER||k==NG_LONGER||k==NG_OLDER;
}
static bool negative_projection(const UdDoc*d,const NgGraph*g,const NgGraph*neg,const NgQuery*q,
 NDSpan a,NDSpan b,UdResult*r){
 if(!q->ordinary||(q->op!=NG_EDGE_TEST&&q->op!=NG_REACH)||r->conflict)return true;
 for(size_t j=0;j<neg->n&&!r->conflict;j++){
  const NgEdge*e=neg->edge+j;
  if(!ud_exact(a,e->from)||!ud_exact(b,e->to))continue;
  if(r->value){
   /* Preserve the existing separate source-paragraph rule. */
   if(q->op==NG_REACH&&strict_kind(q->kind)){
    UdResult local={0};NgPath path={.node={e->from},.n=0};size_t budget=NG_BUDGET;bool limited=false;
    bool ok=walk(d,g,q,b,e->paragraph,&path,&budget,&limited,&local);
    if(local.value||local.conflict||limited){clear_value(r);r->conflict=true;}
    free(local.value);free(local.proof);if(!ok)return false;
   }
   continue;
  }
  char*proof=nd_slice(d->v[e->unit].raw);if(!proof)return false;
  bool ok=ud_offer(r,d,"不一致",proof,"明示関係の否定根拠",true);
  free(proof);if(!ok)return false;
 }
 return true;
}

/* Finite choice projection on a typed strict partial order. Each
 * candidate must dominate all other named alternatives in ONE source
 * paragraph. A comparison to an unlisted object cannot replace a missing
 * comparison, but intermediate nodes may support a transitive proof. */
#define NG_CHOICE_CAP 16u
static bool choice_coordinates(const NgGraph*g,NDSpan span,NDSpan*v,size_t*n){
 const char*a=span.a,*p=a;
 *n=0;
 while(p<span.z){
  size_t width=0;
  if(*p==',')width=1;
  else if(span.z-p>=5&&nd_eq((NDSpan){p,p+5}," and "))width=5;
  else if(span.z-p>=4&&nd_eq((NDSpan){p,p+4}," or "))width=4;
  if(!width){p++;continue;}
  NDSpan item=ud_strip((NDSpan){a,p});
  if(!label(item)||!has(g,item)||*n==NG_CHOICE_CAP)return false;
  for(size_t j=0;j<*n;j++)if(ud_exact(v[j],item))return false;
  v[(*n)++]=item;
  p+=width;
  while(p<span.z&&isspace((unsigned char)*p))p++;
  /* Oxford comma is part of the separator, never a new empty choice. */
  if(width==1){
   if(span.z-p>=4&&nd_eq((NDSpan){p,p+4},"and "))p+=4;
   else if(span.z-p>=3&&nd_eq((NDSpan){p,p+3},"or "))p+=3;
  }
  a=p;
 }
 NDSpan item=ud_strip((NDSpan){a,span.z});
 if(!label(item)||!has(g,item)||*n==NG_CHOICE_CAP)return false;
 for(size_t j=0;j<*n;j++)if(ud_exact(v[j],item))return false;
 v[(*n)++]=item;
 return *n>=2;
}
static bool denies_pair(const NgGraph*neg,NDSpan a,NDSpan b,size_t paragraph){
 for(size_t j=0;j<neg->n;j++){
  const NgEdge*e=neg->edge+j;
  if(e->paragraph==paragraph&&ud_exact(e->from,a)&&ud_exact(e->to,b))return true;
 }
 return false;
}
static NDSpan choice_source(const NgGraph*g,NDSpan a,size_t paragraph){
 for(size_t j=0;j<g->n;j++){
  const NgEdge*e=g->edge+j;
  if(e->paragraph!=paragraph)continue;
  if(ud_exact(e->from,a))return e->from;
  if(ud_exact(e->to,a))return e->to;
 }
 return (NDSpan){0};
}
static bool choice_extreme(const UdDoc*d,const NgGraph*g,const NgGraph*neg,const NgQuery*q,UdResult*r){
 NDSpan v[NG_CHOICE_CAP];size_t n=0;
 if(!choice_coordinates(g,q->operands,v,&n))return true;
 size_t budget=NG_BUDGET;bool incomplete=false;
 NgQuery reach_query={.kind=q->kind,.op=NG_REACH};
 for(size_t scope=0;scope<g->n&&!r->conflict;scope++){
  size_t paragraph=g->edge[scope].paragraph;
  bool seen_scope=false;
  for(size_t j=0;j<scope;j++)if(g->edge[j].paragraph==paragraph){seen_scope=true;break;}
  if(seen_scope)continue;
  /* Do not combine partial proof from separate source worlds. */
  bool all_present=true;
  for(size_t j=0;j<n;j++)if(!ud_span(choice_source(g,v[j],paragraph))){all_present=false;break;}
  if(!all_present)continue;
  for(size_t candidate=0;candidate<n&&!r->conflict;candidate++){
   ChatBuf proof={0};bool complete=true,ok=true;
   for(size_t other=0;other<n&&complete;other++){
    if(other==candidate)continue;
    NDSpan a=q->op==NG_CHOICE_HIGH?v[candidate]:v[other];
    NDSpan b=q->op==NG_CHOICE_HIGH?v[other]:v[candidate];
    UdResult pos={0},rev={0};
    NgPath p={.node={a},.n=0},back={.node={b},.n=0};
    bool limited=false;
    ok=walk(d,g,&reach_query,b,paragraph,&p,&budget,&limited,&pos);
    if(ok&&pos.value&&!pos.conflict)
     ok=walk(d,g,&reach_query,a,paragraph,&back,&budget,&limited,&rev);
    if(pos.conflict||(pos.value&&(rev.value||rev.conflict||denies_pair(neg,a,b,paragraph)))){
     clear_value(r);r->conflict=true;
    }
    if(limited){incomplete=true;complete=false;}
    else if(!ok||r->conflict||!pos.value)complete=false;
    else if(!pos.proof||proof.n+strlen(pos.proof)+1>UD_PROOF){incomplete=true;complete=false;}
    else ok=ud_join(&proof,ud_str(pos.proof));
    free(pos.value);free(pos.proof);free(rev.value);free(rev.proof);
    if(!ok){free(proof.s);return false;}
   }
   if(complete&&!r->conflict){
    NDSpan source=choice_source(g,v[candidate],paragraph);
    char*value=nd_slice(source);
    ok=value&&ud_offer(r,d,value,proof.s,"明示厳密順序の全候補比較",false);
    free(value);
   }
   free(proof.s);if(!ok)return false;
  }
 }
 if(incomplete&&!r->conflict)clear_value(r);
 return true;
}

/* Finite graph operations over a single observed source world.  Graph
 * distance counts stated relation edges, not elapsed time or physical
 * distance. Source ordering of a set is stable; repeated paths do not
 * duplicate the same target. Positive paths never cross a paragraph. */
#define NG_VERTICES (2u*NG_CAP+1u)
typedef struct {
 NDSpan node[NG_VERTICES];
 size_t from[NG_CAP],to[NG_CAP],edge[NG_CAP],n,m;
} NgIndexed;
static size_t graph_index(NgIndexed *x,NDSpan s){
 for(size_t i=0;i<x->n;i++)if(ud_exact(x->node[i],s))return i;
 if(x->n==NG_VERTICES)return SIZE_MAX;
 x->node[x->n]=s;return x->n++;
}
static size_t graph_find(const NgIndexed*x,NDSpan s){
 for(size_t i=0;i<x->n;i++)if(ud_exact(x->node[i],s))return i;
 return SIZE_MAX;
}
static bool graph_scope(const NgGraph*g,size_t paragraph,bool inverse,NgIndexed*x){
 *x=(NgIndexed){0};
 for(size_t i=0;i<g->n;i++){
  const NgEdge*e=g->edge+i;if(e->paragraph!=paragraph)continue;
  size_t a=graph_index(x,inverse?e->to:e->from),b=graph_index(x,inverse?e->from:e->to);
  if(a==SIZE_MAX||b==SIZE_MAX||x->m==NG_CAP)return false;
  x->from[x->m]=a;x->to[x->m]=b;x->edge[x->m++]=i;
 }
 return true;
}
static void graph_bfs(const NgIndexed*x,size_t root,size_t dist[NG_VERTICES]){
 size_t queue[NG_VERTICES],head=0,tail=0;
 for(size_t i=0;i<x->n;i++)dist[i]=SIZE_MAX;
 dist[root]=0;queue[tail++]=root;
 while(head<tail){
  size_t at=queue[head++];
  for(size_t j=0;j<x->m;j++)if(x->from[j]==at&&dist[x->to[j]]==SIZE_MAX){
   size_t next=x->to[j];dist[next]=dist[at]+1;queue[tail++]=next;
  }
 }
}
/* A strict reachable subgraph may not contain a cycle or an explicit
 * denial of any implied relation. For a non-strict graph, only direct
 * contradictory edges are rejected; an indirect route is not a direct edge. */
static bool graph_consistent(const NgGraph*g,const NgGraph*neg,const NgIndexed*x,
 const size_t*dist,NgKind kind,size_t paragraph,bool inverse){
 for(size_t i=0;i<x->m;i++)
  if(dist[x->from[i]]!=SIZE_MAX&&g->edge[x->edge[i]].contested)return false;
 if(!strict_kind(kind))return true;
 size_t local[NG_VERTICES];
 for(size_t i=0;i<x->n;i++){
  if(dist[i]==SIZE_MAX)continue;
  graph_bfs(x,i,local);
  for(size_t j=0;j<x->m;j++)
   if(x->to[j]==i&&local[x->from[j]]!=SIZE_MAX)return false;
  for(size_t j=0;j<neg->n;j++){
   const NgEdge*e=neg->edge+j;if(e->paragraph!=paragraph)continue;
   NDSpan a=inverse?e->to:e->from,b=inverse?e->from:e->to;
   if(!ud_exact(x->node[i],a))continue;
   size_t target=graph_find(x,b);
   if(target!=SIZE_MAX&&local[target]!=SIZE_MAX)return false;
  }
 }
 return true;
}
static bool graph_projection(const UdDoc*d,const NgGraph*g,const NgGraph*neg,
 const NgQuery*q,NDSpan a,NDSpan b,UdResult*r){
 bool inverse=q->op==NG_CLOSURE_INVERSE||q->op==NG_CLOSURE_INVERSE_COUNT;
 bool count=q->op==NG_CLOSURE_COUNT||q->op==NG_CLOSURE_INVERSE_COUNT;
 bool distance=q->op==NG_DISTANCE;
 size_t scope=0;bool found=false;
 for(size_t i=0;i<g->n;i++){
  const NgEdge*e=g->edge+i;
  if(!ud_exact(e->from,a)&&!ud_exact(e->to,a))continue;
  if(found&&scope!=e->paragraph){r->conflict=true;return true;}
  scope=e->paragraph;found=true;
 }
 if(!found)return true;
 NgIndexed x={0};
 if(!graph_scope(g,scope,inverse,&x))return true;
 size_t root=graph_find(&x,a),goal=distance?graph_find(&x,b):SIZE_MAX;
 if(root==SIZE_MAX||(distance&&goal==SIZE_MAX))return true;
 size_t dist[NG_VERTICES];graph_bfs(&x,root,dist);
 if(distance&&dist[goal]==SIZE_MAX)return true;
 if(!graph_consistent(g,neg,&x,dist,q->kind,scope,inverse)){
  r->conflict=true;return true;
 }
 ChatBuf value={0},proof={0};bool used[UD_MAX]={0},ok=true;
 size_t n=0;
 for(size_t i=0;i<x.n;i++)if(i!=root&&dist[i]!=SIZE_MAX){
  n++;
  if(!count&&!distance){
   NDSpan s=x.node[i];
   if(value.n+(size_t)(s.z-s.a)+2>UD_PROOF)goto incomplete;
   ok=ok&&(!value.n||cb_add(&value,", "))&&cb_addn(&value,s.a,(size_t)(s.z-s.a));
  }
 }
 if(!n&&!count)goto incomplete;
 if(count||distance)ok=ok&&cb_fmt(&value,"%zu",distance?dist[goal]:n);
 /* All reachable outgoing edges are part of the bounded source graph
    needed to establish a set or minimum distance. For an explicitly
    stated zero count, retain the incoming observation binding the root. */
 for(size_t j=0;j<x.m;j++){
  const NgEdge*e=g->edge+x.edge[j];
  if(dist[x.from[j]]!=SIZE_MAX||(!n&&x.to[j]==root))used[e->unit]=true;
 }
 for(size_t j=0;j<d->n&&ok;j++)if(used[j]){
  NDSpan s=d->v[j].raw;
  if(proof.n+(size_t)(s.z-s.a)+1>UD_PROOF)goto incomplete;
  ok=ud_join(&proof,s);
 }
 if(ok&&proof.n&&value.n)ok=ud_offer(r,d,value.s,proof.s,
   distance?"明示関係グラフの最短辺数":count?"明示関係の到達対象数":"明示関係の到達対象集合",false);
 free(value.s);free(proof.s);return ok;
 incomplete:
 free(value.s);free(proof.s);return ok;
}

/* Intersect independently observed reachability coordinates. The two
 * roots must be bound in one source paragraph. Distinct vertices are
 * counted once even when multiple paths or repeated source facts exist.
 * No closed-world negative assertion is generated. */
static bool graph_common(const UdDoc*d,const NgGraph*g,const NgGraph*neg,
 const NgQuery*q,NDSpan a,NDSpan b,UdResult*r){
 bool inverse=q->op==NG_COMMON_INVERSE||q->op==NG_COMMON_INVERSE_COUNT;
 bool count=q->op==NG_COMMON_COUNT||q->op==NG_COMMON_INVERSE_COUNT;
 bool bound_a=false,bound_b=false;size_t scope_a=0,scope_b=0;
 for(size_t i=0;i<g->n;i++){
  const NgEdge*e=g->edge+i;
  if(ud_exact(e->from,a)||ud_exact(e->to,a)){
   if(bound_a&&scope_a!=e->paragraph){r->conflict=true;return true;}
   bound_a=true;scope_a=e->paragraph;
  }
  if(ud_exact(e->from,b)||ud_exact(e->to,b)){
   if(bound_b&&scope_b!=e->paragraph){r->conflict=true;return true;}
   bound_b=true;scope_b=e->paragraph;
  }
 }
 if(!bound_a||!bound_b||scope_a!=scope_b)return true;
 NgIndexed x={0};if(!graph_scope(g,scope_a,inverse,&x))return true;
 size_t left=graph_find(&x,a),right=graph_find(&x,b);
 if(left==SIZE_MAX||right==SIZE_MAX||left==right)return true;
 size_t da[NG_VERTICES],db[NG_VERTICES];
 graph_bfs(&x,left,da);graph_bfs(&x,right,db);
 if(!graph_consistent(g,neg,&x,da,q->kind,scope_a,inverse)||
    !graph_consistent(g,neg,&x,db,q->kind,scope_a,inverse)){
  r->conflict=true;return true;
 }
 ChatBuf value={0},proof={0};bool used[UD_MAX]={0},ok=true;
 size_t n=0;
 for(size_t i=0;i<x.n;i++){
  /* Reachability is a positive-length relation; the roots do not
   * count as their own successors in this finite projection. */
  if(i==left||i==right||da[i]==SIZE_MAX||db[i]==SIZE_MAX)continue;
  n++;
  if(!count){
   NDSpan s=x.node[i];
   if(value.n+(size_t)(s.z-s.a)+2>UD_PROOF)goto incomplete;
   ok=ok&&(!value.n||cb_add(&value,", "))&&cb_addn(&value,s.a,(size_t)(s.z-s.a));
  }
 }
 if(count)ok=ok&&cb_fmt(&value,"%zu",n);
 else if(!n)ok=ok&&cb_add(&value,"[]");
 /* Retain the full source evidence for both reachable subgraphs and
  * the observations binding the roots even if their intersection is empty. */
 for(size_t j=0;j<x.m;j++){
  const NgEdge*e=g->edge+x.edge[j];
  if(da[x.from[j]]!=SIZE_MAX||db[x.from[j]]!=SIZE_MAX||
     x.to[j]==left||x.to[j]==right)used[e->unit]=true;
 }
 for(size_t j=0;j<d->n&&ok;j++)if(used[j]){
  NDSpan s=d->v[j].raw;
  if(proof.n+(size_t)(s.z-s.a)+1>UD_PROOF)goto incomplete;
  ok=ud_join(&proof,s);
 }
 if(ok&&proof.n&&value.n)ok=ud_offer(r,d,value.s,proof.s,
   count?"明示関係の共通到達対象数":"明示関係の共通到達対象集合",false);
 free(value.s);free(proof.s);return ok;
 incomplete:
 free(value.s);free(proof.s);return ok;
}

bool ud_named_graph(const UdDoc*d,const char*question,UdResult*r,bool*owned){
 NgQuery q=query(question);*owned=q.kind!=NG_NONE&&!q.ordinary;
 if(q.kind==NG_NONE)return true;
 NgGraph g=observe(d,q.kind);NDSpan a={0},b={0};
 if(g.limited)return true;
 if(q.op==NG_CHOICE_HIGH||q.op==NG_CHOICE_LOW){
  NgGraph denied=observe_denied(d,q.kind);
  if(denied.limited)return true;
  bool ok=choice_extreme(d,&g,&denied,&q,r);
  if(ok&&(r->value||r->conflict))*owned=true;
  return ok;
 }
 bool bound=operands(&g,&q,&a,&b);
 /* Only a fully bound ordinary polar question may use denial-only proof.
    Explicit path-existence requests retain their original semantics. */
 NgGraph neg={0};bool negative_query=q.ordinary&&(q.op==NG_EDGE_TEST||q.op==NG_REACH);
 if(negative_query)neg=observe_denied(d,q.kind);
 if(neg.limited)return true;
 if(!bound){
  if(!negative_query||!operands(&neg,&q,&a,&b))return true;
 }
 if(q.reverse){NDSpan tmp=a;a=b;b=tmp;}
 if(q.op==NG_COMMON||q.op==NG_COMMON_COUNT||q.op==NG_COMMON_INVERSE||q.op==NG_COMMON_INVERSE_COUNT){
  NgGraph denied=observe_denied(d,q.kind);
  if(denied.limited)return true;
  return graph_common(d,&g,&denied,&q,a,b,r);
 }
 if(q.op==NG_CLOSURE||q.op==NG_CLOSURE_INVERSE||q.op==NG_CLOSURE_COUNT||
    q.op==NG_CLOSURE_INVERSE_COUNT||q.op==NG_DISTANCE){
  NgGraph denied=observe_denied(d,q.kind);
  if(denied.limited)return true;
  return graph_projection(d,&g,&denied,&q,a,b,r);
 }
 bool ok=true;
 if(q.op==NG_DIRECT||q.op==NG_INVERSE||q.op==NG_LIST||q.op==NG_INVERSE_LIST)
  ok=neighbors(d,&g,&q,a,r);
 else if(q.op==NG_EDGE_TEST){
  for(size_t j=0;j<g.n;j++){
   const NgEdge*e=g.edge+j;
   if(!ud_exact(a,e->from)||!ud_exact(b,e->to))continue;
   NgPath p={.node={e->from,e->to},.edge={j},.n=1};
   ok=emit(d,&g,&p,q.op,r);if(!ok||r->conflict||!has_contested(&g))break;
  }
 }else{
  bool incomplete=false;ok=reach(d,&g,&q,a,b,r,&incomplete);
  if(incomplete&&(q.op!=NG_REACH||has_contested(&g))&&!r->conflict)clear_value(r);
  /* Strict temporal order and proper containment cannot reach both directions.
   * An incomplete reverse search is not sufficient to certify the order. */
  if(ok&&q.ordinary&&strict_kind(q.kind)&&q.op==NG_REACH&&!r->conflict){
   UdResult reverse={0};bool limited=false;
   ok=reach(d,&g,&q,b,a,&reverse,&limited);
   if(ok&&reverse.value)ok=negative_projection(d,&g,&neg,&q,b,a,&reverse);
   if(reverse.conflict||(r->value&&reverse.value)){clear_value(r);r->conflict=true;}
   else if(limited)clear_value(r);
   /* Strict order has an asymmetric proof. Only an established reverse
    * comparison, not a missing forward edge, warrants a negative answer.
    * Proper containment has distinct ordinary reading contracts; keep its
    * earlier reverse-conflict behavior rather than infer a negative here. */
   else if(ok&&!incomplete&&!r->value&&reverse.value&&q.kind!=NG_CONTAIN)
    ok=ud_offer(r,d,"不一致",reverse.proof,"明示厳密順序の逆方向根拠",true);
   free(reverse.value);free(reverse.proof);
  }
 }
 if(ok&&negative_query)ok=negative_projection(d,&g,&neg,&q,a,b,r);
 if(q.ordinary&&(r->value||r->conflict))*owned=true;
 return ok;
}
bool reading_u_named_graph_status(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,
 Evidence*e,bool*polar,bool*owned,bool*conflict){
 if(!k||!b||!q||!e||e->n||!polar||!owned||!conflict)return false;
 *polar=*owned=*conflict=false;
 if(strlen(q)>CHAT_QUERY_MAX||!chat_utf8(q))return true;
 NgQuery request=query(q);if(request.kind==NG_NONE)return true;
 *owned=!request.ordinary;if(i&&i->hard_limited)return true;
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
