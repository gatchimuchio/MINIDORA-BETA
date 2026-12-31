/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_catalog.h"
#include "chat_hds_valency.h"
#include "chat_exp_polar_private.h"

/* Compositional finite grammar. Literal tokens anchor both endpoints;
   variables are source positions, never generated answers. Reject
   ambiguous segmentation instead of selecting a convenient substring. */
#define HC_PATTERN_MAX 32u
#define HC_NP_MAX 18u
typedef struct {char word[80];int role;bool possessive,phrase;} HcAtom;
typedef struct {HcAtom v[HC_PATTERN_MAX];size_t n;unsigned roles;} HcPattern;
typedef struct {EpRange role[4];unsigned bound,possessive;} HcMatch;
typedef struct {HcMatch first;unsigned count;} HcMatches;
typedef struct {const char *next;} HcAlternatives;
typedef struct {char *value,*proof;bool polar,conflict,failed;const char *relation;} HcAnswer;

static bool hc_next(HcAlternatives *a,const char **start,size_t *length){
    if(!a->next||!*a->next)return false;
    *start=a->next;const char *end=strchr(a->next,'|');
    if(!end)end=a->next+strlen(a->next);
    *length=(size_t)(end-*start);a->next=*end?end+1:end;
    return true;
}
static bool hc_pattern(const char *s,size_t n,HcPattern *p){
    *p=(HcPattern){0};size_t i=0;
    while(i<n){
        while(i<n&&isspace((unsigned char)s[i]))i++;
        if(i==n)break;
        size_t a=i;
        while(i<n&&!isspace((unsigned char)s[i]))i++;
        size_t len=i-a;
        if(p->n==HC_PATTERN_MAX||len>=sizeof p->v[0].word)return false;
        HcAtom *v=p->v+p->n++;v->role=-1;
        if((len==2||(len==3&&s[a+2]=='~')||(len==4&&s[a+2]=='\''&&s[a+3]=='s'))&&s[a]=='$'&&s[a+1]>='A'&&s[a+1]<='D'){
            v->possessive=len==4;v->phrase=len==3;
            v->role=s[a+1]-'A';
            unsigned mask=1u<<(unsigned)v->role;
            if(p->roles&mask)return false;
            p->roles|=mask;
        }else {
            memcpy(v->word,s+a,len);v->word[len]=0;
        }
    }
    return p->n>1&&p->roles;
}
static bool hc_np(const EpTokens *t,size_t a,size_t z){
    if(a==z||z-a>HC_NP_MAX)return false;
    /* A capture must be a nominal span. Possessives, modifiers,
       preposition 'of', quantities and proper names are retained.
       Unresolved pronouns, new clauses and epistemic qualifiers are not
       promoted to identified entities. */
    if(ep_det(t->w[z-1].k)||ep_eq(t,z-1,"of"))return false;
    for(size_t i=a;i<z;i++){
        const char *w=t->w[i].k;
        if((i>a&&t->w[i].comma)||ep_aux(w)||ep_neg(w)||ep_conj(w)||
           ep_uncertain(w)||(ep_report(w)&&!(i>a&&ep_det(t->w[a].k)&&i+1==z))||ep_pron(w)||ep_adv(w)||
           (ep_prep(w)&&strcmp(w,"of"))||
           EP_IS(w,"who","whom","which","what","when","where","why","how","whose","there","here","that","then","except","instead","respectively"))return false;
    }
    return true;
}
static bool hc_possessive(const EpWord *w){
    size_t n=strlen(w->k);
    return n>2&&!strcmp(w->k+n-2,"'s");
}
/* A nonfinite phrase is a role value, not a new asserted event.
   Scope blockers stay outside the matched frame. */
