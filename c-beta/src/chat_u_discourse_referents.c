/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_discourse_private.h"
#include "chat_exp5_ref_private.h"
#define UR_CAP 24u
typedef struct {char*value;ECType type;unsigned gender;bool explicit_actor,adopted;} UdReferent;
typedef struct {UdReferent v[UR_CAP];size_t n;bool ambiguous;} UdReferents;
static void refs_free(UdReferents*s){for(size_t j=0;j<s->n;j++)free(s->v[j].value);}
static const char*bare(const char*s){
 static const char*const p[]={"from ","to ","in ","on ","at ","with ","by ","for ","of ","into ","near ",NULL};
 for(size_t j=0;p[j];j++)if(strlen(s)>strlen(p[j])&&nd_prefix(nd_text(s),p[j]))return s+strlen(p[j]);
 return s;
}
static bool literal(const UdDoc*d,size_t at,const char*s){
 return ud_has(d->v[at].content,ud_str(s))||ec_literal(d->v[at].content,ud_str(s));
}
static bool refs_add(const UdDoc*d,size_t at,UdReferents*r,const char*s,bool subject,bool adopted,bool person){
 if(!s||!*s)return true;
 s=bare(s);
 if(strlen(s)>160||nd_reference(s)||!literal(d,at,s))return true;
 R5Entity e=r5_entity(d->k,ud_str(s),d->v[at].raw);
 if(!e.valid)return true;
 if(person)e.type=EC_HUMAN;
 for(size_t j=0;j<r->n;j++)if(hm_same(r->v[j].value,s)){
  UdReferent*v=r->v+j;
  if(e.type!=EC_UNKNOWN&&v->type!=EC_UNKNOWN&&e.type!=v->type){r->ambiguous=true;return true;}
  if(v->type==EC_UNKNOWN)v->type=e.type;
  if(v->gender&&e.gender&&v->gender!=e.gender)r->ambiguous=true;
  if(!v->gender)v->gender=e.gender;
  v->explicit_actor|=subject;v->adopted|=adopted;return true;
 }
 if(r->n==UR_CAP){r->ambiguous=true;return true;}
 UdReferent*v=r->v+r->n++;*v=(UdReferent){chat_dup(s),e.type,e.gender,subject,adopted};return v->value!=NULL;
}
static bool observe(const UdDoc*d,size_t at,UdReferents*r){
 const ReadIndex*i=d->index;NDWord q[ND_WORD_LIMIT];size_t n=nd_words(ud_str(i->recent_question),q,ND_WORD_LIMIT);
 if(!n)return true;
 bool who=ND_IS(q[0].key,"who","whom","whose");
 bool ok=refs_add(d,at,r,i->recent_answer,false,true,who);
 char*text=nd_slice(d->v[at].raw);if(!text)return false;
 DocGraph*g=NULL;HmGraph m={.body=text};
 if(ok)ok=doc_graph_build_observed(d->k,text,&g)&&hm_observe_docgraph(g,&m);
 if(m.limited)r->ambiguous=true;
 for(size_t j=0;j<m.n&&ok;j++){
  const HmFrame*f=m.v+j;
  if(f->scope!=HM_ASSERT||f->speech||f->modal||f->qualifier||f->derived)continue;
  /* Distinguish possible human/thing referents from adjunct quantities
   * and whole events. The source proposition has the only authority. */
  const HmRole roles[]={HM_SUBJECT,HM_OBJECT,HM_RECIPIENT,HM_ORIGIN,HM_DESTINATION,HM_INSTRUMENT};
  for(size_t z=0;z<sizeof roles/sizeof *roles&&ok;z++)ok=refs_add(d,at,r,f->role[roles[z]],roles[z]==HM_SUBJECT,false,false);
 }
 hm_graph_free(&m);doc_graph_free(g);free(text);return ok;
}
static bool human_name(const char*s){
 NDWord w[24];size_t n=nd_words(ud_str(s),w,24);
 return n>0&&isupper((unsigned char)*w[0].s.a)&&!ec_det(w[0].key);
}
static bool compatible(const UdReferent*r,unsigned family){
 if(family==1||family==2){
  if(r->type==EC_HUMAN)return !r->gender||r->gender==family;
  /* Unknown proper-name roles compete with one another; they are not
   * assigned a gender by spelling. The user's pronoun gives a constraint,
   * not a learned gender fact. */
  return r->type==EC_UNKNOWN&&human_name(r->value);
 }
 if(family==3)return r->type==EC_INANIMATE;
 if(family==4)return r->type==EC_PLURAL;
 return false;
}
static const UdReferent*unique_ref(const UdReferents*r,unsigned family){
 const UdReferent*best=NULL;
 for(size_t j=0;j<r->n;j++)if(compatible(r->v+j,family)){
  if(best)return NULL;
  best=r->v+j;
 }
 return best&&(best->adopted||best->explicit_actor)?best:NULL;
}
static bool possessive(const NDWord*w,size_t j,size_t n){
 if(ND_IS(w[j].key,"his","its","their"))return true;
 return !strcmp(w[j].key,"her")&&j+1<n&&!ec_aux(w[j+1].key)&&!ec_prep(w[j+1].key)&&!ec_join(w[j+1].key);
}
static bool rewrite_ref(const char*q,const NDWord*w,size_t n,unsigned family,const char*value,ChatBuf*b){
 const char*p=q;
 for(size_t j=0;j<n;j++){
  if(ec_ref(w[j].key)!=family)continue;
  if(!cb_addn(b,p,(size_t)(w[j].s.a-p))||!cb_add(b,value))return false;
  if(possessive(w,j,n)&&!cb_add(b,value[strlen(value)-1]=='s'?"'":"'s"))return false;
  p=w[j].s.z;
 }
 return cb_add(b,p);
}
static bool is_contextual_order(const char*q){
 const char*const p[]={"next","afterward","afterwards","later","before that","after that","earlier","previously","instead","in contrast","as a result","consequently",NULL};
 for(size_t j=0;p[j];j++)if(chat_ascii_word_match(q,p[j]))return true;
 return false;
}
/* Adopted coordinate -> type compatibility -> unique referent -> existing
 * strict query projection. No global pronoun gender and no invented answer
 * from a prior turn. */
