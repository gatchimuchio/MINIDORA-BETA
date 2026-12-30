/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_growth_semantic_private.h"

/* Exception binds a named operand to a universal predicate. The excluded
 * item is evaluated against the predicate with the same time, voice and
 * complement; an exclusion does not establish its class's other members. */
typedef struct {
    NrxSpan cls, tail;
    RgList excluded;
    RgPredicate predicate;
    bool everyone, unresolved_polarity;
} GxFrame;

static bool gx_class(const Knowledge*k,const NrxTokens*t,NrxSpan s,bool plural){
    if(!rg_np(k,t,s)||nrx_det(t->w[s.z-1].k)||nrx_eq(t,s.a,"a")||nrx_eq(t,s.a,"an"))return false;
    /* An explicit class operand cannot silently expand/restrict a proper
       entity or another quantifier. */
    for(size_t j=s.a;j<s.z;j++)if(t->w[j].name)return false;
    return rg_plural(t,s)==plural;
}
/* Partitive quantifiers preserve the definite class, rather than
 * treating "of" as a nominal member or changing predicate agreement. */
static bool gx_class_at(const Knowledge*k,const NrxTokens*t,size_t a,size_t z,
                        bool plural,NrxSpan*out){
    if(a>=z)return false;
    if(nrx_eq(t,a,"of")){
        if(a+1>=z||!nrx_eq(t,a+1,"the")||!a||
           !NRX_IS(t->w[a-1].k,"all","each"))return false;
        a++;plural=true;
    }
    NrxSpan s={a,z};
    if(!gx_class(k,t,s,plural))return false;
    *out=s;return true;
}
static bool gx_excluded(const Knowledge*k,const NrxTokens*t,size_t a,size_t z,RgList*r){
    if(!rg_list(k,t,a,z,false,r)||!r->n||!rg_unique(t,r))return false;
    for(size_t j=0;j<r->n;j++){
        NrxSpan x=r->item[j];
        if(!t->w[x.a].name&&!nrx_eq(t,x.a,"the"))return false;
        if(t->w[x.a].name&&!nrx_det(t->w[x.a].k))
            for(size_t z=x.a+1;z<x.z;z++)if(!t->w[z].name)return false;
    }
    return true;
}
/* A trailing, comma-delimited exception scopes over the complete
 * preceding universal proposition. Never attach a bare "except" at
 * the end of an object phrase to the subject by default. */
/* Resolve the lexical marker independently of the class and predicate.
 * "With the exception of" is a single exclusion coordinate, not a
 * prepositional argument of the universal predicate. */
