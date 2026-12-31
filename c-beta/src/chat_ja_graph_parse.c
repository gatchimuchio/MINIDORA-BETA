/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_graph.h"

bool jg_has(JqSpan s,const char*t){return jq_find(s,t)!=NULL;}
bool jg_end(JqSpan*s,const char*const*forms){for(size_t i=0;forms[i];i++)if(jq_cut_suffix(s,forms[i]))return true;return false;}
JqSpan jg_query(const char*q){
    JqSpan s=jq_trim(jq_span(q));
    (void)(jq_cut_suffix(&s,"？")||jq_cut_suffix(&s,"?")||jq_cut_suffix(&s,"。"));
    (void)(jq_cut_suffix(&s,"でしょうか")||jq_cut_suffix(&s,"ですか")||jq_cut_suffix(&s,"だろうか")||jq_cut_suffix(&s,"か"));
    return s;
}
bool jg_unknown(JqSpan s){
    static const char*const forms[]={"何","なに","誰","だれ","どこ","どれ","どちら","どの方向","どの経路","どの場所","どの関係","どの人","どの駅","どの施設","いくつ","何人",NULL};
    for(size_t j=0;forms[j];j++)if(jq_is(s,forms[j]))return true;
    return false;
}
bool jg_atom(JqSpan s){
    if(!jq_coord(s)||jg_unknown(s))return false;
    static const char*const bad[]={"ならば","であれば","である","ではない","でない","であり","がある","がない","を含む","に含まれる","よりも","かつ","または","いずれ","全て","すべて","全員","一部","存在する","存在しない","前提","必要条件","十分条件","不明","不可能","可能性",NULL};
    for(size_t j=0;bad[j];j++)if(jg_has(s,bad[j]))return false;
    return true;
}
/* 条件・明示否定は命題として区別する。確率、引用、他者の発言、
   予定を観測命題として採用しない。 */
