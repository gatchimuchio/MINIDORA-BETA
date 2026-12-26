/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_context_private.h"

/* Deliberately not unrestricted textual similarity. Articles are surface
 * variants; lexical roles and all remaining words must agree. */
bool hmc_same(const char *a,const char *b){
    if(!a||!b)return false;
    if(hm_same(a,b))return true;
    NDWord x[64],y[64];size_t n=nd_words(nd_text(a),x,64),m=nd_words(nd_text(b),y,64);
    size_t i=0,j=0;
    if(n&&ND_IS(x[0].key,"a","an","the"))i++;
    if(m&&ND_IS(y[0].key,"a","an","the"))j++;
    return n>i&&m>j&&nd_words_equal(x+i,n-i,y+j,m-j);
}
static unsigned ref_word(const char *s){
    if(ND_IS(s,"he","him","his","himself"))return HMC_MALE;
    if(ND_IS(s,"she","her","hers","herself"))return HMC_FEMALE;
    if(ND_IS(s,"it","its","itself"))return HMC_NONHUMAN;
    if(ND_IS(s,"they","them","their","theirs","themselves"))return HMC_GROUP;
    if(!strcmp(s,"there"))return HMC_PLACE;
    if(!strcmp(s,"then"))return HMC_TIME;
    return 0;
}
static bool unknown_word(const char *s){
    return ref_word(s)||ND_IS(s,"i","me","mine","my","we","us","our","ours",
       "you","your","yours","this","that","these","those","here","someone",
       "somebody","something","anything","anyone","who","whom","whose","what","which");
}
bool hmc_reference(const char *s){
    NDWord w[64];size_t n=s?nd_words(nd_text(s),w,64):0;
    if(!n)return false;
    return unknown_word(w[0].key);
}
bool hmc_explicit(const char *s){
    if(!s||!*s||hmc_reference(s))return false;
    NDWord w[64];size_t n=nd_words(nd_text(s),w,64);
    /* A role with a second unresolved pronoun isn't an explicit referent. */
    for(size_t j=0;j<n;j++)if(unknown_word(w[j].key))return false;
    return n>0&&!ND_IS(w[0].key,"no","none","any","every","each");
}
static bool label_matches(const char *label,const char *question){
    if(!label||!question)return false;
    if(chat_equal(label,question))return true;
    const char *p=strstr(label," (");
    if(!p||strlen(label)<2||label[strlen(label)-1]!=')')return false;
    NDSpan a=nd_question((NDSpan){label,p}),b=nd_question(nd_text(question));
    NDWord x[96],y[96];size_t nx=nd_words(a,x,96),ny=nd_words(b,y,96);
    return nx&&ny&&nd_words_equal(x,nx,y,ny);
}
HmcAccepted hmc_accepted(const ReadIndex *i,const HmGraph *g){
    HmcAccepted a={0};
    if(!i->accepted.complete||!i->recent_question)return a;
    for(size_t j=0;j<i->accepted.n&&j<RESULT_MAX;j++){
        const ResultItem *r=i->accepted.items+j;
        if(r->kind!=RESULT_SOURCE_ANSWER||!r->supplied||
           !label_matches(r->subject,i->recent_question))continue;
        if(!r->value||!*r->value||strlen(r->value)>2048||
           !r->document||strlen(r->document)>16384||!hm_source_valid(g->body,r->document)){
            a.ambiguous=true;continue;
        }
        if(a.answer&&!hmc_same(a.answer,r->value))a.ambiguous=true;
        if(a.proof&&strcmp(a.proof,r->document))a.ambiguous=true;
        a.answer=r->value;a.proof=r->document;
    }
    /* recent_answer is a projection cursor, not an independent adoption. */
    if(a.answer&&i->recent_answer&&*i->recent_answer&&!hmc_same(a.answer,i->recent_answer))
        a.ambiguous=true;
    a.accepted=a.answer&&a.proof&&!a.ambiguous;
    return a;
}
bool hmc_append_proof(const HmGraph *g,ChatBuf *b,const char *s){
    if(!s||!hm_source_valid(g->body,s))return true;
    if(b->s&&strstr(b->s,s))return true;
    if(b->n&&(!cb_add(b,"\n")))return false;
    return cb_add(b,s);
}
static bool scoped_literal(const HmGraph *g,const HmFrame *f){
    /* Mentions inside conditional/report/modal content are not referent
       identity proof unless separately asserted in the document. */
    if(!f->source||!hm_source_valid(g->body,f->source)||f->scope!=HM_ASSERT||f->speech||
       (f->qualifier&&strstr(f->qualifier,"unverified-source-reference")))return false;
    if(!f->derived)return !f->projection||f->source_positioned;
    /* Verified document-local role substitution is an observation of the
       original event, not a new world event. Preserve it across dialogue
       only when both antecedent and literal event parents are retained. */
    if(!f->source_positioned||!f->projection||f->parent[0]>=g->n||f->parent[1]>=g->n)return false;
    const HmFrame*raw=g->v+f->parent[0],*ante=g->v+f->parent[1];
    return raw->source&&ante->source&&raw->scope==HM_ASSERT&&!raw->speech&&
        hm_same(raw->predicate,f->predicate)&&hm_source_valid(f->source,raw->source)&&
        hm_source_valid(f->source,ante->source);
}
static bool indefinite(const char *v){
    NDWord w[64];size_t n=v?nd_words(nd_text(v),w,64):0;
    return n&&ND_IS(w[0].key,"a","an","some");
}
const char *hmc_role_proof(const HmGraph *g,const char *value,HmRole role){
    if(!hmc_explicit(value))return NULL;
    const char *any=NULL,*exact=NULL,*introduced=NULL;
    bool participant=role==HM_SUBJECT||role==HM_OBJECT||role==HM_RECIPIENT;
    for(size_t j=0;j<g->n;j++){
        const HmFrame *f=g->v+j;if(!scoped_literal(g,f))continue;
        for(size_t r=0;r<HM_ROLES;r++){
            if(r!=(size_t)role&&(!participant||(r!=HM_SUBJECT&&r!=HM_OBJECT&&r!=HM_RECIPIENT)))continue;
            const char *v=f->role[r];
            if(!hmc_explicit(v)||!hmc_same(value,v))continue;
            /* Distinct indefinite introductions of the same noun are not
               interchangeable individuals merely by lexical equivalence. */
            if(indefinite(v)){
                if(introduced&&strcmp(introduced,f->source))return NULL;
                introduced=f->source;
            }
            if(!any)any=f->source;
            if(r==(size_t)role&&!exact)exact=f->source;
        }
    }
    return exact?exact:any;
}
static bool proof_covers(const HmGraph *g,const char *whole,const char *needed){
    return whole&&needed&&hm_source_valid(g->body,whole)&&hm_source_valid(whole,needed);
}
static unsigned binding_type(const Knowledge *k,const char *v,HmRole role,bool person);
static bool compatible(unsigned want,const HmcBinding *r);
static bool previous_match(const Knowledge *k,const HmRequest *q,const HmFrame *f,bool resolve_refs){
    const HmFrame *a=&q->frame;
    if(!q->open&&a->predicate&&*a->predicate&&!hm_predicate_same(k,a->predicate,f->predicate))return false;
    if(a->tense!=HM_TENSE_ANY&&a->tense!=f->tense)return false;
    if(a->scope!=f->scope||a->aspect!=f->aspect||
       (!q->open&&(a->complement!=f->complement||a->dative!=f->dative)))return false;
    if(a->modal&&!hmc_same(a->modal,f->modal))return false;
    if(a->qualifier&&!hmc_same(a->qualifier,f->qualifier))return false;
    if(a->alias&&!hmc_same(a->alias,f->alias))return false;
    if(a->relative_head&&!hmc_same(a->relative_head,f->relative_head))return false;
    if(a->relative_full&&!hmc_same(a->relative_full,f->relative_full))return false;
    if(!q->polar&&a->negative!=f->negative)return false;
    for(size_t r=0;r<HM_ROLES;r++){
        if((int)r==q->ask)continue;
        if(a->role[r]&&hmc_explicit(a->role[r])&&!hmc_same(a->role[r],f->role[r]))return false;
        if(a->role[r]&&!hmc_explicit(a->role[r])){
            /* An adopted, uniquely proof-matched event may recover a
               pronoun in its requested coordinate. Unanswered questions
               never manufacture such a binding. */
            NDWord w[64];size_t n=nd_words(nd_text(a->role[r]),w,64);
            if(!resolve_refs||n!=1||!ref_word(w[0].key)||!hmc_explicit(f->role[r]))
                return false;
            HmcBinding b={.roles=1u<<(unsigned)r,
              .types=binding_type(k,f->role[r],(HmRole)r,false)};
            if(!compatible(ref_word(w[0].key),&b))return false;
        }
    }
    return a->predicate||a->role[HM_SUBJECT];
}
static bool previous_answer(const HmRequest *q,const HmFrame *f,const char *answer){
    if(q->polar){
        bool yes=chat_equal(answer,"Yes")||chat_equal(answer,"一致")||chat_equal(answer,"yes.");
        bool no=chat_equal(answer,"No")||chat_equal(answer,"反証")||chat_equal(answer,"no.");
        return (yes&&f->negative==q->frame.negative)||(no&&f->negative!=q->frame.negative);
    }
    if(q->ask>=0&&q->ask<HM_ROLES){
        if(q->count||q->measure)return false;
        return hmc_same(answer,f->role[q->ask])&&hmc_explicit(f->role[q->ask]);
    }
    /* The action itself must agree: a partial generated response is not
       enough to identify a unique operation by shared words. */
    if(q->ask!=-2||!f->action)return false;
    if(hmc_same(answer,f->action))return true;
    NDWord x[64],y[64];size_t n=nd_words(nd_text(f->action),x,64),m=nd_words(nd_text(answer),y,64);
    if(!m||m>=n||!nd_words_equal(x,m,y,m))return false;
    /* Accepted action may omit trailing adjuncts; the complete core
       participant must still be present before accepting a prefix. */
    const char *obj=f->role[HM_OBJECT],*dest=f->role[HM_DESTINATION];
    if(obj&&!nd_text_contains(nd_text(answer),nd_text(obj)))return false;
    if(dest&&!nd_text_contains(nd_text(answer),nd_text(dest)))return false;
    return obj||dest;
}
static bool event_same(const Knowledge *k,const HmFrame *a,const HmFrame *b){
    if(!hm_predicate_same(k,a->predicate,b->predicate)||a->tense!=b->tense||
       a->aspect!=b->aspect||a->scope!=b->scope||a->negative!=b->negative||
       a->relation!=b->relation||a->dative!=b->dative||a->complement!=b->complement)
        return false;
    if((a->modal||b->modal)&&!hmc_same(a->modal,b->modal))return false;
    if((a->qualifier||b->qualifier)&&!hmc_same(a->qualifier,b->qualifier))return false;
    for(size_t r=0;r<HM_ROLES;r++)
        if((a->role[r]||b->role[r])&&!hmc_same(a->role[r],b->role[r]))return false;
    return true;
}
const HmFrame *hmc_event(const Knowledge *k,const HmGraph *g,
                        const HmRequest *prior,const HmcAccepted *a){
    if(!a->accepted||a->ambiguous||!a->answer||!a->proof)return NULL;
    const HmFrame *match=NULL,*selected=NULL;
    for(size_t j=0;j<g->n;j++){
        const HmFrame *f=g->v+j;
        if((prior->event_bound&&prior->event_index!=j)||!scoped_literal(g,f)||
           !previous_match(k,prior,f,true)||!previous_answer(prior,f,a->answer))continue;
        /* Equal display values can originate from distinct events. The
           first retained proof is not evidence that other matching
           occurrences disappeared. Establish identity across all frames. */
        if(match&&!event_same(k,match,f))return NULL;
        if(match&&match->source_positioned&&f->source_positioned&&match->source_offset!=f->source_offset)return NULL;
        if(!match)match=f;
        if(proof_covers(g,a->proof,f->source)&&!selected)selected=f;
    }
    return selected;
}
const HmFrame *hmc_prior_anchor(const Knowledge *k,const HmGraph *g,const HmRequest *prior){
    const HmFrame *selected=NULL;
    for(size_t j=0;j<g->n;j++){
        const HmFrame *f=g->v+j;
        if((prior->event_bound&&prior->event_index!=j)||!scoped_literal(g,f)||!previous_match(k,prior,f,false)||
           f->negative!=prior->frame.negative)continue;
        if(selected&&!event_same(k,selected,f))return NULL;
        if(!selected)selected=f;
    }
    return selected;
}
static bool lexical_class(const Knowledge *k,const char *head,const char *cls){
    LexClassResult r=LEX_UNOBSERVED;
    return k->lexicon&&lexicon_classify(k->lexicon,head,cls,&r,NULL)&&r==LEX_CONFIRMED;
}
static unsigned binding_type(const Knowledge *k,const char *v,HmRole role,bool person){
    if(role==HM_TIME)return HMC_TIME;
    if(role==HM_PLACE||role==HM_DESTINATION||role==HM_ORIGIN)return HMC_PLACE;
    NDWord w[64];size_t n=nd_words(nd_text(v),w,64);
    if(!n)return 0;
    const char *head=w[n-1].key;
    unsigned t=person?HMC_HUMAN:0;
    for(size_t j=0;j<n;j++)if(!strcmp(w[j].key,"and"))t|=HMC_GROUP;
    if(ND_IS(w[0].key,"mr","sir")||ND_IS(head,"man","boy","father","brother","son","husband",
        "king","prince","uncle","grandfather","male"))t|=HMC_HUMAN|HMC_MALE;
    if(ND_IS(w[0].key,"mrs","miss","ms","madam")||ND_IS(head,"woman","girl","mother","sister",
        "daughter","wife","queen","princess","aunt","grandmother","female"))
        t|=HMC_HUMAN|HMC_FEMALE;
    if(lexical_class(k,head,"person"))t|=HMC_HUMAN;
    if(lexical_class(k,head,"artifact")||lexical_class(k,head,"location")||
       lexical_class(k,head,"natural object"))t|=HMC_NONHUMAN;
    if(lexical_nominal_plural(head)&&!isupper((unsigned char)*w[0].s.a))t|=HMC_GROUP;
    return t;
}
static unsigned entity_type(const Knowledge *k,const HmGraph *g,const char *v,
                            HmRole role,bool person,const char **proof){
    unsigned t=binding_type(k,v,role,person);*proof=NULL;
    if(role!=HM_SUBJECT&&role!=HM_OBJECT&&role!=HM_RECIPIENT)return t;
    for(size_t j=0;j<g->n;j++){
        const HmFrame *f=g->v+j;
        if(!scoped_literal(g,f)||f->negative||
           (!hmc_same(f->predicate,"be")&&f->relation!=HM_CLASS)||
           !hmc_same(v,f->role[HM_SUBJECT]))continue;
        const char *cls=f->role[HM_OBJECT]?f->role[HM_OBJECT]:f->role[HM_COMPLEMENT];
        if(!hmc_explicit(cls))continue;
        bool opposed=false;
        for(size_t m=0;m<g->n;m++){
            const HmFrame *x=g->v+m;
            if(x->negative&&scoped_literal(g,x)&&x->tense==f->tense&&
               hmc_same(x->predicate,f->predicate)&&hmc_same(x->role[HM_SUBJECT],v)&&
               (hmc_same(x->role[HM_OBJECT],cls)||hmc_same(x->role[HM_COMPLEMENT],cls))){
                opposed=true;break;
            }
        }
        if(opposed)continue;
        unsigned extra=binding_type(k,cls,HM_OBJECT,false);
        if(extra&&!*proof)*proof=f->source;
        t|=extra;
    }
    return t;
}
static bool add_binding(HmcBindings *refs,const char *v,const char *proof,const char *type_proof,HmRole role,unsigned types){
    if(!v||!proof)return true;
    for(size_t j=0;j<refs->n;j++){
        HmcBinding *r=refs->v+j;
        if(!hmc_same(v,r->value))continue;
        r->roles|=1u<<(unsigned)role;r->types|=types;if(!r->type_proof)r->type_proof=type_proof;return true;
    }
    if(refs->n==HMC_BINDING_CAP){refs->limited=true;return true;}
    refs->v[refs->n++]=(HmcBinding){v,proof,type_proof,1u<<(unsigned)role,types};
    return true;
}
static bool entity_role(HmRole r){
    return r==HM_SUBJECT||r==HM_OBJECT||r==HM_RECIPIENT||r==HM_PLACE||
           r==HM_TIME||r==HM_DESTINATION||r==HM_ORIGIN;
}
bool hmc_bindings(const Knowledge *k,const HmGraph *g,const HmRequests *prior,
                  const HmcAccepted *adopted,HmcBindings *out){
    memset(out,0,sizeof *out);
    if(prior->limited){out->limited=true;return true;}
    for(size_t j=0;j<prior->n;j++){
        const HmRequest *q=prior->v+j;
        for(size_t r=0;r<HM_ROLES;r++){
            if(!entity_role((HmRole)r)||(int)r==q->ask)continue;
            const char *v=q->frame.role[r],*proof=hmc_role_proof(g,v,(HmRole)r);
            if(!proof){
                /* An unestablished prior question may still introduce a
                   competing referent. Discarding that participant would
                   manufacture uniqueness from failed observation. */
                if(!adopted->accepted&&hmc_explicit(v)&&
                   (r==HM_SUBJECT||r==HM_OBJECT||r==HM_RECIPIENT))out->limited=true;
                continue;
            }
            const char *tp=NULL;unsigned type=entity_type(k,g,v,(HmRole)r,false,&tp);
            if(!add_binding(out,v,proof,tp,(HmRole)r,type))return false;
        }
        const HmFrame *event=hmc_event(k,g,q,adopted);
        if(event)for(size_t r=0;r<HM_ROLES;r++){
            if(!entity_role((HmRole)r)||!hmc_reference(q->frame.role[r]))continue;
            const char *v=event->role[r];
            if(hmc_explicit(v)){
                const char *tp=NULL;unsigned type=entity_type(k,g,v,(HmRole)r,false,&tp);
                if(!add_binding(out,v,adopted->proof,tp,(HmRole)r,type))return false;
            }
        }
        if(event&&q->ask>=0&&q->ask<HM_ROLES&&entity_role((HmRole)q->ask)){
            const char *v=event->role[q->ask];
            if(hmc_explicit(v)){
                const char *tp=NULL;unsigned type=entity_type(k,g,v,(HmRole)q->ask,q->person,&tp);
                if(!add_binding(out,v,adopted->proof,tp,(HmRole)q->ask,type))return false;
            }
        }
    }
    return true;
}
static bool compatible(unsigned want,const HmcBinding *r){
    unsigned t=r->types;
    if(want==HMC_TIME)return (r->roles&(1u<<HM_TIME))!=0;
    if(want==HMC_PLACE)return (r->roles&((1u<<HM_PLACE)|(1u<<HM_DESTINATION)|(1u<<HM_ORIGIN)))!=0;
    if(!(r->roles&((1u<<HM_SUBJECT)|(1u<<HM_OBJECT)|(1u<<HM_RECIPIENT))))return false;
    if((t&HMC_HUMAN)&&(t&HMC_NONHUMAN))return false;
    if((t&HMC_MALE)&&(t&HMC_FEMALE))return false;
    if(want==HMC_MALE)return !(t&(HMC_FEMALE|HMC_NONHUMAN|HMC_GROUP|HMC_TIME|HMC_PLACE));
    if(want==HMC_FEMALE)return !(t&(HMC_MALE|HMC_NONHUMAN|HMC_GROUP|HMC_TIME|HMC_PLACE));
    if(want==HMC_NONHUMAN)return !(t&(HMC_HUMAN|HMC_GROUP|HMC_TIME|HMC_PLACE));
    if(want==HMC_GROUP)return !(t&(HMC_TIME|HMC_PLACE));
    return false;
}
static const HmcBinding *unique(const HmcBindings *refs,unsigned type){
    const HmcBinding *chosen=NULL;
    if(refs->limited)return NULL;
    for(size_t j=0;j<refs->n;j++){
        const HmcBinding *r=refs->v+j;
        if(!compatible(type,r))continue;
        if(chosen&&!hmc_same(chosen->value,r->value))return NULL;
        chosen=r;
    }
    return chosen;
}
static unsigned possessive(const char *s){
    if(!strcmp(s,"his"))return HMC_MALE;
    if(!strcmp(s,"her"))return HMC_FEMALE;
    if(!strcmp(s,"its"))return HMC_NONHUMAN;
    if(!strcmp(s,"their"))return HMC_GROUP;
    return 0;
}
static char *owned_role(const char *owner,NDSpan tail){
    size_t n=strlen(owner);ChatBuf b={0};
    bool ok=cb_add(&b,owner)&&cb_add(&b,n>0&&(owner[n-1]=='s'||owner[n-1]=='S')?"' ":"'s ")&&
            cb_addn(&b,tail.a,(size_t)(tail.z-tail.a));
    if(!ok){free(b.s);return NULL;}return b.s;
}
bool hmc_bind_request(const Knowledge *k,const HmGraph *g,const HmcBindings *refs,
                      HmRequest *q,bool *bound,bool *unresolved){
    (void)k;*bound=false;*unresolved=false;ChatBuf proof={0};bool ok=true;
    if(q->context_proof)ok=hmc_append_proof(g,&proof,q->context_proof);
    for(size_t j=0;ok&&j<HM_ROLES;j++){
        if((int)j==q->ask)continue;
        char *role=q->frame.role[j];if(!role||!hmc_reference(role))continue;
        /* Existential "there" is a grammatical subject, not the previous
           spatial referent. It cannot replace an explicitly requested place. */
        if(j==HM_SUBJECT&&hmc_same(role,"there")&&hmc_same(q->frame.predicate,"be"))continue;
        NDWord w[64];size_t n=nd_words(nd_text(role),w,64);
        unsigned type=n==1?ref_word(w[0].key):n>1?possessive(w[0].key):0;
        /* Reflexives bind locally to the explicit grammatical actor,
           not the last mentioned participant of an earlier question. */
        bool reflexive=n==1&&ND_IS(w[0].key,"himself","herself","itself","themselves");
        const HmcBinding *b=type&&!reflexive?unique(refs,type):NULL;
        if(!b){*unresolved=true;continue;}
        if((type==HMC_PLACE||type==HMC_TIME)&&n!=1){*unresolved=true;continue;}
        char *v=n==1?chat_dup(b->value):owned_role(b->value,nd_trim((NDSpan){w[0].s.z,role+strlen(role)}));
        if(!v){ok=false;break;}
        /* Possessive binding preserves the noun; no owner relation is
           asserted merely by the transformation. The matcher must verify
           the complete constructed coordinate against a source frame. */
        if(n>1&&!hmc_role_proof(g,v,(HmRole)j)){free(v);*unresolved=true;continue;}
        free(q->frame.role[j]);q->frame.role[j]=v;*bound=true;
        ok=hmc_append_proof(g,&proof,b->proof)&&hmc_append_proof(g,&proof,b->type_proof);
        /* The narrowing proof includes the rejected competitors' type
           observations, not just the survivor. */
        for(size_t m=0;ok&&m<refs->n;m++){
            const HmcBinding *r=refs->v+m;
            if(r==b)continue;
            ok=hmc_append_proof(g,&proof,r->proof)&&hmc_append_proof(g,&proof,r->type_proof);
        }
    }
    if(ok&&*bound){free(q->context_proof);q->context_proof=proof.s;proof.s=NULL;}
    free(proof.s);return ok;
}
