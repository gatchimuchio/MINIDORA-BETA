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

/* A predicate has participant coordinates, independently of the grammatical
 * position in which they are expressed. These finite lexical constructions
 * are not bag-of-words matches: a directional, nominal, active or passive
 * expression maps to one relation, with an explicit argument orientation,
 * temporal semantics, and entailment strength. This recovers a relation
 * omitted by a surface graph without editing its immutable source. */
typedef enum {
 SM_EMPLOY,SM_RESIDE,SM_ORIGIN,SM_GRADUATE,SM_WRITE,SM_INVENT,SM_FOUND,
 SM_OWN,SM_MANUFACTURE,SM_SUPPLY,SM_CAPTAIN,SM_MEMBER,SM_BIRTH,SM_MARRY,
 SM_TRIBUTARY,SM_CAPITAL,SM_PROFESSION,SM_CAUSE,SM_DESTINATION,SM_COMPRISE,
 SM_SPECIALTY,SM_SKILL,SM_ADJACENT,SM_WEST,SM_NORTH,SM_ABOVE,SM_HEIGHT,
 SM_SIZE,SM_WIDTH,SM_LENGTH,SM_DEPTH,SM_AGE,SM_WEIGHT,SM_PRICE,
 SM_MATERIAL,SM_TEACH,SM_STUDENT,SM_INHABIT,SM_OPERATE,SM_HEADQUARTERS,
 SM_PARENT,SM_MOTHER,SM_FATHER,SM_CHILD,SM_CEO,SM_DIRECT,SM_DESIGN,
 SM_ILLUSTRATE,SM_TRANSLATE,SM_COMPOSE,SM_PHOTOGRAPH,SM_NAMEAFTER,
 SM_HUSBAND,SM_WIFE,SM_ORGANIZE,SM_SPONSOR,SM_DONATE,SM_MENTOR,SM_BORDER,SM_PART,
 SM_CONTAIN,SM_SOURCE,SM_PREDECESSOR,SM_SUCCESSOR
} SmRelation;
enum {SM_COP,SM_VERB,SM_PASS};
enum {SM_NOW=1,SM_PAST=2,SM_EVER=3};
enum {SM_SRC=1,SM_ASK=2,SM_BOTH=3};
enum {SM_PLACE=1,SM_ACTOR=2,SM_THING=4};
typedef struct {
 SmRelation id; unsigned mode,rev,level,use,event;
 const char*words;
} SmPattern;
#define SC(id,rev,level,event,s) {SM_##id,SM_COP,rev,level,SM_BOTH,event,s}
#define SV(id,rev,level,event,s) {SM_##id,SM_VERB,rev,level,SM_BOTH,event,s}
#define SP(id,rev,level,event,s) {SM_##id,SM_PASS,rev,level,SM_BOTH,event,s}
#define SQ(id,mode,rev,level,event,s) {SM_##id,SM_##mode,rev,level,SM_ASK,event,s}
#define SS(id,mode,rev,level,event,s) {SM_##id,SM_##mode,rev,level,SM_SRC,event,s}
static const SmPattern sm_patterns[]={
 SC(EMPLOY,0,2,0,"employee of"),SC(EMPLOY,0,1,0,"staff member of"),
 SP(EMPLOY,0,2,0,"employ by"),SV(EMPLOY,1,2,0,"employ"),
 SV(EMPLOY,0,1,0,"work for"),
 SC(RESIDE,0,1,0,"resident of"),SV(RESIDE,0,1,0,"reside in"),
 SV(RESIDE,0,1,0,"live in"),SV(RESIDE,0,1,0,"reside at"),SV(RESIDE,0,1,0,"live at"),
 SC(ORIGIN,0,2,0,"native of"),SC(ORIGIN,0,1,0,"from"),SV(ORIGIN,0,1,0,"come from"),
 SC(GRADUATE,0,1,1,"graduate of"),SV(GRADUATE,0,1,0,"graduate from"),SP(GRADUATE,0,1,0,"graduate from"),
 SC(WRITE,0,1,1,"author of"),SC(WRITE,0,1,1,"writer of"),SV(WRITE,0,1,0,"write"),SP(WRITE,1,1,0,"write by"),
 SC(INVENT,0,1,1,"inventor of"),SV(INVENT,0,1,0,"invent"),SP(INVENT,1,1,0,"invent by"),
 SC(FOUND,0,1,1,"founder of"),SV(FOUND,0,1,0,"found"),SP(FOUND,1,1,0,"found by"),
 SC(OWN,0,1,0,"owner of"),SV(OWN,0,1,0,"own"),SP(OWN,1,1,0,"own by"),
 SC(MANUFACTURE,0,1,0,"manufacturer of"),SV(MANUFACTURE,0,1,0,"manufacture"),SP(MANUFACTURE,1,1,0,"manufacture by"),
 SC(SUPPLY,0,1,0,"supplier of"),SV(SUPPLY,0,1,0,"supply"),SP(SUPPLY,1,1,0,"supply by"),
 SC(CAPTAIN,0,1,0,"captain of"),SV(CAPTAIN,0,1,0,"captain"),
 SC(MEMBER,0,1,0,"member of"),SQ(MEMBER,VERB,0,1,0,"belong to"),
 SP(BIRTH,0,1,0,"bear in"),SC(BIRTH,0,1,0,"born in"),SC(BIRTH,0,1,0,"born at"),SC(BIRTH,1,1,1,"birthplace of"),SC(BIRTH,1,1,1,"place of birth of"),
 SC(WIFE,0,1,0,"wife of"),SC(HUSBAND,0,1,0,"husband of"),SC(MARRY,0,1,0,"spouse of"),
 SP(MARRY,0,1,0,"marry to"),SC(MARRY,0,1,0,"married to"),
 SC(TRIBUTARY,0,2,0,"tributary of"),SV(TRIBUTARY,0,1,0,"flow into"),
 SC(CAPITAL,0,1,0,"capital of"),SC(CAPITAL,0,2,0,"capital city of"),
 SV(PROFESSION,0,1,0,"work as"),SV(PROFESSION,0,2,0,"earn a living as"),
 SV(PROFESSION,0,2,0,"earn his living as"),SV(PROFESSION,0,2,0,"earn her living as"),
 SV(PROFESSION,0,2,0,"earn their living as"),
 SC(CAUSE,0,1,0,"cause of"),SV(CAUSE,0,1,0,"cause"),SP(CAUSE,1,1,0,"cause by"),
 SC(DESTINATION,0,1,0,"bound for"),SC(DESTINATION,0,1,0,"headed for"),SC(DESTINATION,0,1,0,"headed to"),
 SC(DESTINATION,0,1,0,"heading for"),SC(DESTINATION,0,1,0,"heading to"),
 SV(DESTINATION,0,1,0,"head for"),SV(DESTINATION,0,1,0,"head to"),
 SV(COMPRISE,0,1,0,"consist of"),SC(COMPRISE,0,1,0,"made up of"),SC(COMPRISE,0,1,0,"composed of"),
 SV(COMPRISE,1,1,0,"make up"),SV(COMPRISE,0,1,0,"comprise"),
 SV(SPECIALTY,0,1,0,"specialize in"),SV(SPECIALTY,0,1,0,"specialise in"),SC(SPECIALTY,1,1,0,"specialty of"),
 SV(SKILL,0,2,0,"excel at"),SC(SKILL,0,1,0,"good at"),SC(SKILL,0,2,0,"excellent at"),
 SV(ADJACENT,0,1,0,"adjoin"),SC(ADJACENT,0,1,0,"adjacent to"),SC(ADJACENT,0,1,0,"next to"),
 SC(WEST,0,1,0,"west of"),SC(WEST,0,1,0,"situated west of"),SC(WEST,0,1,0,"located west of"),SV(WEST,0,1,0,"lie west of"),
 SC(WEST,1,1,0,"east of"),SC(WEST,1,1,0,"situated east of"),SC(WEST,1,1,0,"located east of"),SV(WEST,1,1,0,"lie east of"),
 SC(NORTH,0,1,0,"north of"),SC(NORTH,0,1,0,"situated north of"),SC(NORTH,0,1,0,"located north of"),SV(NORTH,0,1,0,"lie north of"),
 SC(NORTH,1,1,0,"south of"),SC(NORTH,1,1,0,"situated south of"),SC(NORTH,1,1,0,"located south of"),SV(NORTH,1,1,0,"lie south of"),
 SC(ABOVE,0,1,0,"above"),SC(ABOVE,1,1,0,"below"),SC(ABOVE,1,1,0,"beneath"),
 SC(HEIGHT,0,1,0,"taller than"),SC(HEIGHT,1,1,0,"shorter than"),SS(HEIGHT,COP,0,1,0,"twice the height of"),
 SC(SIZE,0,1,0,"larger than"),SC(SIZE,0,1,0,"bigger than"),SC(SIZE,1,1,0,"smaller than"),SS(SIZE,COP,0,1,0,"twice the size of"),
 SC(WIDTH,0,1,0,"wider than"),SC(WIDTH,1,1,0,"narrower than"),SS(WIDTH,COP,0,1,0,"twice the width of"),
 SC(LENGTH,0,1,0,"longer than"),SC(LENGTH,1,1,0,"shorter in length than"),SS(LENGTH,COP,0,1,0,"twice the length of"),
 SC(DEPTH,0,1,0,"deeper than"),SC(DEPTH,1,1,0,"shallower than"),
 SC(AGE,0,1,0,"older than"),SC(AGE,1,1,0,"younger than"),
 SC(WEIGHT,0,1,0,"heavier than"),SC(WEIGHT,1,1,0,"lighter than"),SS(WEIGHT,COP,0,1,0,"twice the weight of"),
 SC(PRICE,0,1,0,"more expensive than"),SC(PRICE,1,1,0,"cheaper than"),SC(PRICE,1,1,0,"less expensive than"),
 SP(MATERIAL,0,1,0,"make from"),SP(MATERIAL,1,2,0,"fashion into"),
 SP(MATERIAL,0,2,0,"fashion from"),
 SC(TEACH,0,1,0,"teacher of"),SV(TEACH,0,1,0,"teach"),SP(TEACH,1,1,0,"teach by"),
 SV(STUDENT,0,1,0,"study under"),
 SV(INHABIT,0,1,0,"inhabit"),SP(INHABIT,1,1,0,"inhabit by"),
 SC(OPERATE,0,1,0,"operator of"),SV(OPERATE,0,1,0,"operate"),SP(OPERATE,1,1,0,"operate by"),
 SC(HEADQUARTERS,0,1,0,"headquartered in"),SC(HEADQUARTERS,0,1,0,"headquartered at"),SC(HEADQUARTERS,1,1,0,"headquarters of"),
 SC(PARENT,0,1,0,"parent of"),SC(PARENT,1,1,0,"child of"),
 SC(MOTHER,0,1,0,"mother of"),SC(FATHER,0,1,0,"father of"),
 SC(CHILD,0,1,0,"son of"),SC(CHILD,0,1,0,"daughter of"),
 SC(CEO,0,1,0,"ceo of"),SC(CEO,0,1,0,"chief executive officer of"),
 SC(DIRECT,0,1,0,"director of"),SV(DIRECT,0,2,0,"direct"),SP(DIRECT,1,2,0,"direct by"),
 SC(DESIGN,0,1,1,"designer of"),SV(DESIGN,0,1,0,"design"),SP(DESIGN,1,1,0,"design by"),
 SC(ILLUSTRATE,0,1,1,"illustrator of"),SV(ILLUSTRATE,0,1,0,"illustrate"),SP(ILLUSTRATE,1,1,0,"illustrate by"),
 SC(TRANSLATE,0,1,1,"translator of"),SV(TRANSLATE,0,1,0,"translate"),SP(TRANSLATE,1,1,0,"translate by"),
 SC(COMPOSE,0,1,1,"composer of"),SV(COMPOSE,0,1,0,"compose"),SP(COMPOSE,1,1,0,"compose by"),
 SC(PHOTOGRAPH,0,1,1,"photographer of"),SV(PHOTOGRAPH,0,1,0,"photograph"),SP(PHOTOGRAPH,1,1,0,"photograph by"),
 SP(NAMEAFTER,0,1,0,"name after"),SP(NAMEAFTER,0,1,0,"call after"),
 SC(ORGANIZE,0,1,1,"organizer of"),SV(ORGANIZE,0,1,0,"organize"),SP(ORGANIZE,1,1,0,"organize by"),
 SC(SPONSOR,0,1,0,"sponsor of"),SV(SPONSOR,0,1,0,"sponsor"),SP(SPONSOR,1,1,0,"sponsor by"),
 SC(DONATE,0,1,1,"donor of"),SV(DONATE,0,1,0,"donate"),SP(DONATE,1,1,0,"donate by"),
 SC(MENTOR,0,1,0,"mentor of"),SV(MENTOR,0,1,0,"mentor"),SP(MENTOR,1,1,0,"mentor by"),
 SV(BORDER,0,1,0,"border"),SC(BORDER,0,1,0,"bordering"),
 SC(PART,0,1,0,"part of"),SC(PART,0,1,0,"component of"),
 SV(CONTAIN,0,1,0,"contain"),SP(CONTAIN,1,1,0,"contain in"),
 SC(SOURCE,0,1,0,"source of"),SV(SOURCE,1,1,0,"originate from"),
 SC(PREDECESSOR,0,1,0,"predecessor of"),SC(PREDECESSOR,1,1,0,"successor of"),
 SV(SUCCESSOR,0,1,0,"succeed"),SV(SUCCESSOR,1,1,0,"precede")
};
#undef SC
#undef SV
#undef SP
#undef SQ
#undef SS
/* Field forms describe the same pair, but name the bound participant in a
 * genitive or of-phrase, rather than a sentence-subject role. */
