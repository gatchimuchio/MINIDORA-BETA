/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_growth_number.h"

/* An explicit subset cardinality and explicit containing cardinality are
 * separate observations. A percentage query requires the identical group,
 * property and tense, and cannot infer the rest of an open list. */
typedef enum {GP_PERCENT,GP_FRACTION,GP_PROPORTION} GpOp;
typedef struct{GpOp op;NrxSpan group,property;size_t cop;bool active,has_whole;uint64_t whole;} GpRequest;
typedef struct{uint64_t part,whole;bool found,conflict;ExText proof;} GpCounts;

static bool gp_parse(const Knowledge*k,const NrxTokens*t,size_t start,GpRequest*r){
    *r=(GpRequest){0};
    if(t->overflow||t->n<5||!nrx_eq(t,0,"what")||!nrx_eq(t,2,"of")||!gn_contiguous(t,0,t->n))return false;
    if(NRX_IS(t->w[1].k,"percentage","percent"))r->op=GP_PERCENT;
    else if(NRX_IS(t->w[1].k,"fraction","portion"))r->op=GP_FRACTION;
    else if(nrx_eq(t,1,"proportion"))r->op=GP_PROPORTION;
    else return false;
    size_t g=3;
    if(nrx_eq(t,g,"all"))g++;
    /* A cardinal modifier of the requested cohort is a constraint, not
     * its nominal identity. It must be independently confirmed in the
     * document. Preserve the original nominal when no count is present. */
    size_t cardinal=g,after=0;
    if(nrx_eq(t,cardinal,"the"))cardinal++;
    if(cardinal<t->n&&gn_number(t,cardinal,t->n,&r->whole,&after)){
        if(after>=t->n-1)return false;
        r->has_whole=true;g=after;
    }
    size_t v=g+1;while(v<t->n&&!NRX_IS(t->w[v].k,"are","were","is","was"))v++;
    if(v>=t->n-1){
        /* Return each syntactically eligible predicate separately. A word
         * inside an object can also have a verb sense. Only the source-bound
         * projection below can resolve such competing role coordinates. */
        size_t found=t->n;
        for(size_t p=start>g+1?start:g+1;p<t->n;p++){
            char past[80]={0},base[80]={0};
            if(nrx_aux(t->w[p].k)||ex_modal(t->w[p].k))continue;
            bool is_past=nrx_lemma(k,t,p,LX_PAST,past);
            bool is_base=nrx_lemma(k,t,p,LX_BASE,base);
            if(is_past==is_base)continue;
            if(!gn_query_nominal(k,t,(NrxSpan){g,p}))continue;
            if(p+1<t->n&&!gn_query_nominal(k,t,(NrxSpan){p+1,t->n}))continue;
            found=p;break;
        }
        if(found==t->n)return false;
        r->active=true;
        r->group=(NrxSpan){g,found};r->cop=found;
        r->property=(NrxSpan){found+1,t->n};
        return true;
    }
    if(start>v)return false;
    r->group=(NrxSpan){g,v};r->property=(NrxSpan){v+1,t->n};r->cop=v;
    return gn_query_nominal(k,t,r->group)&&gn_query_nominal(k,t,r->property);
}
static bool gp_of(const NrxTokens*t,size_t a,size_t*z){
    if(nrx_eq(t,a,"of"))*z=a+1;
    else if(nrx_eq(t,a,"out")&&nrx_eq(t,a+1,"of")&&gn_space(t->w[a].z,t->w[a+1].a))*z=a+2;
    else return false;
    return true;
}
/* An explicitly written denominator total is a single cardinal
 * coordinate. Require contiguous qualifiers; no approximate totals. */
static bool gp_total(const NrxTokens*t,size_t a,size_t z,uint64_t*n,size_t*end){
    if(a>=z)return false;
    if(z-a>=4&&nrx_eq(t,a,"a")&&nrx_eq(t,a+1,"total")&&nrx_eq(t,a+2,"of")){
        if(!gn_contiguous(t,a,a+4))return false;
        a+=3;
    }
    return gn_number(t,a,z,n,end);
}
static void gp_record(GpCounts*c,uint64_t part,uint64_t whole,ExText proof){
    if(!whole||part>whole||(c->found&&(c->part!=part||c->whole!=whole))){c->conflict=true;return;}
    c->part=part;c->whole=whole;c->found=true;c->proof=proof;
}
static bool gp_nominal(const NrxTokens*t,size_t a,size_t z,const NrxTokens*q,NrxSpan query){
    return gn_words(t,(NrxSpan){a,z},q,query);
}
/* A relative clause can explicitly identify a subset of a preceding
 * cardinal cohort: "There were 24 visitors, of whom 6 arrived".
 * Require the original comma, exact group and fully consumed clause. */
