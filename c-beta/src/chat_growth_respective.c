/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_growth_semantic_private.h"

/* Explicit respectively establishes a bijection of positions, not a
 * Cartesian product or ordering inferred from mere conjunction. A
 * proposition is obtained only after cardinality, role and predicate
 * boundaries have been observed. */
typedef enum { RES_NONE, RES_VALUE, RES_SUBJECT, RES_POLAR, RES_NEGATIVE_QUERY, RES_NEGATIVE_VALUE, RES_NEGATIVE_SUBJECT } ResAnswer;
typedef struct { RgList subject, value; RgPredicate predicate; } ResFrame;

static bool res_observe(const Knowledge*k,const NrxTokens*t,ResFrame*r){
    if(t->n<6||!nrx_eq(t,t->n-1,"respectively")||!rg_text_safe(t,true))return false;
    size_t end=t->n-1;size_t found=0;
    for(size_t j=3;j+2<end;j++){
        ResFrame x={0};size_t tail=0;
        if(!rg_list(k,t,0,j,false,&x.subject)||x.subject.n<2||!rg_unique(t,&x.subject))continue;
        if(!rg_pred_read(k,t,j,end,true,&x.predicate,&tail)||
           !rg_list(k,t,tail,end,false,&x.value)||x.subject.n!=x.value.n)continue;
        /* The list ending immediately before "respectively" is the sole
           distinguished complement. Reject alternative predicate cuts. */
        if(++found>1)return false;
        *r=x;
    }
    return found==1;
}
static bool res_lexical_surface(const Knowledge*k,const RgPredicate*p,bool plural,char**word){
    return lexical_realize(k,p->lemma,p->tense==1?LX_PAST:(plural?LX_BASE:LX_THIRD),word)&&*word;
}
static ResAnswer res_match(const Knowledge*k,const NrxTokens*t,NrxSpan a,NrxSpan v,const RgPredicate*p,const NrxTokens*q,bool*failed){
    char*actor=rg_copy(t,a),*value=rg_copy(t,v),*verb=NULL;ResAnswer result=RES_NONE;
    if(!actor||!value){*failed=true;goto end;}
    bool plural=rg_plural(t,a),person=rg_human_compatible(k,t,a),target_person=rg_human_compatible(k,t,v);
    bool time=rg_time_value(t,v,p->prep),place=!time&&NRX_IS(p->prep,"in","at","on","to","from","near","inside","outside","under","above","across","through","into","onto","over");
    const char*cop=p->tense==1?(plural?"were":"was"):(plural?"are":"is");
    const char*aux=p->tense==1?"did":(plural?"do":"does");
    const char*sep=*p->prep?" ":"";
    if(!strcmp(p->lemma,"be")||p->passive){
        const char*part=p->part,*ps=p->passive?" ":"";
        if(!p->neg&&(rg_qfmt(q,"what %s %s%s%s%s%s",cop,actor,ps,part,sep,p->prep)||
           (target_person&&(rg_qfmt(q,"who %s %s%s%s%s%s",cop,actor,ps,part,sep,p->prep)||
            rg_qfmt(q,"which person %s %s%s%s%s%s",cop,actor,ps,part,sep,p->prep)))||
           (place&&(rg_qfmt(q,"where %s %s%s%s",cop,actor,ps,part)||
            rg_qfmt(q,"%s which place %s %s%s%s",p->prep,cop,actor,ps,part)||
            rg_qfmt(q,"which place %s %s%s%s %s",cop,actor,ps,part,p->prep)))||
           (time&&rg_qfmt(q,"when %s %s%s%s",cop,actor,ps,part))||
           (*p->prep&&rg_qfmt(q,"%s what %s %s%s%s",p->prep,cop,actor,ps,part))||
           (place&&rg_qfmt(q,"%s where %s %s%s%s",p->prep,cop,actor,ps,part))||
           (target_person&&*p->prep&&rg_qfmt(q,"%s whom %s %s%s%s",p->prep,cop,actor,ps,part))||
           (time&&!strcmp(p->prep,"in")&&v.z-v.a==1&&ex_num(t->w[v.a].k)&&
            (rg_qfmt(q,"in which year %s %s%s%s",cop,actor,ps,part)||
             rg_qfmt(q,"in what year %s %s%s%s",cop,actor,ps,part)||
             rg_qfmt(q,"which year %s %s%s%s",cop,actor,ps,part)||
             rg_qfmt(q,"what year %s %s%s%s",cop,actor,ps,part)))))result=RES_VALUE;
        if(!p->neg&&(rg_qfmt(q,"what %s%s%s%s%s %s",cop,ps,part,sep,p->prep,value)||
           (person&&(rg_qfmt(q,"who %s%s%s%s%s %s",cop,ps,part,sep,p->prep,value)||
            rg_qfmt(q,"which person %s%s%s%s%s %s",cop,ps,part,sep,p->prep,value)))))result=RES_SUBJECT;
        if(rg_qfmt(q,"what %s %s not%s%s%s%s",cop,actor,ps,part,sep,p->prep)||
           (place&&(rg_qfmt(q,"where %s %s not%s%s",cop,actor,ps,part)||
            rg_qfmt(q,"%s which place %s %s not%s%s",p->prep,cop,actor,ps,part)||
            rg_qfmt(q,"which place %s %s not%s%s %s",cop,actor,ps,part,p->prep)))||
           (time&&rg_qfmt(q,"when %s %s not%s%s",cop,actor,ps,part))||
           (*p->prep&&rg_qfmt(q,"%s what %s %s not%s%s",p->prep,cop,actor,ps,part))||
           (place&&rg_qfmt(q,"%s where %s %s not%s%s",p->prep,cop,actor,ps,part))||
           (target_person&&*p->prep&&
            (rg_qfmt(q,"%s whom %s %s not%s%s",p->prep,cop,actor,ps,part)||
             rg_qfmt(q,"who %s %s not%s%s%s%s",cop,actor,ps,part,sep,p->prep)))||
           (time&&!strcmp(p->prep,"in")&&v.z-v.a==1&&ex_num(t->w[v.a].k)&&
            (rg_qfmt(q,"in which year %s %s not%s%s",cop,actor,ps,part)||
             rg_qfmt(q,"in what year %s %s not%s%s",cop,actor,ps,part)||
             rg_qfmt(q,"which year %s %s not%s%s",cop,actor,ps,part)||
             rg_qfmt(q,"what year %s %s not%s%s",cop,actor,ps,part))))result=RES_NEGATIVE_VALUE;
        if(rg_qfmt(q,"what %s not%s%s%s%s %s",cop,ps,part,sep,p->prep,value)||
           (person&&(rg_qfmt(q,"who %s not%s%s%s%s %s",cop,ps,part,sep,p->prep,value)||
            rg_qfmt(q,"which person %s not%s%s%s%s %s",cop,ps,part,sep,p->prep,value))))
            result=RES_NEGATIVE_SUBJECT;
        if(rg_qfmt(q,"%s %s%s%s%s%s %s",cop,actor,ps,part,sep,p->prep,value))result=RES_POLAR;
        if(rg_qfmt(q,"%s %s not%s%s%s%s %s",cop,actor,ps,part,sep,p->prep,value))result=RES_NEGATIVE_QUERY;
    }else{
        if(!p->neg&&(rg_qfmt(q,"what %s %s %s%s%s",aux,actor,p->lemma,sep,p->prep)||
           (target_person&&(rg_qfmt(q,"who %s %s %s%s%s",aux,actor,p->lemma,sep,p->prep)||
            rg_qfmt(q,"which person %s %s %s%s%s",aux,actor,p->lemma,sep,p->prep)))||
           (place&&(rg_qfmt(q,"where %s %s %s",aux,actor,p->lemma)||
            rg_qfmt(q,"%s which place %s %s %s",p->prep,aux,actor,p->lemma)||
            rg_qfmt(q,"which place %s %s %s %s",aux,actor,p->lemma,p->prep)))||
           (time&&rg_qfmt(q,"when %s %s %s",aux,actor,p->lemma))||
           (*p->prep&&rg_qfmt(q,"%s what %s %s %s",p->prep,aux,actor,p->lemma))||
           (place&&rg_qfmt(q,"%s where %s %s %s",p->prep,aux,actor,p->lemma))||
           (target_person&&*p->prep&&rg_qfmt(q,"%s whom %s %s %s",p->prep,aux,actor,p->lemma))||
           (time&&!strcmp(p->prep,"in")&&v.z-v.a==1&&ex_num(t->w[v.a].k)&&
            (rg_qfmt(q,"in which year %s %s %s",aux,actor,p->lemma)||
             rg_qfmt(q,"in what year %s %s %s",aux,actor,p->lemma)||
             rg_qfmt(q,"which year %s %s %s",aux,actor,p->lemma)||
             rg_qfmt(q,"what year %s %s %s",aux,actor,p->lemma)))))result=RES_VALUE;
        if(res_lexical_surface(k,p,plural,&verb)&&!p->neg&&
           (rg_qfmt(q,"what %s%s%s %s",verb,sep,p->prep,value)||
            (person&&(rg_qfmt(q,"who %s%s%s %s",verb,sep,p->prep,value)||
            rg_qfmt(q,"which person %s%s%s %s",verb,sep,p->prep,value)))))result=RES_SUBJECT;
        if(rg_qfmt(q,"what %s %s not %s%s%s",aux,actor,p->lemma,sep,p->prep)||
           (place&&(rg_qfmt(q,"where %s %s not %s",aux,actor,p->lemma)||
            rg_qfmt(q,"%s which place %s %s not %s",p->prep,aux,actor,p->lemma)||
            rg_qfmt(q,"which place %s %s not %s %s",aux,actor,p->lemma,p->prep)))||
           (time&&rg_qfmt(q,"when %s %s not %s",aux,actor,p->lemma))||
           (*p->prep&&rg_qfmt(q,"%s what %s %s not %s",p->prep,aux,actor,p->lemma))||
           (place&&rg_qfmt(q,"%s where %s %s not %s",p->prep,aux,actor,p->lemma))||
           (target_person&&*p->prep&&
            (rg_qfmt(q,"%s whom %s %s not %s",p->prep,aux,actor,p->lemma)||
             rg_qfmt(q,"who %s %s not %s%s%s",aux,actor,p->lemma,sep,p->prep)))||
           (time&&!strcmp(p->prep,"in")&&v.z-v.a==1&&ex_num(t->w[v.a].k)&&
            (rg_qfmt(q,"in which year %s %s not %s",aux,actor,p->lemma)||
             rg_qfmt(q,"in what year %s %s not %s",aux,actor,p->lemma)||
             rg_qfmt(q,"which year %s %s not %s",aux,actor,p->lemma)||
             rg_qfmt(q,"what year %s %s not %s",aux,actor,p->lemma))))result=RES_NEGATIVE_VALUE;
        if(rg_qfmt(q,"what %s not %s%s%s %s",aux,p->lemma,sep,p->prep,value)||
           (person&&(rg_qfmt(q,"who %s not %s%s%s %s",aux,p->lemma,sep,p->prep,value)||
            rg_qfmt(q,"which person %s not %s%s%s %s",aux,p->lemma,sep,p->prep,value))))
            result=RES_NEGATIVE_SUBJECT;
        if(rg_qfmt(q,"%s %s %s%s%s %s",aux,actor,p->lemma,sep,p->prep,value))result=RES_POLAR;
        if(rg_qfmt(q,"%s %s not %s%s%s %s",aux,actor,p->lemma,sep,p->prep,value))result=RES_NEGATIVE_QUERY;
    }
end:
    free(actor);free(value);free(verb);return result;
}
static bool res_cross(const Knowledge*k,const NrxTokens*t,const ResFrame*f,const NrxTokens*q,bool*failed){
    if(!NRX_IS(q->w[0].k,"did","do","does","is","are","was","were"))return false;
    for(size_t j=0;j<f->subject.n&&!*failed;j++)for(size_t h=0;h<f->value.n&&!*failed;h++)if(j!=h){
        ResAnswer r=res_match(k,t,f->subject.item[j],f->value.item[h],&f->predicate,q,failed);
        if(r==RES_POLAR||r==RES_NEGATIVE_QUERY)return true;
    }
    return false;
}
bool reading_growth_respective_scope(const Knowledge*k,const char*b,const char*q){
    if(!k||!b||!q||!rg_query_safe(q)||strlen(b)>65536||!chat_ascii_word_match(b,"respectively"))return false;
    NrxTokens ask=nrx_tokenize(q,q+strlen(q));if(ask.overflow||ask.n<2)return false;
    ExScan scan={b,b+strlen(b),false,false};ExText s;size_t count=0;bool failed=false;
    while(!failed&&ex_next(&scan,&s)){
        if(++count>1024)return false;
        if(!rg_proof(&scan,s))continue;
        NrxTokens t=nrx_tokenize(s.a,s.z);ResFrame f={0};
        if(!res_observe(k,&t,&f))continue;
        /* A negative paired assertion is also a scope boundary for a
           positive WH question; it cannot itself supply that answer. */
        RgPredicate positive=f.predicate;positive.neg=false;
        for(size_t j=0;j<f.subject.n&&!failed;j++)if(res_match(k,&t,f.subject.item[j],f.value.item[j],&positive,&ask,&failed)!=RES_NONE)return true;
        /* A known cross-coordinate is within this grammar, but pairing
           alone supplies no refutation. A separate direct clause may
           prove either polarity. Do not admit a Cartesian legacy answer. */
        if(res_cross(k,&t,&f,&ask,&failed))return true;
    }
    return false;
}
static void res_offer(const NrxTokens*t,NrxSpan a,NrxSpan v,const RgPredicate*p,ResAnswer r,ExText s,NrxPick*pick,bool*polar){
    if(r==RES_VALUE&&!p->neg)rg_role_value(t,v,s,pick);
    else if(r==RES_SUBJECT&&!p->neg)rg_role_value(t,a,s,pick);
    else if(r==RES_NEGATIVE_VALUE&&p->neg)rg_role_value(t,v,s,pick);
    else if(r==RES_NEGATIVE_SUBJECT&&p->neg)rg_role_value(t,a,s,pick);
    else if(r==RES_POLAR||r==RES_NEGATIVE_QUERY){
        bool truth=(r==RES_POLAR)!=p->neg;
        nrx_accept_value(pick,truth?"一致":"反証",s.a,s.z);*polar=true;
    }
}
/* Compare direct single-clause observations after a respective answer was
 * found, or after an explicit cross-pair polarity request. The independent
 * clause can disable or corroborate a paired-list result, or establish a
 * separately stated cross-pair proposition. Contradictory
 * assertions and direct alternate WH values remain unresolved. */
