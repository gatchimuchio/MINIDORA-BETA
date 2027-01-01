/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_gen_private.h"
#define UG_STAGES 12
typedef struct {UgTransform stage[UG_STAGES];size_t n;} UgPipeline;
static void pipeline_free(UgPipeline *p){
 for(size_t i=0;i<p->n;i++)ug_transform_free(&p->stage[i]);
}
static bool element(UgOperation op){
 return op==UG_UPPER||op==UG_LOWER||op==UG_TRIM||op==UG_REPLACE||op==UG_REMOVE;
}
static bool raw(UgOperation op){
 return element(op)||op==UG_PREFIX||op==UG_SUFFIX||op==UG_SPLIT;
}
static bool terminal(UgOperation op){
 return ug_is_reduction(op)||op==UG_COUNT||op==UG_JOIN||op==UG_NUMBERED||op==UG_BULLETS||
 op==UG_CSV||op==UG_JSON||op==UG_MARKDOWN||op==UG_ACROSTIC;
}
static bool listop(UgOperation op){
 return op==UG_SORT||op==UG_REVERSE||op==UG_UNIQUE||op==UG_SORT_LENGTH||
 op==UG_FIRST||op==UG_LAST||op==UG_INDEX||op==UG_SELECT||op==UG_EXCLUDE||op==UG_ROTATE||
 op==UG_SORT_NUMERIC||op==UG_DROP_FIRST||op==UG_DROP_LAST||op==UG_RANGE||op==UG_EVERY||op==UG_STARTS||op==UG_ENDS||
 op==UG_NUM_FILTER||op==UG_LENGTH_FILTER||op==UG_EXACT||op==UG_NOT_EXACT||op==UG_NOT_STARTS||op==UG_NOT_ENDS||
 (op>=UG_MAP_LENGTH&&op<=UG_REPEATED);
}
static const char *boundary(const char *a,const char *z,size_t *len){
 static const char *const sep[]={" and then ",", then "," then "," puis "," y luego "," luego "," depois "," poi "," затем ","，然后","、次に"};
 static const char *const open[]={"\"","'","“","‘","«","「","『","`"};
 static const char *const close[]={"\"","'","”","’","»","」","』","`"};
 const char *end=NULL;
 for(const char *p=a;p<z;){
  if(end){size_t n=strlen(end);if((size_t)(z-p)>=n&&!strncmp(p,end,n)){p+=n;end=NULL;}else p++;continue;}
  bool quoted=false;
  for(size_t i=0;i<sizeof open/sizeof *open;i++){
   size_t n=strlen(open[i]);
   if((size_t)(z-p)>=n&&!strncmp(p,open[i],n)&&!(i==1&&p>a&&isalnum((unsigned char)p[-1]))){end=close[i];p+=n;quoted=true;break;}
  }
  if(quoted)continue;
  for(size_t i=0;i<sizeof sep/sizeof *sep;i++){
   size_t n=strlen(sep[i]);
   if((size_t)(z-p)>=n&&!strncmp(p,sep[i],n)){*len=n;return p;}
  }
  p++;
 }
 return NULL;
}
static bool stage(const char *a,const char *z,UgPipeline *p,bool *known){
 *known=false;if(p->n>=UG_STAGES)return true;
 char *s=chat_slice(a,(size_t)(z-a));if(!s)return false;
 UgTransform *t=&p->stage[p->n++];bool ok=ug_transform_command(s,t);
 free(s);*known=ok&&t->recognized;return ok;
}
static bool transform_text(const UgTransform *op,char **source,bool *valid){
 UgTransform t=*op;t.source=*source;t.valid=true;char *s=NULL;
 bool ok=ug_transform_text(&t,&s,valid);
 if(ok&&*valid&&s&&strlen(s)<=UG_MAX_OUTPUT){free(*source);*source=s;}
 else{free(s);*valid=false;}
 return ok;
}
static bool run(UgPipeline *p,char *source,bool prior,UgAnswer *out){
 UgItems items={0};bool list=false,valid=true,ok=true;UgUnit unit=UG_UNIT_LIST;
 for(size_t i=0;i<p->n&&ok&&valid;i++){
  UgTransform *t=&p->stage[i];bool last=i+1==p->n;
  /* Binary expressions consume two independently owned operands. They
   * can be the first sequence stage, but cannot reinterpret an already
   * transformed sequence or scalar as another pair of source lists. */
  if(ug_binary_operation(t->op)){
   if(i||list||ug_binary_predicate(t->op)||ug_pair_scalar(t->op)){valid=false;break;}
   ok=ug_binary_items(t->op,source,&items,&valid);
   list=ok&&valid;unit=UG_UNIT_LIST;continue;
  }
  if(raw(t->op)){
   if(list){
    if(!element(t->op)){valid=false;break;}
    for(size_t j=0;j<items.n&&ok&&valid;j++)ok=transform_text(t,&items.v[j],&valid);
   }else ok=transform_text(t,&source,&valid);
   continue;
  }
  if(!listop(t->op)&&!terminal(t->op)){valid=false;break;}
  if(terminal(t->op)&&!last&&t->op!=UG_JOIN){valid=false;break;}
  if(!list){unit=t->unit;ok=ug_items_parse(source,unit,&items);list=ok;}
  else if(unit!=t->unit&&!(terminal(t->op)&&t->unit==UG_UNIT_LIST)){valid=false;break;}
  if(!ok)break;
  if(terminal(t->op)){
   if(ug_is_reduction(t->op)){ok=ug_reduce_sequence(t->op,&items,&out->text,&valid);break;}
   if(last){ok=ug_transform_layout(t,&items,&out->text);break;}
   /* An explicit join converts a sequence into text. */
   char *joined=NULL;ok=ug_transform_layout(t,&items,&joined);
   if(ok){free(source);source=joined;ug_items_free(&items);list=false;}else free(joined);
   continue;
  }
  if(!ug_transform_order(t,&items)){valid=false;break;}
  ok=ug_transform_select(t,&items,&valid);
 }
 if(ok&&valid&&!out->text){
  if(list){UgTransform t={0};t.unit=unit;if(!items.n&&ug_binary_operation(p->stage[0].op)){out->text=chat_dup("[]");ok=out->text!=NULL;}else ok=ug_transform_layout(&t,&items,&out->text);}
  else{out->text=source;source=NULL;}
 }
 if(ok&&valid&&out->text&&strlen(out->text)<=UG_MAX_OUTPUT){
  ChatBuf b={0};ok=cb_add(&b,prior?"採用済み直前応答;操作列=":"明示原文;操作列=");
  for(size_t i=0;i<p->n&&ok;i++){
   const UgTransform *t=&p->stage[i];
   ok=cb_fmt(&b,"%s%s(%s)",i?"→":"",ug_operation_key(t->op),ug_unit_key(t->unit));
   if(ok&&t->op==UG_NUM_FILTER)ok=cb_fmt(&b,"[%s:%s]",ug_comparison_key(t->comparison),t->term);
   if(ok&&t->op==UG_LENGTH_FILTER)ok=cb_fmt(&b,"[%s:%zu]",ug_comparison_key(t->comparison),t->n);
  }
  if(ok)ok=cb_add(&b,";中間型保持;外部作用なし");
  if(ok){out->proof=cb_take(&b);ok=out->proof!=NULL;}else free(b.s);
  out->complete=ok;
 }
 if(!out->complete){free(out->text);out->text=NULL;}
 ug_items_free(&items);free(source);return ok;
}
static bool pipeline_commands(const char *input,const char *z,const char *body,bool prior,const OutContract *format,UgAnswer *out){
 size_t len=0;const char *next=boundary(input,z,&len);if(!next)return true;
 UgPipeline p={0};bool known=false,ok=stage(input,next,&p,&known);
 if(!ok||!known){pipeline_free(&p);return ok;}
 out->recognized=out->exclusive=true;
 const char *a=next+len;
 while(ok&&known){
  next=boundary(a,z,&len);
  ok=stage(a,next?next:z,&p,&known);
  if(!next)break;
  a=next+len;
 }
 if(ok&&known&&body){
  char *source=prior?chat_dup(body):ug_operand(body,strlen(body));
  if(!source)ok=false;
  else if(!*source||strlen(source)>UG_MAX_OUTPUT||!chat_utf8(source))free(source);
  else {
   ok=run(&p,source,prior,out);
   if(ok&&out->complete)ok=ug_transform_contract(p.stage[p.n-1].op,format,out);
  }
 }
 pipeline_free(&p);return ok;
}
bool ug_pipeline(const char *input,const char *previous,const OutContract *format,UgAnswer *out){
 size_t width=0;const char *z=ug_colon(input,&width);
 if(z)return pipeline_commands(input,z,z+width,false,format,out);
 char *command=NULL;if(!ug_prior_command(input,&command))return false;
 if(!command)return true;
 bool ok=pipeline_commands(command,command+strlen(command),previous,true,format,out);
 free(command);return ok;
}
