/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_SOURCE_VIEWS_PRIVATE_H
#define MD_CHAT_SOURCE_VIEWS_PRIVATE_H

/* 原文構造射影: 主体・作用・対象・付帯条件・時制を保つ。
 * This header belongs to the source-profile translation unit. Views are
 * temporary grammatical arrangements, never additional document facts.
 * The same existing projector produces candidates; only a value present
 * in the original observation (or its proved polarity) may be returned.
 * No view is stored in the conversation, evidence, or decision core.
 */
#define SV_LIMIT 64u
typedef struct {
    const Knowledge *k;
    const SpQuery *q;
    const SpClause *original;
    SpPick *result;
} SvContext;

static bool sv_clear(const char *body,const SpClause*c){
    if(c->t.overflow||c->t.n<4||c->t.n>SV_LIMIT||*c->z=='?')return false;
    if(sp_inside_quote(body,c->a)||sp_inside_quote(body,c->z))return false;
    for(const char*p=c->a;p<c->z;p++){
        if(strchr("\";:[]{}",*p))return false;
    }
    for(size_t j=0;j<c->t.n;j++){
        const char*w=c->t.w[j].k;
        if(sp_uncertain(w)||sp_report(w)||sp_neg(w)||sp_modal(w)||
           SP_IS(w,"or","either","whether","and","but","yet","because","since","while","although","though","whereas"))return false;
    }
    return true;
}
static bool sv_no_reference(const NrxTokens*t,SpSpan r){
    for(size_t j=r.a;j<r.z;j++)if(sp_personal(t->w[j].k))return false;
    return true;
}
static bool sv_nominal(const NrxTokens*t,SpSpan r){
    if(!sp_np(t,r)||!sv_no_reference(t,r))return false;
    if(sp_det(t->w[r.a].k))return sp_len(r)>1;
    if(sp_name_sequence(t,r))return true;
    return false;
}
static bool sv_finite(const Knowledge*k,const NrxTokens*t,size_t j){
    if(j>=t->n)return false;
    return nrx_cop(t->w[j].k)||SP_IS(t->w[j].k,"has","had","have","does","did","do")||
           sp_query_verb(k,t,j,LX_PAST|LX_THIRD);
}
/* An entire independently headed clause, not just a phrase containing
 * a dictionary verb. Ambiguous nominal/predicate splits are not guessed. */
static bool sv_clause(const Knowledge*k,const NrxTokens*t,SpSpan r){
    if(sp_len(r)<2||r.z>t->n||!sv_no_reference(t,r))return false;
    for(size_t j=r.a+1;j<r.z&&j-r.a<=8;j++){
        if(!sv_nominal(t,(SpSpan){r.a,j})||!sv_finite(k,t,j))continue;
        if(j>r.a+1&&sp_det(t->w[j-1].k))continue;
        return true;
    }
    return false;
}
static bool sv_words(ChatBuf*b,const NrxTokens*t,SpSpan r){
    if(sp_empty(r)||r.z>t->n)return false;
    if(b->n&&!cb_add(b," "))return false;
    return cb_addn(b,t->w[r.a].a,(size_t)(t->w[r.z-1].z-t->w[r.a].a));
}
static bool sv_text(ChatBuf*b,const char*s){
    return (!b->n||cb_add(b," "))&&cb_add(b,s);
}
static bool sv_contiguous(const SpClause*c,const char*value){
    size_t n=strlen(value);
    if(!n||n>(size_t)(c->z-c->a))return false;
    for(const char*p=c->a;p<=c->z-n;p++){
        if(!strncmp(p,value,n)&&
           (p==c->a||!isalnum((unsigned char)p[-1]))&&
           (p+n==c->z||!isalnum((unsigned char)p[n])))return true;
    }
    return false;
}
static void sv_dispose(SpPick*p){
    free(p->value);free(p->source);free(p->context);
}
static void sv_project(SvContext*s,ChatBuf*b,bool ok){
    SpPick x={0};ReadIndex empty={0};
    if(!ok){s->result->failed=true;free(b->s);return;}
    if(!s->result->failed&&!s->result->conflict&&b->n){
        sp_run_query(s->k,b->s,&empty,s->q,&x);
        if(x.failed)s->result->failed=true;
        if(x.conflict)s->result->conflict=true;
        if(x.found&&!x.failed&&!x.conflict&&
           (x.polar||sv_contiguous(s->original,x.value))){
            /* All grammatical alternatives have equal rank. A later
             * unrelated view cannot overwrite a conflicting coordinate. */
            sp_offer(s->result,x.value,s->original,NULL,20,x.polar);
        }
    }
    sv_dispose(&x);free(b->s);
}
static void sv_pair(SvContext*s,SpSpan a,SpSpan z){
    ChatBuf b={0};const NrxTokens*t=&s->original->t;
    bool ok=sv_words(&b,t,a)&&sv_words(&b,t,z);
    sv_project(s,&b,ok);
}
static bool sv_temporal(const NrxTokens*t,SpSpan r){
    if(sp_empty(r)||sp_len(r)>8)return false;
    for(size_t j=r.a;j<r.z;j++){
        const char*w=t->w[j].k;
        if(sp_time_word(w)||sp_number(w)||sp_det(w)||
           SP_IS(w,"on","in","at","during","before","after","last","next","early","late","of"))continue;
        return false;
    }
    return sp_time_span(t,r);
}
static bool sv_locative(const NrxTokens*t,SpSpan r){
    if(sp_len(r)<2||sp_len(r)>9)return false;
    if(!SP_IS(t->w[r.a].k,"at","in","on","inside","outside","near","under","behind","beside","within"))return false;
    SpSpan nominal={r.a+1,r.z};
    return sv_nominal(t,nominal)&&sp_locus_span(t,nominal);
}
static bool sv_adjunct(const NrxTokens*t,SpSpan r){
    return sv_temporal(t,r)||sv_locative(t,r);
}
/* Subject-focus and adjunct-focus it-clefts. The relative clause must
 * have the matching syntactic gap. Negated/conditional clefts never
 * produce a positive event. */