static bool gp_comma(const NrxTokens*t,size_t i){
    if(!i||i>=t->n)return false;
    const char*p=t->w[i-1].z,*z=t->w[i].a;
    while(p<z&&isspace((unsigned char)*p))p++;
    if(p==z||*p++!=',')return false;
    while(p<z&&isspace((unsigned char)*p))p++;
    return p==z;
}
static bool gp_relative(const NrxTokens*t,const NrxTokens*q,const GpRequest*r,size_t v,uint64_t*n,uint64_t*d){
    size_t a=0,g=0,comma=0,stop=0;
    if(nrx_eq(t,0,"there")&&NRX_IS(t->w[1].k,"are","were","is","was"))a=2;
    if(a>=v||!gp_total(t,a,v,d,&g)||g>=v)return false;
    if(!gn_contiguous(t,0,a+1)||!gn_space(t->w[g-1].z,t->w[g].a))return false;
    /* An existential cohort can also be resumed by an explicit local
     * anaphor: "There were 24 visitors, and 6 of them arrived".
     * Without the existential antecedent this projection is unavailable. */
    for(comma=g+1;comma<v;comma++){
        if(gp_comma(t,comma))break;
        if(a==2&&nrx_eq(t,comma,"and")&&gn_space(t->w[comma-1].z,t->w[comma].a))break;
    }
    if(comma>=v)return false;
    size_t group_end=comma;
    if(group_end>=g+3&&nrx_eq(t,group_end-2,"in")&&nrx_eq(t,group_end-1,"total")){
        if(!gn_contiguous(t,g,group_end))return false;
        group_end-=2;
    }
    if(!gp_nominal(t,g,group_end,q,r->group))return false;
    if(nrx_eq(t,comma,"and")){
        if(a!=2||comma+3>=v||!nrx_eq(t,v-2,"of")||!nrx_eq(t,v-1,"them")||
           !gn_contiguous(t,comma,v)||!gn_number(t,comma+1,v-2,n,&stop)||stop!=v-2)return false;
    }else if(nrx_eq(t,comma,"of")&&comma+2<v&&NRX_IS(t->w[comma+1].k,"whom","which")){
        if(!gn_contiguous(t,comma,v)||!gn_number(t,comma+2,v,n,&stop)||stop!=v)return false;
    }else{
        if(v<comma+3||!nrx_eq(t,v-2,"of")||!NRX_IS(t->w[v-1].k,"whom","which")||
           !gn_contiguous(t,comma,v)||!gn_number(t,comma,v-2,n,&stop)||stop!=v-2)return false;
    }
    return gn_space(t->w[v-1].z,t->w[v].a);
}
/* Postposed and fronted forms each fully consume a source coordinate, not
 * just tokens near two numbers. Fronted form requires the written comma. */
