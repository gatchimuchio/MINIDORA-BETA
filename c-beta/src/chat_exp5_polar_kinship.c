/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp5_polar_private.h"

/* Typed family relationships. Inverses, shared parents and composed
 * parent paths have different proof rules; marriage and membership are
 * never treated as transitive parentage. */
#define K5_N 48u
#define K5_FACTS 160u
enum{K5_PARENT=0,K5_SIBLING,K5_GRAND,K5_GREAT,K5_ANCESTOR,K5_AUNTUNCLE,K5_COUSIN,K5_SPOUSE,K5_REL_N};
typedef struct{int rel,g;bool inverse;} K5Role;
typedef struct{char a[P5_KEY],b[P5_KEY];K5Role role;int time;bool neg,both;} K5Fact;
typedef struct{size_t a,b,gender_node;int rel,g;bool neg;EpSpan proof;} K5EdgeFact;
typedef struct{char key[K5_N][P5_KEY];EpSpan edge[K5_REL_N][K5_N][K5_N],gender[K5_N][2];K5EdgeFact facts[K5_FACTS];size_t n,fn;bool limited;} K5Graph;
static bool k5_role(const char*s,K5Role*r){
    static const struct{const char*name;int kind,g;bool inverse;} m[]={
        {"parent",K5_PARENT,0,false},{"father",K5_PARENT,1,false},{"mother",K5_PARENT,2,false},
        {"child",K5_PARENT,0,true},{"son",K5_PARENT,1,true},{"daughter",K5_PARENT,2,true},
        {"sibling",K5_SIBLING,0,false},{"brother",K5_SIBLING,1,false},{"sister",K5_SIBLING,2,false},
        {"grandparent",K5_GRAND,0,false},{"grandfather",K5_GRAND,1,false},{"grandmother",K5_GRAND,2,false},
        {"grandchild",K5_GRAND,0,true},{"grandson",K5_GRAND,1,true},{"granddaughter",K5_GRAND,2,true},
        {"great-grandparent",K5_GREAT,0,false},{"great-grandfather",K5_GREAT,1,false},{"great-grandmother",K5_GREAT,2,false},
        {"great-grandchild",K5_GREAT,0,true},{"great-grandson",K5_GREAT,1,true},{"great-granddaughter",K5_GREAT,2,true},
        {"ancestor",K5_ANCESTOR,0,false},{"descendant",K5_ANCESTOR,0,true},
        {"uncle",K5_AUNTUNCLE,1,false},{"aunt",K5_AUNTUNCLE,2,false},{"nephew",K5_AUNTUNCLE,1,true},{"niece",K5_AUNTUNCLE,2,true},
        {"cousin",K5_COUSIN,0,false},{"spouse",K5_SPOUSE,0,false},{"husband",K5_SPOUSE,1,false},{"wife",K5_SPOUSE,2,false}
    };
    for(size_t j=0;j<sizeof m/sizeof*m;j++)if(!strcmp(s,m[j].name)){*r=(K5Role){m[j].kind,m[j].g,m[j].inverse};return true;}
    return false;
}
static bool k5_human(const Knowledge*k,const EpTokens*t,EpRange r,char out[P5_KEY]){
    if(!p5_key(t,r,out,true))return false;
    if(!ep_det(t->w[r.a].k))return true;
    const EpWord*h=t->w+r.z-1;
    if(h->name)return true;
    if(EP_IS(h->k,"man","woman","boy","girl","person","child","teacher","doctor","student","worker","nurse","farmer","neighbor","neighbour","baby","teenager","adult","parent","mother","father","brother","sister","friend"))return true;
    LexClassResult c=LEX_UNOBSERVED;
    return k->lexicon&&lexicon_classify(k->lexicon,h->k,"person",&c,NULL)&&c==LEX_CONFIRMED;
}
static bool k5_possessive(const Knowledge*k,const EpTokens*t,EpRange r,char out[P5_KEY]){
    if(!k5_human(k,t,r,out)){
        /* The final genitive marker is not part of the underlying name. */
        if(!p5_key(t,r,out,true))return false;
    }
    size_t n=strlen(out);if(n<=2||strcmp(out+n-2,"'s"))return false;out[n-2]=0;return true;
}
static bool k5_role_phrase(const Knowledge*k,const EpTokens*t,size_t a,size_t z,K5Role*r,char other[P5_KEY]){
    if(a<z&&ep_det(t->w[a].k))a++;
    if(a+2<z&&k5_role(t->w[a].k,r)&&ep_eq(t,a+1,"of"))return k5_human(k,t,(EpRange){a+2,z},other);
    if(a+1<z&&k5_role(t->w[z-1].k,r)&&k5_possessive(k,t,(EpRange){a,z-1},other))return true;
    if(a+2<z&&ep_eq(t,a,"married")&&ep_eq(t,a+1,"to")){
        *r=(K5Role){K5_SPOUSE,0,false};return k5_human(k,t,(EpRange){a+2,z},other);
    }
    return false;
}
static bool k5_group_role(const char*s,K5Role*r){
    if(EP_IS(s,"siblings","brothers","sisters","cousins","spouses","married")){
        *r=(K5Role){K5_SIBLING,0,false};
        if(!strcmp(s,"brothers"))r->g=1;else if(!strcmp(s,"sisters"))r->g=2;
        else if(!strcmp(s,"cousins"))r->rel=K5_COUSIN;
        else if(EP_IS(s,"spouses","married"))r->rel=K5_SPOUSE;
        return true;
    }
    return false;
}
static bool k5_group(const Knowledge*k,const EpTokens*t,bool q,K5Fact*f){
    if(t->n<5)return false;
    size_t a=q?1:0;P4Time tm=q?p4_aux(t->w[0].k):(P4Time){0};bool neg=false;
    if(q&&ep_eq(t,a,"not")){neg=true;a++;}
    size_t and=t->n;for(size_t j=a+1;j<t->n;j++)if(ep_eq(t,j,"and")){if(and!=t->n)return false;and=j;}
    if(and==t->n||!k5_human(k,t,(EpRange){a,and},f->a))return false;
    size_t z=and+1;
    while(z<t->n&&!ep_be(t->w[z].k))z++;
    size_t p;
    if(q){p=t->n-1;z=p;if(ep_eq(t,p-1,"not")){if(neg)return false;neg=true;z--;}}
    else {if(z==t->n)return false;tm=p4_aux(t->w[z].k);p=z+1;if(ep_eq(t,p,"not")){neg=true;p++;}}
    if(p>=t->n||p+1!=t->n||tm.aspect!=P4_COPULA||!k5_human(k,t,(EpRange){and+1,z},f->b)||!k5_group_role(t->w[p].k,&f->role))return false;
    f->time=tm.tense;f->neg=neg;f->both=true;return strcmp(f->a,f->b)!=0;
}
static bool k5_parse(const Knowledge*k,const EpTokens*t,bool q,K5Fact*f){
    if(t->bad||t->n<3)return false;
    if(k5_group(k,t,q,f))return true;
    if(!p5_clean(t))return false;
    size_t a=q?1:0;P4Time tm=q?p4_aux(t->w[0].k):(P4Time){0};bool neg=false;
    if(q&&ep_eq(t,a,"not")){neg=true;a++;}
    for(size_t j=a+1;j<t->n&&j<=a+10;j++){
        K5Fact x={0};size_t p=j;P4Time ct=tm;x.neg=neg;
        if(!q){if(!ep_be(t->w[p].k))continue;ct=p4_aux(t->w[p].k);p++;}
        if(ct.aspect!=P4_COPULA)continue;
        if(p<t->n&&ep_eq(t,p,"not")){if(x.neg)continue;x.neg=true;p++;}
        if(k5_human(k,t,(EpRange){a,j},x.a)&&k5_role_phrase(k,t,p,t->n,&x.role,x.b)){
            x.time=ct.tense;
        }else if(k5_role_phrase(k,t,a,j,&x.role,x.b)&&k5_human(k,t,(EpRange){p,t->n},x.a)){
            x.time=ct.tense;
        }else continue;
        if(strcmp(x.a,x.b)){*f=x;return true;}
    }
    return false;
}
static bool k5_symmetric(int r){return r==K5_SIBLING||r==K5_COUSIN||r==K5_SPOUSE;}
static size_t k5_node(K5Graph*g,const char*s){
    for(size_t j=0;j<g->n;j++)if(!strcmp(g->key[j],s))return j;
    if(g->n==K5_N){g->limited=true;return K5_N;}
    snprintf(g->key[g->n],P5_KEY,"%s",s);return g->n++;
}
static void k5_add(K5Graph*g,K5Fact f,EpSpan proof){
    size_t a=k5_node(g,f.a),b=k5_node(g,f.b),gender=a;
    if(a==K5_N||b==K5_N||g->fn==K5_FACTS){g->limited=true;return;}
    if(f.role.inverse){size_t z=a;a=b;b=z;}
    int r=f.role.rel;
    g->facts[g->fn++]=(K5EdgeFact){a,b,gender,r,f.role.g,f.neg,proof};
    if(!f.neg){
        g->edge[r][a][b]=proof;if(k5_symmetric(r))g->edge[r][b][a]=proof;
        if(f.role.g){g->gender[gender][f.role.g-1]=proof;if(f.both)g->gender[b][f.role.g-1]=proof;}
    }
}
static P5Proof k5_edge(const K5Graph*g,int r,size_t a,size_t b){
    P5Proof p={0};if(a!=b&&g->edge[r][a][b].a)p5_add(&p,g->edge[r][a][b]);return p;
}
static P5Proof k5_sibling(const K5Graph*g,size_t a,size_t b){
    P5Proof p=k5_edge(g,K5_SIBLING,a,b);
    if(p.n||a==b)return p;
    for(size_t j=0;j<g->n;j++)if(g->edge[K5_PARENT][j][a].a&&g->edge[K5_PARENT][j][b].a){
        p5_add(&p,g->edge[K5_PARENT][j][a]);p5_add(&p,g->edge[K5_PARENT][j][b]);return p;
    }
    return p;
}
static P5Proof k5_generations(const K5Graph*g,size_t a,size_t b,unsigned depth){
    P5Proof none={0};if(a==b)return none;
    if(depth==1)return k5_edge(g,K5_PARENT,a,b);
    for(size_t j=0;j<g->n;j++)if(j!=a&&j!=b&&g->edge[K5_PARENT][a][j].a){
        P5Proof p=k5_generations(g,j,b,depth-1);
        if(p.n&&p5_add(&p,g->edge[K5_PARENT][a][j]))return p;
    }
    return none;
}
static P5Proof k5_ancestor(const K5Graph*g,size_t a,size_t b){
    P5Proof empty={0};size_t queue[K5_N],prev[K5_N]={0};int via[K5_N]={0};bool seen[K5_N]={0};size_t head=0,tail=0;bool cycle=false;
    queue[tail++]=a;seen[a]=true;
    const int rels[]={K5_PARENT,K5_GRAND,K5_GREAT,K5_ANCESTOR};
    while(head<tail){
        size_t u=queue[head++];
        for(size_t j=0;j<sizeof rels/sizeof*rels;j++)for(size_t v=0;v<g->n;v++)if(g->edge[rels[j]][u][v].a){
            if(v==a)cycle=true;
            else if(!seen[v]){seen[v]=true;prev[v]=u;via[v]=rels[j];queue[tail++]=v;}
        }
    }
    if(cycle||a==b||!seen[b])return empty;
    P5Proof p={0};
    for(size_t v=b;v!=a;v=prev[v])if(!p5_add(&p,g->edge[via[v]][prev[v]][v]))return empty;
    return p;
}
static P5Proof k5_relation(const K5Graph*g,int r,size_t a,size_t b){
    P5Proof p=k5_edge(g,r,a,b);if(p.n)return p;
    if(a==b)return p;
    if(r==K5_GRAND||r==K5_GREAT)return k5_generations(g,a,b,r==K5_GRAND?2u:3u);
    if(r==K5_ANCESTOR)return k5_ancestor(g,a,b);
    if(r==K5_SIBLING)return k5_sibling(g,a,b);
    if(r==K5_AUNTUNCLE){
        for(size_t j=0;j<g->n;j++)if(g->edge[K5_PARENT][j][b].a){
            P5Proof x=k5_sibling(g,a,j);
            if(x.n&&p5_add(&x,g->edge[K5_PARENT][j][b]))return x;
        }
    }else if(r==K5_COUSIN){
        for(size_t j=0;j<g->n;j++)for(size_t l=0;l<g->n;l++)if(g->edge[K5_PARENT][j][a].a&&g->edge[K5_PARENT][l][b].a){
            P5Proof x=k5_sibling(g,j,l);
            if(x.n&&p5_add(&x,g->edge[K5_PARENT][j][a])&&p5_add(&x,g->edge[K5_PARENT][l][b]))return x;
        }
    }
    return p;
}
static bool k5_inconsistent(const K5Graph*g){
    for(size_t j=0;j<g->fn;j++){
        const K5EdgeFact*f=g->facts+j;if(!f->neg||!g->edge[f->rel][f->a][f->b].a)continue;
        if(!f->g||g->gender[f->gender_node][f->g-1].a)return true;
    }
    const int rels[]={K5_PARENT,K5_GRAND,K5_GREAT,K5_ANCESTOR};
    for(size_t a=0;a<g->n;a++){
        bool seen[K5_N]={0};size_t queue[K5_N],head=0,tail=0;queue[tail++]=a;seen[a]=true;
        while(head<tail){
            size_t u=queue[head++];
            for(size_t j=0;j<sizeof rels/sizeof*rels;j++)for(size_t v=0;v<g->n;v++)if(g->edge[rels[j]][u][v].a){
                if(v==a)return true;
                if(!seen[v]){seen[v]=true;queue[tail++]=v;}
            }
        }
    }
    return false;
}
bool reading_exp5_polar_kinship(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!p4_input(k,body,q,out,polar))return true;*polar=false;
    EpTokens qt=ep_tokens((EpSpan){q,q+strlen(q)});K5Fact ask={0};
    if(!k5_parse(k,&qt,true,&ask))return true;
    K5Graph*g=calloc(1,sizeof*g);if(!g)return false;
    size_t a=k5_node(g,ask.a),b=k5_node(g,ask.b),gender=a;
    if(ask.role.inverse){size_t z=a;a=b;b=z;}
    const char*p=body;EpSpan s;size_t count=0;
    while(ep_sentence(&p,&s)&&++count<=1024){
        if(!ep_clean(s))continue;
        EpTokens t=ep_tokens(s);K5Fact f={0};if(k5_parse(k,&t,false,&f)&&f.time==ask.time)k5_add(g,f,s);
    }
    P5Result result={0};int rel=ask.role.rel,sex=ask.role.g;
    if(!g->limited&&!k5_inconsistent(g)){
        P5Proof proof=k5_relation(g,rel,a,b);
        if(proof.n){
            if(!sex)p5_note(&result,1,proof);
            else if(g->gender[gender][sex-1].a&&!g->gender[gender][2-sex].a&&p5_add(&proof,g->gender[gender][sex-1])){
                if(!ask.both||(g->gender[b][sex-1].a&&!g->gender[b][2-sex].a&&p5_add(&proof,g->gender[b][sex-1])))p5_note(&result,1,proof);
            }else if(g->gender[gender][2-sex].a&&!g->gender[gender][sex-1].a&&p5_add(&proof,g->gender[gender][2-sex]))p5_note(&result,-1,proof);
        }
        for(size_t j=0;j<g->fn;j++){
            K5EdgeFact*f=g->facts+j;
            if(!f->neg||f->rel!=rel)continue;
            bool direct=(f->a==a&&f->b==b)||(k5_symmetric(rel)&&f->a==b&&f->b==a);
            if(direct&&(!f->g||(sex==f->g&&gender==f->gender_node)))p5_atom(&result,-1,f->proof);
        }
    }
    free(g);
    return p5_finish(&result,ask.neg,out,polar,"提示資料（親族役割・逆関係・世代合成）","reading-exp5-polar-kinship-v1");
}
