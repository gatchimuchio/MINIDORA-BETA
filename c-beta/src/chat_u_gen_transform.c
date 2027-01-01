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

/* Binary finite collections. The source separator belongs to the outer
 * expression only; quoted/parenthesized data never creates another
 * operand. Set equality is exact item equality, not semantic synonymy.
 * A multiset retains multiplicity as an independent coordinate. */
bool ug_binary_operation(UgOperation op){return op>=UG_SET_UNION&&op<=UG_PAIR_CORRELATION;}
bool ug_binary_predicate(UgOperation op){return op>=UG_SET_SUBSET&&op<=UG_BAG_EQUAL;}
bool ug_pair_scalar(UgOperation op){return op>=UG_PAIR_DOT&&op<=UG_PAIR_CORRELATION;}
static bool pair_operation(UgOperation op){return op>=UG_PAIR_ADD&&op<=UG_PAIR_CORRELATION;}
static const char *binary_boundary(const char *s){
 static const char *const opens[]={"\"","“","«","「","『","\x60"};
 static const char *const closes[]={"\"","”","»","」","』","\x60"};
 char brackets[32];size_t depth=0;const char *close=NULL,*found=NULL;
 for(const char *p=s;*p;){
  if(close){
   size_t n=strlen(close);
   if(!strncmp(p,close,n)){
    if(n==1&&*close=='"'&&p[1]=='"'){p+=2;continue;}
    close=NULL;p+=n;
   }else p++;
   continue;
  }
  bool opened=false;
  for(size_t j=0;j<sizeof opens/sizeof *opens;j++){
   size_t n=strlen(opens[j]);
   if(!strncmp(p,opens[j],n)){close=closes[j];p+=n;opened=true;break;}
  }
  if(opened)continue;
  if(*p=='('||*p=='['||*p=='{'){
   if(depth==sizeof brackets)return NULL;
   brackets[depth++]=*p=='('?')':*p=='['?']':'}';p++;continue;
  }
  if(*p==')'||*p==']'||*p=='}'){
   if(!depth||brackets[depth-1]!=*p)return NULL;
   depth--;p++;continue;
  }
  if(!depth&&!strncmp(p," | ",3)){
   if(found)return NULL;
   found=p;p+=3;continue;
  }
  p++;
 }
 return close||depth?NULL:found;
}
static bool binary_operand(const char *s,size_t n,UgItems *items){
 char *raw=chat_slice(s,n);if(!raw)return false;
 char *clean=chat_trim(raw);free(raw);if(!clean)return false;
 bool ok=*clean&&(!strcmp(clean,"[]")||ug_items_parse(clean,UG_UNIT_LIST,items));
 free(clean);return ok;
}
static bool binary_parse(const char *source,UgItems *a,UgItems *b){
 if(!source)return false;
 const char *sep=binary_boundary(source);
 if(!sep)return false;
 return binary_operand(source,(size_t)(sep-source),a)&&
        binary_operand(sep+3,strlen(sep+3),b);
}
static size_t frequency(const UgItems *items,const char *s,size_t before){
 size_t n=0;
 if(before>items->n)before=items->n;
 for(size_t j=0;j<before;j++)if(!strcmp(items->v[j],s))n++;
 return n;
}
static bool append_exact(UgItems *out,const char *s){
 if(out->n==UG_MAX_ITEMS||strlen(s)>UG_MAX_TERM)return false;
 char *copy=chat_dup(s);if(!copy)return false;
 out->v[out->n++]=copy;return true;
}
static bool collection_projection(UgOperation op,const UgItems *a,const UgItems *b,UgItems *out){
 for(size_t i=0;i<a->n;i++){
  const char *s=a->v[i];
  size_t previous=frequency(a,s,i),other=frequency(b,s,b->n);
  bool keep=false;
  switch(op){
   case UG_SET_UNION:keep=!previous;break;
   case UG_SET_INTERSECTION:keep=!previous&&other>0;break;
   case UG_SET_DIFFERENCE:case UG_SET_SYMMETRIC:keep=!previous&&!other;break;
   case UG_BAG_UNION:case UG_BAG_SUM:keep=true;break;
   case UG_BAG_INTERSECTION:keep=previous<other;break;
   case UG_BAG_DIFFERENCE:keep=previous>=other;break;
   default:return false;
  }
  if(keep&&!append_exact(out,s))return false;
 }
 for(size_t i=0;i<b->n;i++){
  const char *s=b->v[i];size_t previous=frequency(b,s,i),other=frequency(a,s,a->n);
  bool keep=(op==UG_SET_UNION||op==UG_SET_SYMMETRIC)?!previous&&!other:
            op==UG_BAG_UNION?previous>=other:op==UG_BAG_SUM;
  if(keep&&!append_exact(out,s))return false;
 }
 return true;
}
static bool inclusion(const UgItems *a,const UgItems *b,bool multiset){
 for(size_t i=0;i<a->n;i++){
  size_t n=frequency(b,a->v[i],b->n);
  if(!n||(multiset&&frequency(a,a->v[i],i+1)>n))return false;
 }
 return true;
}
static bool disjoint(const UgItems *a,const UgItems *b){
 for(size_t i=0;i<a->n;i++)if(frequency(b,a->v[i],b->n))return false;
 return true;
}
/* Ordered dimensionless decimal pairs. No zip truncation, broadcasting,
 * implicit unit conversion, or coercion of missing/invalid coordinates.
 * Reductions and elementwise projections use distinct result types. */
