/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_next_relation_private.h"

/* 明示様態・方法の座標。時刻・頻度・推測と様態を混同しない。 */
typedef struct {NrxSpan actor,object;char verb[80];unsigned forms;bool passive;} NmQuery;
static bool nm_degree(const char*s){return NRX_IS(s,"very","extremely","quite","rather","remarkably","especially","perfectly","fairly","particularly","incredibly","unusually","exceptionally");}
static bool nm_nonmanner(const char*s){return NRX_IS(s,"only","also","finally","eventually","already","initially","recently","previously","usually","normally","daily","weekly","monthly","annually","yearly","rarely","frequently","often","always","never","sometimes","occasionally","actually","certainly","surely","clearly","evidently","obviously","apparently","possibly","probably","allegedly","mostly","entirely","nearly","barely","almost","likely","simply","merely","just","firstly","secondly","lastly","approximately","roughly","exactly","subsequently","immediately","lately","currently","formerly","temporarily","permanently","substantially");}
static bool nm_adverb(const Knowledge*k,const char*s){
    if(nm_nonmanner(s)||nm_degree(s))return false;
    if(NRX_IS(s,"well","fast","hard","aloud","apart","together","slowly","quickly","quietly","loudly","carefully","gently","silently","calmly","firmly","softly","angrily","politely","rudely","happily","sadly","eagerly","reluctantly","patiently","neatly","safely","smoothly","unsteadily","cheerfully","nervously","skillfully","skilfully","clumsily","briskly","boldly","bravely","warmly","coldly"))return true;
    size_t n=strlen(s);LexSenses a={0};
    return n>3&&!strcmp(s+n-2,"ly")&&k->lexicon&&lexicon_senses(k->lexicon,s,LEX_EN,LEX_ADV,&a)&&a.n&&!a.limited;
}
static bool nm_noun(const NrxTokens*t,NrxSpan s){return nrx_np(t,s)&&!NRX_IS(t->w[s.a].k,"he","she","it","they","we","you","i","him","her","them","us","me","this","that","there","here");}
static bool nm_query(const Knowledge*k,const NrxTokens*t,NmQuery*q){
    if(t->overflow||t->n<4||nrx_risky(t)||!nrx_eq(t,0,"how"))return false;
    if(nrx_do(t->w[1].k))q->forms=nrx_eq(t,1,"did")?LX_PAST:LX_BASE|LX_THIRD;
    else if(nrx_cop(t->w[1].k)){q->passive=true;q->forms=NRX_IS(t->w[1].k,"was","were")?LX_PAST:LX_BASE|LX_THIRD;}
    else return false;
    size_t found=t->n;
    for(size_t j=3;j<t->n;j++){
        if(nrx_det(t->w[j-1].k)||!nm_noun(t,(NrxSpan){2,j})||!nrx_lemma(k,t,j,q->passive?LX_PART:LX_BASE,q->verb))continue;
        if(j+1<t->n&&!nrx_np(t,(NrxSpan){j+1,t->n}))continue;
        if(found!=t->n)return false;
        found=j;
        /* The first finite predicate bounds the subject; later apparent
         * verbs are possible nominal objects, not alternate subjects. */
        break;
    }
    if(found==t->n)return false;
    q->actor=(NrxSpan){2,found};q->object=(NrxSpan){found+1,t->n};
    return true;
}
static void nm_post(const Knowledge*k,const NrxTokens*t,size_t begin,size_t end,NrxSpan*m,size_t*obj_end){
    *obj_end=end;
    if(begin>=end)return;
    if(nm_adverb(k,t->w[end-1].k)){
        size_t at=end-1;if(at>begin&&nm_degree(t->w[at-1].k))at--;
        *m=(NrxSpan){at,end};*obj_end=at;return;
    }
    for(size_t j=begin;j<end;j++){
        if(nrx_eq(t,j,"by")&&j+1<end&&lexical_verb_known(k,t->w[j+1].k,LX_ING)){
            *m=(NrxSpan){j,end};*obj_end=j;return;
        }
        if(nrx_eq(t,j,"with")&&j+1<end&&NRX_IS(t->w[end-1].k,"care","ease","difficulty","caution","precision","confidence","enthusiasm","patience","deliberation","force","effort","skill","grace")){
            *m=(NrxSpan){j,end};*obj_end=j;return;
        }
        if(nrx_eq(t,j,"in")&&j+3<end&&nrx_det(t->w[j+1].k)&&NRX_IS(t->w[end-1].k,"way","manner","fashion","style")){
            *m=(NrxSpan){j,end};*obj_end=j;return;
        }
    }
}
static bool nm_frame(const Knowledge*k,const NrxTokens*t,const NrxTokens*qt,const NmQuery*q,NrxSpan*m){
    if(t->overflow||t->n<2||nrx_risky(t))return false;
    size_t end=t->n;
    for(size_t j=0;j<t->n;j++)if(NRX_IS(t->w[j].k,"because","although","while","when","but","and","then","who","which","that","so","as")||nrx_gap(t,j,",:()"))return false;
    size_t v=t->n;NrxSpan pre={0};
    for(size_t j=1;j<end;j++){
        if(!nrx_match(k,t,j,q->passive?LX_PART:q->forms,q->verb))continue;
        size_t before=j;NrxSpan pm={0};
        if(before>1&&nm_adverb(k,t->w[before-1].k)){
            pm=(NrxSpan){before-1,before};before--;if(before>1&&nm_degree(t->w[before-1].k)){before--;pm.a=before;}
        }
        if(q->passive){
            if(before<2||!nrx_cop(t->w[before-1].k)||
              (q->forms==LX_PAST?!NRX_IS(t->w[before-1].k,"was","were"):!NRX_IS(t->w[before-1].k,"is","are","am")))continue;
            before--;
        }
        NrxSpan actor={0,before};
        if(!nm_noun(t,actor)||!nrx_same(t,actor,qt,q->actor))continue;
        if(v!=t->n)return false;
        v=j;pre=pm;
    }
    if(v==t->n)return false;
    NrxSpan post={0};size_t object_end=end;
    nm_post(k,t,v+1,end,&post,&object_end);
    NrxSpan obj={v+1,object_end};
    if(q->object.a<q->object.z){
        if(!nrx_np(t,obj)||!nrx_same(t,obj,qt,q->object))return false;
    }else if(obj.a<obj.z&&!nrx_np(t,obj))return false;
    if(pre.a<pre.z&&post.a<post.z)return false;
    *m=pre.a<pre.z?pre:post;return true;
}
bool reading_next_manner(const Knowledge*k,const char*body,const ReadIndex*idx,const char*question,Evidence*out,bool*polar){
    (void)idx;
    if(!k||!body||!question||out->n)return true;
    NrxTokens qt=nrx_tokenize(question,question+strlen(question));NmQuery q={0};
    if(!nm_query(k,&qt,&q))return true;
    const char*c=body,*a,*z;NrxPick r={0};bool unresolved=false;
    while(nrx_sentence(&c,&a,&z)){
        NrxTokens t=nrx_tokenize(a,z);NrxSpan manner={0};
        if(!nm_frame(k,&t,&qt,&q,&manner))continue;
        if(manner.a>=manner.z){unresolved=true;continue;}
        char*value=chat_slice(t.w[manner.a].a,(size_t)(t.w[manner.z-1].z-t.w[manner.a].a));
        if(!value){r.failed=true;break;}
        nrx_accept_value(&r,value,a,z);free(value);
    }
    if(unresolved)r.conflict=true;
    *polar=false;return nrx_finish(&r,out,"reading-manner-method-v1");
}
