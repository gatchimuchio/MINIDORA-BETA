/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_discourse_private.h"
#include "chat_unicode.h"
#define UDC_CAP 128u
#define UDC_PARTS 4u
typedef struct {NDSpan premise,conclusion,part[UDC_PARTS];size_t unit,parts;bool any;} UdRule;
typedef struct {UdRule rule[UDC_CAP];size_t n;} UdRules;
typedef struct {size_t unit[UDC_CAP],n,paragraph;} UdSupport;
/* A conjunction is a set of independently grounded propositions, not
 * a bag of words. The unsplit antecedent is retained for legacy exact
 * source binding; the expanded route demands every separate coordinate. */
static void split_premise(UdRule *r){
 static const char *const conjunctions[]={" and "," y "," et "," und "," e "," и ",NULL};
 for(size_t k=0;conjunctions[k];k++){
  const char *sep=conjunctions[k];size_t n=strlen(sep),count=0;
  NDSpan part[UDC_PARTS],rest={0};
  const char *begin=r->premise.a;
  /* "both" introduces the conjunction, not the first subject. */
  if(k==0&&ud_lead(r->premise,"both",&rest))begin=rest.a;
  for(const char *p=begin;p+n<r->premise.z;p++){
   if(!nd_eq((NDSpan){p,p+n},sep))continue;
   if(count>=UDC_PARTS-1){count=0;break;}
   part[count++]=ud_strip((NDSpan){begin,p});begin=p+n;p=begin-1;
  }
  if(!count)continue;
  part[count++]=ud_strip((NDSpan){begin,r->premise.z});
  bool valid=true;
  for(size_t j=0;j<count&&valid;j++){
   if(!ud_safe(part[j])){valid=false;break;}
   for(size_t i=0;i<j;i++)if(ud_exact(part[i],part[j])){valid=false;break;}
  }
  if(valid){r->parts=count;memcpy(r->part,part,count*sizeof *part);return;}
 }
}
/* An explicit alternative is a sufficient set of alternative clauses,
 * not an assertion of both clauses or an exclusive-or. Require a
 * coordinated clause shape and independently safe operands. */
static bool split_alternatives(UdRule*r){
 NDSpan rest={0};
 if(!ud_lead(r->premise,"either",&rest))rest=r->premise;
 const char *begin=rest.a;size_t n=0;
 for(const char*p=begin;p+4<rest.z;p++){
  if(!nd_eq((NDSpan){p,p+4}," or "))continue;
  if(n>=UDC_PARTS-1)return false;
  r->part[n++]=ud_strip((NDSpan){begin,p});begin=p+4;p=begin-1;
 }
 if(!n)return false;
 r->part[n++]=ud_strip((NDSpan){begin,rest.z});
 for(size_t j=0;j<n;j++){
  NDWord w[ND_WORD_LIMIT];
  if(!ud_safe(r->part[j])||nd_words(r->part[j],w,ND_WORD_LIMIT)<3||
     ud_has(r->part[j],ud_str("and"))||ud_has(r->part[j],ud_str("only if")))return false;
  for(size_t i=0;i<j;i++)if(ud_exact(r->part[i],r->part[j]))return false;
 }
 r->parts=n;r->any=true;return true;
}
/* Match a surface marker without losing source byte coordinates.
 * The common Unicode case mapping already belongs to the C runtime.
 * Only marker comparison uses folding; evidence is never rewritten. */
