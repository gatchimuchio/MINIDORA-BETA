/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_EXP_CONTEXT_PRIVATE_H
#define MD_EXP_CONTEXT_PRIVATE_H
#include "chat_next_discourse.h"

/* 読解状態の不完全性と原文の完全性を分離する。文脈は質問座標を
 * 束縛するだけで、未採用の質問命題を事実として追加しない。 */
#define EC_LIMIT 72u
#define EC_PROOF_LIMIT 8192u
typedef struct {
    const char *question,*answer,*proof;
    bool accepted,ambiguous;
} ECPrior;
typedef enum { EC_HUMAN,EC_INANIMATE,EC_UNKNOWN,EC_PLURAL } ECType;
typedef struct { NDSpan text,proof; ECType type; bool valid; } ECEntity;
bool reading_registry_raw(const Knowledge*,const char*,const char*,Evidence*,bool*);
bool reading_raw_proof_valid(const char*,const Evidence*);
static inline bool ec_unaccepted_ambiguity(const Knowledge*,const char*,const ReadIndex*,const char*);
static inline bool ec_valid(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,const Evidence*e,const bool*p){
    return k&&b&&i&&q&&e&&p&&!e->n&&i->recent_question&&*i->recent_question&&!i->hard_limited&&
       strlen(i->recent_question)<=1024&&strlen(q)<=1024&&strlen(b)<=65536&&!ec_unaccepted_ambiguity(k,b,i,q);
}
static inline bool ec_det(const char*s){return ND_IS(s,"a","an","the","some","each","every","both","any");}
static inline bool ec_aux(const char*s){return ND_IS(s,"am","is","are","was","were","be","been","being","do","does","did","has","have","had","will","would","can","could","may","might","must","should","shall");}
static inline bool ec_do(const char*s){return ND_IS(s,"do","does","did");}
static inline bool ec_wh(const char*s){return ND_IS(s,"who","whom","whose","what","which","where","when","why","how");}
static inline bool ec_adjunct(const char*s){return ND_IS(s,"where","when","why","how");}
static inline bool ec_be(const char*s){return ND_IS(s,"am","is","are","was","were","be","been","being");}
static inline bool ec_prep(const char*s){return ND_IS(s,"in","on","at","by","from","to","of","for","with","about","over","under","into","through","before","after","during","as","without","within","around","near","beside","between","against","across","since","until");}
static inline bool ec_join(const char*s){return ND_IS(s,"and","or","but","because","if","unless","while","when","where","who","which","that","although","whether","then");}
static inline bool ec_adverb(const char*s){return ND_IS(s,"not","never","also","already","still","just","later","yet","only","really","very","recently","soon","now","always","usually","often","sometimes","again");}
static inline unsigned ec_ref(const char*s){
    if(ND_IS(s,"he","him","his","himself"))return 1;
    if(ND_IS(s,"she","her","hers","herself"))return 2;
    if(ND_IS(s,"it","its","itself"))return 3;
    if(ND_IS(s,"they","them","their","theirs","themselves"))return 4;
    if(ND_IS(s,"there","then","here"))return 5;
    if(ND_IS(s,"this","that","those","these"))return 6;
    if(ND_IS(s,"i","me","my","mine","we","our","us","you","your","yours"))return 7;
    return 0;
}
static inline bool ec_exact(NDSpan a,NDSpan b){
    NDWord x[EC_LIMIT],y[EC_LIMIT];size_t n=nd_words(a,x,EC_LIMIT),m=nd_words(b,y,EC_LIMIT);
    size_t j=0,l=0;
    while(j<n&&ec_det(x[j].key))j++;
    while(l<m&&ec_det(y[l].key))l++;
    return nd_words_equal(x+j,n-j,y+l,m-l);
}
static inline NDSpan ec_words_span(const NDWord*w,size_t a,size_t z){return (NDSpan){w[a].s.a,w[z-1].s.z};}
static inline bool ec_same_value(const char*a,const char*b){return a&&b&&ec_exact(nd_text(a),nd_text(b));}
static inline ECPrior ec_prior(const ReadIndex*i,const char*body){
    ECPrior x={.question=i->recent_question};
    /* An archive's incompleteness cannot invalidate a literal prior
       question, but does prevent an accepted-answer assertion. */
    if(!i->accepted.complete)return x;
    for(size_t j=0;j<i->accepted.n;j++){
        const ResultItem*r=i->accepted.items+j;
        if(r->kind!=RESULT_SOURCE_ANSWER||!r->supplied||!r->subject||
           !chat_equal(r->subject,x.question))continue;
        if(!r->value||!*r->value||strlen(r->value)>320||!r->document||strlen(r->document)>EC_PROOF_LIMIT||
           !nd_proof_in(body,r->document)){
            x.ambiguous=true;continue;
        }
        if(x.answer&&!ec_same_value(x.answer,r->value)){x.ambiguous=true;continue;}
        x.answer=r->value;x.proof=r->document;
    }
    if(x.answer&&i->recent_answer&&*i->recent_answer&&!ec_same_value(x.answer,i->recent_answer))x.ambiguous=true;
    x.accepted=x.answer&&x.proof&&!x.ambiguous;
    return x;
}
static inline bool ec_literal(NDSpan raw,NDSpan phrase){
    NDWord x[ND_WORD_LIMIT],y[EC_LIMIT];size_t n=nd_words(raw,x,ND_WORD_LIMIT),m=nd_words(phrase,y,EC_LIMIT);
    if(!n||!m)return false;
    size_t j=0;
    while(j<m&&ec_det(y[j].key))j++;
    if(j==m)return false;
    return nd_contiguous(x,n,y+j,m-j);
}
static inline NDSpan ec_find_source(const char*b,NDSpan a){
    NDSpan s={0};const char*p=b,*z=b+strlen(b);
    while(nd_next_sentence(&p,z,&s))if(ec_literal(s,a))return s;
    return (NDSpan){0};
}
static inline bool ec_verb(const Knowledge*k,const NDWord*w,unsigned forms,LexVerb*selected){
    if(ec_ref(w->key)||ec_wh(w->key)||ec_det(w->key)||ec_prep(w->key)||ec_join(w->key)||ec_adverb(w->key))return false;
    LexVerbs verbs={0};LexVerb found={0};
    if(!lexical_verbs(k,w->key,&verbs)||verbs.limited||!lexical_select(&verbs,forms,NULL,&found)||!found.known)return false;
    if(selected)*selected=found;
    return true;
}
static inline bool ec_np(const Knowledge*k,const NDWord*w,size_t a,size_t z){
    if(a>=z||z-a>12||ec_det(w[z-1].key)||ec_ref(w[a].key))return false;
    for(size_t j=a;j<z;j++){
        const char*s=w[j].key;
        if(ec_ref(s)||ec_wh(s)||ec_aux(s)||ec_adverb(s)||ec_join(s)||
           (ec_prep(s)&&strcmp(s,"of"))||(ec_det(s)&&j>a&&!ND_IS(w[j-1].key,"of")))return false;
        if(j>a){
            for(const char*p=w[j-1].s.z;p<w[j].s.a;p++)if(!isspace((unsigned char)*p))return false;
        }
        if(j>a&&!ec_det(w[j-1].key)&&ec_verb(k,w+j,LX_PAST|LX_THIRD|LX_ING,NULL)&&
           !isupper((unsigned char)*w[j].s.a)){
            LexSenses senses={0};
            if(!k->lexicon||!lexicon_nominal_senses(k->lexicon,s,LEX_EN,&senses)||!senses.n||senses.limited)return false;
        }
    }
    return true;
}
static inline ECType ec_type(const Knowledge*k,NDSpan a,bool person){
    NDWord w[EC_LIMIT];size_t n=nd_words(a,w,EC_LIMIT);
    if(!n)return EC_UNKNOWN;
    if(lexical_nominal_plural(w[n-1].key)&&!isupper((unsigned char)*w[0].s.a))return EC_PLURAL;
    if(person)return EC_HUMAN;
    if(k->lexicon){
        LexClassResult r=LEX_UNOBSERVED;
        if(lexicon_classify(k->lexicon,w[n-1].key,"person",&r,NULL)&&r==LEX_CONFIRMED)return EC_HUMAN;
        r=LEX_UNOBSERVED;
        if(lexicon_classify(k->lexicon,w[n-1].key,"artifact",&r,NULL)&&r==LEX_CONFIRMED)return EC_INANIMATE;
    }
    /* Names are not gender or person classifiers. */
    return EC_UNKNOWN;
}
static inline ECEntity ec_entity(const Knowledge*k,const char*b,NDSpan a,bool person){
    NDWord w[EC_LIMIT];size_t n=nd_words(a,w,EC_LIMIT);ECEntity e={0};
    if(!n||!ec_np(k,w,0,n)||isdigit((unsigned char)*w[0].s.a))return e;
    NDSpan p=ec_find_source(b,a);
    if(!p.a)return e;
    e=(ECEntity){a,p,ec_type(k,a,person),true};return e;
}
static inline size_t ec_qaux(const NDWord*w,size_t n){
    for(size_t j=0;j<n&&j<7;j++)if(ec_aux(w[j].key))return j;
    return n;
}
/* Parse the explicitly written subject in an inverted question. An
   unaccepted previous query may identify a source-literal NP, never truth. */
