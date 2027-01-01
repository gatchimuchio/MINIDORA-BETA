/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_discourse_private.h"
#define ID_CAP 128u
#define ID_PATH 8u
typedef struct {NDSpan a,b;size_t unit;} UdAlias;
typedef struct {NDSpan name;size_t proof[ID_PATH],n;} UdNode;
static bool nominal(NDSpan s){
 if(!ud_span(s)||s.z-s.a>120)return false;
 NDWord w[24];size_t n=nd_words(s,w,24);
 if(!n||n>12)return false;
 for(size_t j=0;j<n;j++){
  if(ND_IS(w[j].key,"he","she","it","they","we","i","you","this","that","these","those","him","her","them","their","our",
    "a","an","and","or","is","are","was","were","be","been","known","called","not","never","also","as","of","by","with","from",
    "will","would","could","might","must","had","has","have","do","does","did"))return false;
  if(j)for(const char*p=w[j-1].s.z;p<w[j].s.a;p++)if(!isspace((unsigned char)*p)&&*p!='-')return false;
 }
 return true;
}
/* Explicit aliases, not a class membership hypothesis. The same graph
 * supports cross-language aliases when the source explicitly equates them. */
static const char*const alias_patterns[]={
 "is also known as","was also known as","is also called","was also called","is also named","was also named",
 "is alternatively known as","was alternatively known as","is nicknamed","was nicknamed","went by the name",
 "goes by the name","is referred to as","was referred to as","is another name for","was another name for",
 "is abbreviated as","was abbreviated as","is short for","was short for","is an alias of","was an alias of",
 "es también conocido como","es también conocida como","también se llama","también se conoce como","es otro nombre de",
 "est également connu sous le nom de","est également connue sous le nom de","est aussi appelé","est aussi appelée",
 "est un autre nom de","ist auch bekannt als","wird auch genannt","ist ein anderer name für"
};
static bool find_alias(NDSpan s,UdAlias*out){
 s=ud_strip(s);
 for(size_t j=0;j<sizeof alias_patterns/sizeof *alias_patterns;j++){
  const char*pattern=alias_patterns[j];size_t n=strlen(pattern);
  for(const char*p=s.a;p+n<s.z;p++){
   if(p==s.a||!isspace((unsigned char)p[-1])||!isspace((unsigned char)p[n])||!nd_eq((NDSpan){p,p+n},pattern))continue;
   NDSpan a=nd_trim((NDSpan){s.a,p}),b=nd_trim((NDSpan){p+n,s.z});
   if(nominal(a)&&nominal(b)&&!ud_exact(a,b)){out->a=a;out->b=b;return true;}
  }
 }
 return false;
}
static bool has_node(const UdNode*v,size_t n,NDSpan s){for(size_t j=0;j<n;j++)if(ud_exact(v[j].name,s))return true;return false;}
static bool add_node(UdNode*v,size_t*n,const UdNode*parent,NDSpan s,size_t unit){
 if(has_node(v,*n,s))return true;
 if(*n>=ID_CAP||parent->n>=ID_PATH)return false;
 UdNode*next=v+(*n)++;*next=*parent;next->name=s;next->proof[next->n++]=unit;return true;
}
static NDSpan locate(NDSpan hay,NDSpan id){
 NDWord w[ND_WORD_LIMIT],p[24];size_t n=nd_words(hay,w,ND_WORD_LIMIT),m=nd_words(id,p,24);
 NDSpan hit={0};
 if(!m||m>n)return hit;
 for(size_t j=0;j+m<=n;j++){
  NDSpan sub={w[j].s.a,w[j+m-1].s.z};
  if(!ud_exact(sub,id))continue;
  if(ud_span(hit))return (NDSpan){0};
  hit=sub;
 }
 return hit;
}
static bool collided(const UdAlias*a,size_t n,size_t at){
 for(size_t j=0;j<n;j++)if(j!=at&&ud_exact(a[j].b,a[at].b)&&!ud_exact(a[j].a,a[at].a))return true;
 return false;
}
static bool alias_clause(size_t j,const UdAlias*a,size_t n){for(size_t p=0;p<n;p++)if(a[p].unit==j)return true;return false;}
static bool rewrite(const char*raw,NDSpan hit,NDSpan to,ChatBuf*q){
 return cb_addn(q,raw,(size_t)(hit.a-raw))&&cb_addn(q,to.a,(size_t)(to.z-to.a))&&cb_add(q,hit.z);
}
static bool proof_alias(const UdDoc*d,const UdNode*n,size_t unit,ChatBuf*proof){
 bool seen[UD_MAX]={0};seen[unit]=true;
 for(size_t k=0;k<n->n;k++)seen[n->proof[k]]=true;
 for(size_t j=0;j<d->n;j++)if(seen[j]&&!ud_join(proof,d->v[j].raw))return false;
 return true;
}
bool ud_identity(const UdDoc*d,const char*q,UdResult*r){
 if(!nd_wh(q)&&!nd_polar(q))return true;
 if(nd_reference(q))return true;
 static const char*const indicators[]={"known","called","named","nicknamed","name","referred","abbreviated","alias","short","conocido","conocida","llama","conoce","nombre","nom","appelé","appelée","bekannt","genannt",NULL};
 bool present=false;for(size_t j=0;indicators[j];j++)if(chat_ascii_word_match(d->body,indicators[j])){present=true;break;}
 if(!present)return true;
 UdAlias aliases[ID_CAP];size_t n=0;
 NDSpan question=ud_str(q);
 for(size_t j=0;j<d->n;j++){
  UdAlias a={0};
  if(!d->v[j].safe||!find_alias(d->v[j].content,&a))continue;
  if(n==ID_CAP)return true;
  a.unit=j;aliases[n++]=a;
 }
 if(!n)return true;
 /* The longest single named coordinate is the operand. Distinct query
  * operands are not rewritten into one another. */
 NDSpan hit={0},id={0};bool ambiguous=false;
 for(size_t j=0;j<n;j++)for(size_t side=0;side<2;side++){
  NDSpan v=side?aliases[j].b:aliases[j].a,found=locate(question,v);
  if(!ud_span(found))continue;
  if(!ud_span(hit)){hit=found;id=v;}
  else if(found.a==hit.a&&found.z>hit.z){hit=found;id=v;}
  else if(found.a<hit.a&&found.z>=hit.z){hit=found;id=v;}
  else if(found.a>=hit.a&&found.z<=hit.z)continue;
  else ambiguous=true;
 }
 if(!ud_span(hit)||ambiguous)return true;
 UdNode nodes[ID_CAP]={{.name=id}};size_t count=1;
 for(size_t j=0;j<count;j++)for(size_t k=0;k<n;k++){
  if(collided(aliases,n,k))continue;
  if(ud_exact(nodes[j].name,aliases[k].a)){
   if(!add_node(nodes,&count,nodes+j,aliases[k].b,aliases[k].unit))return true;
  }else if(ud_exact(nodes[j].name,aliases[k].b)){
   if(!add_node(nodes,&count,nodes+j,aliases[k].a,aliases[k].unit))return true;
  }
 }
 /* Compare the original and every reachable alias. The original request
  * is not overridden if a separate observed answer disagrees. */
 for(size_t j=0;j<count&&!r->conflict;j++){
  ChatBuf alternative={0};bool ok=rewrite(q,hit,nodes[j].name,&alternative);
  for(size_t k=0;k<d->n&&ok&&!r->conflict;k++){
   if(!d->v[k].safe||alias_clause(k,aliases,n)||!ud_has(d->v[k].content,nodes[j].name))continue;
   Evidence proof={0};bool polar=false,conflict=false;
   ok=ud_local_query(d,(NDSpan){d->v[k].content.a,d->v[k].raw.z},alternative.s,&proof,&polar,&conflict);
   if(ok&&proof.n==1&&!conflict&&j){
    ChatBuf full={0};ok=proof_alias(d,nodes+j,k,&full);
    if(ok)ok=ud_offer(r,d,proof.e[0].value,full.s,"明示別名関係の多段連鎖",polar);
    free(full.s);
   }else if(ok&&proof.n==1&&!j){
    /* Preserve direct proof as a competing observation; evaluate it only
     * after a real derived candidate exists (not a single-sentence shim). */
    evidence_free(&proof);continue;
   }else if(ok&&conflict)r->conflict=true;
   evidence_free(&proof);
  }
  free(alternative.s);if(!ok)return false;
 }
 if(!r->value||r->conflict)return true;
 for(size_t k=0;k<d->n&&!r->conflict;k++){
  if(!d->v[k].safe||alias_clause(k,aliases,n)||!ud_has(d->v[k].content,id))continue;
  Evidence direct={0};bool polar=false,conflict=false;
  bool ok=ud_local_query(d,(NDSpan){d->v[k].content.a,d->v[k].raw.z},q,&direct,&polar,&conflict);
  if(ok&&(conflict||(direct.n==1&&(polar!=r->polar||!hm_same(direct.e[0].value,r->value)))))r->conflict=true;
  evidence_free(&direct);if(!ok)return false;
 }
 return true;
}
