/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_growth_pairs.h"
#include "chat_exp4_ctx_private.h"

/* In this module the previous adopted ANSWER, not the alternatives in
 * the previous question, establishes the order. An arbitrary two-name
 * history does not have a common answer coordinate. */
typedef struct {size_t a,z;unsigned pick;bool valid;} GcPairRef;

static GcPairRef gc_reference(const NDWord*w,size_t n,size_t lead){
    GcPairRef out={0};
    for(size_t j=lead+1;j+1<n;j++){
        if(strcmp(w[j].key,"the"))continue;
        const char*s=w[j+1].key;
        if(!ND_IS(s,"former","latter","first","second"))continue;
        size_t z=j+2;
        bool ordinal=ND_IS(s,"first","second");
        if(z<n&&ND_IS(w[z].key,"one","person","item","object"))z++;
        else if(ordinal)return (GcPairRef){0};
        if(out.valid)return(GcPairRef){0};
        out=(GcPairRef){.a=j,.z=z,.pick=(unsigned)ND_IS(s,"latter","second"),.valid=true};
        j=z-1;
    }
    return out;
}
static bool gc_nominal_question(const char*q){
    const NDSpan s=nd_question(nd_text(q));NDWord w[EC_LIMIT];
    const size_t n=nd_words(s,w,EC_LIMIT),a=cx_lead(w,n);
    if(a+2>=n||!ND_IS(w[a].key,"who","whom","what","which"))return false;
    if(ND_IS(w[a+1].key,"many","much","color","colour","size","time","date","year","age","distance","price","height","weight","length","number","temperature"))return false;
    for(size_t j=a;j<n;j++)if(ND_IS(w[j].key,"or","either","neither","former","latter","except","only"))return false;
    /* A generic action request "what did X do?" does not select a
       nominal pair just because a renderer used conjunction. */
    if(!strcmp(w[a].key,"what")&&!strcmp(w[n-1].key,"do"))return false;
    return true;
}
static bool gc_proof_pair(const Knowledge*k,const ECPrior*prior,GpPair answer){
    NDWord aw[EC_LIMIT];
    size_t count=nd_words(nd_question(nd_text(prior->answer)),aw,EC_LIMIT);
    if(count<3)return false;
    NDSpan s;const char*cur=prior->proof,*end=cur+strlen(cur);size_t seen=0;
    while(nd_next_sentence(&cur,end,&s)){
        if(!gp_positive(s))continue;
        NDWord w[EC_LIMIT];size_t n=nd_words(s,w,EC_LIMIT);
        for(size_t a=0;a+count<=n;a++){
            if(!nd_words_equal(w+a,count,aw,count))continue;
            GpPair f=gp_pair(k,w,a,a+count);
            if(gp_same_pair(answer,f))seen++;
        }
    }
    return seen==1;
}
bool reading_growth_pair_context(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!cx_valid(k,b,i,q,out,p))return true;
    *p=false;
    ECPrior prior=cx_recent(i,b);
    if(!prior.accepted||!gc_nominal_question(prior.question)||strlen(prior.answer)>512)return true;
    NDWord previous[EC_LIMIT],w[EC_LIMIT];size_t m=nd_words(nd_question(nd_text(prior.answer)),previous,EC_LIMIT);
    GpPair pair=gp_pair(k,previous,0,m);
    if(!pair.valid||!gc_proof_pair(k,&prior,pair))return true;
    size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT),a=cx_lead(w,n);
    if(a>=n||(!ec_wh(w[a].key)&&!ec_aux(w[a].key)))return true;
    GcPairRef ref=gc_reference(w,n,a);
    if(!ref.valid)return true;
    for(size_t j=a;j<n;j++)if(j<ref.a||j>=ref.z){
        if(ec_ref(w[j].key)||ND_IS(w[j].key,"former","latter","first","second"))return true;
    }
    if(ref.z<n&&!ec_aux(w[ref.z].key)&&!ec_prep(w[ref.z].key)&&
       !ec_adverb(w[ref.z].key)&&!ec_verb(k,w+ref.z,LX_BASE|LX_PAST|LX_THIRD|LX_PART|LX_ING,NULL))return true;
    NDSpan target=pair.item[ref.pick];
    if(ref.z-ref.a==3){
        ECType type=ec_type(k,target,false);
        if(!strcmp(w[ref.z-1].key,"person")&&type==EC_INANIMATE)return true;
        if(ND_IS(w[ref.z-1].key,"item","object")&&type==EC_HUMAN)return true;
    }
    ChatBuf expanded={0};
    bool ok=cb_addn(&expanded,w[a].s.a,(size_t)(w[ref.a].s.a-w[a].s.a))&&
            ec_add_name(&expanded,target)&&cb_add(&expanded,w[ref.z-1].s.z);
    if(ok)ok=cx_project(k,b,b,expanded.s,nd_text(prior.proof),target,out,p);
    free(expanded.s);return ok;
}
