/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_event.h"
/* Gap projection consumes all specified roles, tense/scope, and predicate
 * identity. A missing role cannot support a negative statement. */
static bool time_equal(UETense a,UETense b){return a==UE_ANY||b==UE_ANY||a==b;}
/* An unresolved dialogue/document pronoun is not an entity identifier.
 * Identical pronoun spelling in query and source cannot prove coreference. */
static bool unresolved(const UETokens*t,UESpan s){s=ue_trim(t,s);return ue_span(s)&&ue_at(t,s.a,"i|me|my|mine|we|us|our|ours|you|your|yours|he|him|his|she|her|hers|it|its|they|them|their|theirs|this|that|these|those|someone|somebody|anyone|anybody|everyone|everybody|here|there");}
static bool roles_match(const UETokens*s,const UEFrame*f,const UETokens*q,const UEQuery*r){for(size_t i=0;i<UE_ROLES;i++){if(!ue_span(r->f.slot[i]))continue;if(unresolved(q,r->f.slot[i]))return false;UESpan value=ue_effective_role(s,f,(UERole)i);if(!ue_span(value)||unresolved(s,value)||!ue_term_entails(s,value,q,r->f.slot[i])){if(i!=UE_SUBJECT||!ue_span(f->subject_alias)||!ue_term(s,f->subject_alias,q,r->f.slot[i]))return false;}}return true;}
static const char*number(const char*w){static const char*const map[][2]={{"zero","0"},{"one","1"},{"two","2"},{"three","3"},{"four","4"},{"five","5"},{"six","6"},{"seven","7"},{"eight","8"},{"nine","9"},{"ten","10"},{"eleven","11"},{"twelve","12"},{"thirteen","13"},{"fourteen","14"},{"fifteen","15"},{"sixteen","16"},{"seventeen","17"},{"eighteen","18"},{"nineteen","19"},{"twenty","20"},{"thirty","30"},{"forty","40"},{"fifty","50"},{"sixty","60"},{"seventy","70"},{"eighty","80"},{"ninety","90"},{"hundred","100"},{"thousand","1000"}};for(size_t j=0;j<sizeof map/sizeof*map;j++)if(!strcmp(w,map[j][0]))return map[j][1];return NULL;}
static bool count_matches(const UETokens*t,UESpan s,const UEQuery*q,char**out){s=ue_trim(t,s);if(!ue_amount(t,s))return false;if(!q->qualifier){*out=ue_copy(t,s);return *out!=NULL;}if(s.z-s.a<2)return false;if(strcmp(t->w[s.z-1].k,q->qualifier))return false;/* Quantification is a distinct observed scalar; no sum of repeated claims. */if(s.z-s.a!=2)return false;const char*n=t->w[s.a].k;const char*m=number(n);if(m){*out=chat_dup(m);return *out!=NULL;}for(size_t j=0;n[j];j++)if(!isdigit((unsigned char)n[j]))return false;*out=ue_copy(t,(UESpan){s.a,s.a+1});return *out!=NULL;}
/* A restricted WH gap is not an untyped role. The original text must
 * observe the requested nominal class (or a compatible, explicit time or
 * causal relation). A proper name, capitalization, or spatial role is not
 * evidence of a specific taxon, city, country, profession, etc. */
