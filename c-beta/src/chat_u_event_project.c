/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_event.h"
/* Gap projection consumes all specified roles, tense/scope, and predicate
 * identity. A missing role cannot support a negative statement. */
static bool time_equal(UETense a,UETense b){return a==UE_ANY||b==UE_ANY||a==b;}
/* An unresolved dialogue/document pronoun is not an entity identifier.
 * Identical pronoun spelling in query and source cannot prove coreference. */
static bool unresolved(const UETokens*t,UESpan s){s=ue_trim(t,s);return ue_span(s)&&ue_at(t,s.a,"i|me|my|mine|we|us|our|ours|you|your|yours|he|him|his|she|her|hers|it|its|they|them|their|theirs|this|that|these|those|someone|somebody|anyone|anybody|everyone|everybody|here|there");}
static bool roles_match(const UETokens*s,const UEFrame*f,const UETokens*q,const UEQuery*r){for(size_t i=0;i<UE_ROLES;i++){if(!ue_span(r->f.slot[i]))continue;if(unresolved(q,r->f.slot[i]))return false;UESpan value=ue_effective_role(s,f,(UERole)i);if(!ue_span(value)||unresolved(s,value)||!ue_term_entails(s,value,q,r->f.slot[i])){if(i!=UE_SUBJECT||!ue_span(f->subject_alias)||!ue_term(s,f->subject_alias,q,r->f.slot[i]))return false;}}return true;}
/* 数量を正準整数へ射影する。語順と桁の成立条件を検証し、
 * 近似・選言・序数・不完全な数詞を単一の個数へ変換しない。 */
static int small_number(const char*w){
 static const char*const words[]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen"};
 for(size_t j=0;j<sizeof words/sizeof *words;j++)if(!strcmp(w,words[j]))return (int)j;
 static const char*const tens[]={"twenty","thirty","forty","fifty","sixty","seventy","eighty","ninety"};
 for(size_t j=0;j<sizeof tens/sizeof *tens;j++){
  size_t n=strlen(tens[j]);if(!strcmp(w,tens[j]))return (int)(20+10*j);
  if(!strncmp(w,tens[j],n)&&w[n]=='-'){
   for(size_t k=1;k<=9;k++)if(!strcmp(w+n+1,words[k]))return (int)(20+10*j+k);
  }
 }
 return -1;
}
static bool below_hundred(const UETokens*t,size_t a,size_t z,unsigned*out){
 if(z-a==1){int v=small_number(t->w[a].k);if(v<0)return false;*out=(unsigned)v;return true;}
 if(z-a!=2)return false;
 int x=small_number(t->w[a].k),y=small_number(t->w[a+1].k);
 if(x<20||x%10||y<1||y>9)return false;
 *out=(unsigned)(x+y);return true;
}
static bool number_group(const UETokens*t,size_t a,size_t z,unsigned*out){
 if(a>=z)return false;
 if(a+1<z&&ue_at(t,a+1,"hundred")){
  int h=ue_at(t,a,"a")?1:small_number(t->w[a].k);if(h<1||h>9)return false;
  unsigned v=(unsigned)h*100;a+=2;
  if(a<z){
   if(ue_at(t,a,"and"))a++;
   unsigned rest=0;if(!below_hundred(t,a,z,&rest)||!rest)return false;
   v+=rest;
  }
  *out=v;return true;
 }
 return below_hundred(t,a,z,out);
}
static bool word_integer(const UETokens*t,size_t a,size_t z,unsigned long long*out){
 if(a>=z)return false;
 unsigned long long value=0,last=1000000000000ULL;
 size_t start=a;
 for(size_t j=a;j<z;j++){
  unsigned long long scale=ue_at(t,j,"billion")?1000000000ULL:ue_at(t,j,"million")?1000000ULL:ue_at(t,j,"thousand")?1000ULL:0;
  if(!scale)continue;
  unsigned group=0;
  if(scale>=last)return false;
  if(j==start+1&&ue_at(t,start,"a"))group=1;
  else if(!number_group(t,start,j,&group)||!group)return false;
  value+=(unsigned long long)group*scale;last=scale;start=j+1;
 }
 if(start<z){
  bool connective=start>a&&ue_at(t,start,"and");
  if(connective)start++;
  unsigned group=0;
  if(!number_group(t,start,z,&group)||(start>a&&!group)||(connective&&group>=100))return false;
  value+=group;
 }
 *out=value;return true;
}
static bool digits_only(const char*w){
 if(!*w)return false;
 for(size_t j=0;w[j];j++)if(!isdigit((unsigned char)w[j]))return false;
 return true;
}
/* ASCII桁区切りは原文の隣接した comma だけを認める。
 * 小数点、空白で分離された整数、崩れた桁組、符号は不成立。 */