static size_t gx_marker(const NrxTokens*t,size_t j){
    if(nrx_eq(t,j,"except"))
        return j+1<t->n&&nrx_eq(t,j+1,"for")?j+2:j+1;
    if(NRX_IS(t->w[j].k,"excluding","excepting"))return j+1;
    if(j+4<t->n&&nrx_eq(t,j,"with")&&nrx_eq(t,j+1,"the")&&
       nrx_eq(t,j+2,"sole")&&nrx_eq(t,j+3,"exception")&&nrx_eq(t,j+4,"of")&&
       !nrx_gap(t,j+1,",")&&!nrx_gap(t,j+2,",")&&!nrx_gap(t,j+3,",")&&!nrx_gap(t,j+4,","))
        return j+5;
    /* The explicit two-word exclusion marker is recognized only by
       the universal-clause parser, not as a general verb sense. */
    if(j+1<t->n&&nrx_eq(t,j,"save")&&nrx_eq(t,j+1,"for")&&
       !nrx_gap(t,j+1,","))return j+2;
    if(j+1<t->n&&nrx_eq(t,j,"other")&&nrx_eq(t,j+1,"than")&&
       !nrx_gap(t,j+1,","))return j+2;
    if(j+3<t->n&&nrx_eq(t,j,"with")&&nrx_eq(t,j+1,"the")&&
       nrx_eq(t,j+2,"exception")&&nrx_eq(t,j+3,"of")&&
       !nrx_gap(t,j+1,",")&&!nrx_gap(t,j+2,",")&&!nrx_gap(t,j+3,","))
        return j+4;
    return 0;
}
static bool gx_postposed(const Knowledge*k,const NrxTokens*t,size_t split,size_t begin,GxFrame*r){
    if(!split||begin>=t->n||!nrx_gap(t,split,","))return false;
    bool all=nrx_eq(t,0,"all"),single=NRX_IS(t->w[0].k,"every","each"),
         every=NRX_IS(t->w[0].k,"everyone","everybody");
    if(!all&&!single&&!every)return false;
    RgList excluded={0};
    if(!gx_excluded(k,t,begin,t->n,&excluded))return false;
    size_t found=0;
    for(size_t p=1;p<split;p++){
        GxFrame x={.cls=every?(NrxSpan){0,0}:(NrxSpan){1,p},
                   .excluded=excluded,.everyone=every};
        size_t tail=0;
        if((every&&p!=1)||(!every&&!gx_class_at(k,t,x.cls.a,x.cls.z,all,&x.cls)))continue;
        if(!rg_pred_read(k,t,p,split,all,&x.predicate,&tail)||
           (tail<split&&!rg_np(k,t,(NrxSpan){tail,split}))||
           (*x.predicate.prep&&tail==split)||
           (!strcmp(x.predicate.lemma,"be")&&tail==split))continue;
        x.tail=(NrxSpan){tail,split};
        if(++found>1)return false;
        *r=x;
    }
    return found==1;
}
static bool gx_observe_universal(const Knowledge*k,const NrxTokens*t,GxFrame*r){
    if(t->n<4||!rg_text_safe(t,true))return false;
    size_t e=0,n=0,split=0,begin=0;
    for(size_t j=0;j<t->n;j++){
        size_t end=gx_marker(t,j);
        if(end){split=j;begin=end;n++;j=end-1;}
    }
    if(n!=1||begin>=t->n)return false;
    if(gx_postposed(k,t,split,begin,r))return true;
    if(begin+1>=t->n)return false;
    if(split==0){
        /* A comma-delimited leading exception has the same two operand
         * scopes as a medial exception. Its class and predicate remain
         * on the universal side of that boundary. */
        for(size_t q=begin+1;q+1<t->n;q++){
            bool all=nrx_eq(t,q,"all"),single=NRX_IS(t->w[q].k,"every","each"),
                 every=NRX_IS(t->w[q].k,"everyone","everybody");
            RgList excluded={0};
            if((!all&&!single&&!every)||!nrx_gap(t,q,",")||!gx_excluded(k,t,begin,q,&excluded))continue;
            for(size_t p=q+1;p<t->n;p++){
                GxFrame x={.cls=every?(NrxSpan){0,0}:(NrxSpan){q+1,p},.excluded=excluded,.everyone=every};
                size_t tail=0;
                if((every&&p!=q+1)||(!every&&!gx_class_at(k,t,x.cls.a,x.cls.z,all,&x.cls)))continue;
                if(!rg_pred_read(k,t,p,t->n,all,&x.predicate,&tail)||
                   (tail<t->n&&!rg_np(k,t,(NrxSpan){tail,t->n}))||
                   (*x.predicate.prep&&tail==t->n)||
                   (!strcmp(x.predicate.lemma,"be")&&tail==t->n))continue;
                x.tail=(NrxSpan){tail,t->n};
                if(++e>1)return false;
                *r=x;
            }
        }
        return e==1;
    }
    bool all=nrx_eq(t,0,"all"),single=NRX_IS(t->w[0].k,"every","each"),
         every=NRX_IS(t->w[0].k,"everyone","everybody");
    if(!all&&!single&&!every)return false;
    if(every&&split!=1)return false;
    NrxSpan cls={0,0};
    if(!every&&!gx_class_at(k,t,1,split,all,&cls))return false;
    for(size_t p=begin+1;p<t->n;p++){
        GxFrame x={.cls=cls,.everyone=every};
        size_t tail=0;
        if(!gx_excluded(k,t,begin,p,&x.excluded)||
           !rg_pred_read(k,t,p,t->n,all,&x.predicate,&tail)||
           (tail<t->n&&!rg_np(k,t,(NrxSpan){tail,t->n}))||
           (*x.predicate.prep&&tail==t->n)||
           (!strcmp(x.predicate.lemma,"be")&&tail==t->n))continue;
        x.tail=(NrxSpan){tail,t->n};
        if(++e>1)return false;
        *r=x;
    }
    return e==1;
}
/* Negative quantifiers bind to the universal class, not its predicate's
 * lexical identity. Use a same-length token view, retaining all original
 * byte coordinates. Restrict the transformation to the quantified clause
 * boundary; a negative predicate would introduce a second negation. */
