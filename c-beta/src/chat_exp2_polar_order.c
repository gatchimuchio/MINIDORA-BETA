/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_polar_private.h"

/* Order/equality graph. Non-strict edges and strict edges are separate;
 * equality is two non-strict edges, not mere absence of strict ordering. */
#define O2_N 48u
typedef enum {O2_EQ,O2_LT,O2_LE,O2_GT,O2_GE} O2Rel;
typedef struct {char a[384],b[384];int axis,time;O2Rel rel;bool neg,valid;} O2Prop;
typedef struct {char name[384];} O2Node;
typedef struct {unsigned char strength;EpSpan proof;} O2Edge;
typedef struct {O2Node n[O2_N];O2Edge e[O2_N][O2_N];size_t count;bool bad;} O2Graph;
typedef struct {int axis,dir;} O2Axis;
static O2Axis o2_axis(const char*s){
    static const struct {const char*base,*up,*down,*negative;} v[]={
       {"tall","taller","shorter","short"},{"old","older","younger","young"},{"long","longer",NULL,NULL},
       {"wide","wider","narrower","narrow"},{"deep","deeper","shallower","shallow"},{"heavy","heavier","lighter","light"},
       {"fast","faster","slower","slow"},{"large","larger","smaller","small"},{"expensive","pricier","cheaper","cheap"},
       {"hot","hotter","colder","cold"},{"warm","warmer","cooler","cool"},{"bright","brighter","darker","dark"},
       {"strong","stronger","weaker","weak"},{"rich","richer","poorer","poor"},{"loud","louder","quieter","quiet"},
       {"early","earlier","later","late"},{"difficult","difficult","easier","easy"},{"good","better","worse","bad"},
       {"high","higher","lower","low"},{"far","farther","nearer","near"},{"great","greater","less","little"},
       {"numerous","more","fewer","few"},{"dense","denser",NULL,NULL},{"happy","happier","sadder","sad"},
       {"busy","busier",NULL,NULL},{"healthy","healthier","sicker","sick"},{"clean","cleaner","dirtier","dirty"},
       {"sharp","sharper","duller","dull"},{"thick","thicker","thinner","thin"},{"hard","harder","softer","soft"}
    };
    for(size_t j=0;j<sizeof v/sizeof*v;j++){
        if(!strcmp(s,v[j].base)||!strcmp(s,v[j].up))return(O2Axis){(int)j+1,1};
        if((v[j].down&&!strcmp(s,v[j].down))||(v[j].negative&&!strcmp(s,v[j].negative)))return(O2Axis){(int)j+1,-1};
    }
    if(EP_IS(s,"big","bigger"))return(O2Axis){8,1};
    return(O2Axis){0};
}
static int o2_dimension(const char*s){
    static const char*const a[]={"height","age","length","width","depth","weight","speed","size","price","temperature","warmth","brightness","strength","wealth","volume","time","difficulty","quality","level","distance","value","number","density","happiness","activity","health","cleanliness","sharpness","thickness","hardness"};
    for(size_t j=0;j<sizeof a/sizeof*a;j++)if(!strcmp(s,a[j]))return(int)j+1;
    if(EP_IS(s,"cost"))return 9;
    if(EP_IS(s,"amount","quantity","score"))return 21;
    return 0;
}
static int o2_time(const char*s){return EP_IS(s,"was","were")?1:EP_IS(s,"is","are","am")?2:0;}
static bool o2_name(const EpTokens*t,EpRange r,char out[384]){
    if(r.a+1==r.z&&r.z<=t->n&&t->w[r.a].name&&strlen(t->w[r.a].k)==1){snprintf(out,384,"%s",t->w[r.a].k);return true;}
    if(!ep_np(t,r,false))return false;
    if(ep_det(t->w[r.a].k))r.a++;
    ChatBuf b={0};
    for(size_t j=r.a;j<r.z;j++)if((j>r.a&&!cb_add(&b," "))||!cb_add(&b,t->w[j].k)){free(b.s);return false;}
    if(!b.s||b.n>=384){free(b.s);return false;}
    snprintf(out,384,"%s",b.s);free(b.s);return true;
}
static O2Rel o2_reverse(O2Rel r){switch(r){case O2_LT:return O2_GT;case O2_LE:return O2_GE;case O2_GT:return O2_LT;case O2_GE:return O2_LE;default:return r;}}
static bool o2_pred(const EpTokens*t,size_t a,size_t z,O2Prop*p){
    if(a>=z)return false;
    bool neg=false;if(ep_eq(t,a,"not")){neg=true;a++;}
    bool min=false,max=false;
    if(a+1<z&&ep_eq(t,a,"at")&&EP_IS(t->w[a+1].k,"least","most")){
        min=ep_eq(t,a+1,"least");max=!min;a+=2;
    }else if(a+1<z&&ep_eq(t,a,"no")&&EP_IS(t->w[a+1].k,"less","more")){
        min=ep_eq(t,a+1,"less");max=!min;a+=2;
    }
    if(a>=z)return false;
    if(ep_eq(t,a,"no")){neg=true;a++;}
    if(a>=z)return false;
    if(ep_eq(t,a,"as")&&a+3<z&&ep_eq(t,a+2,"as")){
        O2Axis c=o2_axis(t->w[a+1].k);if(!c.axis)return false;
        p->axis=c.axis;p->rel=min?O2_GE:max?O2_LE:neg?O2_LT:O2_EQ;
        if(c.dir<0)p->rel=o2_reverse(p->rel);
        return o2_name(t,(EpRange){a+3,z},p->b);
    }
    if(a+3<z&&ep_eq(t,a,"the")&&ep_eq(t,a+1,"same")&&ep_eq(t,a+3,"as")){
        if(neg||min||max)return false;
        p->axis=o2_dimension(t->w[a+2].k);p->rel=O2_EQ;
        return p->axis&&o2_name(t,(EpRange){a+4,z},p->b);
    }
    if(ep_eq(t,a,"equal")&&ep_eq(t,a+1,"to")&&a+2<z){
        if(neg||min||max)return false;
        p->axis=21;p->rel=O2_EQ;return o2_name(t,(EpRange){a+2,z},p->b);
    }
    /* Comparative: "more/less ADJ than", or inflected comparison. */
    int d=1;O2Axis c={0};
    if(a+1<z&&EP_IS(t->w[a].k,"more","less")&&!ep_eq(t,a+1,"than")){
        d=ep_eq(t,a,"more")?1:-1;c=o2_axis(t->w[a+1].k);a++;
    }else c=o2_axis(t->w[a].k);
    if(!c.axis||!ep_eq(t,a+1,"than")||a+2>=z)return false;
    p->axis=c.axis;p->rel=min?O2_GE:max?O2_LE:O2_GT;
    if(d*c.dir<0)p->rel=o2_reverse(p->rel);
    if(neg){
        if(p->rel==O2_GT)p->rel=O2_LE;
        else if(p->rel==O2_LT)p->rel=O2_GE;
        else if(p->rel==O2_GE)p->rel=O2_LT;
        else p->rel=O2_GT;
    }
    return o2_name(t,(EpRange){a+2,z},p->b);
}
static bool o2_joint(const EpTokens*t,size_t a,size_t z,size_t pred,O2Prop*p){
    if(pred>=t->n||a>=z)return false;
    size_t and=z;for(size_t j=a+1;j<z;j++)if(ep_eq(t,j,"and")){if(and!=z)return false;and=j;}
    if(and==z||!o2_name(t,(EpRange){a,and},p->a)||!o2_name(t,(EpRange){and+1,z},p->b))return false;
    if(ep_eq(t,pred,"equally")&&pred+2==t->n){p->axis=o2_axis(t->w[pred+1].k).axis;p->rel=O2_EQ;return p->axis!=0;}
    if(ep_eq(t,pred,"the")&&ep_eq(t,pred+1,"same")&&pred+3==t->n){p->axis=o2_dimension(t->w[pred+2].k);p->rel=O2_EQ;return p->axis!=0;}
    if(ep_eq(t,pred,"equal")&&pred+1==t->n){p->axis=21;p->rel=O2_EQ;return true;}
    return false;
}
static bool o2_query(const EpTokens*t,O2Prop*p){
    p->time=o2_time(t->w[0].k);if(!p->time)return false;
    size_t a=1;if(ep_eq(t,a,"not")){p->neg=true;a++;}
    for(size_t j=a+1;j<t->n;j++){
        O2Prop x=*p;
        if((o2_name(t,(EpRange){a,j},x.a)&&o2_pred(t,j,t->n,&x))||o2_joint(t,a,j,j,&x)){*p=x;return strcmp(p->a,p->b)!=0;}
    }return false;
}
static bool o2_source(const EpTokens*t,O2Prop*p){
    for(size_t j=1;j<t->n;j++){
        O2Prop x={0};x.time=o2_time(t->w[j].k);if(!x.time)continue;
        if((o2_name(t,(EpRange){0,j},x.a)&&o2_pred(t,j+1,t->n,&x))||o2_joint(t,0,j,j+1,&x)){
            *p=x;return strcmp(p->a,p->b)!=0;
        }
    }return false;
}
static size_t o2_get(O2Graph*g,const char*s){
    for(size_t j=0;j<g->count;j++)if(!strcmp(s,g->n[j].name))return j;
    if(g->count==O2_N){g->bad=true;return O2_N;}
    size_t j=g->count++;snprintf(g->n[j].name,sizeof g->n[j].name,"%s",s);return j;
}
static void o2_edge(O2Graph*g,size_t a,size_t b,unsigned char strength,EpSpan s){
    if(a>=O2_N||b>=O2_N)return;
    if(g->e[a][b].strength<strength)g->e[a][b]=(O2Edge){strength,s};
}
static void o2_add(O2Graph*g,const O2Prop*p,EpSpan source){
    size_t a=o2_get(g,p->a),b=o2_get(g,p->b);
    switch(p->rel){case O2_EQ:o2_edge(g,a,b,1,source);o2_edge(g,b,a,1,source);break;case O2_LT:o2_edge(g,a,b,2,source);break;case O2_LE:o2_edge(g,a,b,1,source);break;case O2_GT:o2_edge(g,b,a,2,source);break;case O2_GE:o2_edge(g,b,a,1,source);break;}
}
typedef struct{size_t node;unsigned strict;} O2State;
typedef struct{EpSpan spans[O2_N*2u];size_t n;int strength;} O2Path;
static O2Path o2_path(const O2Graph*g,size_t a,size_t b){
    O2Path path={0};if(a>=g->count||b>=g->count)return path;
    bool seen[O2_N][2]={{0}};O2State prev[O2_N][2]={0},queue[O2_N*2];size_t head=0,tail=0;
    queue[tail++]=(O2State){a,0};seen[a][0]=true;
    while(head<tail){
        O2State u=queue[head++];
        for(size_t v=0;v<g->count;v++){
            unsigned char strength=g->e[u.node][v].strength;if(!strength)continue;
            unsigned strict=u.strict||strength==2;if(seen[v][strict])continue;
            seen[v][strict]=true;prev[v][strict]=u;queue[tail++]=(O2State){v,strict};
        }
    }
    unsigned strict=seen[b][1]?1u:0u;
    if(!seen[b][strict])return path;
    path.strength=strict?2:1;
    O2State cur={b,strict};
    while((cur.node!=a||cur.strict)&&path.n<O2_N*2){
        O2State from=prev[cur.node][cur.strict];path.spans[path.n++]=g->e[from.node][cur.node].proof;cur=from;
    }return path;
}
static int o2_truth(O2Rel r,int ab,int ba){
    switch(r){
      case O2_EQ:return ab==2||ba==2?-1:ab&&ba?1:0;
      case O2_LT:return ab==2?1:ba?-1:0;
      case O2_LE:return ab?1:ba==2?-1:0;
      case O2_GT:return ba==2?1:ab?-1:0;
      case O2_GE:return ba?1:ab==2?-1:0;
    }return 0;
}
bool reading_exp2_polar_order(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)k;(void)i;if(!body||!q||!out||!polar||out->n||strlen(body)>65536||strlen(q)>4096)return true;
    *polar=false;EpTokens qt=ep_tokens((EpSpan){q,q+strlen(q)});O2Prop request={0};
    if(qt.bad||qt.n<3||!o2_query(&qt,&request))return true;
    O2Graph g={0};size_t a=o2_get(&g,request.a),b=o2_get(&g,request.b);
    const char*p=body;EpSpan s;size_t count=0;
    while(ep_sentence(&p,&s)&&++count<=1024){
        if(!ep_clean(s))continue;
        EpTokens t=ep_tokens(s);
        if(!ep_safe_words(&t,(EpRange){0,t.n},false))continue;
        O2Prop f={0};if(o2_source(&t,&f)&&f.axis==request.axis&&f.time==request.time)o2_add(&g,&f,s);
    }
    if(g.bad)return true;
    /* Any strict self-cycle makes this source-local order inconsistent. */
    for(size_t j=0;j<g.count;j++)if(o2_path(&g,j,j).strength==2)return true;
    O2Path ab=o2_path(&g,a,b),ba=o2_path(&g,b,a);
    int truth=o2_truth(request.rel,ab.strength,ba.strength);if(request.neg)truth=-truth;
    if(!truth)return true;
    ChatBuf proof={0};EpSpan seen[O2_N*4];size_t n=0;
    const O2Path*paths[]={&ab,&ba};
    for(size_t j=0;j<2;j++)for(size_t h=paths[j]->n;h>0;h--){
        EpSpan x=paths[j]->spans[h-1];bool duplicate=false;
        for(size_t z=0;z<n;z++)if(seen[z].a==x.a&&seen[z].z==x.z)duplicate=true;
        if(duplicate||!x.a)continue;
        seen[n++]=x;
        if((proof.n&&!cb_add(&proof,"\n"))||!cb_addn(&proof,x.a,(size_t)(x.z-x.a))){free(proof.s);return false;}
    }
    bool ok=n&&evidence_add(out,truth>0?"一致":"反証","提示資料（同値・非厳密順序・反証）",proof.s,"reading-exp2-polar-order-v1");
    free(proof.s);if(ok)*polar=true;return ok;
}
