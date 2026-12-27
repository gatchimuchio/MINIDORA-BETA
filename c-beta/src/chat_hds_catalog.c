/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_catalog.h"
#include "chat_exp_polar_private.h"

/* Compositional finite grammar. Literal tokens anchor both endpoints;
   variables are source positions, never generated answers. Reject
   ambiguous segmentation instead of selecting a convenient substring. */
#define HC_PATTERN_MAX 32u
#define HC_NP_MAX 18u
typedef struct {char word[80];int role;bool possessive;} HcAtom;
typedef struct {HcAtom v[HC_PATTERN_MAX];size_t n;unsigned roles;} HcPattern;
typedef struct {EpRange role[2];unsigned bound,possessive;} HcMatch;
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
        if((len==2||(len==4&&s[a+2]=='\''&&s[a+3]=='s'))&&s[a]=='$'&&(s[a+1]=='A'||s[a+1]=='B')){
            v->possessive=len==4;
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
static void hc_search(const HcPattern *p,const EpTokens *t,size_t pi,size_t ti,HcMatch m,HcMatches *found){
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
        if(ep_eq(t,ti,v->word))hc_search(p,t,pi+1,ti+1,m,found);
        return;
    }
    size_t limit=t->n-(p->n-pi-1);
    if(limit-ti>HC_NP_MAX)limit=ti+HC_NP_MAX;
    for(size_t end=ti+1;end<=limit;end++){
        if(pi+1<p->n&&p->v[pi+1].role<0&&!ep_eq(t,end,p->v[pi+1].word))continue;
        if(!hc_np(t,ti,end)||(v->possessive&&!hc_possessive(t->w+end-1)))continue;
        HcMatch next=m;next.role[v->role]=(EpRange){ti,end};next.bound|=1u<<(unsigned)v->role;
        if(v->possessive)next.possessive|=1u<<(unsigned)v->role;
        hc_search(p,t,pi+1,end,next,found);
    }
}
static bool hc_align(const HcPattern *p,const EpTokens *t,HcMatch *m){
    if(t->bad||!t->n)return false;
    HcMatches found={0};HcMatch zero={0};
    hc_search(p,t,0,0,zero,&found);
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
    for(unsigned r=0;r<2;r++){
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
static void hc_source(const HmGraph *g,const HmCatalogRule *rule,const EpTokens *q,const HcMatch *qm,int ask,HcAnswer *answer){
    const char *sentence=g->body;EpSpan span;
    while(!answer->failed&&!answer->conflict&&ep_sentence(&sentence,&span)){
        EpTokens s=ep_tokens(span);
        if(!hc_source_clean(span,&s))continue;
        for(unsigned neg=0;neg<2&&!answer->failed&&!answer->conflict;neg++){
            if(neg&&ask>=0)break;
            HcAlternatives a={neg?rule->negative:rule->source};
            const char *start;size_t length;
            while(hc_next(&a,&start,&length)){
                HcPattern p;HcMatch sm={0};
                if(!hc_pattern(start,length,&p)||p.roles!=3||!hc_align(&p,&s,&sm)||
                   !hc_same_roles(&s,&sm,q,qm))continue;
                hc_add(answer,ask<0?chat_dup(neg?"反証":"一致"):hc_value(&s,&sm,(unsigned)ask),span,ask<0,rule->id);
                if(answer->conflict||answer->failed)break;
            }
        }
    }
}
static void hc_rule(const HmGraph *g,const HmCatalogRule *r,const EpTokens *q,HcAnswer *a){
    for(int ask=-1;ask<2&&!a->failed&&!a->conflict;ask++){
        const char *patterns=ask<0?r->polar:ask==0?r->ask_a:r->ask_b;
        HcAlternatives alt={patterns};const char *start;size_t length;
        unsigned expected=ask<0?3u:3u^(1u<<(unsigned)ask);
        while(hc_next(&alt,&start,&length)){
            HcPattern p;HcMatch qm={0};
            if(hc_pattern(start,length,&p)&&p.roles==expected&&hc_align(&p,q,&qm))hc_source(g,r,q,&qm,ask,a);
            if(a->failed||a->conflict)break;
        }
    }
}
bool hm_catalog_project(const Knowledge *k,const HmGraph *g,const char *question,Evidence *out,bool *polar){
    (void)k;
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
        for(size_t i=0;i<domain.n&&!a.failed&&!a.conflict;i++)hc_rule(g,domain.rules+i,&q,&a);
    }
    bool ok=!a.failed;
    if(ok&&a.value&&!a.conflict&&hm_source_valid(g->body,a.proof)){
        ok=evidence_add(out,a.value,a.relation,a.proof,"hds-relation-catalog-v1");
        if(ok)*polar=a.polar;
    }
    free(a.value);free(a.proof);return ok;
}