static size_t gx_negative_width(const NrxTokens*t,size_t j){
    if(j>=t->n)return 0;
    if(nrx_eq(t,j,"no")&&j+1<t->n&&nrx_eq(t,j+1,"one")&&!nrx_gap(t,j+1,","))return 2;
    if(nrx_eq(t,j,"not")&&j+2<t->n&&nrx_eq(t,j+1,"a")&&nrx_eq(t,j+2,"single")&&
       !nrx_gap(t,j+1,",")&&!nrx_gap(t,j+2,","))return 3;
    return NRX_IS(t->w[j].k,"no","none","nobody")?1:0;
}
static bool gx_observe_mode(const Knowledge*k,const NrxTokens*t,GxFrame*r,bool scope_only){
    if(t->overflow||!t->n)return false;
    size_t at=SIZE_MAX;
    if(gx_negative_width(t,0))at=0;
    else if(gx_marker(t,0)){
        for(size_t j=1;j<t->n;j++)
            if(nrx_gap(t,j,",")&&gx_negative_width(t,j)){
                if(at!=SIZE_MAX)return false;
                at=j;
            }
    }
    if(at==SIZE_MAX)return gx_observe_universal(k,t,r);
    if(nrx_eq(t,at,"none")&&
       (at+2>=t->n||!nrx_eq(t,at+1,"of")||!nrx_eq(t,at+2,"the")))return false;
    if(nrx_eq(t,at,"no")&&at+1<t->n&&nrx_eq(t,at+1,"of"))return false;
    NrxTokens view=*t;
    size_t width=gx_negative_width(t,at);
    if(width>1){
        view.w[at].z=t->w[at+width-1].z;
        memmove(view.w+at+1,view.w+at+width,(t->n-at-width)*sizeof view.w[0]);
        view.n-=width-1;
    }
    strcpy(view.w[at].k,width==2||nrx_eq(t,at,"nobody")?"everyone":width==3?"every":"all");
    if(!gx_observe_universal(k,&view,r)){
        /* "No technician" and "no technicians" share negative
           quantification but differ in nominal and verbal agreement.
           Only the bare no form can license this singular retry. */
        if(width!=1||!nrx_eq(t,at,"no"))return false;
        GxFrame singular={0};
        strcpy(view.w[at].k,"every");
        if(!gx_observe_universal(k,&view,&singular))return false;
        *r=singular;
    }
    if(width>1){
        NrxSpan *spans[2]={&r->cls,&r->tail};
        for(size_t j=0;j<2;j++)if(ex_span(*spans[j])){
            if(spans[j]->a>at)spans[j]->a+=width-1;
            if(spans[j]->z>at)spans[j]->z+=width-1;
        }
        for(size_t j=0;j<r->excluded.n;j++){
            NrxSpan *x=&r->excluded.item[j];
            if(x->a>at)x->a+=width-1;
            if(x->z>at)x->z+=width-1;
        }
    }
    /* A recognizable but unsupported double-negative still owns its
     * request coordinate. It must not leak to a generic reading route.
     * Scope discovery is not evidence and cannot authorize an answer. */
    if(r->predicate.neg){
        r->unresolved_polarity=true;
        return scope_only;
    }
    r->predicate.neg=true;
    return true;
}
static bool gx_observe(const Knowledge*k,const NrxTokens*t,GxFrame*r){
    return gx_observe_mode(k,t,r,false);
}
static bool gx_make_tail(const Knowledge*k,const NrxTokens*t,const GxFrame*f,ChatBuf*tail){
    (void)k;
    if(f->predicate.passive){
        if(!cb_add(tail," ")||!cb_add(tail,f->predicate.part))return false;
    }
    if(*f->predicate.prep&&!cb_fmt(tail," %s",f->predicate.prep))return false;
    return !ex_span(f->tail)||(cb_add(tail," ")&&nrx_append(tail,t,f->tail));
}
static bool gx_persons(const Knowledge*k,const NrxTokens*t,const GxFrame*f){
    if(f->everyone)return true;
    for(size_t j=0;j<f->excluded.n;j++)if(!rg_human_compatible(k,t,f->excluded.item[j]))return false;
    return true;
}
/* Only an explicitly definite observed class licenses partitive WH.
 * Normalize the query token view, never the evidence or its byte spans. */
