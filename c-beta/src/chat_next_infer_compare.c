/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_next_infer_private.h"

/* Explicit order relations are directional and transitive only within the
 * same axis and tense. Distinct lexical dimensions never share an edge.
 * An inverse proposition is contradicted only by a strict order proof. */
#define NC_N 48u
typedef enum { NC_NONE,NC_AGE,NC_HEIGHT,NC_LENGTH,NC_WIDTH,NC_DEPTH,NC_WEIGHT,NC_SPEED,NC_SIZE,NC_COST,
    NC_DISTANCE,NC_TEMPERATURE,NC_STRENGTH,NC_RICHNESS,NC_EARLINESS,NC_PACE,NC_AMOUNT,NC_BRIGHTNESS,
    NC_VOLUME,NC_DIFFICULTY,NC_POPULATION,NC_SCORE,NC_LAYERS,NC_WELLNESS,NC_QUALITY } NcAxis;
typedef struct{NcAxis axis;int dir;} NcComparison;
typedef struct{NiSpan entity,proof;long double value;const char*unit;bool measured,conflict;} NcNode;
typedef struct{NcNode node[NC_N];NiSpan edge[NC_N][NC_N],notedge[NC_N][NC_N];size_t n;bool bad;} NcGraph;
typedef enum{NC_POLAR,NC_SELECT,NC_DELTA} NcMode;
typedef struct{NcMode mode;NcComparison cmp;int tense;NiSpan target[8];size_t n;} NcQuery;
static NcComparison nc_word(const NiWord*w){
    static const struct{NcAxis a;const char*up,*down,*ups,*downs;} pairs[]={
      {NC_AGE,"older","younger","oldest","youngest"},{NC_HEIGHT,"taller","shorter","tallest",NULL},
      {NC_LENGTH,"longer","shorter","longest","shortest"},{NC_WIDTH,"wider","narrower","widest","narrowest"},
      {NC_DEPTH,"deeper","shallower","deepest","shallowest"},{NC_WEIGHT,"heavier","lighter","heaviest","lightest"},
      {NC_SPEED,"faster","slower","fastest","slowest"},{NC_SIZE,"larger","smaller","largest","smallest"},
      {NC_COST,"pricier","cheaper","priciest","cheapest"},{NC_DISTANCE,"farther","nearer","farthest","nearest"},
      {NC_TEMPERATURE,"warmer","cooler","warmest","coolest"},{NC_STRENGTH,"stronger","weaker","strongest","weakest"},
      {NC_RICHNESS,"richer","poorer","richest","poorest"},{NC_EARLINESS,"later","earlier","latest","earliest"},
      {NC_PACE,"quicker","slower","quickest",NULL},{NC_BRIGHTNESS,"brighter","darker","brightest","darkest"},
      {NC_VOLUME,"louder","quieter","loudest","quietest"},{NC_DIFFICULTY,"harder","easier","hardest","easiest"},
      {NC_SCORE,"higher","lower","highest","lowest"},{NC_WELLNESS,"healthier","sicker","healthiest","sickest"},
      {NC_QUALITY,"better","worse","best","worst"}};
    for(size_t j=0;j<sizeof pairs/sizeof*pairs;j++){
        if((pairs[j].up&&ni_eq(w,pairs[j].up))||(pairs[j].ups&&ni_eq(w,pairs[j].ups)))return(NcComparison){pairs[j].a,1};
        if((pairs[j].down&&ni_eq(w,pairs[j].down))||(pairs[j].downs&&ni_eq(w,pairs[j].downs)))return(NcComparison){pairs[j].a,-1};
    }
    if(NI_IS(w,"bigger","biggest"))return(NcComparison){NC_SIZE,1};
    if(NI_IS(w,"hotter","hottest"))return(NcComparison){NC_TEMPERATURE,1};
    if(NI_IS(w,"colder","coldest"))return(NcComparison){NC_TEMPERATURE,-1};
    if(NI_IS(w,"further","furthest"))return(NcComparison){NC_DISTANCE,1};
    return(NcComparison){0};
}
static NcComparison nc_adj(const NiText*t,size_t a,size_t z){
    if(z-a==1)return nc_word(t->w+a);
    if(z-a!=2||!NI_IS(t->w+a,"more","less","most","least"))return(NcComparison){0};
    int dir=NI_IS(t->w+a,"more","most")?1:-1;const NiWord*w=t->w+a+1;NcAxis axis=NC_NONE;
    if(ni_eq(w,"expensive"))axis=NC_COST;
    else if(ni_eq(w,"populous"))axis=NC_POPULATION;
    else if(ni_eq(w,"difficult"))axis=NC_DIFFICULTY;
    else if(ni_eq(w,"powerful"))axis=NC_STRENGTH;
    else if(ni_eq(w,"distant"))axis=NC_DISTANCE;
    else if(ni_eq(w,"spacious"))axis=NC_SIZE;
    else if(ni_eq(w,"rapid"))axis=NC_SPEED;
    else if(ni_eq(w,"healthy"))axis=NC_WELLNESS;
    return(NcComparison){axis,dir};
}
static bool nc_target(NiSpan s){
    NiText t=ni_tokens(s);if(!ni_nominal(s))return false;
    for(size_t j=0;j<t.n;j++)if(NI_IS(t.w+j,"both","than","more","less","only","also","each","one","several"))return false;
    return true;
}
static bool nc_query(const char*q,NcQuery*out){
    NiText t=ni_tokens(ni_str(q));const NiWord*w=t.w;
    if(t.n<4||t.bad)return false;
    if(ni_be(w)){
        for(size_t mid=2;mid+1<t.n;mid++)if(ni_eq(w+mid,"than")){
            for(size_t n=1;n<=2&&mid>=n+2;n++){
                NcComparison cmp=nc_adj(&t,mid-n,mid);
                NiSpan a=ni_range(&t,1,mid-n),b=ni_range(&t,mid+1,t.n);
                if(cmp.axis&&nc_target(a)&&nc_target(b)&&!ni_same(a,b)){
                    *out=(NcQuery){NC_POLAR,cmp,ni_tense(w),{a,b},2};return true;
                }
            }
        }
    }
    if(NI_IS(w,"which","who","what")){
        size_t aux=1;
        while(aux<t.n&&!ni_be(w+aux)&&aux<=3)aux++;
        if(aux==t.n||!ni_be(w+aux))return false;
        for(size_t n=1;n<=2&&aux+n+2<t.n;n++){
            NcComparison cmp=nc_adj(&t,aux+1,aux+1+n);if(!cmp.axis)continue;
            size_t a=aux+n+1,z=a;bool has_or=false;NcQuery c={NC_SELECT,cmp,ni_tense(w+aux),{{0}},0};
            for(;z<=t.n;z++){
                bool cut=z==t.n||ni_eq(w+z,"or")||(z>a&&ni_gap(w+z-1,w+z,','));
                if(!cut)continue;
                NiSpan s=ni_range(&t,a,z);
                if(c.n>=8||!nc_target(s)){c.n=0;break;}
                for(size_t j=0;j<c.n;j++)if(ni_same(c.target[j],s)){c.n=0;break;}
                if(!c.n&&a!=aux+n+1)break;
                c.target[c.n++]=s;
                if(z<t.n&&ni_eq(w+z,"or")){has_or=true;a=z+1;}
                else a=z;
            }
            if(c.n>=2&&has_or){*out=c;return true;}
        }
    }
    if(t.n>=7&&ni_eq(w,"how")&&ni_eq(w+1,"much")){
        for(size_t n=1;n<=2&&n+3<t.n;n++){
            NcComparison cmp=nc_adj(&t,2,2+n);if(!cmp.axis||!ni_be(w+2+n))continue;
            for(size_t j=4+n;j+1<t.n;j++)if(ni_eq(w+j,"than")){
                NiSpan a=ni_range(&t,3+n,j),b=ni_range(&t,j+1,t.n);
                if(nc_target(a)&&nc_target(b)&&!ni_same(a,b)){*out=(NcQuery){NC_DELTA,cmp,ni_tense(w+2+n),{a,b},2};return true;}
            }
        }
    }
    return false;
}
static size_t nc_node(NcGraph*g,NiSpan target){
    for(size_t j=0;j<g->n;j++)if(ni_same(g->node[j].entity,target))return j;
    if(g->n>=NC_N){g->bad=true;return SIZE_MAX;}
    size_t j=g->n++;g->node[j].entity=target;return j;
}
static void nc_edge(NcGraph*g,size_t a,size_t b,NiSpan proof,bool neg){
    if(a==SIZE_MAX||b==SIZE_MAX)return;
    if(a==b&&!neg){g->bad=true;return;}
    NiSpan*dst=neg?&g->notedge[a][b]:&g->edge[a][b];if(ni_empty(*dst))*dst=proof;
}
static bool nc_source_order(const NiText*t,const NcQuery*q,NcGraph*g,NiSpan proof){
    const NiWord*w=t->w;
    for(size_t v=1;v+3<t->n;v++)if(ni_be(w+v)&&ni_tense(w+v)==q->tense){
        NiSpan a=ni_range(t,0,v);if(!nc_target(a))continue;
        size_t k=v+1;bool neg=ni_eq(w+k,"not");if(neg)k++;
        for(size_t j=k+1;j+1<t->n&&j<=k+2;j++)if(ni_eq(w+j,"than")){
            NcComparison c=nc_adj(t,k,j);NiSpan b=ni_range(t,j+1,t->n);
            if(c.axis!=q->cmp.axis||!nc_target(b))continue;
            size_t ai=nc_node(g,a),bi=nc_node(g,b);
            nc_edge(g,c.dir>0?ai:bi,c.dir>0?bi:ai,proof,neg);
            return true;
        }
    }
    return false;
}
static NcAxis nc_measure_axis(const NiWord*w){
    if(ni_eq(w,"old"))return NC_AGE;
    if(ni_eq(w,"tall"))return NC_HEIGHT;
    if(ni_eq(w,"long"))return NC_LENGTH;
    if(ni_eq(w,"wide"))return NC_WIDTH;
    if(ni_eq(w,"deep"))return NC_DEPTH;
    if(ni_eq(w,"heavy"))return NC_WEIGHT;
    return NC_NONE;
}
static const char*nc_unit(const NiWord*w,NcAxis a){
    if(a==NC_AGE){
        if(NI_IS(w,"year","years"))return"years";
        if(NI_IS(w,"month","months"))return"months";
        if(NI_IS(w,"week","weeks"))return"weeks";
        if(NI_IS(w,"day","days"))return"days";
        return NULL;
    }
    static const char*const units[][2]={{"m","m"},{"meter","m"},{"meters","m"},{"metre","m"},{"metres","m"},{"cm","cm"},{"centimeter","cm"},{"centimeters","cm"},{"mm","mm"},{"km","km"},{"kilometer","km"},{"kilometers","km"},{"feet","ft"},{"foot","ft"},{"ft","ft"},{"inch","in"},{"inches","in"},{"kg","kg"},{"kilogram","kg"},{"kilograms","kg"},{"g","g"},{"gram","g"},{"grams","g"},{"pound","lb"},{"pounds","lb"},{"lb","lb"},{"lbs","lb"}};
    for(size_t i=0;i<sizeof units/sizeof*units;i++)if(ni_eq(w,units[i][0])){
        bool mass=!strcmp(units[i][1],"kg")||!strcmp(units[i][1],"g")||!strcmp(units[i][1],"lb");
        if(mass!=(a==NC_WEIGHT))return NULL;
        return units[i][1];
    }
    return NULL;
}
static bool nc_numeric_order(NcNode a,NcNode b,NcAxis axis,int*ord){
    if(!a.measured||!b.measured||a.conflict||b.conflict)return false;
    if(!strcmp(a.unit,b.unit)){*ord=a.value>b.value?1:a.value<b.value?-1:0;return true;}
    if(axis==NC_AGE)return false;
    return quantity_order(a.value,a.unit,b.value,b.unit,ord,NULL,NULL);
}
static void nc_source_measure(const NiText*t,const NcQuery*q,NcGraph*g,NiSpan proof){
    if(q->cmp.axis<NC_AGE||q->cmp.axis>NC_WEIGHT)return;
    const NiWord*w=t->w;
    for(size_t v=1;v+2<t->n;v++){
        bool weight=NI_IS(w+v,"weigh","weighs","weighed");
        if(!weight&&(!ni_be(w+v)||ni_tense(w+v)!=q->tense))continue;
        if(weight&&((ni_eq(w+v,"weighed")?1:2)!=q->tense||q->cmp.axis!=NC_WEIGHT))continue;
        NiSpan target=ni_range(t,0,v);if(!nc_target(target))continue;
        long double value;size_t next;
        if(!ni_read_number(t,v+1,t->n,&value,&next)||next>=t->n)continue;
        NcAxis axis=weight?NC_WEIGHT:next+2==t->n?nc_measure_axis(w+next+1):NC_NONE;
        if(weight&&next+1!=t->n)continue;
        if(axis!=q->cmp.axis)continue;
        const char*unit=nc_unit(w+next,axis);if(!unit)continue;
        size_t i=nc_node(g,target);if(i==SIZE_MAX)return;
        NcNode*n=g->node+i;NcNode m={target,proof,value,unit,true,false};
        if(n->measured){int ord;if(!nc_numeric_order(*n,m,axis,&ord)||ord)n->conflict=true;}
        else *n=m;
    }
}
static bool nc_build(NcGraph*g,const char*body,const NcQuery*q){
    const char*p=body;NiSpan s;
    while(ni_next(&p,&s)){
        if(ni_empty(s)||ni_quoted(s))continue;
        NiText t=ni_tokens(s);
        if(!ni_clean(&t,true)||t.n<3)continue;
        nc_source_order(&t,q,g,s);nc_source_measure(&t,q,g,s);
    }
    if(g->bad)return false;
    for(size_t a=0;a<g->n;a++)for(size_t b=a+1;b<g->n;b++){
        int ord;if(nc_numeric_order(g->node[a],g->node[b],q->cmp.axis,&ord)&&ord)
            nc_edge(g,ord>0?a:b,ord>0?b:a,ni_union(g->node[a].proof,g->node[b].proof),false);
    }
    for(size_t m=0;m<g->n;m++)for(size_t a=0;a<g->n;a++)for(size_t b=0;b<g->n;b++)
        if(!ni_empty(g->edge[a][m])&&!ni_empty(g->edge[m][b])){
            if(a==b)return false;
            if(ni_empty(g->edge[a][b]))g->edge[a][b]=ni_union(g->edge[a][m],g->edge[m][b]);
        }
    for(size_t a=0;a<g->n;a++)for(size_t b=0;b<g->n;b++)if(!ni_empty(g->edge[a][b])){
        if(!ni_empty(g->notedge[a][b]))return false;
        int ord;if(nc_numeric_order(g->node[a],g->node[b],q->cmp.axis,&ord)&&ord<=0)return false;
    }
    return true;
}
static size_t nc_find(const NcGraph*g,NiSpan key){
    for(size_t j=0;j<g->n;j++)if(ni_same(g->node[j].entity,key))return j;
    return SIZE_MAX;
}
bool reading_next_infer_compare(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)k;(void)i;*polar=false;
    if(!ni_safe_source(body,q))return true;
    NcQuery query={0};if(!nc_query(q,&query))return true;
    NcGraph*g=calloc(1,sizeof*g);if(!g)return false;
    bool ok=true;
    if(!nc_build(g,body,&query)){free(g);return true;}
    size_t id[8];for(size_t j=0;j<query.n;j++){id[j]=nc_find(g,query.target[j]);if(id[j]==SIZE_MAX||g->node[id[j]].conflict){free(g);return true;}}
    const char*label="提示資料（比較属性・順序関係）",*version="reading-next-compare-v1";
    size_t a=query.cmp.dir>0?id[0]:id[1],b=query.cmp.dir>0?id[1]:id[0];
    if(query.mode==NC_POLAR){
        NiSpan pos=g->edge[a][b],neg=ni_union(g->edge[b][a],g->notedge[a][b]);int ord;
        if(nc_numeric_order(g->node[a],g->node[b],query.cmp.axis,&ord)&&ord==0)neg=ni_union(g->node[a].proof,g->node[b].proof);
        if(!ni_empty(pos)&&ni_empty(neg))ok=ni_polar(out,1,pos,label,version,polar);
        else if(ni_empty(pos)&&!ni_empty(neg))ok=ni_polar(out,-1,neg,label,version,polar);
    }else if(query.mode==NC_DELTA){
        NcNode x=g->node[a],y=g->node[b];
        long double delta=0;const char*unit=NULL;int ord;
        if(nc_numeric_order(x,y,query.cmp.axis,&ord)&&ord>0){
            if(!strcmp(x.unit,y.unit)){delta=x.value-y.value;unit=x.unit;}
            else if(query.cmp.axis!=NC_AGE&&!quantity_order(x.value,x.unit,y.value,y.unit,&ord,&delta,&unit))unit=NULL;
            if(unit)ok=ni_answer_number(out,delta,unit,ni_union(x.proof,y.proof),label,version);
        }
    }else{
        size_t winner=SIZE_MAX;NiSpan proof={0};
        for(size_t j=0;j<query.n;j++){
            bool all=true;NiSpan p={0};
            for(size_t l=0;l<query.n;l++)if(j!=l){
                NiSpan edge=query.cmp.dir>0?g->edge[id[j]][id[l]]:g->edge[id[l]][id[j]];
                if(ni_empty(edge)){all=false;break;}
                p=ni_union(p,edge);
            }
            if(all){if(winner!=SIZE_MAX){winner=SIZE_MAX;break;}winner=j;proof=p;}
        }
        if(winner!=SIZE_MAX)ok=ni_answer_span(out,g->node[id[winner]].entity,proof,label,version);
    }
    free(g);return ok;
}

