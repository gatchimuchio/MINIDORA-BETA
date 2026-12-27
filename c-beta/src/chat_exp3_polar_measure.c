/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_polar_private.h"
#include <float.h>
/* Closed/open interval constraints on an explicit measured attribute.
   Compatible observations intersect; no closed-world default is used. */
typedef struct {long double lo,hi;
 bool lop,hip;} M3Interval;
typedef struct {const char*name;
 int dimension;
 long double scale,offset;} M3Unit;
typedef struct {char actor[384];unsigned axis;
 int tense;
 M3Interval v;
 long double scale,offset;
 bool neg;} M3Frame;
enum {M3_LENGTH=1,M3_WIDTH,M3_HEIGHT,M3_DEPTH,M3_MASS,M3_AGE,M3_DURATION,M3_SPEED,M3_TEMP,M3_PRICE,M3_SHARE,M3_POPULATION};
static const M3Unit m3_units[]={
 {"meter",1,1,0},{"meters",1,1,0},{"metre",1,1,0},{"metres",1,1,0},{"m",1,1,0},{"cm",1,.01L,0},{"centimeters",1,.01L,0},{"centimetres",1,.01L,0},{"mm",1,.001L,0},{"km",1,1000,0},{"kilometers",1,1000,0},{"kilometres",1,1000,0},{"inch",1,.0254L,0},{"inches",1,.0254L,0},{"feet",1,.3048L,0},{"foot",1,.3048L,0},{"ft",1,.3048L,0},{"miles",1,1609.344L,0},{"mile",1,1609.344L,0},
 {"kg",2,1,0},{"kilograms",2,1,0},{"kilogram",2,1,0},{"g",2,.001L,0},{"grams",2,.001L,0},{"gram",2,.001L,0},{"pounds",2,.45359237L,0},{"lb",2,.45359237L,0},
 {"year",3,1,0},{"years",3,1,0},{"month",4,1,0},{"months",4,1,0},{"day",5,86400,0},{"days",5,86400,0},{"hour",5,3600,0},{"hours",5,3600,0},{"minutes",5,60,0},{"minute",5,60,0},{"seconds",5,1,0},{"second",5,1,0},
 {"kph",6,1,0},{"mph",6,1.609344L,0},{"celsius",7,1,0},{"fahrenheit",7,5.0L/9,-32.0L*5/9},
 {"dollars",8,1,0},{"dollar",8,1,0},{"usd",8,1,0},{"percent",9,1,0},{"people",10,1,0}
};
static unsigned m3_axis(const char*s){
 if(EP_IS(s,"long","length"))return M3_LENGTH;
 if(EP_IS(s,"wide","width"))return M3_WIDTH;
 if(EP_IS(s,"tall","high","height"))return M3_HEIGHT;
 if(EP_IS(s,"deep","depth"))return M3_DEPTH;
 if(EP_IS(s,"heavy","weight","mass","weigh","weighs","weighed"))return M3_MASS;
 if(EP_IS(s,"old","age"))return M3_AGE;
 if(EP_IS(s,"duration","last","lasts","lasted"))return M3_DURATION;
 if(EP_IS(s,"fast","speed"))return M3_SPEED;
 if(EP_IS(s,"temperature"))return M3_TEMP;
 if(EP_IS(s,"price","cost","costs"))return M3_PRICE;
 if(EP_IS(s,"share","percentage"))return M3_SHARE;
 if(EP_IS(s,"population"))return M3_POPULATION;
 return 0;
}
static int m3_dim(unsigned a){return a<=M3_DEPTH?1:a==M3_MASS?2:a==M3_AGE?3:a==M3_DURATION?5:a==M3_SPEED?6:a==M3_TEMP?7:a==M3_PRICE?8:a==M3_SHARE?9:a==M3_POPULATION?10:0;}
static bool m3_num(const EpTokens*t,size_t*j,long double*v){
 if(*j>=t->n)return false;
 const char*s=t->w[*j].k;static const char*const names[]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty"};
 for(size_t i=0;i<sizeof names/sizeof*names;i++)if(!strcmp(s,names[i])){*v=(long double)i;(*j)++;
 return true;}
 if(!isdigit((unsigned char)*s))return false;
 char*end=NULL;
 long double x=strtold(s,&end);
 if(*end||!isfinite(x)||x>1e12L)return false;
 size_t i=(*j)++;
 if(i&&t->w[i].raw.a>t->w[i-1].raw.z&&t->w[i].raw.a[-1]=='-')return false;
 if(*j<t->n&&t->w[i].raw.z+1==t->w[*j].raw.a&&*t->w[i].raw.z=='.'){
  long double frac=0,base=1;
 for(const char*p=t->w[*j].k;*p;p++){if(!isdigit((unsigned char)*p))return false;base*=10;frac=frac*10+*p-'0';}
  x+=frac/base;(*j)++;
 }*v=x;
 return true;
}
static const M3Unit*m3_unit(const EpTokens*t,size_t*j){
 if(*j>=t->n)return NULL;
 if(ep_eq(t,*j,"degrees")||ep_eq(t,*j,"degree"))(*j)++;
 if(*j>=t->n)return NULL;
 for(size_t i=0;i<sizeof m3_units/sizeof*m3_units;i++)if(ep_eq(t,*j,m3_units[i].name)){(*j)++;
 return m3_units+i;}return NULL;
}
static bool m3_actor(const EpTokens*t,EpRange r,M3Frame*f){
 if(!ep_np(t,r,false))return false;
 if(ep_det(t->w[r.a].k))r.a++;
 if(r.a+2<r.z&&m3_axis(t->w[r.a].k)&&ep_eq(t,r.a+1,"of")){f->axis=m3_axis(t->w[r.a].k);r.a+=2;
 if(ep_det(t->w[r.a].k))r.a++;}
 else if(r.z==r.a+2&&m3_axis(t->w[r.z-1].k)){
  const char*s=t->w[r.a].k;
 size_t n=strlen(s);
 if(n>2&&!strcmp(s+n-2,"'s")){f->axis=m3_axis(t->w[r.z-1].k);snprintf(f->actor,sizeof f->actor,"%.*s",(int)(n-2),s);
 return true;}
 }
 ChatBuf b={0};
 for(size_t j=r.a;j<r.z;j++)if((j>r.a&&!cb_add(&b," "))||!cb_add(&b,t->w[j].k)){free(b.s);
 return false;}
 if(!b.s||b.n>=sizeof f->actor){free(b.s);
 return false;}snprintf(f->actor,sizeof f->actor,"%s",b.s);free(b.s);
 return true;
}
static bool m3_pred(const EpTokens*t,size_t j,M3Frame*f,bool q){
 if(j>=t->n)return false;
 bool neg=false;
 if(ep_eq(t,j,"not")){neg=true;j++;}
 if(j>=t->n)return false;
 int mode=0;
 if(ep_eq(t,j,"exactly"))j++;
 else if(ep_eq(t,j,"at")&&(ep_eq(t,j+1,"least")||ep_eq(t,j+1,"most"))){mode=ep_eq(t,j+1,"least")?1:-1;j+=2;}
 else if(EP_IS(t->w[j].k,"more","greater","less","fewer")&&ep_eq(t,j+1,"than")){mode=EP_IS(t->w[j].k,"more","greater")?2:-2;j+=2;}
 else if(EP_IS(t->w[j].k,"over","under")){mode=ep_eq(t,j,"over")?2:-2;j++;}
 else if(ep_eq(t,j,"between")){mode=3;j++;}
 else if(ep_eq(t,j,"no")&&(ep_eq(t,j+1,"more")||ep_eq(t,j+1,"less"))&&ep_eq(t,j+2,"than")){mode=ep_eq(t,j+1,"more")?-1:1;j+=3;}
 long double a=0,b=0;
 if(!m3_num(t,&j,&a))return false;
 const M3Unit*u=NULL;
 if(mode==3){if(!ep_eq(t,j,"and"))return false;j++;
 if(!m3_num(t,&j,&b))return false;}
 u=m3_unit(t,&j);
 if(!u)return false;
 if(j<t->n){unsigned ax=m3_axis(t->w[j].k);
 if(!ax||(f->axis&&f->axis!=ax))return false;
 f->axis=ax;j++;}
 if(j!=t->n||!f->axis||m3_dim(f->axis)!=u->dimension)return false;
 f->scale=u->scale;f->offset=u->offset;
 a=a*u->scale+u->offset;b=b*u->scale+u->offset;
 if(neg){if(q)f->neg=!f->neg;else if(mode==1)mode=-2;else if(mode==-1)mode=2;else if(mode==2)mode=-1;else if(mode==-2)mode=1;else return false;}
 f->v=(M3Interval){-LDBL_MAX,LDBL_MAX,false,false};
 if(!mode)f->v.lo=f->v.hi=a;
 else if(mode==3){if(a>b)return false;f->v.lo=a;f->v.hi=b;}
 else if(mode>0){f->v.lo=a;f->v.lop=mode==2;}
 else {f->v.hi=a;f->v.hip=mode==-2;}
 return true;
}
static int m3_time(const char*s){return EP_IS(s,"did","was","were","weighed","lasted")?1:EP_IS(s,"do","does","is","are","am","weigh","weighs","last","lasts","cost","costs")?2:0;}
static bool m3_parse(const EpTokens*t,M3Frame*f,bool q){
 if(t->n<4||t->bad)return false;
 for(size_t j=0;j<t->n;j++)if(EP_IS(t->w[j].k,"if","unless","perhaps","maybe","about","around","approximately","almost","nearly","or","but","might","could","would","should","may")||ep_report(t->w[j].k))return false;
 size_t start=q?1:0;
 bool neg=q&&ep_eq(t,start,"not");
 if(neg)start++;
 int time=q?m3_time(t->w[0].k):0;
 if(q&&!time)return false;
 for(size_t j=start+1;j<t->n;j++){
  M3Frame a={0};a.neg=neg;a.tense=time;
 if(!m3_actor(t,(EpRange){start,j},&a))continue;
  size_t p=j;
 if(q&&ep_do(t->w[0].k)){a.axis=m3_axis(t->w[p].k);
 if(!EP_IS(t->w[p].k,"weigh","cost","last"))continue;
 p++;}
  else if(!q){a.tense=m3_time(t->w[p].k);
 if(!a.tense)continue;
 if(!ep_be(t->w[p].k)){unsigned ax=m3_axis(t->w[p].k);
 if(!ax||(a.axis&&ax!=a.axis))continue;
 a.axis=ax;}p++;}
  if(m3_pred(t,p,&a,q)){*f=a;
 return true;}
 }return false;
}
static int m3_cmp(long double a,long double b){if(a==b)return 0;
 long double d=a-b,scale=fmaxl(1,fmaxl(fabsl(a),fabsl(b)));
 if(fabsl(d)<=8.0L*LDBL_EPSILON*scale)return 0;
 return d<0?-1:1;}