static const NrxTokens*gx_partitive_view(const NrxTokens*t,const GxFrame*f,
                                        const NrxTokens*q,NrxTokens*view){
    if(f->everyone||!ex_span(f->cls)||!nrx_eq(t,f->cls.a,"the"))return q;
    size_t at=0;
    if(nrx_eq(q,0,"which"))at=1;
    else if(nrx_eq(q,0,"how")&&nrx_eq(q,1,"many"))at=2;
    if(!at||q->n<=at+2||!nrx_eq(q,at,"of")||!nrx_eq(q,at+1,"the"))return q;
    *view=*q;
    memmove(view->w+at,view->w+at+2,(q->n-at-2)*sizeof view->w[0]);
    view->n-=2;
    return view;
}
static bool gx_who(const Knowledge*k,const NrxTokens*t,const GxFrame*f,const NrxTokens*q,const char*tail,bool*failed){
    const RgPredicate*p=&f->predicate;
    NrxTokens view;
    q=gx_partitive_view(t,f,q,&view);
    /* The exception has the exact opposite polarity of the universal.
       Preserve singular/plural query grammar; no antonym substitutions. */
    bool negative=!p->neg;
    char*cls=f->everyone?NULL:rg_copy(t,f->cls);
    if(!f->everyone&&!cls){*failed=true;return false;}
    const char*class_name=cls;
    if(class_name&&!strncmp(class_name,"the ",4))class_name+=4;
    char head[512]={0};bool which=false;
    if(class_name){
        int n=snprintf(head,sizeof head,"which %s",class_name);
        which=n>0&&(size_t)n<sizeof head;
    }
    if(!strcmp(p->lemma,"be")||p->passive){
        const char*cop=p->tense==1?"was":"is",*plural=p->tense==1?"were":"are";
        const char*notword=negative?" not":"";
        bool hit=(gx_persons(k,t,f)&&
             (rg_qfmt(q,"who %s%s%s",cop,notword,tail)||rg_qfmt(q,"who %s%s%s",plural,notword,tail)))||
             (which&&(rg_qfmt(q,"%s %s%s%s",head,cop,notword,tail)||rg_qfmt(q,"%s %s%s%s",head,plural,notword,tail)));
        free(cls);return hit;
    }
    bool hit=false;
    if(negative){
        const char*aux=p->tense==1?"did":"does",*plural=p->tense==1?"did":"do";
        hit=(gx_persons(k,t,f)&&(rg_qfmt(q,"who %s not %s%s",aux,p->lemma,tail)||rg_qfmt(q,"who %s not %s%s",plural,p->lemma,tail)))||
           (which&&(rg_qfmt(q,"%s %s not %s%s",head,aux,p->lemma,tail)||rg_qfmt(q,"%s %s not %s%s",head,plural,p->lemma,tail)));
    }else{
        char *word=NULL,*plural=NULL;
        if(lexical_realize(k,p->lemma,p->tense==1?LX_PAST:LX_THIRD,&word)&&word)
            hit=(gx_persons(k,t,f)&&rg_qfmt(q,"who %s%s",word,tail))||(which&&rg_qfmt(q,"%s %s%s",head,word,tail));
        if(!hit&&lexical_realize(k,p->lemma,p->tense==1?LX_PAST:LX_BASE,&plural)&&plural)
            hit=(gx_persons(k,t,f)&&rg_qfmt(q,"who %s%s",plural,tail))||(which&&rg_qfmt(q,"%s %s%s",head,plural,tail));
        free(word);free(plural);
    }
    free(cls);return hit;
}
/* Count only the explicitly enumerated exceptions, not the unknown
 * size of the universal class. Match its exact predicate and polarity. */