static bool class_observed(const UETokens*s,UESpan a,const UETokens*q,const UEQuery*r){if(!ue_span(a)||!ue_span(r->type))return false;const char*k=r->qualifier;size_t head=a.z-1;for(size_t j=a.a;j<a.z;j++){if(ue_at(s,j,"toy|fake|artificial|imitation|model|replica|mock|virtual|fictional|imaginary|portrait|statue|picture|photograph|alleged|supposed"))return false;if(j>a.a&&ue_at(s,j,"of")){head=j-1;break;}}
 size_t n=r->type.z-r->type.a;if(head+1>=a.a+n&&ue_term(s,(UESpan){head+1-n,head+1},q,r->type))return true;
 if(n!=1)return false;
 if(r->ask==UE_TIME){if(ue_one(k,"time|date"))return ue_temporal(s,a);if(ue_one(k,"year")){for(size_t j=a.a;j<a.z;j++){const char*w=s->w[j].k;if(strlen(w)==4&&isdigit((unsigned char)w[0])&&isdigit((unsigned char)w[1])&&isdigit((unsigned char)w[2])&&isdigit((unsigned char)w[3]))return true;}return false;}if(ue_one(k,"month"))return ue_at(s,head,"january|february|march|april|may|june|july|august|september|october|november|december");if(ue_one(k,"day"))return ue_at(s,head,"monday|tuesday|wednesday|thursday|friday|saturday|sunday|today|yesterday|tomorrow");if(ue_one(k,"season"))return ue_at(s,head,"spring|summer|autumn|winter|fall");}
 if(ue_one(k,"person|people|individual"))return ue_nominal(s->w[head].k,true)||ue_at(s,head,"man|woman|boy|girl|person|people|individual|child|children|parent|parents|father|mother|brother|sister|teacher|student|doctor|nurse|engineer|scientist|official|officer|artist|worker|friend|minister|manager|director|leader|president|king|queen|captain");
 if(ue_one(k,"place|location"))return ue_at(s,head,"city|town|village|country|place|location|venue|region|state|district|room|building|house|home|shop|store|school|museum|office|station|airport|harbor|harbour|factory|library|park|hall|hotel|island|mountain|valley|river|lake");
 if(ue_one(k,"reason|cause")&&r->ask==UE_CAUSE)return true;
 if(ue_one(k,"means|method|way")&&(r->ask==UE_MANNER||r->ask==UE_INSTRUMENT))return true;
 return false;}
bool ue_project(const UETokens*s,const UEFrame*f,const UETokens*q,const UEQuery*r,char**out){*out=NULL;
 if(f->limited||f->hypothetical||!time_equal(f->tense,r->f.tense)||(!r->open&&!ue_verb_compatible(f->lex,r->f.lex))||!roles_match(s,f,q,r))return true;
 /* 進行相は事象の達成・終点を保証しない。完遂形の要求に
  * 進行中の観測（肯定も否定も）を流用しない。 */
 if(r->f.progress!=f->progress)return true;
 if(r->f.perfect&&!f->perfect&&f->tense!=UE_PAST)return true;
 if(r->polar){if(f->negative){for(size_t i=0;i<UE_ROLES;i++)if(ue_span(r->f.slot[i])&&!ue_term(s,ue_effective_role(s,f,(UERole)i),q,r->f.slot[i]))return true;}*out=chat_dup(f->negative==r->f.negative?"一致":"反証");return *out!=NULL;}
 /* Negated events cannot establish location/time of an affirmative event. */
 if(f->negative!=r->f.negative)return true;
 if(r->open){if(ue_span(f->action)&&!f->passive){*out=ue_copy(s,f->action);return *out!=NULL;}return true;}
 if(r->ask<0||r->ask>=UE_ROLES)return true;
 UESpan x=ue_effective_role(s,f,(UERole)r->ask);
  if(r->ask==UE_MANNER&&!ue_span(x))x=f->slot[UE_INSTRUMENT];
 if(r->ask==UE_CAUSE&&!ue_span(x))x=f->slot[UE_PURPOSE];
 if(r->ask==UE_AMOUNT&&r->count){if(!ue_span(x))x=f->slot[UE_OBJECT];(void)count_matches(s,x,r,out);return true;}
 if(!ue_span(x))return true;
 if(r->spatial&&(r->ask==UE_PLACE||r->ask==UE_DESTINATION||r->ask==UE_ORIGIN)&&!ue_location_explicit(s,x))return true;
 if(r->requires_person&&!ue_person_role(s,x))return true;
 if(ue_span(r->type)&&!class_observed(s,x,q,r)){if(r->ask!=UE_SUBJECT||!class_observed(s,f->subject_alias,q,r))return true;}
 if(r->ask!=UE_CAUSE&&r->ask!=UE_PURPOSE&&ue_at(s,x.a,"he|she|it|they|him|her|them|this|that|these|those|there|here|his|hers|ours|theirs"))return true;
 *out=ue_copy(s,x);return *out!=NULL;}
