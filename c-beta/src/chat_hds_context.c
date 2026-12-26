/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_context_private.h"

static bool duplicate(char **d,const char *s){
    *d=s?chat_dup(s):NULL;
    return !s||*d;
}
static bool replace(char **d,const char *s){
    char *p=s?chat_dup(s):NULL;if(s&&!p)return false;
    free(*d);*d=p;return true;
}
void hmc_free_request(HmRequest *q){
    hm_frame_free(&q->frame);free(q->class_name);free(q->time_prep);
    free(q->context_proof);*q=(HmRequest){0};
}
bool hmc_clone_request(HmRequest *dest,const HmRequest *src){
    *dest=*src;dest->frame=(HmFrame){0};dest->class_name=dest->time_prep=dest->context_proof=NULL;
    bool ok=hm_frame_clone(&dest->frame,&src->frame)&&duplicate(&dest->class_name,src->class_name)&&
        duplicate(&dest->time_prep,src->time_prep)&&duplicate(&dest->context_proof,src->context_proof);
    if(!ok)hmc_free_request(dest);
    return ok;
}
static bool full_coordinates(const HmRequest *q){
    if(!q->frame.predicate||!*q->frame.predicate)return false;
    for(size_t j=0;j<HM_ROLES;j++){
        if((int)j==q->ask)continue;
        if(q->frame.role[j]&&!hmc_explicit(q->frame.role[j]))return false;
    }
    return true;
}
/* An elliptical operator is not a synthetic sentence: it replaces the
 * requested coordinate of the existing semantic operation. The words
 * left in a fragment must all be accounted for. */
typedef enum {HMC_NO_FRAGMENT,HMC_NEW_ASK,HMC_PARALLEL} HmcFragmentKind;
typedef struct {HmcFragmentKind kind;int ask;bool negative_only,person,preserve_ask;NDSpan participant;} HmcFragment;
static HmcFragment fragment(const char *question){
    HmcFragment f={.ask=-1};
    NDSpan q=nd_question(nd_text(question));NDWord w[64];size_t n=nd_words(q,w,64);
    if(!n)return f;
    size_t a=0;
    bool conjunction=ND_IS(w[0].key,"and","also","but");
    if(conjunction)a++;
    if(a>=n)return f;
    size_t z=n;
    while(z>a+1&&ND_IS(w[z-1].key,"exactly","specifically"))z--;
    if(z==a+1||(!strcmp(w[a].key,"why")&&z==a+2&&!strcmp(w[a+1].key,"not"))){
        if(!strcmp(w[a].key,"when"))f.ask=HM_TIME;
        else if(!strcmp(w[a].key,"where"))f.ask=HM_PLACE;
        else if(!strcmp(w[a].key,"why")){f.ask=HM_CAUSE;f.negative_only=z==a+2;}
        else if(!strcmp(w[a].key,"how"))f.ask=HM_MANNER;
        else if(!strcmp(w[a].key,"who")){f.ask=HM_SUBJECT;f.person=true;}
        if(f.ask>=0){f.kind=HMC_NEW_ASK;return f;}
    }
    /* Explicit stranded/initial prepositions are role operators, not a
       generic place question. They retain the existing event identity. */
    if(z==a+2){
        const char *prep=w[a].key,*wh=w[a+1].key;
        if(!strcmp(prep,"to")&&ND_IS(wh,"who","whom")){f.ask=HM_RECIPIENT;f.person=true;}
        else if(!strcmp(prep,"from")&&!strcmp(wh,"where"))f.ask=HM_ORIGIN;
        else if(!strcmp(prep,"to")&&!strcmp(wh,"where"))f.ask=HM_DESTINATION;
        else if(!strcmp(prep,"for")&&!strcmp(wh,"what"))f.ask=HM_PURPOSE;
        else if(!strcmp(prep,"about")&&!strcmp(wh,"what"))f.ask=HM_TOPIC;
        else if(!strcmp(prep,"with")&&!strcmp(wh,"what"))f.ask=HM_INSTRUMENT;
        if(f.ask>=0){f.kind=HMC_NEW_ASK;return f;}
    }
    if(z==a+2&&!strcmp(w[a].key,"what")&&!strcmp(w[a+1].key,"with")){
        f.ask=HM_INSTRUMENT;f.kind=HMC_NEW_ASK;return f;
    }
    if(z==a+2&&!strcmp(w[a].key,"what")&&!strcmp(w[a+1].key,"for")){
        f.ask=HM_PURPOSE;f.kind=HMC_NEW_ASK;return f;
    }
    if(z==a+2&&ND_IS(w[a].key,"who","whom")&&!strcmp(w[a+1].key,"to")){
        f.ask=HM_RECIPIENT;f.person=true;f.kind=HMC_NEW_ASK;return f;
    }
    if(z==a+2&&!strcmp(w[a].key,"where")&&ND_IS(w[a+1].key,"from","to")){
        f.ask=!strcmp(w[a+1].key,"from")?HM_ORIGIN:HM_DESTINATION;f.kind=HMC_NEW_ASK;return f;
    }
    /* A continuation explicitly introduced by "about"/a conjunction can
       designate a replacement participant, but not silently replace a
       predicate, temporal condition, or a different explicit participant. */
    if(z==n){
        if(n>=a+3&&ND_IS(w[a].key,"what","how")&&!strcmp(w[a+1].key,"about"))a+=2;
        else if(!conjunction)return f;
        if(a>=n)return f;
        /* A parallel fragment can replace an explicit adjunct too. The
           receiving event must independently establish the new role; a
           place/time preposition is not a generic participant synonym. */
        if(ND_IS(w[a].key,"in","on","at","to","from","with","by",
                 "around","during","near","before","after")&&a+1>=n)return f;
        for(size_t j=a;j<n;j++){
            if(ND_IS(w[j].key,"what","why","who","when","where","how","which",
                      "is","are","was","were","do","does","did","will","has","have","had",
                      "can","could","would","may","might","must","should","not","never","or"))
                return f;
            if(j>a)for(const char *p=w[j-1].s.z;p<w[j].s.a;p++)if(!isspace((unsigned char)*p))return f;
        }
        f.kind=HMC_PARALLEL;f.preserve_ask=true;f.participant=(NDSpan){w[a].s.a,w[n-1].s.z};
    }
    return f;
}
/* Keep the topic across a role request even when a compatibility lane
 * chooses the established surface rendering of its answer. No new
 * participant is introduced by these fragments. */
