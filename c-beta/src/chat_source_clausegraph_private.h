/* SPDX-License-Identifier: Apache-2.0 */
/* 原文節グラフ: 主体、有限述語、相、極性、作用対象、節境界。
 * Coordinate an observed finite clause independently of the containing
 * sentence. Keep the original source intervals, not rewritten evidence.
 * The query never contributes facts to a source frame.
 *
 * Design basis: Universal Dependencies v2, simple/complex clauses,
 * coordination and subordinate clause distinctions:
 * https://universaldependencies.org/u/overview/syntax.html
 * This is a small deterministic semantic provider, not a UD parser.
 */
#define SCG_LIMIT 16u
#define SCG_DEPTH 12u
#define SCG_STEPS 256u

typedef struct {
    SpSpan subject;
    size_t first, end;
    bool shared, negative, modal;
} ScgFrame;
typedef struct {
    ScgFrame f[SCG_LIMIT];
    size_t n;
    bool expanded;
} ScgGraph;

/* A noun phrase's internal constituents are not independent agents.
   A compound or prepositional modifier remains part of its identity. */
static bool scg_subject(const NrxTokens*t,SpSpan x){
    if(!sp_np(t,x)||sp_len(x)>12)return false;
    if(SP_IS(t->w[x.a].k,"a","an","some","any","every","each","all","no",
             "another","both","either","neither","which","what"))return false;
    for(size_t i=x.a;i<x.z;i++){
        const char*w=t->w[i].k;
        if(sp_conj(w)||sp_modal(w)||sp_neg(w)||sp_wh(w)||
           (i>x.a&&sp_pause_gap(t,i)))return false;
        if(sp_personal(w)&&sp_len(x)!=1&&
           !SP_IS(w,"my","your","his","her","its","our","their"))return false;
    }
    return true;
}
static bool scg_plural(const NrxTokens*t,SpSpan x){
    if(sp_empty(x))return false;
    const char*w=t->w[x.z-1].k;
    size_t n=strlen(w);
    return SP_IS(w,"i","you","we","they","people","children","men","women",
                 "teeth","feet","mice","geese")||
           (n>1&&w[n-1]=='s'&&!t->w[x.z-1].name);
}
static bool scg_finite(const Knowledge*k,const NrxTokens*t,size_t i,SpSpan subject){
    if(i>=t->n)return false;
    const char*w=t->w[i].k;
    if(SP_IS(w,"is","am","are","was","were","has","have","had","do","does","did")||
       sp_modal(w))return true;
    if(sp_query_verb(k,t,i,LX_PAST|LX_THIRD))return true;
    return scg_plural(t,subject)&&sp_query_verb(k,t,i,LX_BASE);
}
static bool scg_qualifier(const char*w){
    /* These do not change the polarity, frequency, or aspect of the
       proposition. Other adverbs are kept in the exact operand. */
    return SP_IS(w,"quickly","slowly","carefully","quietly","loudly","gently",
                 "rapidly","calmly","silently","eagerly","patiently","safely",
                 "firmly","softly","smoothly","deliberately","politely");
}
static size_t scg_subject_end(const NrxTokens*t,size_t a,size_t p){
    while(p>a&&scg_qualifier(t->w[p-1].k))p--;
    return p;
}
static bool scg_frame(const Knowledge*k,const NrxTokens*t,size_t a,size_t z,
                      const ScgFrame*prior,ScgFrame*out){
    if(a>=z||z>t->n||z-a>80)return false;
    for(size_t p=a+1;p<z&&p-a<=14;p++){
        size_t se=scg_subject_end(t,a,p);
        SpSpan subject={a,se};
        if(!scg_subject(t,subject)||sp_det(t->w[se-1].k)||
           nrx_prep(t->w[se-1].k)||!scg_finite(k,t,p,subject))continue;
        if(sp_pause_gap(t,p))continue;
        *out=(ScgFrame){subject,p,z,false,false,sp_modal(t->w[p].k)};
        if(p+1<z&&sp_eq(t->w[p+1].k,"not"))out->negative=true;
        return true;
    }
    /* Shared subject: only a positively asserted predecessor can license
       the omitted subject. An omitted auxiliary under negation or modal
       scope cannot be reconstructed from word proximity. */
    if(prior&&!prior->negative&&!prior->modal&&
       scg_finite(k,t,a,prior->subject)){
        *out=(ScgFrame){prior->subject,a,z,true,false,sp_modal(t->w[a].k)};
        if(a+1<z&&sp_eq(t->w[a+1].k,"not"))out->negative=true;
        return true;
    }
    return false;
}
static bool scg_subordinator(const char*w){
    return SP_IS(w,"because","after","when","while","although","though");
}
static bool scg_join(const char*w){return SP_IS(w,"and","but","yet");}
static bool scg_guard(const Knowledge*k,const NrxTokens*t){
    if(t->overflow||t->n<2)return false;
    for(size_t i=0;i<t->n;i++){
        const char*w=t->w[i].k;
        if(sp_report(w)){
            /* Writing with a nominal object is a direct event; an embedded
               proposition or attribution is not direct evidence. */
            if(!SP_IS(w,"write","writes","wrote","written"))return false;
            if(i+1>=t->n)return false;
            /* A following adjunct is not the content of a writing
               event with an observed nominal object. Bound the report
               complement before inspecting it for finite propositions.
               Without such an object, retain the conservative scope. */
            size_t end=t->n;
            for(size_t j=i+1;j<t->n;j++){
                const char*v=t->w[j].k;
                if(scg_join(v)||
                   (scg_subordinator(v)&&sp_np(t,(SpSpan){i+1,j}))){
                    end=j;break;
                }
            }
            for(size_t j=i+1;j<end;j++){
                if(sp_eq(t->w[j].k,"that"))return false;
                ScgFrame embedded={0};
                if(scg_frame(k,t,j,end,NULL,&embedded))return false;
            }
        }
        if((sp_uncertain(w)&&!sp_modal(w))||
           SP_IS(w,"if","unless","whether","either","or","nor","neither",
                 "provided","supposing","assuming","until","before","since",
                 "except","excluding","only","hardly","rarely","almost",
                 "notwithstanding","according","supposedly"))return false;
        if(i&&nrx_gap(t,i,"()[]\""))return false;
    }
    return true;
}
static bool scg_sub_scope(const NrxTokens*t,size_t a,size_t z){
    /* Causal/concessive and past temporal clauses are independently
       factual only outside negation, modal, and alternative scopes.
       In particular 'before X happened' does not entail X happened. */
    for(size_t i=a;i<z;i++){
        const char*w=t->w[i].k;
        if(sp_neg(w)||sp_modal(w)||sp_uncertain(w)||
           SP_IS(w,"never","always","usually","sometimes","whenever"))return false;
    }
    return true;
}
static bool scg_past(const Knowledge*k,const NrxTokens*t,const ScgFrame*f){
    const char*w=t->w[f->first].k;
    return sp_tense(w)==SP_TENSE_PAST||
        (!sp_aux(w)&&sp_query_verb(k,t,f->first,LX_PAST)&&
         !sp_query_verb(k,t,f->first,LX_BASE));
}
static bool scg_temporal(const char*w){return SP_IS(w,"after","when","while");}
static bool scg_sub_pair(const Knowledge*k,const NrxTokens*t,const char*w,
                        size_t a,size_t b,size_t c,size_t z){
    ScgFrame l={0},r={0};
    if(!scg_sub_scope(t,a,z)||!scg_frame(k,t,a,b,NULL,&l)||
       !scg_frame(k,t,c,z,NULL,&r))return false;
    return !scg_temporal(w)||(scg_past(k,t,&l)&&scg_past(k,t,&r));
}
static bool scg_collect(const Knowledge*k,const NrxTokens*t,size_t a,size_t z,
                        const ScgFrame*prior,ScgGraph*g,unsigned depth,unsigned*budget){
    if(!*budget)return false;
    (*budget)--;
    if(a>=z||depth>=SCG_DEPTH||g->n>=SCG_LIMIT)return false;
    size_t save=g->n;
    bool old=g->expanded;
    /* Preposed subordinate clause: its comma is a real boundary, not
       permission to promote a phrase containing no finite predicate. */
    if(scg_subordinator(t->w[a].k)){
        const char*w=t->w[a].k;
        for(size_t i=a+2;i<z;i++)if(nrx_gap(t,i,",")&&
            scg_sub_pair(k,t,w,a+1,i,i,z)){
            if(scg_collect(k,t,a+1,i,NULL,g,depth+1,budget)&&
               scg_collect(k,t,i,z,NULL,g,depth+1,budget)){
                g->expanded=true;return true;
            }
            g->n=save;g->expanded=old;
        }
        return false;
    }
    /* A conjunction is a clause boundary only when both sides have a
       finite coordinate; a nominal list remains an operand. */
    for(size_t i=a+2;i+1<z;i++){
        const char*w=t->w[i].k;
        bool join=scg_join(w),sub=scg_subordinator(w);
        bool comma=!join&&!sub&&nrx_gap(t,i,",");
        if(!join&&!sub&&!comma)continue;
        size_t right=comma?i:i+1;
        if(sub&&!scg_sub_pair(k,t,w,a,i,right,z))continue;
        if(!scg_collect(k,t,a,i,prior,g,depth+1,budget)){
            g->n=save;g->expanded=old;continue;
        }
        const ScgFrame*prev=(join||comma)?&g->f[g->n-1]:NULL;
        if(scg_collect(k,t,right,z,prev,g,depth+1,budget)){
            g->expanded=true;return true;
        }
        g->n=save;g->expanded=old;
    }
    ScgFrame f={0};
    if(!scg_frame(k,t,a,z,prior,&f))return false;
    /* Don't promote an unresolved conditional or finite subordinate
       region to the matrix clause. An ordinary 'after lunch' is fine. */
    for(size_t i=f.first+1;i+1<z;i++)if(scg_subordinator(t->w[i].k)){
        ScgFrame sub={0};
        if(scg_frame(k,t,i+1,z,NULL,&sub))return false;
    }
    g->f[g->n++]=f;return true;
}