static bool condition_lead(NDSpan s,const char*marker,NDSpan*rest){
 if(!ud_span(s))return false;
 s=nd_trim(s);
 if(ud_lead(s,marker,rest)){
  const char*p=s.a+strlen(marker);
  if(p<s.z&&(chat_uc_flags(chat_uc_next(&p,s.z))&(UC_LETTER|UC_MARK|UC_NUMBER)))return false;
  return true;
 }
 size_t n=strlen(marker);
 bool nonascii=false;
 for(size_t j=0;j<n;j++)if((unsigned char)marker[j]>=128){nonascii=true;break;}
 if(!nonascii)return false;
 const char *m=marker,*end=marker+n,*p=s.a;
 while(m<end&&p<s.z){chat_uc_next(&m,end);chat_uc_next(&p,s.z);}
 if(m!=end)return false;
 if(p<s.z&&nd_char((unsigned char)*p))return false;
 char *a=chat_uc_map(s.a,(size_t)(p-s.a),UC_TO_FOLD);
 char *b=chat_uc_map(marker,n,UC_TO_FOLD);
 bool equal=a&&b&&!strcmp(a,b);free(a);free(b);
 if(equal)*rest=ud_strip((NDSpan){p,s.z});
 return equal;
}
static const char*const condition_starters[]={
 "if","provided that","providing that","on the condition that","si",
 "à condition que","a condición de que","wenn","falls","se",
 "a condizione che","desde que","при условии что","если",NULL
};
static const char*const condition_suffixes[]={
 ", if ",", provided that ",", providing that "," provided that "," providing that ",
 ", si ",", wenn ",", falls ",", se "," à condition que "," a condición de que ",
 " a condizione che "," desde que ",", если "," при условии что ",NULL
};
static bool condition_prefix(NDSpan s,NDSpan*tail){
 for(size_t j=0;condition_starters[j];j++){
  if(!condition_lead(s,condition_starters[j],tail)||!ud_span(*tail))continue;
  /* "se" can be a reflexive/passive clitic rather than a condition. */
  if(!strcmp(condition_starters[j],"se")){
   bool delimiter=false;
   for(const char*p=tail->a;p<tail->z;p++)if(*p==','){delimiter=true;break;}
   if(!delimiter)continue;
  }
  return true;
 }
 return false;
}
/* Report scope independently from proof suitability. An unsupported
 * conditional expression is still not an unconditional assertion. */
static bool condition_suffix(NDSpan s,const char**at,size_t*length,bool*multiple){
 *at=NULL;*length=0;*multiple=false;
 if(!ud_span(s))return false;
 for(const char*p=s.a;p<s.z;p++){
  for(size_t j=0;condition_suffixes[j];j++){
   size_t n=strlen(condition_suffixes[j]);
   if(p==s.a||s.z-p<=(ptrdiff_t)n||!nd_eq((NDSpan){p,p+n},condition_suffixes[j]))continue;
   if(*at){*multiple=true;return true;}
   *at=p;*length=n;p+=n-1;break;
  }
 }
 return *at!=NULL;
}
static bool condition(NDSpan s,UdRule*rule){
 NDSpan tail={0};bool recognized=condition_prefix(s,&tail);
 /* Keep surface order separate from implication direction. Prefix rules
  * admit comma or explicit "then"; postfix rules require a comma or
  * the unambiguous "provided that" connective. Plain embedded "if"
  * (e.g. asking whether) is not interpreted as a sufficient condition. */
 NDSpan premise={0},conclusion={0},rest={0};
 if(recognized){
  const char*comma=NULL;
  for(const char*p=tail.a;p<tail.z;p++)if(*p==','){
   if(comma)return false;
   comma=p;
  }
  if(comma){
   premise=ud_strip((NDSpan){tail.a,comma});
   conclusion=ud_strip((NDSpan){comma+1,tail.z});
  }else{
   const char*boundary=NULL;
   for(const char*p=tail.a;tail.z-p>6;p++){
    if(!nd_eq((NDSpan){p,p+6}," then "))continue;
    if(boundary)return false;
    boundary=p;
   }
   if(!boundary)return false;
   premise=ud_strip((NDSpan){tail.a,boundary});
   conclusion=ud_strip((NDSpan){boundary+6,tail.z});
  }
 }else{
  const char*boundary=NULL;size_t length=0;bool multiple=false;
  if(!condition_suffix(s,&boundary,&length,&multiple)||multiple)return false;
  conclusion=ud_strip((NDSpan){s.a,boundary});
  premise=ud_strip((NDSpan){boundary+length,s.z});
  /* Do not guess at an additional comma-delimited argument. */
  for(const char*p=conclusion.a;p<conclusion.z;p++)if(*p==',')return false;
  for(const char*p=premise.a;p<premise.z;p++)if(*p==',')return false;
 }
 if(ud_lead(conclusion,"then",&rest)&&ud_span(rest))conclusion=rest;
 if(!ud_safe(conclusion)||!ud_span(premise)||ud_exact(premise,conclusion))return false;
 /* A merely necessary condition cannot be used in the sufficient
  * direction. No conversion of an embedded 'only if'. */
 if(ud_has(premise,ud_str("only if"))||ud_has(conclusion,ud_str("only if")))return false;
 rule->premise=premise;rule->conclusion=conclusion;
 if(!ud_safe(premise))return split_alternatives(rule);
 split_premise(rule);return true;
}
/* A parsed rule is a relation between propositions, not an assertion
 * of its conclusion. Export the same parser to the document builder
 * instead of maintaining a second list of language-specific markers. */
