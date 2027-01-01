/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_discourse_private.h"
#include <stddef.h>
NDSpan ud_str(const char*s){return s?(NDSpan){s,s+strlen(s)}:(NDSpan){0};}
bool ud_span(NDSpan s){return s.a&&s.z&&s.a<s.z;}
NDSpan ud_strip(NDSpan s){
 if(!ud_span(s))return (NDSpan){0};
 s=nd_trim(s);
 for(;;){
  while(s.a<s.z&&strchr(" ,:;\t",*s.a))s.a++;
  while(s.a<s.z&&strchr(" .?!,;:\t\r\n",s.z[-1]))s.z--;
  if(s.z-s.a>=3&&(!memcmp(s.z-3,"。",3)||!memcmp(s.z-3,"？",3)||!memcmp(s.z-3,"！",3))){s.z-=3;continue;}
  break;
 }
 return nd_trim(s);
}
bool ud_exact(NDSpan a,NDSpan b){
 a=ud_strip(a);b=ud_strip(b);
 if(!ud_span(a)||!ud_span(b))return false;
 /* Whitespace insensitive; no deletion of intervening content. */
 while(a.a<a.z&&b.a<b.z){
  if(isspace((unsigned char)*a.a)&&isspace((unsigned char)*b.a)){
   do{a.a++;}while(a.a<a.z&&isspace((unsigned char)*a.a));
   do{b.a++;}while(b.a<b.z&&isspace((unsigned char)*b.a));
  }else if(tolower((unsigned char)*a.a++)!=tolower((unsigned char)*b.a++))return false;
 }
 return a.a==a.z&&b.a==b.z;
}
bool ud_has(NDSpan hay,NDSpan phrase){
 if(!ud_span(hay)||!ud_span(phrase))return false;
 if(ud_exact(hay,phrase))return true;
 return nd_text_contains(hay,phrase);
}
bool ud_lead(NDSpan s,const char*lead,NDSpan*rest){
 s=nd_trim(s);size_t n=strlen(lead);
 if(s.z-s.a<(ptrdiff_t)n||!nd_eq((NDSpan){s.a,s.a+n},lead))return false;
 bool latin=(unsigned char)lead[n-1]<128&&isalnum((unsigned char)lead[n-1]);
 if(latin&&s.a+n<s.z&&nd_char((unsigned char)s.a[n]))return false;
 *rest=ud_strip((NDSpan){s.a+n,s.z});return true;
}
bool ud_trail(NDSpan s,const char*tail,NDSpan*rest){
 s=ud_strip(s);size_t n=strlen(tail);
 if(s.z-s.a<(ptrdiff_t)n||!nd_eq((NDSpan){s.z-n,s.z},tail))return false;
 bool latin=(unsigned char)tail[0]<128&&isalnum((unsigned char)tail[0]);
 if(latin&&s.z-n>s.a&&nd_char((unsigned char)s.z[-(ptrdiff_t)n-1]))return false;
 *rest=ud_strip((NDSpan){s.a,s.z-n});return true;
}
typedef struct {const char*surface;UdRelation relation;} UdMarker;
/* 正準座標は語彙でなく関係。原文は全て保持。各表層は方向を区別する。 */
static const UdMarker markers[]={
 {"as a consequence",UD_EFFECT},{"as a result",UD_EFFECT},{"for that reason",UD_EFFECT},{"for this reason",UD_EFFECT},
 {"consequently",UD_EFFECT},{"therefore",UD_EFFECT},{"hence",UD_EFFECT},{"thus",UD_EFFECT},{"because of this",UD_EFFECT},
 {"because of that",UD_EFFECT},{"that is why",UD_EFFECT},{"this is why",UD_EFFECT},{"that was why",UD_EFFECT},
 {"and so",UD_EFFECT},{"so",UD_EFFECT},{"this was because",UD_REASON},{"this is because",UD_REASON},
 {"that was because",UD_REASON},{"that is because",UD_REASON},{"the reason was that",UD_REASON},{"the reason is that",UD_REASON},
 {"after that",UD_AFTER},{"following that",UD_AFTER},{"immediately afterward",UD_AFTER},{"immediately afterwards",UD_AFTER},
 {"shortly afterwards",UD_AFTER},{"shortly afterward",UD_AFTER},{"subsequently",UD_AFTER},{"afterwards",UD_AFTER},
 {"afterward",UD_AFTER},{"thereafter",UD_AFTER},{"later on",UD_AFTER},{"then",UD_AFTER},{"next",UD_AFTER},{"later",UD_AFTER},
 {"before that",UD_BEFORE},{"prior to that",UD_BEFORE},{"earlier",UD_BEFORE},{"previously",UD_BEFORE},
 {"instead of that",UD_REPLACE},{"instead",UD_REPLACE},{"rather than that",UD_REPLACE},
 {"on the contrary",UD_CORRECT},{"in fact",UD_CORRECT},{"actually",UD_CORRECT},{"to be precise",UD_CORRECT},{"more precisely",UD_CORRECT},
 {"in contrast",UD_CONTRAST},{"on the other hand",UD_CONTRAST},{"despite this",UD_CONCESSION},{"despite that",UD_CONCESSION},{"even so",UD_CONCESSION},{"nevertheless",UD_CONCESSION},{"nonetheless",UD_CONCESSION},{"in spite of this",UD_CONCESSION},{"in spite of that",UD_CONCESSION},{"however",UD_CONTRAST},
 {"to put it another way",UD_RESTATE},{"put differently",UD_RESTATE},{"in other words",UD_RESTATE},{"that is to say",UD_RESTATE},
 {"for example",UD_EXAMPLE},{"for instance",UD_EXAMPLE},{"as an example",UD_EXAMPLE},
 {"in addition",UD_ADDITION},{"furthermore",UD_ADDITION},{"moreover",UD_ADDITION},
 {"with that goal in mind",UD_PURPOSE},{"to that end",UD_PURPOSE},{"for that purpose",UD_PURPOSE},
 {"at the beginning",UD_FIRST},{"to begin with",UD_FIRST},{"at first",UD_FIRST},{"initially",UD_FIRST},{"first",UD_FIRST},
 {"in the end",UD_LAST},{"ultimately",UD_LAST},{"finally",UD_LAST},
 {"in the past",UD_FORMER},{"formerly",UD_FORMER},{"once",UD_FORMER},
 {"at present",UD_CURRENT},{"nowadays",UD_CURRENT},{"currently",UD_CURRENT},{"now",UD_CURRENT},
 {"por esta razón",UD_EFFECT},{"por lo tanto",UD_EFFECT},{"como resultado",UD_EFFECT},{"en consecuencia",UD_EFFECT},
 {"esto se debió a que",UD_REASON},{"esto se debe a que",UD_REASON},{"después de eso",UD_AFTER},{"después",UD_AFTER},
 {"a continuación",UD_AFTER},{"luego",UD_AFTER},{"antes de eso",UD_BEFORE},{"anteriormente",UD_BEFORE},
 {"en cambio",UD_CONTRAST},{"sin embargo",UD_CONCESSION},{"a pesar de eso",UD_CONCESSION},{"en realidad",UD_CORRECT},{"en su lugar",UD_REPLACE},
 {"en otras palabras",UD_RESTATE},{"por ejemplo",UD_EXAMPLE},{"además",UD_ADDITION},{"al principio",UD_FIRST},
 {"finalmente",UD_LAST},{"anteriormente",UD_FORMER},{"actualmente",UD_CURRENT},
 {"par conséquent",UD_EFFECT},{"en conséquence",UD_EFFECT},{"de ce fait",UD_EFFECT},{"pour cette raison",UD_EFFECT},
 {"c'était parce que",UD_REASON},{"c'est parce que",UD_REASON},{"ensuite",UD_AFTER},{"après cela",UD_AFTER},
 {"auparavant",UD_BEFORE},{"avant cela",UD_BEFORE},{"pourtant",UD_CONCESSION},{"malgré cela",UD_CONCESSION},{"en revanche",UD_CONTRAST},
 {"en fait",UD_CORRECT},{"en réalité",UD_CORRECT},{"à la place",UD_REPLACE},{"autrement dit",UD_RESTATE},
 {"en d'autres termes",UD_RESTATE},{"par exemple",UD_EXAMPLE},{"de plus",UD_ADDITION},{"au début",UD_FIRST},
 {"finalement",UD_LAST},{"autrefois",UD_FORMER},{"actuellement",UD_CURRENT},
 {"infolgedessen",UD_EFFECT},{"deshalb",UD_EFFECT},{"daher",UD_EFFECT},{"danach",UD_AFTER},
 {"anschließend",UD_AFTER},{"vorher",UD_BEFORE},{"stattdessen",UD_REPLACE},{"allerdings",UD_CONTRAST},
 {"tatsächlich",UD_CORRECT},{"mit anderen worten",UD_RESTATE},{"zum beispiel",UD_EXAMPLE},{"außerdem",UD_ADDITION},
 {"zunächst",UD_FIRST},{"schließlich",UD_LAST},{"früher",UD_FORMER},{"heutzutage",UD_CURRENT},
 {"その結果、",UD_EFFECT},{"そのため、",UD_EFFECT},{"したがって、",UD_EFFECT},{"なぜなら、",UD_REASON},
 {"その後、",UD_AFTER},{"次に、",UD_AFTER},{"それ以前、",UD_BEFORE},{"代わりに、",UD_REPLACE},
 {"実際には、",UD_CORRECT},{"対照的に、",UD_CONTRAST},{"言い換えると、",UD_RESTATE},{"例えば、",UD_EXAMPLE},
 {"さらに、",UD_ADDITION},{"当初、",UD_FIRST},{"最終的に、",UD_LAST},{"以前は、",UD_FORMER},{"現在は、",UD_CURRENT}
};
const char*ud_relation_name(UdRelation r){
 static const char*const names[]={"なし","原因","結果","後続","先行","代替","訂正","対比","再表現","例示","追加","目的","初期","終端","旧状態","現状態","譲歩"};
 return r<=UD_CONCESSION?names[r]:"なし";
}
bool ud_safe(NDSpan s){
 if(!ud_span(s)||s.z-s.a>2048||nd_suffix(s,"?")||nd_suffix(s,"？"))return false;
 for(const char*p=s.a;p<s.z;p++)if(*p=='"'||*p=='?'||*p==';'||*p=='['||*p==']'||*p=='('||*p==')'||
  (s.z-p>=3&&(!memcmp(p,"“",3)||!memcmp(p,"”",3)||!memcmp(p,"「",3)||!memcmp(p,"」",3))))return false;
 NDWord w[ND_WORD_LIMIT];size_t n=nd_words(s,w,ND_WORD_LIMIT);
 if(!n)return false;
 /* Keep hypothetical/report worlds separate. A reported proposition is not
  * a source-world event by mere adjacency. */
 for(size_t j=0;j<n;j++)if(ND_IS(w[j].key,"if","unless","whether","might","may","could","would","perhaps","possibly","probably","allegedly",
  "claimed","claimedly","reported","believed","supposed","imagined","pretended","said","says","thought","rumored","rumoured","either","or"))return false;
 return true;
}
static bool ud_sentence(const char**cursor,const char*end,NDSpan*s){
 const char*a=*cursor;while(a<end&&isspace((unsigned char)*a))a++;
 if(a==end){*cursor=end;return false;}
 /* Existing abbreviation/quoted-text scanner, plus CJK stops outside quotes. */
 NDSpan ascii={0};const char*z=a;
 if(!nd_next_sentence(&z,end,&ascii))return false;
 bool quote=false;unsigned jq=0;
 for(const char*p=a;p<z;p++){
  if(*p=='"')quote=!quote;
  if(z-p>=3&&!memcmp(p,"「",3)){jq++;p+=2;continue;}
  if(z-p>=3&&!memcmp(p,"」",3)&&jq){jq--;p+=2;continue;}
  if(!quote&&!jq&&z-p>=3&&(!memcmp(p,"。",3)||!memcmp(p,"？",3)||!memcmp(p,"！",3))){z=p+3;break;}
 }
 *s=nd_trim((NDSpan){a,z});*cursor=z;return ud_span(*s);
}
bool ud_build(UdDoc*d,const Knowledge*k,const char*b,const ReadIndex*i){
 *d=(UdDoc){.k=k,.body=b,.index=i};
 if(!b||strlen(b)>CHAT_DOCUMENT_MAX||!chat_utf8(b))return true;
 d->v=calloc(UD_MAX,sizeof *d->v);if(!d->v)return false;
 const char*p=b,*end=b+strlen(b),*prev=b;NDSpan s;size_t paragraph=0;
 while(ud_sentence(&p,end,&s)){
  if(d->n>=UD_MAX){ud_free(d);return true;}
  unsigned lines=0;for(const char*z=prev;z<s.a;z++)if(*z=='\n')lines++;
  if(lines>1)paragraph++;
  UdUnit*u=d->v+d->n++;
  *u=(UdUnit){s,ud_strip(s),UD_NONE,false,paragraph};
  for(size_t j=0;j<sizeof markers/sizeof *markers;j++){
   NDSpan rest={0};if(ud_lead(u->content,markers[j].surface,&rest)&&ud_span(rest)){
    u->marker=markers[j].relation;u->content=rest;break;
   }
  }
  u->safe=ud_safe(u->raw)&&ud_safe(u->content);
  /* Some sufficient-condition markers are themselves safe lexical
   * strings (e.g. "provided that", German "wenn"). Their parsed rule
   * status, not the marker's language, removes assertion authority. */
  if(u->safe&&ud_conditional_statement(u->raw))u->safe=false;
  prev=s.z;
 }
 return true;
}
void ud_free(UdDoc*d){free(d->v);d->v=NULL;d->n=0;}
size_t ud_unique(const UdDoc*d,NDSpan s){
 if(!ud_span(s))return UD_NO;
 size_t hit=UD_NO;
 for(size_t i=0;i<d->n;i++){
  const UdUnit*u=d->v+i;
  if(!ud_exact(u->raw,s)&&!ud_exact(u->content,s))continue;
  if(hit!=UD_NO)return UD_NO;
  hit=i;
 }
 return hit;
}
bool ud_join(ChatBuf*b,NDSpan s){
 if(!ud_span(s)||b->n+(size_t)(s.z-s.a)>UD_PROOF)return false;
 return (!b->n||cb_add(b,"\n"))&&cb_addn(b,s.a,(size_t)(s.z-s.a));
}
bool ud_offer(UdResult*r,const UdDoc*d,const char*v,const char*proof,const char*kind,bool polar){
 if(!v||!*v||!proof||!hm_source_valid(d->body,proof))return true;
 if(r->conflict)return true;
 if(r->value){
  if(r->polar!=polar||!hm_same(r->value,v)){r->conflict=true;free(r->value);free(r->proof);r->value=r->proof=NULL;}
  return true;
 }
 r->value=chat_dup(v);r->proof=chat_dup(proof);r->kind=kind;r->polar=polar;
 return r->value&&r->proof;
}
bool ud_emit_units(UdResult*r,const UdDoc*d,size_t a,size_t b,NDSpan value,UdRelation relation){
 if(a>=d->n||b>=d->n||a==b||!d->v[a].safe||!d->v[b].safe||!ud_span(value))return true;
 ChatBuf proof={0};char*v=nd_slice(ud_strip(value));
 bool ok=v&&ud_join(&proof,d->v[a<b?a:b].raw)&&ud_join(&proof,d->v[a<b?b:a].raw);
 if(ok)ok=ud_offer(r,d,v,proof.s,ud_relation_name(relation),false);
 free(v);free(proof.s);return ok;
}
