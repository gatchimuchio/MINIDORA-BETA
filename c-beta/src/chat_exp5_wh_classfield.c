/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_wh_private.h"

/* Open type questions use the requested nominal class as a constraint,
 * not as a finite list of animal, occupation or object answer types.
 * Source-defined class edges supplement the lexical class relation. */
typedef struct{NrxSpan type,anchor;bool cop,past;size_t rest;} C5Field;
static bool c5f_parse(const Knowledge*k,const NrxTokens*t,C5Field*r){
    if(t->overflow||t->n<5||!NRX_IS(t->w[0].k,"what","which")||!NRX_IS(t->w[1].k,"kind","type","sort","category")||!nrx_eq(t,2,"of"))return false;
    size_t j=4;while(j<t->n&&!nrx_aux(t->w[j].k)&&!lexical_verb_known(k,t->w[j].k,LX_PAST|LX_THIRD))j++;
    if(j>=t->n||!w4_nominal(k,t,(NrxSpan){3,j}))return false;
    r->type=(NrxSpan){3,j};r->rest=j;
    if(nrx_cop(t->w[j].k)&&w4_nominal(k,t,(NrxSpan){j+1,t->n})){
        r->anchor=(NrxSpan){j+1,t->n};r->cop=true;r->past=NRX_IS(t->w[j].k,"was","were");
    }
    return true;
}
static bool c5f_nominal_class(const Knowledge*k,const NrxTokens*t,NrxSpan x,const NrxTokens*q,NrxSpan cls){
    if(!ex_span(x)||!w4_nominal(k,t,x))return false;
    const char*h=t->w[x.z-1].k,*c=q->w[cls.z-1].k;
    if(w4_equiv(k,t->w+x.z-1,q->w+cls.z-1))return x.z-x.a>1&&!nrx_det(t->w[x.z-2].k);
    if(cls.z-cls.a!=1||t->w[x.z-1].name||!k->lexicon)return false;
    LexClassResult r=LEX_UNOBSERVED;
    return lexicon_classify(k->lexicon,h,c,&r,NULL)&&r==LEX_CONFIRMED;
}
static bool c5f_defined(const Knowledge*k,const char*b,const NrxTokens*t,NrxSpan x,const NrxTokens*q,NrxSpan cls,ExText*p){
    if(c5f_nominal_class(k,t,x,q,cls))return true;
    if(!ex_span(x)||x.z-x.a>10)return false;
    ExScan scan={b,b+strlen(b),false,false};ExText s;
    while(ex_next(&scan,&s)){
        NrxTokens z=nrx_tokenize(s.a,s.z);if(!w4_asserted(&z)||z.n<3)continue;
        for(size_t j=1;j+1<z.n;j++)if(nrx_cop(z.w[j].k)&&w4_anchor(k,&z,(NrxSpan){0,j},t,x)){
            size_t a=j+1;if(nrx_det(z.w[a].k))a++;
            if(a+2<z.n&&NRX_IS(z.w[a].k,"kind","type","sort","category")&&nrx_eq(&z,a+1,"of"))a+=2;
            if(w4_anchor(k,&z,(NrxSpan){a,z.n},q,cls)){
                if(s.a<p->a)p->a=s.a;
                if(s.z>p->z)p->z=s.z;
                return nrx_span_valid(p->a,p->z);
            }
        }
    }
    return false;
}
static void c5f_offer(const Knowledge*k,const char*b,const NrxTokens*t,NrxSpan x,const NrxTokens*q,const C5Field*r,ExText s,NrxPick*p){
    if(ex_span(x)&&c5f_defined(k,b,t,x,q,r->type,&s))ex_add_span(p,t,x,s,false);
}
bool reading_exp5_wh_classfield(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!b||!q||!out||!polar||out->n)return true;
    *polar=false;NrxTokens ask=nrx_tokenize(q,q+strlen(q));C5Field r={0};if(!c5f_parse(k,&ask,&r))return true;
    ChatBuf simplified={0};if(!cb_add(&simplified,"What ")||!cb_add(&simplified,ask.w[r.rest].a)){free(simplified.s);return false;}
    ExQuery plans[EX_MAX_QUERY];size_t n=ex_queries(k,simplified.s,plans,EX_MAX_QUERY);ExScan scan={b,b+strlen(b),false,false};ExText s;NrxPick p={0};
    while(!p.conflict&&!p.failed&&ex_next(&scan,&s)){
        NrxTokens t=nrx_tokenize(s.a,s.z);if(!w4_asserted(&t))continue;
        if(r.cop){
            for(size_t j=1;j+1<t.n;j++)if(nrx_cop(t.w[j].k)&&NRX_IS(t.w[j].k,"was","were")==r.past&&w4_anchor(k,&t,(NrxSpan){0,j},&ask,r.anchor)){
                NrxSpan val=ex_object(&t,j+1,t.n);
                if(ex_span(val))c5f_offer(k,b,&t,val,&ask,&r,s,&p);
            }
            continue;
        }
        for(size_t z=0;z<n&&!p.conflict;z++)for(size_t j=1;j<t.n&&!p.conflict;j++){
            ExQuery mapped=plans[z];mapped.agent=(NrxSpan){0};mapped.object=(NrxSpan){0};mapped.tail=(NrxSpan){0};ExMatch m={0};
            const ExQuery*x=plans+z;
            if(ex_span(x->tail)||!ex_match(k,&mapped,&t,j,&m)||!w4_anchor(k,&t,m.actor,&x->t,x->agent)||!w4_anchor(k,&t,m.obj,&x->t,x->object))continue;
            NrxSpan val=x->gap==EX_AGENT?m.actor:x->gap==EX_OBJECT?m.obj:(NrxSpan){0};
            if(x->gap==EX_AGENT&&x->passive&&ex_span(x->agent)){
                val=(NrxSpan){0};for(size_t a=j+1;a<m.right;a++)if(nrx_eq(&t,a,"by"))val=ex_preposition(&t,a,m.right);
            }
            c5f_offer(k,b,&t,val,&ask,&r,s,&p);
        }
    }
    free(simplified.s);return nrx_finish(&p,out,"reading-expanded-wh-classfield-v5");
}

