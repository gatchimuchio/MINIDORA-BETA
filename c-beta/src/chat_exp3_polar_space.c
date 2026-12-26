/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_polar_private.h"
/* Explicit reference-frame order axes. Diagonal directions are conjunctions
   of two independent strict coordinates; adjacency is symmetric, not transitive. */
#define S3_N 48u
#define S3_AX 8u
typedef struct {char a[384],b[384];int rel[2],time;bool neg;} S3Prop;
typedef struct {EpSpan yes,no;} S3Edge;
typedef struct {char key[S3_N][384];S3Edge g[S3_AX][S3_N][S3_N];size_t n;bool limited;} S3Graph;
typedef struct {EpSpan p[S3_N*2];size_t n;bool found;} S3Path;
static int s3_time(const char*s){return EP_IS(s,"was","were","did","lay","stood","sat")?1:EP_IS(s,"is","are","am","does","do","lie","lies","stand","stands","sit","sits")?2:0;}
static bool s3_name(const EpTokens*t,EpRange r,char out[384]){
 if(r.a>=r.z)return false;
 if(r.z-r.a==1&&t->w[r.a].name&&strlen(t->w[r.a].k)==1){snprintf(out,384,"%s",t->w[r.a].k);return true;}
 if(!ep_np(t,r,false))return false;
 if(ep_det(t->w[r.a].k))r.a++;
 ChatBuf b={0};for(size_t j=r.a;j<r.z;j++)if((j>r.a&&!cb_add(&b," "))||!cb_add(&b,t->w[j].k)){free(b.s);return false;}
 if(!b.s||b.n>=384){free(b.s);return false;}
 snprintf(out,384,"%s",b.s);free(b.s);return true;
}
static size_t s3_pred(const EpTokens*t,size_t a,int r[2]){
 if(a>=t->n)return 0;
 if(ep_eq(t,a,"located")||ep_eq(t,a,"situated"))a++;
 if(ep_eq(t,a,"directly"))a++;
 if(ep_eq(t,a,"to")&&ep_eq(t,a+1,"the"))a+=2;
 if(a>=t->n)return 0;
 const char*s=t->w[a].k;
 if(EP_IS(s,"north","south","east","west","northeast","north-east","northwest","north-west","southeast","south-east","southwest","south-west","left","right")){
  if(!ep_eq(t,a+1,"of"))return 0;
  if(EP_IS(s,"north"))r[0]=1;else if(EP_IS(s,"south"))r[0]=-1;
  else if(EP_IS(s,"east"))r[0]=2;else if(EP_IS(s,"west"))r[0]=-2;
  else if(EP_IS(s,"left"))r[0]=-3;else if(EP_IS(s,"right"))r[0]=3;
  else {r[0]=strstr(s,"north")==s?1:-1;r[1]=strstr(s,"east")?2:-2;}
  return a+2;
 }
 if(EP_IS(s,"above","below")){r[0]=EP_IS(s,"above")?4:-4;return a+1;}
 if(EP_IS(s,"behind")){r[0]=-5;return a+1;}
 if(ep_eq(t,a,"in")&&ep_eq(t,a+1,"front")&&ep_eq(t,a+2,"of")){r[0]=5;return a+3;}
 if(ep_eq(t,a,"upstream")&&ep_eq(t,a+1,"of")){r[0]=6;return a+2;}
 if(ep_eq(t,a,"downstream")&&ep_eq(t,a+1,"of")){r[0]=-6;return a+2;}
 if(EP_IS(s,"beside","alongside")){r[0]=7;return a+1;}
 if((ep_eq(t,a,"adjacent")||ep_eq(t,a,"next"))&&ep_eq(t,a+1,"to")){r[0]=7;return a+2;}
 if(EP_IS(s,"near")){r[0]=8;return a+1;}
 return 0;
}
static bool s3_parse(const EpTokens*t,bool q,S3Prop*p){
 if(t->bad||t->n<4)return false;
 for(size_t j=0;j<t->n;j++)if(ep_uncertain(t->w[j].k)||ep_conj(t->w[j].k)||ep_report(t->w[j].k)||t->w[j].comma)return false;
 size_t start=q?1:0;int time=q?s3_time(t->w[0].k):0;bool neg=false;
 if(q&&ep_eq(t,start,"not")){neg=true;start++;}
 if(q&&!time)return false;
 for(size_t j=start+1;j<t->n;j++){
  S3Prop x={0};x.time=time;x.neg=neg;
  if(!s3_name(t,(EpRange){start,j},x.a))continue;
  size_t a=j;if(!q){x.time=s3_time(t->w[a].k);if(!x.time||ep_do(t->w[a].k))continue;a++;}
  else if(ep_do(t->w[0].k)){if(!EP_IS(t->w[a].k,"lie","stand","sit"))continue;a++;}
  if(ep_eq(t,a,"not")){if(x.neg)continue;x.neg=true;a++;}
  size_t b=s3_pred(t,a,x.rel);if(!b||!s3_name(t,(EpRange){b,t->n},x.b)||!strcmp(x.a,x.b))continue;
  *p=x;return true;
 }return false;
}
static size_t s3_node(S3Graph*g,const char*s){
 for(size_t j=0;j<g->n;j++)if(!strcmp(g->key[j],s))return j;
 if(g->n>=S3_N){g->limited=true;return S3_N;}
 snprintf(g->key[g->n],384,"%s",s);return g->n++;
}
static void s3_put(S3Graph*g,int r,size_t a,size_t b,bool neg,EpSpan s){
 if(a>=S3_N||b>=S3_N||!r)return;
 unsigned axis=(unsigned)abs(r)-1;
 if(r<0){size_t t=a;a=b;b=t;}
 S3Edge*e=&g->g[axis][a][b];if(neg)e->no=s;else e->yes=s;
 if(axis>=6){e=&g->g[axis][b][a];if(neg)e->no=s;else e->yes=s;}
}
static S3Path s3_path(const S3Graph*g,unsigned axis,size_t a,size_t b){
 S3Path p={0};if(axis>=6){EpSpan s=g->g[axis][a][b].yes;if(s.a){p.found=true;p.p[p.n++]=s;}return p;}
 size_t pred[S3_N]={0},queue[S3_N],head=0,tail=0;bool seen[S3_N]={0};
 queue[tail++]=a;seen[a]=true;bool cycle=false;
 while(head<tail){size_t u=queue[head++];for(size_t v=0;v<g->n;v++)if(g->g[axis][u][v].yes.a){
   if(v==a){cycle=true;pred[a]=u;}
   else if(!seen[v]){seen[v]=true;pred[v]=u;queue[tail++]=v;}
 }}
 if(a==b){p.found=cycle;return p;}if(!seen[b])return p;
 p.found=true;for(size_t v=b;v!=a;v=pred[v]){size_t u=pred[v];p.p[p.n++]=g->g[axis][u][v].yes;}
 return p;
}
static int s3_value(const S3Graph*g,int rel,size_t a,size_t b,S3Path*p){
 unsigned axis=(unsigned)abs(rel)-1;if(rel<0){size_t t=a;a=b;b=t;}
 S3Path y=s3_path(g,axis,a,b),n={0};EpSpan explicit_no=g->g[axis][a][b].no;
 if(axis<6)n=s3_path(g,axis,b,a);
 if(y.found&&(n.found||explicit_no.a))return 0;
 if(axis<6&&(s3_path(g,axis,a,a).found||s3_path(g,axis,b,b).found))return 0;
 if(y.found){*p=y;return 1;}if(n.found){*p=n;return -1;}
 if(explicit_no.a){p->found=true;p->p[p->n++]=explicit_no;return -1;}
 return 0;
}
bool reading_exp3_polar_space(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
 (void)k;(void)i;if(!body||!q||!out||!polar||out->n||strlen(body)>65536||strlen(q)>4096)return true;
 *polar=false;EpTokens qt=ep_tokens((EpSpan){q,q+strlen(q)});S3Prop want={0};if(!s3_parse(&qt,true,&want))return true;
 S3Graph*g=calloc(1,sizeof*g);if(!g)return false;size_t a=s3_node(g,want.a),b=s3_node(g,want.b);
 EpSpan diagonal_no={0};const char*p=body;EpSpan s;size_t n=0;
 while(ep_sentence(&p,&s)&&++n<=1024){if(!ep_clean(s))continue;EpTokens st=ep_tokens(s);S3Prop x={0};if(!s3_parse(&st,false,&x)||x.time!=want.time)continue;
  size_t u=s3_node(g,x.a),v=s3_node(g,x.b);
  if(x.neg&&x.rel[1]){if(want.rel[1]&&((a==u&&b==v&&x.rel[0]==want.rel[0]&&x.rel[1]==want.rel[1])||(a==v&&b==u&&x.rel[0]==-want.rel[0]&&x.rel[1]==-want.rel[1])))diagonal_no=s;continue;}
  s3_put(g,x.rel[0],u,v,x.neg,s);s3_put(g,x.rel[1],u,v,x.neg,s);
 }
 if(g->limited){free(g);return true;}
 S3Path path[2];memset(path,0,sizeof path);int x=s3_value(g,want.rel[0],a,b,path),y=want.rel[1]?s3_value(g,want.rel[1],a,b,path+1):1;
 free(g);
 int answer=(x<0||y<0)?-1:x>0&&y>0?1:0;
 if(diagonal_no.a){if(answer>0)return true;answer=-1;path[0]=(S3Path){0};path[1]=(S3Path){0};path[0].p[path[0].n++]=diagonal_no;}
 if(!answer)return true;
 if(want.neg)answer=-answer;
 ChatBuf proof={0};bool ok=true;
 for(size_t kx=0;kx<2;kx++)for(size_t j=path[kx].n;j>0;j--){EpSpan z=path[kx].p[j-1];bool duplicate=false;for(size_t h=0;h<kx;h++)for(size_t m=0;m<path[h].n;m++)if(path[h].p[m].a==z.a)duplicate=true;if(duplicate)continue;
  if(proof.n)ok=cb_add(&proof,"\n");
  if(ok)ok=cb_addn(&proof,z.a,(size_t)(z.z-z.a));
 if(!ok)break;
 }
 if(ok&&proof.n<=12000)ok=evidence_add(out,answer>0?"一致":"反証","提示資料（空間軸・逆関係・合成）",proof.s,"reading-exp3-polar-space-v1");
 free(proof.s);if(ok&&out->n)*polar=true;return ok;
}
