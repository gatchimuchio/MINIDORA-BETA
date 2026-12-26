/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp2_extract_private.h"

/* A comma-closed, fronted nonfinite modifier explicitly binds its
 * otherwise omitted subject to the matrix subject. Passive participles
 * bind the affected entity, not the hidden actor. */
static bool xm_loc(const char*s){return NRX_IS(s,"in","on","at","near","inside","outside","from","to","into","onto","under","behind","through","across");}
static bool xm_queryform(const ExQuery*q){return q->progressive||q->passive||q->gap==EX_AGENT||q->gap==EX_OBJECT||q->gap==EX_PLACE||q->gap==EX_PREP;}
bool reading_exp2_extract_modifier(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!q||out->n)return true;*polar=false;
    ExQuery plans[EX_MAX_QUERY];size_t n=ex_queries(k,q,plans,EX_MAX_QUERY);if(!n)return true;
    ExScan scan={body,body+strlen(body),false,false};ExText x;NrxPick p={0};
    while(!p.conflict&&!p.failed&&ex_next(&scan,&x)){
        NrxTokens t=nrx_tokenize(x.a,x.z);if(t.overflow||t.n<4||!ex_safe_coord(&t,0,t.n))continue;
        size_t v=0;
        if(NRX_IS(t.w[0].k,"while","when"))v=1;
        if(v>=t.n||(!lexical_verb_known(k,t.w[v].k,LX_ING)&&!lexical_verb_known(k,t.w[v].k,LX_PART)))continue;
        size_t comma=v+1;while(comma<t.n&&!nrx_gap(&t,comma,","))comma++;
        if(comma>=t.n-1)continue;
        size_t h=comma+1;while(h<t.n&&!nrx_finite(k,&t,h)&&!ex_join(t.w[h].k)&&!nrx_gap(&t,h,","))h++;
        NrxSpan actor={comma,h};if(h==t.n||!ex_noun(k,&t,actor)||ex_pronoun(t.w[comma].k)||!nrx_finite(k,&t,h))continue;
        bool past=lexical_verb_known(k,t.w[h].k,LX_PAST)||NRX_IS(t.w[h].k,"was","were","had");
        for(size_t r=0;r<n&&!p.conflict;r++){
            const ExQuery*a=plans+r;if(!xm_queryform(a)||a->perfect||*a->modal)continue;
            if(!a->progressive&&!a->passive)continue;
            if(!nrx_match(k,&t,v,a->passive?LX_PART:LX_ING,a->verb))continue;
            if(ex_span(a->agent)&&!ex_np_equal(&t,actor,&a->t,a->agent))continue;
            /* Query copula must agree with the matrix tense. */
            bool qpast=false;for(size_t z=1;z<a->t.n;z++)if(NRX_IS(a->t.w[z].k,"was","were"))qpast=true;
            if(qpast!=past)continue;
            size_t b=v+1;
            if(b<comma&&ex_particle(t.w[b].k)){if(!ex_eq(t.w[b].k,a->particle))continue;b++;}else if(*a->particle)continue;
            NrxSpan obj=ex_object(&t,b,comma);
            if(ex_span(a->object)&&!ex_np_equal(&t,obj,&a->t,a->object))continue;
            if(ex_span(a->tail)){
                bool found=false;for(size_t j=b;j<comma;j++)if(ex_eq(t.w[j].k,a->t.w[a->tail.a].k)&&ex_np_equal(&t,ex_preposition(&t,j,comma),&a->t,(NrxSpan){a->tail.a+1,a->tail.z}))found=true;
                if(!found)continue;
            }
            NrxSpan value={0};
            if(a->gap==EX_AGENT){if(!a->passive||!ex_span(a->agent))value=actor;else for(size_t j=b;j<comma;j++)if(nrx_eq(&t,j,"by"))value=ex_preposition(&t,j,comma);}
            else if(a->gap==EX_OBJECT)value=obj;
            else if(a->gap==EX_PREP){for(size_t j=b;j<comma;j++)if(ex_eq(t.w[j].k,a->prep))value=ex_preposition(&t,j,comma);}
            else if(a->gap==EX_PLACE){for(size_t j=b;j<comma;j++)if(xm_loc(t.w[j].k)){if(ex_span(value)){value=(NrxSpan){0};break;}value=ex_preposition(&t,j,comma);}}
            if(ex_type_match(k,&t,value,a,body,&x))ex_add_span(&p,&t,value,x,false);
        }
    }
    return nrx_finish(&p,out,"reading-expanded-modifier-v2");
}
