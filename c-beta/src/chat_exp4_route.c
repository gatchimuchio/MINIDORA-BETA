/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_repair.h"
/* A new independent source-proof lane. An incomplete parse is not a
 * contradiction. The existing HDS still makes the only adoption decision. */
#define P(x) bool reading_exp4_##x(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*)
P(polar_alignment);P(polar_existence);P(polar_projection);P(polar_contrast);P(polar_privation);
P(wh_frames);P(wh_nominal);P(wh_complement);P(wh_event);P(wh_alias);
P(ctx_referent);P(ctx_parallel);P(ctx_action);P(ctx_quote);P(ctx_sequence);P(ctx_confirm);
P(source_coordination);P(source_subordinate);P(source_apposition);P(source_participle);
#undef P
typedef bool (*X4Provider)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static const X4Provider polars[]={reading_exp4_polar_alignment,reading_exp4_polar_existence,reading_exp4_polar_projection,reading_exp4_polar_contrast,reading_exp4_polar_privation};
static const X4Provider wh[]={reading_exp4_wh_frames,reading_exp4_wh_nominal,reading_exp4_wh_complement,reading_exp4_wh_event,reading_exp4_wh_alias};
static const X4Provider context[]={reading_exp4_ctx_referent,reading_exp4_ctx_parallel,reading_exp4_ctx_action,reading_exp4_ctx_quote,reading_exp4_ctx_sequence,reading_exp4_ctx_confirm};
static const X4Provider sources[]={reading_exp4_source_coordination,reading_exp4_source_subordinate,reading_exp4_source_apposition,reading_exp4_source_participle};
static bool collect(const X4Provider*f,size_t n,const Knowledge*k,const char*b,const ReadIndex*i,const char*q,ErPick*pick){
    bool ok=true;
    for(size_t j=0;j<n&&ok&&!pick->conflict;j++){
        Evidence e={0};bool p=false;ok=f[j](k,b,i,q,&e,&p);
        if(ok)er_offer(pick,b,&e,p);
        evidence_free(&e);
    }
    return ok;
}
/* Exported nonrecursive direct group for newly reconstructed clauses. */
bool reading_exp4_direct(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p,bool*conflict){
    if(conflict)*conflict=false;
    if(!k||!b||!q||!out||!p||out->n||strlen(b)>65536||strlen(q)>1024||!er_head(q))return true;
    ErPick pick={0};bool ok=er_polar_question(q)?
        collect(polars,sizeof polars/sizeof*polars,k,b,i,q,&pick):
        collect(wh,sizeof wh/sizeof*wh,k,b,i,q,&pick);
    if(conflict)*conflict=pick.conflict;
    *p=false;return er_finish(&pick,out,p,ok);
}
static char*normalized(const char*q){
    const char*s=er_skip(q);bool change=false;
    static const char*const lead[]={"and ","also ","according to the story,","according to the passage,","according to the article,","according to the text,","in the passage,","in the story,","in the article,","based on the text,","based on the passage,",NULL};
    for(size_t j=0;lead[j];j++)if(er_prefix(s,lead[j])){s=er_skip(s+strlen(lead[j]));change=true;break;}
    if(!er_head(s))return NULL;
    size_t n=strlen(s);while(n&&isspace((unsigned char)s[n-1]))n--;
    if(n&&s[n-1]=='?'){if(!change)return NULL;n--;}
    else if(n&&(s[n-1]=='.'||s[n-1]=='!'))n--;
    if(!n)return NULL;
    ChatBuf buf={0};cb_addn(&buf,s,n);cb_add(&buf,"?");return cb_take(&buf);
}
size_t reading_request_projections(const Knowledge*,const char*,char**,size_t);
bool reading_next_discourse_scope(const char*);
bool reading_exp4_route(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p,bool context_only){
    if(!k||!b||!i||!q||!out||!p||out->n||i->hard_limited||strlen(b)>65536||strlen(q)>1024||
        reading_next_discourse_scope(q))return true;
    ErPick pick={0};bool ok=true;
    /* Context operators bind the coordinate independently to the source.
     * They can recover an unbound cursor without asserting the prior
     * question or its unestablished answer. */
    if(i->recent_question)
        ok=collect(context,sizeof context/sizeof*context,k,b,i,q,&pick);
    char*norm=normalized(q);const char*main=norm?norm:q;
    if(ok&&!pick.conflict&&!pick.pick.n&&!context_only&&er_head(main)){
        Evidence e={0};bool p0=false,conf=false;ok=reading_exp4_direct(k,b,i,main,&e,&p0,&conf);
        if(conf)pick.conflict=true;
        if(ok)er_offer(&pick,b,&e,p0);
        evidence_free(&e);
        if(ok&&!pick.conflict&&!pick.pick.n&&er_explicit(main)){
            /* Existing question views preserve interrogative roles. Reuse
             * them with the new providers, rather than only older ones. */
            char*alts[8]={0};size_t n=reading_query_projections(k,main,alts,8);
            for(size_t j=0;j<n;j++){
                if(ok&&!pick.conflict&&er_explicit(alts[j])&&er_polar_question(alts[j])==er_polar_question(main)&&!reading_next_discourse_scope(alts[j])){
                    Evidence v={0};bool vp=false,vc=false;
                    ok=reading_exp4_direct(k,b,i,alts[j],&v,&vp,&vc);
                    if(vc)pick.conflict=true;
                    if(ok)er_offer(&pick,b,&v,vp);
                    evidence_free(&v);
                }
                free(alts[j]);
            }
        }
        if(ok&&!pick.conflict&&!pick.pick.n&&er_explicit(main)&&!er_scope(main)&&
           (strchr(b,',')||strchr(b,';')||chat_ascii_word_match(b,"and")||chat_ascii_word_match(b,"but")||chat_ascii_word_match(b,"because")||chat_ascii_word_match(b,"while")||chat_ascii_word_match(b,"after")||chat_ascii_word_match(b,"before")))
            ok=collect(sources,sizeof sources/sizeof*sources,k,b,i,main,&pick);
    }
    free(norm);*p=false;return er_finish(&pick,out,p,ok);
}