#include "chat_hds_meaning.h"
/* The original WH classification grammar defines the requested class and
 * full predicate tail. HDS evaluates that tail through typed frames. Class
 * evidence filters only the requested gap, never the subject or a nearby
 * unrelated noun. */
static bool hcf_plain(const HmFrame*f){
    return f->scope==HM_ASSERT&&!f->aspect&&!f->qualifier&&!f->modal&&!f->speech&&
        !f->japanese&&!f->multiple_roles&&!f->complement;
}
static bool hcf_class_phrase(const Knowledge*k,const NrxTokens*t,NrxSpan s,const NrxTokens*q,NrxSpan type){
    s=nrx_strip(t,s);
    if(!ex_span(s)||!w4_nominal(k,t,s))return false;
    for(size_t j=s.a;j+1<s.z;j++)if(NRX_IS(t->w[j].k,"toy","fake","false","former","alleged","imaginary","pretend","model","artificial","imitation","possible","fictitious","fictional","not","no","non"))return false;
    return c5f_nominal_class(k,t,s,q,type);
}
static bool hcf_source_class(const Knowledge*k,const HmGraph*g,const char*entity,const NrxTokens*q,NrxSpan type,HmTime when,const char**proof,bool*denied){
    *proof=NULL;*denied=false;
    for(size_t j=0;j<g->n;j++){
        const HmFrame*f=g->v+j;
        if(!hcf_plain(f)||f->tense!=when||!f->role[HM_SUBJECT]||!f->role[HM_OBJECT]||
            !(f->relation==HM_CLASS||(f->relation==HM_PREDICATE&&chat_equal(f->predicate,"be")))||
            !hm_same(f->role[HM_SUBJECT],entity))continue;
        NrxTokens t=nrx_tokenize(f->role[HM_OBJECT],f->role[HM_OBJECT]+strlen(f->role[HM_OBJECT]));
        NrxSpan s=nrx_strip(&t,(NrxSpan){0,t.n});
        if(t.overflow||s.a>=s.z)continue;
        if(s.a+2<s.z&&NRX_IS(t.w[s.a].k,"kind","type","sort","category")&&nrx_eq(&t,s.a+1,"of"))s.a+=2;
        if(!w4_anchor(k,&t,s,q,type)&&!hcf_class_phrase(k,&t,s,q,type))continue;
        if(f->negative)*denied=true;
        else if(hm_source_valid(g->body,f->source))*proof=f->source;
    }
    return *proof&&!*denied;
}
static bool hcf_candidate(const Knowledge*k,const HmGraph*g,const MdDecisionEvidence*e,const NrxTokens*q,NrxSpan type,HmTime when,Evidence*out){
    const char*v=e->value;NrxTokens t=nrx_tokenize(v,v+strlen(v));
    NrxSpan s={0,t.n};const char*classproof=NULL;bool denied=false;
    if(t.overflow||!hm_source_valid(g->body,e->document))return true;
    bool defined=hcf_source_class(k,g,v,q,type,when,&classproof,&denied);
    if(denied||(!defined&&!hcf_class_phrase(k,&t,s,q,type)))return true;
    if(classproof&&!hm_source_valid(g->body,classproof))return true;
    for(size_t j=0;j<out->n;j++)if(hm_same(out->e[j].value,v))return true;
    if(out->n>=CHAT_EVIDENCE_MAX){evidence_free(out);return true;}
    ChatBuf proof={0};bool ok=cb_add(&proof,e->document);
    if(ok&&classproof&&!strstr(e->document,classproof))ok=cb_add(&proof,"\n")&&cb_add(&proof,classproof);
    if(ok)ok=evidence_add(out,v,"提示資料（要求分類に属する意味役割）",proof.s,"hds-classfield-v1");
    free(proof.s);return ok;
}
static bool hcf_accounted(const Knowledge*k,const NrxTokens*q,size_t start,const HmRequest*r){
    bool used[sizeof q->w/sizeof q->w[0]]={0};
    const HmFrame*f=&r->frame;
    for(size_t z=0;z<HM_ROLES;z++)if(f->role[z]){
        NrxTokens t=nrx_tokenize(f->role[z],f->role[z]+strlen(f->role[z]));
        bool seen=false;if(t.overflow||!t.n)return false;
        for(size_t j=start;j+t.n<=q->n;j++){
            bool match=true;
            for(size_t b=0;b<t.n;b++)if(strcmp(q->w[j+b].k,t.w[b].k))match=false;
            if(match){seen=true;for(size_t b=0;b<t.n;b++)used[j+b]=true;}
        }
        if(!seen)return false;
    }
    bool predicate=false;
    for(size_t j=start;j<q->n;j++)if(!used[j]){
        char lemma[80]={0};
        if(chat_equal(q->w[j].k,f->predicate)||
            (nrx_lemma(k,q,j,LX_BASE|LX_THIRD|LX_PAST|LX_PART|LX_ING,lemma)&&chat_equal(lemma,f->predicate))||
            (nrx_cop(q->w[j].k)&&chat_equal(f->predicate,"be"))){
            used[j]=true;predicate=true;break;
        }
    }
    if(!predicate)return false;
    for(size_t j=start;j<q->n;j++)if(!used[j]){
        const char*w=q->w[j].k;
        if(NRX_IS(w,"did","was","were")&&f->tense==HM_PAST)continue;
        if(NRX_IS(w,"do","does","is","are","am")&&f->tense==HM_PRESENT)continue;
        if(f->modal&&chat_equal(w,f->modal))continue;
        return false; /* a tail operand was not transported to a role */
    }
    return true;
}
bool hm_classfield_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar){
    if(!k||!g||!g->body||!q||!out||!polar||out->n)return false;
    *polar=false;if(g->limited)return true;
    NrxTokens query=nrx_tokenize(q,q+strlen(q));C5Field plan={0};
    if(!c5f_parse(k,&query,&plan)||nrx_risky(&query))return true;
    ChatBuf simple={0};bool ok=cb_add(&simple,"What ")&&cb_add(&simple,query.w[plan.rest].a);
    HmRequests base={0};
    if(ok)ok=hm_request_docgraph(k,NULL,simple.s,&base);
    for(size_t j=0;ok&&!base.limited&&j<base.n;j++){
        const HmRequest*r=base.v+j;
        if(r->polar||r->open||r->count||r->measure||r->edge_query||
            (r->ask!=HM_SUBJECT&&r->ask!=HM_OBJECT)||r->class_name||!hcf_accounted(k,&query,plan.rest,r))continue;
        HmRequests one={0};Evidence e={0};bool p=false,c=false;
        HmRequest typed=*r;typed.frame.source=(char*)q; /* keep original question */
        ok=hm_request_add(&one,&typed)&&hm_project_requests(k,g,&one,&e,&p,&c);
        if(ok&&!p)for(size_t z=0;z<e.n&&ok;z++)ok=hcf_candidate(k,g,e.e+z,&query,plan.type,r->frame.tense,out);
        hm_requests_free(&one);evidence_free(&e);
    }
    hm_requests_free(&base);free(simple.s);return ok;
}
