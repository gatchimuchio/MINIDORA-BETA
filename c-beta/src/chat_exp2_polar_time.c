/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_polar_private.h"

/* Event-order closure over explicit local temporal relations. In contrast
 * to word-order matching, a node contains the complete actor, action and
 * complement coordinate, or a named nominal event. */
#define T2_N 48u
typedef struct {char left[384],right[384];int rel;bool neg;} T2Relation;
typedef struct {int kind;EpSpan proof;} T2Edge;
typedef struct {char key[T2_N][384]; T2Edge edges[T2_N][T2_N];size_t n;bool limited;} T2Graph;
typedef struct {size_t node;unsigned strict;} T2Step;
typedef struct {EpSpan proof[T2_N*2u];size_t n;bool found;} T2Path;
static bool t2_nominal(const EpTokens*t,EpRange r){
    if(!ep_np(t,r,false))return false;
    return EP_IS(t->w[r.z-1].k,"meeting","launch","arrival","departure","storm","celebration","ceremony","concert","parade","festival","event","session","trial","race","lesson","flight","dinner","lunch","breakfast","eclipse","match","game","visit","speech","performance","show","rehearsal","interview","appointment","test","exam","hearing","party","wedding","funeral","accident","fire","explosion","conference","presentation","debate","election","vote","announcement","opening","closing","discovery","invention","birth","death","inauguration","graduation","competition","tournament","workshop","tour","trip","journey","attack","war","battle","operation","exercise","release","publication","inspection","broadcast","transmission");
}
static bool t2_coord_add(ChatBuf*b,const EpTokens*t,EpRange r){
    if(r.a<r.z&&ep_det(t->w[r.a].k))r.a++;
    if(r.a>=r.z)return false;
    for(size_t j=r.a;j<r.z;j++)if((j>r.a&&!cb_add(b," "))||!cb_add(b,t->w[j].k))return false;
    return true;
}
static bool t2_key(ChatBuf*b,char out[384]){
    if(!b->s||b->n>=384){free(b->s);return false;}
    snprintf(out,384,"%s",b->s);free(b->s);return true;
}
static bool t2_nkey(const EpTokens*t,EpRange r,char out[384]){
    if(!t2_nominal(t,r))return false;
    ChatBuf b={0};bool ok=cb_add(&b,"n|")&&t2_coord_add(&b,t,r);if(!ok){free(b.s);return false;}
    return t2_key(&b,out);
}
static bool t2_safe(const EpTokens*t){
    if(t->bad)return false;
    for(size_t j=0;j<t->n;j++){
        const char*s=t->w[j].k;
        if(ep_uncertain(s)||EP_IS(s,"may","might","will","could","would","should","must","unless","and","but","or","nor","because","although","though","whereas","while","if","whether","never","no")||ep_report(s))return false;
    }
    return true;
}
static bool t2_event(const Knowledge*k,const EpTokens*t,EpRange r,bool base,char out[384]){
    if(r.a>=r.z)return false;
    if(t2_nkey(t,r,out))return true;
    size_t matches=0;char chosen[384]={0};
    for(size_t j=r.a+1;j<r.z;j++){
        EpRange actor={r.a,j};if(!ep_np(t,actor,false))continue;
        size_t a=j;unsigned forms=base?LX_BASE:LX_PAST;
        if(!base&&ep_eq(t,a,"had")){a++;forms=LX_PART;}
        if(a>=r.z||ep_det(t->w[a].k)||ep_prep(t->w[a].k)||ep_pron(t->w[a].k)||t->w[a].name)continue;
        char lemma[80];if(!ep_lemma(k,t->w[a].k,forms,NULL,lemma))continue;
        EpRange obj={a+1,r.z};
        if(obj.a<obj.z&&!ep_np(t,obj,false))continue;
        char key[384]={0};
        if(EP_IS(lemma,"happen","occur")&&obj.a==obj.z&&t2_nkey(t,actor,key)){/* named event occurrence */}
        else{
            ChatBuf b={0};bool ok=cb_add(&b,"e|")&&t2_coord_add(&b,t,actor)&&cb_add(&b,"|")&&cb_add(&b,lemma);
            if(ok&&obj.a<obj.z)ok=cb_add(&b,"|")&&t2_coord_add(&b,t,obj);
            if(!ok){free(b.s);return false;}if(!t2_key(&b,key))return false;
        }
        if(!matches||strcmp(chosen,key)){matches++;snprintf(chosen,sizeof chosen,"%s",key);}
    }
    if(matches!=1)return false;
    snprintf(out,384,"%s",chosen);return true;
}
static int t2_mark(const EpTokens*t,size_t j,size_t*after){
    *after=j+1;
    if(ep_eq(t,j,"before"))return 2;
    if(ep_eq(t,j,"after"))return -2;
    if(ep_eq(t,j,"then"))return 2;
    if(ep_eq(t,j,"at")&&ep_eq(t,j+1,"the")&&ep_eq(t,j+2,"same")&&ep_eq(t,j+3,"time")&&ep_eq(t,j+4,"as")){*after=j+5;return 1;}
    return 0;
}
static bool t2_parse(const Knowledge*k,const EpTokens*t,bool q,T2Relation*r){
    if(t->n<3||!t2_safe(t))return false;
    size_t first=q?1:0;bool base=false,be=false;
    if(q){base=ep_eq(t,0,"did");be=ep_eq(t,0,"was")||ep_eq(t,0,"were");if(!base&&!be)return false;}
    if(q&&ep_eq(t,first,"not")){r->neg=true;first++;}
    for(size_t j=first;j<t->n;j++)if(ep_eq(t,j,"not"))return false;
    size_t at=t->n,post=0;int rel=0;
    for(size_t j=first;j<t->n;j++){size_t z=0;int x=t2_mark(t,j,&z);if(x){if(at!=t->n)return false;at=j;post=z;rel=x;j=z-1;}}
    if(at==t->n||post>=t->n)return false;
    if(at==first){
        /* Fronted after/before clause; punctuation is a real boundary. */
        if(q||rel==1||ep_eq(t,at,"then"))return false;
        size_t boundary=t->n;
        for(size_t j=post+1;j<t->n;j++)if(t->w[j].comma){if(boundary!=t->n)return false;boundary=j;}
        if(boundary==t->n)return false;
        if(!t2_event(k,t,(EpRange){post,boundary},false,r->right)||!t2_event(k,t,(EpRange){boundary,t->n},false,r->left))return false;
        r->rel=rel;return strcmp(r->left,r->right)!=0;
    }
    size_t lz=at;
    if(!q&&lz>first&&EP_IS(t->w[lz-1].k,"was","were"))lz--;
    if(be){
        if(!t2_nkey(t,(EpRange){first,lz},r->left))return false;
    }else if(!t2_event(k,t,(EpRange){first,lz},base,r->left))return false;
    if(!t2_event(k,t,(EpRange){post,t->n},false,r->right))return false;
    r->rel=rel;return strcmp(r->left,r->right)!=0;
}
static size_t t2_node(T2Graph*g,const char*key){
    for(size_t j=0;j<g->n;j++)if(!strcmp(g->key[j],key))return j;
    if(g->n>=T2_N){g->limited=true;return T2_N;}
    snprintf(g->key[g->n],sizeof g->key[g->n],"%s",key);return g->n++;
}
static void t2_edge(T2Graph*g,size_t a,size_t b,int kind,EpSpan proof){
    if(a>=T2_N||b>=T2_N)return;
    if(g->edges[a][b].kind<kind)g->edges[a][b]=(T2Edge){kind,proof};
}
static T2Path t2_path(const T2Graph*g,size_t a,size_t b,unsigned strict){
    T2Path p={0};if(a>=g->n||b>=g->n)return p;
    bool seen[T2_N][2]={{0}};T2Step previous[T2_N][2]={0},queue[T2_N*2];size_t head=0,tail=0;
    queue[tail++]=(T2Step){a,0};seen[a][0]=true;
    while(head<tail){
        T2Step u=queue[head++];
        for(size_t v=0;v<g->n;v++){
            int k=g->edges[u.node][v].kind;if(!k)continue;
            unsigned d=u.strict||(k==2);
            if(!seen[v][d]){seen[v][d]=true;previous[v][d]=u;queue[tail++]=(T2Step){v,d};}
        }
    }
    if(!seen[b][strict])return p;
    p.found=true;T2Step v={b,strict};
    while(v.node!=a||v.strict){
        T2Step u=previous[v.node][v.strict];
        if(p.n>=T2_N*2u){p.found=false;return p;}
        p.proof[p.n++]=g->edges[u.node][v.node].proof;v=u;
    }return p;
}
bool reading_exp2_polar_time(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!q||!out||!polar||out->n||strlen(body)>65536||strlen(q)>4096)return true;
    *polar=false;EpTokens qt=ep_tokens((EpSpan){q,q+strlen(q)});T2Relation r={0};
    if(!t2_parse(k,&qt,true,&r))return true;
    T2Graph*g=calloc(1,sizeof*g);if(!g)return false;
    size_t a=t2_node(g,r.left),b=t2_node(g,r.right);
    const char*p=body;EpSpan s;size_t count=0;
    while(ep_sentence(&p,&s)&&++count<=1024){
        if(!ep_clean(s))continue;
        EpTokens t=ep_tokens(s);T2Relation x={0};
        if(!t2_parse(k,&t,false,&x))continue;
        size_t u=t2_node(g,x.left),v=t2_node(g,x.right);
        if(x.rel==2)t2_edge(g,u,v,2,s);
        else if(x.rel==-2)t2_edge(g,v,u,2,s);
        else {t2_edge(g,u,v,1,s);t2_edge(g,v,u,1,s);}
    }
    if(g->limited){free(g);return true;}
    T2Path ab=t2_path(g,a,b,1),ba=t2_path(g,b,a,1),eq=t2_path(g,a,b,0),loopa=t2_path(g,a,a,1),loopb=t2_path(g,b,b,1);
    free(g);
    if(loopa.found||loopb.found||(ab.found&&ba.found)||(eq.found&&(ab.found||ba.found)))return true;
    T2Path selected={0};int v=0;
    if(r.rel==1){if(eq.found){selected=eq;v=1;}else if(ab.found||ba.found){selected=ab.found?ab:ba;v=-1;}}
    else if(eq.found){selected=eq;v=-1;}
    else if(ab.found){selected=ab;v=r.rel==2?1:-1;}
    else if(ba.found){selected=ba;v=r.rel==-2?1:-1;}
    if(!v||!selected.n)return true;
    if(r.neg)v=-v;
    ChatBuf proof={0};bool ok=true;
    for(size_t j=selected.n;j>0&&ok;j--){
        EpSpan x=selected.proof[j-1];bool dupe=false;
        for(size_t h=j;h<selected.n;h++)if(selected.proof[h].a==x.a){dupe=true;break;}
        if(dupe)continue;
        if(proof.n)ok=cb_add(&proof,"\n");
        if(ok)ok=cb_addn(&proof,x.a,(size_t)(x.z-x.a));
    }
    if(ok&&proof.n<=12000)ok=evidence_add(out,v>0?"一致":"反証","提示資料（明示事象順序・推移閉包）",proof.s,"reading-exp2-polar-time-v1");
    free(proof.s);if(ok&&out->n)*polar=true;return ok;
}