static bool hc_phrase(const Knowledge *k,const EpTokens *t,size_t a,size_t z){
    if(a>=z||z-a>HC_NP_MAX||ep_det(t->w[a].k)||ep_pron(t->w[a].k)||!lexical_verb_known(k,t->w[a].k,LX_BASE))return false;
    for(size_t i=a;i<z;i++){
        const char *w=t->w[i].k;
        if(t->w[i].comma||ep_uncertain(w)||ep_conj(w)||ep_neg(w)||
           EP_IS(w,"who","whom","where","when","which","why","how","that"))return false;
    }
    return true;
}
static void hc_search(const Knowledge *k,const HcPattern *p,const EpTokens *t,size_t pi,size_t ti,HcMatch m,HcMatches *found){
    if(found->count>1)return;
    if(pi==p->n){
        if(ti==t->n){
            if(!found->count)found->first=m;
            found->count++;
        }
        return;
    }
    if(ti>=t->n||t->n-ti<p->n-pi)return;
    const HcAtom *v=p->v+pi;
    if(v->role<0){
        if(ep_eq(t,ti,v->word))hc_search(k,p,t,pi+1,ti+1,m,found);
        return;
    }
    size_t limit=t->n-(p->n-pi-1);
    if(limit-ti>HC_NP_MAX)limit=ti+HC_NP_MAX;
    for(size_t end=ti+1;end<=limit;end++){
        if(pi+1<p->n&&p->v[pi+1].role<0&&!ep_eq(t,end,p->v[pi+1].word))continue;
        if(!(v->phrase?hc_phrase(k,t,ti,end):hc_np(t,ti,end))||(v->possessive&&!hc_possessive(t->w+end-1)))continue;
        HcMatch next=m;next.role[v->role]=(EpRange){ti,end};next.bound|=1u<<(unsigned)v->role;
        if(v->possessive)next.possessive|=1u<<(unsigned)v->role;
        hc_search(k,p,t,pi+1,end,next,found);
    }
}
static bool hc_align(const Knowledge *k,const HcPattern *p,const EpTokens *t,HcMatch *m){
    if(t->bad||!t->n)return false;
    HcMatches found={0};HcMatch zero={0};
    hc_search(k,p,t,0,0,zero,&found);
    if(found.count!=1)return false;
    *m=found.first;return true;
}
static char *hc_span(EpSpan s){
    if(!s.a||s.z<s.a)return NULL;
    return chat_slice(s.a,(size_t)(s.z-s.a));
}
static char *hc_value(const EpTokens *s,const HcMatch *m,unsigned role){
    EpRange r=m->role[role];
    EpSpan span={s->w[r.a].raw.a,s->w[r.z-1].raw.z};
    if(m->possessive&(1u<<role)){
        if(span.z-span.a>=2&&!memcmp(span.z-2,"'s",2))span.z-=2;
        else if(span.z-span.a>=4&&!memcmp(span.z-4,"’s",4))span.z-=4;
        else return NULL;
    }
    return hc_span(span);
}
static bool hc_same_roles(const EpTokens *source,const HcMatch *s,const EpTokens *question,const HcMatch *q){
    for(unsigned r=0;r<4;r++){
        unsigned bit=1u<<r;
        if(!(q->bound&bit))continue;
        if(!(s->bound&bit))return false;
        if((s->possessive|q->possessive)&bit){
            char *a=hc_value(source,s,r),*b=hc_value(question,q,r);
            bool same=a&&b&&hm_same(a,b);free(a);free(b);
            if(!same)return false;
        }else if(!ep_same(source,s->role[r],question,q->role[r],true))return false;
    }
    return true;
}
static bool hc_same_source_roles(const EpTokens *left,const HcMatch *left_match,
                                 const EpTokens *right,const HcMatch *right_match){
    if(left_match->bound!=right_match->bound||left_match->possessive!=right_match->possessive)return false;
    for(unsigned role=0;role<4;role++){
        if(!(left_match->bound&(1u<<role)))continue;
        EpRange a=left_match->role[role],b=right_match->role[role];
        const size_t count=a.z-a.a;
        if(count!=b.z-b.a)return false;
        for(size_t i=0;i<count;i++){
            if(!ep_eq(right,b.a+i,left->w[a.a+i].k))return false;
        }
    }
    return true;
}
static void hc_add(HcAnswer *a,char *value,EpSpan proof,bool polar,const char *relation){
    if(!value){a->failed=true;return;}
    if(a->value){
        if(a->polar!=polar||!hm_same(a->value,value))a->conflict=true;
        free(value);return;
    }
    a->value=value;a->proof=hc_span(proof);a->polar=polar;a->relation=relation;
    if(!a->proof)a->failed=true;
}
static bool hc_source_clean(EpSpan s,const EpTokens *t){
    if(!ep_clean(s)||t->bad||!t->n)return false;
    for(size_t i=0;i<t->n;i++){
        const char *w=t->w[i].k;
        if(t->w[i].comma||ep_uncertain(w)||
           EP_IS(w,"if","unless","although","though","because","whether","or","nor","might","may","could","would","should","must","perhaps","maybe","possibly"))return false;
    }
    return true;
}
/* Analyse complete sentences against the fixed, typed relation selected by
   the request. A negative surface is evidence only for an exactly bound
   polar operation, not an alternative WH answer. */