static inline ECEntity ec_question_actor(const Knowledge*k,const char*b,const char*q){
    NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT);
    size_t v=ec_qaux(w,n),a=v+1;
    if(v>=n||a>=n||ec_ref(w[a].key))return (ECEntity){0};
    ECEntity best={0};size_t best_z=0;
    for(size_t z=a+1;z<=n&&z-a<=12;z++){
        if(!ec_np(k,w,a,z)){if(z==a+1&&ec_det(w[a].key))continue;break;}
        if(ec_do(w[v].key)||ND_IS(w[v].key,"will","would","can","could","may","might","must","should","shall")){
            if(z==n||!ec_verb(k,w+z,LX_BASE,NULL))continue;
        }else if(z<n&&!ec_prep(w[z].key)&&!ec_verb(k,w+z,LX_BASE|LX_PAST|LX_THIRD|LX_ING|LX_PART,NULL)&&
                 !ec_adverb(w[z].key)&&z+1!=n)continue;
        if(z==n&&v==0)continue;
        ECEntity e=ec_entity(k,b,ec_words_span(w,a,z),false);
        if(e.valid){best=e;best_z=z;}
    }
    /* Source spans with determiners often need a prefix of a long NP;
       stop before a verb rather than swallowing a whole predicate. */
    (void)best_z;return best;
}
/* An unanswered question identifies its literal subject but has not
 * established a choice between two mentioned participant coordinates.
 * Do not bind a subsequent pronoun to that subject when another
 * nominal argument was explicitly mentioned, even if that argument
 * itself was absent from the source. Non-anaphoric parallel requests
 * continue to preserve their explicit arguments. */
