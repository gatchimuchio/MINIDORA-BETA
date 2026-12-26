/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_meaning.h"
#include "chat_exp_extract_private.h"
#include "chat_next_infer_private.h"

/* Meaning comparisons operate on typed roles, not head words of the
 * question. The input representation and factual evidence are separate. */
typedef struct{const char *source[HM_ROLES+4];size_t n;} HmSupports;
static void support_add(HmSupports*p,const char*s){
    if(!s||!*s)return;
    for(size_t j=0;j<p->n;j++)if(chat_equal(p->source[j],s))return;
    if(p->n<sizeof p->source/sizeof*p->source)p->source[p->n++]=s;
}
static bool prefix(const char*s,const char*p){
    if(!s)return false;
    while(*p)if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;
    return true;
}
static bool ref(const char*s){
    if(!s)return false;
    static const char*const words[]={"i","you","we","he","she","they","it","him","her","them","me","us","this","that","these","those","here","there","his","hers","its","their","theirs",NULL};
    for(size_t j=0;words[j];j++)if(chat_equal(s,words[j]))return true;
    return prefix(s,"his ")||prefix(s,"her ")||prefix(s,"its ")||prefix(s,"their ")||prefix(s,"this ")||prefix(s,"that ")||prefix(s,"these ")||prefix(s,"those ");
}
static const char*bare(const char*s){
    if(prefix(s,"the "))return s+4;
    if(prefix(s,"a "))return s+2;
    if(prefix(s,"an "))return s+3;
    return s;
}
static bool proper(const char*s){return s&&*s&&bare(s)==s&&!ref(s)&&isupper((unsigned char)*s)&&!strpbrk(s,";,:!?()[]\n")&&!strstr(s," and ")&&!strstr(s," or ");}
static bool single_noun(const char*s){return s&&*s&&!strpbrk(s," \t\n,;:?!()[]");}
static bool time_compatible(HmTime wanted,HmTime observed){
    return wanted==HM_TENSE_ANY||observed==wanted;
}
static bool plain(const HmFrame*f){
    return f->scope==HM_ASSERT&&!f->qualifier&&!f->modal;
}
static bool hm_nominal_class(const Knowledge*k,const char*actual,const char*wanted){
    if(!actual||!wanted)return false;
    actual=bare(actual);wanted=bare(wanted);
    if(hm_same(actual,wanted))return true;
    if(!k||!k->lexicon||!single_noun(actual)||!single_noun(wanted))return false;
    if(lexical_noun_equal(actual,wanted))return true;
    LexClassResult c=LEX_UNOBSERVED;
    return lexicon_classify(k->lexicon,actual,wanted,&c,NULL)&&c==LEX_CONFIRMED;
}
/* Explicit class/identity observations yield a proof only under the
 * relevant tense and with no opposed or competing identity assignment.
 * Lexical class subsumption can constrain a requested type, never assert
 * that two different named entities are identical. */
