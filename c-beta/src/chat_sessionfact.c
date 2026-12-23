/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
static bool at(const char *s,const char *p){while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;}
static bool same(const char *a,const char *b){return a&&b&&chat_equal(a,b);}
static bool has(const Knowledge *k,const char *s,const char *r){
    for(size_t i=0;i<k->count;i++){
        const Fact *f=&k->facts[i];if(!same(f->subject,s))continue;
        if(same(f->relation,r))return true;
        size_t n=strlen(r);if(at(f->relation,r)&&same(f->relation+n,"・英語表現"))return true;
    }return false;
}
static const char *scope(const char *s,bool en,bool *scoped){
    const char *const ja[]={"会話では、","会話では","会話で、","会話で","さっきの話では、","さっきの話では","さっき言った","先ほど言った","先ほどの話では、","先ほどの話では"};
    const char *const english[]={"in our conversation, ","in our discussion, ","from our conversation, ","from what i said, ","according to what i said, ","what did i say about "};
    const char *const *v=en?english:ja;size_t n=en?sizeof(english)/sizeof(*english):sizeof(ja)/sizeof(*ja);
    for(size_t i=0;i<n;i++)if(at(s,v[i])){*scoped=true;return s+strlen(v[i]);}
    *scoped=false;return s;
}
static bool positive(const MeaningGraph *g,const MeaningRecord *r){
    if(r->negative||r->withdrawn||r->relation!=ME_ASSERT)return false;
    /* Opposite active statements with identical coordinates must not leave
       the earlier affirmative available as an uncontested recollection. */
    for(size_t i=0;i<g->count;i++){
        const MeaningRecord *x=&g->records[i];
        if(!x->withdrawn&&x->negative&&x->relation==ME_ASSERT&&x->english==r->english&&same(x->left,r->left))return false;
    }return true;
}
/* A subject introduced only by the speaker's session is not automatically
 * sent to an external search when a different attribute is missing. */
bool sessionfact_private(const Knowledge *k,const MeaningGraph *g,const char *text,bool whole_subject){
    if(!text)return false;
    for(size_t i=0;i<g->count;i++){
        const MeaningRecord *r=&g->records[i];if(r->withdrawn||r->relation!=ME_ASSERT)continue;
        Knowledge temp={0};(void)passage_fact(k,&temp,r->literal?r->literal:r->source);
        bool result=false;
        for(size_t j=0;j<temp.count;j++){
            const char *name=temp.facts[j].subject;bool public_subject=false;
            for(size_t z=0;z<k->count;z++)if(!k->facts[z].user&&same(name,k->facts[z].subject)){public_subject=true;break;}
            if(!public_subject&&(whole_subject?same(name,text):chat_ascii_word_match(text,name)))result=true;
        }
        kb_close(&temp);if(result)return true;
    }
    return false;
}
static bool session_corpus(const Knowledge *k,const MeaningGraph *g,bool en,Knowledge *f){
    bool ok=true;
    for(size_t i=0;i<g->count&&ok;i++){
        const MeaningRecord *r=&g->records[i];if(r->english!=en||!positive(g,r))continue;
        size_t before=f->count;
        if(passage_fact(k,f,r->literal?r->literal:r->source)){
            for(size_t j=before;j<f->count&&ok;j++){
                Fact *x=&f->facts[j];x->user=true;
                ok=chat_text(&x->origin,r->source)&&chat_text(&x->document,r->source);
            }
        }
    }
    return ok;
}
bool sessionfact_collect(const Knowledge *k,const MeaningGraph *g,const char *subject,const char *relation,bool english,Evidence *e){
    Knowledge corpus={0};bool ok=session_corpus(k,g,english,&corpus);
    if(ok)ok=kb_collect(&corpus,subject,relation,e);
    kb_close(&corpus);return ok;
}
bool sessionfact_axes(const Knowledge *k,const MeaningGraph *g,const char *subject,bool english,char **axes,size_t cap,size_t *count,bool *overflow){
    *count=0;*overflow=false;Knowledge corpus={0};bool ok=session_corpus(k,g,english,&corpus);
    for(size_t i=0;i<corpus.count&&ok;i++){
        const Fact *f=&corpus.facts[i];if(!same(subject,f->subject))continue;
        bool seen=false;for(size_t j=0;j<*count;j++)if(same(axes[j],f->relation))seen=true;
        if(seen)continue;
        if(*count==cap){*overflow=true;break;}
        axes[*count]=chat_dup(f->relation);if(!axes[*count])ok=false;else (*count)++;
    }
    kb_close(&corpus);return ok;
}
bool sessionfact_plan(const Knowledge *k,const MeaningGraph *g,const SemFocus *focus,const char *input,PassageTask *corpus,SemPlan *plan){
    *corpus=(PassageTask){0};*plan=(SemPlan){0};
    if(strpbrk(input,"\r\n:\"")||chat_contains(input,"「")||chat_contains(input,"『"))return true;
    bool en=chat_is_english(input),scoped=false;const char *q=scope(input,en,&scoped);
    if(!g->count&&!scoped)return true;
    if(!scoped&&!chat_contains(input,"?")&&!chat_contains(input,"？")&&!chat_contains(input,"教えて"))return true;
    Knowledge *f=&corpus->facts;bool ok=session_corpus(k,g,en,f);
    if(!ok){passage_free(corpus);return false;}
    if(!f->count&&!scoped){passage_free(corpus);return true;}
    /* Borrow only the lexical dictionary while parsing. It is never owned
       by this temporary corpus nor mixed with the resident fact store. */
    f->aliases=k->aliases;f->alias_count=k->alias_count;f->alias_capacity=k->alias_capacity;
    ok=sem_parse(f,q,focus,plan);
    f->aliases=NULL;f->alias_count=f->alias_capacity=0;
    if(!ok){sem_plan_free(plan);passage_free(corpus);return false;}
    bool match=plan->handled&&plan->count&&!plan->ambiguous;
    size_t supported=0;
    for(size_t i=0;i<plan->count&&match;i++){
        SemFrame *x=&plan->frames[i];
        if(x->op==SEM_REVERSE||(!scoped&&has(k,x->subject,x->relation))){match=false;break;}
        if(has(f,x->subject,x->relation))supported++;
        else if(!scoped){
            /* Retain established independent properties even when another
               property of the same session subject lacks evidence. */
            bool subject=false;
            for(size_t j=0;j<f->count;j++)subject|=same(f->facts[j].subject,x->subject);
            if(!subject)match=false;
        }
    }
    if(!scoped&&(!match||!supported)){sem_plan_free(plan);passage_free(corpus);return true;}
    if(scoped&&!plan->count){sem_plan_free(plan);passage_free(corpus);return true;} /* discourse-level query, not a property request */
    if(scoped&&!match){sem_plan_free(plan);plan->handled=true;plan->ambiguous=true;plan->english=en;}
    corpus->handled=true;corpus->session=true;corpus->parsed=f->count;return true;
}