static void res_check_direct(const Knowledge*k,const char*b,const NrxTokens*q,NrxPick*pick,bool*polar){
    ExScan scan={b,b+strlen(b),false,false};ExText s;size_t count=0;
    while(!pick->conflict&&!pick->failed&&ex_next(&scan,&s)){
        if(++count>1024){pick->conflict=true;break;}
        if(!rg_proof(&scan,s))continue;
        NrxTokens t=nrx_tokenize(s.a,s.z);
        if(!rg_text_safe(&t,true)||t.n<3||nrx_eq(&t,t.n-1,"respectively"))continue;
        for(size_t j=1;j+1<t.n&&!pick->conflict&&!pick->failed;j++){
            NrxSpan a={0,j};size_t tail=0;RgPredicate p={0};
            if(!rg_np(k,&t,a)||!rg_pred_read(k,&t,j,t.n,rg_plural(&t,a),&p,&tail)||tail>=t.n||!rg_np(k,&t,(NrxSpan){tail,t.n}))continue;
            NrxSpan v={tail,t.n};
            RgPredicate positive=p;positive.neg=false;
            ResAnswer r=res_match(k,&t,a,v,&positive,q,&pick->failed);
            if((p.neg&&(r==RES_VALUE||r==RES_SUBJECT))||
               (!p.neg&&(r==RES_NEGATIVE_VALUE||r==RES_NEGATIVE_SUBJECT))){
                char*denied=rg_copy(&t,(r==RES_SUBJECT||r==RES_NEGATIVE_SUBJECT)?a:v);
                if(!denied)pick->failed=true;
                else if(chat_equal(denied,pick->value))pick->conflict=true;
                free(denied);
            }else res_offer(&t,a,v,&p,r,s,pick,polar);
        }
    }
}
/* Opposite polarity may precede or follow the selected paired assertion.
 * Reconcile against the actual chosen WH value, not an unrelated role. */
