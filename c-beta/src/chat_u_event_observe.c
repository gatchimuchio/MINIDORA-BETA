/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_event.h"
/* Ordinary finite-clause observation. Token position alone is not an actor:
 * voice and auxiliaries determine roles. Main clauses of non-assertive or
 * quoted material are not available as established events. */
static bool cop(const char*w){return ue_one(w,"is|am|are|was|were|be|been|being");}
static bool have(const char*w){return ue_one(w,"has|have|had");}
static bool do_aux(const char*w){return ue_one(w,"do|does|did");}
static UETense aux_time(const char*w){if(ue_one(w,"was|were|had|did"))return UE_PAST;if(ue_one(w,"will"))return UE_FUTURE;return UE_PRESENT;}
static bool neg(const char*w){return ue_one(w,"not|never");}
bool ue_parse_subject(const UETokens*t,UESpan s,UEFrame*f){if(!ue_span(s)||s.z>t->n)return false;/* Preserve exact referent; an apposition bounded by two commas does not
 * become part of the subject identity. */for(size_t j=s.a+1;j<s.z;j++)if(ue_gap(t,j,",")){for(size_t k=j+1;k<=s.z;k++)if(k<t->n&&ue_gap(t,k,",")){if(k>=s.z-1&&ue_np(t,(UESpan){s.a,j})&&ue_np(t,(UESpan){j,k})){f->subject_alias=(UESpan){j,k};s.z=j;break;}return false;}break;}
 if(!ue_np(t,s))return false;/* Prevent clause-as-subject accidentally introducing a second actor. */
 for(size_t j=s.a;j<s.z;j++)if(ue_at(t,j,"because|when|after|before|while|as|since|although")||ue_gap(t,j,";:!?"))return false;
 return ue_assign(t,f,f->passive?UE_OBJECT:UE_SUBJECT,s);}
static bool aux_verb(const UETokens*t,size_t a,size_t z,UEFrame*f,size_t*end){if(a>=z)return false;size_t v=a;bool be=false,has=false,aux=false;UETense time=UE_ANY;
 while(v<z){const char*w=t->w[v].k;if(neg(w)){f->negative=true;v++;continue;}if(ue_adverb(w)&&!ue_at(t,v,"today|yesterday|tomorrow|here|there|now|then")){if(!ue_assign(t,f,UE_MANNER,(UESpan){v,v+1}))return false;v++;continue;}if(ue_at(t,v,"will")){time=UE_FUTURE;aux=true;v++;continue;}if(cop(w)){if(time==UE_ANY)time=aux_time(w);be=true;aux=true;v++;continue;}if(have(w)&&v+1<z){UEVerb next={0};if(!ue_verb(t,v+1,&next)||next.form==UE_BASE){if(!ue_at(t,v+1,"not|been")&&!ue_adverb(t->w[v+1].k))break;}if(time==UE_ANY)time=aux_time(w);has=true;aux=true;v++;continue;}if(do_aux(w)){if(time==UE_ANY)time=aux_time(w);aux=true;v++;continue;}break;}
 UEVerb verb={0};if(v>=z||!ue_resolve_verb(t,v,&verb)||verb.end>z||verb.particle>=z)return false;
 if(be){if(verb.form==UE_PROGRESS)f->progress=true;else if(verb.form==UE_PARTICIPLE||verb.form==UE_PRETERITE)f->passive=true;else return false;}
 if(has){if(!be&&verb.form!=UE_PARTICIPLE&&verb.form!=UE_PRETERITE)return false;f->perfect=true;}
 if(!aux&&(verb.form==UE_PARTICIPLE||verb.form==UE_PROGRESS))return false;
 if(time==UE_ANY){time=verb.form==UE_PRETERITE?UE_PAST:UE_PRESENT;/* Identical preterite/base forms (put, cut, read) leave tense unspecified. */if(verb.form==UE_BASE&&verb.lex->forms){const char*bar=strchr(verb.lex->forms,'|');if(bar&&(size_t)(bar-verb.lex->forms)==strlen(verb.lex->base)&&!memcmp(verb.lex->base,verb.lex->forms,(size_t)(bar-verb.lex->forms)))time=UE_ANY;}}
 f->lex=verb.lex;f->particle=verb.particle;f->tense=time;f->action=(UESpan){a,z};*end=verb.end;return true;}