static bool hv_temporal(const EpTokens *t,EpRange r){
    for(size_t i=r.a;i<r.z;i++){
        const char *w=t->w[i].k;
        if(EP_IS(w,"january","february","march","april","may","june","july","august","september","october","november","december",
             "monday","tuesday","wednesday","thursday","friday","saturday","sunday","morning","afternoon","evening","night","noon","midnight",
             "spring","summer","autumn","winter","year","years","month","months","week","weeks","day","days","hour","hours","minute","minutes",
             "second","seconds","century","centuries","today","yesterday","tomorrow","festival","ceremony","war","reign","meeting","holiday",
             "christmas","easter","birthday","anniversary","dawn","dusk","am","pm"))return true;
        if(strlen(w)==4&&isdigit((unsigned char)w[0])&&isdigit((unsigned char)w[1])&&isdigit((unsigned char)w[2])&&isdigit((unsigned char)w[3])&&w[0]>='1'&&w[0]<='2')return true;
    }
    return false;
}
/* "Spring" is also a physical water source. Only the explicit two-place
 * frame of a fluid-motion predicate licenses that reading; a seasonal
 * qualifier or a separate temporal role is not reclassified. */
static bool hv_water_source(const EpTokens *t,const HcMatch *m,
                            const char *const *types,unsigned role){
    if(role==0||role>2||!types[1]||!types[2]||
       strcmp(types[1],"where")||strcmp(types[2],"where")||
       (m->bound&7u)!=7u)return false;
    EpRange r=m->role[role];
    if(r.a>=r.z||!ep_eq(t,r.z-1,"spring"))return false;
    for(size_t i=r.a;i+1<r.z;i++)
        if(!EP_IS(t->w[i].k,"a","the","hot","cold","thermal","natural","mineral","freshwater"))return false;
    size_t first=m->role[1].a<m->role[2].a?m->role[1].a:m->role[2].a;
    for(size_t i=m->role[0].z;i<first;i++)
        if(EP_IS(t->w[i].k,"gush","gushed","gushes","flow","flowed","flows",
                 "spill","spilled","spilt","spills","seep","seeped","seeps",
                 "ooze","oozed","oozes","drain","drained","drains",
                 "stream","streamed","streams","trickle","trickled","trickles",
                 "pour","poured","pours","leak","leaked","leaks"))return true;
    return false;
}
static bool hv_types(const EpTokens *t,const HcMatch *m,const char *const *types){
    if(!types)return true;
    for(unsigned i=0;i<4;i++){
        if(!types[i]||!(m->bound&(1u<<i)))continue;
        if(!strcmp(types[i],"when")&&!hv_temporal(t,m->role[i]))return false;
        if(!strcmp(types[i],"where")&&hv_temporal(t,m->role[i])&&
           !hv_water_source(t,m,types,i))return false;
    }
    return true;
}
static bool hc_source_align(const Knowledge *k,const char *pattern,size_t length,
                            unsigned roles,const char *const *types,const EpTokens *source,HcMatch *match){
    HcPattern p;
    return hc_pattern(pattern,length,&p)&&p.roles==roles&&hc_align(k,&p,source,match)&&
           hv_types(source,match,types);
}
static void hc_source(const Knowledge *k,const HmGraph *g,const char *id,const char *positive,const char *negative,unsigned roles,const char *const *types,const EpTokens *q,const HcMatch *qm,int ask,HcAnswer *answer){
    const char *sentence=g->body;EpSpan span;
    while(!answer->failed&&!answer->conflict&&ep_sentence(&sentence,&span)){
        EpTokens s=ep_tokens(span);
        if(!hc_source_clean(span,&s))continue;
        for(unsigned neg=0;neg<2&&!answer->failed&&!answer->conflict;neg++){
            if(neg&&ask>=0)break;
            HcAlternatives a={neg?negative:positive};
            const char *start;size_t length;
            while(hc_next(&a,&start,&length)){
                HcMatch sm={0};
                if(!hc_source_align(k,start,length,roles,types,&s,&sm)||!hc_same_roles(&s,&sm,q,qm))continue;
                hc_add(answer,ask<0?chat_dup(neg?"反証":"一致"):hc_value(&s,&sm,(unsigned)ask),span,ask<0,id);
                if(answer->conflict||answer->failed)break;
            }
        }
    }
}
static void hc_rule(const Knowledge *k,const HmGraph *g,const HmCatalogRule *r,const EpTokens *q,HcAnswer *a){
    for(int ask=-1;ask<2&&!a->failed&&!a->conflict;ask++){
        const char *patterns=ask<0?r->polar:ask==0?r->ask_a:r->ask_b;
        HcAlternatives alt={patterns};const char *start;size_t length;
        unsigned expected=ask<0?3u:3u^(1u<<(unsigned)ask);
        while(hc_next(&alt,&start,&length)){
            HcPattern p;HcMatch qm={0};
            if(hc_pattern(start,length,&p)&&p.roles==expected&&hc_align(k,&p,q,&qm))hc_source(k,g,r->id,r->source,r->negative,3u,NULL,q,&qm,ask,a);
            if(a->failed||a->conflict)break;
        }
    }
}
bool hm_catalog_project(const Knowledge *k,const HmGraph *g,const char *question,Evidence *out,bool *polar){
    if(!g||!g->body||!question||!out||out->n||!polar)return false;
    if(strlen(question)>CHAT_TEXT_MAX||strlen(g->body)>CHAT_DOCUMENT_MAX)return true;
    EpTokens q=ep_tokens((EpSpan){question,question+strlen(question)});
    if(q.bad||q.n<3||q.n>HC_PATTERN_MAX)return true;
    /* Cheap gate: the catalog describes explicit WH and polar operations. */
    if(!EP_IS(q.w[0].k,"who","whom","what","which","where","when","why","how","whose","by","did","does","do","is","are","was","were","has","have","had"))return true;
    static HmCatalogDomain (*const domains[])(void)={
        hm_catalog_identity,hm_catalog_social,hm_catalog_place,hm_catalog_artifact,
        hm_catalog_transfer,hm_catalog_activity,hm_catalog_communication,hm_catalog_state,
        hm_catalog_knowledge,hm_catalog_phrasal,hm_catalog_institution,hm_catalog_nature,hm_catalog_properties1,hm_catalog_properties2,hm_catalog_properties3,hm_catalog_properties4
    };
    HcAnswer a={0};
    for(size_t d=0;d<sizeof domains/sizeof *domains&&!a.failed&&!a.conflict;d++){
        HmCatalogDomain domain=domains[d]();
        for(size_t i=0;i<domain.n&&!a.failed&&!a.conflict;i++)hc_rule(k,g,domain.rules+i,&q,&a);
    }
    bool ok=!a.failed;
    if(ok&&a.value&&!a.conflict&&hm_source_valid(g->body,a.proof)){
        ok=evidence_add(out,a.value,a.relation,a.proof,"hds-relation-catalog-v1");
        if(ok)*polar=a.polar;
    }
    free(a.value);free(a.proof);return ok;
}