/* 共通意味座標上の順序・計測比較。軸の字義、単位変換と既存演算を
 * 再利用し、観測フレームの主体・比較項・時制・範囲だけを入力にする。
 * 根拠は独立した原文断片の集合（ポインタ区間の連結ではない）。 */
#include "chat_hds_meaning.h"
#define HC_PROOFS 128u
typedef struct {uint64_t bits[2];} HcProof;
typedef struct{
    NcNode nodes[NC_N];HcProof measure[NC_N],edge[NC_N][NC_N],opposed[NC_N][NC_N];
    size_t n,np;const char *proof[HC_PROOFS];bool limited,conflict;
} HcGraph;
typedef struct{NcQuery op;const char *context;bool negative;} HcRequest;

static bool hc_empty(HcProof p){return !p.bits[0]&&!p.bits[1];}
static HcProof hc_union(HcProof a,HcProof b){
    return(HcProof){{a.bits[0]|b.bits[0],a.bits[1]|b.bits[1]}};
}
static HcProof hc_proof(HcGraph *g,const char *proof){
    HcProof p={0};size_t j=0;
    if(!proof||!*proof)return p;
    for(;j<g->np;j++)if(!strcmp(g->proof[j],proof))break;
    if(j==g->np){
        if(g->np==HC_PROOFS){g->limited=true;return p;}
        g->proof[g->np++]=proof;
    }
    p.bits[j/64]|=UINT64_C(1)<<(j%64);return p;
}
static size_t hc_node(HcGraph *g,NiSpan entity){
    for(size_t j=0;j<g->n;j++)if(ni_same(g->nodes[j].entity,entity))return j;
    if(g->n==NC_N){g->limited=true;return SIZE_MAX;}
    size_t j=g->n++;g->nodes[j].entity=entity;return j;
}
static size_t hc_find(const HcGraph *g,NiSpan entity){
    for(size_t j=0;j<g->n;j++)if(ni_same(g->nodes[j].entity,entity))return j;
    return SIZE_MAX;
}
static void hc_edge(HcGraph *g,size_t a,size_t b,HcProof proof,bool negative){
    if(a==SIZE_MAX||b==SIZE_MAX||hc_empty(proof))return;
    if(a==b&&!negative){g->conflict=true;return;}
    HcProof *dst=negative?&g->opposed[a][b]:&g->edge[a][b];
    if(hc_empty(*dst))*dst=proof;
}
static bool hc_frame(const HmFrame *f){
    if(f->scope!=HM_ASSERT||f->relation!=HM_PREDICATE||f->japanese||f->speech||
       f->modal||f->qualifier||f->relative_full||f->aspect||f->complement)return false;
    for(size_t r=0;r<HM_ROLES;r++)if(r!=HM_SUBJECT&&r!=HM_OBJECT&&r!=HM_COMPLEMENT&&f->role[r])return false;
    return !(f->role[HM_OBJECT]&&f->role[HM_COMPLEMENT]);
}
static int hc_tense(HmTime t){return t==HM_PAST?1:t==HM_PRESENT?2:0;}
/* A shared adjective can denote distinct axes ("shorter" = height or
 * length). Such a source is not silently forced onto the first dictionary
 * sense. This migration does not introduce an unsupported axis mapping. */