/* Explicit terminal object gap. A clause ending in its finite verb
 * supplies the actor and action; the displaced object is separately
 * marked by the cleft or relative construction. No lexical choice
 * of an unstated patient is made. */
static bool sv_object_gap(const Knowledge*k,const NrxTokens*t,SpSpan r){
    if(sp_len(r)<2||!sv_no_reference(t,r))return false;
    size_t v=r.z-1;
    if(sp_aux(t->w[v].k))return false;
    if(sv_finite(k,t,v)&&sv_nominal(t,(SpSpan){r.a,v}))return true;
    if(v>r.a+1&&SP_IS(t->w[v-1].k,"did","does","do")&&
       sp_query_verb(k,t,v,LX_BASE)&&sv_nominal(t,(SpSpan){r.a,v-1}))return true;
    return false;
}
static void sv_pseudocleft(SvContext*s){
    const NrxTokens*t=&s->original->t;
    if(!sp_eq(t->w[0].k,"what"))return;
    size_t cop=SP_ABSENT;
    for(size_t j=2;j<t->n;j++)if(SP_IS(t->w[j].k,"was","is")){
        if(cop!=SP_ABSENT)return;
        cop=j;
    }
    if(cop==SP_ABSENT||cop+1>=t->n)return;
    SpSpan clause={1,cop},focus={cop+1,t->n};
    if(sv_object_gap(s->k,t,clause)&&sv_nominal(t,focus))sv_pair(s,clause,focus);
}
static void sv_cleft(SvContext*s){
    const NrxTokens*t=&s->original->t;
    if(!sp_eq(t->w[0].k,"it")||!SP_IS(t->w[1].k,"was","is"))return;
    size_t split=SP_ABSENT;
    for(size_t j=2;j<t->n;j++){
        if(SP_IS(t->w[j].k,"who","that","which")){
            if(split!=SP_ABSENT)return;
            split=j;
        }
    }
    if(split==SP_ABSENT||split==2||split+1>=t->n)return;
    SpSpan focus={2,split},tail={split+1,t->n};
    if(!sv_no_reference(t,tail))return;
    if(sv_nominal(t,focus)&&sv_finite(s->k,t,tail.a)){
        sv_pair(s,focus,tail);
        return;
    }
    if(SP_IS(t->w[split].k,"that","which")&&sv_nominal(t,focus)&&
       sv_object_gap(s->k,t,tail)){
        sv_pair(s,tail,focus);
        return;
    }
    if(sp_eq(t->w[split].k,"that")&&sv_adjunct(t,focus)&&
       sv_clause(s->k,t,tail))sv_pair(s,tail,focus);
}
/* Fronting is licensed only by a marked boundary and a typed explicit
 * time/place coordinate. Preserve the complete main clause. */