bool hm_context_role_fragment(const char *question){
    if(!question)return false;
    if(fragment(question).kind==HMC_NEW_ASK)return true;
    NDWord w[8];size_t n=nd_words(nd_question(nd_text(question)),w,8),a=0;
    if(n&&ND_IS(w[0].key,"and","also"))a++;
    return n==a+2&&!strcmp(w[a].key,"with")&&!strcmp(w[a+1].key,"what");
}
static bool inherit_previous(const HmGraph *g,const HmRequest *old,const HmFrame *event,
                             const HmcAccepted *a,int next_ask,HmRequest *q,ChatBuf *proof){
    if(!hmc_clone_request(q,old))return false;
    bool ok=true;
    if(event){
        q->event_bound=true;q->event_index=(size_t)(event-g->v);
        if(old->open&&a->accepted){
            HmFrame actual={0};
            if(!hm_frame_clone(&actual,event))return false;
            hm_frame_free(&q->frame);q->frame=actual;
            /* An adopted complete operation identifies its predicate and
               arguments; prior open "do" is not that predicate. */
            q->frame.derived=false;q->frame.parent[0]=q->frame.parent[1]=SIZE_MAX;
        }
        for(size_t j=0;j<HM_ROLES&&ok;j++){
            if((int)j==next_ask)continue;
            bool adopted_slot=(int)j==old->ask&&a->accepted;
            bool prior_ref=hmc_reference(q->frame.role[j])&&a->accepted;
            if((adopted_slot||prior_ref)&&hmc_explicit(event->role[j])){
                if(!q->frame.role[j]||prior_ref)ok=replace(&q->frame.role[j],event->role[j]);
                else if(!hmc_same(q->frame.role[j],event->role[j]))return true;
            }
        }
        if(a->accepted&&old->polar)q->frame.negative=event->negative;
        if(ok)ok=hmc_append_proof(g,proof,a->accepted?a->proof:event->source);
    }
    return ok;
}
static bool finish_fragment(const HmGraph *g,const char *original,const HmcFragment *frag,
                            HmRequest *q,ChatBuf *proof,HmRequests *out){
    bool ok=true;
    if(frag->kind==HMC_NEW_ASK){
        q->ask=frag->ask;q->polar=false;q->open=false;q->count=false;q->measure=0;
        q->person=frag->person;
        free(q->class_name);q->class_name=NULL;
        free(q->time_prep);q->time_prep=NULL;
        free(q->frame.role[q->ask]);q->frame.role[q->ask]=NULL;
        q->frame.multiple_roles&=~(1u<<(unsigned)q->ask);
    }
    if(!full_coordinates(q)||!proof->s||!hm_source_valid(g->body,proof->s))return true;
    if(frag->negative_only&&!q->frame.negative)return true;
    /* Original literal request remains the owner of the new hypothesis.
       Its predicate and other coordinates come from the explicit dialogue
       operation, not from a generated surface question. */
    ok=replace(&q->frame.source,original)&&replace(&q->context_proof,proof->s);
    if(ok)ok=hm_request_add(out,q);
    return ok;
}
static bool adjunct_fragments(const Knowledge *k,const HmGraph *g,const HmRequests *prior,
                              const HmcAccepted *a,const HmcFragment *frag,const char *original,
                              HmRequests *out){
    if(prior->limited||a->ambiguous)return true;
    for(size_t j=0;j<prior->n;j++){
        const HmRequest *p=prior->v+j;
        if((p->open&&!a->accepted)||!p->frame.predicate||!*p->frame.predicate)continue;
        if(p->ask==frag->ask)continue; /* repeated request not a new dimension */
        const HmFrame *event=a->accepted?hmc_event(k,g,p,a):hmc_prior_anchor(k,g,p);
        if(!event)continue;
        /* A previous unanswered WH does not furnish the previous missing
           role: a new dimension still needs a fully source-anchored event. */
        if(!a->accepted&&(p->count||p->measure||p->class_name))continue;
        /* Who can replace the old subject dimension only when a previous
           WH requested another slot or a literal participant was provided. */
        if(frag->person&&!a->accepted&&p->ask>=0&&p->ask!=HM_SUBJECT)continue;
        ChatBuf b={0};HmRequest q={0};bool ok=inherit_previous(g,p,event,a,frag->ask,&q,&b);
        if(ok)ok=finish_fragment(g,original,frag,&q,&b,out);
        free(b.s);hmc_free_request(&q);if(!ok)return false;
    }
    return true;
}
/* A replacement preserves every other question coordinate. This
 * operation is not a topic approximation: inspect actual source events
 * under the retained predicate/tense/scope. A bare Tuesday may denote
 * "on Tuesday" only in an explicitly retained temporal role, and the
 * preposition of an explicit fragment must match the source verb role.
 */
