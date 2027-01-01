/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_discourse_private.h"
#include "chat_exp_context_private.h"
#define UD_DESC_CAP 64u
typedef struct {NDSpan name,full;char*plain;size_t unit;} UdDesc;
static bool proper(NDSpan s){
 NDWord w[20];size_t n=nd_words(s,w,20);
 if(!n||n>8)return false;
 for(size_t j=0;j<n;j++)if(!isupper((unsigned char)*w[j].s.a)||ec_ref(w[j].key)||ec_aux(w[j].key)||ec_det(w[j].key))return false;
 return true;
}
static bool description(const Knowledge*k,NDSpan role){
 NDWord words[32];size_t n=nd_words(role,words,32);
 return n&&ec_np(k,words,0,n)&&n<12;
}
static bool make_desc(const Knowledge*k,NDSpan name,NDSpan full,NDSpan role,UdDesc*x){
 if(!proper(name)||!description(k,role))return true;
 ChatBuf plain={0};bool ok=cb_add(&plain,"the ")&&cb_addn(&plain,role.a,(size_t)(role.z-role.a));
 if(ok)*x=(UdDesc){.name=name,.full=full,.plain=cb_take(&plain)};
 else free(plain.s);
 return ok&&x->plain!=NULL;
}
static bool parse_desc(const Knowledge*k,NDSpan s,UdDesc*x){
 static const char*const unique[]={"the only","the sole","the unique",NULL};
 static const char*const cop[]={" is "," was ",NULL};
 NDSpan full={0},role={0};
 for(size_t a=0;unique[a];a++){
  if(ud_lead(s,unique[a],&role)&&ud_span(role)){
   for(size_t j=0;cop[j];j++){
    size_t n=strlen(cop[j]);
    for(const char*p=role.a;p+n<role.z;p++)if(nd_eq((NDSpan){p,p+n},cop[j])){
     NDSpan name=nd_trim((NDSpan){p+n,role.z}),r=nd_trim((NDSpan){role.a,p});full=nd_trim((NDSpan){s.a,p});
     if(!make_desc(k,name,full,r,x))return false;
     if(x->plain)return true;
    }
   }
  }
  for(size_t j=0;cop[j];j++){
   size_t n=strlen(cop[j]);
   for(const char*p=s.a;p+n<s.z;p++)if(nd_eq((NDSpan){p,p+n},cop[j])){
    NDSpan name=nd_trim((NDSpan){s.a,p});full=nd_trim((NDSpan){p+n,s.z});
    if(!ud_lead(full,unique[a],&role)||!ud_span(role))continue;
    if(!make_desc(k,name,full,role,x))return false;
    if(x->plain)return true;
   }
  }
 }
 return true;
}
static NDSpan locate_desc(NDSpan text,NDSpan needle){
 NDWord w[ND_WORD_LIMIT],t[32];size_t n=nd_words(text,w,ND_WORD_LIMIT),m=nd_words(needle,t,32);
 NDSpan found={0};if(!m||m>n)return found;
 for(size_t j=0;j+m<=n;j++){
  NDSpan value={w[j].s.a,w[j+m-1].s.z};
  if(!ud_exact(value,needle))continue;
  if(ud_span(found))return (NDSpan){0};
  found=value;
 }
 return found;
}
static bool conflicting(const UdDesc*all,size_t n,size_t j){
 for(size_t z=0;z<n;z++)if(z!=j&&hm_same(all[j].plain,all[z].plain)&&!ud_exact(all[j].name,all[z].name))return true;
 return false;
}
static bool is_description(const UdDesc*all,size_t n,size_t unit){
 for(size_t j=0;j<n;j++)if(all[j].unit==unit)return true;
 return false;
}
static bool name_in(NDSpan s,NDSpan ref){return ud_has(s,ref);}
static bool lookup(const UdDoc*d,const UdDesc*all,size_t n,size_t j,const char*q,NDSpan hit,NDSpan target,UdResult*r){
 if(!ud_span(hit)||!ud_span(target))return true;
 ChatBuf expanded={0};bool ok=cb_addn(&expanded,q,(size_t)(hit.a-q))&&cb_addn(&expanded,target.a,(size_t)(target.z-target.a))&&cb_add(&expanded,hit.z);
 for(size_t k=0;k<d->n&&ok&&!r->conflict;k++){
  if(!d->v[k].safe||is_description(all,n,k)||!name_in(d->v[k].content,target))continue;
  ok=ud_project_units(r,d,all[j].unit,k,expanded.s,UD_RESTATE);
 }
 free(expanded.s);return ok;
}
/* Explicitly unique, fully qualified role ↔ named participant. A bare class
 * membership (X is an engineer) is never an identity. Different exclusive
 * role occupants or truncated modifiers prevent projection. */
bool ud_description(const UdDoc*d,const char*q,UdResult*r){
 if((!nd_wh(q)&&!nd_polar(q))||nd_reference(q)||
  (!chat_ascii_word_match(d->body,"only")&&!chat_ascii_word_match(d->body,"sole")&&!chat_ascii_word_match(d->body,"unique")))return true;
 UdDesc all[UD_DESC_CAP]={0};size_t n=0;bool ok=true;
 for(size_t j=0;j<d->n&&ok;j++){
  if(!d->v[j].safe)continue;
  UdDesc x={0};ok=parse_desc(d->k,d->v[j].content,&x);
  if(!x.plain)continue;
  if(n==UD_DESC_CAP){free(x.plain);ok=true;goto done;}
  x.unit=j;all[n++]=x;
 }
 NDSpan s=ud_str(q);
 for(size_t j=0;j<n&&ok&&!r->conflict;j++){
  const UdDesc*x=all+j;
  NDSpan full=locate_desc(s,x->full),plain=locate_desc(s,ud_str(x->plain)),named=locate_desc(s,x->name);
  NDSpan hit=ud_span(full)?full:plain;
  if((!ud_span(hit)&&!ud_span(named))||conflicting(all,n,j))continue;
  if(ud_span(hit)&&ud_span(named))continue; /* do not merge two asked roles */
  if(ud_span(hit))ok=lookup(d,all,n,j,q,hit,x->name,r);
  else ok=lookup(d,all,n,j,q,named,ud_str(x->plain),r);
 }
 /* A new identity-derived projection cannot replace a conflicting
  * independently observed value for the original request. */
 if(ok&&r->value&&!r->conflict)for(size_t k=0;k<d->n&&ok&&!r->conflict;k++){
  if(!d->v[k].safe||is_description(all,n,k))continue;
  Evidence e={0};bool p=false,c=false;
  ok=ud_local_query(d,(NDSpan){d->v[k].content.a,d->v[k].raw.z},q,&e,&p,&c);
  if(ok&&(c||(e.n==1&&(p!=r->polar||!hm_same(e.e[0].value,r->value)))))r->conflict=true;
  evidence_free(&e);
 }
done:
 for(size_t j=0;j<n;j++)free(all[j].plain);
 return ok;
}