bool ud_conditional_statement(NDSpan s){
 NDSpan tail={0};const char*at=NULL;size_t length=0;bool multiple=false;
 return condition_prefix(s,&tail)||condition_suffix(s,&at,&length,&multiple);
}
/* Explicit copular and do-support negation. All other tokens and the
 * lexical verb are preserved; no closed-world denial. */
static bool negates(const Knowledge*k,NDSpan a,NDSpan b){
 NDWord x[ND_WORD_LIMIT],y[ND_WORD_LIMIT];size_t nx=nd_words(a,x,ND_WORD_LIMIT),ny=nd_words(b,y,ND_WORD_LIMIT);
 if(!nx||!ny)return false;
 for(size_t pass=0;pass<2;pass++){
  NDWord*positive=pass?y:x,*negative=pass?x:y;size_t pn=pass?ny:nx,nn=pass?nx:ny;
  for(size_t j=1;j<nn;j++){
   if(strcmp(negative[j].key,"not"))continue;
   if(nn==pn+1&&j<pn&&nd_words_equal(positive,j,negative,j)&&nd_words_equal(positive+j,pn-j,negative+j+1,nn-j-1))return true;
   if(nn==pn+2&&j>=2&&j+1<nn&&ND_IS(negative[j-1].key,"do","does","did")){
    size_t v=j-1;
    if(!nd_words_equal(positive,v,negative,v))continue;
    LexVerbs candidates={0};LexVerb verb={0};
    unsigned f=!strcmp(negative[j-1].key,"did")?LX_PAST:!strcmp(negative[j-1].key,"does")?LX_THIRD:LX_BASE;
    if(!lexical_verbs(k,positive[v].key,&candidates)||!lexical_select(&candidates,f,negative[j+1].key,&verb))continue;
    bool tail=pn==v+1?nn==j+2:nd_words_equal(positive+v+1,pn-v-1,negative+j+2,nn-j-2);
    if(tail)return true;
   }
  }
 }
 return false;
}
static bool contradicted(const UdDoc*d,NDSpan s){
 for(size_t j=0;j<d->n;j++)if(d->v[j].safe&&negates(d->k,d->v[j].content,s))return true;
 return false;
}
static bool support_add(UdSupport*p,size_t unit){
 if(p->n>=UDC_CAP)return false;
 for(size_t j=0;j<p->n;j++)if(p->unit[j]==unit)return false;
 p->unit[p->n++]=unit;return true;
}
static bool support_has(const UdSupport*p,size_t unit){
 for(size_t j=0;j<p->n;j++)if(p->unit[j]==unit)return true;
 return false;
}
/* Prove a separate antecedent from an exact source fact or recursively
 * from explicitly sufficient rules. All coordinates are restricted to the
 * anchor paragraph. Reserved rules exclude self-support and cycles.
 * Proof units are accumulated transactionally: a failed branch cannot
 * leave evidence in the successful one. */