/* Exact query-to-frame coordinates. Finite morphology is normalized only
   for do-support; perfect, progressive, passive, and modal operators
   retain their own surface and polarity. */
static bool scg_same(const NrxTokens*a,SpSpan x,const NrxTokens*b,SpSpan y){
    if(sp_len(x)!=sp_len(y))return false;
    for(size_t i=0;i<sp_len(x);i++)
        if(!sp_eq(a->w[x.a+i].k,b->w[y.a+i].k))return false;
    return true;
}
static bool scg_ref_ok(const NrxTokens*t,SpSpan x,bool single){
    if(single)return true;
    for(size_t i=x.a;i<x.z;i++)if(sp_personal(t->w[i].k))return false;
    return true;
}
static bool scg_temporal_suffix(const NrxTokens*t,size_t a,size_t z){
    if(a>=z)return false;
    if(!SP_IS(t->w[a].k,"on","at","in","during","after","for"))return false;
    if(a+1>=z)return false;
    bool time=false;
    for(size_t i=a+1;i<z;i++){
        const char*w=t->w[i].k;
        if(sp_conj(w)||sp_aux(w)||sp_neg(w)||sp_modal(w)||sp_personal(w))return false;
        if(sp_time_word(w)||sp_number(w))time=true;
    }
    return time;
}
static bool scg_tail(const NrxTokens*q,size_t a,const NrxTokens*t,size_t b,size_t z,
                     bool restricted,bool lexical){
    if(a>q->n||b>z)return false;
    size_t i=a,j=b;
    while(i<q->n&&j<z){
        if(sp_eq(q->w[i].k,t->w[j].k)){i++;j++;continue;}
        /* A nonrestrictive manner adverb in a positive source can be
           omitted, but never inserted into an absent query coordinate. */
        if(!restricted&&scg_qualifier(t->w[j].k)){j++;continue;}
        return false;
    }
    if(i!=q->n)return false;
    if(j==z)return true;
    if(restricted||!lexical)return false;
    while(j<z&&scg_qualifier(t->w[j].k))j++;
    return j==z||scg_temporal_suffix(t,j,z);
}
static bool scg_lexical_form(const Knowledge*k,const NrxTokens*t,size_t i,
                             const char*base,const char*aux){
    unsigned forms=sp_eq(aux,"did")?LX_PAST:sp_eq(aux,"does")?LX_THIRD:LX_BASE;
    return nrx_match(k,t,i,forms,base);
}
static bool scg_polar(const Knowledge*k,const NrxTokens*q,const NrxTokens*t,
                      const ScgFrame*f,bool single,bool*truth){
    if(q->n<2||!sp_aux(q->w[0].k)||!scg_ref_ok(t,f->subject,single))return false;
    size_t a=1;bool qneg=false;
    if(sp_eq(q->w[a].k,"not")){qneg=true;a++;}
    size_t z=a+sp_len(f->subject);
    if(z>q->n||!scg_same(q,(SpSpan){a,z},t,f->subject))return false;
    if(z<q->n&&sp_eq(q->w[z].k,"not")){
        if(qneg)return false;
        qneg=true;z++;
    }
    size_t i=f->first;
    const char*aux=q->w[0].k,*finite=t->w[i].k;
    bool sneg=f->negative,lexical=nrx_do(aux);
    if(lexical){
        if(z>=q->n)return false;
        const char*base=q->w[z].k;
        if(nrx_do(finite)){
            if(!sp_eq(finite,aux))return false;
            i++;if(i<f->end&&sp_eq(t->w[i].k,"not"))i++;
            if(i>=f->end||!sp_eq(t->w[i].k,base))return false;
        }else{
            if(sp_aux(finite)||!scg_lexical_form(k,t,i,base,aux))return false;
        }
        z++;i++;
    }else{
        if(!sp_eq(finite,aux)||z==q->n)return false;
        i++;if(i<f->end&&sp_eq(t->w[i].k,"not"))i++;
    }
    if(!scg_tail(q,z,t,i,f->end,qneg||sneg||f->modal,lexical))return false;
    *truth=qneg==sneg;return true;
}