/* Valency requests may bind fewer than all the source roles. Every bound
 * role must agree, and the requested role must be actually present in the
 * source. Polar requests must bind all roles. */
static bool hv_question_match(const Knowledge *k,const char *pattern,size_t length,
                              unsigned allowed,bool exact,const EpTokens *q,HcMatch *qm){
    HcPattern p;
    return hc_pattern(pattern,length,&p)&&p.roles&&!(p.roles&~allowed)&&
           (!exact||p.roles==allowed)&&hc_align(k,&p,q,qm);
}
static void hv_rule(const Knowledge *k,const HmGraph *g,const HmValencyRule *r,const EpTokens *q,HcAnswer *a){
    for(int ask=-1;ask<4&&!a->failed&&!a->conflict;ask++){
        if(ask>=0&&!(r->roles&(1u<<(unsigned)ask)))continue;
        const char *patterns=ask<0?r->polar:r->ask[ask];
        HcAlternatives alt={patterns};const char *start;size_t length;
        unsigned allowed=ask<0?r->roles:r->roles^(1u<<(unsigned)ask);
        while(hc_next(&alt,&start,&length)){
            HcMatch qm={0};
            if(hv_question_match(k,start,length,allowed,ask<0,q,&qm))
                hc_source(k,g,r->id,r->source,r->negative,r->roles,r->type,q,&qm,ask,a);
            if(a->failed||a->conflict)break;
        }
    }
}
static HmValencyDomain (*const hv_domains[])(void)={
        hm_valency_transfer,hm_valency_movement,hm_valency_creation,hm_valency_communication,
        hm_valency_social,hm_valency_protection,hm_valency_exchange,hm_valency_physical,hm_valency_change,
        hm_valency_knowledge,hm_valency_institution,hm_valency_nature,hm_valency_time,
        hm_valency_purpose,hm_valency_quad,hm_valency_attachment,
        hm_valency_evaluation,hm_valency_compliance,hm_valency_journey
};