static bool class_in_graph(const Knowledge*k,const HmGraph*g,const char*entity,const char*cls,HmTime t,HmSupports*s,bool unique){
    if(!entity||!cls||ref(entity)||ref(cls))return false;
    const char*proof=NULL;bool opposed=false;
    for(size_t j=0;j<g->n;j++){
        const HmFrame*f=g->v+j;
        if(!plain(f)||!time_compatible(t,f->tense)||!f->role[HM_SUBJECT]||!f->role[HM_OBJECT]||
           !(f->relation==HM_CLASS||f->relation==HM_EQUAL||chat_equal(f->predicate,"be")))continue;
        if(!hm_nominal_class(k,f->role[HM_OBJECT],cls))continue;
        if(hm_same(f->role[HM_SUBJECT],entity)){
            if(f->negative)opposed=true;
            else proof=f->source;
        }else if(unique&&!f->negative)opposed=true;
    }
    if(!proof||opposed)return false;
    support_add(s,proof);return true;
}
static bool exact_names(const HmGraph*g,const char*a,const char*b,HmTime t,HmSupports*s){
    if(!a||!b)return false;
    if(hm_same(a,b))return true;
    if(ref(a)||ref(b))return false;
    const char*proof=NULL;bool opposed=false;
    for(size_t j=0;j<g->n;j++){
        const HmFrame*f=g->v+j;
        if(f->relation!=HM_EQUAL||!plain(f)||!time_compatible(t,f->tense)||!f->role[HM_SUBJECT]||!f->role[HM_OBJECT])continue;
        const char*x=f->role[HM_SUBJECT],*y=f->role[HM_OBJECT];
        if((hm_same(x,a)&&hm_same(y,b))||(hm_same(x,b)&&hm_same(y,a))){
            if(f->negative)opposed=true;else proof=f->source;
        }
    }
    if(!proof||opposed)return false;
    support_add(s,proof);return true;
}
static bool role_match(const Knowledge*k,const HmGraph*g,const HmFrame*f,const HmRequest*q,size_t role,HmSupports*s){
    const char*a=f->role[role],*b=q->frame.role[role];
    if(!b||!*b)return true;
    if(!a||!*a||ref(a)||ref(b))return false;
    bool participant=role==HM_SUBJECT||role==HM_OBJECT||role==HM_RECIPIENT||role==HM_ORIGIN||role==HM_DESTINATION||role==HM_INSTRUMENT;
    /* A known member of a class is not the unique referent of that
       class's definite description. Indefinite-to-definite substitutions
       require an independent identity witness. */
    bool ai=prefix(a,"a ")||prefix(a,"an ")||prefix(a,"some ");
    bool bd=prefix(b,"the ");
    if(hm_same(a,b)&&!(participant&&ai&&bd))return true;
    if(participant&&!(ai&&bd)&&exact_names(g,a,b,f->tense,s))return true;
    /* A class request for an indefinite participant can be satisfied by
       an explicitly typed member, not the inverse. Never generalize a
       negative statement to a broader class. */
    if(participant&&!f->negative&&!q->frame.negative&&(prefix(b,"a ")||prefix(b,"an "))){
        if(hm_nominal_class(k,a,b))return true;
        if(class_in_graph(k,g,a,b,f->tense,s,false))return true;
    }
    if(role==HM_OBJECT&&!f->negative&&!q->frame.negative&&chat_equal(f->predicate,"be")&&
        (prefix(b,"a ")||prefix(b,"an "))&&hm_nominal_class(k,a,b))return true;
    return false;
}
static bool shape_match(const Knowledge*k,const HmGraph*g,const HmFrame*f,const HmRequest*q,HmSupports*p){
    if(q->event_bound&&(q->event_index>=g->n||g->v+q->event_index!=f))return false;
    const HmFrame*x=&q->frame;
    if(f->japanese!=x->japanese||!time_compatible(x->tense,f->tense))return false;
    if((f->relation==HM_PROPERTY)!=(x->relation==HM_PROPERTY))return false;
    if(f->scope!=x->scope||f->scope==HM_CONDITION||f->scope==HM_REPORT)return false;
    if((f->aspect&~HM_PASSIVE)!=(x->aspect&~HM_PASSIVE))return false;
    if(!hm_same(f->qualifier,x->qualifier)||!hm_same(f->modal,x->modal))return false;
    if(x->complement&&x->complement!=f->complement)return false;
    if(q->open){
        if(f->negative||(f->speech&&!f->action))return false;
    }else if(!(f->relation==HM_PROPERTY?
        (chat_equal(f->predicate,x->predicate)||(k->lexicon&&lexicon_equivalent(k->lexicon,f->predicate,x->predicate,LEX_EN,LEX_NOUN))):
        hm_predicate_same(k,f->predicate,x->predicate))){
        /* One-way entailment is only sound from an asserted positive
         * action toward a positive requested action with the same roles. */
        if(f->negative||x->negative||f->scope!=HM_ASSERT||
           !k->lexicon||!lexicon_verb_entails(k->lexicon,f->predicate,x->predicate))return false;
    }
    if(!q->polar&&f->negative!=x->negative)return false;
    if(q->time_prep){
        const char*when=f->role[HM_TIME];
        if(!when||!prefix(when,q->time_prep))return false;
    }
    for(size_t j=0;j<HM_ROLES;j++){
        /* A limited negation cannot refute an unrestricted proposition. */
        if(q->polar&&f->negative&&f->role[j]&&!x->role[j])return false;
        if(!role_match(k,g,f,q,j,p))return false;
    }
    return true;
}
static bool entity_type(const Knowledge*k,const HmGraph*g,const HmFrame*f,const char*v,const HmRequest*q,HmSupports*p){
    if(!v||!*v||ref(v))return false;
    if(q->class_name&&!q->count){
        if(!hm_nominal_class(k,v,q->class_name)&&!class_in_graph(k,g,v,q->class_name,f->tense,p,false))return false;
    }
    if(q->person){
        if(hm_nominal_class(k,v,"person")||class_in_graph(k,g,v,"person",f->tense,p,false))return true;
        if(!proper(v))return false;
        /* The question explicitly requests a person; a named participant
           is admissible absent an explicitly contrary observed type. */
        if(class_in_graph(k,g,v,"location",f->tense,p,false))return false;
    }
    return true;
}
static char*quantity_projection(const Knowledge*k,const HmGraph*g,const HmFrame*f,const HmRequest*q,const char*v,HmSupports*p){
    (void)g;(void)f;(void)p;
    if(!v||!q->class_name)return NULL;
    NrxTokens t=nrx_tokenize(v,v+strlen(v));if(t.overflow||t.n<2)return NULL;
    /* Existing numeral grammar is used only against the object slot,
       never by scanning unrelated numbers in the source sentence. */
    for(size_t j=1;j<t.n;j++){
        char*n=chat_slice(t.w[0].a,(size_t)(t.w[j-1].z-t.w[0].a));
        char*unit=chat_slice(t.w[j].a,(size_t)(t.w[t.n-1].z-t.w[j].a));
        long double num=0;char*u=NULL;bool exact=n&&unit&&hm_nominal_class(k,unit,q->class_name)&&quantity_read(n,&num,&u)&&(!u||!*u);
        if(!exact&&n&&unit&&hm_nominal_class(k,unit,q->class_name)){
            NiText nt=ni_tokens((NiSpan){n,n+strlen(n)});size_t next=0;
            exact=!nt.bad&&nt.n&&nt.w[0].s.a==n&&nt.w[nt.n-1].s.z==n+strlen(n)&&
                ni_read_number(&nt,0,nt.n,&num,&next)&&next==nt.n;
        }
        free(n);free(unit);free(u);
        if(exact&&num>=0&&num<=1000000000000.0L&&num==(long double)(uint64_t)num){
            char result[64];snprintf(result,sizeof result,"%.0Lf",num);return chat_dup(result);
        }
    }
    return NULL;
}
static bool candidate_add(Evidence*out,const HmGraph*g,const HmFrame*f,const HmRequest*q,HmSupports*p,const char*value,bool*limited){
    if(!value||!*value)return true;
    support_add(p,f->source);support_add(p,q->context_proof);
    ChatBuf reason={0};bool ok=true;
    for(size_t j=0;j<p->n&&ok;j++){
        if(!hm_source_valid(g->body,p->source[j])){free(reason.s);return true;}
        if(j)ok=cb_add(&reason,"\n");
        if(ok)ok=cb_add(&reason,p->source[j]);
    }
    if(!ok){free(reason.s);return false;}
    /* Keep a distinct proof for a distinct value. Additional equal
       surface values stay in the reusable observation graph. */
    for(size_t j=0;j<out->n;j++)if(chat_equal(out->e[j].value,value)){free(reason.s);return true;}
    if(out->n==CHAT_EVIDENCE_MAX){*limited=true;free(reason.s);return true;}
    ok=reason.s&&evidence_add(out,value,"提示資料（共通意味座標・根拠継承）",reason.s,"hds-meaning-projection-v1");free(reason.s);return ok;
}
static bool event_edge(const HmFrame*f){
    return f->relation==HM_BEFORE||f->relation==HM_CAUSAL||
        f->relation==HM_COOCCURRENCE||f->relation==HM_CONTRAST;
}
/* Follow proof ancestry instead of text similarity of participants. */
static const HmFrame*edge_endpoint(const HmGraph*g,size_t i,unsigned side,unsigned depth){
    if(i>=g->n||depth>32)return NULL;
    const HmFrame*f=g->v+i;
    if(!event_edge(f)||!f->derived)return NULL;
    size_t a=f->parent[0],b=f->parent[1];
    if(a>=i)return NULL;
    if(b<i&&!event_edge(g->v+a)&&!event_edge(g->v+b))return g->v+(side?b:a);
    const HmFrame*found=NULL;const char*name=f->role[side?HM_OBJECT:HM_SUBJECT];
    for(size_t j=0;j<2;j++){
        size_t t=f->parent[j];if(t>=i||!event_edge(g->v+t))continue;
        const HmFrame*p=g->v+t;
        for(unsigned d=0;d<2;d++){
            if(!hm_same(name,p->role[d?HM_OBJECT:HM_SUBJECT]))continue;
            const HmFrame*x=edge_endpoint(g,t,d,depth+1);
            if(x&&found&&x!=found)return NULL;
            if(x)found=x;
        }
    }
    return found;
}
static bool project_edge(const Knowledge*k,const HmGraph*g,const HmRequest*q,Evidence*out,bool*limited){
    bool ok=true;
    for(size_t j=0;j<g->n&&ok&&!*limited;j++){
        const HmFrame*f=g->v+j;
        if(f->relation!=q->edge_relation||f->negative||f->scope!=HM_ASSERT||
           !f->role[HM_SUBJECT]||!f->role[HM_OBJECT])continue;
        if((f->relation==HM_BEFORE&&!chat_equal(f->predicate,"before"))||
           (f->relation==HM_CAUSAL&&!chat_equal(f->predicate,"cause")))continue;
        unsigned directions=f->relation==HM_COOCCURRENCE||f->relation==HM_CONTRAST?2u:1u;
        for(unsigned d=0;d<directions&&ok;d++){
            unsigned side=(q->edge_reverse?1u:0u)^d;
            const HmFrame*anchor=edge_endpoint(g,j,side,0);
            const HmFrame*answer=edge_endpoint(g,j,side^1u,0);
            HmSupports proof={0};if(!anchor||!answer||!shape_match(k,g,anchor,q,&proof))continue;
            if(!plain(anchor)||!plain(answer))continue;
            support_add(&proof,anchor->source);support_add(&proof,answer->source);
            ok=candidate_add(out,g,f,q,&proof,f->role[side?HM_SUBJECT:HM_OBJECT],limited);
        }
    }
    return ok;
}
static bool project_one(const Knowledge*k,const HmGraph*g,const HmRequest*q,Evidence*out,bool*limited){
    if(!q->frame.predicate||q->ask>=HM_ROLES)return true;
    if(q->event_bound&&(q->edge_query||q->count||q->measure||hm_report_applicable(q)||hm_quantity_applicable(q)||hm_compare_applicable(q)))return true;
    if(q->edge_query)return project_edge(k,g,q,out,limited);
    if(hm_report_applicable(q))return hm_report_project(k,g,q,out,limited);
    /* Typed aggregate/comparative operations consume all observations,
       including opposing constraints, before any single-value projection. */
    if(hm_quantity_applicable(q)){bool p=q->polar;return hm_quantity_project(k,g,q,out,&p);}
    if(hm_compare_applicable(q)){bool p=q->polar;return hm_compare_project(k,g,q,out,&p);}
    bool ok=true;
    for(size_t j=0;j<g->n&&ok&&!*limited;j++){
        const HmFrame*f=g->v+j;HmSupports support={0};
        if(!shape_match(k,g,f,q,&support))continue;
        if(q->measure){
            char*m=hm_measure_value(f,q->measure);
            if(m&&!f->negative&&!f->qualifier&&!f->modal)ok=candidate_add(out,g,f,q,&support,m,limited);
            free(m);continue;
        }
        if(q->polar){
            if(!q->frame.role[HM_SUBJECT]&&!q->frame.role[HM_OBJECT])continue;
            ok=candidate_add(out,g,f,q,&support,f->negative==q->frame.negative?"一致":"反証",limited);
        }else{
            const char*v=q->open?f->action:q->ask>=0?f->role[q->ask]:NULL;
            if(!v||!*v||ref(v))continue;
            if(!q->open&&!entity_type(k,g,f,v,q,&support))continue;
            char*n=q->count?quantity_projection(k,g,f,q,v,&support):NULL;
            if(!q->count||n)ok=candidate_add(out,g,f,q,&support,n?n:v,limited);
            free(n);
        }
    }
    return ok;
}
bool hm_project_requests(const Knowledge*k,const HmGraph*g,const HmRequests*r,Evidence*out,bool*p,bool*conf){
    if(!k||!g||!g->body||!r||!out||!p||!conf||out->n)return false;
    *p=false;*conf=false;
    if(r->limited)return true;
    bool ok=true,limited=false,kind=false,seen=false;
    for(size_t j=0;j<r->n&&ok&&!limited;j++){
        const HmRequest*q=r->v+j;Evidence local={0};
        ok=project_one(k,g,q,&local,&limited);
        /* The same canonical relation view is applied to complete polar
           questions; no relation transform may erase an interrogative gap. */
        if(ok&&q->polar&&!local.n){
            HmFrame norm={0};ok=hm_relation_view(k,&q->frame,&norm);
            if(ok&&norm.predicate){
                HmRequest normalized=*q;normalized.frame=norm;
                ok=project_one(k,g,&normalized,&local,&limited);
            }
            hm_frame_free(&norm);
        }
        if(ok&&local.n){
            if(seen&&kind!=q->polar){limited=true;*conf=true;}
            else{
                seen=true;kind=q->polar;
                for(size_t t=0;t<local.n&&ok;t++){
                    const MdDecisionEvidence*x=local.e+t;bool dup=false;
                    for(size_t z=0;z<out->n;z++)if(chat_equal(out->e[z].value,x->value))dup=true;
                    if(dup)continue;
                    if(out->n==CHAT_EVIDENCE_MAX){limited=true;break;}
                    ok=evidence_add(out,x->value,x->origin,x->document,x->version);
                }
            }
        }
        evidence_free(&local);
    }
    if(!ok||limited){evidence_free(out);return ok;}
    *p=kind;*conf=out->n>1;
    return ok;
}
