/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_gen_private.h"
void ug_items_free(UgItems *items){
 for(size_t i=0;i<items->n;i++)free(items->v[i]);
 memset(items,0,sizeof *items);
}
bool ug_items_add(UgItems *items,const char *a,size_t n){
 if(items->n==UG_MAX_ITEMS||n>UG_MAX_TERM)return false;
 char *v=ug_operand(a,n);if(!v)return false;
 if(!*v){free(v);return false;}
 items->v[items->n++]=v;return true;
}
static bool whitespace(uint32_t x){return (chat_uc_flags(x)&UC_SPACE)!=0;}
static const char *number_marker(const char *a,const char *z){
 const char *p=a;while(p<z&&(*p==' '||*p=='\t'||*p=='\r'))p++;
 if(p+2<=z&&strchr("-*+",*p)&&p[1]==' ')return p+2;
 const char *i=p;while(i<z&&isdigit((unsigned char)*i))i++;
 if(i>p&&i+2<=z&&(*i=='.'||*i==')')&&i[1]==' ')return i+2;
 return p;
}
bool ug_items_parse(const char *source,UgUnit unit,UgItems *items){
 if(!*source)return true;
 /* Source-specific segmentation. Whitespace inside quoted/parenthesized
  * list entries is not an item boundary. Delimiters are chosen by explicit
  * list structure (line break takes precedence over comma/semicolon). */
 if(unit==UG_UNIT_WORD){
  const char *p=source,*end=source+strlen(source),*a=NULL;
  while(p<end){
   const char *next=p;uint32_t c=chat_uc_next(&next,end);
   unsigned f=chat_uc_flags(c);
   if(f&(UC_LETTER|UC_MARK|UC_NUMBER)){
    /* No word segmentation claim for languages requiring a tokenizer. */
    if(chat_uc_needs_word_segmentation(c))return false;
    if(!a)a=p;
   }else if(a&&(*p=='\''||c==0x2019)&&next<end){
    const char *temp=next;unsigned f2=chat_uc_flags(chat_uc_next(&temp,end));
    if(!(f2&UC_LETTER)){if(!ug_items_add(items,a,(size_t)(p-a)))return false;a=NULL;}
   }else if(a){if(!ug_items_add(items,a,(size_t)(p-a)))return false;a=NULL;}
   p=next;
  }
  return !a||ug_items_add(items,a,(size_t)(end-a));
 }
 if(unit==UG_UNIT_SENTENCE){
  const char *p=source,*end=source+strlen(source),*a=p;
  while(p<end){
   const char *next=p;uint32_t c=chat_uc_next(&next,end);
   bool terminal=c=='!'||c=='?'||c==0x3002||c==0xff01||c==0xff1f||c=='.';
   if(terminal&&c=='.'){
    if(p>a&&isdigit((unsigned char)p[-1])&&next<end&&isdigit((unsigned char)*next))terminal=false;
    if(next<end&&!whitespace((unsigned char)*next)&&*next!='\"'&&*next!='.')terminal=false;
    /* Abbreviations and ellipses are deliberately not guessed. */
    if((p>a&&p-a==1&&isalpha((unsigned char)*a))||(*next=='.'))terminal=false;
   }
   if(terminal){
    const char *z=next;
    while(z<end&&(*z=='!'||*z=='?'||*z=='"'||*z=='\''))z++;
    if(!ug_items_add(items,a,(size_t)(z-a)))return false;
    p=a=z;
    while(a<end){const char *n=a;uint32_t d=chat_uc_next(&n,end);if(!whitespace(d))break;a=n;}
    p=a;continue;
   }
   p=next;
  }
  return a==end||ug_items_add(items,a,(size_t)(end-a));
 }
 if(unit==UG_UNIT_PARAGRAPH){
  const char *a=source,*p=source;while(*p){
   if(*p=='\n'){
    const char*z=p+1;while(*z==' '||*z=='\t'||*z=='\r')z++;
    if(*z=='\n'){
     if(!ug_items_add(items,a,(size_t)(p-a)))return false;
     do{z++;while(*z==' '||*z=='\t'||*z=='\r')z++;}while(*z=='\n');
     a=p=z;continue;
    }
   }
   p++;
  }
  return a==p||ug_items_add(items,a,(size_t)(p-a));
 }
 if(unit==UG_UNIT_LINE||strchr(source,'\n')){
  const char*a=source;while(*a){const char *z=strchr(a,'\n');if(!z)z=a+strlen(a);
   const char *s=unit==UG_UNIT_LIST?number_marker(a,z):a;
   char *tmp=chat_slice(s,(size_t)(z-s));if(!tmp)return false;
   char *t=chat_trim(tmp);free(tmp);if(!t)return false;
   if(*t&&!ug_items_add(items,t,strlen(t))){free(t);return false;}
   free(t);a=*z?z+1:z;
  }return true;
 }
 const char *a=source,*p=source,*close=NULL;
 static const char *const opens[]={"\"","“","«","「","『","\x60"};
 static const char *const closes[]={"\"","”","»","」","』","\x60"};
 char brackets[32];size_t depth=0;
 while(*p){
  if(close){
   if(!strncmp(p,close,strlen(close))){
    size_t w=strlen(close);
    if(!strcmp(close,"\"")&&p[w]=='"'){p+=2*w;continue;}
    p+=w;close=NULL;
   }else p++;
   continue;
  }
  bool open=false;
  for(size_t i=0;i<sizeof opens/sizeof *opens;i++)if(!strncmp(p,opens[i],strlen(opens[i]))){close=closes[i];p+=strlen(opens[i]);open=true;break;}
  if(open)continue;
  if(*p=='('||*p=='['||*p=='{'){
   if(depth==sizeof brackets)return false;
   brackets[depth++]=*p=='('?')':*p=='['?']':'}';p++;continue;
  }
  if(*p==')'||*p==']'||*p=='}'){if(!depth||brackets[depth-1]!=*p)return false;depth--;p++;continue;}
  size_t delim=0;
  if(*p==','||*p==';')delim=1;
  else if(!strncmp(p,"、",3)||!strncmp(p,"，",3)||!strncmp(p,"；",3))delim=3;
  if(!depth&&delim){
   if(!ug_items_add(items,a,(size_t)(p-a)))return false;
   p+=delim;a=p;continue;
  }
  p++;
 }
 return !close&&!depth&&ug_items_add(items,a,(size_t)(p-a));
}