static bool hv_grounded_source(const Knowledge *k,const char **cursor,const HmValencyRule *rule,
                               const char *patterns,const EpTokens *reference,const HcMatch *bound,
                               bool exact_source_roles,
                               EpTokens *source,HcMatch *match){
    EpSpan span;
    while(ep_sentence(cursor,&span)){
        *source=ep_tokens(span);
        if(!hc_source_clean(span,source))continue;
        HcAlternatives alt={patterns};
        const char *start;size_t length;
        while(hc_next(&alt,&start,&length)){
            if(!hc_source_align(k,start,length,rule->roles,rule->type,source,match))continue;
            if(exact_source_roles?hc_same_source_roles(source,match,reference,bound):
                                  hc_same_roles(source,match,reference,bound))return true;
        }
    }
    return false;
}

/* A WH answer cannot adopt an event both asserted and denied with the same
 * actor, protected entity and hazard. Each separately supported hazard is
 * still available to the ordinary collection provider. */
static bool hv_domain_conflict(const Knowledge *k,const char *body,const EpTokens *q,
                               HmValencyDomain domain,bool complete_request){
    for(size_t i=0;i<domain.n;i++){
        const HmValencyRule *rule=domain.rules+i;
        for(unsigned ask=0;ask<4;ask++){
            const unsigned bit=1u<<ask;
            if(!(rule->roles&bit))continue;
            HcAlternatives alt={rule->ask[ask]};
            const char *start;size_t length;
            while(hc_next(&alt,&start,&length)){
                HcMatch qm={0};
                if(!hv_question_match(k,start,length,rule->roles^bit,complete_request,q,&qm))continue;
                const char *next_negative=body;
                EpTokens negative;HcMatch denied;
                while(hv_grounded_source(k,&next_negative,rule,rule->negative,q,&qm,false,&negative,&denied)){
                    const char *next_positive=body;
                    EpTokens positive;HcMatch affirmed;
                    if(hv_grounded_source(k,&next_positive,rule,rule->source,
                                          &negative,&denied,true,&positive,&affirmed))return true;
                }
            }
        }
    }
    return false;
}

/* The existing protection guard retains its original scope. The new
 * domains use the same exact role-identity operation, including every
 * observed participant of an otherwise partially specified WH request. */
static bool hv_protection_conflict(const Knowledge *k,const char *body,const EpTokens *q){
    if(q->bad||q->n<3||q->n>HC_PATTERN_MAX||
       !EP_IS(q->w[0].k,"who","whom","what","from","by"))return false;
    bool from=false;
    for(size_t i=0;i<q->n;i++)if(ep_eq(q,i,"from"))from=true;
    return from&&hv_domain_conflict(k,body,q,hm_valency_protection(),true);
}
static bool hv_growth_conflict(const Knowledge*k,const char*body,const EpTokens*q){
    if(q->bad||q->n<3||q->n>HC_PATTERN_MAX||(!chat_ascii_word_match(body,"not")&&!strstr(body,"n't")&&!strstr(body,"n’t")&&!strstr(body,"N'T")&&!strstr(body,"N’T"))||
       !EP_IS(q->w[0].k,"who","whom","what","which","where","when","how","why","from","by","to","with","against","for","of","on","in","through","over","as","into","during"))return false;
    static HmValencyDomain (*const domains[])(void)={
        hm_valency_attachment,hm_valency_evaluation,hm_valency_compliance,hm_valency_journey,
        hm_valency_institution,hm_valency_knowledge,hm_valency_change
    };
    for(size_t i=0;i<sizeof domains/sizeof *domains;i++)
        if(hv_domain_conflict(k,body,q,domains[i](),false))return true;
    return false;
}
bool hm_valency_growth_conflict(const Knowledge*k,const char*body,const char*question){
    if(!body||!question||strlen(question)>CHAT_TEXT_MAX||strlen(body)>CHAT_DOCUMENT_MAX)return false;
    EpTokens q=ep_tokens((EpSpan){question,question+strlen(question)});
    return hv_growth_conflict(k,body,&q);
}

