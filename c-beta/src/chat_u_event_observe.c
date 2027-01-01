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
size_t ue_observe(const UETokens*t,UEFrame*out,size_t cap){if(t->bad||t->quotation||t->question||t->n<2||!cap)return 0;size_t n=0;UESpan all={0,t->n};
 if(ue_unasserted(t,all))return 0;
 n=ue_observe_relative(t,out,cap);if(n)return n;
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
