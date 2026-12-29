/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_growth_pairs.h"

/* "The former/latter" used as a subject or an object is an ordered
 * referent, not the adjective in "the former president". Only the
 * nearest explicit two-part source relation can establish it. */
typedef struct {size_t a,z;unsigned pick;bool valid;} GpsRef;

static bool gps_finite(const Knowledge*k,const NDWord*w){
    return r5_finite(k,w)&&!ND_IS(w->key,"may","might","could","would","will","must","should");
}
static bool gps_unambiguous(GpPair*result,GpPair f){
    if(!f.valid)return true;
    if(!result->valid){*result=f;return true;}
    return gp_same_pair(*result,f);
}
static bool gps_no_extra_finite(const Knowledge*k,const NDWord*w,size_t a,size_t z){
    for(size_t j=a;j<z;j++){
        if(ec_ref(w[j].key)||ec_wh(w[j].key)||ec_join(w[j].key)||ND_IS(w[j].key,"former","latter"))return false;
        if(j>a&&ec_aux(w[j].key))return false;
        if(j>a&&ec_verb(k,w+j,LX_PAST|LX_THIRD,NULL)&&!isupper((unsigned char)*w[j].s.a)){
            LexSenses senses={0};
            if(!k->lexicon||!lexicon_nominal_senses(k->lexicon,w[j].key,LEX_EN,&senses)||!senses.n||senses.limited)return false;
        }
    }
    return true;
}
static GpPair gps_anchor(const Knowledge*k,NDSpan s){
    NDWord w[EC_LIMIT];size_t n=nd_words(s,w,EC_LIMIT);
    if(n<5||!gp_positive(s))return (GpPair){0};
    /* No comma-separated apposition, parenthetic words, or larger list. */
    for(const char*x=s.a;x<s.z;x++)if(strchr(",;:!?()[]\"",*x))return(GpPair){0};
    GpPair result={0};
    for(size_t v=1;v<n;v++){
        if(!gps_finite(k,w+v))continue;
        /* Subject coordinate: A and B performed one simple action. */
        GpPair a=gp_pair(k,w,0,v);
        if(a.valid&&gps_no_extra_finite(k,w,v+1,n)&&!gps_unambiguous(&result,a))return(GpPair){0};
        /* Copular enumeration or explicit direct object coordinate:
           "The choices are A and B." / "The guide selected A and B." */
        if(v+3<n&&gp_nominal(k,w,0,v)&&
           (!ec_be(w[v].key)||ND_IS(w[v].key,"are","were"))){
            a=gp_pair(k,w,v+1,n);
            if(a.valid&&!gps_unambiguous(&result,a))return(GpPair){0};
        }
    }
    return result;
}
static GpsRef gps_ref(const Knowledge*k,const NDWord*w,size_t n){
    GpsRef out={0};
    for(size_t j=0;j+1<n;j++)if(!strcmp(w[j].key,"the")&&ND_IS(w[j+1].key,"former","latter")){
        size_t z=j+2;
        /* Exact subject gap or a sentence-final object gap. */
        if(!((j==0&&z<n&&gps_finite(k,w+z))||(j>0&&z==n)))return(GpsRef){0};
        if(out.valid)return(GpsRef){0};
        out=(GpsRef){.a=j,.z=z,.pick=(unsigned)!strcmp(w[j+1].key,"latter"),.valid=true};
        j++;
    }
    return out;
}
static bool gps_simple_ref(const Knowledge*k,NDSpan s,const NDWord*w,size_t n,GpsRef ref){
    if(!ref.valid||gp_risky(s))return false;
    for(const char*x=s.a;x<s.z;x++)if(strchr(",;:!?()[]\"",*x))return false;
    for(size_t j=0;j<n;j++)if(j<ref.a||j>=ref.z){
        if(ec_ref(w[j].key)||ec_join(w[j].key)||ec_wh(w[j].key)||ND_IS(w[j].key,"former","latter"))return false;
    }
    if(ref.a){
        /* Object of an ordinary finite clause. A mere noun phrase
           "the portrait of the latter" is not an asserted statement. */
        size_t v=0;
        for(size_t j=1;j<ref.a;j++)if(gp_nominal(k,w,0,j)&&gps_finite(k,w+j)){
            if(v)return false;
            v=j;
        }
        if(!v)return false;
        /* Direct/via preposition object only; no unattached embedded
           noun phrase or subordinate event. */
        size_t after=v+1;
        if(ec_do(w[v].key)){
            if(after<ref.a&&!strcmp(w[after].key,"not"))after++;
            if(after>=ref.a||!ec_verb(k,w+after,LX_BASE,NULL))return false;
            after++;
        }
        if(after<ref.a&&ec_prep(w[after].key))after++;
        if(after!=ref.a)return false;
    }
    return true;
}
bool reading_growth_pair_source(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!r5_valid(k,b,i,q,out,p))return true;
    *p=false;
    /* Query names the individual coordinate, never the reference itself;
       former/latter identity questions are owned by a prior provider. */
    if(er_ref(q))return true;
    const char*cur=b,*end=b+strlen(b);NDSpan s,anchor={0},prev={0};GpPair pair={0};
    ErPick pick={0};bool ok=true;size_t units=0;
    while(ok&&!pick.conflict&&nd_next_sentence(&cur,end,&s)){
        if(++units>ND_UNIT_LIMIT){pick.conflict=true;break;}
        if(prev.a&&!r5_same_paragraph(prev,s)){pair=(GpPair){0};anchor=(NDSpan){0};}
        NDWord w[EC_LIMIT];size_t n=nd_words(s,w,EC_LIMIT);GpsRef ref=gps_ref(k,w,n);
        if(pair.valid&&gps_simple_ref(k,s,w,n,ref)){
            ChatBuf synthetic={0};
            NDSpan bind=pair.item[ref.pick];
            ok=r5_substitute(&synthetic,s,ec_words_span(w,ref.a,ref.z),bind,false);
            if(ok)ok=r5_project(k,b,q,synthetic.s,(NDSpan){anchor.a,s.z},&pick,"growth-pair-source-v1");
            free(synthetic.s);
            /* Maintain the pair across consecutive resolved former/latter
               clauses, not other statements or paragraph breaks. */
        }else{
            pair=gps_anchor(k,s);anchor=pair.valid?s:(NDSpan){0};
        }
        prev=s;
    }
    return er_finish(&pick,out,p,ok);
}