static bool prove(const UdDoc*d,const UdRules*g,UdSupport*p,NDSpan target,
                  size_t *budget,size_t depth,bool *conflict,bool *active){
 if(!*budget||depth>=UDC_CAP||!ud_safe(target))return false;
 size_t hit=UD_NO;
 for(size_t i=0;i<d->n;i++){
  const UdUnit*u=d->v+i;
  if(!u->safe||u->paragraph!=p->paragraph||
     (!ud_exact(u->content,target)&&!ud_exact(u->raw,target)))continue;
  /* Repeated identical assertions are not contradictory or ambiguous.
   * Preserve the first source coordinate; polarity is checked separately. */
  if(hit==UD_NO)hit=i;
 }
 if(hit!=UD_NO){
  if(!support_has(p,hit)&&!support_add(p,hit))return false;
  if(contradicted(d,target))*conflict=true;
  return true;
 }
 bool have_conflict=false;UdSupport conflicting_proof={0};
 for(size_t j=0;j<g->n&&*budget;j++){
  const UdRule*x=g->rule+j;
  if(d->v[x->unit].paragraph!=p->paragraph||
     active[x->unit]||!ud_exact(x->conclusion,target))continue;
  --*budget;
  size_t saved=p->n;
  if(!support_has(p,x->unit)&&!support_add(p,x->unit))continue;
  active[x->unit]=true;
  size_t base=p->n;
  bool bad=false,ok=false;
  if(!x->parts)ok=prove(d,g,p,x->premise,budget,depth+1,&bad,active);
  else if(x->any){
   bool conflicting=false;size_t conflict_units[UDC_CAP],conflict_n=0;
   for(size_t a=0;a<x->parts&&*budget;a++){
    p->n=base;bad=false;
    if(!prove(d,g,p,x->part[a],budget,depth+1,&bad,active))continue;
    if(!bad){ok=true;break;}
    if(!conflicting){conflicting=true;conflict_n=p->n;memcpy(conflict_units,p->unit,p->n*sizeof *p->unit);}
   }
   if(!ok&&conflicting){p->n=conflict_n;memcpy(p->unit,conflict_units,conflict_n*sizeof *p->unit);bad=ok=true;}
  }else{
   ok=true;
   for(size_t a=0;a<x->parts&&ok;a++)
    ok=prove(d,g,p,x->part[a],budget,depth+1,&bad,active);
  }
  active[x->unit]=false;
  if(ok){
   if(!bad&&!contradicted(d,target))return true;
   if(!have_conflict){conflicting_proof=*p;have_conflict=true;}
  }
  p->n=saved;
 }
 if(have_conflict&&*budget){*p=conflicting_proof;*conflict=true;return true;}
 return false;
}
/* The queried proposition must be an actual operand of the chosen
 * rule. Independent auxiliary proofs do not become unrelated answers. */