typedef struct {SmRelation id;unsigned bound,level,event;const char*field;} SmField;
static const SmField sm_fields[]={
 {SM_EMPLOY,0,2,0,"employer"},{SM_RESIDE,0,1,0,"residence"},
 {SM_ORIGIN,0,1,0,"place of origin"},
 {SM_WRITE,1,1,1,"author"},{SM_WRITE,1,1,1,"writer"},
 {SM_INVENT,1,1,1,"inventor"},{SM_FOUND,1,1,1,"founder"},
 {SM_OWN,1,1,0,"owner"},{SM_MANUFACTURE,1,1,0,"manufacturer"},
 {SM_SUPPLY,1,1,0,"supplier"},{SM_CAPTAIN,1,1,0,"captain"},
 {SM_BIRTH,0,1,1,"birthplace"},{SM_BIRTH,0,1,1,"place of birth"},
 {SM_MARRY,0,1,0,"spouse"},{SM_WIFE,1,1,0,"wife"},{SM_HUSBAND,1,1,0,"husband"},{SM_CAPITAL,1,1,0,"capital"},
 {SM_CAPITAL,1,2,0,"capital city"},{SM_PROFESSION,0,2,0,"profession"},
 {SM_PROFESSION,0,2,0,"occupation"},{SM_CAUSE,1,1,0,"cause"},
 {SM_DESTINATION,0,1,0,"destination"},{SM_SPECIALTY,0,1,0,"specialty"},
 {SM_SPECIALTY,0,1,0,"speciality"},{SM_HEADQUARTERS,0,1,0,"headquarters"},
 {SM_MOTHER,1,1,0,"mother"},{SM_FATHER,1,1,0,"father"},
 {SM_CEO,1,1,0,"ceo"},{SM_CEO,1,1,0,"chief executive officer"},
 {SM_DIRECT,1,1,0,"director"},{SM_DESIGN,1,1,1,"designer"},
 {SM_ILLUSTRATE,1,1,1,"illustrator"},{SM_TRANSLATE,1,1,1,"translator"},
 {SM_COMPOSE,1,1,1,"composer"},{SM_PHOTOGRAPH,1,1,1,"photographer"},
 {SM_ORGANIZE,1,1,1,"organizer"},{SM_SPONSOR,1,1,0,"sponsor"},
 {SM_DONATE,1,1,1,"donor"},{SM_MENTOR,1,1,0,"mentor"}
};
typedef struct {const char*a,*z;} SmValue;
typedef struct {SmRelation id;unsigned gap,level,tense,kind;SmValue known,type;} SmRequest;
typedef struct {SmRelation id;unsigned level,tense;bool negative;SmValue side[2],proof;} SmFact;
typedef struct {SmRequest v[24];size_t n;bool limited;} SmRequests;
typedef struct {SmFact v[96];size_t n;bool limited;bool wanted[SM_SUCCESSOR+1];} SmFacts;
static bool sm_present(SmValue v){return v.a&&v.z>v.a;}
static SmValue sm_span(const NrxTokens*t,size_t a,size_t z){return a<z&&z<=t->n?(SmValue){t->w[a].a,t->w[z-1].z}:(SmValue){0};}
static bool sm_same(SmValue a,SmValue b){
 if(!sm_present(a)||!sm_present(b))return false;
 NrxTokens x=nrx_tokenize(a.a,a.z),y=nrx_tokenize(b.a,b.z);
 return !x.overflow&&!y.overflow&&nrx_same(&x,(NrxSpan){0,x.n},&y,(NrxSpan){0,y.n});
}
static unsigned sm_cop(const char*s){
 return NRX_IS(s,"was","were")?SM_PAST:NRX_IS(s,"am","is","are")?SM_NOW:0;
}
static unsigned sm_do(const char*s){return !strcmp(s,"did")?SM_PAST:NRX_IS(s,"do","does")?SM_NOW:0;}
static bool sm_negative(const char*s){return NRX_IS(s,"not","never");}
static bool sm_safe(const NrxTokens*t,bool source){
 if(t->overflow||!t->n||t->n>55)return false;
 for(size_t j=0;j<t->n;j++){
  const char*s=t->w[j].k;
  if((ex_risk(s)&&!(source&&sm_negative(s)))||ex_unasserted(s)||ex_modal(s)||
     NRX_IS(s,"former","formerly","ex","once","supposed","alleged","almost","would-be","potential","prospective","nominal","pretend","pretended","tried","attempted","instead","without","unless"))return false;
  if(j&&nrx_gap(t,j,";:\"[]()!?"))return false;
 }
 return true;
}
static bool sm_np(const Knowledge*k,const NrxTokens*t,size_t a,size_t z){
 if(a>=z||z-a>14||z>t->n||!nrx_np(t,(NrxSpan){a,z}))return false;
 if(nrx_det(t->w[a].k))a++;
 if(a>=z||ex_pronoun(t->w[a].k)||NRX_IS(t->w[a].k,"his","her","their","its","my","our","your","some","any","another","each","all","both","many","few","every","no"))return false;
 for(size_t j=a;j<z;j++){
  const char*s=t->w[j].k;
  if(ex_risk(s)||sm_negative(s)||ex_modal(s)||ex_join(s)||nrx_aux(s)||
     (nrx_det(s)&&!(j>a&&nrx_eq(t,j-1,"of"))))return false;
  if(ex_adverb(s)&&!t->w[j].name){
   LexSenses nouns={0};
   if(!k->lexicon||!lexicon_nominal_senses(k->lexicon,s,LEX_EN,&nouns)||!nouns.n||nouns.limited)return false;
  }
  if(nrx_prep(s)&&!nrx_eq(t,j,"of"))return false;
  if(j>a&&!t->w[j].name&&!nrx_eq(t,j-1,"of")&&lexical_verb_known(k,s,LX_PAST|LX_THIRD)){
   LexSenses senses={0};
   if(!k->lexicon||!lexicon_nominal_senses(k->lexicon,s,LEX_EN,&senses)||!senses.n||senses.limited)return false;
  }
 }
 return true;
}
static bool sm_words(const NrxTokens*t,size_t a,size_t z,const char*words){
 for(const char*p=words;*p;){
  const char*e=strchr(p,' ');size_t n=e?(size_t)(e-p):strlen(p);
  if(a>=z||strlen(t->w[a].k)!=n||strncmp(t->w[a].k,p,n))return false;
  a++;if(!e)break;p=e+1;
 }
 return a==z;
}
static unsigned sm_verb(const Knowledge*k,const NrxTokens*t,size_t a,const char*base){
 bool past=nrx_match(k,t,a,LX_PAST,base);
 bool now=nrx_match(k,t,a,LX_BASE|LX_THIRD,base);
 return (past?SM_PAST:0)|(now?SM_NOW:0);
}
/* Match only an entire predicate expression. Fronted prepositions and
 * literal complements are handled by the request parser, not erased. */
