/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_next_relation_private.h"

/* Document-local identity binding for compound noun phrases. A name,
 * relational description and possessive paraphrase share a coordinate
 * only when the text explicitly binds them. Every subsequent answer
 * retains both the binding sentence and its own assertion sentence. */
#define NEC_KEY 384u
#define NEC_MAX 128u
typedef struct{char*name;char key[NEC_KEY];const char*a,*z;bool historical;} NecAlias;
typedef struct{NecAlias v[NEC_MAX];size_t n;bool failed,overflow;} NecGraph;
typedef struct{size_t a,z;} NecRange;
typedef struct{char*value,*proof;bool conflict,failed;} NecAnswer;
bool reading_next_relation_roles(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static bool nec_genitive(const char*s){size_t n=strlen(s);return n>=3&&!strcmp(s+n-2,"'s");}
static bool nec_add_key(char out[NEC_KEY],size_t*n,const char*s,size_t len){
    if(*n+len+(*n?1:0)>=NEC_KEY)return false;
    if(*n)out[(*n)++]=' ';
    memcpy(out+*n,s,len);*n+=len;out[*n]=0;return true;
}
static bool nec_key(const NrxTokens*t,NrxSpan x,char key[NEC_KEY]){
    x=nrx_strip(t,x);size_t n=0;key[0]=0;
    if(x.a>=x.z||x.z>t->n||x.z-x.a>16)return false;
    size_t owner=SIZE_MAX;
    for(size_t j=x.a;j+1<x.z;j++)if(nec_genitive(t->w[j].k)){owner=j;break;}
    if(owner!=SIZE_MAX){
        for(size_t j=owner+1;j<x.z;j++)
            if(!nrx_det(t->w[j].k)&&!nec_add_key(key,&n,t->w[j].k,strlen(t->w[j].k)))return false;
        if(!nec_add_key(key,&n,"of",2))return false;
        for(size_t j=x.a;j<=owner;j++)
            if(!nrx_det(t->w[j].k)&&!nec_add_key(key,&n,t->w[j].k,strlen(t->w[j].k)-(j==owner?2:0)))return false;
    }else{
        for(size_t j=x.a;j<x.z;j++){
            if(nrx_det(t->w[j].k))continue;
            if(!nec_add_key(key,&n,t->w[j].k,strlen(t->w[j].k)))return false;
        }
    }
    return n>0;
}
static bool nec_name(const NrxTokens*t,NrxSpan s){
    s=nrx_strip(t,s);if(s.a>=s.z||s.z-s.a>7)return false;
    for(size_t j=s.a;j<s.z;j++){
        if(!t->w[j].name&&!NRX_IS(t->w[j].k,"of","the","van","von","de","del","da"))return false;
        if(nec_genitive(t->w[j].k)||nrx_aux(t->w[j].k)||nrx_conj(t->w[j].k))return false;
    }
    return !NRX_IS(t->w[s.a].k,"he","she","it","they","we","i","you","this","that","there","here","after","before","when");
}
static bool nec_description(const Knowledge*k,const NrxTokens*t,NrxSpan s){
    s=nrx_strip(t,s);if(s.a>=s.z||s.z-s.a<2||s.z-s.a>16||nec_name(t,s))return false;
    if(nrx_finite(k,t,s.a)&&!t->w[s.a].name&&!nec_genitive(t->w[s.a].k))return false;
    bool substantive=false;
    for(size_t j=s.a;j<s.z;j++){
        const char*w=t->w[j].k;
        if(nrx_conj(w)||nrx_aux(w)||(nrx_prep(w)&&!NRX_IS(w,"of","from","in","at","with","for"))||
           (j>s.a&&nrx_gap(t,j,",;:()\"")))return false;
        if(j>s.a&&nrx_finite(k,t,j)&&!nrx_det(t->w[j-1].k)&&!t->w[j].name&&!nec_genitive(w))return false;
        if(!nrx_det(w)&&!nrx_prep(w)&&!nec_genitive(w)&&!t->w[j].name)substantive=true;
    }
    return substantive;
}
static void nec_graph_free(NecGraph*g){for(size_t j=0;j<g->n;j++)free(g->v[j].name);}
static void nec_store(NecGraph*g,const char*name,const char*key,const char*a,const char*z,bool historical){
    if(!name||!*name||!key||!*key||!strchr(key,' ')||g->overflow||g->failed)return;
    for(size_t j=0;j<g->n;j++)if(!strcmp(g->v[j].key,key)&&chat_equal(g->v[j].name,name)&&g->v[j].historical==historical)return;
    if(g->n==NEC_MAX){g->overflow=true;return;}
    NecAlias*x=&g->v[g->n++];
    x->name=chat_dup(name);if(!x->name){g->failed=true;return;}
    strcpy(x->key,key);x->a=a;x->z=z;x->historical=historical;
}
static void nec_bind(const Knowledge*k,NecGraph*g,const NrxTokens*t,NrxSpan named,NrxSpan desc,const char*a,const char*z,bool historical){
    if(!nec_name(t,named)||!nec_description(k,t,desc))return;
    char key[NEC_KEY];char*name=nrx_slice(t,named);
    if(name&&nec_key(t,desc,key))nec_store(g,name,key,a,z,historical);
    free(name);
}
static size_t nec_np_end(const Knowledge*k,const NrxTokens*t,size_t a){
    size_t j=a;
    while(j<t->n){
        const char*s=t->w[j].k;
        if(j>a&&(nrx_gap(t,j,",;:()")||nrx_conj(s)||nrx_cop(s)||
           (nrx_finite(k,t,j)&&!nrx_det(t->w[j-1].k)&&!t->w[j].name&&!nec_genitive(s))))break;
        if(nrx_prep(s)&&!NRX_IS(s,"of","from","in","at","with","for"))break;
        j++;
    }
    return j;
}
static const char*nec_relation(const char*s){
    static const struct{const char*role;const char*const forms[6];} roles[]={
        {"owner",{"own","owns","owned",NULL}},
        {"founder",{"found","founds","founded","established",NULL}},
        {"designer",{"design","designs","designed",NULL}},
        {"inventor",{"invent","invents","invented",NULL}},
        {"author",{"author","authors","authored","wrote","written",NULL}},
        {"composer",{"compose","composes","composed",NULL}},
        {"director",{"direct","directs","directed",NULL}},
        {"manager",{"manage","manages","managed",NULL}},
        {"leader",{"lead","leads","led",NULL}},
        {"builder",{"build","builds","built",NULL}},
        {"manufacturer",{"manufacture","manufactures","manufactured",NULL}},
        {"creator",{"create","creates","created",NULL}}
    };
    for(size_t j=0;j<sizeof roles/sizeof roles[0];j++)if(nrx_is(s,roles[j].forms))return roles[j].role;
    return NULL;
}
static void nec_rel_binding(NecGraph*g,const NrxTokens*t,NrxSpan named,NrxSpan obj,const char*role,const char*a,const char*z,bool historical){
    if(!role||!nec_name(t,named)||!nrx_np(t,obj))return;
    obj=nrx_strip(t,obj);if(obj.a>=obj.z||NRX_IS(t->w[obj.a].k,"he","she","it","they","him","her","them","there","someone","something"))return;
    char actual[NEC_KEY],key[NEC_KEY]={0};size_t n=0;char*name=nrx_slice(t,named);
    if(name&&nec_key(t,obj,actual)&&nec_add_key(key,&n,role,strlen(role))&&nec_add_key(key,&n,"of",2)&&nec_add_key(key,&n,actual,strlen(actual)))nec_store(g,name,key,a,z,historical);
    free(name);
}
static void nec_observe(const Knowledge*k,NecGraph*g,const NrxTokens*t,const char*a,const char*z){
    if(t->overflow||t->n<3||nrx_risky(t))return;
    for(size_t j=1;j<t->n&&j<=18;j++){
        if(nrx_cop(t->w[j].k)&&j+1<t->n){
            size_t end=nec_np_end(k,t,j+1);
            bool hist=NRX_IS(t->w[j].k,"was","were");
            if(end==t->n){
                nec_bind(k,g,t,(NrxSpan){0,j},(NrxSpan){j+1,end},a,z,hist);
                nec_bind(k,g,t,(NrxSpan){j+1,end},(NrxSpan){0,j},a,z,hist);
            }
            /* Explicit relation in a passive construction: X was designed
               by Y, X was built by Y; no inferred possession. */
            const char*role=nec_relation(t->w[j+1].k);
            if(role&&j+3<t->n&&nrx_eq(t,j+2,"by")&&nec_name(t,(NrxSpan){j+3,t->n}))
                nec_rel_binding(g,t,(NrxSpan){j+3,t->n},(NrxSpan){0,j},role,a,z,NRX_IS(role,"owner","manager","leader"));
            break;
        }
        if(nrx_finite(k,t,j)&&!nrx_det(t->w[j-1].k)&&!t->w[j].name){
            const char*role=nec_relation(t->w[j].k);
            if(role&&j+1<t->n&&nrx_np(t,(NrxSpan){j+1,t->n}))
                nec_rel_binding(g,t,(NrxSpan){0,j},(NrxSpan){j+1,t->n},role,a,z,NRX_IS(t->w[j].k,"owned","managed","led"));
            if(j+2<t->n&&NRX_IS(t->w[j].k,"belongs","belong","belonged")&&nrx_eq(t,j+1,"to"))
                nec_rel_binding(g,t,(NrxSpan){j+2,t->n},(NrxSpan){0,j},"owner",a,z,nrx_eq(t,j,"belonged"));
            break;
        }
    }
    /* Closed apposition, including an embedded object. Restrict a name
       to its own contiguous tokens instead of absorbing the matrix verb. */
    for(size_t j=1;j<t->n&&j<=32;j++){
        if(!nrx_gap(t,j,",("))continue;
        size_t end=j+1;
        while(end<t->n&&!nrx_gap(t,end,",)"))end++;
        if(end==t->n){
            /* terminal, comma-separated description is an apposition
               only when it is a clean compound noun phrase */
            if(!nec_description(k,t,(NrxSpan){j,end}))continue;
        }
        if(nec_name(t,(NrxSpan){j,end})){
            nec_bind(k,g,t,(NrxSpan){j,end},(NrxSpan){0,j},a,z,false);
        }
        size_t name_start=j;
        while(name_start&&t->w[name_start-1].name&&!nrx_det(t->w[name_start-1].k))name_start--;
        if(name_start<j)nec_bind(k,g,t,(NrxSpan){name_start,j},(NrxSpan){j,end},a,z,false);
    }
}
static bool nec_unique(const NecGraph*g,size_t i,bool past){
    const NecAlias*x=g->v+i;if(x->historical&&!past)return false;
    for(size_t j=0;j<g->n;j++)if(i!=j&&!strcmp(x->key,g->v[j].key)&&!chat_equal(x->name,g->v[j].name)&&(!g->v[j].historical||past))return false;
    return true;
}
static bool nec_boundary(const Knowledge*k,const NrxTokens*t,size_t a,size_t z){
    if(a>0&&!nrx_gap(t,a,",(")&&!nrx_aux(t->w[a-1].k)&&!nrx_prep(t->w[a-1].k)&&
       !NRX_IS(t->w[a-1].k,"what","who","whom","which","where","when","how")&&!nrx_finite(k,t,a-1))return false;
    if(z<t->n&&!nrx_gap(t,z,",)")&&!nrx_prep(t->w[z].k)&&!nrx_finite(k,t,z)&&
       !nrx_conj(t->w[z].k)&&!lexical_verb_known(k,t->w[z].k,LX_BASE|LX_PART|LX_ING))return false;
    return true;
}
static bool nec_find(const Knowledge*k,const NrxTokens*t,const char*key,NecRange*r){
    size_t matches=0;
    for(size_t a=0;a<t->n;a++){
        if(a&&nrx_det(t->w[a-1].k))continue;
        for(size_t z=a+2;z<=t->n&&z-a<=16;z++){
            char candidate[NEC_KEY];
            if(!nec_key(t,(NrxSpan){a,z},candidate)||strcmp(candidate,key)||!nec_boundary(k,t,a,z))continue;
            *r=(NecRange){a,z};matches++;
        }
    }
    return matches==1;
}
static bool nec_find_name(const Knowledge*k,const NrxTokens*t,const char*name,NecRange*r){
    NrxTokens nt=nrx_tokenize(name,name+strlen(name));size_t matches=0;
    for(size_t a=0;a<t->n;a++)for(size_t z=a+1;z<=t->n&&z-a<=nt.n+1;z++){
        if(a&&nrx_det(t->w[a-1].k))continue;
        if(nrx_same(t,(NrxSpan){a,z},&nt,(NrxSpan){0,nt.n})&&nec_boundary(k,t,a,z)){*r=(NecRange){a,z};matches++;}
    }
    return matches==1;
}
static char*nec_replace(const NrxTokens*t,NecRange x,const char*replacement,const char*a,const char*z){
    ChatBuf b={0};
    if(!cb_addn(&b,a,(size_t)(t->w[x.a].a-a))||!cb_add(&b,replacement)||!cb_addn(&b,t->w[x.z-1].z,(size_t)(z-t->w[x.z-1].z))){free(b.s);return NULL;}
    return cb_take(&b);
}
static char*nec_projection(const Knowledge*k,const NrxTokens*t,const NecAlias*x,const char*a,const char*z){
    NecRange r={0};
    if(!nec_find(k,t,x->key,&r))return NULL;
    /* Remove a paired name/apposition as one local expression. */
    NecRange n={0};
    if(nec_find_name(k,t,x->name,&n)){
        if(n.z==r.a&&nrx_gap(t,r.a,",(")&&r.z<t->n&&nrx_gap(t,r.z,",)"))r.a=n.a;
        else if(r.z==n.a&&nrx_gap(t,n.a,",(")&&n.z<t->n&&nrx_gap(t,n.z,",)"))r.z=n.z;
        if(r.z<t->n&&nrx_gap(t,r.z,",)")){
            ChatBuf b={0};
            if(cb_addn(&b,a,(size_t)(t->w[r.a].a-a))&&cb_add(&b,x->name)&&cb_add(&b," ")&&
               cb_addn(&b,t->w[r.z].a,(size_t)(z-t->w[r.z].a)))return cb_take(&b);
            free(b.s);return NULL;
        }
        return NULL; /* same sentence mentions both distinct coordinates */
    }
    return nec_replace(t,r,x->name,a,z);
}
static bool nec_contains(const char*a,const char*z,const char*value){
    if(!value||!*value)return false;
    size_t n=strlen(value);
    for(const char*p=a;(p=strstr(p,value))&&p+n<=z;p++){
        if((p==a||!nrx_word((unsigned char)p[-1]))&&(p+n==z||!nrx_word((unsigned char)p[n])))return true;
    }
    return false;
}
static void nec_answer(NecAnswer*r,const char*v,const NecAlias*x,const char*a,const char*z){
    if(!v||!*v||r->failed||r->conflict)return;
    if(r->value){if(!chat_equal(r->value,v))r->conflict=true;return;}
    ChatBuf b={0};
    bool ok=cb_addn(&b,x->a,(size_t)(x->z-x->a));
    if(ok&&(x->a!=a||x->z!=z))ok=cb_add(&b,"\n")&&cb_addn(&b,a,(size_t)(z-a));
    r->value=chat_dup(v);r->proof=ok?cb_take(&b):NULL;
    if(!ok)free(b.s);
    if(!r->value||!r->proof)r->failed=true;
}
static void nec_eval(const Knowledge*k,const char*source,const char*q,const NecAlias*x,const char*a,const char*z,NecAnswer*r,bool name_only){
    Evidence e={0};bool p=false;
    bool ok=reading_next_relation_roles(k,source,NULL,q,&e,&p);
    if(!ok)r->failed=true;
    if(ok&&!p)for(size_t j=0;j<e.n;j++){
        const char*v=e.e[j].value;
        if(name_only&&!chat_equal(v,x->name))continue;
        if(nec_contains(a,z,v))nec_answer(r,v,x,a,z);
        else if(chat_equal(v,x->name))nec_answer(r,v,x,a,z); /* supplied by binding */
    }
    evidence_free(&e);
}
bool reading_next_entity_composition(const Knowledge*k,const char*body,const ReadIndex*idx,const char*q,Evidence*out,bool*polar){
    (void)idx;*polar=false;
    if(!k||!body||!q||out->n||strlen(body)>CHAT_DOCUMENT_MAX)return true;
    NrxTokens qt=nrx_tokenize(q,q+strlen(q));
    if(qt.overflow||qt.n<4||nrx_risky(&qt)||!NRX_IS(qt.w[0].k,"what","who","whom","where","when","which","how")||!nrx_aux(qt.w[1].k))return true;
    bool past=NRX_IS(qt.w[1].k,"was","were","did","had");NecGraph g={0};
    const char*p=body,*a,*z;
    while(!g.failed&&!g.overflow&&nrx_sentence(&p,&a,&z)){
        NrxTokens t=nrx_tokenize(a,z);nec_observe(k,&g,&t,a,z);
    }
    NecAnswer result={0};
    if(!g.failed&&!g.overflow)for(size_t i=0;i<g.n&&!result.failed&&!result.conflict;i++){
        const NecAlias*x=g.v+i;NecRange qr={0};
        if(!nec_unique(&g,i,past))continue;
        bool descriptive=nec_find(k,&qt,x->key,&qr);
        bool named=nec_find_name(k,&qt,x->name,&qr);
        if(descriptive)nec_find(k,&qt,x->key,&qr);
        char*query=descriptive?nec_replace(&qt,qr,x->name,q,q+strlen(q)):chat_dup(q);
        if(!query){result.failed=true;break;}
        p=body;size_t attempts=0;
        while(!result.failed&&!result.conflict&&attempts<128&&nrx_sentence(&p,&a,&z)){
            NrxTokens t=nrx_tokenize(a,z);
            if(t.overflow||nrx_risky(&t))continue;
            char*projected=nec_projection(k,&t,x,a,z);
            if(projected){nec_eval(k,projected,query,x,a,z,&result,!descriptive&&!named);free(projected);attempts++;continue;}
            if(descriptive&&nec_find_name(k,&t,x->name,&qr)){
                char*source=chat_slice(a,(size_t)(z-a));
                if(!source){result.failed=true;break;}
                nec_eval(k,source,query,x,a,z,&result,false);free(source);attempts++;
            }
        }
        free(query);
    }
    bool ok=!g.failed&&!result.failed;
    if(ok&&!result.conflict&&result.value)ok=evidence_add(out,result.value,"提示資料（複合名詞句と実体の明示結合）",result.proof,"reading-entity-composition-v1");
    nec_graph_free(&g);free(result.value);free(result.proof);return ok;
}