static bool forepart(const UETokens*t,UESpan s,UEFrame*f,size_t*start){size_t a=s.a;if(ue_at(t,a,"in|on|at|during|after|before")||ue_at(t,a,"yesterday|today|tomorrow|tonight")){for(size_t j=a+1;j<s.z;j++)if(ue_gap(t,j,",")){size_t from=a+1;if(ue_at(t,a,"yesterday|today|tomorrow|tonight"))from=a;UESpan x={from,j};if(!ue_temporal(t,x))return false;ue_assign(t,f,UE_TIME,x);*start=j;return true;}}*start=a;return true;}
bool ue_observe_clause(const UETokens*t,UESpan s,UEFrame*out){if(!ue_span(s)||s.z-s.a<2||ue_unasserted(t,s))return false;UEFrame prefix={.proof=s};size_t a=s.a;if(!forepart(t,s,&prefix,&a))return false;
 for(size_t v=a+1;v<s.z;v++){if(ue_at(t,v,"and|or|but|who|which|that"))continue;UEFrame f=prefix;size_t arguments=0;if(!aux_verb(t,v,s.z,&f,&arguments))continue;if(!ue_parse_subject(t,(UESpan){a,v},&f))continue;
 if(f.particle){if(!ue_arguments(t,&f,arguments,f.particle,false,NULL)||!ue_arguments(t,&f,f.particle+1,s.z,false,NULL))continue;}else if(!ue_arguments(t,&f,arguments,s.z,false,NULL))continue;
 /* A bare past form adjacent to a subject must not consume an omitted
  * main verb as part of a nominal phrase. Reject nested finite sequences. */
 UESpan obj=f.slot[UE_OBJECT];for(size_t k=obj.a+1;ue_span(obj)&&k<obj.z;k++)if(!f.passive&&ue_at(t,k,"who|which|that")){f.limited=true;break;}
 if(f.limited)continue;
 if(!f.passive&&!ue_span(f.slot[UE_SUBJECT]))continue;
 if(ue_span(f.slot[UE_SUBJECT])&&ue_span(f.slot[UE_OBJECT])&&ue_term(t,f.slot[UE_SUBJECT],t,f.slot[UE_OBJECT]))continue;
 *out=f;return true;}
 return false;}
/* 連鎖的な連言: complete, independently asserted event coordinates.
 * A shared actor is carried only from an affirmative, active finite
 * clause. It is not a license to propagate negation, modality, an object,
 * or an adjunct. The inherited actor remains at its original byte span.
 * Search is bounded and only an entirely parsed chain may be published. */
#define UE_COORD_BUDGET 4096u
/* 継承候補は明示主体とは別の生成条件を持つ。
 * 作用語から始まる有限節では、後続名詞を述語へ誤変換して
 * 「wrote a」を主体にしてはならない。原文座標はそのまま保つ。 */