static bool gx_count(const Knowledge*k,const NrxTokens*t,const GxFrame*f,const NrxTokens*q,const char*tail,bool*failed){
    const RgPredicate*p=&f->predicate;
    NrxTokens view;
    q=gx_partitive_view(t,f,q,&view);
    const char*notword=p->neg?"":" not";
    char*cls=f->everyone?NULL:rg_copy(t,f->cls);
    if(!f->everyone&&!cls){*failed=true;return false;}
    const char*name=cls;
    if(name&&!strncmp(name,"the ",4))name+=4;
    const char*labels[2]={gx_persons(k,t,f)?"people":NULL,
        name&&rg_plural(t,f->cls)?name:NULL};
    bool hit=false;
    char*word=NULL;
    if(strcmp(p->lemma,"be")&&!p->passive&&p->neg&&
       !lexical_realize(k,p->lemma,p->tense==1?LX_PAST:LX_BASE,&word)){
        free(word);free(cls);return false;
    }
    for(size_t j=0;j<2&&!hit;j++)if(labels[j]){
        if(!strcmp(p->lemma,"be")||p->passive)
            hit=rg_qfmt(q,"how many %s %s%s%s",labels[j],p->tense==1?"were":"are",notword,tail);
        else if(!p->neg)
            hit=rg_qfmt(q,"how many %s %s not %s%s",labels[j],p->tense==1?"did":"do",p->lemma,tail);
        else if(word)
            hit=rg_qfmt(q,"how many %s %s%s",labels[j],word,tail);
    }
    free(word);free(cls);return hit;
}
static bool gx_polar(const NrxTokens*t,NrxSpan a,const GxFrame*f,const NrxTokens*q,const char*tail,bool*negative,bool*failed){
    char*who=rg_copy(t,a);if(!who){*failed=true;return false;}
    const RgPredicate*p=&f->predicate;bool plural=rg_plural(t,a),hit=false;
    if(!strcmp(p->lemma,"be")||p->passive){
        const char*cop=p->tense==1?(plural?"were":"was"):(plural?"are":"is");
        if(rg_qfmt(q,"%s %s%s",cop,who,tail)){hit=true;*negative=false;}
        else if(rg_qfmt(q,"%s %s not%s",cop,who,tail)){hit=true;*negative=true;}
    }else{
        const char*aux=p->tense==1?"did":(plural?"do":"does");
        if(rg_qfmt(q,"%s %s %s%s",aux,who,p->lemma,tail)){hit=true;*negative=false;}
        else if(rg_qfmt(q,"%s %s not %s%s",aux,who,p->lemma,tail)){hit=true;*negative=true;}
    }
    free(who);return hit;
}
/* Opposing direct propositions of the same named participant are not
 * discarded merely because a stronger-looking quantifier was encountered. */