bool jg_modal(JqSpan s){
    static const char*const bad[]={"かもしれ","と思","だろう","らしい","と聞","と言","という","とのこと","とされ","と仮定","仮説","仮に","予定","推測","推定","可能性","かどうか","不明","可能か","おそらく","恐らく","およそ","例えば","たとえば","かもしれません",NULL};
    for(size_t j=0;bad[j];j++)if(jg_has(s,bad[j]))return true;
    return false;
}
bool jg_copula(JqSpan*s,bool*negative){
    static const char*const no[]={"ではありません","じゃありません","でありません","ではない","じゃない","でない",NULL};
    static const char*const yes[]={"である","です","だ",NULL};
    *negative=false;
    if(jg_end(s,no)){*negative=true;return jq_len(*s)>0;}
    return jg_end(s,yes)&&jq_len(*s)>0;
}
bool jg_topic(JqSpan s,JqSpan*a,JqSpan*b){
    /* 右辺の否定助動詞内部の「は」を主題粒度と混同しない。 */
    const char*p=jq_find(s,"は");
    if(!p)p=jq_find(s,"が");
    if(!p)return false;
    *a=jq_trim((JqSpan){s.a,p});*b=jq_trim((JqSpan){p+3,s.z});
    return jq_len(*a)>0&&jq_len(*b)>0;
}
size_t jg_node(JgGraph*g,JqSpan name,bool create){
    if(!jg_atom(name))return JG_NODES;
    for(size_t i=0;i<g->n;i++)if(jq_eq(name,g->name[i]))return i;
    if(!create)return JG_NODES;
    if(g->n==JG_NODES){g->invalid=true;return JG_NODES;}
    g->name[g->n]=name;return g->n++;
}
bool jg_symmetric(JgRel r){return r==JG_ADJACENT||r==JG_NEAR||r==JG_SIBLING||r==JG_BROTHER||r==JG_SISTER||r==JG_SPOUSE;}
bool jg_transitive(JgRel r){
    /* 左右/前後は観測者の向きが束縛されていない限り非推移。
       所有・近接・隣接・所属・婚姻・直接因果を推移させない。 */
    return r==JG_NORTH||r==JG_EAST||r==JG_ABOVE||r==JG_INSIDE||r==JG_PART||r==JG_DEPENDS||r==JG_ANCESTOR;
}
bool jg_irreflexive(JgRel r){
    return r==JG_NORTH||r==JG_EAST||r==JG_ABOVE||r==JG_LEFT||r==JG_FRONT||r==JG_INSIDE||r==JG_PART||
           r==JG_PARENT||r==JG_FATHER||r==JG_MOTHER||r==JG_SON||r==JG_DAUGHTER||r==JG_GRANDPARENT||r==JG_GRANDFATHER||r==JG_GRANDMOTHER||r==JG_ANCESTOR||r==JG_SIBLING||r==JG_BROTHER||r==JG_SISTER||r==JG_SPOUSE||r==JG_BOSS;
}
static bool jg_edge_add(JgGraph*g,size_t a,size_t b,JgRel r,bool neg,JqSpan proof){
    if(a==JG_NODES||b==JG_NODES)return false;
    for(size_t j=0;j<g->count;j++){
        JgEdge*e=g->edge+j;if(e->rel==r&&e->a==a&&e->b==b&&e->neg==neg)return true;
    }
    if(g->count==JG_EDGES){g->invalid=true;return false;}
    g->edge[g->count++]=(JgEdge){a,b,r,neg,proof};return true;
}
bool jg_add(JgGraph*g,JgStatement s,JqSpan proof){
    if(g->invalid||!jg_atom(s.a)||!jg_atom(s.b))return false;
    size_t a=jg_node(g,s.a,true),b=jg_node(g,s.b,true);
    if(s.reverse){size_t x=a;a=b;b=x;}
    if(!jg_edge_add(g,a,b,s.rel,s.neg,proof))return false;
    if(!s.neg&&(s.rel==JG_HUSBAND||s.rel==JG_WIFE)){
        if(!jg_edge_add(g,a,b,JG_SPOUSE,false,proof)||!jg_edge_add(g,b,a,JG_SPOUSE,false,proof))return false;
    }
    return !jg_symmetric(s.rel)||jg_edge_add(g,b,a,s.rel,s.neg,proof);
}
static size_t node_lookup(const JgGraph*g,JqSpan s){for(size_t j=0;j<g->n;j++)if(jq_eq(s,g->name[j]))return j;return JG_NODES;}
static bool edge_type(JgRel ask,JgRel actual,bool family){
    if(ask==actual)return true;
    if(family&&ask==JG_PARENT&&(actual==JG_FATHER||actual==JG_MOTHER||actual==JG_SON||actual==JG_DAUGHTER))return true;
    if(family&&ask==JG_SIBLING&&(actual==JG_BROTHER||actual==JG_SISTER))return true;
    if(family&&ask==JG_SPOUSE&&(actual==JG_HUSBAND||actual==JG_WIFE))return true;
    if(family&&ask==JG_GRANDPARENT&&(actual==JG_GRANDFATHER||actual==JG_GRANDMOTHER))return true;
    return family&&ask==JG_ANCESTOR&&(actual==JG_PARENT||actual==JG_FATHER||actual==JG_MOTHER||actual==JG_SON||actual==JG_DAUGHTER||actual==JG_GRANDPARENT||actual==JG_GRANDFATHER||actual==JG_GRANDMOTHER);
}
typedef struct{
    JqSpan pos[JG_NODES][JG_NODES],neg[JG_NODES][JG_NODES];
    bool related[JG_NODES];
} GraphView;
static GraphView *view(const JgGraph*g,JgRel type,size_t a,size_t b,bool trans,bool family){
    GraphView*v=calloc(1,sizeof*v);if(!v)return NULL;
    for(size_t j=0;j<g->count;j++){
        const JgEdge*e=g->edge+j;if(!edge_type(type,e->rel,family)||(e->neg&&e->rel!=type))continue;
        if(e->neg){if(!jq_len(v->neg[e->a][e->b]))v->neg[e->a][e->b]=e->proof;}
        else if(!jq_len(v->pos[e->a][e->b]))v->pos[e->a][e->b]=e->proof;
    }
    if(trans)for(size_t k=0;k<g->n;k++)for(size_t i=0;i<g->n;i++)if(jq_len(v->pos[i][k]))for(size_t j=0;j<g->n;j++)
        if(jq_len(v->pos[k][j])&&!jq_len(v->pos[i][j]))v->pos[i][j]=jq_proof_union(v->pos[i][k],v->pos[k][j]);
    v->related[a]=v->related[b]=true;
    if(trans){
        /* 競合は関連する連結成分内だけ。独立な別成分へ汚染を広げない。 */
        bool again=true;while(again){again=false;for(size_t i=0;i<g->n;i++)if(v->related[i])
            for(size_t j=0;j<g->n;j++)if(!v->related[j]&&(jq_len(v->pos[i][j])||jq_len(v->pos[j][i]))){v->related[j]=true;again=true;}}
    }
    return v;
}
JgTruth jg_relate(const JgGraph*g,JgRel type,JqSpan x,JqSpan y,bool trans,bool family){
    JgTruth r={0};if(g->invalid){r.conflict=true;return r;}
    size_t a=node_lookup(g,x),b=node_lookup(g,y);if(a==JG_NODES||b==JG_NODES)return r;
    GraphView*v=view(g,type,a,b,trans,family);if(!v){r.conflict=true;return r;}
    bool strict=jg_irreflexive(type);
    if(trans){
        for(size_t i=0;i<g->n;i++)if(v->related[i]){
            if(strict&&jq_len(v->pos[i][i]))r.conflict=true;
            for(size_t j=0;j<g->n;j++)if(v->related[j]&&jq_len(v->pos[i][j])&&jq_len(v->neg[i][j]))r.conflict=true;
        }
    }
    JqSpan p=v->pos[a][b],n=v->neg[a][b];
    /* 非対称関係では逆向きの肯定も反証を構成する。
       婚姻・兄弟は非反射でも対称なのでこの推論をしない。 */
    if(strict&&!jg_symmetric(type)){
        JqSpan opposite=v->pos[b][a];
        if(jq_len(opposite))n=jq_proof_union(n,opposite);
    }
    r.pos=jq_len(p)!=0;r.neg=jq_len(n)!=0;
    if((r.pos&&r.neg)||(strict&&a==b&&r.pos))r.conflict=true;
    r.proof=jq_proof_union(p,n);
    free(v);return r;
}
static bool direct_edge(const JgGraph*g,JgRel mode,size_t a,size_t b,bool family,JqSpan*p,bool*conflict){
    *p=(JqSpan){0};bool n=false;
    for(size_t j=0;j<g->count;j++){
        const JgEdge*e=g->edge+j;
        if(e->a!=a||e->b!=b||!edge_type(mode,e->rel,family)||(e->neg&&e->rel!=mode))continue;
        if(e->neg)n=true;else *p=e->proof;
    }
    if(n&&jq_len(*p)){*conflict=true;return false;}
    return jq_len(*p)!=0;
}
/* BFS: 距離ではなく区間数。唯一経路を要求した場合は同じ最短区間数
   の複数経路も棄権。明示された辺からのみ構成する。 */