bool hm_valency_protection_conflict(const Knowledge *k,const char *body,const char *question){
    if(!body||!question||strlen(question)>CHAT_TEXT_MAX||strlen(body)>CHAT_DOCUMENT_MAX)return false;
    EpTokens q=ep_tokens((EpSpan){question,question+strlen(question)});
    return hv_protection_conflict(k,body,&q);
}

bool hm_valency_project(const Knowledge *k,const HmGraph *g,const char *question,Evidence *out,bool *polar){
    if(!g||!g->body||!question||!out||out->n||!polar)return false;
    if(strlen(question)>CHAT_TEXT_MAX||strlen(g->body)>CHAT_DOCUMENT_MAX)return true;
    EpTokens q=ep_tokens((EpSpan){question,question+strlen(question)});
    if(q.bad||q.n<3||q.n>HC_PATTERN_MAX)return true;
    if(!EP_IS(q.w[0].k,"who","whom","what","which","where","when","why","how","whose","by","to","from","with","for","in","on","at","about","against","of","through","over","as","into","during","did","does","do","is","are","was","were","has","have","had","will"))return true;
    if(hv_protection_conflict(k,g->body,&q)||hv_growth_conflict(k,g->body,&q))return true;
    HcAnswer a={0};
    for(size_t d=0;d<sizeof hv_domains/sizeof *hv_domains&&!a.failed&&!a.conflict;d++){
        HmValencyDomain domain=hv_domains[d]();
        for(size_t i=0;i<domain.n&&!a.failed&&!a.conflict;i++)hv_rule(k,g,domain.rules+i,&q,&a);
    }
    bool ok=!a.failed;
    if(ok&&a.value&&!a.conflict&&hm_source_valid(g->body,a.proof)){
        ok=evidence_add(out,a.value,a.relation,a.proof,"hds-valency-catalog-v1");
        if(ok)*polar=a.polar;
    }
    free(a.value);free(a.proof);return ok;
}

/* A legacy WH span can include two neighboring roles even though a role
 * marker explicitly requests only one. Correct only when (1) the whole
 * source has a unique valency projection, (2) a new-domain frame binds the
 * marked requested role, and (3) the old answer is the literal composition
 * of that role and another role in the same proof, or a strict literal
 * prefix of the requested role alone. This never substitutes an arbitrary
 * different candidate or changes an already-correct role. */
static bool hv_role_marked(const EpTokens *q,const char *marker,const char *type){
    if(!type||!marker||q->n<3)return false;
    const bool front=ep_eq(q,0,marker)&&
        (ep_eq(q,1,type)||(!strcmp(type,"who")&&ep_eq(q,1,"whom")));
    const bool back=ep_eq(q,q->n-1,marker)&&
        (ep_eq(q,0,type)||(!strcmp(type,"who")&&ep_eq(q,0,"whom")));
    return front||back;
}

static bool hv_two_roles_in_old(const EpTokens *source,const HcMatch *sm,
                                const HmValencyRule *rule,unsigned ask,
                                const char *old,bool *failed){
    for(unsigned other=1;other<4;other++){
        if(other==ask||!(sm->bound&(1u<<other)))continue;
        unsigned left=ask,right=other;
        if(sm->role[left].a>sm->role[right].a){left=other;right=ask;}
        EpRange x=sm->role[left],y=sm->role[right];
        /* Do not infer contamination for independent or remote spans.
         * The explicit second role marker must join the two captures. */
        if(x.z+1!=y.a||!rule->marker[right]||
           !ep_eq(source,x.z,rule->marker[right]))continue;
        size_t begin=x.a;
        if(begin&&rule->marker[left]&&ep_eq(source,begin-1,rule->marker[left]))begin--;
        for(size_t start=begin;start<=x.a;start++){
            EpSpan combined={source->w[start].raw.a,source->w[y.z-1].raw.z};
            char *value=hc_span(combined);
            if(!value){*failed=true;return false;}
            const bool same=hm_same(value,old);
            free(value);
            if(same)return true;
        }
    }
    return false;
}

/* A compatibility extractor may stop at a modifier or the first noun.
 * Repair only a strict source-token prefix of the independently bound
 * requested role. Reject a prefix that is also a different complete
 * participant; that is a role ambiguity, not a demonstrated truncation. */
