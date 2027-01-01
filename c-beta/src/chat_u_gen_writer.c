/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_gen_private.h"
typedef enum {LAY_NUMBER,LAY_BULLET,LAY_LINE,LAY_PARAGRAPH,LAY_RUNNING} Layout;
static bool decorate(const char *s,size_t i,Layout l,char **out){
 ChatBuf b={0};bool ok=true;
 if(l==LAY_NUMBER)ok=cb_fmt(&b,"%zu. ",i+1);
 else if(l==LAY_BULLET)ok=cb_add(&b,"- ");
 if(ok)ok=cb_add(&b,s);
 if(!ok){free(b.s);return false;}*out=cb_take(&b);return *out!=NULL;
}
static bool format_valid(const OutContract *c,const char *s,bool *valid){
 *valid=true;
 if(!c||!c->handled)return true;
 char *obs=NULL;bool ok=contract_verify(c,s,valid,&obs);free(obs);return ok;
}
static bool case_realize(const OutContract *c,char **s){
 if(!c||(!c->uppercase&&!c->lowercase))return true;
 char *x=chat_uc_map(*s,strlen(*s),c->uppercase?UC_TO_UPPER:UC_TO_LOWER);if(!x)return false;
 free(*s);*s=x;return true;
}
static bool count_intersect(const OutRange *r,size_t *lo,size_t *hi){
 if(!r->active)return true;
 if(r->min>*lo)*lo=r->min;
 if(r->max<*hi)*hi=r->max;
 return *lo<=*hi;
}
static bool count_bounds(const UgWriting *p,const OutContract *c,const UgControls *controls,size_t *lo,size_t *hi){
 size_t max=ug_genre_role_count(p->genre);
 if(p->genre==UG_FAQ)max=14;
 if(p->genre==UG_MESSAGE){*lo=*hi=1;return true;}
 *lo=1;*hi=max;
 if(p->explicit_count){*lo=p->count;*hi=p->count;}
 if(*hi>max||!*lo||*lo>*hi)return false;
 if(c&&c->handled){
  static const int counts[]={OUT_ITEMS,OUT_BULLETS,OUT_NUMBERED};
  for(size_t i=0;i<sizeof counts/sizeof counts[0];i++)if(!count_intersect(&c->range[counts[i]],lo,hi))return false;
  if(controls&&controls->line_each&&!count_intersect(&c->range[OUT_LINES],lo,hi))return false;
 }
 return *lo<=*hi;
}
static bool prepare_unit(const Knowledge *k,const UgWriting *p,size_t i,bool compact,char **unit,bool *available){
 *unit=NULL;*available=false;ChatBuf b={0};bool fact=false,domain=false;
 bool ok=ug_fact_role(k,p,i,&b,&fact);
 if(ok&&p->genre!=UG_FAQ&&!fact)ok=ug_domain_role(p,i,&b,&domain);
 if(ok&&p->genre!=UG_FAQ&&!fact&&!domain)ok=ug_genre_role(p,i,&b,compact);
 if(!ok){free(b.s);return false;}
 if(p->genre==UG_FAQ&&!fact){free(b.s);return true;}
 *unit=cb_take(&b);*available=*unit!=NULL;return *available;
}
/* For a line-preserving layout, each line's independent predicates
 * can be evaluated before the global combinatorial search. This cannot
 * introduce a new surface or weaken the final whole-output verifier. */
static bool line_candidate(const OutContract *c,const char *text,bool *valid){
 OutContract local={0};*valid=true;
 if(!c)return true;
 for(size_t i=0;i<c->rule_count;i++)if(c->rules[i].scope==OS_LINE)
  local.rules[local.rule_count++]=c->rules[i];
 if(!local.rule_count)return true;
 local.handled=true;
 return format_valid(&local,text,valid);
}
static size_t choice_mask(size_t attempt,size_t n){
 /* All-short/all-long and every single-position deviation are tested
  * before mixed choices, including positions beyond the old bit-12 period. */
 if(attempt==0)return 0;
 if(attempt==1)return ((size_t)1<<n)-1;
 if(attempt<2+n)return (size_t)1<<(attempt-2);
 if(attempt<2+2*n)return (((size_t)1<<n)-1)^((size_t)1<<(attempt-2-n));
 size_t v=attempt-(2+2*n)+1;
 if(n<=12)return v;
 size_t shift=v% n;size_t bits=v^(v>>1),mask=((size_t)1<<n)-1;
 return ((bits<<shift)|(bits>>(n-shift)))&mask;
}
/* Search bounded feasible variants using the verifier's additive metrics.
 * Nonadditive predicates remain exclusively in final verification.
 * Character counts include the actual separators, and lexical rules keep
 * their scope, case policy and exact operand. */