static size_t sm_pattern(const Knowledge*k,const NrxTokens*t,size_t a,size_t z,const SmPattern*p,unsigned grammar,unsigned*tense){
 size_t at=a;const char*s=p->words;
 if(p->mode==SM_COP){
  /* Only an optional ordinary indefinite/definite article is equivalent. */
  if(at<z&&nrx_det(t->w[at].k))at++;
 }else{
  const char*e=strchr(s,' ');size_t n=e?(size_t)(e-s):strlen(s);char lemma[80];
  if(at>=z||n>=sizeof lemma)return 0;
  memcpy(lemma,s,n);lemma[n]=0;
  if(p->mode==SM_PASS){
   if(!nrx_match(k,t,at,LX_PART,lemma))return 0;
  }else if(grammar){if(!nrx_match(k,t,at,LX_BASE,lemma)&&!nrx_eq(t,at,lemma))return 0;}
  else{*tense=sm_verb(k,t,at,lemma);if(!*tense)return 0;}
  at++;s=e?e+1:s+n;
 }
 while(*s){
  const char*e=strchr(s,' ');size_t n=e?(size_t)(e-s):strlen(s);
  if(at>=z||strlen(t->w[at].k)!=n||strncmp(t->w[at].k,s,n))return 0;
  at++;if(!e)break;s=e+1;
 }
 return at;
}
static bool sm_symmetric(SmRelation r){return r==SM_MARRY||r==SM_ADJACENT||r==SM_BORDER;}
static unsigned sm_kind(SmRelation r,unsigned side){
 switch(r){
 case SM_EMPLOY:return SM_ACTOR;
 case SM_RESIDE:case SM_ORIGIN:case SM_BIRTH:case SM_HEADQUARTERS:return side?SM_PLACE:SM_ACTOR;
 case SM_GRADUATE:return side?(SM_THING|SM_PLACE):SM_ACTOR;
 case SM_WRITE:case SM_INVENT:case SM_FOUND:case SM_MANUFACTURE:case SM_SUPPLY:case SM_CAPTAIN:
 case SM_SPECIALTY:case SM_PROFESSION:case SM_SKILL:case SM_OPERATE:case SM_DESIGN:
 case SM_ILLUSTRATE:case SM_TRANSLATE:case SM_COMPOSE:case SM_PHOTOGRAPH:case SM_ORGANIZE:case SM_DONATE:
 case SM_DIRECT:return side?SM_THING:SM_ACTOR;
 case SM_OWN:case SM_SPONSOR:return side?SM_THING:(SM_ACTOR|SM_THING);
 case SM_TEACH:return side?(SM_THING|SM_ACTOR):SM_ACTOR;
 case SM_MEMBER:return side?SM_THING:SM_ACTOR;
 case SM_STUDENT:case SM_MARRY:case SM_WIFE:case SM_HUSBAND:case SM_MENTOR:case SM_PARENT:case SM_MOTHER:case SM_FATHER:case SM_CHILD:return SM_ACTOR;
 case SM_TRIBUTARY:case SM_CAPITAL:case SM_WEST:case SM_NORTH:return SM_PLACE|SM_THING;
 case SM_DESTINATION:return side?SM_PLACE:SM_THING;
 case SM_COMPRISE:return SM_ACTOR|SM_THING;
 case SM_CEO:return side?SM_THING:SM_ACTOR;
 case SM_ADJACENT:case SM_BORDER:return SM_THING|SM_PLACE;
 case SM_AGE:case SM_HEIGHT:case SM_WEIGHT:case SM_SIZE:case SM_NAMEAFTER:case SM_CAUSE:case SM_PREDECESSOR:case SM_SUCCESSOR:return SM_THING|SM_ACTOR;
 default:return SM_THING;
 }
}
static void sm_request(SmRequests*r,SmRequest q){
 if(!(q.kind&sm_kind(q.id,q.gap)))return;
 for(size_t j=0;j<r->n;j++){SmRequest*x=r->v+j;if(x->id==q.id&&x->gap==q.gap&&x->level==q.level&&x->tense==q.tense&&sm_same(x->known,q.known))return;}
 if(r->n==sizeof r->v/sizeof*r->v){r->limited=true;return;}
 r->v[r->n++]=q;
}
static void sm_fact(SmFacts*f,SmFact x){
 if(!f->wanted[x.id])return;
 if(!sm_present(x.side[0])||!sm_present(x.side[1])||sm_same(x.side[0],x.side[1]))return;
 for(size_t j=0;j<f->n;j++){SmFact*y=f->v+j;if(y->id==x.id&&y->level==x.level&&y->tense==x.tense&&y->negative==x.negative&&sm_same(y->side[0],x.side[0])&&sm_same(y->side[1],x.side[1]))return;}
 if(f->n==sizeof f->v/sizeof*f->v){f->limited=true;return;}
 f->v[f->n++]=x;
}
static unsigned sm_field_tense(const SmField*f,unsigned tense){return f->event?SM_PAST:tense;}
static SmValue sm_field_bound(const Knowledge*k,const NrxTokens*t,size_t a,size_t z,const SmField*f){
 if(a>=z)return (SmValue){0};
 if(nrx_eq(t,a,"the"))a++;
 for(size_t j=a+1;j+1<z;j++)if(nrx_eq(t,j,"of")&&sm_words(t,a,j,f->field)&&sm_np(k,t,j+1,z))return sm_span(t,j+1,z);
 for(size_t j=a;j+1<z;j++){
  const NrxWord*w=t->w+j;size_t n=strlen(w->k);
  if(n<=2||strcmp(w->k+n-2,"'s")||!sm_words(t,j+1,z,f->field))continue;
  SmValue v=sm_span(t,a,j+1);v.z-=2;
  NrxTokens owner=nrx_tokenize(v.a,v.z);
  if(sm_np(k,&owner,0,owner.n))return v;
 }
 return (SmValue){0};
}
static void sm_source_pair(SmFacts*f,const SmPattern*p,SmValue left,SmValue right,SmValue proof,unsigned tense,bool neg){
 SmFact x={p->id,p->level,p->event?SM_PAST:tense,neg,{{0}},proof};
 x.side[p->rev]=left;x.side[1-p->rev]=right;sm_fact(f,x);
 /* Mother/father/child explicitly imply a parent relation, but the reverse
  * cannot supply gender or a particular kinship subtype. */
 if(!neg&&(p->id==SM_MOTHER||p->id==SM_FATHER)){x.id=SM_PARENT;sm_fact(f,x);}
 if(!neg&&(p->id==SM_WIFE||p->id==SM_HUSBAND)){x.id=SM_MARRY;sm_fact(f,x);}
 if(!neg&&p->id==SM_CHILD){x.id=SM_PARENT;x.side[0]=right;x.side[1]=left;sm_fact(f,x);}
}
static void sm_field_pair(SmFacts*f,const SmField*p,SmValue bound,SmValue value,SmValue proof,unsigned tense,bool neg){
 SmFact x={p->id,p->level,sm_field_tense(p,tense),neg,{{0}},proof};
 x.side[p->bound]=bound;x.side[1-p->bound]=value;sm_fact(f,x);
 if(!neg&&(p->id==SM_MOTHER||p->id==SM_FATHER)){x.id=SM_PARENT;sm_fact(f,x);}
 if(!neg&&(p->id==SM_WIFE||p->id==SM_HUSBAND)){x.id=SM_MARRY;sm_fact(f,x);}
}
static void sm_source(const Knowledge*k,const NrxTokens*t,SmValue text,SmFacts*f){
 if(!sm_safe(t,true))return;
 for(size_t j=1;j+1<t->n;j++){
  unsigned cop=sm_cop(t->w[j].k),aux=sm_do(t->w[j].k);size_t a=j+(cop||aux?1:0);bool neg=false;
  if((cop||aux)&&a<t->n&&sm_negative(t->w[a].k)){neg=true;a++;}
  if(a>=t->n)continue;
  if(cop){
   if(f->wanted[SM_PROFESSION]&&sm_np(k,t,0,j)&&t->n>a+2&&
     sm_words(t,t->n-2,t->n,"by profession")&&sm_np(k,t,a,t->n-2)){
    SmFact x={SM_PROFESSION,2,cop,neg,{{0}},text};
    x.side[0]=sm_span(t,0,j);x.side[1]=sm_span(t,a,t->n-2);sm_fact(f,x);
   }
   for(size_t n=0;n<sizeof sm_fields/sizeof*sm_fields;n++){
    const SmField*p=sm_fields+n;if(!f->wanted[p->id])continue;
    SmValue b=sm_field_bound(k,t,0,j,p);
    if(sm_present(b)&&sm_np(k,t,a,t->n))sm_field_pair(f,p,b,sm_span(t,a,t->n),text,cop,neg);
    b=sm_field_bound(k,t,a,t->n,p);
    if(sm_present(b)&&sm_np(k,t,0,j))sm_field_pair(f,p,b,sm_span(t,0,j),text,cop,neg);
   }
  }
  if(!sm_np(k,t,0,j))continue;
  for(size_t n=0;n<sizeof sm_patterns/sizeof*sm_patterns;n++){
   const SmPattern*p=sm_patterns+n;
   if(!f->wanted[p->id]||!(p->use&SM_SRC)||((p->mode!=SM_VERB)!=!!cop)||(p->mode==SM_VERB&&cop))continue;
   unsigned tense=cop?cop:aux;size_t end=sm_pattern(k,t,a,t->n,p,aux,&tense);
   if(end&&tense&&sm_np(k,t,end,t->n))sm_source_pair(f,p,sm_span(t,0,j),sm_span(t,end,t->n),text,tense,neg);
  }
 }
 /* A delimited appositive nominal is a role of the preceding participant,
  * not of the subject introduced later. The finite main clause supplies
  * tense for a state apposition; no speculative main clause is admitted. */
 for(size_t j=1;j+3<t->n;j++)if(nrx_gap(t,j,",")&&sm_np(k,t,0,j)){
  for(size_t z=j+2;z<t->n;z++)if(nrx_gap(t,z,",")){
   unsigned tense=sm_cop(t->w[z].k);
   if(!tense){if(lexical_verb_known(k,t->w[z].k,LX_PAST))tense=SM_PAST;else if(lexical_verb_known(k,t->w[z].k,LX_BASE|LX_THIRD))tense=SM_NOW;}
   if(!tense)break;
   for(size_t n=0;n<sizeof sm_patterns/sizeof*sm_patterns;n++){
    const SmPattern*p=sm_patterns+n;
    if(!f->wanted[p->id]||p->mode!=SM_COP||!(p->use&SM_SRC)||!nrx_det(t->w[j].k))continue;
    unsigned tns=tense;size_t end=sm_pattern(k,t,j,z,p,0,&tns);
    if(end&&sm_np(k,t,end,z))sm_source_pair(f,p,sm_span(t,0,j),sm_span(t,end,z),text,tns,false);
   }
   break;
  }
 }
}
static void sm_query_pair(SmRequests*r,const SmPattern*p,unsigned gap,unsigned tense,SmValue known,unsigned kind,SmValue type){
 /* Historical role nouns are present/past descriptions of a completed
  * event. Asking the role noun itself and asking the past event are
  * equivalent; present finite verb questions remain present. */
 sm_request(r,(SmRequest){p->id,gap,p->level,p->event?SM_PAST:tense,kind,known,type});
}
static void sm_query(const Knowledge*k,const NrxTokens*t,SmRequests*r){
 if(!sm_safe(t,false)||t->n<3)return;
 unsigned kind=NRX_IS(t->w[0].k,"who","whom")?SM_ACTOR:nrx_eq(t,0,"where")?SM_PLACE:NRX_IS(t->w[0].k,"what","which")?(SM_THING|SM_ACTOR|SM_PLACE):0;
 if(!kind)return;
 size_t endwh=kind==(SM_THING|SM_ACTOR|SM_PLACE)?5:2;
 for(size_t wh=1;wh<t->n&&wh<endwh;wh++){
  SmValue type={0};
  if(wh>1){if(!sm_np(k,t,1,wh))break;type=sm_span(t,1,wh);}
  unsigned cop=sm_cop(t->w[wh].k),aux=sm_do(t->w[wh].k);
  if(cop){
   for(size_t n=0;n<sizeof sm_fields/sizeof*sm_fields;n++){
    const SmField*f=sm_fields+n;SmValue b=sm_field_bound(k,t,wh+1,t->n,f);
    if(sm_present(b))sm_request(r,(SmRequest){f->id,1-f->bound,f->level,sm_field_tense(f,cop),kind,b,type});
   }
  }
  for(size_t n=0;n<sizeof sm_patterns/sizeof*sm_patterns;n++){
   const SmPattern*p=sm_patterns+n;
   if(!(p->use&SM_ASK))continue;
   /* WH as grammatical subject. */
   if(!aux&&((p->mode!=SM_VERB)==!!cop)){
    unsigned tense=cop;size_t end=sm_pattern(k,t,wh+!!cop,t->n,p,0,&tense);
    if(end&&tense&&sm_np(k,t,end,t->n))sm_query_pair(r,p,p->rev,tense,sm_span(t,end,t->n),kind,type);
   }
   /* WH as object, including a stranded preposition and passive agent.
    * Every token of the asked predicate and bound participant is consumed. */
   if((p->mode!=SM_VERB&&cop)||(p->mode==SM_VERB&&aux)){
    for(size_t j=wh+2;j<t->n;j++)if(sm_np(k,t,wh+1,j)){
     unsigned tense=cop?cop:aux;size_t end=sm_pattern(k,t,j,t->n,p,aux,&tense);
     if(end==t->n&&tense)sm_query_pair(r,p,1-p->rev,tense,sm_span(t,wh+1,j),kind,type);
    }
   }
   /* Where + place-valued verbal complement, whose preposition is
    * expressed by the interrogative ("where does X reside?"). Other
    * prepositions cannot be dropped, notably work for, name after etc. */
   if(kind==SM_PLACE&&(p->id==SM_RESIDE||p->id==SM_BIRTH||p->id==SM_DESTINATION||p->id==SM_HEADQUARTERS)&&
      ((p->mode==SM_VERB&&aux)||(p->mode!=SM_VERB&&cop))){
    const char*tail=strrchr(p->words,' ');if(!tail||!NRX_IS(tail+1,"in","at","to","for"))continue;
    char words[80];size_t nword=(size_t)(tail-p->words);if(nword>=sizeof words)continue;
    memcpy(words,p->words,nword);words[nword]=0;SmPattern shortp=*p;shortp.words=words;
    for(size_t j=wh+2;j<t->n;j++)if(sm_np(k,t,wh+1,j)){
     unsigned tense=cop?cop:aux;size_t end=sm_pattern(k,t,j,t->n,&shortp,aux,&tense);
     if(end==t->n&&tense)sm_query_pair(r,p,1-p->rev,tense,sm_span(t,wh+1,j),kind,type);
    }
   }
  }
  if(aux&&nrx_eq(t,0,"what")&&wh==1)for(size_t j=wh+2;j<t->n;j++)if(sm_np(k,t,wh+1,j)&&
     (sm_words(t,j,t->n,"do for a living")||sm_words(t,j,t->n,"do for work"))){
   sm_request(r,(SmRequest){SM_PROFESSION,1,2,aux,kind,sm_span(t,wh+1,j),{0}});
  }
 }
}
/* A fronted preposition is a role marker, not a synonym for a bare
 * direct object. Its exact value must match the predicate's final word. */
