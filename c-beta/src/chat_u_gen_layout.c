/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_gen_private.h"
static bool json_string(ChatBuf *b,const char *s){
 if(!cb_add(b,"\""))return false;
 for(const unsigned char *p=(const unsigned char*)s;*p;p++){
  if(*p=='"'||*p=='\\'){if(!cb_add(b,"\\")||!cb_addn(b,(const char*)p,1))return false;}
  else if(*p=='\n'){if(!cb_add(b,"\\n"))return false;}
  else if(*p=='\r'){if(!cb_add(b,"\\r"))return false;}
  else if(*p=='\t'){if(!cb_add(b,"\\t"))return false;}
  else if(*p<32){if(!cb_fmt(b,"\\u%04x",(unsigned)*p))return false;}
  else if(!cb_addn(b,(const char*)p,1))return false;
 }
 return cb_add(b,"\"");
}
static bool csv_string(ChatBuf *b,const char *s){
 bool quote=strpbrk(s,",\"\r\n")!=NULL;
 if(quote&&!cb_add(b,"\""))return false;
 for(const char *p=s;*p;p++){
  if(*p=='"'&&!cb_add(b,"\""))return false;
  if(!cb_addn(b,p,1))return false;
 }
 return !quote||cb_add(b,"\"");
}
static bool markdown_string(ChatBuf *b,const char *s){
 for(const char*p=s;*p;p++){
  if(*p=='|'||*p=='\\'){if(!cb_add(b,"\\"))return false;}
  if(!cb_addn(b,p,1))return false;
 }return true;
}
static bool table_layout(const UgItems *rows,ChatBuf *b){
 size_t width=0;
 for(size_t r=0;r<rows->n;r++){
  UgItems cells={0};bool ok=true;
  if(strchr(rows->v[r],'\t')){
   const char *p=rows->v[r];while(*p){
    const char *z=strchr(p,'\t');if(!z)z=p+strlen(p);
    if(!ug_items_add(&cells,p,(size_t)(z-p))){ok=false;break;}p=*z?z+1:z;
   }
  }else ok=ug_items_parse(rows->v[r],UG_UNIT_LIST,&cells);
  if(r==0)width=cells.n;
  ok=ok&&width>0&&width==cells.n;
  if(ok)ok=cb_add(b,"|");
  for(size_t j=0;j<cells.n&&ok;j++)ok=cb_add(b," ")&&markdown_string(b,cells.v[j])&&cb_add(b," |");
  if(ok)ok=cb_add(b,"\n");
  ug_items_free(&cells);
  if(!ok)return false;
  if(r==0){
   if(!cb_add(b,"|"))return false;
   for(size_t j=0;j<width;j++)if(!cb_add(b," --- |"))return false;
   if(!cb_add(b,"\n"))return false;
  }
 }
 if(b->n)b->s[--b->n]=0;
 return rows->n>0;
}
bool ug_transform_layout(const UgTransform *p,const UgItems *items,char **text){
 ChatBuf b={0};bool ok=true;
 if(p->op==UG_MARKDOWN){
  if(!table_layout(items,&b)){free(b.s);return false;}
 }else if(p->op==UG_COUNT)ok=cb_fmt(&b,"%zu",items->n);
 else{
  if(p->op==UG_JSON)ok=cb_add(&b,"[");
  for(size_t i=0;ok&&i<items->n;i++){
   const char *separator=p->op==UG_JOIN?p->term:p->op==UG_CSV||p->op==UG_JSON?",":p->op==UG_ACROSTIC?"":p->unit==UG_UNIT_WORD||p->unit==UG_UNIT_SENTENCE?" ":p->unit==UG_UNIT_PARAGRAPH?"\n\n":p->unit==UG_UNIT_LINE||p->op==UG_BULLETS||p->op==UG_NUMBERED?"\n":", ";
   if(i)ok=cb_add(&b,separator);
   if(!ok)break;
   if(p->op==UG_BULLETS)ok=cb_add(&b,"- ");
   else if(p->op==UG_NUMBERED)ok=cb_fmt(&b,"%zu. ",i+1);
   if(ok){
    if(p->op==UG_JSON)ok=json_string(&b,items->v[i]);
    else if(p->op==UG_CSV)ok=csv_string(&b,items->v[i]);
    else if(p->op==UG_ACROSTIC){const char *s=items->v[i],*z=s;chat_uc_next(&z,s+strlen(s));ok=cb_addn(&b,s,(size_t)(z-s));}
    else ok=cb_add(&b,items->v[i]);
   }
   if(b.n>UG_MAX_OUTPUT)ok=false;
  }
  if(ok&&p->op==UG_JSON)ok=cb_add(&b,"]");
 }
 if(!ok){free(b.s);return false;}*text=cb_take(&b);return *text!=NULL;
}