static bool pair_numbers(const UgItems*a,const UgItems*b,long double*x,long double*y){
 if(!a->n||a->n!=b->n)return false;
 for(size_t i=0;i<a->n;i++)if(!ug_decimal(a->v[i],x+i)||!ug_decimal(b->v[i],y+i))return false;
 return true;
}
static bool pair_text(long double x,char**text){
 if(!isfinite(x))return false;
 if(x==0)x=0;
 char s[128];int n=snprintf(s,sizeof s,"%.12Lg",x);
 if(n<=0||(size_t)n>=sizeof s)return false;
 *text=chat_dup(s);return *text!=NULL;
}
static bool pair_projection(UgOperation op,const UgItems*a,const UgItems*b,UgItems*out){
 long double x[UG_MAX_ITEMS],y[UG_MAX_ITEMS];
 if(!pair_numbers(a,b,x,y))return false;
 for(size_t i=0;i<a->n;i++){
  long double v;
  switch(op){
   case UG_PAIR_ADD:v=x[i]+y[i];break;
   case UG_PAIR_SUB:v=x[i]-y[i];break;
   case UG_PAIR_MUL:v=x[i]*y[i];break;
   case UG_PAIR_DIV:if(y[i]==0)return false;v=x[i]/y[i];break;
   case UG_PAIR_MIN:v=fminl(x[i],y[i]);break;
   case UG_PAIR_MAX:v=fmaxl(x[i],y[i]);break;
   default:return false;
  }
  if(!pair_text(v,&out->v[out->n]))return false;
  out->n++;
 }
 return true;
}
static bool pair_scalar_value(UgOperation op,const UgItems*a,const UgItems*b,long double*out){
 long double x[UG_MAX_ITEMS],y[UG_MAX_ITEMS];
 if(!pair_numbers(a,b,x,y))return false;
 if((op==UG_PAIR_COV_SAMPLE||op==UG_PAIR_CORRELATION)&&a->n<2)return false;
 long double mx=0,my=0,c=0,vx=0,vy=0,dot=0,l1=0,l2=0;
 for(size_t i=0;i<a->n;i++){
  long double n=(long double)(i+1),dx=x[i]-mx,dy=y[i]-my;
  mx+=dx/n;my+=dy/n;
  c+=dx*(y[i]-my);vx+=dx*(x[i]-mx);vy+=dy*(y[i]-my);
  dot+=x[i]*y[i];l1+=fabsl(x[i]-y[i]);l2=hypotl(l2,x[i]-y[i]);
 }
 switch(op){
  case UG_PAIR_DOT:*out=dot;break;
  case UG_PAIR_MANHATTAN:*out=l1;break;
  case UG_PAIR_EUCLIDEAN:*out=l2;break;
  case UG_PAIR_COV_POP:*out=c/(long double)a->n;break;
  case UG_PAIR_COV_SAMPLE:*out=c/(long double)(a->n-1);break;
  case UG_PAIR_CORRELATION:
   if(vx<=0||vy<=0)return false;
   *out=fmaxl(-1,fminl(1,c/sqrtl(vx)/sqrtl(vy)));break;
  default:return false;
 }
 return isfinite(*out);
}
bool ug_binary_items(UgOperation op,const char *source,UgItems *items,bool *valid){
 *valid=false;if(!ug_binary_operation(op)||ug_binary_predicate(op)||ug_pair_scalar(op))return true;
 UgItems a={0},b={0},out={0};
 bool parsed=binary_parse(source,&a,&b);
 bool ok=parsed&&(pair_operation(op)?pair_projection(op,&a,&b,&out):collection_projection(op,&a,&b,&out));
 ug_items_free(&a);ug_items_free(&b);
 if(ok){*items=out;*valid=true;}else ug_items_free(&out);
 return true;
}
static const char *binary_truth(UgLocale locale,bool value){
 static const char *const yes[]={"Yes","Oui","Sí","Sim","Sì","Да","हाँ","是","はい"};
 static const char *const no[]={"No","Non","No","Não","No","Нет","नहीं","否","いいえ"};
 if((unsigned)locale>=UG_LOCALES)locale=UG_EN;
 return value?yes[locale]:no[locale];
}
bool ug_binary_answer(const UgTransform *p,const char *source,char **text,bool *complete){
 *text=NULL;*complete=false;
 if(ug_pair_scalar(p->op)){
  UgItems a={0},b={0};long double value=0;
  bool valid=binary_parse(source,&a,&b)&&pair_scalar_value(p->op,&a,&b,&value);
  ug_items_free(&a);ug_items_free(&b);
  if(!valid)return true;
  *complete=pair_text(value,text);return *complete;
 }
 if(ug_binary_predicate(p->op)){
  UgItems a={0},b={0};bool valid=binary_parse(source,&a,&b);
  if(valid){
   bool value=false;
   switch(p->op){
    case UG_SET_SUBSET:value=inclusion(&a,&b,false);break;
    case UG_SET_EQUAL:value=inclusion(&a,&b,false)&&inclusion(&b,&a,false);break;
    case UG_SET_DISJOINT:value=disjoint(&a,&b);break;
    case UG_BAG_SUBSET:value=inclusion(&a,&b,true);break;
    case UG_BAG_EQUAL:value=inclusion(&a,&b,true)&&inclusion(&b,&a,true);break;
    default:valid=false;break;
   }
   if(valid)*text=chat_dup(binary_truth(p->locale,value));
  }
  ug_items_free(&a);ug_items_free(&b);
  *complete=valid&&*text!=NULL;return !valid||*complete;
 }
 UgItems items={0};bool valid=false;
 bool ok=ug_binary_items(p->op,source,&items,&valid);
 if(ok&&valid){
  if(!items.n){*text=chat_dup("[]");ok=*text!=NULL;}
  else ok=ug_transform_layout(p,&items,text);
 }
 ug_items_free(&items);
 if(ok&&valid&&*text&&strlen(*text)<=UG_MAX_OUTPUT)*complete=true;
 if(!*complete){free(*text);*text=NULL;}
 return ok;
}

bool ug_transform_render(const UgTransform *p,char **text,bool *complete){
 *text=NULL;*complete=false;
 if(!p->valid)return true;
 if(ug_binary_operation(p->op))return ug_binary_answer(p,p->source,text,complete);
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