static bool coord_inherited(const UETokens*t,size_t a,size_t z,const UEFrame*prior,UEFrame*out){
 if(!prior||prior->negative||prior->passive||!ue_span(prior->slot[UE_SUBJECT]))return false;
 if(t->w[a].name||ue_at(t,a,"the|a|an|my|your|his|her|its|our|their|this|that|these|those"))return false;
 UEFrame f={.proof={prior->proof.a,z}};
 size_t end=0;
 if(!aux_verb(t,a,z,&f,&end)||f.passive||f.negative||end>z)return false;
 if(f.tense!=prior->tense&&f.tense!=UE_ANY&&prior->tense!=UE_ANY)return false;
 f.slot[UE_SUBJECT]=prior->slot[UE_SUBJECT];
 f.subject_alias=prior->subject_alias;
 if(f.particle){
  if(!ue_arguments(t,&f,end,f.particle,false,NULL)||!ue_arguments(t,&f,f.particle+1,z,false,NULL))return false;
 }else if(!ue_arguments(t,&f,end,z,false,NULL))return false;
 if(f.limited)return false;
 *out=f;return true;
}
static bool coord_piece(const UETokens*t,size_t a,size_t z,const UEFrame*prior,UEFrame*out){
 if(z<=a)return false;
 /* 分離動詞の探索が別節の particle を拾わないよう、探索上限を
  * 当該節末に制限する。格と根拠の座標は元の配列添字を維持。 */
 UETokens bounded=*t;
 bounded.n=z;
 const UETokens*v=&bounded;
 UEVerb first={0};
 bool verb_start=!v->w[a].name&&
  (ue_at(v,a,"will|has|have|had|is|am|are|was|were|do|does|did")||
   (ue_resolve_verb(v,a,&first)&&first.form!=UE_BASE&&first.form!=UE_PROGRESS));
 if(prior&&verb_start)return coord_inherited(v,a,z,prior,out);
 UEFrame f={0};
 if(ue_observe_clause(v,(UESpan){a,z},&f)){
  UESpan subject=f.slot[f.passive?UE_OBJECT:UE_SUBJECT];
  for(size_t j=subject.a;j<subject.z;j++){
   if(ue_at(v,j,"and|but")||ue_gap(v,j,";:!?"))return false;
  }
  *out=f;return true;
 }
 return coord_inherited(v,a,z,prior,out);
}
static bool coord_chain(const UETokens*t,size_t a,UEFrame*frames,size_t depth,size_t cap,
                        size_t*budget,size_t*count,bool comma_series){
 if(depth==cap||!*budget||a>=t->n)return false;
 (*budget)--;
 /* Try the first possible boundary first. Later boundaries remain
  * available, so an NP-internal conjunction need not split a clause. */
 for(size_t z=a+1;z<=t->n&&*budget;z++){
  bool conjunction=z<t->n&&ue_at(t,z,"and|but");
  bool comma=z<t->n&&comma_series&&!conjunction&&ue_gap(t,z,",");
  /* 数値内部の桁区切りと節区切りは別。 */
  if(comma&&t->w[z-1].num&&t->w[z].num)comma=false;
  if(z<t->n&&!conjunction&&!comma)continue;
  if(conjunction&&z+1==t->n)continue;
  if(z==t->n&&depth<2)continue;
  UEFrame f={0};
  (*budget)--;
  if(!coord_piece(t,a,z,depth?frames+depth-1:NULL,&f))continue;
  frames[depth]=f;
  if(z==t->n){*count=depth+1;return true;}
  if(coord_chain(t,z+(conjunction?1u:0u),frames,depth+1,cap,budget,count,comma_series))return true;
 }
 return false;
}
static size_t coord_observe(const UETokens*t,UEFrame*out,size_t cap){
 size_t joints=0,commas=0;
 for(size_t i=0;i<t->n;i++){
  if(ue_at(t,i,"and|but"))joints++;
  else if(ue_gap(t,i,",")&&!(t->w[i-1].num&&t->w[i].num))commas++;
  /* These markers introduce alternative, embedded or conditional scope.
   * Leave their analysis to the already existing dedicated providers. */
  if(ue_at(t,i,"or|nor|either|neither|because|due|although|while|who|which|that"))return 0;
 }
 if(!joints||joints+commas<2||cap<3)return 0;
 size_t budget=UE_COORD_BUDGET,n=0;
 UEFrame frames[UE_MAX_FRAMES];
 if(cap>UE_MAX_FRAMES)cap=UE_MAX_FRAMES;
 bool complete=joints>=2&&coord_chain(t,0,frames,0,cap,&budget,&n,false);
 if(!complete&&commas&&budget)complete=coord_chain(t,0,frames,0,cap,&budget,&n,true);
 if(!complete)return 0;
 for(size_t j=0;j<n;j++)frames[j].complete_chain=true;
 memcpy(out,frames,n*sizeof *out);return n;
}
size_t ue_observe(const UETokens*t,UEFrame*out,size_t cap){if(t->bad||t->quotation||t->question||t->n<2||!cap)return 0;size_t n=0;UESpan all={0,t->n};
 if(ue_unasserted(t,all))return 0;
 n=ue_observe_relative(t,out,cap);if(n)return n;
 n=coord_observe(t,out,cap);if(n)return n;
 /* Explicit independently asserted coordination. Do not split noun lists,
  * disjunction, conditional clauses, or quote subclauses. */size_t start=0;
 for(size_t j=1;j<t->n&&n<cap;j++){if(!ue_at(t,j,"and|but"))continue;size_t b=j+1;if(b>=t->n)continue;UEFrame left={0},right={0};if(!ue_observe_clause(t,(UESpan){start,j},&left))continue;
 bool whole=ue_observe_clause(t,(UESpan){b,t->n},&right);size_t args=0;
 if(!whole&&ue_span(left.slot[UE_SUBJECT])&&!left.passive){right=(UEFrame){.proof=all};if(aux_verb(t,b,t->n,&right,&args)&&!right.passive){right.slot[UE_SUBJECT]=left.slot[UE_SUBJECT];whole=ue_arguments(t,&right,args,t->n,false,NULL);}}
 if(whole){out[n++]=left;if(n<cap)out[n++]=right;return n;}
 }
 UEFrame f={0};if(ue_observe_clause(t,all,&f))out[n++]=f;
 /* Nominalized event structures supply additional independently explicit
  * observations. A relation in a subject NP is not inherited by arbitrary
  * verbal objects. */if(n<cap)n+=ue_observe_nominal(t,all,out+n,cap-n);
 return n;}