static void sv_fronted(SvContext*s){
    const NrxTokens*t=&s->original->t;size_t comma=SP_ABSENT;
    for(size_t j=1;j<t->n;j++)if(nrx_gap(t,j,",")){
        if(comma!=SP_ABSENT)return;
        comma=j;
    }
    if(comma==SP_ABSENT||comma+1>=t->n)return;
    SpSpan head={0,comma},tail={comma,t->n};
    if(sv_adjunct(t,head)&&sv_clause(s->k,t,tail))sv_pair(s,tail,head);
}
static bool sv_gap_char(const NrxTokens*t,size_t j,char mark){
    if(!j||j>=t->n)return false;
    size_t count=0;
    for(const char*p=t->w[j-1].z;p<t->w[j].a;p++){
        if(*p==mark)count++;
        else if(!isspace((unsigned char)*p))return false;
    }
    return count==1;
}
/* Matched nonrestrictive commas or parentheses. An identifying nominal
 * apposition is removable; an explicit nonrestrictive relative clause
 * can independently project its own finite event with the same actor.
 * A restrictive relative or a mismatched boundary is not removable. */
static void sv_parenthetic(SvContext*s,char open,char close){
    const NrxTokens*t=&s->original->t;
    size_t a=SP_ABSENT,z=SP_ABSENT;
    for(size_t j=1;j<t->n;j++){
        if(a==SP_ABSENT&&sv_gap_char(t,j,open)){a=j;continue;}
        if(a!=SP_ABSENT&&sv_gap_char(t,j,close)){
            if(z!=SP_ABSENT)return;
            z=j;
        }
        else if(sv_gap_char(t,j,open))return;
    }
    if(a==SP_ABSENT||z==SP_ABSENT||z<=a||z>=t->n)return;
    SpSpan subject={0,a},insert={a,z},matrix={z,t->n};
    if(!sv_nominal(t,subject)||!sv_finite(s->k,t,z)||!sv_no_reference(t,matrix))return;
    bool relative=SP_IS(t->w[a].k,"who","which","that")&&
                  a+1<z&&sv_finite(s->k,t,a+1)&&sv_no_reference(t,(SpSpan){a+1,z});
    /* Relative 'that' is restrictive in standard usage; do not
     * reinterpret it as a nonrestrictive independent proposition. */
    if(relative&&sp_eq(t->w[a].k,"that"))return;
    bool nominal=SP_IS(t->w[a].k,"a","an","the")&&sv_nominal(t,insert);
    bool object=sp_eq(t->w[a].k,"which")&&a+1<z&&
                sv_object_gap(s->k,t,(SpSpan){a+1,z});
    bool locative=a+2<z&&SP_IS(t->w[a].k,"in","at","on","inside","outside","near","under","behind","beside")&&
                  sp_eq(t->w[a+1].k,"which")&&sv_clause(s->k,t,(SpSpan){a+2,z})&&sp_locus_span(t,subject);
    if(!relative&&!nominal&&!object&&!locative)return;
    sv_pair(s,subject,matrix);
    if(relative)sv_pair(s,subject,(SpSpan){a+1,z});
    if(object)sv_pair(s,(SpSpan){a+1,z},subject);
    if(locative){
        ChatBuf b={0};
        bool ok=sv_words(&b,t,(SpSpan){a+2,z})&&sv_words(&b,t,(SpSpan){a,a+1})&&sv_words(&b,t,subject);
        sv_project(s,&b,ok);
    }
}
/* Explicit past passive with a named/person agent. 'By' alone is not
 * an agent: time, instruments, omitted actors and ambiguous phrases
 * are not converted. Past do-support preserves the original tense
 * without inventing an inflected form. */
/* The passive syntax already supplies an explicit agent coordinate.
 * Do not require the noun's entire dictionary inventory to share one
 * category synset when all its attested noun senses denote persons.
 * A partially human noun is admissible only if the request explicitly
 * names that same nominal and the alternative is not a tool/location.
 * No lexical class assertion is emitted from this local disambiguation. */