static bool parallel_participant(HmRole role){return role==HM_SUBJECT||role==HM_OBJECT||role==HM_RECIPIENT;}
static bool parallel_adjunct(HmRole role){return role==HM_PLACE||role==HM_TIME||role==HM_DESTINATION||
    role==HM_ORIGIN||role==HM_INSTRUMENT||role==HM_MANNER||role==HM_PURPOSE||role==HM_TOPIC;}
static bool parallel_preposition(const char*s){
    return ND_IS(s,"in","on","at","to","from","with","by","around","during","near","before","after","into","for","about");
}
static bool parallel_spelling(const char *literal,const char *source,HmRole role){
    if(!literal||!source)return false;
    if(hmc_same(literal,source))return true;
    if(!parallel_adjunct(role)&&role!=HM_RECIPIENT)return false;
    NDWord a[64],b[64];size_t n=nd_words(nd_text(literal),a,64),m=nd_words(nd_text(source),b,64);
    if(!n||!m)return false;
    /* A bare location/date/means can substitute a whole adjunct; a
       stated preposition must match and is never silently dropped. */
    return m>1&&!parallel_preposition(a[0].key)&&parallel_preposition(b[0].key)&&
        nd_words_equal(a,n,b+1,m-1);
}
static bool parallel_event(const Knowledge*k,const HmRequest*p,const HmFrame*f,HmRole changed){
    const HmFrame*a=&p->frame;
    if(!hm_predicate_same(k,a->predicate,f->predicate)||a->scope!=f->scope||
       a->scope!=HM_ASSERT||f->speech||f->qualifier||a->qualifier||a->modal||f->modal||
       (a->tense!=HM_TENSE_ANY&&a->tense!=f->tense)||a->aspect!=f->aspect||
       a->negative!=f->negative||a->complement!=f->complement||
       a->relation!=f->relation)return false;
    for(size_t h=0;h<HM_ROLES;h++){
        if((int)h==p->ask||h==(size_t)changed)continue;
        if(a->role[h]&&!hmc_same(a->role[h],f->role[h]))return false;
    }
    return true;
}
static bool parallel_fragments(const Knowledge *k,const HmGraph *g,const HmRequests *prior,
                               const HmcAccepted *a,const HmcFragment *frag,const char *original,
                               HmRequests *out){
    if(prior->limited||a->ambiguous)return true;
    char *v=nd_slice(frag->participant);if(!v)return false;
    bool ok=true;
    if(!hmc_explicit(v)){free(v);return true;}
    for(size_t j=0;j<prior->n&&ok;j++){
        const HmRequest *p=prior->v+j;
        if(!full_coordinates(p)||p->open||p->edge_query||p->count||p->measure)continue;
        HmRole selected=HM_ROLES;const char *oldp=NULL,*newp=NULL,*value=NULL;
        bool ambiguous=false;
        for(size_t r=0;r<HM_ROLES&&!ambiguous;r++){
            HmRole role=(HmRole)r;
            const char *old=p->frame.role[r];
            if((int)r==p->ask||!hmc_explicit(old)||(!parallel_participant(role)&&!parallel_adjunct(role)))continue;
            const char *previous=hmc_role_proof(g,old,role);
            if(!previous)continue;
            for(size_t n=0;n<g->n&&!ambiguous;n++){
                const HmFrame*f=g->v+n;const char *candidate=f->role[r];
                if(!hmc_explicit(candidate)||hmc_same(old,candidate)||
                   !parallel_spelling(v,candidate,role)||!parallel_event(k,p,f,role)||
                   !hm_source_valid(g->body,f->source))continue;
                const char *proof=hmc_role_proof(g,candidate,role);
                if(!proof)continue;
                /* Uniqueness across possible changed roles is required,
                   but equally spelled repeated observations of the same
                   role are left to the normal projection operation. */
                if(selected!=HM_ROLES&&(selected!=role||!hmc_same(value,candidate))){ambiguous=true;break;}
                selected=role;oldp=previous;newp=f->source;value=candidate;
            }
        }
        if(ambiguous||selected==HM_ROLES)continue;
        ChatBuf b={0};HmRequest q={0};ok=hmc_clone_request(&q,p);
        if(ok){q.event_bound=false;q.event_index=0;}
        if(ok)ok=replace(&q.frame.role[selected],value)&&hmc_append_proof(g,&b,oldp)&&hmc_append_proof(g,&b,newp);
        /* This is a newly requested operation. The previous answer does
           not become its answer or a constraint on the previously asked gap. */
        if(ok)ok=finish_fragment(g,original,frag,&q,&b,out);
        free(b.s);hmc_free_request(&q);
    }
    free(v);return ok;
}
static bool event_demonstrative(const HmGraph *g,const HmRequest *q){
    (void)g;
    if(!q->frame.predicate||q->ask<0||q->ask>=HM_ROLES||
       q->polar||q->open||q->count||q->class_name||q->measure||
       q->frame.negative||q->frame.modal||q->frame.qualifier)return false;
    if(q->ask!=HM_CAUSE&&q->ask!=HM_TIME&&q->ask!=HM_PLACE&&q->ask!=HM_MANNER&&
       q->ask!=HM_INSTRUMENT&&q->ask!=HM_PURPOSE&&q->ask!=HM_ORIGIN&&q->ask!=HM_DESTINATION)return false;
    bool happen=hmc_same(q->frame.predicate,"happen")||hmc_same(q->frame.predicate,"occur");
    bool perform=hmc_same(q->frame.predicate,"do");
    if(!happen&&!perform)return false;
    HmRole ref=happen?HM_SUBJECT:HM_OBJECT;
    if(!hmc_same(q->frame.role[ref],"that")&&!hmc_same(q->frame.role[ref],"this"))return false;
    for(size_t r=0;r<HM_ROLES;r++){
        if(r==(size_t)ref||(perform&&r==HM_SUBJECT))continue;
        if(q->frame.role[r])return false; /* explicit extra restrictions not erased */
    }
    return true;
}
static bool event_reference(const Knowledge *k,const HmGraph *g,const HmRequests *prior,
                            const HmcAccepted *a,const HmcBindings *refs,const HmRequest *current,
                            const char *question,HmRequests *out){
    if(!a->accepted||a->ambiguous||!event_demonstrative(g,current))return true;
    for(size_t j=0;j<prior->n;j++){
        const HmRequest *p=prior->v+j;
        const HmFrame *event=hmc_event(k,g,p,a);
        if(!event||event->scope!=current->frame.scope||event->aspect!=current->frame.aspect||
           (current->frame.tense!=HM_TENSE_ANY&&event->tense!=current->frame.tense))continue;
        HmRequest q={0};ChatBuf b={0};
        bool ok=hmc_clone_request(&q,current),bound=false,unresolved=false;
        bool perform=hmc_same(current->frame.predicate,"do");
        if(ok&&perform){
            /* Only the explicit current actor can restrict the inherited
               event. Pronoun binding must agree with that event's actor. */
            free(q.frame.role[HM_OBJECT]);q.frame.role[HM_OBJECT]=NULL;
            ok=hmc_bind_request(k,g,refs,&q,&bound,&unresolved);
            if(ok&&(unresolved||!hmc_same(q.frame.role[HM_SUBJECT],event->role[HM_SUBJECT]))){
                hmc_free_request(&q);continue;
            }
            if(ok)ok=hmc_append_proof(g,&b,q.context_proof);
        }
        if(ok){
            HmFrame e={0};ok=hm_frame_clone(&e,event);
            if(ok){
                hm_frame_free(&q.frame);q.frame=e;
                q.event_bound=true;q.event_index=(size_t)(event-g->v);
                if(current->frame.tense!=HM_TENSE_ANY)q.frame.tense=current->frame.tense;
            }
        }
        if(ok)ok=hmc_append_proof(g,&b,a->proof);
        HmcFragment f={.kind=HMC_NEW_ASK,.ask=current->ask,.person=current->person};
        if(ok)ok=finish_fragment(g,question,&f,&q,&b,out);
        free(b.s);hmc_free_request(&q);if(!ok)return false;
    }
    return true;
}
bool hmc_context_apply(const Knowledge *k,const HmGraph *g,const HmRequests *prior,
                       const HmcAccepted *adopted,const char *question,HmRequests *out){
    if(!k||!g||!g->body||!prior||!adopted||!question||!out)return false;
    if(prior->limited||out->limited)return true;
    if(g->limited){
        /* A partial unrelated source parse need not erase an already
           adopted, exact source event. Do not infer global uniqueness
           or new referents on this restricted operation. */
        HmcFragment f=fragment(question);
        if(adopted->accepted&&!adopted->ambiguous&&!out->n&&f.kind==HMC_NEW_ASK)
            return adjunct_fragments(k,g,prior,adopted,&f,question,out);
        return true;
    }
    HmcBindings refs={0};bool ok=hmc_bindings(k,g,prior,adopted,&refs);
    if(!ok)return false;
    /* Never mutate the parsed originals or chain an appended hypothesis
       back into itself. The call is a monotonic expansion of requests. */
    size_t initial=out->n;
    for(size_t j=0;j<initial&&ok;j++){
        HmRequest q={0};bool bound=false,unresolved=false;
        ok=hmc_clone_request(&q,out->v+j);
        if(ok)ok=hmc_bind_request(k,g,&refs,&q,&bound,&unresolved);
        if(ok&&bound&&!unresolved&&full_coordinates(&q)&&q.context_proof)
            ok=hm_request_add(out,&q);
        hmc_free_request(&q);
        if(ok)ok=event_reference(k,g,prior,adopted,&refs,out->v+j,question,out);
    }
    if(!ok||out->limited)return ok;
    HmcFragment f=fragment(question);
    /* Prefer actual parsed questions over generic fragment interpretations.
       Only syntactic fragments lacking a complete parse need an inherited
       predicate. */
    if(initial&&f.kind!=HMC_PARALLEL)return true;
    if(f.kind==HMC_NEW_ASK)return adjunct_fragments(k,g,prior,adopted,&f,question,out);
    if(f.kind==HMC_PARALLEL)return parallel_fragments(k,g,prior,adopted,&f,question,out);
    return true;
}
bool hm_context_requests(const Knowledge *k,const ReadIndex *i,const HmGraph *g,
                         const DocGraph *doc,const char *question,HmRequests *out){
    if(!k||!g||!question||!out)return false;
    if(!i||!i->recent_question||!*i->recent_question||!g->body||i->hard_limited||
       strlen(i->recent_question)>2048||strlen(question)>2048)return true;
    /* A committed interpretation retains the predicate and explicit
       arguments even when its literal surface was a one-word fragment.
       It is scoped to this index and the exact source proof, never a
       fact imported from an earlier document or unadopted hypothesis. */
    const HmContextState*s=i->meaning_recent;
    if(s&&s->requests.n&&s->answer&&s->proof&&hm_source_valid(g->body,s->proof)){
        HmcAccepted adopted={.answer=s->answer,.proof=s->proof,.accepted=true};
        return hmc_context_apply(k,g,&s->requests,&adopted,question,out);
    }
    HmRequests prior={0};
    bool ok=hm_request_docgraph(k,doc,i->recent_question,&prior);
    HmcAccepted a=hmc_accepted(i,g);
    if(ok)ok=hmc_context_apply(k,g,&prior,&a,question,out);
    hm_requests_free(&prior);
    /* An unanswered role-only follow-up does not discard the last proved
       operation. Recover that exact event if the current question is a
       different role-only request and the explicit source-local topic
       still agrees. An intervening explicit topic or unadopted referent
       cannot restore an older event. */
    HmcFragment prev=fragment(i->recent_question),next=fragment(question);
    if(!ok||out->n||a.accepted||a.ambiguous||i->hard_limited||!i->accepted.complete||
       !i->accepted.n||!i->question_focus||prev.kind!=HMC_NEW_ASK||next.kind!=HMC_NEW_ASK||
       prev.ask==next.ask||next.negative_only)return ok;
    /* Resolve a trailing run of accepted role fragments back to its
       explicit source-backed antecedent. Those fragments identify the
       same event only if each retained proof covers that occurrence. */
    size_t base=i->accepted.n;
    for(;base;base--){
        const ResultItem*r=i->accepted.items+base-1;
        if(r->kind!=RESULT_SOURCE_ANSWER||!r->supplied||!r->subject||!r->value||!r->document||
           !hm_source_valid(g->body,r->document)||strlen(r->subject)>2048)return true;
        if(!hm_context_role_fragment(r->subject))break;
    }
    if(!base)return true;
    const ResultItem *last=i->accepted.items+base-1;
    /* Archive is insertion ordered, not a last-use LRU. Restrict to a
       unique matching event, and reject even an earlier competing event
       involving this same topic. */
    HmRequests old={0};ok=hm_request_docgraph(k,doc,last->subject,&old);
    HmcAccepted adopted={.answer=last->value,.proof=last->document,.accepted=true};
    const HmFrame *anchor=NULL;
    for(size_t j=0;j<old.n&&ok;j++){
        const HmFrame *e=hmc_event(k,g,old.v+j,&adopted);
        if(!e||!hmc_same(i->question_focus,e->role[HM_SUBJECT]))continue;
        if(anchor&&anchor!=e){anchor=NULL;break;}anchor=e;
    }
    for(size_t j=base;j<i->accepted.n&&anchor;j++){
        const ResultItem*r=i->accepted.items+j;
        if(!hm_source_valid(r->document,anchor->source)){anchor=NULL;break;}
    }
    if(anchor){
        for(size_t j=0;j+1<base&&anchor&&ok;j++){
            const ResultItem*r=i->accepted.items+j;
            if(r->kind!=RESULT_SOURCE_ANSWER||!r->supplied||!r->subject||!r->value||!r->document||
               !hm_source_valid(g->body,r->document))continue;
            HmRequests other={0};ok=hm_request_docgraph(k,doc,r->subject,&other);
            HmcAccepted candidate={.answer=r->value,.proof=r->document,.accepted=true};
            for(size_t m=0;m<other.n;m++){
                const HmFrame*e=hmc_event(k,g,other.v+m,&candidate);
                if(e&&e!=anchor&&hmc_same(i->question_focus,e->role[HM_SUBJECT])){anchor=NULL;break;}
            }
            hm_requests_free(&other);
        }
        if(ok&&anchor)ok=hmc_context_apply(k,g,&old,&adopted,question,out);
    }
    hm_requests_free(&old);return ok;
}