static bool hv_truncated_role(const EpTokens *source,const HcMatch *sm,
                              unsigned ask,const EpTokens *prior,const char *old,
                              bool *failed){
    EpRange r=sm->role[ask];
    if(!prior->n||prior->n>=r.z-r.a)return false;
    EpSpan prefix={source->w[r.a].raw.a,source->w[r.a+prior->n-1].raw.z};
    char *value=hc_span(prefix);
    if(!value){*failed=true;return false;}
    bool same=hm_same(value,old);
    free(value);
    if(!same)return false;
    for(unsigned other=0;other<4;other++){
        if(other==ask||!(sm->bound&(1u<<other)))continue;
        value=hc_value(source,sm,other);
        if(!value){*failed=true;return false;}
        same=hm_same(value,old);
        free(value);
        if(same)return false;
    }
    return true;
}

bool hm_valency_growth_correction(const Knowledge*k,const char*body,const char*question,
                                  const char*old,Evidence*out){
    if(!k||!body||!question||!old||!out||out->n)return false;
    if(strlen(body)>CHAT_DOCUMENT_MAX||strlen(question)>CHAT_TEXT_MAX||
       strlen(old)>CHAT_TEXT_MAX)return true;
    EpTokens q=ep_tokens((EpSpan){question,question+strlen(question)});
    EpTokens prior=ep_tokens((EpSpan){old,old+strlen(old)});
    if(q.bad||q.n<3||q.n>HC_PATTERN_MAX||prior.bad||!prior.n)return true;
    const char *marker=NULL;
    if(ep_prep(q.w[0].k)&&EP_IS(q.w[1].k,"what","who","whom","where","when","how","why"))marker=q.w[0].k;
    else if(EP_IS(q.w[0].k,"what","who","whom","where","when","how","why")&&ep_prep(q.w[q.n-1].k))marker=q.w[q.n-1].k;
    if(!marker)return true;
    bool marker_present=false;
    for(size_t i=0;i<prior.n;i++)if(ep_eq(&prior,i,marker))marker_present=true;
    HmGraph graph={.body=body};Evidence candidate={0};bool polar=false;
    bool ok=hm_valency_project(k,&graph,question,&candidate,&polar);
    if(!ok||polar||candidate.n!=1||hm_same(candidate.e[0].value,old)||
       !hm_source_valid(body,candidate.e[0].document)){
        evidence_free(&candidate);return ok;
    }
    EpSpan proof={candidate.e[0].document,candidate.e[0].document+strlen(candidate.e[0].document)};
    EpTokens source=ep_tokens(proof);
    if(!hc_source_clean(proof,&source)){evidence_free(&candidate);return true;}
    static HmValencyDomain (*const domains[])(void)={
        hm_valency_attachment,hm_valency_evaluation,hm_valency_compliance,hm_valency_journey,
        hm_valency_institution,hm_valency_knowledge,hm_valency_change
    };
    bool corrected=false,failed=false;
    for(size_t d=0;d<sizeof domains/sizeof *domains&&!corrected&&!failed;d++){
        HmValencyDomain domain=domains[d]();
        for(size_t i=0;i<domain.n&&!corrected&&!failed;i++){
            const HmValencyRule *r=domain.rules+i;
            for(unsigned ask=1;ask<4&&!corrected&&!failed;ask++){
                if(!(r->roles&(1u<<ask))||!hv_role_marked(&q,r->marker[ask],r->type[ask]))continue;
                HcAlternatives queries={r->ask[ask]};const char *p;size_t len;
                while(!corrected&&!failed&&hc_next(&queries,&p,&len)){
                    HcMatch qm={0};
                    if(!hv_question_match(k,p,len,r->roles^(1u<<ask),false,&q,&qm))continue;
                    HcAlternatives sources={r->source};
                    while(!corrected&&!failed&&hc_next(&sources,&p,&len)){
                        HcMatch sm={0};
                        if(!hc_source_align(k,p,len,r->roles,r->type,&source,&sm)||
                           !hc_same_roles(&source,&sm,&q,&qm))continue;
                        char *value=hc_value(&source,&sm,ask);
                        if(!value){failed=true;break;}
                        const bool same=hm_same(value,candidate.e[0].value);
                        free(value);
                        if(same&&marker_present&&prior.n>=3)
                            corrected=hv_two_roles_in_old(&source,&sm,r,ask,old,&failed);
                        if(same&&!corrected&&!failed&&!marker_present)
                            corrected=hv_truncated_role(&source,&sm,ask,&prior,old,&failed);
                        /* A prospective marked-role question can be mistaken
                         * for an agent question by a compatibility reader.
                         * Repair only the explicitly bound source agent. */
                        if(same&&!corrected&&!failed&&strstr(r->id,"・未来")&&
                           (qm.bound&1u)&&(sm.bound&1u)){
                            char *agent=hc_value(&source,&sm,0);
                            if(!agent){failed=true;break;}
                            corrected=hm_same(agent,old);
                            free(agent);
                        }
                    }
                }
            }
        }
    }
    if(corrected&&!failed){*out=candidate;candidate=(Evidence){0};}
    evidence_free(&candidate);
    return !failed;
}

