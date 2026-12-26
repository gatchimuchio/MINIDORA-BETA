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
