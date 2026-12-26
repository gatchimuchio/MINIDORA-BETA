/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_polar_private.h"

/* Boolean evidence from projected finite clauses. Only independent
 * conjunction, explicit contrast, introductory factual adjuncts and
 * distributive coordinated predicates have sound projection rules here. */
typedef struct {size_t actor_end,verb,tail;bool aux,cop,negative,valid;unsigned forms;} EpcFrame;
static bool epc_distributive(const char*s){
    return EP_IS(s,"buy","sell","eat","drink","see","hear","find","lose","carry","collect","repair","clean","wash","paint","open","close","read","write","visit","meet","help","like","love","hate","own","have","wear","bring","take","pack","order","choose","select","remove","inspect","check","build","make","receive","send","pick","plant","grow","draw","cut","save");
}
static bool epc_finite(const Knowledge*k,const EpWord*w,bool plural,unsigned*forms){
    if(ep_aux(w->k)){*forms=0;return !EP_IS(w->k,"be","been","being");}
    if(w->name||ep_prep(w->k)||ep_conj(w->k)||ep_adv(w->k)||ep_det(w->k)||ep_neg(w->k)||ep_pron(w->k))return false;
    unsigned m=LX_PAST|LX_THIRD|(plural?LX_BASE:0u);
    if(!ep_lemma(k,w->k,m,NULL,NULL))return false;
    *forms=m;return true;
}
static EpcFrame epc_frame(const Knowledge*k,const EpTokens*t,size_t a,size_t z){
    EpcFrame f={0};if(a>=z)return f;
    for(size_t j=a+1;j<z&&j-a<=10;j++){
        size_t ae=j;
        while(ae>a&&ep_adv(t->w[ae-1].k))ae--;
        if(!ep_np(t,(EpRange){a,ae},false))continue;
        bool plural=lexical_nominal_plural(t->w[ae-1].k);unsigned forms=0;
        if(!epc_finite(k,t->w+j,plural,&forms)||ep_report(t->w[j].k))continue;
        f.actor_end=ae;f.verb=j;f.forms=forms;f.aux=ep_aux(t->w[j].k);f.cop=ep_be(t->w[j].k);
        size_t b=j+1;
        while(b<z&&(ep_adv(t->w[b].k)||ep_neg(t->w[b].k))){if(ep_neg(t->w[b].k))f.negative=true;b++;}
        /* For an auxiliary, its lexical verb must remain part of the
         * predicate. A copular complement does not have that requirement. */
        if(f.aux&&!f.cop&&b>=z)continue;
        f.tail=f.aux&&!f.cop?b+1:b;f.valid=true;return f;
    }return f;
}
static bool epc_boundary(const EpTokens*t,size_t j){
    return j<t->n&&(EP_IS(t->w[j].k,"and","but","yet","so","because","although","though","whereas")||t->w[j].comma);
}
static bool epc_connector(const char*s){return EP_IS(s,"and","but","yet","so","because","although","though","whereas","however","therefore");}
static bool epc_clause_safe(const EpTokens*t,size_t a,size_t z){
    if(!ep_safe_words(t,(EpRange){a,z},true))return false;
    for(size_t j=a;j<z;j++)if(EP_IS(t->w[j].k,"when","while","unless","then","if","whether","that","who","which","whom","where","or","nor"))return false;
    return true;
}
static void epc_eval(const Knowledge*k,const char*q,ChatBuf*c,EpSpan proof,EpPick*r){
    if(!c->s||r->failed)return;
    if(!cb_add(c,".")){r->failed=true;return;}
    int truth=ep_validate(k,c->s,q,&r->failed);
    ep_pick(r,truth,proof,(EpSpan){0});
}
static void epc_segment(const Knowledge*k,const char*q,const EpTokens*t,size_t a,size_t z,EpSpan proof,EpPick*r){
    if(!epc_clause_safe(t,a,z))return;
    EpcFrame f=epc_frame(k,t,a,z);if(!f.valid)return;
    ChatBuf c={0};if(ep_range_add(&c,t,(EpRange){a,z}))epc_eval(k,q,&c,proof,r);else r->failed=true;free(c.s);
}
static void epc_project(const Knowledge*k,const char*q,const EpTokens*t,size_t a,size_t first_end,size_t b,size_t z,const EpcFrame*f,bool contrast,EpSpan proof,EpPick*r){
    if(!f->valid||b>=z||!epc_clause_safe(t,b,z))return;
    if(!contrast&&f->negative)return; /* "did not P and Q" has ambiguous scope */
    bool local_neg=ep_eq(t,b,"not")||ep_eq(t,b,"never");size_t onset=b+(local_neg?1u:0u);
    while(onset<z&&ep_adv(t->w[onset].k))onset++;
    if(onset>=z)return;
    ChatBuf c={0};
    if(!ep_range_add(&c,t,(EpRange){a,f->actor_end})||!cb_add(&c," ")){r->failed=true;free(c.s);return;}
    unsigned forms=0;bool finite=epc_finite(k,t->w+onset,lexical_nominal_plural(t->w[f->actor_end-1].k),&forms);
    bool lexical=false;
    if(f->aux&&!ep_aux(t->w[onset].k)){
        if(f->cop)lexical=true;
        else{
            unsigned want=EP_IS(t->w[f->verb].k,"has","have","had")?LX_PART:LX_BASE;
            lexical=ep_lemma(k,t->w[onset].k,want,NULL,NULL);
        }
    }
    if(finite&&!f->cop&&!local_neg&&!lexical){
        if(!ep_range_add(&c,t,(EpRange){b,z}))r->failed=true;
        else epc_eval(k,q,&c,proof,r);
        free(c.s);return;
    }
    if(f->aux&&lexical){
        /* Positive 'but Q' cancels inherited clause negation only
           under explicit contrast, not under bare coordination. */
        if(!ep_range_add(&c,t,(EpRange){f->verb,f->verb+1})||!cb_add(&c," ")||!ep_range_add(&c,t,(EpRange){b,z}))
            r->failed=true;
        else epc_eval(k,q,&c,proof,r);
        free(c.s);return;
    }
    free(c.s);c=(ChatBuf){0};
    /* Nominal object coordination requires an overt distributive verb
       and two complete nominal objects. Do not project "mixed A and B",
       comparison, joint action, or a bare shared last noun. */
    size_t v=f->aux&&!f->cop?f->tail-1:f->verb;
    char lemma[80]={0};
    unsigned allowed=f->aux&&!f->cop?(EP_IS(t->w[f->verb].k,"has","have","had")?LX_PART:LX_BASE):(f->forms?f->forms:LX_BASE);
    if(f->cop||f->tail>=first_end||!ep_lemma(k,t->w[v].k,allowed,NULL,lemma)||!epc_distributive(lemma)||
       !ep_np(t,(EpRange){f->tail,first_end},false)||!ep_np(t,(EpRange){onset,z},false))return;
    if(local_neg&&contrast&&!f->negative&&!f->aux){
        const char*aux=ep_lemma(k,t->w[f->verb].k,LX_PAST,lemma,NULL)?" did not ":
            lexical_nominal_plural(t->w[f->actor_end-1].k)?" do not ":" does not ";
        if(!ep_range_add(&c,t,(EpRange){a,f->actor_end})||!cb_add(&c,aux)||!cb_add(&c,lemma)||!cb_add(&c," ")||!ep_range_add(&c,t,(EpRange){onset,z}))r->failed=true;
        else epc_eval(k,q,&c,proof,r);
    }else if(!ep_range_add(&c,t,(EpRange){a,f->tail})||!cb_add(&c," ")||!ep_range_add(&c,t,(EpRange){b,z}))r->failed=true;
    else epc_eval(k,q,&c,proof,r);
    free(c.s);
}
static void epc_source(const Knowledge*k,const char*q,const EpTokens*t,EpSpan proof,EpPick*r){
    if(t->bad||t->n<2)return;
    /* Conditions remain conditions. Reported speech and intention block
       splitting into free assertions, even if conjunction is present. */
    for(size_t j=0;j<t->n;j++){
        const char*s=t->w[j].k;
        if(EP_IS(s,"if","unless","whether","or","nor","when","while")||ep_report(s))return;
    }
    size_t a=0;
    /* Factual introductory region with no embedded subject and finite
     * proposition. Transfer the temporal adjunct into the proof, but
     * do not assert anything about its nominal content. */
    size_t comma=t->n;
    for(size_t j=1;j<t->n;j++)if(t->w[j].comma){comma=j;break;}
    bool front=EP_IS(t->w[0].k,"in","on","at","during","after","before","near","outside","inside","under","beside","yesterday","today","last","later","finally","then","subsequently");
    if(front&&comma<t->n&&comma<=9){
        bool embedded=false;
        for(size_t j=1;j<comma;j++)if(ep_aux(t->w[j].k)||ep_conj(t->w[j].k)||ep_report(t->w[j].k))embedded=true;
        if(!embedded&&epc_frame(k,t,comma,t->n).valid)a=comma;
    }
    bool leading=ep_eq(t,a,"although")||ep_eq(t,a,"though")||ep_eq(t,a,"because");
    if(leading)a++;
    size_t first_end=t->n;
    for(size_t j=a+1;j<t->n;j++)if(epc_boundary(t,j)){first_end=j;break;}
    EpcFrame f=epc_frame(k,t,a,first_end);
    if(first_end==t->n){
        if(a&&!leading)epc_segment(k,q,t,a,t->n,proof,r);
        return;
    }
    if(!f.valid)return;
    /* Negative conjunction can negate the group rather than either
       constituent. A nominal group may instead be a joint object. */
    if(f.negative&&!EP_IS(t->w[first_end].k,"but","yet","whereas","because","although","though","so"))return;
    size_t following=first_end;
    if(epc_connector(t->w[following].k))following++;
    if(following<t->n&&EP_IS(t->w[following].k,"then","also","not","never"))following++;
    if(following<t->n&&!f.cop&&!epc_frame(k,t,following,t->n).valid){
        unsigned mf=0;
        bool continuation=epc_finite(k,t->w+following,lexical_nominal_plural(t->w[f.actor_end-1].k),&mf);
        if(f.aux&&!continuation)continuation=ep_lemma(k,t->w[following].k,EP_IS(t->w[f.verb].k,"has","have","had")?LX_PART:LX_BASE,NULL,NULL);
        if(!continuation){
            char lemma[80]={0};size_t v=f.aux?f.tail-1:f.verb;
            unsigned allowed=f.aux?LX_PART|LX_BASE:f.forms;
            LexSenses ns={0};
            bool nominal=f.tail<first_end&&k->lexicon&&lexicon_nominal_senses(k->lexicon,t->w[first_end-1].k,LEX_EN,&ns)&&ns.n&&!ns.limited;
            LexSenses adj={0};
            bool modifier=k->lexicon&&lexicon_senses(k->lexicon,t->w[first_end-1].k,LEX_EN,LEX_ADJ,&adj)&&adj.n&&!adj.limited;
            if(!nominal||modifier||!ep_lemma(k,t->w[v].k,allowed,NULL,lemma)||!epc_distributive(lemma))return;
        }
    }
    epc_segment(k,q,t,a,first_end,proof,r);
    size_t pos=first_end;
    while(pos<t->n){
        bool contrast=EP_IS(t->w[pos].k,"but","yet","whereas");
        bool independent=EP_IS(t->w[pos].k,"because","although","though","so","whereas");
        size_t b=pos;if(epc_connector(t->w[b].k))b++;
        if(b<t->n&&EP_IS(t->w[b].k,"then","also","however","therefore"))b++;
        if(b>=t->n)break;
        size_t z=t->n;for(size_t j=b+1;j<t->n;j++)if(epc_boundary(t,j)){z=j;break;}
        EpcFrame g=epc_frame(k,t,b,z);
        if(g.valid)epc_segment(k,q,t,b,z,proof,r);
        else if(!independent&&!leading)epc_project(k,q,t,a,first_end,b,z,&f,contrast,proof,r);
        if(z<=pos)break;
        pos=z;
    }
}
static EpPick epc_atomic(const Knowledge*k,const char*body,const char*q,bool base){
    EpPick r={0};const char*p=body;EpSpan s;size_t count=0;
    while(ep_sentence(&p,&s)&&++count<=1024){
        if(!ep_clean(s))continue;
        if(base){
            char*raw=chat_slice(s.a,(size_t)(s.z-s.a));
            if(!raw){r.failed=true;break;}
            int val=ep_validate(k,raw,q,&r.failed);free(raw);ep_pick(&r,val,s,(EpSpan){0});
        }
        EpTokens t=ep_tokens(s);epc_source(k,q,&t,s,&r);
        if(r.failed||r.conflict)break;
    }return r;
}
static bool epc_query_split(const Knowledge*k,const EpTokens*t,ChatBuf*q1,ChatBuf*q2){
    if(t->n<5||!ep_aux(t->w[0].k)||ep_eq(t,1,"not"))return false;
    size_t split=t->n;
    for(size_t i=1;i<t->n;i++){
        if(EP_IS(t->w[i].k,"or","nor","but","not","never","if","unless"))return false;
        if(ep_eq(t,i,"and")){if(split<t->n)return false;split=i;}
    }
    if(split==t->n||split+1>=t->n)return false;
    bool cop=ep_be(t->w[0].k);size_t verb=t->n;
    if(cop){
        /* The subject must end before a known adjective/participle,
           or a clear predicative article/preposition. */
        for(size_t j=2;j<split;j++){
            if(!ep_np(t,(EpRange){1,j},false))continue;
            LexSenses adj={0};bool adjective=k->lexicon&&lexicon_senses(k->lexicon,t->w[j].k,LEX_EN,LEX_ADJ,&adj)&&adj.n&&!adj.limited;
            if(adjective||ep_det(t->w[j].k)||ep_prep(t->w[j].k)||ep_lemma(k,t->w[j].k,LX_ING|LX_PART,NULL,NULL)){verb=j;break;}
        }
        if(verb==t->n&&split>=3&&ep_np(t,(EpRange){1,split-1},false))verb=split-1;
    }else{
        unsigned forms=EP_IS(t->w[0].k,"has","have","had")?LX_PART:LX_BASE;
        for(size_t j=2;j<split;j++)if(ep_np(t,(EpRange){1,j},false)&&ep_lemma(k,t->w[j].k,forms,NULL,NULL)){verb=j;break;}
        if(verb==t->n||!ep_lemma(k,t->w[split+1].k,forms,NULL,NULL))return false;
    }
    if(verb==t->n||verb>=split)return false;
    return ep_range_add(q1,t,(EpRange){0,split})&&cb_add(q1,"?")&&ep_range_add(q2,t,(EpRange){0,verb})&&cb_add(q2," ")&&ep_range_add(q2,t,(EpRange){split+1,t->n})&&cb_add(q2,"?");
}
bool reading_exp_polar_clause(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!q||!out||!polar||out->n||strlen(body)>65536||strlen(q)>4096)return true;
    *polar=false;EpTokens t=ep_tokens((EpSpan){q,q+strlen(q)});
    if(t.bad||t.n<3||!ep_aux(t.w[0].k))return true;
    ChatBuf a={0},b={0};
    if(epc_query_split(k,&t,&a,&b)){
        EpPick x=epc_atomic(k,body,a.s,true),y=epc_atomic(k,body,b.s,true),r={0};
        free(a.s);free(b.s);
        if(x.failed||y.failed)return false;
        if(!x.conflict&&!y.conflict){
            if(x.truth<0)ep_pick(&r,-1,x.a,(EpSpan){0});
            else if(y.truth<0)ep_pick(&r,-1,y.a,(EpSpan){0});
            else if(x.truth>0&&y.truth>0)ep_pick(&r,1,x.a,y.a);
        }
        return ep_finish(&r,out,polar,"提示資料（連言命題の個別根拠）","reading-exp-polar-clause-v1");
    }
    free(a.s);free(b.s);
    for(size_t j=1;j<t.n;j++)if(ep_conj(t.w[j].k))return true;
    EpPick pick=epc_atomic(k,body,q,false);
    /* Independent literal evidence also participates in conflict
       detection against the projected propositions. */
    if(pick.truth&&!pick.conflict&&!pick.failed){
        EpPick direct=epc_atomic(k,body,q,true);
        if(direct.conflict||direct.truth!=pick.truth)pick.conflict=true;
        if(direct.failed)pick.failed=true;
    }
    return ep_finish(&pick,out,polar,"提示資料（並列節・接続・作用の座標）","reading-exp-polar-clause-v1");
}