static bool match_premise(const UdDoc*d,const UdRules*g,const UdRule*x,
                          UdSupport*p,NDSpan current,size_t*budget,bool*conflict){
 *conflict=false;
 if(ud_exact(current,x->premise))return true;
 if(x->parts<2)return false;
 size_t active=UD_NO;
 for(size_t j=0;j<x->parts;j++)if(ud_exact(current,x->part[j]))active=j;
 if(active==UD_NO)return false;
 if(x->any)return true;
 bool reserved[UD_MAX]={0};reserved[x->unit]=true;
 for(size_t j=0;j<x->parts;j++)if(j!=active&&
    !prove(d,g,p,x->part[j],budget,0,conflict,reserved))return false;
 return true;
}
static bool emit(const UdDoc*d,const UdSupport*p,NDSpan conclusion,UdResult*r){
 bool included[UD_MAX]={0};for(size_t j=0;j<p->n;j++)included[p->unit[j]]=true;
 ChatBuf proof={0};char*value=nd_slice(conclusion);bool ok=value!=NULL;
 for(size_t j=0;j<d->n&&ok;j++)if(included[j])ok=ud_join(&proof,d->v[j].raw);
 if(ok)ok=ud_offer(r,d,value,proof.s,"明示十分条件と成立根拠の連鎖",false);
 free(value);free(proof.s);return ok;
}
static bool solve(const UdDoc*d,const UdRules*g,UdSupport*p,NDSpan s,bool terminal,size_t steps,size_t *budget,NDSpan *path,UdResult*r){
 bool seen=false;
 if(steps>=UDC_CAP)return true;
 path[steps]=s;
 for(size_t j=0;j<g->n&&!r->conflict;j++){
  const UdRule*x=g->rule+j;
  if(d->v[x->unit].paragraph!=p->paragraph||support_has(p,x->unit))continue;
  size_t saved=p->n;bool conflict=false;
  if(!support_add(p,x->unit)||!match_premise(d,g,x,p,s,budget,&conflict)){p->n=saved;continue;}
  seen=true;
  /* Exhaustion means incomplete observation, not a proved terminal node. */
  if(!*budget){p->n=saved;return true;}
  --*budget;
  if(conflict||contradicted(d,x->conclusion)){r->conflict=true;p->n=saved;break;}
  bool cycle=false;
  if(terminal)for(size_t a=0;a<=steps;a++)if(ud_exact(path[a],x->conclusion)){cycle=true;break;}
  bool ok=cycle?true:terminal?solve(d,g,p,x->conclusion,true,steps+1,budget,path,r):emit(d,p,x->conclusion,r);
  p->n=saved;if(!ok)return false;
 }
 if(terminal&&!seen&&steps>=2&&!r->conflict&&*budget)return emit(d,p,s,r);
 return true;
}
/* A polar request is normalized by matching a full proposition, not a
 * keyword or a presumed noun. Source and query auxiliaries, subject,
 * finite-verb inflection, explicit negation and all arguments must align.
 * This is a projection of a source proposition, not generation of a fact. */
typedef struct {NDSpan proposition;bool polar,explicit;} UdTruthQuery;
static bool condition_question(const char*q,NDSpan*anchor,bool*terminal){
 NDSpan s=ud_str(q);*anchor=(NDSpan){0};*terminal=false;
 static const char*const chain[]={"what ultimately follows from","what can finally be concluded from","what is the final conclusion from",NULL};
 static const char*const direct[]={"what follows from","what can be concluded from","what does this imply","what does that imply",
 "what follows if","what can be concluded if","qué se deduce de","¿qué se deduce de",
 "que peut-on conclure de","was folgt aus","o que decorre de","cosa segue da","что следует из",NULL};
 for(size_t j=0;chain[j];j++)if(condition_lead(s,chain[j],anchor)){*terminal=true;return true;}
 for(size_t j=0;direct[j];j++)if(condition_lead(s,direct[j],anchor))return true;
 return false;
}
static UdTruthQuery truth_query(const char*q){
 UdTruthQuery r={0};NDSpan s=ud_str(q);
 static const char*const explicit[]={"can it be concluded that","can we conclude that","does it follow that",
 "is it true that","is it established that","is it entailed that","can one infer that","can we infer that",NULL};
 for(size_t j=0;explicit[j];j++)if(ud_lead(s,explicit[j],&r.proposition)){
  r.polar=ud_safe(r.proposition);r.explicit=true;return r;
 }
 r.polar=nd_polar(q)&&!nd_reference(q);
 r.proposition=ud_strip(s);return r;
}
/* A request for the stated sufficient condition is a projection of
 * the rule relation, not converse inference and not a claim of necessity. */