static bool hc_ambiguous_axis(const NiText *t){
    for(size_t j=0;j<t->n;j++)if(NI_IS(t->w+j,"shorter","shortest","slower","slowest"))return true;
    return false;
}
static bool hc_parse_order(const char *s,NcComparison *cmp,NiSpan *other){
    if(!s)return false;
    NiText t=ni_tokens(ni_str(s));
    if(t.bad||hc_ambiguous_axis(&t)||!ni_clean(&t,false))return false;
    for(size_t j=1;j<=2&&j+1<t.n;j++)if(ni_eq(t.w+j,"than")){
        NcComparison c=nc_adj(&t,0,j);NiSpan b=ni_range(&t,j+1,t.n);
        if(c.axis&&nc_target(b)){*cmp=c;*other=b;return true;}
    }
    return false;
}
static bool hc_typed(const HmRequest *q,HcRequest *r){
    if(!q||!q->polar||q->edge_query||q->measure||q->count||q->open||
       !q->frame.predicate||!hm_same(q->frame.predicate,"be")||
       !hc_frame(&q->frame)||!hc_tense(q->frame.tense))return false;
    NiSpan a=ni_str(q->frame.role[HM_SUBJECT]),b={0};NcComparison c={0};
    const char *v=q->frame.role[HM_OBJECT]?q->frame.role[HM_OBJECT]:q->frame.role[HM_COMPLEMENT];
    if(!nc_target(a)||!hc_parse_order(v,&c,&b)||ni_same(a,b))return false;
    r->op=(NcQuery){NC_POLAR,c,hc_tense(q->frame.tense),{a,b},2};
    r->negative=q->frame.negative;r->context=q->context_proof;return true;
}
static bool hc_surface(const char *original,HcRequest *r){
    NiText t=ni_tokens(ni_str(original));
    if(t.bad||hc_ambiguous_axis(&t))return false;
    return nc_query(original,&r->op);
}
static void hc_observe_order(HcGraph *g,const HmFrame *f,const NcQuery *q){
    if(!hm_same(f->predicate,"be"))return;
    NiSpan a=ni_str(f->role[HM_SUBJECT]),b={0};NcComparison c={0};
    const char *v=f->role[HM_OBJECT]?f->role[HM_OBJECT]:f->role[HM_COMPLEMENT];
    if(!nc_target(a)||!hc_parse_order(v,&c,&b)||c.axis!=q->cmp.axis)return;
    size_t x=hc_node(g,a),y=hc_node(g,b);HcProof p=hc_proof(g,f->source);
    hc_edge(g,c.dir>0?x:y,c.dir>0?y:x,p,f->negative);
}
static void hc_observe_measure(HcGraph *g,const HmFrame *f,const NcQuery *q){
    if(q->cmp.axis<NC_AGE||q->cmp.axis>NC_WEIGHT)return;
    bool weight=hm_same(f->predicate,"weigh");
    if(!weight&&!hm_same(f->predicate,"be"))return;
    if(weight&&q->cmp.axis!=NC_WEIGHT)return;
    NiSpan a=ni_str(f->role[HM_SUBJECT]);if(!nc_target(a))return;
    const char *v=f->role[HM_OBJECT]?f->role[HM_OBJECT]:f->role[HM_COMPLEMENT];if(!v)return;
    NiText t=ni_tokens(ni_str(v));long double x=0;size_t next=0;
    if(t.bad||!ni_clean(&t,false)||!ni_read_number(&t,0,t.n,&x,&next)||next>=t.n)return;
    NcAxis axis=weight?NC_WEIGHT:next+2==t.n?nc_measure_axis(t.w+next+1):NC_NONE;
    if((weight&&next+1!=t.n)||axis!=q->cmp.axis)return;
    const char *unit=nc_unit(t.w+next,axis);if(!unit)return;
    size_t j=hc_node(g,a);if(j==SIZE_MAX)return;
    NcNode *n=g->nodes+j,m={a,{0},x,unit,true,false};
    HcProof proof=hc_proof(g,f->source);
    if(f->negative){n->conflict=true;return;}
    if(n->measured){
        int ord=0;if(!nc_numeric_order(*n,m,axis,&ord)||ord)n->conflict=true;
        g->measure[j]=hc_union(g->measure[j],proof);
    }else{
        bool conflict=n->conflict;*n=m;n->conflict=conflict;g->measure[j]=proof;
    }
}
static void hc_close(HcGraph *g,NcAxis axis){
    if(g->conflict||g->limited)return;
    for(size_t a=0;a<g->n;a++)for(size_t b=a+1;b<g->n;b++){
        int ord=0;
        if(nc_numeric_order(g->nodes[a],g->nodes[b],axis,&ord)&&ord)
            hc_edge(g,ord>0?a:b,ord>0?b:a,hc_union(g->measure[a],g->measure[b]),false);
    }
    for(size_t m=0;m<g->n;m++)for(size_t a=0;a<g->n;a++)for(size_t b=0;b<g->n;b++){
        if(hc_empty(g->edge[a][m])||hc_empty(g->edge[m][b]))continue;
        if(a==b){g->conflict=true;return;}
        if(hc_empty(g->edge[a][b]))g->edge[a][b]=hc_union(g->edge[a][m],g->edge[m][b]);
    }
    for(size_t a=0;a<g->n;a++)for(size_t b=0;b<g->n;b++){
        if(hc_empty(g->edge[a][b]))continue;
        int ord=0;
        if(!hc_empty(g->opposed[a][b])||
           (nc_numeric_order(g->nodes[a],g->nodes[b],axis,&ord)&&ord<=0)){
            g->conflict=true;return;
        }
    }
}
static bool hc_emit(const HmGraph *source,const HcGraph *g,HcProof proof,const char *value,
                    const char *context,Evidence *out){
    if(hc_empty(proof)||!value||!*value)return true;
    ChatBuf b={0};bool ok=true;
    for(size_t j=0;j<g->np&&ok;j++)if(proof.bits[j/64]&(UINT64_C(1)<<(j%64))){
        if(!hm_source_valid(source->body,g->proof[j])){free(b.s);return true;}
        if(!b.s||!strstr(b.s,g->proof[j]))ok=(!b.n||cb_add(&b,"\n"))&&cb_add(&b,g->proof[j]);
    }
    if(context){
        if(!hm_source_valid(source->body,context)){free(b.s);return true;}
        if(ok&&(!b.s||!strstr(b.s,context)))ok=(!b.n||cb_add(&b,"\n"))&&cb_add(&b,context);
    }
    if(ok&&b.s)ok=evidence_add(out,value,"提示資料（共通意味比較・順序作用）",b.s,"hds-meaning-comparison-v1");
    free(b.s);return ok;
}
static bool hc_evaluate(const HmGraph *source,const HcRequest *r,Evidence *out,bool *polar){
    const NcQuery *q=&r->op;
    if(source->limited||q->n<2||q->n>8)return true;
    HcGraph *g=calloc(1,sizeof *g);if(!g)return false;
    for(size_t j=0;j<source->n&&!g->limited;j++){
        const HmFrame *f=source->v+j;
        if(!f->source||!hm_source_valid(source->body,f->source)||!hc_frame(f)||
           hc_tense(f->tense)!=q->tense)continue;
        hc_observe_order(g,f,q);hc_observe_measure(g,f,q);
    }
    hc_close(g,q->cmp.axis);bool ok=true;
    if(g->limited||g->conflict)goto done;
    size_t id[8];
    for(size_t j=0;j<q->n;j++){
        id[j]=hc_find(g,q->target[j]);
        if(id[j]==SIZE_MAX||g->nodes[id[j]].conflict)goto done;
    }
    size_t a=q->cmp.dir>0?id[0]:id[1],b=q->cmp.dir>0?id[1]:id[0];
    if(q->mode==NC_POLAR){
        HcProof yes=g->edge[a][b],no=hc_union(g->edge[b][a],g->opposed[a][b]);int ord=0;
        if(nc_numeric_order(g->nodes[a],g->nodes[b],q->cmp.axis,&ord)&&ord==0)
            no=hc_union(no,hc_union(g->measure[a],g->measure[b]));
        if(r->negative){HcProof t=yes;yes=no;no=t;}
        if(hc_empty(yes)!=hc_empty(no)){
            HcProof p=hc_empty(yes)?no:yes;
            ok=hc_emit(source,g,p,hc_empty(yes)?"反証":"一致",r->context,out);
            if(ok&&out->n)*polar=true;
        }
    }else if(q->mode==NC_DELTA){
        NcNode x=g->nodes[a],y=g->nodes[b];long double delta=0;int ord=0;const char *unit=NULL;
        if(nc_numeric_order(x,y,q->cmp.axis,&ord)&&ord>0){
            if(!strcmp(x.unit,y.unit)){delta=x.value-y.value;unit=x.unit;}
            else if(q->cmp.axis!=NC_AGE&&!quantity_order(x.value,x.unit,y.value,y.unit,&ord,&delta,&unit))unit=NULL;
            if(unit&&isfinite(delta)&&delta>0){
                char value[160];int n=snprintf(value,sizeof value,"%.15Lg %s",delta,unit);
                if(n>0&&(size_t)n<sizeof value)
                    ok=hc_emit(source,g,hc_union(g->measure[a],g->measure[b]),value,r->context,out);
            }
        }
    }else{
        size_t winner=SIZE_MAX;HcProof p={0};
        for(size_t j=0;j<q->n;j++){
            bool all=true;HcProof proof={0};
            for(size_t l=0;l<q->n;l++)if(j!=l){
                HcProof edge=q->cmp.dir>0?g->edge[id[j]][id[l]]:g->edge[id[l]][id[j]];
                if(hc_empty(edge)){all=false;break;}
                proof=hc_union(proof,edge);
            }
            if(all){if(winner!=SIZE_MAX)goto done;winner=j;p=proof;}
        }
        if(winner!=SIZE_MAX){
            NiSpan v=q->target[winner];char *value=chat_slice(v.a,(size_t)(v.z-v.a));
            if(!value)ok=false;
            else{ok=hc_emit(source,g,p,value,r->context,out);free(value);}
        }
    }
done:
    free(g);return ok;
}
bool hm_compare_applicable(const HmRequest *q){
    HcRequest r={0};return hc_typed(q,&r);
}
bool hm_compare_project(const Knowledge *k,const HmGraph *g,const HmRequest *q,Evidence *out,bool *polar){
    if(!k||!g||!g->body||!q||!out||!polar)return false;
    HcRequest r={0};return !hc_typed(q,&r)||hc_evaluate(g,&r,out,polar);
}
bool hm_compare_surface_project(const Knowledge *k,const HmGraph *g,const char *original,Evidence *out,bool *polar){
    if(!k||!g||!g->body||!original||!out||!polar)return false;
    HcRequest r={0};
    if(!ni_safe_source(g->body,original)||!hc_surface(original,&r))return true;
    return hc_evaluate(g,&r,out,polar);
}