static bool sv_passive_agent(const Knowledge*k,const SpQuery*q,const NrxTokens*t,SpSpan agent){
    if(sp_person_span(k,t,agent))return true;
    if(!k->lexicon)return false;
    SpSpan noun=sp_strip(t,agent);
    if(sp_empty(noun))return false;
    const char*head=t->w[noun.z-1].k;
    LexSenses all={0},human={0};
    if(!lexicon_nominal_senses(k->lexicon,head,LEX_EN,&all)||
       !lexicon_narrow(k->lexicon,head,"person",&human)||
       !all.n||!human.n||all.limited||human.limited)return false;
    if(human.n==all.n)return true;
    SpSpan asked=sp_strip(&q->t,q->subject);
    if(sp_empty(asked)||sp_len(asked)!=sp_len(noun))return false;
    for(size_t j=0;j<sp_len(noun);j++)
        if(!sp_eq(q->t.w[asked.a+j].k,t->w[noun.a+j].k))return false;
    LexSenses tools={0},places={0};
    if(!lexicon_narrow(k->lexicon,head,"instrumentality",&tools)||
       !lexicon_narrow(k->lexicon,head,"location",&places)||
       tools.limited||places.limited||tools.n||places.n)return false;
    return true;
}
static void sv_passive(SvContext*s){
    const NrxTokens*t=&s->original->t;const SpQuery*q=s->q;
    if(q->cop||q->passive||q->progressive||q->modal||q->tense==SP_TENSE_PRESENT||
       q->tense==SP_TENSE_FUTURE)return;
    size_t cop=SP_ABSENT,by=SP_ABSENT;
    for(size_t j=1;j<t->n;j++){
        if(SP_IS(t->w[j].k,"was","were")){
            if(cop!=SP_ABSENT)return;
            cop=j;
        }
        if(sp_eq(t->w[j].k,"by")){
            if(by!=SP_ABSENT)return;
            by=j;
        }
    }
    if(cop==SP_ABSENT||by==SP_ABSENT||by!=cop+2||by+1>=t->n)return;
    SpSpan patient={0,cop},agent={by+1,t->n};
    if(!sv_nominal(t,patient)||!sv_nominal(t,agent)||sp_time_span(t,agent)||
       !sv_passive_agent(s->k,q,t,agent))return;
    /* Resolve the participle against the explicitly queried lemma,
     * not a context-free unique-lemma requirement. */
    LexVerbs verbs={0};LexVerb selected={0};
    if(!lexical_verbs(s->k,t->w[cop+1].k,&verbs)||
       !lexical_select(&verbs,LX_PART,q->lemma,&selected)||!selected.known)return;
    ChatBuf b={0};
    bool ok=sv_words(&b,t,agent)&&sv_text(&b,"did")&&sv_text(&b,selected.lemma)&&sv_words(&b,t,patient);
    sv_project(s,&b,ok);
}
/* Only the same grammatical operation and explicit source anchors
 * may be compared across the document. If any matching clause is
 * outside our supported assertion scope, do not complete a positive
 * proof from this fallback alone. */
static bool sv_predicate_present(const Knowledge*k,const SpQuery*q,const NrxTokens*t){
    if(t->overflow)return true;
    for(size_t j=0;j<t->n;j++)if(sp_predicate_at(k,q,t,j))return true;
    return false;
}
static void sp_source_views_profile(const Knowledge*k,const char*body,const char*question,SpPick*p){
    SpQuery q={0};
    if(!sp_question(k,question,&q)||q.cop||q.modal||q.neg||
       !sv_no_reference(&q.t,(SpSpan){0,q.t.n})||
       !SP_IS(q.t.w[q.start].k,"who","what","which","where","when","how","why","did","does","do","was","were","is","are","has","have","had"))return;
    if(q.want!=SP_POLAR&&q.want!=SP_SUBJECT&&q.want!=SP_OBJECT&&
       q.want!=SP_TIME&&q.want!=SP_PLACE&&q.want!=SP_QUANTITY&&
       q.want!=SP_MANNER&&q.want!=SP_DURATION&&q.want!=SP_CAUSE)return;
    const char*cursor=body;SpClause c={0};size_t count=0;bool uncertain=false;
    while(count++<SP_MAX&&sp_sentence(&cursor,&c)){
        if(!sv_predicate_present(k,&q,&c.t))continue;
        if(!sv_clear(body,&c)){uncertain=true;continue;}
        SvContext s={k,&q,&c,p};
        sv_cleft(&s);
        sv_pseudocleft(&s);
        sv_fronted(&s);
        sv_parenthetic(&s,',',',');
        sv_parenthetic(&s,'(',')');
        sv_passive(&s);
        if(p->failed||p->conflict)break;
    }
    if((uncertain||*cursor)&&p->found)p->conflict=true;
}
bool reading_source_views(const Knowledge*k,const char*body,const char*question,Evidence*out,bool*polar){
    SpPick p={0};
    if(!k||!body||!question||!out||!polar||out->n||
       strlen(body)>CHAT_DOCUMENT_MAX||strlen(question)>CHAT_TEXT_MAX)return true;
    sp_source_views_profile(k,body,question,&p);
    return sp_finish(&p,out,polar);
}
#endif
