/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_repair.h"
#include "chat_next_relation_private.h"
/* 資料全体の索引が部分失敗したとき、独立した明示節を観測単位
 * として再構築。全関連区間について競合を確認する。 */
static bool esv_stop(const char*s){
    static const char*const w[]={"what","who","whom","whose","where","when","why","which","how","did","does","do","is","are","was","were","has","have","had","can","could","would","will","should","must","may","might","a","an","the","of","for","to","in","on","at","from","by","with","not","never","be","been","being","many","much","about","kind","type","or","and",NULL};
    return er_one(s,w);
}
static bool esv_match(const Knowledge*k,const NrxTokens*q,const NrxTokens*s){
    size_t anchors=0,hits=0;bool anchor=false;
    for(size_t j=0;j<q->n&&!anchor;j++)if(!esv_stop(q->w[j].k))
        for(size_t x=0;x<s->n;x++)if(!strcmp(q->w[j].k,s->w[x].k)){anchor=true;break;}
    if(!anchor)return false;
    for(size_t j=0;j<q->n;j++){
        if(esv_stop(q->w[j].k))continue;
        anchors++;bool hit=false;
        for(size_t x=0;x<s->n&&!hit;x++)
            if(!strcmp(q->w[j].k,s->w[x].k)||lexical_noun_equal(q->w[j].k,s->w[x].k))hit=true;
        if(!hit){
            LexVerbs a={0};
            if(lexical_verbs(k,q->w[j].k,&a)&&!a.limited)
                for(size_t x=0;x<s->n&&!hit;x++){
                    if(esv_stop(s->w[x].k))continue;
                    LexVerbs b={0};
                    if(lexical_verbs(k,s->w[x].k,&b)&&!b.limited)
                        for(size_t u=0;u<a.count&&!hit;u++)for(size_t v=0;v<b.count;v++)
                            if(!strcmp(a.candidates[u].lemma,b.candidates[v].lemma)){hit=true;break;}
                }
        }
        if(j>0&&q->w[j].name&&!hit)return false;
        if(hit)hits++;
    }
    return hits>=1&&(anchors<3?hits==anchors:hits+1>=anchors);
}
static bool esv_next(const char**cursor,const char**a,const char**z){
    const char*p=*cursor;
    while(*p){
        while(isspace((unsigned char)*p))p++;
        if(!*p)break;
        const char*start=p;bool quoted=false,single=false,had_quote=false;
        while(*p){
            if(*p=='"'||!strncmp(p,"“",3)||!strncmp(p,"”",3)){
                if(!single)quoted=!quoted;
                had_quote=true;p+=*p=='"'?1:3;continue;
            }
            if(!quoted&&(*p=='\''||!strncmp(p,"‘",3)||!strncmp(p,"’",3))){
                size_t w=*p=='\''?1:3;
                bool l=p>start&&isalnum((unsigned char)p[-1]),r=isalnum((unsigned char)p[w]);
                if(!(l&&r)&&(single||!l)){single=!single;had_quote=true;}
                p+=w;continue;
            }
            if(!quoted&&!single&&(*p=='?'||*p=='!'||*p=='\n'||*p=='.')){
                if(*p=='.'&&lang_nonterminal_period(start,p)){p++;continue;}
                break;
            }
            p++;
        }
        const char*end=p;bool safe=!had_quote&&!quoted&&!single&&*p!='?';
        if(*p)p++;
        *cursor=p;
        if(safe&&end>start&&end-start<=2048){*a=start;*z=end;return true;}
    }
    *cursor=p;return false;
}
static bool esv_reference_competes(const Knowledge*k,const NrxTokens*q,const NrxTokens*s){
    if(!s->n||!NRX_IS(s->w[0].k,"he","she","it","they","we"))return false;
    for(size_t j=1;j<q->n;j++){
        if(esv_stop(q->w[j].k))continue;
        LexVerbs a={0};
        if(!lexical_verbs(k,q->w[j].k,&a)||a.limited)continue;
        for(size_t x=1;x<s->n;x++){
            LexVerbs b={0};
            if(!lexical_verbs(k,s->w[x].k,&b)||b.limited)continue;
            for(size_t u=0;u<a.count;u++)for(size_t v=0;v<b.count;v++)
                if(!strcmp(a.candidates[u].lemma,b.candidates[v].lemma))return true;
        }
    }
    return false;
}
static bool esv_safe(const char*s){
    static const char*const risk[]={"if","unless","whether","allegedly","reportedly","supposedly","pretended","imagined",NULL};
    for(size_t j=0;risk[j];j++)if(chat_ascii_word_match(s,risk[j]))return false;
    return !strchr(s,'"')&&!strstr(s,"“")&&!strstr(s,"”")&&!strchr(s,'?');
}
static bool esv_one(const Knowledge*k,const char*part,const char*q,Evidence*e,bool*p,bool*conflict){
    DocGraph*g=NULL;DocAnswer a={0};bool ok=doc_graph_build(k,part,&g);
    if(ok&&!doc_graph_source_limited(g)){
        ok=doc_graph_query(k,g,q,e,&a);
        if(a.conflict||a.identity_blocked)*conflict=true;
        if(ok&&!a.conflict&&!a.blocked&&!e->n){
            if(er_polar_question(q)){ok=doc_graph_role_polar(k,g,q,e);a.polar=e->n>0;}
            else{
                ok=doc_graph_semantic_roles(k,g,q,e);
                if(ok&&!e->n)ok=doc_graph_auxiliary_roles(k,g,q,e);
                if(ok&&!e->n)ok=doc_graph_relative_question(k,g,q,e);
                if(ok&&!e->n)ok=doc_graph_anchor_query(k,g,q,e);
            }
        }
        if(a.blocked||a.conflict)evidence_free(e);
        *p=a.polar;
    }
    free(a.focus);doc_graph_free(g);return ok;
}
bool reading_exp_source_view(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    (void)i;if(!k||!body||!q||!out||!p||out->n||strlen(body)>65536||strlen(q)>512||!er_explicit(q)||er_scope(q))return true;
    NrxTokens qt=nrx_tokenize(q,q+strlen(q));if(qt.overflow||qt.n<3)return true;
    const char*cursor=body,*a,*z;ErPick r={0};bool ok=true;size_t regions=0,matched=0,nominal_regions=0;
    /* A definite description can select different individuals in separate
       regions. Never turn one local affirmative into a document-wide one. */
    bool definite=er_polar_question(q)&&qt.n>3&&NRX_IS(qt.w[1].k,"the","a","an");
    while(ok&&!r.conflict&&esv_next(&cursor,&a,&z)){
        if(++regions>1024){r.conflict=true;break;}
        NrxTokens st=nrx_tokenize(a,z);if(st.overflow)continue;
        if(esv_reference_competes(k,&qt,&st)){r.conflict=true;break;}
        if(definite){
            bool anchor=false;
            for(size_t j=0;j<st.n;j++)if(!strcmp(qt.w[2].k,st.w[j].k)){anchor=true;break;}
            if(anchor&&++nominal_regions>1){r.conflict=true;break;}
        }
        if(!esv_match(k,&qt,&st))continue;
        if(++matched>32){r.conflict=true;break;}
        char*part=chat_slice(a,(size_t)(z-a));if(!part){ok=false;break;}
        if(esv_safe(part)){
            Evidence e={0};bool polar=false,conflict=false;
            ok=esv_one(k,part,q,&e,&polar,&conflict);
            if(conflict)r.conflict=true;
            if(ok&&e.n&&polar==er_polar_question(q))er_offer(&r,body,&e,polar);
            evidence_free(&e);
        }
        free(part);
    }
    *p=false;return er_finish(&r,out,p,ok);
}
