/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp5_polar_private.h"

/* Nested geographical/container scope. A person's residence or place
 * of work composes with the location of that region without asserting
 * that the person is physically there at the present moment. */
#define L5_N 64u
enum {L5_IN=0,L5_PART,L5_LIVE,L5_WORK,L5_BASE,L5_REL_N};
typedef struct {char a[P5_KEY],b[P5_KEY];int rel,time;bool neg;} L5Fact;
typedef struct{EpSpan yes,no;} L5Edge;
typedef struct{char key[L5_N][P5_KEY];L5Edge e[L5_REL_N][L5_N][L5_N];size_t n;bool limited;} L5Graph;
static bool l5_where(const char*s){return EP_IS(s,"in","inside","within");}
static bool l5_geo(const EpTokens*t,size_t a,size_t z){
    if(a<z&&EP_IS(t->w[a].k,"a","an","the"))a++;
    if(z-a==2&&ep_eq(t,a,"capital")&&ep_eq(t,a+1,"city"))return true;
    return z-a==1&&EP_IS(t->w[a].k,"district","neighborhood","neighbourhood","town","village","city","county","state","region","province","territory","island","capital","suburb","municipality","borough","country","continent","hamlet");
}
static bool l5_part(const EpTokens*t,size_t a,size_t z){
    if(a<z&&EP_IS(t->w[a].k,"a","an","the"))a++;
    return z-a==1&&EP_IS(t->w[a].k,"part","component","portion","section","segment");
}
static bool l5_verb(const Knowledge*k,const EpTokens*t,size_t p,bool query,int tense,int*rel){
    unsigned forms=query?LX_BASE:tense==1?LX_PAST:LX_BASE|LX_THIRD;
    if(ep_lemma(k,t->w[p].k,forms,"contain",NULL)){*rel=L5_IN;return true;}
    if(ep_lemma(k,t->w[p].k,forms,"live",NULL)||ep_lemma(k,t->w[p].k,forms,"reside",NULL)){*rel=L5_LIVE;return true;}
    if(ep_lemma(k,t->w[p].k,forms,"work",NULL)){*rel=L5_WORK;return true;}
    return false;
}
static bool l5_parse(const Knowledge*k,const EpTokens*t,bool query,int target_time,L5Fact*f){
    if(t->n<3||!p5_clean(t))return false;
    size_t a=query?1:0;P4Time tm=query?p4_aux(t->w[0].k):(P4Time){0};bool neg=false;
    if(query&&ep_eq(t,a,"not")){neg=true;a++;}
    for(size_t j=a+1;j<t->n&&j<=a+10;j++){
        L5Fact x={0};if(!p5_key(t,(EpRange){a,j},x.a,true))continue;
        P4Time ct=tm;size_t p=j;bool flip=false;x.neg=neg;
        if(!query){ct=p4_aux(t->w[p].k);if(ct.aspect)p++;}
        if(p<t->n&&ep_eq(t,p,"not")){if(x.neg)continue;x.neg=true;p++;}
        if(p>=t->n)continue;
        if(ct.aspect==P4_COPULA){
            if(EP_IS(t->w[p].k,"located","situated","based")){
                x.rel=ep_eq(t,p,"based")?L5_BASE:L5_IN;p++;
                if(p>=t->n||!l5_where(t->w[p].k))continue;
                p++;
            }else if(l5_where(t->w[p].k)){x.rel=L5_IN;p++;}
            else {
                size_t z=p;while(z<t->n&&!EP_IS(t->w[z].k,"in","of","inside","within"))z++;
                if(z==t->n)continue;
                if(ep_eq(t,z,"of")&&l5_part(t,p,z))x.rel=L5_PART;
                else if(l5_geo(t,p,z))x.rel=L5_IN;
                else continue;
                p=z+1;
            }
        }else{
            if(ct.aspect&&ct.aspect!=P4_SIMPLE)continue;
            if(!ct.aspect)ct=(P4Time){target_time,P4_SIMPLE,false};
            if(!ct.tense||!l5_verb(k,t,p,query||(!query&&p>j),ct.tense,&x.rel))continue;
            p++;
            if(x.rel==L5_IN)flip=true;
            else if(p<t->n&&l5_where(t->w[p].k))p++;
            else continue;
        }
        if(p>=t->n||!p5_key(t,(EpRange){p,t->n},x.b,true)||!strcmp(x.a,x.b))continue;
        if(flip){char tmp[P5_KEY];strcpy(tmp,x.a);strcpy(x.a,x.b);strcpy(x.b,tmp);}
        x.time=ct.tense;if(!x.time)continue;*f=x;return true;
    }
    return false;
}
static size_t l5_node(L5Graph*g,const char*s){
    for(size_t j=0;j<g->n;j++)if(!strcmp(g->key[j],s))return j;
    if(g->n==L5_N){g->limited=true;return L5_N;}
    snprintf(g->key[g->n],P5_KEY,"%s",s);return g->n++;
}
static void l5_add(L5Graph*g,const L5Fact*f,EpSpan s){
    size_t a=l5_node(g,f->a),b=l5_node(g,f->b);
    if(a==L5_N||b==L5_N)return;
    L5Edge*e=&g->e[f->rel][a][b];if(f->neg)e->no=s;else e->yes=s;
}
static bool l5_valid_edge(const L5Edge*e){return e->yes.a&&!e->no.a;}
static P5Proof l5_path(const L5Graph*g,int first,int rest,size_t a,size_t b,bool multi){
    P5Proof empty={0};if(a>=g->n||b>=g->n||a==b)return empty;
    if(l5_valid_edge(&g->e[first][a][b])){p5_add(&empty,g->e[first][a][b].yes);return empty;}
    if(!multi)return empty;
    size_t queue[L5_N],prev[L5_N]={0},head=0,tail=0;bool seen[L5_N]={0};
    queue[tail++]=a;seen[a]=true;
    bool cycle=false;
    while(head<tail){
        size_t u=queue[head++];int rel=u==a?first:rest;
        for(size_t v=0;v<g->n;v++)if(l5_valid_edge(&g->e[rel][u][v])){
            if(v==a&&first==rest)cycle=true;
            if(!seen[v]){seen[v]=true;prev[v]=u;queue[tail++]=v;}
        }
    }
    if(cycle||!seen[b])return empty;
    P5Proof p={0};size_t v=b;
    while(v!=a){
        size_t u=prev[v];int rel=u==a?first:rest;
        if(!p5_add(&p,g->e[rel][u][v].yes))return empty;
        v=u;
    }
    return p;
}
static bool l5_cycle(const L5Graph*g,int rel){
    for(size_t a=0;a<g->n;a++){
        bool seen[L5_N]={0};size_t queue[L5_N],head=0,tail=0;queue[tail++]=a;seen[a]=true;
        while(head<tail){
            size_t u=queue[head++];
            for(size_t v=0;v<g->n;v++)if(l5_valid_edge(&g->e[rel][u][v])){
                if(v==a)return true;
                if(!seen[v]){seen[v]=true;queue[tail++]=v;}
            }
        }
    }
    return false;
}
bool reading_exp5_polar_location(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!p4_input(k,body,q,out,polar))return true;*polar=false;
    EpTokens qt=ep_tokens((EpSpan){q,q+strlen(q)});L5Fact ask={0};
    if(!l5_parse(k,&qt,true,0,&ask))return true;
    L5Graph*g=calloc(1,sizeof*g);if(!g)return false;size_t a=l5_node(g,ask.a),b=l5_node(g,ask.b);
    const char*p=body;EpSpan s;size_t count=0;
    while(ep_sentence(&p,&s)&&++count<=1024){
        if(!ep_clean(s))continue;
        EpTokens st=ep_tokens(s);L5Fact x={0};
        if(l5_parse(k,&st,false,ask.time,&x)&&x.time==ask.time)l5_add(g,&x,s);
    }
    if(g->limited){free(g);return true;}
    P5Result r={0};bool multi=ask.time==2;int rest=ask.rel==L5_PART?L5_PART:L5_IN;
    if(multi&&l5_cycle(g,rest)){free(g);return true;}
    P5Proof yes=l5_path(g,ask.rel,rest,a,b,multi);p5_note(&r,1,yes);
    if(g->e[ask.rel][a][b].yes.a&&g->e[ask.rel][a][b].no.a)r.conflict=true;
    if(g->e[ask.rel][a][b].no.a)p5_atom(&r,-1,g->e[ask.rel][a][b].no);
    /* Explicit absence from a whole entails absence from a nested part.
       Absence from a part does not entail absence from the whole. */
    if(multi)for(size_t z=0;z<g->n;z++)if(z!=b&&g->e[ask.rel][a][z].no.a&&!g->e[ask.rel][a][z].yes.a){
        P5Proof no=l5_path(g,rest,rest,b,z,true);
        if(no.n&&p5_add(&no,g->e[ask.rel][a][z].no))p5_note(&r,-1,no);
    }
    free(g);
    return p5_finish(&r,ask.neg,out,polar,"提示資料（包含域・地理域・所在述語の合成）","reading-exp5-polar-location-v1");
}