static void sm_fronted(const Knowledge*k,const NrxTokens*t,SmRequests*r){
 if(!sm_safe(t,false)||t->n<5||!nrx_prep(t->w[0].k))return;
 unsigned kind=NRX_IS(t->w[1].k,"who","whom")?SM_ACTOR:NRX_IS(t->w[1].k,"what","which")?(SM_THING|SM_ACTOR|SM_PLACE):0;
 if(!kind)return;
 for(size_t wh=2;wh<t->n&&wh<6;wh++){
  SmValue type={0};if(wh>2){if(!sm_np(k,t,2,wh))break;type=sm_span(t,2,wh);}
  unsigned cop=sm_cop(t->w[wh].k),aux=sm_do(t->w[wh].k);if(!cop&&!aux)continue;
  for(size_t n=0;n<sizeof sm_patterns/sizeof*sm_patterns;n++){
   const SmPattern*p=sm_patterns+n;
   if(!(p->use&SM_ASK)||!((p->mode==SM_VERB&&aux)||(p->mode!=SM_VERB&&cop)))continue;
   const char*tail=strrchr(p->words,' ');if(!tail||strcmp(tail+1,t->w[0].k))continue;
   char words[80];size_t len=(size_t)(tail-p->words);if(len>=sizeof words)continue;
   memcpy(words,p->words,len);words[len]=0;SmPattern shortp=*p;shortp.words=words;
   for(size_t j=wh+2;j<t->n;j++)if(sm_np(k,t,wh+1,j)){
    unsigned tense=cop?cop:aux;size_t end=sm_pattern(k,t,j,t->n,&shortp,aux,&tense);
    if(end==t->n&&tense)sm_query_pair(r,p,1-p->rev,tense,sm_span(t,wh+1,j),kind,type);
   }
  }
 }
}
static bool sm_type(const Knowledge*k,const HmGraph*g,SmValue value,SmValue type,const char**typeproof){
 *typeproof=NULL;
 if(!sm_present(type))return true;
 NrxTokens v=nrx_tokenize(value.a,value.z),t=nrx_tokenize(type.a,type.z);
 if(v.overflow||t.overflow||!v.n||!t.n)return false;
 /* The complete descriptive noun phrase is preserved, never reduced to
  * its head if a modifier is a genuine constraint of the request. */
 NrxSpan a=nrx_strip(&v,(NrxSpan){0,v.n}),b=nrx_strip(&t,(NrxSpan){0,t.n});
 if(a.z-a.a>=b.z-b.a){
  bool match=true;
  for(size_t j=0;j<b.z-b.a;j++)if(!lexical_noun_equal(v.w[a.z-(b.z-b.a)+j].k,t.w[b.a+j].k)&&
    strcmp(v.w[a.z-(b.z-b.a)+j].k,t.w[b.a+j].k))match=false;
  if(match)return true;
 }
 if(b.z-b.a!=1)return false;
 LexClassResult cls=LEX_UNOBSERVED;ChatBuf proof={0};
 bool classified=k->lexicon&&(!v.w[v.n-1].name||v.n>1)&&lexicon_classify(k->lexicon,v.w[v.n-1].k,t.w[t.n-1].k,&cls,&proof)&&cls==LEX_CONFIRMED;free(proof.s);
 if(classified)return true;
 char*name=chat_slice(value.a,(size_t)(value.z-value.a)),*word=chat_slice(type.a,(size_t)(type.z-type.a));
 const char*source=NULL;
 bool same=name&&word&&rc_class(k,g,name,word,&source);
 if(same)*typeproof=source;
 free(name);free(word);return same;
}
static bool sm_asymmetric(SmRelation r){
 return r==SM_WEST||r==SM_NORTH||r==SM_ABOVE||(r>=SM_HEIGHT&&r<=SM_PRICE);
}
static bool sm_opposed(const SmFact*x,const SmFact*y,unsigned tense){
 if(x->id!=y->id||!(y->tense&tense))return false;
 bool same=sm_same(x->side[0],y->side[0])&&sm_same(x->side[1],y->side[1]);
 bool reversed=sm_same(x->side[0],y->side[1])&&sm_same(x->side[1],y->side[0]);
 return (y->negative&&y->level<=x->level&&(same||(sm_symmetric(x->id)&&reversed)))||
    (!y->negative&&sm_asymmetric(x->id)&&reversed);
}
typedef struct {SmRelation id;unsigned side,tense;SmValue options[2],type;} SmChoice;
static bool sm_comparative(const NrxTokens*t,size_t a,size_t z,SmChoice*c){
 for(size_t n=0;n<sizeof sm_patterns/sizeof*sm_patterns;n++){
  const SmPattern*p=sm_patterns+n;
  if(p->mode!=SM_COP||!(p->use&SM_ASK)||!sm_asymmetric(p->id))continue;
  const char*tail=strrchr(p->words,' ');if(!tail||strcmp(tail+1,"than"))continue;
  char words[80];size_t len=(size_t)(tail-p->words);if(len>=sizeof words)continue;
  memcpy(words,p->words,len);words[len]=0;
  if(sm_words(t,a,z,words)){c->id=p->id;c->side=p->rev;return true;}
 }
 return false;
}
static bool sm_choice_query(const Knowledge*k,const NrxTokens*t,SmChoice*c){
 if(t->overflow||t->n<6||t->n>40||!NRX_IS(t->w[0].k,"which","what"))return false;
 for(size_t j=1;j<t->n;j++)if((ex_risk(t->w[j].k)&&!nrx_eq(t,j,"or"))||ex_unasserted(t->w[j].k)||ex_modal(t->w[j].k))return false;
 /* Which [type] is larger, A or B? */
 for(size_t wh=1;wh<t->n&&wh<5;wh++){
  if(wh>1&&!sm_np(k,t,1,wh))break;
  unsigned tense=sm_cop(t->w[wh].k);if(!tense)continue;
  for(size_t j=wh+2;j+2<t->n;j++)if(nrx_gap(t,j,",:")&&sm_comparative(t,wh+1,j,c)){
   for(size_t sep=j+1;sep+1<t->n;sep++)if(nrx_eq(t,sep,"or")&&sm_np(k,t,j,sep)&&sm_np(k,t,sep+1,t->n)){
    c->tense=tense;c->options[0]=sm_span(t,j,sep);c->options[1]=sm_span(t,sep+1,t->n);
    if(wh>1)c->type=sm_span(t,1,wh);
    return !sm_same(c->options[0],c->options[1]);
   }
  }
 }
 /* Which of A and B is larger? */
 if(nrx_eq(t,1,"of"))for(size_t j=3;j+3<t->n;j++)if(NRX_IS(t->w[j].k,"and","or")&&sm_np(k,t,2,j)){
  for(size_t z=j+2;z+1<t->n;z++)if(sm_np(k,t,j+1,z)){
   unsigned tense=sm_cop(t->w[z].k);if(!tense||!sm_comparative(t,z+1,t->n,c))continue;
   c->options[0]=sm_span(t,2,j);c->options[1]=sm_span(t,j+1,z);c->tense=tense;
   return !sm_same(c->options[0],c->options[1]);
  }
 }
 return false;
}
static bool sm_choice_proof(const Knowledge*k,const HmGraph*g,const SmChoice*c,const SmFacts*f,RcResult*out){
 for(size_t i=0;i<f->n&&!out->conflict;i++){
  const SmFact*y=f->v+i;
  if(y->negative||y->id!=c->id||!(y->tense&c->tense))continue;
  bool forward=sm_same(y->side[0],c->options[0])&&sm_same(y->side[1],c->options[1]);
  bool reverse=sm_same(y->side[0],c->options[1])&&sm_same(y->side[1],c->options[0]);
  const char*typeproof=NULL;
  if((!forward&&!reverse)||!sm_type(k,g,y->side[c->side],c->type,&typeproof))continue;
  for(size_t j=0;j<f->n;j++)if(sm_opposed(y,f->v+j,c->tense)){out->conflict=true;return true;}
  char*a=chat_slice(y->side[c->side].a,(size_t)(y->side[c->side].z-y->side[c->side].a));
  char*p=chat_slice(y->proof.a,(size_t)(y->proof.z-y->proof.a));ChatBuf full={0};
  bool ok=a&&p&&cb_add(&full,p);
  if(ok&&typeproof&&!strstr(p,typeproof))ok=cb_add(&full,"\n")&&cb_add(&full,typeproof);
  if(ok)ok=rc_take(out,g,a,full.s,false);
  free(full.s);free(a);free(p);if(!ok)return false;
 }
 return true;
}
static bool sm_fit(const SmRequest*q,const SmFact*f,unsigned side){
 return f->id==q->id&&f->level>=q->level&&(f->tense&q->tense)==q->tense&&sm_same(q->known,f->side[1-side]);
}
static bool sm_proof(const Knowledge*k,const HmGraph*g,const SmRequests*r,const SmFacts*f,RcResult*x){
 for(size_t i=0;i<r->n&&!x->conflict;i++)for(size_t j=0;j<f->n&&!x->conflict;j++){
  const SmRequest*q=r->v+i;const SmFact*y=f->v+j;if(y->negative)continue;
  for(unsigned s=0;s<2;s++){
   const char*typeproof=NULL;
   if((s!=q->gap&&!sm_symmetric(q->id))||!sm_fit(q,y,s)||!sm_type(k,g,y->side[s],q->type,&typeproof))continue;
   bool denied=false;for(size_t z=0;z<f->n&&!denied;z++){
    const SmFact*n=f->v+z;
    if(sm_opposed(y,n,q->tense))denied=true;
   }
   if(denied){x->conflict=true;break;}
   char*a=chat_slice(y->side[s].a,(size_t)(y->side[s].z-y->side[s].a));
   char*p=chat_slice(y->proof.a,(size_t)(y->proof.z-y->proof.a));
   ChatBuf full={0};bool ok=a&&p&&cb_add(&full,p);
   if(ok&&typeproof&&!strstr(p,typeproof))ok=cb_add(&full,"\n")&&cb_add(&full,typeproof);
   if(ok)ok=rc_take(x,g,a,full.s,false);
   free(full.s);free(a);free(p);if(!ok)return false;
  }
 }
 return true;
}
bool hm_semantic_reconstruction_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar){
 if(!k||!g||!g->body||!q||!out||out->n||!polar)return false;
 *polar=false;if(g->limited||!chat_is_english(q))return true;
 NrxTokens t=nrx_tokenize(q,q+strlen(q));SmRequests requests={0};sm_query(k,&t,&requests);sm_fronted(k,&t,&requests);
 SmChoice choice={0};bool comparative=sm_choice_query(k,&t,&choice);
 if((!requests.n&&!comparative)||requests.limited)return true;
 SmFacts facts={0};
 for(size_t i=0;i<requests.n;i++)facts.wanted[requests.v[i].id]=true;
 if(comparative)facts.wanted[choice.id]=true;
 if(facts.wanted[SM_PARENT])facts.wanted[SM_MOTHER]=facts.wanted[SM_FATHER]=facts.wanted[SM_CHILD]=true;
 if(facts.wanted[SM_MARRY])facts.wanted[SM_WIFE]=facts.wanted[SM_HUSBAND]=true;
 ExScan scan={g->body,g->body+strlen(g->body),false,false};ExText x;
 while(!facts.limited&&ex_next(&scan,&x)){
  NrxTokens source=nrx_tokenize(x.a,x.z);sm_source(k,&source,(SmValue){x.a,x.z},&facts);
 }
 if(facts.limited)return true;
 RcResult result={0};bool ok=comparative?sm_choice_proof(k,g,&choice,&facts,&result):sm_proof(k,g,&requests,&facts,&result);
 if(ok&&result.v&&!result.conflict&&!result.failed)ok=evidence_add(out,result.v,"提示資料（述語形式・役割座標の再構成）",result.proof,"hds-semantic-reconstruction-v1");
 rc_clear(&result);return ok;
}
/* Compatibility correction is intentionally narrower than relation
 * reconstruction: an equivalent PP/article surface remains valid.
 * Correct only a proved participant if the previous output is a clipped
 * determiner, echoes the known operand, or incorporates the explicit
 * predicate rather than its requested role. */