/* Typed references may require a source-local grammar outside the
 * graph's current vocabulary. Bind one adopted referent and require
 * fresh original-source proof of the fully specified new operation. */
bool reading_registry_raw(const Knowledge*,const char*,const char*,Evidence*,bool*);
bool reading_raw_proof_valid(const char*,const Evidence*);
static bool context_name(ChatBuf*b,const char*v){
    NDWord w[64];size_t n=nd_words(nd_text(v),w,64);
    if(n>1&&ND_IS(w[0].key,"a","an"))return cb_add(b,"the ")&&cb_add(b,w[1].s.a);
    return cb_add(b,v);
}
static bool literal_entity(const char*proof,const char*name){
    if(!proof||!name)return false;
    NDWord w[64];size_t n=nd_words(nd_text(name),w,64);
    if(!n)return false;
    size_t a=ND_IS(w[0].key,"a","an","the")?1:0;
    return a<n&&nd_text_contains(nd_text(proof),(NDSpan){w[a].s.a,w[n-1].s.z});
}
static bool context_version(const HmGraph*g,const Evidence*in,const HmcBinding*binding,const HmcAccepted*prior,Evidence*out){
    if(in->n!=1||!prior->accepted||!binding->proof||!binding->value||
       !hm_source_valid(g->body,prior->proof)||!hm_source_valid(g->body,binding->proof)||
       !hm_source_valid(g->body,in->e[0].document))return true;
    ChatBuf proof={0};
    bool ok=hmc_append_proof(g,&proof,prior->proof)&&hmc_append_proof(g,&proof,binding->proof)&&
       hmc_append_proof(g,&proof,binding->type_proof)&&hmc_append_proof(g,&proof,in->e[0].document);
    if(ok&&proof.s&&hm_source_valid(g->body,proof.s))
        ok=evidence_add(out,in->e[0].value,"採用済み主体・実体の明示参照",proof.s,"hds-context-reference-v2");
    free(proof.s);return ok;
}
bool hm_context_reference_project(const Knowledge*k,const ReadIndex*i,const char*question,Evidence*out,bool*polar){
    if(!k||!i||!i->meaning||!i->recent_question||!question||!out||!polar||out->n)return true;
    const HmGraph*g=i->meaning;
    if(g->limited||i->hard_limited||strlen(question)>1024)return true;
    /* Cheap lexical prefilter: this operator never touches ordinary
       questions without a possible explicit reference marker. */
    if(!chat_ascii_word_match(question,"that")&&!chat_ascii_word_match(question,"this")&&
       !chat_ascii_word_match(question,"other")&&!chat_ascii_word_match(question,"same")&&
       !chat_ascii_word_match(question,"recipient")&&!chat_ascii_word_match(question,"receiver"))return true;
    HmRequests prior={0},parsed={0},bound={0};
    HmcAccepted adopted=hmc_accepted(i,g);
    const HmContextState*state=i->meaning_recent;
    bool ok=true;
    if(state&&state->requests.n&&state->answer&&state->proof&&hm_source_valid(g->body,state->proof)){
        adopted=(HmcAccepted){.answer=state->answer,.proof=state->proof,.accepted=true};
        for(size_t j=0;j<state->requests.n&&ok;j++)ok=hm_request_add(&prior,state->requests.v+j);
    }else ok=hm_request_docgraph(k,i->graph,i->recent_question,&prior);
    if(!ok||!adopted.accepted||adopted.ambiguous)goto done;
    HmcBindings refs={0};ok=hmc_bindings(k,g,&prior,&adopted,&refs);
    if(!ok||refs.limited)goto done;
    NDWord words[64];size_t n=nd_words(nd_question(nd_text(question)),words,64);
    size_t a=0,z=0;HmcBinding binding={0};
    for(size_t j=0;j<n;j++){
        size_t end=0;
        if(j+2<n&&!strcmp(words[j].key,"the")&&ND_IS(words[j+1].key,"other","same"))end=j+3;
        else if(j+1<n&&!strcmp(words[j].key,"the")&&ND_IS(words[j+1].key,"recipient","receiver"))end=j+2;
        else if(j>0&&ND_IS(words[j].key,"that","this")&&j+1<n){
            const char*next=words[j+1].key;
            if(ND_IS(next,"happen","happened","happens","occur","occurred","occurs","take","took"))goto done;
            /* Bare demonstrative after inversion can be followed by
               an action, not a nominal class. */
            char*pair=nd_slice((NDSpan){words[j].s.a,words[j+1].s.z});
            if(!pair){ok=false;goto done;}
            HmcBinding typed={0};bool class_match=hmc_descriptive_reference(k,g,&refs,pair,&typed);
            free(pair);
            LexSenses nouns={0};bool nominal=k->lexicon&&lexicon_nominal_senses(k->lexicon,next,LEX_EN,&nouns)&&nouns.n;
            if(class_match)end=j+2;
            else if(!nominal&&ND_IS(words[j-1].key,"is","was","are","were","does","did","do","has","had","have")&&
                    lexical_verb_known(k,next,LX_BASE|LX_PART|LX_ING|LX_THIRD|LX_PAST))end=j+1;
            else end=j+2;
        }
        if(!end)continue;
        if(z)goto done; /* no multiple/partial reference operations */
        char*label=nd_slice((NDSpan){words[j].s.a,words[end-1].s.z});
        if(!label){ok=false;goto done;}
        bool valid=hmc_descriptive_reference(k,g,&refs,label,&binding);
        free(label);
        if(!valid)goto done;
        a=j;z=end;j=end-1;
    }
    if(!z||!binding.value||!binding.proof)goto done;
    char*label=nd_slice((NDSpan){words[a].s.a,words[z-1].s.z});
    if(!label){ok=false;goto done;}
    /* An actual source role with this literal spelling can refer
       independently of dialogue. Do not supplant that operation. */
    for(size_t r=0;r<HM_ROLES;r++)if(hmc_role_proof(g,label,(HmRole)r)){
        free(label);goto done;
    }
    ok=hm_retrieval_requests(k,question,&parsed);
    if(ok&&!parsed.n)ok=hm_request_docgraph(k,i->graph,question,&parsed);
    for(size_t j=0;j<parsed.n&&ok;j++){
        HmRequest*q=parsed.v+j;bool owns=false;
        for(size_t r=0;r<HM_ROLES;r++)if((int)r!=q->ask&&hmc_same(q->frame.role[r],label))owns=true;
        if(!owns)continue;
        HmRequest next={0};bool changed=false,unresolved=false;
        ok=hmc_clone_request(&next,q);
        if(ok)ok=hmc_bind_request(k,g,&refs,&next,&changed,&unresolved);
        if(ok&&changed&&!unresolved&&full_coordinates(&next)&&next.context_proof)
            ok=hm_request_add(&bound,&next);
        hmc_free_request(&next);
    }
    free(label);if(!ok)goto done;
    if(bound.n){
        Evidence typed={0};bool p=false,conflict=false;
        ok=hm_nominal_requests(k,&bound)&&hm_project_requests(k,g,&bound,&typed,&p,&conflict);
        if(ok&&!conflict&&typed.n==1){ok=context_version(g,&typed,&binding,&adopted,out);if(out->n)*polar=p;}
        evidence_free(&typed);
        /* A well-formed typed proposition that is not established
           cannot be weakened into a raw token-only query. */
        goto done;
    }
    if(!nd_wh(question))goto done; /* no raw polar substitutions */
    ChatBuf expanded={0};
    ok=cb_addn(&expanded,question,(size_t)(words[a].s.a-question))&&
       context_name(&expanded,binding.value)&&cb_add(&expanded,words[z-1].s.z);
    if(ok&&!nd_reference(expanded.s)){
        HmRequests decoded={0};
        Evidence semantic={0};bool p=false,conflict=false;
        ok=hm_retrieval_requests(k,expanded.s,&decoded);
        if(ok&&!decoded.n)ok=hm_request_docgraph(k,i->graph,expanded.s,&decoded);
        if(ok)ok=hm_nominal_requests(k,&decoded)&&hm_project_requests(k,g,&decoded,&semantic,&p,&conflict);
        if(ok&&!p&&!conflict&&semantic.n==1&&literal_entity(semantic.e[0].document,binding.value)&&
           literal_entity(semantic.e[0].document,semantic.e[0].value))
            ok=context_version(g,&semantic,&binding,&adopted,out);
        hm_requests_free(&decoded);evidence_free(&semantic);
        if(ok&&!conflict&&!out->n){
            Evidence raw={0};p=false;
            ok=reading_registry_raw(k,g->body,expanded.s,&raw,&p);
            if(ok&&!p&&raw.n==1&&reading_raw_proof_valid(g->body,&raw)&&
               literal_entity(raw.e[0].document,binding.value)&&literal_entity(raw.e[0].document,raw.e[0].value))
                ok=context_version(g,&raw,&binding,&adopted,out);
            evidence_free(&raw);
        }
    }
    free(expanded.s);
done:
    hm_requests_free(&prior);hm_requests_free(&parsed);hm_requests_free(&bound);return ok;
}
