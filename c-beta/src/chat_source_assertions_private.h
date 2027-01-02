/* SPDX-License-Identifier: Apache-2.0 */
/* 原文の命題座標: 主体・述語・時制・対象・局所極性。
 * 連言の各要素を独立した観測として保持する。否定の作用域は
 * 原文の構文から決定し、観測の欠如を否定へ変換しない。
 * This private provider projects evidence only; the decision core is
 * unchanged. No benchmark, prompt list or answer table is consulted. */
#define SPA_ATOMS 12u
typedef enum {SPA_BE,SPA_HAVE,SPA_ACTION,SPA_PERFECT} SpaKind;
typedef struct {SpSpan value;bool negative;} SpaAtom;
typedef struct {SpaAtom a[SPA_ATOMS];size_t n;} SpaAtoms;
typedef struct {
    SpSpan subject;SpaKind kind;SpTense tense;
    size_t verb,tail;bool negative,existential;
} SpaQuery;
typedef struct {unsigned polarity;const char *a,*z;} SpaObservation;

static bool spa_clear(const NrxTokens*t){
    if(t->overflow||!t->n||t->n>80)return false;
    for(size_t j=0;j<t->n;j++){
        const char*w=t->w[j].k;
        if(sp_uncertain(w)||sp_report(w)||sp_clause_intro(w)||
           SP_IS(w,"or","either","only","except","unless","never","always","sometimes",
                 "formerly","previously","usually","often","rarely","hardly","almost","notwithstanding"))return false;
        if(j&&nrx_gap(t,j,",.;!?\n\r:()[]\""))return false;
    }
    return true;
}
static bool spa_subject(const NrxTokens*t,SpSpan x){
    if(sp_empty(x)||sp_len(x)>10||!sp_np(t,x))return false;
    if(SP_IS(t->w[x.a].k,"a","an","some","any","each","every","all","no","this","that","these","those"))return false;
    for(size_t j=x.a;j<x.z;j++){
        const char*w=t->w[j].k;
        if(sp_personal(w)||sp_conj(w)||sp_adv(w)||sp_number(w)){
            if(sp_len(x)==1&&sp_eq(w,"there"))continue;
            return false;
        }
    }
    return true;
}
static bool spa_exact(const NrxTokens*a,SpSpan x,const NrxTokens*b,SpSpan y){
    if(sp_empty(x)||sp_len(x)!=sp_len(y))return false;
    for(size_t j=0;j<sp_len(x);j++)
        if(!sp_eq(a->w[x.a+j].k,b->w[y.a+j].k))return false;
    return true;
}
static bool spa_determiner(const char*w){return SP_IS(w,"a","an","any","no");}
static bool spa_atom_equal(const NrxTokens*a,SpSpan x,const NrxTokens*b,SpSpan y,bool existential){
    if(spa_exact(a,x,b,y))return true;
    /* Only explicit indefinite existential operands share a coordinate.
       Do not equate a definite individual, a number, or a collective. */
    if(existential&&sp_len(x)>1&&sp_len(y)>1&&
       spa_determiner(a->w[x.a].k)&&spa_determiner(b->w[y.a].k)){
        x.a++;y.a++;return spa_exact(a,x,b,y);
    }
    return false;
}
static bool spa_operand(const NrxTokens*t,SpSpan x){
    if(sp_empty(x)||sp_len(x)>24)return false;
    for(size_t j=x.a;j<x.z;j++){
        const char*w=t->w[j].k;
        if(sp_personal(w)||sp_wh(w)||sp_conj(w)||sp_modal(w)||
           SP_IS(w,"both","neither","nor","not","nothing","nobody","none","without"))return false;
        if(sp_eq(w,"no")&&j!=x.a)return false;
    }
    return true;
}
static bool spa_coord_atom(const Knowledge*k,const NrxTokens*t,SpSpan x,SpaKind kind){
    /* A list of properties may split at and/but; a multiword name or
       compound object (e.g. research and development) may not. */
    if(kind==SPA_BE&&sp_len(x)==1&&sp_state_word(k,t->w[x.a].k))return true;
    return (kind==SPA_BE||kind==SPA_HAVE)&&sp_len(x)>=2&&
           SP_IS(t->w[x.a].k,"a","an","any","no")&&sp_np(t,(SpSpan){x.a+1,x.z});
}
static bool spa_aux_same(const char*w,SpaKind kind,SpTense tense){
    if(sp_tense(w)!=tense)return false;
    if(kind==SPA_BE)return nrx_cop(w);
    if(kind==SPA_HAVE)return SP_IS(w,"has","have","had");
    return false;
}
static bool spa_atoms(const Knowledge*k,const NrxTokens*t,size_t start,SpaKind kind,
                      SpTense tense,bool neg,bool existential,SpaAtoms*out){
    *out=(SpaAtoms){0};
    if(start>=t->n)return false;
    bool both=sp_eq(t->w[start].k,"both"),neither=sp_eq(t->w[start].k,"neither");
    if((both||neither)&&neg)return false;
    if(both||neither)start++;
    size_t a=start;bool local=neg||neither;size_t joins=0;
    for(size_t j=start;j<=t->n;j++){
        if(j<t->n&&!SP_IS(t->w[j].k,"and","but","nor"))continue;
        if(out->n==SPA_ATOMS||a>=j)return false;
        SpSpan x={a,j};
        if(!spa_operand(t,x))return false;
        bool no=sp_eq(t->w[a].k,"no");
        if(no&&(!(kind==SPA_HAVE||existential)||local||j-a<2))return false;
        out->a[out->n++]=(SpaAtom){x,local||no};
        if(j==t->n)break;
        const char*join=t->w[j].k;
        if((neither&&!sp_eq(join,"nor"))||(!neither&&sp_eq(join,"nor"))||
           (both&&!sp_eq(join,"and"))||kind==SPA_ACTION||kind==SPA_PERFECT)return false;
        joins++;a=j+1;
        bool repeated=a<t->n&&spa_aux_same(t->w[a].k,kind,tense);
        if(repeated)a++;
        bool explicit_neg=a<t->n&&sp_eq(t->w[a].k,"not");
        if(explicit_neg)a++;
        if(neither&&(explicit_neg||repeated))return false;
        /* not (A and B) is not (not A) and B. Only contrast,
           repeated finite predicate, or explicit local negative marks
           separate scope; reject ambiguous negative coordination. */
        if((local||no)&&sp_eq(join,"and")&&!neither&&!explicit_neg&&!repeated)return false;
        if(a>=t->n)return false;
        local=neither||explicit_neg;
        j=a-1;
    }
    if((both||neither)&&joins!=1)return false;
    if(out->n>1){
        for(size_t j=0;j<out->n;j++)
            if(!spa_coord_atom(k,t,out->a[j].value,kind))return false;
    }
    return out->n>0;
}
static bool spa_query(const Knowledge*k,const NrxTokens*t,size_t a,size_t z,SpaQuery*q,SpaAtoms*atoms){
    *q=(SpaQuery){0};q->subject=(SpSpan){a,z};
    const char*aux=t->w[0].k;
    if(!spa_subject(t,q->subject)||z>=t->n)return false;
    q->tense=sp_tense(aux);if(q->tense==SP_TENSE_ANY)return false;
    q->negative=a==2;
    size_t j=z;
    if(sp_eq(t->w[j].k,"not")){
        if(q->negative)return false;
        q->negative=true;j++;
    }
    if(j>=t->n)return false;
    if(nrx_cop(aux)){
        q->kind=SPA_BE;q->existential=sp_len(q->subject)==1&&sp_eq(t->w[a].k,"there");
    }else if(nrx_do(aux)){
        if(sp_eq(t->w[j].k,"have")){q->kind=SPA_HAVE;j++;}
        else{
            if(!sp_query_verb(k,t,j,LX_BASE))return false;
            q->kind=SPA_ACTION;q->verb=j++;
        }
    }else if(SP_IS(aux,"has","have","had")){
        /* Perfect aspect never equals the simple-past event. */
        if(!sp_query_verb(k,t,j,LX_PART))return false;
        q->kind=SPA_PERFECT;q->verb=j++;
    }else return false;
    q->tail=j;
    return spa_atoms(k,t,j,q->kind,q->tense,q->negative,q->existential,atoms);
}
static bool spa_source(const Knowledge*k,const NrxTokens*s,const NrxTokens*t,
                       const SpaQuery*q,SpaAtoms*out){
    size_t j=sp_len(q->subject);
    if(j>=s->n||!spa_exact(s,(SpSpan){0,j},t,q->subject))return false;
    const char*finite=s->w[j].k;
    bool neg=false;
    if(q->kind==SPA_BE||q->kind==SPA_PERFECT||
       (q->kind==SPA_HAVE&&SP_IS(finite,"has","have","had"))){
        if(q->kind==SPA_BE?!nrx_cop(finite):!SP_IS(finite,"has","have","had"))return false;
        if(sp_tense(finite)!=q->tense)return false;
        j++;
        if(j<s->n&&sp_eq(s->w[j].k,"not")){neg=true;j++;}
        if(q->kind==SPA_PERFECT){
            if(j>=s->n)return false;
            char lemma[80]={0};
            if(!nrx_lemma(k,t,q->verb,LX_PART,lemma)||
               !nrx_match(k,s,j,LX_PART,lemma))return false;
            j++;
        }
    }else{
        bool support=nrx_do(finite);
        if(support){
            if(sp_tense(finite)!=q->tense)return false;
            j++;
            if(j<s->n&&sp_eq(s->w[j].k,"not")){neg=true;j++;}
        }
        if(j>=s->n)return false;
        const char*lemma=q->kind==SPA_HAVE?"have":t->w[q->verb].k;
        if(q->kind==SPA_HAVE){
            if(!support||!sp_eq(s->w[j].k,"have"))return false;
        }else{
            unsigned forms=support?LX_BASE:q->tense==SP_TENSE_PAST?LX_PAST:(LX_BASE|LX_THIRD);
            if(!nrx_match(k,s,j,forms,lemma))return false;
            /* A base/past homograph without auxiliary has ambiguous
               tense in plural or unknown subject agreement. */
            if(!support&&q->tense==SP_TENSE_PAST&&sp_eq(s->w[j].k,lemma))return false;
            if(!support&&q->tense==SP_TENSE_PRESENT&&
               sp_query_verb(k,s,j,LX_PAST))return false;
        }
        j++;
    }
    return spa_atoms(k,s,j,q->kind,q->tense,neg,q->existential,out);
}
static void spa_observe(SpaObservation*o,bool neg,const SpClause*c){
    o->polarity|=neg?2u:1u;
    if(!o->a||c->a<o->a)o->a=c->a;
    if(!o->z||c->z>o->z)o->z=c->z;
}
static void spa_cover(const SpaObservation*o,const char**a,const char**z){
    if(!*a||o->a<*a)*a=o->a;
    if(!*z||o->z>*z)*z=o->z;
}
static void spa_run(const Knowledge*k,const char*body,const NrxTokens*t,
                    const SpaQuery*q,const SpaAtoms*want,SpPick*p){
    SpaObservation observations[SPA_ATOMS]={{0}};
    const char*cursor=body;SpClause c={0};size_t count=0;
    while(count++<SP_MAX&&sp_sentence(&cursor,&c)){
        if(*c.z=='?'||sp_inside_quote(body,c.a)||!spa_clear(&c.t))continue;
        SpaAtoms have;
        if(!spa_source(k,&c.t,t,q,&have))continue;
        for(size_t j=0;j<want->n;j++)for(size_t i=0;i<have.n;i++){
            bool existential=q->existential||q->kind==SPA_HAVE;
            if(spa_atom_equal(t,want->a[j].value,&c.t,have.a[i].value,existential))
                spa_observe(&observations[j],have.a[i].negative,&c);
        }
    }
    if(*cursor)return; /* bounded traversal did not exhaust source */
    bool all=true,contradicted=false;
    const char*a=NULL,*z=NULL;
    for(size_t j=0;j<want->n;j++){
        SpaObservation*o=&observations[j];
        if(o->polarity==3u){p->conflict=true;return;}
        if(!o->polarity){all=false;continue;}
        if((o->polarity==2u)!=want->a[j].negative){
            contradicted=true;spa_cover(o,&a,&z);
        }else if(!contradicted)spa_cover(o,&a,&z);
    }
    if(!contradicted&&!all)return;
    if(!a||!z||z<=a||(size_t)(z-a)>CHAT_DOCUMENT_MAX)return;
    /* A compound proof is an original contiguous interval containing
       its supporting assertions, never synthesized answer evidence. */
    SpClause proof={0};proof.a=a;proof.z=z;
    sp_offer(p,contradicted?"反証":"一致",&proof,NULL,40,true);
}
static void sp_assertion_profile(const Knowledge*k,const char*body,const char*question,SpPick*p){
    NrxTokens t=sp_tokens(question,question+strlen(question));
    if(!spa_clear(&t)||t.n<3||!sp_aux(t.w[0].k))return;
    size_t a=sp_eq(t.w[1].k,"not")?2:1;
    for(size_t z=a+1;z<t.n&&z-a<=10;z++){
        SpaQuery q;SpaAtoms atoms;
        if(!spa_query(k,&t,a,z,&q,&atoms))continue;
        SpPick candidate={0};
        spa_run(k,body,&t,&q,&atoms,&candidate);
        if(candidate.failed||candidate.conflict){p->failed|=candidate.failed;p->conflict|=candidate.conflict;}
        if(candidate.found){
            if(p->found)p->conflict=true; /* ambiguous complete subject boundary */
            else if(!p->conflict&&!p->failed){*p=candidate;candidate=(SpPick){0};}
        }
        free(candidate.value);free(candidate.source);free(candidate.context);
        if(p->failed||p->conflict)break;
    }
}
bool reading_source_assertions(const Knowledge*k,const char*body,const char*question,Evidence*out,bool*polar){
    if(!k||!body||!question||!out||!polar||out->n||
       strlen(body)>CHAT_DOCUMENT_MAX||strlen(question)>CHAT_TEXT_MAX)return true;
    SpPick p={0};sp_assertion_profile(k,body,question,&p);
    return sp_finish(&p,out,polar);
}
#undef SPA_ATOMS