static bool m3_empty(M3Interval a){int c=m3_cmp(a.lo,a.hi);
 return c>0||(!c&&(a.lop||a.hip));}
static bool m3_subset(M3Interval a,M3Interval b){int x=m3_cmp(a.lo,b.lo),y=m3_cmp(a.hi,b.hi);
 return (x>0||(!x&&(!b.lop||a.lop)))&&(y<0||(!y&&(!b.hip||a.hip)));}
static M3Interval m3_cross(M3Interval a,M3Interval b){int x=m3_cmp(a.lo,b.lo),y=m3_cmp(a.hi,b.hi);
 if(x<0){a.lo=b.lo;a.lop=b.lop;}else if(!x)a.lop|=b.lop;
 if(y>0){a.hi=b.hi;a.hip=b.hip;}else if(!y)a.hip|=b.hip;
 return a;}
bool reading_exp3_polar_measure(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
 (void)k;(void)i;
 if(!body||!q||!out||!polar||out->n||strlen(body)>65536||strlen(q)>4096)return true;
 *polar=false;
 EpTokens qt=ep_tokens((EpSpan){q,q+strlen(q)});
 M3Frame want={0};
 if(!m3_parse(&qt,&want,true))return true;
 M3Interval v={-LDBL_MAX,LDBL_MAX,false,false};EpSpan low={0},high={0};
 const char*p=body;EpSpan s;
 size_t n=0;bool converted=false;
 while(ep_sentence(&p,&s)&&++n<=1024){if(!ep_clean(s))continue;
 EpTokens t=ep_tokens(s);
 M3Frame x={0};
 if(!m3_parse(&t,&x,false)||x.axis!=want.axis||x.tense!=want.tense||strcmp(x.actor,want.actor))continue;
  if(x.scale!=want.scale||x.offset!=want.offset)converted=true;
  int l=m3_cmp(x.v.lo,v.lo),h=m3_cmp(x.v.hi,v.hi);
 if(l>0||(!l&&x.v.lop&&!v.lop))low=s;
 if(h<0||(!h&&x.v.hip&&!v.hip))high=s;
 v=m3_cross(v,x.v);
 if(m3_empty(v))return true;
 }
 if(!low.a&&!high.a)return true;
 int dir=m3_subset(v,want.v)?1:m3_empty(m3_cross(v,want.v))?-1:0;
 /* Cross-unit threshold comparisons remain supported. A disjoint
    point assertion needs matching reported precision for refutation. */
 if(dir<0&&converted&&want.v.lo==want.v.hi)return true;
 if(want.neg)dir=-dir;
 EpPick pick={0};
 if(dir)ep_pick(&pick,dir,low.a?low:high,low.a?high:(EpSpan){0});
 return ep_finish(&pick,out,polar,"提示資料（測定区間・単位・境界）","reading-exp3-polar-measure-v1");
}