#define UG_SEARCH_NODES 32768u
#define UG_SEARCH_AXES (6+OUT_RULE_MAX)
typedef struct {
 OutRange range;int unit;const OutRule*rule;bool active;
} UgSearchAxis;
typedef struct {
 const OutContract*c;const SurfacePlan*p;const char*join;
 UgSearchAxis axes[UG_SEARCH_AXES];size_t axis_count;
 size_t cost[24][2][UG_SEARCH_AXES],low[25][UG_SEARCH_AXES],high[25][UG_SEARCH_AXES],nodes;
 size_t selected[24];char**text;bool*complete;
} UgLayoutSearch;
static const int metrics[]={OUT_WORDS,OUT_LETTERS,OUT_DIGITS,OUT_CHARACTERS,OUT_UPPER_WORDS,OUT_LOWER_WORDS};
static bool prepare_search(UgLayoutSearch*s,size_t initial[UG_SEARCH_AXES]){
 for(size_t j=0;j<sizeof metrics/sizeof *metrics;j++){
  int u=metrics[j];OutRange r=s->c->range[u];
  if(r.active)s->axes[s->axis_count++]=(UgSearchAxis){r,u,NULL,true};
 }
 for(size_t j=0;j<s->c->rule_count;j++){
  const OutRule*r=&s->c->rules[j];
  if(r->scope!=OS_ALL||!r->range.active||!r->literal||
     (r->measure!=OM_WORD&&r->measure!=OM_TEXT&&r->measure!=OM_CHAR))continue;
  s->axes[s->axis_count++]=(UgSearchAxis){r->range,-1,r,true};
 }
 for(size_t j=0;j<s->axis_count;j++)if(s->axes[j].unit==OUT_CHARACTERS)
  initial[j]=strlen(s->join)*(s->p->n-1);
 for(size_t i=0;i<s->p->n;i++){
  const SurfaceUnit*u=&s->p->units[i];
  for(size_t a=0;a<u->count;a++){
   size_t counts[OUT_UNITS]={0};bool words=false;
   bool measured=contract_measure(u->alt[a],counts,&words);
   for(size_t j=0;j<s->axis_count;j++){
    UgSearchAxis*x=&s->axes[j];if(!x->active)continue;
    if(x->rule){
     bool supported=false;size_t value=0;
     if(!contract_measure_literal(x->rule,u->alt[a],&value,&supported))return false;
     if(!supported)x->active=false;
     else s->cost[i][a][j]=value;
    }else{
     if(!measured||(!words&&(x->unit==OUT_WORDS||x->unit==OUT_UPPER_WORDS||x->unit==OUT_LOWER_WORDS)))x->active=false;
     else s->cost[i][a][j]=counts[x->unit];
    }
   }
  }
 }
 for(size_t i=s->p->n;i>0;){
  --i;const SurfaceUnit*u=&s->p->units[i];
  for(size_t j=0;j<s->axis_count;j++){
   size_t a=s->cost[i][0][j],b=u->count>1?s->cost[i][1][j]:a;
   s->low[i][j]=s->low[i+1][j]+(a<b?a:b);
   s->high[i][j]=s->high[i+1][j]+(a>b?a:b);
  }
 }
 return true;
}
static bool search_layout(UgLayoutSearch*s,size_t i,const size_t totals[UG_SEARCH_AXES]){
 if(*s->complete||s->nodes>=UG_SEARCH_NODES)return true;
 s->nodes++;
 for(size_t j=0;j<s->axis_count;j++)if(s->axes[j].active){
  OutRange r=s->axes[j].range;
  if(totals[j]+s->low[i][j]>r.max||totals[j]+s->high[i][j]<r.min)return true;
 }
 if(i==s->p->n){
  ChatBuf b={0};bool ok=true;
  for(size_t k=0;k<i&&ok;k++){
   if(k)ok=cb_add(&b,s->join);
   if(ok)ok=cb_add(&b,s->p->units[k].alt[s->selected[k]]);
  }
  char*out=ok?cb_take(&b):NULL;if(!ok){free(b.s);return false;}if(!out)return false;
  bool pass=false;ok=format_valid(s->c,out,&pass);
  if(ok&&pass){*s->text=out;*s->complete=true;}else free(out);
  return ok;
 }
 const SurfaceUnit*u=&s->p->units[i];
 for(size_t a=0;a<u->count&&!*s->complete;a++){
  size_t next[UG_SEARCH_AXES]={0};
  for(size_t j=0;j<s->axis_count;j++)next[j]=totals[j]+s->cost[i][a][j];
  s->selected[i]=a;if(!search_layout(s,i+1,next))return false;
 }
 return true;
}
bool ug_layout_search(const OutContract*c,const SurfacePlan*p,const char*join,char**text,bool*complete){
 if(!c||!p||!join||!*join||!text||!complete||*complete||!c->handled||
    c->contradictory||c->unparsed_constraint||!p->n||p->n>24||c->rule_count>OUT_RULE_MAX)return true;
 /* Only explicit whitespace joins: literal, word and character axes
    must compose exactly. Each input variant is already authorized. */
 size_t width=strlen(join);if(width>UG_MAX_OUTPUT)return true;
 for(const unsigned char*j=(const unsigned char*)join;*j;j++)
  if(*j>=128||!isspace(*j))return true;
 for(size_t i=0;i<p->n;i++){
  const SurfaceUnit*u=&p->units[i];if(!u->count||u->count>2)return true;
  for(size_t a=0;a<u->count;a++)if(!u->alt[a]||strlen(u->alt[a])>UG_MAX_OUTPUT)return true;
 }
 UgLayoutSearch s={.c=c,.p=p,.join=join,.text=text,.complete=complete};
 size_t totals[UG_SEARCH_AXES]={0};
 return prepare_search(&s,totals)&&search_layout(&s,0,totals);
}
static bool layout_candidate(const OutContract *c,Layout l,const UgControls *ctl,
                             size_t n,char *units[24][2],char **text,bool *complete){
 /* Explicit line ownership cannot be silently regrouped. A per-line
  * predicate is verified on the final selected serialization. */
 if(ctl&&ctl->plain&&(l==LAY_NUMBER||l==LAY_BULLET))return true;
 if(ctl&&ctl->line_each&&(l==LAY_RUNNING||l==LAY_PARAGRAPH))return true;
 SurfacePlan plan={0};char *decorated[24][2]={{0}};
 const char *join=l==LAY_RUNNING?" ":l==LAY_PARAGRAPH?"\n\n":"\n";
 bool ok=true,possible=true;
 for(size_t i=0;i<n&&ok&&possible;i++){
  for(size_t a=0;a<2&&ok;a++){
   if(!units[i][a])continue;
   ok=decorate(units[i][a],i,l,&decorated[i][a])&&case_realize(c,&decorated[i][a]);
   bool allowed=true;
   if(ok&&ctl&&ctl->line_each)ok=line_candidate(c,decorated[i][a],&allowed);
   if(ok&&allowed){
    SurfaceUnit *u=&plan.units[i];
    if(!u->count||strcmp(u->alt[0],decorated[i][a]))u->alt[u->count++]=decorated[i][a];
    u->join=i?join:"";
   }
  }
  if(!plan.units[i].count)possible=false;
  plan.n++;
 }
 if(ok&&possible){
  if(c&&c->handled&&!(ctl&&(ctl->plain||ctl->line_each))){
   char *base=NULL,*out=NULL,*obs=NULL;bool pass=false;
   ok=contract_compose(c,&plan,&base,&out,&pass,&obs);
   free(base);free(obs);
   if(ok&&pass){*text=out;out=NULL;*complete=true;}
   free(out);
  }else{
   /* Select one alternative per unit with bounded enumeration; the
    * original layout is never touched by another representation pass. */
   size_t attempts=n<=12?(size_t)1<<n:4096;
   for(size_t v=0;ok&&v<attempts&&!*complete;v++){
    size_t mask=n<=12?v:choice_mask(v,n);
    ChatBuf b={0};for(size_t i=0;ok&&i<n;i++){
     SurfaceUnit *u=&plan.units[i];size_t a=u->count>1?((mask>>i)&1u):0;
     if(i)ok=cb_add(&b,join);
     if(ok)ok=cb_add(&b,u->alt[a]);
    }
    char *out=ok?cb_take(&b):NULL;if(!ok){free(b.s);break;}if(!out){ok=false;break;}
    bool pass=false;ok=format_valid(c,out,&pass);
    if(ok&&pass){*text=out;out=NULL;*complete=true;}
    free(out);
   }
   /* Retain the previously accepted search order, then extend it with a
    * deterministic branch-and-bound pass rather than repeating sampled masks. */
   if(ok&&!*complete&&n>12&&c&&c->handled){
    ok=ug_layout_search(c,&plan,join,text,complete);
   }
  }
 }
 for(size_t i=0;i<n;i++)for(size_t a=0;a<2;a++)free(decorated[i][a]);
 return ok;
}
bool ug_writing_generate(const Knowledge *k,const UgWriting *p,const OutContract *format,const UgControls *controls,char **text,bool *complete){
 *text=NULL;*complete=false;
 if(!p->valid||(format&&format->contradictory))return true;
 if(controls){
  if(controls->only==UG_ONLY_ANSWERS)return true; /* no independently specified answer-only genre */
  if(controls->only==UG_ONLY_TITLES&&p->genre!=UG_TITLES)return true;
  if(controls->only==UG_ONLY_QUESTIONS&&p->genre!=UG_INTERVIEW&&p->genre!=UG_DISCUSSION&&p->genre!=UG_DEBATE&&p->genre!=UG_REFLECTION)return true;
 }
 if(p->genre==UG_MESSAGE){
  ChatBuf b={0};bool ok=ug_message_generate(p,&b);
  if(!ok){free(b.s);return true;}
  char *s=cb_take(&b);if(!s)return false;
  bool valid=false;ok=case_realize(format,&s)&&format_valid(format,s,&valid);
  if(ok&&valid){*text=s;*complete=true;}else free(s);
  return ok;
 }
 size_t lo=0,hi=0;if(!count_bounds(p,format,controls,&lo,&hi))return true;
 char *units[24][2]={{0}};size_t available=0;bool ok=true;
 for(size_t i=0;i<hi;i++){
  bool found=false;ok=prepare_unit(k,p,i,false,&units[i][0],&found);
  if(!ok||!found)break;
  if(found){bool shorter=false;ok=prepare_unit(k,p,i,true,&units[i][1],&shorter);}
  available++;
  if(!ok)break;
 }
 if(available<hi)hi=available;
 size_t target=p->explicit_count?p->count:p->genre==UG_FAQ?4:p->genre==UG_TITLES||p->genre==UG_REFLECTION||p->genre==UG_DISCUSSION?5:6;
 if(target<lo)target=lo;
 if(target>hi)target=hi;
 if(ok&&hi>=lo){
  size_t counts[24],count=0;
  counts[count++]=target;
  for(size_t delta=1;delta<=hi-lo;delta++){
   if(delta<=hi-target)counts[count++]=target+delta;
   if(delta<=target-lo)counts[count++]=target-delta;
  }
  for(size_t ix=0;ok&&ix<count&&!*complete;ix++){
   size_t n=counts[ix];
   Layout order[]={LAY_NUMBER,LAY_BULLET,LAY_LINE,LAY_PARAGRAPH,LAY_RUNNING};
   if(format&&format->bullets){order[0]=LAY_BULLET;order[1]=LAY_NUMBER;}
   if(controls&&controls->plain){order[0]=LAY_LINE;order[2]=LAY_NUMBER;}
   if(format&&format->range[OUT_PARAGRAPHS].active&&format->range[OUT_PARAGRAPHS].min>1){order[0]=LAY_PARAGRAPH;order[3]=LAY_NUMBER;}
   for(size_t j=0;ok&&j<sizeof order/sizeof *order&&!*complete;j++)ok=layout_candidate(format,order[j],controls,n,units,text,complete);
  }
 }
 for(size_t i=0;i<available;i++){free(units[i][0]);free(units[i][1]);}
 return ok;
}
