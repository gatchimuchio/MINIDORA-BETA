/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_gen_private.h"
static bool interleave(const UgTransform *p,UgItems *items){
 /* A complete interleave has two explicitly separated independent lists.
  * Both sequences retain every value and their respective order. */
 const char *bar=strstr(p->source," | ");if(!bar||strstr(bar+3," | "))return false;
 char *first=chat_slice(p->source,(size_t)(bar-p->source));if(!first)return false;
 UgItems a={0},b={0};
 bool ok=ug_items_parse(first,UG_UNIT_LIST,&a)&&ug_items_parse(bar+3,UG_UNIT_LIST,&b);free(first);
 for(size_t i=0;ok&&(i<a.n||i<b.n);i++){
  if(i<a.n)ok=ug_items_add(items,a.v[i],strlen(a.v[i]));
  if(ok&&i<b.n)ok=ug_items_add(items,b.v[i],strlen(b.v[i]));
 }ug_items_free(&a);ug_items_free(&b);return ok;
}
bool ug_transform_render(const UgTransform *p,char **text,bool *complete){
 *text=NULL;*complete=false;
 if(!p->valid)return true;
 if(p->op==UG_UPPER||p->op==UG_LOWER||p->op==UG_REPLACE||p->op==UG_REMOVE||
   p->op==UG_PREFIX||p->op==UG_SUFFIX||p->op==UG_SPLIT||p->op==UG_TRIM)return ug_transform_text(p,text,complete);
 UgItems items={0};bool valid=p->op==UG_INTERLEAVE?interleave(p,&items):ug_items_parse(p->source,p->unit,&items);
 if(valid&&ug_is_reduction(p->op)){
  bool ok=ug_reduce_sequence(p->op,&items,text,complete);ug_items_free(&items);return ok;
 }
 if(valid)valid=ug_transform_order(p,&items);
 if(valid&&!ug_transform_select(p,&items,&valid)){ug_items_free(&items);return false;}
 if(valid)valid=ug_transform_layout(p,&items,text);
 ug_items_free(&items);*complete=valid&&*text!=NULL;return true;
}