static inline bool ec_unaccepted_ambiguity(const Knowledge*k,const char*b,const ReadIndex*i,const char*q){
    if(!nd_reference(q))return false;
    ECPrior prior=ec_prior(i,b);
    if(prior.accepted)return false;
    ECEntity actor=ec_question_actor(k,b,prior.question);
    if(!actor.valid)return false;
    NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(prior.question)),w,EC_LIMIT);
    size_t v=ec_qaux(w,n),j=v+1;
    if(v>=n)return false;
    while(j<n&&w[j].s.z<=actor.text.z)j++;
    while(j<n&&ec_adverb(w[j].key))j++;
    if(j<n&&ec_verb(k,w+j,LX_BASE|LX_PART|LX_ING|LX_PAST|LX_THIRD,NULL))j++;
    for(;j<n;j++){
        const char*s=w[j].key;
        if(ec_aux(s)||ec_adverb(s)||ec_prep(s)||ec_join(s)||ec_det(s)||isdigit((unsigned char)*s)||
           ND_IS(s,"today","tomorrow","yesterday","monday","tuesday","wednesday","thursday","friday","saturday","sunday","morning","afternoon","evening","night","noon","midnight"))continue;
        /* A predicate alone is not a participant. An explicit second
           proper/nominal argument is enough to make the anaphor unsafe. */
        if(ec_ref(s)||isupper((unsigned char)*w[j].s.a))return true;
        if(!ec_verb(k,w+j,LX_BASE|LX_PAST|LX_THIRD|LX_PART|LX_ING,NULL))return true;
        LexSenses senses={0};
        if(k->lexicon&&lexicon_nominal_senses(k->lexicon,s,LEX_EN,&senses)&&senses.n&&!senses.limited)return true;
    }
    return false;
}
static inline bool ec_accepted_entity(const ECPrior*p,const Knowledge*k,const char*b,ECEntity*out){
    if(!p->accepted)return false;
    NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(p->question)),w,EC_LIMIT);
    if(!n||!ND_IS(w[0].key,"who","whom","what","which","whose"))return false;
    if(n>1&&ND_IS(w[1].key,"many","much","else","color","colour","size","shape","age","year","month","day","date","time","length","weight","price","height","distance","temperature","number","percentage")&&strcmp(w[0].key,"who"))return false;
    if(!ec_literal(nd_text(p->proof),nd_text(p->answer)))return false;
    if(chat_equal(p->answer,"yes")||chat_equal(p->answer,"no")||chat_equal(p->answer,"unknown")||
       chat_equal(p->answer,"一致")||chat_equal(p->answer,"不一致"))return false;
    ECEntity e=ec_entity(k,b,nd_question(nd_text(p->answer)),ND_IS(w[0].key,"who","whom"));
    if(!e.valid)return false;
    e.proof=nd_text(p->proof);*out=e;return true;
}
/* Whole-body lexical matching is reserved for the NP identity and the
 * new grounded read. The previous answer/proof is retained verbatim. */
