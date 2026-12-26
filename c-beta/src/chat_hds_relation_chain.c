/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_meaning.h"
#include "chat_exp_extract_private.h"

/* A natural-language description can be a scoped relation request, not an
 * entity label. Resolve each inner operation against the same immutable
 * meaning graph, retaining its original proof before substituting the bound
 * operand. Never select among competing referents or erase a constraint. */
#define RC_DEPTH 5u
#define RC_LIMIT 32u
bool reading_exp5_wh_attribute(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_extract_description(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_relation_nominal(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);

typedef struct {char *v,*proof;bool polar,conflict,failed;} RcResult;
static void rc_clear(RcResult*r){free(r->v);free(r->proof);*r=(RcResult){0};}
static bool rc_valid(const HmGraph*g,const Evidence*e){
    return e->n==1&&e->e[0].value&&*e->e[0].value&&hm_source_valid(g->body,e->e[0].document);
}
static bool rc_take(RcResult*r,const HmGraph*g,const char*v,const char*p,bool polar){
    if(!v||!*v||!hm_source_valid(g->body,p))return true;
    if(r->v){if(r->polar!=polar||!hm_same(r->v,v))r->conflict=true;return true;}
    r->v=chat_dup(v);r->proof=chat_dup(p);r->polar=polar;
    if(!r->v||!r->proof)r->failed=true;
    return !r->failed;
}
static bool rc_from_evidence(RcResult*r,const HmGraph*g,Evidence*e,bool polar,bool conflict){
    if(conflict||e->n>1){r->conflict=true;return true;}
    return !rc_valid(g,e)||rc_take(r,g,e->e[0].value,e->e[0].document,polar);
}
/* A property projection must not respond with the very same relational
 * description used to ask for its value. An identity closure may contain
 * such a circular alias (owner of bicycle = owner of bicycle), which is
 * useful as an identity view but is not an informative field value. */
static bool rc_field_atom(const Knowledge*k,const HmGraph*g,const char*q,RcResult*r){
    HmRequests requests={0};bool ok=hm_nominal_surface_request(k,q,&requests);
    if(!ok){hm_requests_free(&requests);return false;}
    for(size_t i=0;i<requests.n&&ok&&!r->conflict;i++){
        const HmRequest*x=requests.v+i;
        if(x->polar||x->ask!=HM_OBJECT||x->frame.relation!=HM_PROPERTY||!x->frame.role[HM_SUBJECT])continue;
        bool denied=false;RcResult candidate={0};
        for(size_t j=0;j<g->n&&ok&&!candidate.conflict;j++){
            const HmFrame*f=g->v+j;
            if(f->relation!=HM_PROPERTY||f->scope!=HM_ASSERT||f->modal||f->qualifier||f->tense!=x->frame.tense||
               !chat_equal(f->predicate,x->frame.predicate)||!hm_same(f->role[HM_SUBJECT],x->frame.role[HM_SUBJECT])||!f->role[HM_OBJECT])continue;
            char*owner=NULL,*field=NULL;bool circular=false;
            if(hm_nominal_split(f->role[HM_OBJECT],&owner,&field))
                circular=hm_same(owner,f->role[HM_SUBJECT])&&chat_equal(kb_alias(k,"relation",field),f->predicate);
            free(owner);free(field);if(circular)continue;
            if(f->negative){denied=true;continue;}
            ok=rc_take(&candidate,g,f->role[HM_OBJECT],f->source,false);
        }
        if(candidate.conflict||(candidate.v&&denied))r->conflict=true;
        else if(candidate.v)ok=rc_take(r,g,candidate.v,candidate.proof,false);
        rc_clear(&candidate);
    }
    hm_requests_free(&requests);return ok;
}
static bool rc_atom(const Knowledge*k,const HmGraph*g,const char*q,RcResult*r){
    bool field_ok=rc_field_atom(k,g,q,r);
    if(!field_ok||r->v||r->conflict)return field_ok;
    HmRequests requests={0};Evidence e={0};bool p=false,c=false;
    bool ok=hm_retrieval_requests(k,q,&requests);
    if(ok&&!requests.n)ok=hm_request_docgraph(k,NULL,q,&requests);
    if(ok)ok=hm_nominal_requests(k,&requests)&&hm_project_requests(k,g,&requests,&e,&p,&c);
    if(ok)ok=rc_from_evidence(r,g,&e,p,c);
    evidence_free(&e);
    if(ok&&!r->v&&!r->conflict&&!requests.limited){
        HmRequests alt={0};ok=hm_paraphrase_requests(k,g,&requests,&alt)&&hm_query_projection_requests(k,&requests,&alt);
        if(ok)ok=hm_project_requests(k,g,&alt,&e,&p,&c)&&rc_from_evidence(r,g,&e,p,c);
        evidence_free(&e);hm_requests_free(&alt);
    }
    hm_requests_free(&requests);
    /* A positional passive participle is equivalent to an explicit
       locative copula, but not to residence, employment or ownership. */
    if(ok&&!r->v&&!r->conflict){
        NrxTokens t=nrx_tokenize(q,q+strlen(q));
        if(t.n>3&&nrx_eq(&t,0,"where")&&nrx_cop(t.w[1].k)&&NRX_IS(t.w[t.n-1].k,"located","situated")){
            ChatBuf loc={0};ok=cb_addn(&loc,t.w[0].a,(size_t)(t.w[t.n-2].z-t.w[0].a))&&cb_add(&loc,"?");
            if(ok)ok=rc_atom(k,g,loc.s,r);
            free(loc.s);
        }
    }
    /* Declared nominal/description operators still produce source proof when
       a syntactic observation of the property frame was incomplete. */
    if(ok&&!r->v&&!r->conflict){
        ok=reading_exp5_wh_attribute(k,g->body,NULL,q,&e,&p);
        if(ok&&!e.n)ok=reading_next_relation_nominal(k,g->body,NULL,q,&e,&p);
        if(ok&&!e.n)ok=reading_exp_extract_description(k,g->body,NULL,q,&e,&p);
        if(ok)ok=rc_from_evidence(r,g,&e,p,false);
        evidence_free(&e);
    }
    return ok;
}
static bool rc_join(RcResult*r,const HmGraph*g,const RcResult*a,const RcResult*b,const char*additional){
    if(a->conflict||b->conflict){r->conflict=true;return true;}
    if(!a->v||a->polar||!b->v)return true;
    ChatBuf proof={0};bool ok=cb_add(&proof,a->proof);
    if(ok&&additional&&*additional&&!strstr(a->proof,additional))ok=cb_add(&proof,"\n")&&cb_add(&proof,additional);
    if(ok&&!strstr(proof.s,b->proof))ok=cb_add(&proof,"\n")&&cb_add(&proof,b->proof);
    if(ok)ok=rc_take(r,g,b->v,proof.s,b->polar);
    free(proof.s);return ok;
}
static bool rc_plain(const NrxTokens*t){
    if(t->overflow||!t->n||t->n>=NRX_CAP)return false;
    for(size_t j=0;j<t->n;j++){
        const char*s=t->w[j].k;
        if(NRX_IS(s,"if","unless","whether","either","neither","or","perhaps","maybe","possibly","probably","apparently","allegedly","said","says","thought","claimed","supposed"))return false;
        if(j&&nrx_gap(t,j,";:\"[]()!?"))return false;
    }
    return true;
}
static bool rc_identity(const char*v){
    if(!v||strlen(v)>192||strpbrk(v,"\n\r,;:!?()[]\""))return false;
    NrxTokens t=nrx_tokenize(v,v+strlen(v));
    if(!rc_plain(&t)||t.n>12||!nrx_np(&t,(NrxSpan){0,t.n}))return false;
    if(NRX_IS(t.w[0].k,"a","an","he","she","it","they","him","her","them","we","i","you","someone","something","this","that","these","those","his","her","its","their","my","your","our","there","here"))return false;
    /* A bare common noun does not identify a particular participant. */
    return t.w[0].name||nrx_eq(&t,0,"the");
}
static bool rc_property(const Knowledge*k,const NrxTokens*t,NrxSpan s){
    if(!ex_span(s)||s.z-s.a>7||!nrx_np(t,s))return false;
    s=nrx_strip(t,s);if(!ex_span(s))return false;
    for(size_t j=s.a;j<s.z;j++)if(nrx_prep(t->w[j].k)||ex_pronoun(t->w[j].k)||nrx_aux(t->w[j].k)||nrx_conj(t->w[j].k))return false;
    LexSenses n={0};const char*w=t->w[s.z-1].k;
    return k->lexicon&&lexicon_nominal_senses(k->lexicon,w,LEX_EN,&n)&&n.n&&!n.limited;
}
static char*rc_text(const NrxTokens*t,size_t a,size_t z){
    if(a>=z||z>t->n)return NULL;
    return chat_slice(t->w[a].a,(size_t)(t->w[z-1].z-t->w[a].a));
}
static char*rc_render(const char*wh,const char*cop,const char*field,const char*owner){
    ChatBuf b={0};bool ok=cb_fmt(&b,"%s %s the %s of %s?",wh,cop,field,owner);
    if(!ok){free(b.s);return NULL;}return cb_take(&b);
}
static bool rc_chain(const Knowledge*k,const HmGraph*g,const char*q,unsigned depth,RcResult*r);
/* Right-associated definite nominal descriptions: the age of the daughter
 * of X. The relation noun and its operand are both retained at each hop. */
static bool rc_nested_of(const Knowledge*k,const HmGraph*g,const NrxTokens*t,unsigned depth,RcResult*r){
    if(t->n<8||!NRX_IS(t->w[0].k,"what","who","which")||!NRX_IS(t->w[1].k,"is","was","are","were")||!nrx_eq(t,2,"the"))return true;
    bool ok=true;unsigned tried=0;
    for(size_t j=4;j+4<t->n&&ok&&!r->conflict&&tried<RC_LIMIT;j++){
        if(!nrx_eq(t,j,"of")||!nrx_eq(t,j+1,"the")||!rc_property(k,t,(NrxSpan){3,j}))continue;
        bool nested=false;
        for(size_t z=j+3;z+1<t->n;z++)if(nrx_eq(t,z,"of")&&rc_property(k,t,(NrxSpan){j+2,z}))nested=true;
        if(!nested)continue;
        tried++;
        char *field=rc_text(t,3,j),*rest=rc_text(t,j+1,t->n);ChatBuf in={0};
        if(!field||!rest||!cb_fmt(&in,"What %s %s?",t->w[1].k,rest)){free(field);free(rest);free(in.s);return false;}
        RcResult a={0},b={0};ok=rc_chain(k,g,in.s,depth+1,&a);
        if(ok&&a.conflict)r->conflict=true;
        if(ok&&!a.conflict&&rc_identity(a.v)){
            char *outer=rc_render(t->w[0].k,t->w[1].k,field,a.v);
            ok=outer&&rc_atom(k,g,outer,&b)&&rc_join(r,g,&a,&b,NULL);free(outer);
        }
        rc_clear(&a);rc_clear(&b);free(field);free(rest);free(in.s);
    }
    return ok;
}
static bool rc_gen(const NrxWord*w){size_t n=strlen(w->k);return n>2&&!strcmp(w->k+n-2,"'s");}
/* Multiple possessives are the same typed chain, not a concatenated name.
 * The first segment may be multiword, later field nouns may be multiword. */
static bool rc_nested_gen(const Knowledge*k,const HmGraph*g,const NrxTokens*t,unsigned depth,RcResult*r){
    if(t->n<5||!NRX_IS(t->w[0].k,"what","who")||!NRX_IS(t->w[1].k,"is","was","are","were"))return true;
    size_t cut[RC_DEPTH+1],n=0;
    for(size_t j=2;j+1<t->n;j++)if(rc_gen(t->w+j)){if(n==RC_DEPTH)return true;cut[n++]=j;}
    if(n<2)return true;
    char *owner=chat_slice(t->w[2].a,(size_t)(t->w[cut[0]].z-t->w[2].a)-2);
    if(!owner)return false;
    if(!rc_identity(owner)){free(owner);return true;}
    RcResult previous={0};bool ok=true;
    for(size_t j=1;j<=n&&ok&&!r->conflict;j++){
        size_t start=cut[j-1]+1,end=j<n?cut[j]+1:t->n;
        if(start>=end){break;}
        NrxTokens copy=*t;
        if(j<n){size_t len=strlen(copy.w[end-1].k);copy.w[end-1].k[len-2]=0;copy.w[end-1].z-=2;}
        if(!rc_property(k,&copy,(NrxSpan){start,end}))break;
        char*field=rc_text(&copy,start,end);char*sub=field?rc_render(j==n?t->w[0].k:"what",t->w[1].k,field,owner):NULL;
        free(field);if(!sub){ok=false;break;}
        RcResult x={0};ok=rc_atom(k,g,sub,&x);free(sub);
        if(ok&&x.conflict)r->conflict=true;
        if(!ok||!x.v||x.conflict||(j<n&&!rc_identity(x.v))){rc_clear(&x);break;}
        if(j==1) {previous=x;x=(RcResult){0};}
        else {RcResult combined={0};ok=rc_join(&combined,g,&previous,&x,NULL);rc_clear(&previous);previous=combined;rc_clear(&x);}
        if(!ok||!previous.v)break;
        if(j==n){ok=rc_take(r,g,previous.v,previous.proof,previous.polar);break;}
        free(owner);owner=chat_dup(previous.v);if(!owner)ok=false;
    }
    rc_clear(&previous);free(owner);(void)depth;return ok;
}
static bool rc_chain(const Knowledge*k,const HmGraph*g,const char*q,unsigned depth,RcResult*r){
    if(depth>=RC_DEPTH)return true;
    NrxTokens t=nrx_tokenize(q,q+strlen(q));if(!rc_plain(&t))return true;
    bool ok=rc_nested_of(k,g,&t,depth,r);
    if(ok&&!r->v&&!r->conflict)ok=rc_nested_gen(k,g,&t,depth,r);
    if(ok&&!r->v&&!r->conflict)ok=rc_atom(k,g,q,r);
    return ok;
}
/* Type observation for a relative-clause binding. A proper name alone is
 * not proof of a profession, gender, kind, or property. */
static bool rc_class(const Knowledge*k,const HmGraph*g,const char*entity,const char*type,const char**proof){
    *proof=NULL;
    if(hm_same(entity,type))return true;
    NrxTokens v=nrx_tokenize(entity,entity+strlen(entity));
    NrxTokens c=nrx_tokenize(type,type+strlen(type));
    if(!v.n||!c.n)return false;
    if(c.n==1&&lexical_noun_equal(v.w[v.n-1].k,c.w[0].k)&&!v.w[0].name)return true;
    bool denied=false;const char*found=NULL;
    for(size_t i=0;i<g->n;i++){
        const HmFrame*f=g->v+i;
        if(f->scope!=HM_ASSERT||f->modal||f->qualifier||f->speech||!hm_same(f->role[HM_SUBJECT],entity)||!f->role[HM_OBJECT])continue;
        if(f->relation!=HM_CLASS&&!(f->relation==HM_PREDICATE&&chat_equal(f->predicate,"be")))continue;
        bool match=hm_same(f->role[HM_OBJECT],type);
        const char*x=f->role[HM_OBJECT];NrxTokens z=nrx_tokenize(x,x+strlen(x));
        if(!match&&c.n==1&&z.n>0&&nrx_np(&z,(NrxSpan){0,z.n})){
            LexClassResult res=LEX_UNOBSERVED;
            match=lexical_noun_equal(z.w[z.n-1].k,c.w[0].k)||
               (k->lexicon&&lexicon_classify(k->lexicon,z.w[z.n-1].k,c.w[0].k,&res,NULL)&&res==LEX_CONFIRMED);
        }
        if(match){if(f->negative)denied=true;else if(hm_source_valid(g->body,f->source))found=f->source;}
    }
    if(found&&!denied){*proof=found;return true;}
    return false;
}
static bool rc_verb(const Knowledge*k,const NrxTokens*t,size_t j,unsigned forms){
    return j<t->n&&!t->w[j].name&&(nrx_aux(t->w[j].k)||lexical_verb_known(k,t->w[j].k,forms));
}
static char*rc_relative_inner(const Knowledge*k,const NrxTokens*t,size_t a,size_t z,bool person){
    if(a>=z||z-a>24)return NULL;
    ChatBuf b={0};bool ok=true;
    if(rc_verb(k,t,a,LX_PAST|LX_THIRD)){
        char*rel=rc_text(t,a,z);ok=rel&&cb_fmt(&b,"%s %s?",person?"Who":"What",rel);free(rel);
    }else{
        /* A relative object gap: the item that Ada bought. Observe the
           finite verb and preserve its subject and remaining adjuncts. */
        size_t verb=SIZE_MAX;char lemma[80]={0};const char*aux=NULL;
        for(size_t j=a+1;j<z;j++)if(nrx_np(t,(NrxSpan){a,j})){
            if(nrx_lemma(k,t,j,LX_PAST,lemma)){verb=j;aux="did";break;}
            if(nrx_lemma(k,t,j,LX_THIRD,lemma)){verb=j;aux="does";break;}
        }
        if(verb==SIZE_MAX)return NULL;
        /* An existing direct object is not an object gap. */
        if(verb+1<z&&!nrx_prep(t->w[verb+1].k)&&!ex_adverb(t->w[verb+1].k))return NULL;
        char*actor=rc_text(t,a,verb),*tail=verb+1<z?rc_text(t,verb+1,z):NULL;
        ok=actor&&cb_fmt(&b,"%s %s %s %s%s%s?",person?"Whom":"What",aux,actor,lemma,tail?" ":"",tail?tail:"");free(actor);free(tail);
    }
    if(!ok){free(b.s);return NULL;}return cb_take(&b);
}
static bool rc_relative(const Knowledge*k,const HmGraph*g,const NrxTokens*t,RcResult*r){
    if(t->n<7||!NRX_IS(t->w[0].k,"what","where","when","why","how","who","which","is","was","are","were","did","does","do"))return true;
    bool ok=true;unsigned attempts=0;
    for(size_t head=1;head+4<t->n&&ok&&!r->conflict;head++){
        if(!nrx_eq(t,head,"the"))continue;
        for(size_t rel=head+2;rel<head+8&&rel+2<t->n&&ok&&!r->conflict;rel++){
            if(!NRX_IS(t->w[rel].k,"who","whom","that","which")||!rc_property(k,t,(NrxSpan){head+1,rel}))continue;
            char*type=rc_text(t,head+1,rel);if(!type)return false;
            for(size_t end=rel+2;end<t->n&&ok&&!r->conflict&&attempts<RC_LIMIT;end++){
                if(!rc_verb(k,t,end,LX_BASE|LX_THIRD|LX_PAST))continue;
                attempts++;
                char*inner=rc_relative_inner(k,t,rel+1,end,NRX_IS(t->w[rel].k,"who","whom"));
                if(!inner)continue;
                RcResult a={0},b={0};ok=rc_atom(k,g,inner,&a);free(inner);
                /* An ambiguous inner referent must not be narrowed by a
                   speculative outer predicate. */
                if(ok&&a.conflict){rc_clear(&a);continue;}
                const char*class_proof=NULL;
                if(ok&&rc_identity(a.v)&&rc_class(k,g,a.v,type,&class_proof)){
                    ChatBuf outer={0};const char*start=t->w[0].a,*finish=t->w[t->n-1].z;
                    ok=cb_addn(&outer,start,(size_t)(t->w[head].a-start))&&cb_add(&outer,a.v)&&cb_add(&outer," ")&&cb_addn(&outer,t->w[end].a,(size_t)(finish-t->w[end].a))&&cb_add(&outer,"?");
                    if(ok)ok=rc_atom(k,g,outer.s,&b)&&rc_join(r,g,&a,&b,class_proof);
                    free(outer.s);
                }
                rc_clear(&a);rc_clear(&b);
            }
            free(type);
        }
    }
    return ok;
}
bool hm_relation_chain_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar){
    if(!k||!g||!g->body||!q||!out||!polar||out->n)return false;
    *polar=false;if(g->limited||!chat_is_english(q))return true;
    NrxTokens t=nrx_tokenize(q,q+strlen(q));if(!rc_plain(&t))return true;
    RcResult r={0};bool ok=rc_nested_of(k,g,&t,0,&r);
    if(ok&&!r.v&&!r.conflict)ok=rc_nested_gen(k,g,&t,0,&r);
    if(ok&&!r.v&&!r.conflict)ok=rc_relative(k,g,&t,&r);
    if(ok&&r.v&&!r.conflict&&!r.failed){*polar=r.polar;ok=evidence_add(out,r.v,"提示資料（関係要求の合成・同一主体束縛）",r.proof,"hds-relation-chain-v1");}
    rc_clear(&r);return ok;
}
