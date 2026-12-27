/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp2_extract_private.h"

/* Preserve a coordinate clause's omitted subject and tense/aspect auxiliary.
 * A newly stated subject, adversative, or subordinate clause closes scope. */
static bool xl_coord(const NrxTokens*t,size_t j){return NRX_IS(t->w[j].k,"and","then")||nrx_gap(t,j,",");}
static bool xl_hard(const char*s){return NRX_IS(s,"but","yet","because","although","while","when","whereas","who","which","that","if","unless","or","nor");}
static bool xl_aux_tense(const ExQuery*q,const NrxTokens*t,size_t j){
    const char*given=t->w[j].k;
    for(size_t z=1;z<q->t.n;z++){
        const char*asked=q->t.w[z].k;
        if(nrx_cop(asked)&&nrx_cop(given))return NRX_IS(asked,"was","were")==NRX_IS(given,"was","were");
        if(ex_have(asked)&&ex_have(given))return ex_eq(asked,"had")==ex_eq(given,"had");
        if(ex_modal(asked)&&ex_modal(given))return ex_eq(asked,given);
    }
    return false;
}
static bool xl_aux(const ExQuery*q,const NrxTokens*t,size_t j){
    const char*s=t->w[j].k;
    return ((q->progressive||q->passive)?nrx_cop(s):q->perfect?ex_have(s):*q->modal?ex_eq(s,q->modal):false)&&xl_aux_tense(q,t,j);
}
static void xl_value(const Knowledge*k,const char*body,const NrxTokens*t,ExText x,const ExQuery*q,NrxSpan actor,size_t v,size_t z,NrxPick*p){
    if(ex_span(q->agent)&&!ex_np_equal(t,actor,&q->t,q->agent))return;
    size_t a=v+1;
    if(a<z&&ex_particle(t->w[a].k)){if(!ex_eq(t->w[a].k,q->particle))return;a++;}else if(*q->particle)return;
    NrxSpan obj=ex_object(t,a,z);
    if(ex_span(q->object)&&!ex_np_equal(t,obj,&q->t,q->object))return;
    if(ex_span(q->tail)){
        bool found=false;for(size_t j=a;j<z;j++)if(ex_eq(t->w[j].k,q->t.w[q->tail.a].k)&&ex_np_equal(t,ex_preposition(t,j,z),&q->t,(NrxSpan){q->tail.a+1,q->tail.z}))found=true;
        if(!found)return;
    }
    NrxSpan value={0};
    if(q->gap==EX_AGENT){if(!q->passive)value=actor;else if(ex_span(q->agent)){for(size_t j=a;j<z;j++)if(nrx_eq(t,j,"by"))value=ex_preposition(t,j,z);}else value=actor;}
    else if(q->gap==EX_OBJECT)value=obj;
    else if(q->gap==EX_PREP){for(size_t j=a;j<z;j++)if(ex_eq(t->w[j].k,q->prep))value=ex_preposition(t,j,z);}
    else if(q->gap==EX_PLACE||q->gap==EX_TIME){for(size_t j=a;j<z;j++)if(nrx_prep(t->w[j].k)){
        NrxSpan w=ex_preposition(t,j,z);if(!ex_span(w)||ex_time(t,w)!=(q->gap==EX_TIME))continue;
        if(q->gap==EX_PLACE&&!NRX_IS(t->w[j].k,"in","on","at","near","inside","outside","from","to","into","onto","under","behind","through","across"))continue;
        if(ex_span(value))return;
        value=w;
    }}
    if(ex_type_match(k,t,value,q,body,&x))ex_add_span(p,t,value,x,false);
}
bool reading_exp2_extract_parallel(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!q||out->n)return true;*polar=false;
    ExQuery plans[EX_MAX_QUERY];size_t n=ex_queries(k,q,plans,EX_MAX_QUERY);if(!n)return true;
    ExScan scan={body,body+strlen(body),false,false};ExText x;NrxPick p={0};
    while(!p.conflict&&!p.failed&&ex_next(&scan,&x)){
        NrxTokens t=nrx_tokenize(x.a,x.z);if(t.overflow||t.n<5||!ex_safe_coord(&t,0,t.n))continue;
        for(size_t r=0;r<n&&!p.conflict;r++){
            const ExQuery*a=plans+r;unsigned forms=a->progressive?LX_ING:a->passive?LX_PART:a->forms;size_t e=1,v=0;bool auxiliary=a->progressive||a->passive||a->perfect||*a->modal;
            for(;e<t.n;e++){
                if(ex_join(t.w[e].k)||nrx_gap(&t,e,",:"))break;
                size_t j=e;
                if(auxiliary){if(!xl_aux(a,&t,j))continue;j++;}
                while(j<t.n&&ex_adverb(t.w[j].k))j++;
                if(j<t.n&&lexical_verb_known(k,t.w[j].k,forms)&&ex_noun(k,&t,(NrxSpan){0,e})&&!ex_pronoun(t.w[0].k)){v=j;break;}
            }
            if(!v||ex_unasserted(t.w[v].k))continue;
            for(size_t j=0;j<v;j++)if(ex_unasserted(t.w[j].k)){v=0;break;}
            if(!v)continue;
            NrxSpan actor={0,e};
            for(size_t j=v+1;j<t.n&&!p.conflict;j++){
                if(xl_hard(t.w[j].k))break;
                if(!xl_coord(&t,j))continue;
                size_t b=j;
                while(b<t.n&&(NRX_IS(t.w[b].k,"and","then")||ex_adverb(t.w[b].k)))b++;
                if(b>=t.n)break;
                if(xl_aux(a,&t,b))b++;
                while(b<t.n&&ex_adverb(t.w[b].k))b++;
                if(b>=t.n)break;
                if(t.w[b].name||ex_pronoun(t.w[b].k)||nrx_aux(t.w[b].k)||ex_modal(t.w[b].k))break;
                if(!lexical_verb_known(k,t.w[b].k,forms)){
                    /* Coordinated nominal objects do not reset the subject,
                       but a new finite clause with an overt nominal does. */
                    bool new_actor=false;
                    for(size_t u=b+1;u<t.n&&!xl_coord(&t,u)&&!xl_hard(t.w[u].k);u++)
                        if(nrx_finite(k,&t,u)&&ex_noun(k,&t,(NrxSpan){b,u})){new_actor=true;break;}
                    if(new_actor)break;
                    continue;
                }
                size_t z=b+1;while(z<t.n&&!xl_coord(&t,z)&&!xl_hard(t.w[z].k))z++;
                if(nrx_match(k,&t,b,forms,a->verb)&&!ex_unasserted(t.w[b].k))xl_value(k,body,&t,x,a,actor,b,z,&p);
                j=b;
            }
        }
    }
    return nrx_finish(&p,out,"reading-expanded-parallel-v2");
}