bool hm_semantic_reconstruction_legacy_rejected(const Knowledge*k,const HmGraph*g,const char*q,const char*legacy){
 if(!legacy||!*legacy||!k||!g||!q)return false;
 Evidence e={0};bool polar=false;
 bool ok=hm_semantic_reconstruction_project(k,g,q,&e,&polar);
 if(!ok||e.n!=1||polar||hm_same(legacy,e.e[0].value)){evidence_free(&e);return false;}
 NrxTokens old=nrx_tokenize(legacy,legacy+strlen(legacy)),v=nrx_tokenize(e.e[0].value,e.e[0].value+strlen(e.e[0].value));
 bool reject=old.n==1&&nrx_det(old.w[0].k);
 if(!old.overflow&&!v.overflow&&old.n&&v.n){
  /* A prepositional marker surrounding the same answer is not an error. */
  for(size_t a=0;a<old.n&&!reject;a++)for(size_t z=a+1;z<=old.n;z++){
   if(!nrx_same(&old,(NrxSpan){a,z},&v,(NrxSpan){0,v.n}))continue;
   if(a==0&&z<old.n){
    for(size_t i=z;i<old.n;i++)if(nrx_aux(old.w[i].k)||sm_negative(old.w[i].k))reject=true;
   }else if(a>0&&z==old.n){
    if(a==1&&nrx_prep(old.w[0].k))continue;
    for(size_t n=0;n<sizeof sm_patterns/sizeof*sm_patterns;n++){
     const SmPattern*p=sm_patterns+n;unsigned tense=0;
     if(p->mode==SM_COP&&sm_pattern(k,&old,0,a,p,0,&tense)==a)reject=true;
    }
   }
  }
  if(!reject){
   NrxTokens query=nrx_tokenize(q,q+strlen(q));SmRequests r={0};sm_query(k,&query,&r);sm_fronted(k,&query,&r);
   SmValue o={legacy,legacy+strlen(legacy)};
   for(size_t i=0;i<r.n&&!reject;i++)if(sm_same(o,r.v[i].known))reject=true;
  }
 }
 evidence_free(&e);return reject;
}