static void gp_observe(const NrxTokens*t,const NrxTokens*q,const GpRequest*r,ExText proof,GpCounts*c){
    if(t->overflow||t->n<5||!gn_endpoint(proof.a,proof.z,t))return;
    size_t v=1;bool past=NRX_IS(q->w[r->cop].k,"were","was");
    if(r->active){
        size_t objects=r->property.z-r->property.a;
        if(objects>=t->n-1)return;
        v=t->n-objects-1;
        if(!nrx_eq(t,v,q->w[r->cop].k))return;
        if(objects&&(!gp_nominal(t,v+1,t->n,q,r->property)||
                     !gn_space(t->w[v].z,t->w[v+1].a)))return;
    }else{
        size_t properties=r->property.z-r->property.a;
        if(!properties||properties>=t->n-1)return;
        v=t->n-properties-1;
        if(!(past?NRX_IS(t->w[v].k,"were","was"):NRX_IS(t->w[v].k,"are","is"))||
           !gp_nominal(t,v+1,t->n,q,r->property)||!gn_space(t->w[v].z,t->w[v+1].a))return;
    }
    uint64_t n=0,d=0;size_t j=0,h=0,z=0;
    if(gp_relative(t,q,r,v,&n,&d)){
        /* Already bound by the explicit relative-clause coordinate. */
    }else if(NRX_IS(t->w[0].k,"of","among")||(nrx_eq(t,0,"out")&&nrx_eq(t,1,"of"))){
        j=nrx_eq(t,0,"out")?2:1;
        if(nrx_eq(t,j,"the"))j++;
        if(!gp_total(t,j,v,&d,&h)||h>=v) return;
        size_t comma=h+1;while(comma<v&&!nrx_gap(t,comma,","))comma++;
        if(comma>=v||!gp_nominal(t,h,comma,q,r->group)||!gn_number(t,comma,v,&n,&z)||z!=v)return;
        const char*p=t->w[comma-1].z;while(p<t->w[comma].a&&isspace((unsigned char)*p))p++;
        if(p==t->w[comma].a||*p++!=',')return;
        if(p<t->w[comma].a&&!gn_space(p,t->w[comma].a))return;
        if(!gn_contiguous(t,0,j+1)||!gn_space(t->w[h-1].z,t->w[h].a)||!gn_space(t->w[v-1].z,t->w[v].a))return;
    }else{
        if(!gn_number(t,0,v,&n,&j)||j>=v||!gp_of(t,j,&h))return;
        if(!gn_space(t->w[j-1].z,t->w[j].a)||h>=v)return;
        if(nrx_eq(t,h,"the"))h++;
        if(h>=v||!gp_total(t,h,v,&d,&z)||z>=v||!gp_nominal(t,z,v,q,r->group))return;
        if(!gn_space(t->w[h-1].z,t->w[h].a)||!gn_space(t->w[z-1].z,t->w[z].a)||!gn_space(t->w[v-1].z,t->w[v].a))return;
    }
    if(nrx_risky(t)){c->conflict=true;return;}
    if((nrx_eq(t,v,"is")||nrx_eq(t,v,"was"))&&n!=1)return;
    /* An explicit requested total cannot override contradictory source
     * cardinality or manufacture an otherwise absent denominator. */
    if(r->has_whole&&d!=r->whole){c->conflict=true;return;}
    gp_record(c,n,d,proof);
}
bool reading_growth_partwhole_scope(const Knowledge*k,const char*q){
    if(!k||!q||strlen(q)>CHAT_TEXT_MAX)return false;
    NrxTokens t=nrx_tokenize(q,q+strlen(q));GpRequest request={0};
    return gp_parse(k,&t,0,&request);
}
bool reading_growth_partwhole_project(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*polar,bool*conflict){
    if(conflict)*conflict=false;
    (void)i;if(!k||!b||!q||!out||!polar||out->n)return true;
    *polar=false;NrxTokens ask=nrx_tokenize(q,q+strlen(q));GpRequest req={0};
    GpCounts counts={0};GpOp op=GP_PERCENT;
    /* Each candidate must bind the complete group, predicate, object and
     * source quantity. Distinct evidenced interpretations are a conflict,
     * even if they happen to yield the same numeric value. */
    for(size_t start=0;gp_parse(k,&ask,start,&req);start=req.cop+1){
        GpCounts candidate={0};const char*cursor=b,*a,*z;
        while(!candidate.conflict&&nrx_sentence(&cursor,&a,&z)){
            while(z>a&&isspace((unsigned char)z[-1]))z--;
            NrxTokens t=nrx_tokenize(a,z);
            gp_observe(&t,&ask,&req,(ExText){a,z},&candidate);
        }
        if(candidate.conflict||(candidate.found&&counts.found)){counts.conflict=true;break;}
        if(candidate.found){counts=candidate;op=req.op;}
    }
    if(conflict)*conflict=counts.conflict;
    if(!counts.found||counts.conflict)return true;
    char value[96];uint64_t n=counts.part,d=counts.whole;
    if(op==GP_FRACTION){uint64_t g=gn_gcd(n,d);snprintf(value,sizeof value,"%llu/%llu",(unsigned long long)(n/g),(unsigned long long)(d/g));}
    else if(!gn_fraction(op==GP_PERCENT?n*100u:n,d,op==GP_PERCENT?"%":"",value))return true;
    NrxPick pick={0};
    nrx_accept_value(&pick,value,counts.proof.a,counts.proof.z);
    return nrx_finish(&pick,out,"reading-growth-partwhole-v1");
}

bool reading_growth_partwhole(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    return reading_growth_partwhole_project(k,b,i,q,out,polar,NULL);
}