/* Carry a proven source event through short subsequent role questions.
 * Reconstruct the original anchored interaction; neither the previous
 * answer nor a pronoun is promoted to a new source fact. */
static bool hv_fragment(const EpTokens *q,const HmValencyRule *r,unsigned role){
    size_t i=ep_eq(q,0,"and")?1u:0u;
    if(i>=q->n)return false;
    const char *type=role==0?"who":r->type[role]?r->type[role]:role==1?"what":NULL;
    if(!type)return false;
    const char *marker=r->marker[role];
    if(q->n-i==1)return ep_eq(q,i,type)||(strcmp(type,"who")==0&&ep_eq(q,i,"whom"));
    if(q->n-i!=2||!marker)return false;
    return (ep_eq(q,i,marker)&&(ep_eq(q,i+1,type)||(!strcmp(type,"who")&&ep_eq(q,i+1,"whom"))))||
           (ep_eq(q,i+1,marker)&&(ep_eq(q,i,type)||(!strcmp(type,"who")&&ep_eq(q,i,"whom"))));
}
bool hm_valency_followup(const Knowledge *k,const HmGraph *g,const char *oldq,const char *oldanswer,const char *proof,const char *question,Evidence *out){
    if(!k||!g||!oldq||!oldanswer||!proof||!question||!out||out->n)return false;
    if(!hm_source_valid(g->body,proof))return true;
    EpTokens q=ep_tokens((EpSpan){question,question+strlen(question)});
    if(q.bad||!q.n||q.n>3)return true;
    size_t w=ep_eq(&q,0,"and")?1u:0u;
    if(w>=q.n||!EP_IS(q.w[w].k,"who","whom","what","where","when","why","how","to","from","with","for","in","on","at","by","about","during","through"))return true;
    EpTokens old=ep_tokens((EpSpan){oldq,oldq+strlen(oldq)});
    EpSpan src={proof,proof+strlen(proof)};EpTokens source=ep_tokens(src);
    if(old.bad||!hc_source_clean(src,&source))return true;
    HcAnswer a={0};
    for(size_t d=0;d<sizeof hv_domains/sizeof *hv_domains&&!a.failed&&!a.conflict;d++){
        HmValencyDomain dom=hv_domains[d]();
        for(size_t n=0;n<dom.n&&!a.failed&&!a.conflict;n++){
            const HmValencyRule *r=dom.rules+n;
            for(unsigned ask=0;ask<4&&!a.failed&&!a.conflict;ask++){
                if(!(r->roles&(1u<<ask)))continue;
                HcAlternatives queries={r->ask[ask]};const char *start;size_t len;
                while(hc_next(&queries,&start,&len)&&!a.failed&&!a.conflict){
                    HcPattern p;HcMatch qm={0};
                    if(!hc_pattern(start,len,&p)||(p.roles&~(r->roles^(1u<<ask)))||!hc_align(k,&p,&old,&qm))continue;
                    HcAlternatives sources={r->source};
                    while(hc_next(&sources,&start,&len)&&!a.failed&&!a.conflict){
                        HcMatch sm={0};
                        if(!hc_pattern(start,len,&p)||p.roles!=r->roles||!hc_align(k,&p,&source,&sm)||
                           !hv_types(&source,&sm,r->type)||!hc_same_roles(&source,&sm,&old,&qm))continue;
                        char *prior=hc_value(&source,&sm,ask);
                        bool same=prior&&hm_same(prior,oldanswer);free(prior);if(!same)continue;
                        for(unsigned role=0;role<4&&!a.failed&&!a.conflict;role++){
                            if(role==ask||!(r->roles&(1u<<role))||!hv_fragment(&q,r,role))continue;
                            hc_add(&a,hc_value(&source,&sm,role),src,false,r->id);
                        }
                    }
                }
            }
        }
    }
    bool ok=!a.failed;
    if(ok&&a.value&&!a.conflict)ok=evidence_add(out,a.value,a.relation,a.proof,"hds-valency-context-v1");
    free(a.value);free(a.proof);return ok;
}