static bool condition_projection_question(const char*q,NDSpan*target,bool*plural){
 NDSpan s=ud_str(q);*target=(NDSpan){0};*plural=false;
 static const char*const one[]={
  "what condition is sufficient for","which condition is sufficient for",
  "what is a sufficient condition for","under what stated condition would",
  "quelle condition suffit pour","welche bedingung genügt für",
  "qué condición es suficiente para","¿qué condición es suficiente para",NULL
 };
 static const char*const many[]={
  "what conditions are sufficient for","which conditions are sufficient for",
  "list the stated sufficient conditions for","quelles conditions suffisent pour",
  "welche bedingungen genügen für","qué condiciones son suficientes para",
  "¿qué condiciones son suficientes para",NULL
 };
 for(size_t j=0;one[j];j++)if(condition_lead(s,one[j],target)&&ud_span(*target))return true;
 for(size_t j=0;many[j];j++)if(condition_lead(s,many[j],target)&&ud_span(*target)){*plural=true;return true;}
 return false;
}
bool ud_condition_request(const char*q){
 NDSpan anchor={0};bool terminal=false;
 return condition_projection_question(q,&anchor,&terminal)||
        condition_question(q,&anchor,&terminal)||truth_query(q).polar;
}
/* Each returned operand is the full original antecedent, including
 * conjunction or disjunction. Separate rules remain separate. Repeated
 * identical rules do not create fictitious extra alternatives. */
static bool condition_projection(const UdDoc*d,NDSpan target,bool plural,UdResult*r){
 NDSpan seen[UDC_CAP];size_t n=0;ChatBuf value={0},proof={0};bool ok=true,complete=true;
 for(size_t j=0;j<d->n&&ok;j++){
  UdRule x={0};
  if(!condition(d->v[j].raw,&x)||!ud_exact(x.conclusion,target))continue;
  bool duplicate=false;
  for(size_t a=0;a<n;a++)if(ud_exact(seen[a],x.premise)){duplicate=true;break;}
  if(duplicate)continue;
  if(n==UDC_CAP){complete=false;break;}
  if(!plural&&n){complete=false;break;}
  seen[n++]=x.premise;
  ok=(!value.n||cb_add(&value,"\n"))&&cb_addn(&value,x.premise.a,(size_t)(x.premise.z-x.premise.a))&&
     ud_join(&proof,d->v[j].raw);
 }
 if(ok&&complete&&n)ok=ud_offer(r,d,value.s,proof.s,"明示十分条件の原文射影",false);
 free(value.s);free(proof.s);return ok;
}
/* Repeated assertions can support the same rule in the same scope.
 * Distinct paragraph scopes still cannot be silently collapsed. */
