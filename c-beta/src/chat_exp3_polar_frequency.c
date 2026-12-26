/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_polar_private.h"
/* Frequency is independent from a particular occurrence. Preserve the
   recurrence domain and distinguish an existential frequency from universal. */
enum {F3_EVER=1,F3_NEVER,F3_ALWAYS,F3_OFTEN,F3_USUALLY,F3_SOMETIMES,F3_RARE,F3_ONLY_SOME,F3_COUNT};
typedef struct {int kind,unit,lo,hi;size_t a,z;bool neg;} F3Freq;
typedef struct {EpRange actor,object;char lemma[80];int tense;bool copula;F3Freq freq;} F3Frame;
static int f3_kind(const char*s){
 if(EP_IS(s,"ever"))return F3_EVER;
 if(EP_IS(s,"never"))return F3_NEVER;
 if(EP_IS(s,"always"))return F3_ALWAYS;
 if(EP_IS(s,"often","frequently"))return F3_OFTEN;
 if(EP_IS(s,"usually","normally","typically","generally"))return F3_USUALLY;
 if(EP_IS(s,"sometimes","occasionally"))return F3_SOMETIMES;
 if(EP_IS(s,"rarely","seldom"))return F3_RARE;
 return 0;
}
static int f3_unit(const char*s){if(EP_IS(s,"day","days","daily"))return 1;if(EP_IS(s,"week","weeks","weekly"))return 2;if(EP_IS(s,"month","months","monthly"))return 3;if(EP_IS(s,"year","years","yearly","annually"))return 4;return 0;}
static int f3_num(const char*s){
 static const char*const n[]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty"};
 for(size_t i=0;i<sizeof n/sizeof*n;i++)if(!strcmp(s,n[i]))return(int)i;
 if(!*s)return -1;
 int v=0;for(const char*p=s;*p;p++){if(!isdigit((unsigned char)*p))return -1;v=v*10+*p-'0';if(v>10000)return -1;}return v;
}
static bool f3_marker(const EpTokens*t,size_t a,F3Freq*f){
 size_t j=a;bool not=false;if(ep_eq(t,j,"not")){not=true;j++;}if(j>=t->n)return false;
 int kind=f3_kind(t->w[j].k);if(kind){*f=(F3Freq){kind,0,0,0,a,j+1,not};return true;}
 if(ep_eq(t,j,"only")&&ep_eq(t,j+1,"sometimes")){*f=(F3Freq){F3_ONLY_SOME,0,0,0,a,j+2,not};return true;}
 int unit=f3_unit(t->w[j].k);
 if(unit&&EP_IS(t->w[j].k,"daily","weekly","monthly","yearly","annually")&&j+1==t->n){*f=(F3Freq){F3_COUNT,unit,1,10001,a,j+1,not};return true;}
 if(ep_eq(t,j,"every")&&j+1<t->n&&f3_unit(t->w[j+1].k)){*f=(F3Freq){F3_COUNT,f3_unit(t->w[j+1].k),1,10001,a,j+2,not};return true;}
 int mode=0;
 if(ep_eq(t,j,"exactly"))j++;
 else if(ep_eq(t,j,"at")&&(ep_eq(t,j+1,"least")||ep_eq(t,j+1,"most"))){mode=ep_eq(t,j+1,"least")?1:-1;j+=2;}
 else if((ep_eq(t,j,"more")||ep_eq(t,j,"less")||ep_eq(t,j,"fewer"))&&ep_eq(t,j+1,"than")){mode=ep_eq(t,j,"more")?2:-2;j+=2;}
 if(j>=t->n)return false;
 int n=ep_eq(t,j,"once")?1:ep_eq(t,j,"twice")?2:f3_num(t->w[j].k);
 if(n<0)return false;
 if(!EP_IS(t->w[j].k,"once","twice")){j++;if(!ep_eq(t,j,"times")&&!ep_eq(t,j,"time"))return false;}
 j++;
 if(!ep_eq(t,j,"a")&&!ep_eq(t,j,"per")&&!ep_eq(t,j,"each"))return false;
 j++;
 if(j>=t->n||!(unit=f3_unit(t->w[j].k)))return false;
 int lo=n,hi=n;if(mode>0){hi=10001;if(mode==2)lo++;}else if(mode<0){lo=0;if(mode==-2)hi--;}
 if(hi<lo)return false;
 *f=(F3Freq){F3_COUNT,unit,lo,hi,a,j+1,not};return true;
}
static bool f3_strip(const EpTokens*t,EpTokens*x,F3Freq*f){
 if(t->bad)return false;
 size_t found=0;
 for(size_t j=0;j<t->n;j++){
  F3Freq y={0};if(f3_marker(t,j,&y)){if(found++)return false;*f=y;j=y.z-1;}
 }
 if(found!=1)return false;
 *x=(EpTokens){0};
 for(size_t j=0;j<t->n;j++)if(j<f->a||j>=f->z)x->w[x->n++]=t->w[j];
 return true;
}
static int f3_time(const char*s){return EP_IS(s,"do","does","is","are","am")?2:EP_IS(s,"did","was","were")?1:0;}
static bool f3_parse(const Knowledge*k,const EpTokens*t,bool q,int tense,F3Frame*f){
 if(t->n<2)return false;
 size_t start=q?1:0;
 if(q&&!f3_time(t->w[0].k))return false;
 if(q)tense=f3_time(t->w[0].k);
 if(q&&ep_eq(t,start,"not")){f->freq.neg=!f->freq.neg;start++;}
 for(size_t j=start+1;j<t->n;j++){
  F3Frame a=*f;a.tense=tense;a.actor=(EpRange){start,j};
  if(!ep_np(t,a.actor,false))continue;
  size_t p=j;bool cop=false;unsigned forms=q?LX_BASE:tense==1?LX_PAST:LX_BASE|LX_THIRD;
  if(q)cop=ep_be(t->w[0].k);
  else if(ep_do(t->w[p].k)||ep_be(t->w[p].k)){if(f3_time(t->w[p].k)!=tense)continue;cop=ep_be(t->w[p].k);forms=LX_BASE;p++;}
  if(p>=t->n)continue;
  if(ep_eq(t,p,"not")){a.freq.neg=!a.freq.neg;p++;if(p>=t->n)continue;}
  if(cop){a.copula=true;a.object=(EpRange){p,t->n};if(!ep_np(t,a.object,false))continue;strcpy(a.lemma,"be");}
  else{if(ep_det(t->w[p].k)||ep_prep(t->w[p].k)||t->w[p].name||!ep_lemma(k,t->w[p].k,forms,NULL,a.lemma))continue;p++;a.object=(EpRange){p,t->n};if(p<t->n&&!ep_np(t,a.object,false))continue;}
  *f=a;return true;
 }
 return false;
}
static int f3_compare(F3Freq source,F3Freq q){
 int v=0;
 if(source.kind==F3_COUNT&&q.kind==F3_COUNT&&source.unit==q.unit&&!source.neg){
  if(source.lo>=q.lo&&source.hi<=q.hi)v=1;
  else if(source.lo>q.hi||source.hi<q.lo)v=-1;
 }else if(q.kind!=F3_COUNT&&source.kind!=F3_COUNT){
  if(source.kind==q.kind)v=source.neg?-1:1;
  else if(!source.neg){
   if(source.kind==F3_NEVER)v=q.kind==F3_NEVER?1:-1;
   else if(source.kind==F3_ALWAYS)v=(q.kind==F3_NEVER||q.kind==F3_RARE||q.kind==F3_ONLY_SOME)?-1:1;
   else if(source.kind==F3_RARE){if(q.kind==F3_NEVER||q.kind==F3_ALWAYS)v=-1;else if(q.kind==F3_EVER||q.kind==F3_SOMETIMES)v=1;}
   else if(source.kind==F3_ONLY_SOME){if(q.kind==F3_NEVER||q.kind==F3_ALWAYS)v=-1;else if(q.kind==F3_EVER||q.kind==F3_SOMETIMES)v=1;}
   else if(q.kind==F3_EVER||q.kind==F3_SOMETIMES)v=1;
   else if(q.kind==F3_NEVER)v=-1;
   else if(source.kind==F3_USUALLY&&q.kind==F3_OFTEN)v=1;
  }else if(source.kind==F3_NEVER&&(q.kind==F3_EVER||q.kind==F3_SOMETIMES))v=1;
  else if(source.kind==F3_EVER&&q.kind==F3_NEVER)v=1;
 }else if(!source.neg&&source.kind==F3_COUNT){
   if(q.kind==F3_EVER||q.kind==F3_SOMETIMES)v=source.lo>0?1:source.hi==0?-1:0;
   if(q.kind==F3_NEVER)v=source.lo>0?-1:source.hi==0?1:0;
 }
 return q.neg?-v:v;
}
static bool f3_safe(const EpTokens*t){
 for(size_t j=0;j<t->n;j++)if(ep_uncertain(t->w[j].k)||ep_report(t->w[j].k)||ep_conj(t->w[j].k)||t->w[j].comma)return false;
 return true;
}
bool reading_exp3_polar_frequency(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
 (void)i;if(!k||!body||!q||!out||!polar||out->n||strlen(body)>65536||strlen(q)>4096)return true;
 *polar=false;
 EpTokens qt=ep_tokens((EpSpan){q,q+strlen(q)}),u={0};F3Frame want={0};
 if(!f3_strip(&qt,&u,&want.freq)||!f3_safe(&u)||!f3_parse(k,&u,true,0,&want))return true;
 EpPick pick={0};const char*p=body;EpSpan s;size_t n=0;
 while(ep_sentence(&p,&s)&&++n<=1024){
  if(!ep_clean(s))continue;
  EpTokens st=ep_tokens(s),v={0};F3Frame x={0};
  if(!f3_strip(&st,&v,&x.freq)||!f3_safe(&v)||!f3_parse(k,&v,false,want.tense,&x))continue;
  if(want.copula!=x.copula||strcmp(want.lemma,x.lemma)||!ep_same(&u,want.actor,&v,x.actor,false))continue;
  bool a=want.object.a<want.object.z,b=x.object.a<x.object.z;if(a!=b||(a&&!ep_same(&u,want.object,&v,x.object,true)))continue;
  ep_pick(&pick,f3_compare(x.freq,want.freq),s,(EpSpan){0});
 }
 return ep_finish(&pick,out,polar,"提示資料（頻度・反復領域）","reading-exp3-polar-frequency-v1");
}