bool ud_referents(const UdDoc*d,const char*q,UdResult*r){
 if(!d->index||!d->index->recent_question||!d->index->recent_answer||(!nd_wh(q)&&!nd_polar(q)))return true;
 NDWord w[ND_WORD_LIMIT];size_t n=nd_words(ud_str(q),w,ND_WORD_LIMIT);if(!n)return true;
 unsigned family=0;size_t count=0;
 for(size_t j=0;j<n;j++){
  unsigned f=ec_ref(w[j].key);if(!f)continue;
  if(family&&family!=f)return true;
  if(f==5&&!ND_IS(w[j].key,"there","here","then"))return true;
  if(f>5||ND_IS(w[j].key,"himself","herself","itself","themselves","hers","theirs"))return true;
  family=f;count++;
 }
 if(!family||count>3)return true;
 size_t at=ud_history_anchor(d);if(at==UD_NO)return true;
 UdReferents refs={0};const char*value=NULL;bool ok=true;
 if(family==5){
  NDWord prev[ND_WORD_LIMIT];size_t pn=nd_words(ud_str(d->index->recent_question),prev,ND_WORD_LIMIT);
  bool time=false;for(size_t j=0;j<n;j++)if(!strcmp(w[j].key,"then"))time=true;
  if(!pn||strcmp(prev[0].key,time?"when":"where"))return true;
  value=d->index->recent_answer;
  if(!literal(d,at,bare(value))||strlen(value)>160||nd_reference(value))return true;
 }else{
  ok=observe(d,at,&refs);const UdReferent*x=ok&&!refs.ambiguous?unique_ref(&refs,family):NULL;
  if(x)value=x->value;
 }
 if(!ok||!value){refs_free(&refs);return ok;}
 ChatBuf expanded={0},location={0};
 if(family==5&&bare(value)==value){
  /* Preserve a location's adjunct role, not an unmarked object. If the
   * prior answer has no explicit prep the generic locative 'in' is used
   * only in the temporary request coordinate; the proof remains original. */
  static const char*const time_heads[]={"then",NULL};bool time=false;
  for(size_t j=0;j<n;j++)if(nd_in(w[j].key,time_heads))time=true;
  if(time){refs_free(&refs);return true;}
  ok=cb_add(&location,"in ")&&cb_add(&location,value);if(ok)value=location.s;
 }
 if(ok)ok=rewrite_ref(q,w,n,family,value,&expanded);
 if(ok&&is_contextual_order(expanded.s))ok=ud_context(d,expanded.s,r);
 else if(ok){
  for(size_t j=0;j<d->n&&ok&&!r->conflict;j++){
   if(j==at||!d->v[j].safe||!literal(d,j,bare(value)))continue;
   ok=ud_project_units(r,d,at,j,expanded.s,UD_RESTATE);
  }
 }
 free(expanded.s);free(location.s);refs_free(&refs);return ok;
}