/* WH requests reuse the existing typed role projector, but only for an
   independently delimited finite node. Token pointers remain original.
   A shared subject occupies its original earlier interval. No synthetic
   document is submitted to the decision authority. */
static bool scg_local(const NrxTokens*t,const ScgFrame*f,const SpClause*source,
                      SpClause*out,size_t*finite){
    *out=(SpClause){0};out->a=source->a;out->z=source->z;
    size_t n=sp_len(f->subject);
    if(n+f->end-f->first>NRX_CAP)return false;
    for(size_t i=f->subject.a;i<f->subject.z;i++)
        out->t.w[out->t.n++]=t->w[i];
    *finite=n;
    for(size_t i=f->first;i<f->end;i++)out->t.w[out->t.n++]=t->w[i];
    return true;
}
static bool scg_wh_clear(const NrxTokens*t,const ScgFrame*f){
    if(f->modal)return false;
    for(size_t j=f->first+1;j<f->end;j++){
        const char*w=t->w[j].k;
        if(sp_clause_intro(w)||SP_IS(w,"and","but","yet","or")||sp_modal(w))return false;
        if(sp_neg(w)&&!(j==f->first+1&&sp_eq(w,"not")))return false;
    }
    return true;
}
static void scg_wh(const Knowledge*k,const ReadIndex*index,const SpQuery*q,
                    const SpClause*source,const ScgFrame*f,SpPick*p,bool single){
    if(!scg_wh_clear(&source->t,f)||!scg_ref_ok(&source->t,f->subject,single))return;
    SpClause local;size_t finite=0;
    if(!scg_local(&source->t,f,source,&local,&finite))return;
    NrxTokens*t=&local.t;
    size_t bound=finite+4<t->n?finite+4:t->n;
    for(size_t j=finite;j<bound;j++){
        if(j>finite&&!sp_aux(t->w[j-1].k)&&!sp_eq(t->w[j-1].k,"not")&&
           !scg_qualifier(t->w[j-1].k))break;
        if(q->cop?!nrx_cop(t->w[j].k):
           !(sp_eq(q->lemma,t->w[j].k)||nrx_match(k,t,j,SP_FORMS,q->lemma)))continue;
        SpEvent e=sp_event(k,t,j);
        e.subject=(SpSpan){0,finite};e.left=0;e.right=t->n;
        /* The copied subject may be separated by a source conjunction
           or an original comma; recompute the bounded object interval. */
        e.object=sp_forward_np(k,t,e.after,e.right,e.cop);
        if(f->negative)e.negative=true;
        sp_project_event(k,index,q,&local,e,p,single);
    }
}
static bool scg_quote_free(const char*body,const SpClause*c){
    if(sp_inside_quote(body,c->a))return false;
    /* A sentence containing a quotation boundary is deliberately not
       split. Test the local bytes instead of scanning the document for
       every token in every sentence. Internal apostrophes are lexical. */
    for(const char*s=c->a;s<c->z;s++){
        if(*s=='"'||!strncmp(s,"“",3)||!strncmp(s,"”",3)||
           !strncmp(s,"«",2)||!strncmp(s,"»",2)||!strncmp(s,"「",3)||
           !strncmp(s,"」",3)||!strncmp(s,"『",3)||!strncmp(s,"』",3)||
           !strncmp(s,"‘",3))return false;
        if(*s=='\''&&(s==c->a||!isalnum((unsigned char)s[-1])||
           !isalnum((unsigned char)s[1])))return false;
    }
    return true;
}
static void sp_clausegraph_profile(const Knowledge*k,const char*body,const ReadIndex*index,
                                    const char*question,SpPick*p){
    if(reading_next_discourse_scope(question))return;
    NrxTokens q=sp_tokens(question,question+strlen(question));
    if(q.overflow||q.n<2||q.n>48)return;
    bool polar=sp_aux(q.w[0].k);
    SpQuery wh={0};
    if(!polar&&(!sp_question(k,question,&wh)||wh.want==SP_POLAR||
       wh.want==SP_CAUSE||wh.want==SP_AGE||wh.want==SP_NAME||
       wh.want==SP_DESCRIPTION||wh.want==SP_PROPERTY))return;
    const char*probe=body;SpClause c={0};
    bool single=sp_sentence(&probe,&c)&&!sp_sentence(&probe,&c);
    const char*cursor=body;size_t count=0;bool expanded=false;
    while(count++<SP_MAX&&sp_sentence(&cursor,&c)&&!p->failed){
        if(*c.z=='?'||!scg_guard(k,&c.t)||!scg_quote_free(body,&c))continue;
        ScgGraph g={0};unsigned budget=SCG_STEPS;
        if(!scg_collect(k,&c.t,0,c.t.n,NULL,&g,0,&budget)||!budget)continue;
        for(size_t j=0;j<g.n;j++){
            const ScgFrame*f=&g.f[j];
            if(polar){
                bool truth=false;
                if(!scg_polar(k,&q,&c.t,f,single,&truth))continue;
                sp_offer(p,truth?"一致":"反証",&c,NULL,40,true);
                expanded|=g.expanded||f->modal;
            }else{
                /* Check other direct clauses too, so a contradictory or
                   nonunique answer cannot be hidden by selecting only a
                   decomposed clause. */
                scg_wh(k,index,&wh,&c,f,p,single);
                expanded|=g.expanded;
            }
        }
    }
    if(*cursor||!expanded){
        free(p->value);free(p->source);free(p->context);*p=(SpPick){0};
    }
}
bool reading_source_clausegraph(const Knowledge*k,const char*body,const ReadIndex*index,
                                const char*question,Evidence*out,bool*polar){
    if(!k||!body||!index||!question||!out||!polar||out->n||index->hard_limited||
       strlen(body)>CHAT_DOCUMENT_MAX||strlen(question)>CHAT_TEXT_MAX)return true;
    SpPick p={0};sp_clausegraph_profile(k,body,index,question,&p);
    return sp_finish(&p,out,polar);
}
#undef SCG_LIMIT
#undef SCG_DEPTH
#undef SCG_STEPS