static void res_check_opposite_pairs(const Knowledge*k,const char*b,const NrxTokens*q,NrxPick*pick){
    ExScan scan={b,b+strlen(b),false,false};ExText s;size_t count=0;
    while(!pick->conflict&&!pick->failed&&ex_next(&scan,&s)){
        if(++count>1024){pick->conflict=true;break;}
        if(!rg_proof(&scan,s))continue;
        NrxTokens t=nrx_tokenize(s.a,s.z);ResFrame f={0};
        if(!res_observe(k,&t,&f))continue;
        RgPredicate positive=f.predicate;positive.neg=false;
        for(size_t j=0;j<f.subject.n&&!pick->conflict&&!pick->failed;j++){
            ResAnswer r=res_match(k,&t,f.subject.item[j],f.value.item[j],&positive,q,&pick->failed);
            if(!((f.predicate.neg&&(r==RES_VALUE||r==RES_SUBJECT))||
                 (!f.predicate.neg&&(r==RES_NEGATIVE_VALUE||r==RES_NEGATIVE_SUBJECT))))continue;
            char*denied=rg_copy(&t,(r==RES_SUBJECT||r==RES_NEGATIVE_SUBJECT)?f.subject.item[j]:f.value.item[j]);
            if(!denied)pick->failed=true;
            else if(chat_equal(denied,pick->value))pick->conflict=true;
            free(denied);
        }
    }
}
bool reading_growth_respective(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;
    if(!k||!b||!q||!out||!polar||out->n||!rg_query_safe(q)||strlen(b)>65536)return true;
    *polar=false;NrxTokens ask=nrx_tokenize(q,q+strlen(q));
    if(ask.overflow||ask.n<2)return true;
    ExScan scan={b,b+strlen(b),false,false};ExText s;NrxPick pick={0};bool vote=false,cross=false;size_t count=0;
    while(!pick.conflict&&!pick.failed&&ex_next(&scan,&s)){
        if(++count>1024){pick.conflict=true;break;}
        if(!rg_proof(&scan,s))continue;
        NrxTokens t=nrx_tokenize(s.a,s.z);ResFrame f={0};
        if(!res_observe(k,&t,&f))continue;
        if(!cross)cross=res_cross(k,&t,&f,&ask,&pick.failed);
        for(size_t j=0;j<f.subject.n&&!pick.conflict&&!pick.failed;j++){
            ResAnswer r=res_match(k,&t,f.subject.item[j],f.value.item[j],&f.predicate,&ask,&pick.failed);
            res_offer(&t,f.subject.item[j],f.value.item[j],&f.predicate,r,s,&pick,&vote);
        }
    }
    if((pick.value||cross)&&!pick.conflict&&!pick.failed)res_check_direct(k,b,&ask,&pick,&vote);
    if(pick.value&&!vote&&!pick.conflict&&!pick.failed)res_check_opposite_pairs(k,b,&ask,&pick);
    bool ok=nrx_finish(&pick,out,"reading-growth-respective-v1");
    if(ok&&out->n)*polar=vote;
    return ok;
}
