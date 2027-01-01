/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_event.h"
/* Relative clause reconstruction: a detachable relative clause contributes
 * its own event and the main clause still uses its original antecedent.
 * Synthetic grammar input is never copied as evidence; every derived role
 * maps to a contiguous original token coordinate and whole-sentence proof. */
typedef struct {UETokens t;size_t origin[UE_MAX_TOKENS];} RelInput;
static bool add(RelInput*r,const UETokens*t,UESpan s){if(s.z>t->n||s.a>s.z||s.z-s.a+r->t.n>UE_MAX_TOKENS)return false;for(size_t j=s.a;j<s.z;j++){r->origin[r->t.n]=j;r->t.w[r->t.n++]=t->w[j];}return true;}
static bool remap(UESpan*s,const RelInput*r){if(!ue_span(*s))return true;if(s->z>r->t.n)return false;size_t a=r->origin[s->a],z=r->origin[s->z-1]+1;if(z-a!=s->z-s->a)return false;for(size_t i=s->a;i<s->z;i++)if(r->origin[i]!=a+i-s->a)return false;*s=(UESpan){a,z};return true;}
static bool frame(RelInput*r,UEFrame*out,const UETokens*original){if(!ue_observe_clause(&r->t,(UESpan){0,r->t.n},out))return false;for(size_t j=0;j<UE_ROLES;j++)if(!remap(out->slot+j,r))return false;if(!remap(&out->subject_alias,r))return false;if(!remap(&out->action,r))out->action=(UESpan){0,0};out->proof=(UESpan){0,original->n};return true;}
static bool finite(const UETokens*t,size_t j){if(ue_at(t,j,"is|am|are|was|were|has|have|had|do|does|did|will|not|never"))return true;UEVerb v={0};return ue_verb(t,j,&v)&&v.form!=UE_PARTICIPLE&&v.form!=UE_PROGRESS;}
static bool antecedent(const UETokens*t,UESpan a){if(!ue_np(t,a)||a.z-a.a>12)return false;for(size_t j=a.a+1;j<a.z;j++){UEVerb v={0};if(ue_verb(t,j,&v)&&(v.form==UE_PRETERITE||v.form==UE_THIRD||v.form==UE_PROGRESS||v.form==UE_PARTICIPLE))return false;}return true;}
static bool relative(const UETokens*t,UESpan a,UESpan b,UEFrame*f){if(!ue_span(a)||!ue_span(b))return false;RelInput r={0};if(finite(t,b.a)){if(!add(&r,t,a)||!add(&r,t,b)||!frame(&r,f,t))return false;return ue_span(f->slot[UE_SUBJECT])||ue_span(f->slot[UE_OBJECT]);}
 if(!add(&r,t,b)||!frame(&r,f,t)||f->passive||ue_span(f->slot[UE_OBJECT])||(f->lex->traits&UE_INTRANS)||!ue_span(f->slot[UE_SUBJECT]))return false;
 f->slot[UE_OBJECT]=a;return true;}
static bool main_clause(const UETokens*t,UESpan a,UESpan b,UEFrame*f){RelInput r={0};return ue_span(b)&&add(&r,t,a)&&add(&r,t,b)&&frame(&r,f,t);}
static bool cop_identity(const UETokens*t,UESpan s,UESpan*result){if(s.z<=s.a+1||!ue_at(t,s.a,"is|are|was|were"))return false;UESpan n={s.a+1,s.z};if(!ue_np(t,n)||!ue_person_role(t,n)||!t->w[n.a].name)return false;for(size_t j=n.a;j<n.z;j++)if(!t->w[j].name&&!ue_at(t,j,"of|de|von|van"))return false;*result=n;return true;}
size_t ue_observe_relative(const UETokens*t,UEFrame*out,size_t cap){if(!cap||t->bad||t->quotation||t->n<5||ue_unasserted(t,(UESpan){0,t->n}))return 0;for(size_t i=1;i+2<t->n;i++){if(!ue_at(t,i,"who|whom|which|that"))continue;UESpan anchor={0,i};if(!antecedent(t,anchor))return 0;bool nonrestricted=ue_gap(t,i,",");UEFrame rel={0},main={0};size_t boundary=0;bool has_main=false;
 if(nonrestricted){size_t j=i+2;while(j<t->n&&!ue_gap(t,j,","))j++;if(j>=t->n||!relative(t,anchor,(UESpan){i+1,j},&rel))return 0;boundary=j;has_main=main_clause(t,anchor,(UESpan){j,t->n},&main);}
 else {for(size_t j=i+2;j<t->n;j++){if(!finite(t,j))continue;UEFrame candidate={0},primary={0};if(!relative(t,anchor,(UESpan){i+1,j},&candidate))continue;bool hm=main_clause(t,anchor,(UESpan){j,t->n},&primary);bool cop=ue_at(t,j,"is|am|are|was|were")&&ue_np(t,(UESpan){j+1,t->n});if(!hm&&!cop)continue;if(boundary)return 0;boundary=j;rel=candidate;main=primary;has_main=hm;}}
 if(!boundary)return 0;
 /* The identity of an explicitly described person may be provided by a
  * naming copula. The type phrase remains an alias, not a second actor. */
 if(ue_span(rel.slot[UE_SUBJECT])&&ue_term(t,rel.slot[UE_SUBJECT],t,anchor)){UESpan named={0};if(cop_identity(t,(UESpan){boundary,t->n},&named)){rel.subject_alias=anchor;rel.slot[UE_SUBJECT]=named;}}
 out[0]=rel;if(has_main&&cap>1){out[1]=main;return 2;}return 1;}
 return 0;}
