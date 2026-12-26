/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_polar_private.h"
#include "chat_hds_meaning.h"
/* Explicit reference-frame order axes. Diagonal directions are conjunctions
   of two independent strict coordinates; adjacency is symmetric, not transitive. */
#define S3_N 48u
#define S3_AX 8u
typedef struct {char a[384],b[384];int rel[2],time;bool neg;EpRange actor,reference;} S3Prop;
typedef struct {EpSpan yes,no;} S3Edge;
typedef struct {char key[S3_N][384];S3Edge g[S3_AX][S3_N][S3_N];size_t n;bool limited,strict;} S3Graph;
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
  x.actor=(EpRange){start,j};x.reference=(EpRange){b,t->n};*p=x;return true;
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
 S3Path p={0};if(axis>=6){EpSpan s=g->g[axis][a][b].yes;if(s.a&&(!g->strict||!g->g[axis][a][b].no.a)){p.found=true;p.p[p.n++]=s;}return p;}
 size_t pred[S3_N]={0},queue[S3_N],head=0,tail=0;bool seen[S3_N]={0};
 queue[tail++]=a;seen[a]=true;bool cycle=false;
 while(head<tail){size_t u=queue[head++];for(size_t v=0;v<g->n;v++)if(g->g[axis][u][v].yes.a&&(!g->strict||!g->g[axis][u][v].no.a)){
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
 if((y.found&&(n.found||explicit_no.a))||(g->strict&&explicit_no.a&&g->g[axis][a][b].yes.a))return 0;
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

/* A diagonal is one two-axis observation; negating a diagonal does not
 * negate either component. Graph roles preserve both endpoints, and
 * predicate identifies the exact coordinate relation. */
static const char*s3_label(int a,int b){
    if(b){if(a==1)return b==2?"northeast of":b==-2?"northwest of":NULL;
        if(a==-1)return b==2?"southeast of":b==-2?"southwest of":NULL;
        return NULL;}
    switch(a){case 1:return "north of";case -1:return "south of";case 2:return "east of";case -2:return "west of";
    case 3:return "right of";case -3:return "left of";case 4:return "above";case -4:return "below";
    case 5:return "in front of";case -5:return "behind";case 6:return "upstream of";case -6:return "downstream of";
    case 7:return "next to";case 8:return "near";default:return NULL;}
}
static char*s3_surface(const EpTokens*t,EpRange r){
    ChatBuf b={0};if(!ep_range_add(&b,t,r)){free(b.s);return NULL;}return cb_take(&b);
}
bool hm_observe_space(const Knowledge*k,const char*body,HmGraph*g){
    (void)k;if(!body||!g)return false;
    if(strlen(body)>CHAT_DOCUMENT_MAX)return true;
    const char*p=body;EpSpan s;bool ok=true;
    while(ok&&ep_sentence(&p,&s)){
        if(!ep_clean(s))continue;
        EpTokens t=ep_tokens(s);S3Prop x={0};if(!s3_parse(&t,false,&x))continue;
        HmFrame f={0};f.relation=HM_SPATIAL;f.scope=HM_ASSERT;f.tense=x.time==1?HM_PAST:HM_PRESENT;
        f.negative=x.neg;f.qualifier=chat_dup("space-axis");f.predicate=chat_dup(s3_label(x.rel[0],x.rel[1]));
        f.role[HM_SUBJECT]=s3_surface(&t,x.actor);f.role[HM_OBJECT]=s3_surface(&t,x.reference);
        f.source=chat_slice(s.a,(size_t)(s.z-s.a));f.source_positioned=true;f.source_offset=(size_t)(s.a-body);
        ok=f.qualifier&&f.predicate&&f.role[HM_SUBJECT]&&f.role[HM_OBJECT]&&f.source&&hm_graph_add(g,&f);
        hm_frame_free(&f);
    }
    return ok;
}
static EpSpan s3_string(const char*s){return(EpSpan){s,s?s+strlen(s):NULL};}
static bool s3_graph_prop(const HmFrame*f,S3Prop*x){
    if(f->relation!=HM_SPATIAL||f->scope!=HM_ASSERT||f->speech||f->japanese||f->modal||f->aspect||
       !f->qualifier||strcmp(f->qualifier,"space-axis")||!f->predicate||!f->role[HM_SUBJECT]||!f->role[HM_OBJECT]||
       (f->tense!=HM_PAST&&f->tense!=HM_PRESENT))return false;
    EpTokens a=ep_tokens(s3_string(f->role[HM_SUBJECT])),b=ep_tokens(s3_string(f->role[HM_OBJECT])),r=ep_tokens(s3_string(f->predicate));
    size_t end=s3_pred(&r,0,x->rel);
    if(!end||end!=r.n||!s3_name(&a,(EpRange){0,a.n},x->a)||!s3_name(&b,(EpRange){0,b.n},x->b)||!strcmp(x->a,x->b))return false;
    x->neg=f->negative;x->time=f->tense==HM_PAST?1:2;return true;
}
static bool s3_relative(const EpTokens*t,S3Prop*x){
    if(t->bad||t->n<5)return false;
    size_t p=0;
    if(ep_eq(t,0,"where"))p=1;
    else if(EP_IS(t->w[0].k,"what","which")&&ep_eq(t,1,"direction"))p=2;
    else if(ep_eq(t,0,"in")&&EP_IS(t->w[1].k,"which","what")&&ep_eq(t,2,"direction"))p=3;
    else return false;
    if(p>=t->n||!ep_be(t->w[p].k))return false;
    x->time=s3_time(t->w[p].k);
    for(size_t j=p+2;j+1<t->n;j++){
        size_t sep=0;
        if(ep_eq(t,j,"relative")&&ep_eq(t,j+1,"to"))sep=j+2;
        else if(ep_eq(t,j,"in")&&ep_eq(t,j+1,"relation")&&ep_eq(t,j+2,"to"))sep=j+3;
        else if(p>1&&ep_eq(t,j,"from"))sep=j+1;
        if(sep&&sep<t->n&&s3_name(t,(EpRange){p+1,j},x->a)&&s3_name(t,(EpRange){sep,t->n},x->b)&&strcmp(x->a,x->b)){
            x->actor=(EpRange){p+1,j};x->reference=(EpRange){sep,t->n};return true;
        }
    }
    return false;
}
static bool s3_add_proof(ChatBuf*b,S3Path*p,size_t n){
    bool ok=true;
    for(size_t i=0;i<n&&ok;i++)for(size_t j=p[i].n;j>0&&ok;j--){
        EpSpan s=p[i].p[j-1];bool duplicate=false;
        for(size_t k=0;k<i;k++)for(size_t m=0;m<p[k].n;m++)if(p[k].p[m].a==s.a)duplicate=true;
        if(duplicate)continue;
        ok=(!b->n||cb_add(b,"\n"))&&cb_addn(b,s.a,(size_t)(s.z-s.a));
    }
    return ok;
}
bool hm_space_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar){
    (void)k;if(!g||!q||!out||!polar)return false;
    if(out->n||!g->body||strlen(q)>CHAT_TEXT_MAX)return true;
    *polar=false;if(g->limited)return true;
    EpTokens qt=ep_tokens(s3_string(q));S3Prop want={0};bool wh=s3_relative(&qt,&want);
    if(!wh&&!s3_parse(&qt,true,&want))return true;
    S3Graph*x=calloc(1,sizeof*x);if(!x)return false;
    x->strict=true;size_t a=s3_node(x,want.a),b=s3_node(x,want.b);EpSpan diagonal_no={0};unsigned forbidden=0;
    for(size_t j=0;j<g->n;j++){
        const HmFrame*f=g->v+j;S3Prop v={0};if(!s3_graph_prop(f,&v)||v.time!=want.time||!f->source)continue;
        const char*p=strstr(g->body,f->source);if(!p)continue;EpSpan proof={p,p+strlen(f->source)};
        size_t u=s3_node(x,v.a),w=s3_node(x,v.b);
        if(v.neg&&v.rel[1]){
            if(wh&&((a==u&&b==w)||(a==w&&b==u))){int r=v.rel[0]*(a==u?1:-1),e=v.rel[1]*(a==u?1:-1);forbidden|=1u<<((r<0?2:0)+(e<0?1:0));}
            if(!wh&&want.rel[1]&&((a==u&&b==w&&v.rel[0]==want.rel[0]&&v.rel[1]==want.rel[1])||
            (a==w&&b==u&&v.rel[0]==-want.rel[0]&&v.rel[1]==-want.rel[1])))diagonal_no=proof;
            continue;
        }
        s3_put(x,v.rel[0],u,w,v.neg,proof);s3_put(x,v.rel[1],u,w,v.neg,proof);
    }
    if(x->limited){free(x);return true;}
    S3Path path[2];memset(path,0,sizeof path);int answer=0,rels[2]={0};
    if(wh){
        int group=0;
        for(int axis=1;axis<=8;axis++){
            S3Path p={0},r={0};int yes=s3_value(x,axis,a,b,&p),no=axis<=6?s3_value(x,-axis,a,b,&r):0;
            if(yes!=1&&no!=1)continue;
            int rel=yes==1?axis:-axis,category=axis<=2?1:axis;
            if(group&&group!=category){free(x);return true;}
            group=category;size_t index=axis==2&&rels[0]?1:0;
            rels[index]=rel;path[index]=yes==1?p:r;
        }
        if(rels[0])answer=1;
        if(rels[1]&&(forbidden&(1u<<((rels[0]<0?2:0)+(rels[1]<0?1:0)))))answer=0;
    }else{
        int u=s3_value(x,want.rel[0],a,b,path),v=want.rel[1]?s3_value(x,want.rel[1],a,b,path+1):1;
        answer=(u<0||v<0)?-1:u>0&&v>0?1:0;
        if(diagonal_no.a){
            if(answer>0){free(x);return true;}
            answer=-1;path[0]=(S3Path){0};path[1]=(S3Path){0};path[0].p[path[0].n++]=diagonal_no;
        }
        if(want.neg)answer=-answer;
    }
    free(x);if(!answer)return true;
    ChatBuf proof={0},value={0};bool ok=s3_add_proof(&proof,path,2);
    if(ok&&proof.n&&proof.n<=12000&&hm_source_valid(g->body,proof.s)){
        if(wh){
            const char*label=s3_label(rels[0],rels[1]);char*ref=s3_surface(&qt,want.reference);
            ok=label&&ref&&cb_fmt(&value,"%s %s",label,ref);free(ref);
            if(ok)ok=evidence_add(out,value.s,"提示資料（空間軸・関係合成）",proof.s,"hds-space-axis-v1");
        }else{
            ok=evidence_add(out,answer>0?"一致":"反証","提示資料（空間軸・関係合成）",proof.s,"hds-space-axis-v1");
            if(ok&&out->n)*polar=true;
        }
    }
    free(proof.s);free(value.s);return ok;
}