bool jg_path(const JgGraph*g,JgRel mode,JqSpan x,JqSpan y,bool unique,size_t path[JG_NODES],size_t*count,JqSpan*proof){
    *count=0;*proof=(JqSpan){0};if(g->invalid)return false;
    size_t a=node_lookup(g,x),b=node_lookup(g,y);if(a==JG_NODES||b==JG_NODES||a==b)return false;
    size_t queue[JG_NODES],dist[JG_NODES],prev[JG_NODES],ways[JG_NODES];JqSpan edgeproof[JG_NODES];
    for(size_t j=0;j<g->n;j++){dist[j]=JG_NODES;prev[j]=JG_NODES;ways[j]=0;edgeproof[j]=(JqSpan){0};}
    size_t head=0,tail=1;queue[0]=a;dist[a]=0;ways[a]=1;
    while(head<tail){
        size_t n=queue[head++];
        for(size_t j=0;j<g->n;j++){
            JqSpan p;bool conflict=false;
            bool edge=direct_edge(g,mode,n,j,mode==JG_PARENT,&p,&conflict);
            if(conflict)return false;
            if(!edge)continue;
            if(dist[j]==JG_NODES){
                queue[tail++]=j;dist[j]=dist[n]+1;prev[j]=n;edgeproof[j]=p;ways[j]=ways[n];
            }else if(dist[j]==dist[n]+1){ways[j]+=ways[n];if(ways[j]>2)ways[j]=2;}
        }
    }
    if(dist[b]==JG_NODES||(unique&&ways[b]!=1))return false;
    size_t rev[JG_NODES],n=0,xn=b;
    while(n<JG_NODES){rev[n++]=xn;if(xn==a)break;*proof=jq_proof_union(*proof,edgeproof[xn]);xn=prev[xn];if(xn==JG_NODES)return false;}
    if(rev[n-1]!=a)return false;
    for(size_t j=0;j<n;j++)path[j]=rev[n-j-1];
    *count=n;return true;
}
bool jg_path_text(const JgGraph*g,const size_t*path,size_t n,char out[CHAT_TEXT_MAX]){
    size_t used=0;if(!n)return false;
    for(size_t i=0;i<n;i++){
        if(path[i]>=g->n)return false;
        JqSpan name=g->name[path[i]];
        if(jq_len(name)+used+(i?3:0)>=CHAT_TEXT_MAX)return false;
        if(i){memcpy(out+used,"→",3);used+=3;}
        memcpy(out+used,name.a,jq_len(name));used+=jq_len(name);
    }
    out[used]=0;return true;
}
bool jg_emit_truth(Evidence*e,JgTruth t,bool neg,const char*source,bool*p){
    if(t.conflict||(!t.pos&&!t.neg)||(t.pos&&t.neg))return true;
    const bool truth=neg?t.neg:t.pos;
    return jq_evidence(e,truth?"一致":"反証",t.proof,source,"reading-ja-graph-v1",p,true);
}