static bool gx_opposed(const Knowledge*k,const char*b,const NrxTokens*rule,const GxFrame*f,NrxSpan excluded,bool*limited){
    ExScan scan={b,b+strlen(b),false,false};ExText s;size_t count=0;
    while(ex_next(&scan,&s)){
        if(++count>1024){*limited=true;return false;}
        if(!rg_proof(&scan,s))continue;
        NrxTokens t=nrx_tokenize(s.a,s.z);if(t.n<2||!rg_text_safe(&t,true))continue;
        GxFrame other={0};
        if(gx_observe(k,&t,&other)&&
           other.everyone==f->everyone&&(f->everyone||rg_same(&t,other.cls,rule,f->cls))&&
           rg_pred_eq(&other.predicate,&f->predicate)&&
           ((!ex_span(other.tail)&&!ex_span(f->tail))||rg_same(&t,other.tail,rule,f->tail))){
            bool excluded_other=false;
            for(size_t h=0;h<other.excluded.n;h++)if(rg_same(&t,other.excluded.item[h],rule,excluded))excluded_other=true;
            if((other.predicate.neg!=excluded_other)==f->predicate.neg)return true;
        }
        for(size_t v=1;v<t.n;v++){
            NrxSpan a={0,v};RgPredicate p={0};size_t end=0;
            if(!rg_np(k,&t,a)||!rg_same(&t,a,rule,excluded)||
               !rg_pred_read(k,&t,v,t.n,rg_plural(&t,a),&p,&end)||!rg_pred_eq(&p,&f->predicate)||
               p.neg!=f->predicate.neg)continue;
            NrxSpan tail={end,t.n};
            if((!ex_span(tail)&&!ex_span(f->tail))||rg_same(&t,tail,rule,f->tail))return true;
        }
    }
    return false;
}
bool reading_growth_exception_scope(const Knowledge*k,const char*b,const char*q){
    if(!k||!b||!q||!rg_query_safe(q)||strlen(b)>65536||(!chat_ascii_word_match(b,"except")&&!chat_ascii_word_match(b,"exception")&&
        !chat_ascii_word_match(b,"excluding")&&!chat_ascii_word_match(b,"excepting")&&
        !(chat_ascii_word_match(b,"save")&&chat_ascii_word_match(b,"for"))&&
        !(chat_ascii_word_match(b,"other")&&chat_ascii_word_match(b,"than"))))return false;
    NrxTokens ask=nrx_tokenize(q,q+strlen(q));if(ask.overflow||ask.n<2)return false;
    ExScan scan={b,b+strlen(b),false,false};ExText s;size_t count=0;bool failed=false;
    while(!failed&&ex_next(&scan,&s)){
        if(++count>1024)return false;
        if(!rg_proof(&scan,s))continue;
        NrxTokens t=nrx_tokenize(s.a,s.z);GxFrame f={0};if(!gx_observe_mode(k,&t,&f,true))continue;
        ChatBuf tail={0};
        if(!gx_make_tail(k,&t,&f,&tail)){free(tail.s);continue;}
        const char*rest=tail.s?tail.s:"";bool hit=gx_who(k,&t,&f,&ask,rest,&failed)||gx_count(k,&t,&f,&ask,rest,&failed);
        if(!hit&&!failed&&f.unresolved_polarity){
            f.predicate.neg=!f.predicate.neg;
            hit=gx_who(k,&t,&f,&ask,rest,&failed)||gx_count(k,&t,&f,&ask,rest,&failed);
        }
        for(size_t j=0;j<f.excluded.n&&!hit&&!failed;j++){
            bool neg=false;hit=gx_polar(&t,f.excluded.item[j],&f,&ask,rest,&neg,&failed);
        }
        free(tail.s);if(hit)return true;
    }
    return false;
}
bool reading_growth_exception(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!b||!q||!out||!polar||out->n||!rg_query_safe(q)||strlen(b)>65536)return true;
    *polar=false;NrxTokens ask=nrx_tokenize(q,q+strlen(q));if(ask.overflow||ask.n<2)return true;
    ExScan scan={b,b+strlen(b),false,false};ExText s;size_t count=0;NrxPick pick={0};bool vote=false;
    while(!pick.conflict&&!pick.failed&&ex_next(&scan,&s)){
        if(++count>1024){pick.conflict=true;break;}
        if(!rg_proof(&scan,s))continue;
        NrxTokens t=nrx_tokenize(s.a,s.z);GxFrame f={0};if(!gx_observe(k,&t,&f))continue;
        ChatBuf tail={0};
        if(!gx_make_tail(k,&t,&f,&tail)){free(tail.s);continue;}
        const char*rest=tail.s?tail.s:"";
        bool who=gx_who(k,&t,&f,&ask,rest,&pick.failed);
        bool cardinal=gx_count(k,&t,&f,&ask,rest,&pick.failed);
        for(size_t j=0;j<f.excluded.n&&!pick.conflict&&!pick.failed;j++){
            bool neg=false,limited=false,pq=gx_polar(&t,f.excluded.item[j],&f,&ask,rest,&neg,&pick.failed);
            if(!who&&!pq&&!cardinal)continue;
            if(gx_opposed(k,b,&t,&f,f.excluded.item[j],&limited)||limited){pick.conflict=true;break;}
            if(pq){
                bool truth=f.predicate.neg!=neg;
                nrx_accept_value(&pick,truth?"一致":"反証",s.a,s.z);vote=true;
            }
        }
        if(cardinal&&!pick.conflict&&!pick.failed){
            char number[24];int n=snprintf(number,sizeof number,"%zu",f.excluded.n);
            if(n<0||(size_t)n>=sizeof number)pick.failed=true;
            else nrx_accept_value(&pick,number,s.a,s.z);
        }
        if(who&&!pick.conflict&&!pick.failed){
            NrxSpan all={f.excluded.item[0].a,f.excluded.item[f.excluded.n-1].z};
            rg_role_value(&t,all,s,&pick);
        }
        free(tail.s);
    }
    bool ok=nrx_finish(&pick,out,"reading-growth-exception-v1");
    if(ok&&out->n)*polar=vote;
    return ok;
}