static bool grouped_digits(const UETokens*t,size_t a,size_t z,char*out,size_t cap){
 if(a>=z||!cap)return false;
 size_t n=0;
 for(size_t j=a;j<z;j++){
  const char*w=t->w[j].k;size_t k=strlen(w);
  if(!digits_only(w)||k>=cap-n)return false;
  if(z-a>1){
   if(j==a){if(k>3||w[0]=='0')return false;}
   else if(k!=3||t->w[j].a-t->w[j-1].z!=1||*t->w[j-1].z!=',')return false;
  }
  memcpy(out+n,w,k);n+=k;
 }
 out[n]=0;return true;
}
static bool counted_class(const UETokens*s,UESpan span,const UETokens*q,const UEQuery*r){
 if(!ue_span(span))return false;
 if(ue_span(r->type))return ue_term(s,span,q,r->type);
 return span.z-span.a==1&&!strcmp(s->w[span.a].k,r->qualifier);
}
static bool count_matches(const UETokens*t,UESpan s,const UETokens*q,const UEQuery*r,char**out,bool*composed_count){
 /* "a hundred" の a は数量の一部。単なる不定冠詞除去で
  * 正準数量を壊さない。他の限定詞も勝手に取り除かない。 */
 if(!ue_at(t,s.a,"a"))s=ue_trim(t,s);
 if(!ue_span(s))return false;
 if(!r->qualifier){if(!ue_amount(t,s))return false;*out=ue_copy(t,s);return *out!=NULL;}
 /* Try only a complete number followed by the exact requested class.
  * A number in a later modifier or a different class is not evidence. */
 for(size_t split=s.a+1;split<s.z;split++){
  if(!counted_class(t,(UESpan){split,s.z},q,r))continue;
  char digits[64];
  if(grouped_digits(t,s.a,split,digits,sizeof digits)){
   *out=chat_dup(digits);
   if(*out&&composed_count)*composed_count=split-s.a>1;
   return *out!=NULL;
  }
  unsigned long long n=0;
  if(!word_integer(t,s.a,split,&n))continue;
  char value[32];int len=snprintf(value,sizeof value,"%llu",n);
  if(len<0||(size_t)len>=sizeof value)return false;
  *out=chat_dup(value);
  /* 正準値とその生成根拠を分離する。単一数詞の原文表現を
   * 変更する優先根拠にはしない。成立した合成数詞だけを識別する。 */
  if(*out&&composed_count)*composed_count=split-s.a>1||strchr(t->w[s.a].k,'-')!=NULL;
  return *out!=NULL;
 }
 return false;
}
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
bool ue_project_detail(const UETokens*s,const UEFrame*f,const UETokens*q,const UEQuery*r,char**out,bool*composed_count){*out=NULL;
 if(composed_count)*composed_count=false;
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
 if(r->ask==UE_AMOUNT&&r->count){if(!ue_span(x))x=f->slot[UE_OBJECT];(void)count_matches(s,x,q,r,out,composed_count);return true;}
 if(!ue_span(x))return true;
 if(r->spatial&&(r->ask==UE_PLACE||r->ask==UE_DESTINATION||r->ask==UE_ORIGIN)&&!ue_location_explicit(s,x))return true;
 if(r->requires_person&&!ue_person_role(s,x))return true;
 if(ue_span(r->type)&&!class_observed(s,x,q,r)){if(r->ask!=UE_SUBJECT||!class_observed(s,f->subject_alias,q,r))return true;}
 if(r->ask!=UE_CAUSE&&r->ask!=UE_PURPOSE&&ue_at(s,x.a,"he|she|it|they|him|her|them|this|that|these|those|there|here|his|hers|ours|theirs"))return true;
 *out=ue_copy(s,x);return *out!=NULL;}

/* Compatibility: the independent coordinate provider still returns the
 * canonical value, while ordinary routing can inspect its composition. */
bool ue_project(const UETokens*s,const UEFrame*f,const UETokens*q,const UEQuery*r,char**out){
 return ue_project_detail(s,f,q,r,out,NULL);
}
