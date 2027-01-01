/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_gen_private.h"
static bool direct_replace(const char *s,const char *pattern,const char *replacement,ChatBuf *b){
 size_t n=strlen(pattern);if(!n)return false;
 const char *a=s,*z;
 while((z=strstr(a,pattern))!=NULL){
  if(!cb_addn(b,a,(size_t)(z-a))||!cb_add(b,replacement)||b->n>UG_MAX_OUTPUT)return false;
  a=z+n;
 }
 return cb_add(b,a);
}
bool ug_transform_text(const UgTransform *p,char **text,bool *complete){
 *complete=false;*text=NULL;
 ChatBuf b={0};bool ok=true;
 switch(p->op){
 case UG_UPPER:case UG_LOWER:
  *text=chat_uc_map(p->source,strlen(p->source),p->op==UG_UPPER?UC_TO_UPPER:UC_TO_LOWER);
  *complete=*text!=NULL;return *complete;
 case UG_REPLACE:case UG_REMOVE:case UG_SPLIT:
  ok=direct_replace(p->source,p->term,p->op==UG_REPLACE?p->second:p->op==UG_SPLIT?"\n":"",&b);break;
 case UG_PREFIX:ok=cb_add(&b,p->term)&&cb_add(&b,p->source);break;
 case UG_SUFFIX:ok=cb_add(&b,p->source)&&cb_add(&b,p->term);break;
 case UG_TRIM:{
  const char *s=p->source,*end=s+strlen(s);bool space=false;
  while(s<end&&ok){
   const char *a=s;unsigned f=chat_uc_flags(chat_uc_next(&s,end));
   if(f&UC_SPACE){space=b.n>0;continue;}
   if(space)ok=cb_add(&b," ");
   if(ok)ok=cb_addn(&b,a,(size_t)(s-a));
   space=false;
  }break;
 }
 default:return true;
 }
 if(!ok){free(b.s);return false;}
 if(b.n<=UG_MAX_OUTPUT){*text=cb_take(&b);*complete=*text!=NULL;return *complete;}
 free(b.s);return true;
}