static size_t condition_anchor(const UdDoc*d,NDSpan anchor){
 size_t hit=UD_NO;
 for(size_t j=0;j<d->n;j++){
  const UdUnit*u=d->v+j;
  if(!u->safe||(!ud_exact(u->raw,anchor)&&!ud_exact(u->content,anchor)))continue;
  if(hit!=UD_NO&&d->v[hit].paragraph!=u->paragraph)return UD_NO;
  if(hit==UD_NO)hit=j;
 }
 return hit;
}
static bool equal_words(const NDWord*a,size_t n,const NDWord*b,size_t m){
 return n==m&&(!n||nd_words_equal(a,n,b,m));
}
static bool simple_words(NDSpan s,const NDWord*w,size_t n){
 if(!n||w[0].s.a!=s.a||w[n-1].s.z!=s.z)return false;
 for(size_t j=1;j<n;j++)for(const char*p=w[j-1].s.z;p<w[j].s.a;p++)
  if(!isspace((unsigned char)*p))return false;
 return true;
}
static bool not_at(const NDWord*w,size_t n,size_t i){return i<n&&!strcmp(w[i].key,"not");}
static bool match_truth(const Knowledge*k,NDSpan clause,const UdTruthQuery*q,bool*same){
 *same=false;
 if(!q->polar||!ud_safe(clause))return false;
 if(q->explicit){
  if(ud_exact(clause,q->proposition)){*same=true;return true;}
  return negates(k,clause,q->proposition);
 }
 NDWord a[ND_WORD_LIMIT],b[ND_WORD_LIMIT];
 NDSpan c=ud_strip(clause),v=q->proposition;
 size_t na=nd_words(c,a,ND_WORD_LIMIT),nb=nd_words(v,b,ND_WORD_LIMIT);
 if(na<2||nb<2||!simple_words(c,a,na)||!simple_words(v,b,nb))return false;
 bool do_support=ND_IS(b[0].key,"do","does","did");
 bool aux=ND_IS(b[0].key,"is","are","am","was","were","has","have","had","will","can","must","should");
 if(!do_support&&!aux)return false;
 size_t matches=0;bool polarity=false;
 for(size_t j=1;j<na&&j<nb;j++){
  if(!equal_words(a,j,b+1,j))continue;
  size_t qa=j+1,sa=j+1;
  bool qneg=not_at(b,nb,qa),sneg=false;
  if(qneg)qa++;
  if(!strcmp(a[j].key,b[0].key)){
   sneg=not_at(a,na,sa);if(sneg)sa++;
   if(sa>=na||qa>=nb||!equal_words(a+sa,na-sa,b+qa,nb-qa))continue;
  }else if(do_support){
   /* Do-support adds tense/agreement, not a new source action. */
   if(qa>=nb)continue;
   LexVerbs verbs={0};LexVerb verb={0};
   unsigned form=!strcmp(b[0].key,"did")?LX_PAST:!strcmp(b[0].key,"does")?LX_THIRD:LX_BASE;
   if(!lexical_verbs(k,a[j].key,&verbs)||!lexical_select(&verbs,form,b[qa].key,&verb))continue;
   if(!equal_words(a+sa,na-sa,b+qa+1,nb-qa-1))continue;
  }else continue;
  matches++;polarity=sneg==qneg;
 }
 if(matches!=1)return false;
 *same=polarity;return true;
}
static bool emit_truth(const UdDoc*d,const UdSupport*p,bool same,UdResult*r){
 bool included[UD_MAX]={0};for(size_t j=0;j<p->n;j++)included[p->unit[j]]=true;
 ChatBuf proof={0};bool ok=p->n>0;
 for(size_t j=0;j<d->n&&ok;j++)if(included[j])ok=ud_join(&proof,d->v[j].raw);
 if(ok)ok=ud_offer(r,d,same?"一致":"矛盾",proof.s,"明示十分条件と命題の正否",true);
 free(proof.s);return ok;
}
/* A rule conclusion may be queried even though it is not asserted as an
 * independent sentence. Derive each polarity from a complete support DAG.
 * No proof is unknown, not false; direct and derived opposite observations
 * conflict. Each derivation remains in its own source paragraph. */