static inline bool ec_add_name(ChatBuf*b,NDSpan a){
    NDWord w[EC_LIMIT];size_t n=nd_words(a,w,EC_LIMIT);
    if(n>1&&ND_IS(w[0].key,"a","an"))return cb_add(b,"the ")&&cb_addn(b,w[1].s.a,(size_t)(a.z-w[1].s.a));
    return cb_addn(b,a.a,(size_t)(a.z-a.a));
}
static inline bool ec_proof_append(ChatBuf*b,NDSpan s){
    return s.a&&s.z>s.a&&(!b->n||cb_add(b,"\n"))&&cb_addn(b,s.a,(size_t)(s.z-s.a));
}
static inline bool ec_take_read(const Knowledge*k,const char*b,const char*q,NDSpan binding,Evidence*out,bool*p){
    if(!q||strlen(q)>1024||nd_reference(q))return true;
    Evidence e={0};bool polar=false,ok=reading_registry_raw(k,b,q,&e,&polar);
    if(ok&&e.n&&reading_raw_proof_valid(b,&e)){
        const char *v=e.e[0].value;
        for(size_t j=1;j<e.n;j++)if(!ec_same_value(v,e.e[j].value))goto done;
        ChatBuf proof={0};ok=ec_proof_append(&proof,binding);
        if(ok&&!nd_proof_in(b,proof.s)){free(proof.s);goto done;}
        for(size_t j=0;j<e.n&&ok;j++){
            if(!e.e[j].document||!e.e[j].document[0]){ok=false;break;}
            if(!strstr(proof.s,e.e[j].document))ok=ec_proof_append(&proof,nd_text(e.e[j].document));
        }
        if(ok&&proof.n<=EC_PROOF_LIMIT)ok=evidence_add(out,v,"文脈座標",proof.s,"exp-context-rewrite-v1");
        free(proof.s);
        if(out->n)*p=polar;
    }
done:
    evidence_free(&e);return ok;
}
#endif