static bool truth_owned(const UdDoc*d,const UdTruthQuery*q,UdResult*r,bool*scope){
 if(!q->polar)return true;
 UdRules rules={0};
 for(size_t j=0;j<d->n;j++){
  UdRule x={0};if(!condition(d->v[j].raw,&x))continue;
  bool same=false;
  if(match_truth(d->k,x.conclusion,q,&same))*scope=true;
  if(rules.n==UDC_CAP)return true;
  x.unit=j;rules.rule[rules.n++]=x;
 }
 if(!*scope)return true;
 size_t budget=4096;
 /* Inspect actual source assertions of either sign before deriving. */
 for(size_t j=0;j<d->n&&!r->conflict;j++){
  bool same=false;
  if(!d->v[j].safe||!match_truth(d->k,d->v[j].content,q,&same))continue;
  UdSupport p={.unit={j},.n=1,.paragraph=d->v[j].paragraph};
  if(!emit_truth(d,&p,same,r))return false;
 }
 for(size_t j=0;j<rules.n&&!r->conflict&&budget;j++){
  const UdRule*x=rules.rule+j;bool same=false;
  if(!match_truth(d->k,x->conclusion,q,&same))continue;
  size_t paragraph=d->v[x->unit].paragraph;bool duplicate=false;
  for(size_t a=0;a<j;a++)if(d->v[rules.rule[a].unit].paragraph==paragraph&&
     ud_exact(rules.rule[a].conclusion,x->conclusion)){duplicate=true;break;}
  if(duplicate)continue;
  UdSupport p={.paragraph=paragraph};bool active[UD_MAX]={0},conflict=false;
  if(!prove(d,&rules,&p,x->conclusion,&budget,0,&conflict,active))continue;
  if(conflict){r->conflict=true;break;}
  if(!emit_truth(d,&p,same,r))return false;
 }
 if(!budget&&!r->conflict){free(r->value);free(r->proof);r->value=r->proof=NULL;r->polar=false;}
 if(r->conflict){free(r->value);free(r->proof);r->value=r->proof=NULL;r->polar=false;}
 return true;
}
bool ud_conditions_owned(const UdDoc*d,const char*q,UdResult*r,bool *scope){
 *scope=false;
 NDSpan anchor={0};bool terminal=false;
 if(condition_projection_question(q,&anchor,&terminal)){
  *scope=true;return condition_projection(d,anchor,terminal,r);
 }
 if(!condition_question(q,&anchor,&terminal)){
  UdTruthQuery truth=truth_query(q);return truth_owned(d,&truth,r,scope);
 }
 size_t at=UD_NO;
 if(!ud_span(anchor)||ud_exact(anchor,ud_str("this"))||ud_exact(anchor,ud_str("that")))at=ud_history_anchor(d);
 else at=condition_anchor(d,anchor);
 NDSpan requested=at!=UD_NO?d->v[at].content:anchor;
 UdRules rules={0};
 for(size_t j=0;j<d->n;j++){
  UdRule x={0};if(!condition(d->v[j].raw,&x))continue;
  bool relevant=ud_span(requested)&&(ud_exact(requested,x.premise)||ud_exact(requested,x.conclusion));
  for(size_t a=0;!relevant&&a<x.parts;a++)relevant=ud_exact(requested,x.part[a]);
  if(relevant&&(at==UD_NO||d->v[j].paragraph==d->v[at].paragraph))*scope=true;
  if(rules.n<UDC_CAP){x.unit=j;rules.rule[rules.n++]=x;}
  else { /* Do not derive against an incomplete rule collection. */
   return true;
  }
 }
 if(!rules.n||at==UD_NO||!d->v[at].safe)return true;
 UdSupport p={.unit={at},.n=1,.paragraph=d->v[at].paragraph};
 size_t budget=4096;NDSpan path[UDC_CAP];
 if(contradicted(d,d->v[at].content)){
  /* Conflict is relevant only to a rule with the remaining antecedents
   * independently established in its source scope. */
  for(size_t j=0;j<rules.n;j++){
   if(d->v[rules.rule[j].unit].paragraph!=d->v[at].paragraph)continue;
   bool conflict=false;p.n=1;
   if(support_add(&p,rules.rule[j].unit)&&match_premise(d,&rules,&rules.rule[j],&p,d->v[at].content,&budget,&conflict)){r->conflict=true;break;}
  }
  return true;
 }
 bool ok=solve(d,&rules,&p,d->v[at].content,terminal,0,&budget,path,r);
 if(ok&&!budget&&!r->conflict){free(r->value);free(r->proof);r->value=r->proof=NULL;}
 return ok;
}

bool ud_conditions(const UdDoc*d,const char*q,UdResult*r){
 bool scope=false;return ud_conditions_owned(d,q,r,&scope);
}
