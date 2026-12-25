/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* Alternative questions are an operation over one independently grounded
 * proposition per operand. Keep shared prefixes/suffixes, source polarity
 * and exact source proof. Never treat an unsupported option as false. */
bool reading_broad_polar(const Knowledge*,const char*,const char*,Evidence*,bool*);
bool reading_grounded_reason(const Knowledge*,const char*,const char*,Evidence*,bool*);
bool reading_broad_extract(const Knowledge*,const char*,const char*,Evidence*);
#define CH_WORDS 96u
#define CH_OPTS 12u
#define CH_PLANS 128u
typedef struct {const char *a,*z;char key[64];bool upper;} ChWord;
typedef struct {ChWord w[CH_WORDS];size_t n;} ChTokens;
typedef struct {size_t a,z;} ChRange;
typedef struct {ChRange v[CH_OPTS];size_t n;size_t a,z;} ChPlan;
typedef struct {char*answer;Evidence e;bool conflict;} ChChoice;
static bool ch_eq(const ChWord*w,const char*s){return !strcmp(w->key,s);}
static bool ch_in(const ChWord*w,const char*const*v){for(size_t i=0;v[i];i++)if(ch_eq(w,v[i]))return true;return false;}
#define CH_IS(w,...) ch_in((w),(const char*const[]){__VA_ARGS__,NULL})
static bool ch_char(unsigned char c){return isalnum(c)||c>=128||c=='-'||c=='\'';}
static bool ch_aux(const ChWord*w){return CH_IS(w,"is","am","are","was","were","do","does","did","have","has","had","can","could","will","would","may","might","must","should","shall");}
static bool ch_do(const ChWord*w){return CH_IS(w,"do","does","did");}
static bool ch_be(const ChWord*w){return CH_IS(w,"is","am","are","was","were");}
static bool ch_article(const ChWord*w){return CH_IS(w,"a","an","the","my","your","his","her","its","our","their","this","that","these","those");}
static bool ch_prep(const ChWord*w){return CH_IS(w,"at","in","on","to","from","until","before","after","with","without","around","under","over","by","of","for","through","inside","outside","near","against","about","during","between","among","as");}
static bool ch_pron(const ChWord*w){return CH_IS(w,"i","we","you","he","she","it","they","him","her","them","us");}
static bool ch_wh(const ChWord*w){return CH_IS(w,"who","whom","what","which","where","when","how","whose","why");}
static bool ch_finite(const Knowledge*k,const ChWord*w){return ch_aux(w)||lexical_verb_known(k,w->key,LX_BASE|LX_THIRD|LX_PAST|LX_PART|LX_ING);}
static bool ch_base(const Knowledge*k,const ChWord*w){return lexical_verb_known(k,w->key,LX_BASE);}
static bool ch_tokenize(const char*s,ChTokens*t){
    if(!s)return false;
    while(*s){
        while(*s&&!ch_char((unsigned char)*s)){
            if(strchr("\"()[]{};",*s))return false;
            s++;
        }
        if(!*s)break;
        if(t->n==CH_WORDS)return false;
        ChWord*w=t->w+t->n++;w->a=s;w->upper=isupper((unsigned char)*s)!=0;size_t n=0;
        while(*s&&ch_char((unsigned char)*s)){if(n+1==sizeof w->key)return false;w->key[n++]=(char)tolower((unsigned char)*s++);}
        w->z=s;w->key[n]=0;
    }
    return t->n>=3;
}
static bool ch_gap(const ChWord*a,const ChWord*b,const char*marks){for(const char*p=a->z;p<b->a;p++)if(strchr(marks,*p))return true;return false;}
static bool ch_join(const ChWord*w){return ch_eq(w,"or");}
static bool ch_plan(const ChTokens*t,size_t a,size_t z,ChPlan*p){
    *p=(ChPlan){.a=a,.z=z};
    if(a>=z||z>t->n)return false;
    size_t begin=a;bool got_or=false;
    for(size_t i=a;i<z;i++){
        bool word=ch_join(t->w+i),comma=i>begin&&ch_gap(t->w+i-1,t->w+i,",");
        if(word)got_or=true;
        if(word||comma){
            if(i>begin){if(p->n==CH_OPTS)return false;p->v[p->n++]=(ChRange){begin,i};}
            else if(!word)return false;
            begin=word?i+1:i;
        }
        if(CH_IS(t->w+i,"if","unless","whether","but","nor","because","either","and"))return false;
    }
    if(begin>=z||!got_or||p->n==CH_OPTS)return false;
    p->v[p->n++]=(ChRange){begin,z};
    if(p->n<2)return false;
    for(size_t j=0;j<p->n;j++){
        ChRange r=p->v[j];
        if(r.a>=r.z||(r.z-r.a==1&&ch_eq(t->w+r.a,"not")))return false;
    }
    return true;
}
static bool ch_range_add(ChatBuf*b,const ChTokens*t,size_t a,size_t z){
    return a<z&&z<=t->n&&cb_addn(b,t->w[a].a,(size_t)(t->w[z-1].z-t->w[a].a));
}
static char *ch_range_dup(const ChTokens*t,ChRange r){return chat_slice(t->w[r.a].a,(size_t)(t->w[r.z-1].z-t->w[r.a].a));}
static bool ch_same(const char*a,const char*b){
    /* Definite/indefinite markers do not change the selected label. */
    while(!strncmp(a,"the ",4)||!strncmp(a,"The ",4))a+=4;
    while(!strncmp(b,"the ",4)||!strncmp(b,"The ",4))b+=4;
    if(!strncmp(a,"a ",2)||!strncmp(a,"A ",2))a+=2;
    if(!strncmp(b,"a ",2)||!strncmp(b,"A ",2))b+=2;
    if(!strncmp(a,"an ",3)||!strncmp(a,"An ",3))a+=3;
    if(!strncmp(b,"an ",3)||!strncmp(b,"An ",3))b+=3;
    return chat_equal(a,b);
}
static bool ch_option_shape(const Knowledge*k,const ChTokens*t,const ChPlan*p,bool pred){
    const ChWord*f=t->w+p->v[0].a;size_t size=p->v[0].z-p->v[0].a;
    bool det=ch_article(f),prep=ch_prep(f),name=f->upper,neg=ch_eq(f,"not");
    for(size_t i=0;i<p->n;i++){
        ChRange r=p->v[i];const ChWord*w=t->w+r.a;
        if(ch_eq(w,"not")){if(++r.a==r.z)return false;w=t->w+r.a;}
        if(ch_aux(w)||ch_wh(w)||ch_join(w))return false;
        if(pred){if(ch_do(t->w)){if(!ch_base(k,w))return false;}else if(!ch_finite(k,w))return false;}
        else if(!neg&&!ch_eq(t->w+p->v[i].a,"not")){
            bool other_det=ch_article(w);
            if(prep!=ch_prep(w))return false;
            if(det!=other_det){
                /* A bare nominal and a determined nominal can occupy the
                 * same referential slot ("a coat or shoes"). For the bare
                 * side require lexical noun evidence, not arbitrary words. */
                ChRange bare=det?r:p->v[0];
                const ChWord*head=t->w+bare.z-1;
                LexSenses noun={0};
                if(!head->upper&&(!k->lexicon||!lexicon_nominal_senses(k->lexicon,head->key,LEX_EN,&noun)||!noun.n||noun.limited))return false;
            }
            if(!det&&!other_det&&!prep&&name!=w->upper)return false;
        }
        if(r.z-r.a!=size&&!det&&!ch_article(w)&&!prep&&!name&&!pred&&!neg)return false;
    }
    return true;
}
/* Identify the selected syntactic coordinate before evidence lookup. No
 * arbitrary suffix similarity, entity recurrence, or majority vote. */
static bool ch_coordinate(const Knowledge*k,const ChTokens*t,const ChPlan*p){
    size_t a=p->a,z=p->z;
    if(!a||a==t->n||!ch_aux(t->w))return false;
    if(a==1){ /* subject alternatives, followed by shared predicate */
        if(z==t->n||!ch_finite(k,t->w+z))return false;
        for(size_t j=0;j<p->n;j++){
            ChRange r=p->v[j];
            if(ch_eq(t->w+r.a,"not"))return false;
            if(t->w[r.a].upper)for(size_t h=r.a+1;h<r.z;h++)if(!t->w[h].upper)return false;
        }
        return ch_option_shape(k,t,p,false);
    }
    if(ch_pron(t->w+a)||ch_aux(t->w+a))return false;
    bool before=false;
    for(size_t i=2;i<a;i++)if(ch_finite(k,t->w+i)&&!ch_article(t->w+i)&&!ch_prep(t->w+i)){before=true;break;}
    /* Finite lexical predicate or explicit complement relation in prefix. */
    if(ch_do(t->w)&&!before&&!ch_prep(t->w+a-1)){
        if(!ch_option_shape(k,t,p,true))return false;
        /* A trailing complement belongs to the shared verb slot when the
         * alternatives are heads. Mixed complete/incomplete clauses are not
         * a second interpretation of the same text. */
        bool head_only=false,full=false;
        for(size_t i=0;i<p->n;i++){
            ChRange r=p->v[i];if(ch_eq(t->w+r.a,"not"))r.a++;
            if(r.z-r.a==1)head_only=true;
            else full=true;
            if(k->lexicon&&r.z-r.a>1&&i>0){
                LexSenses adj={0},prior={0};
                ChRange left=p->v[0];
                if(left.z-left.a>1&&
                   lexicon_senses(k->lexicon,t->w[r.a].key,LEX_EN,LEX_ADJ,&adj)&&adj.n&&!adj.limited&&
                   lexicon_senses(k->lexicon,t->w[left.z-1].key,LEX_EN,LEX_ADJ,&prior)&&prior.n&&!prior.limited)return false;
            }
        }
        if(z<t->n)return !full;
        return !(head_only&&full);
    }
    if(!ch_option_shape(k,t,p,false))return false;
    if(z<t->n){
        /* Shared head noun or prepositional/temporal complement.  Do not
         * delete a final relation word and change the proposition. */
        ChRange f=p->v[0];
        if(f.z-f.a!=1&&!ch_prep(t->w+z))return false;
        if(ch_prep(t->w+z))return true;
        if(ch_article(t->w+z)||ch_aux(t->w+z)||ch_wh(t->w+z))return false;
        if(!k->lexicon)return false;
        LexSenses noun={0};
        if(!lexicon_nominal_senses(k->lexicon,t->w[z].key,LEX_EN,&noun)||!noun.n||noun.limited)return false;
        for(size_t i=0;i<p->n;i++){
            LexSenses adj={0};
            const ChWord*w=t->w+p->v[i].a;
            if(!lexicon_senses(k->lexicon,w->key,LEX_EN,LEX_ADJ,&adj)||!adj.n||adj.limited)return false;
            if(p->v[i].z-p->v[i].a!=1)return false;
        }
    }
    return true;
}
static char*ch_closed(const ChTokens*t,const ChPlan*p,ChRange r){
    ChatBuf b={0};
    bool ok=ch_range_add(&b,t,0,p->a)&&cb_add(&b," ")&&ch_range_add(&b,t,r.a,r.z);
    if(ok&&p->z<t->n)ok=cb_add(&b," ")&&ch_range_add(&b,t,p->z,t->n);
    if(ok)ok=cb_add(&b,"?");
    if(!ok){free(b.s);return NULL;}
    return cb_take(&b);
}
/* Return +1 affirmative, -1 explicit refutation, 0 unobserved, 2 conflict.
 * A query-provider error is independent of semantic uncertainty. */
static int ch_polarity(const Evidence*e,bool p){
    if(!p||!e->n)return 0;
    int r=0;
    for(size_t i=0;i<e->n;i++){
        int q=chat_equal(e->e[i].value,"一致")?1:chat_equal(e->e[i].value,"反証")?-1:0;
        if(!q||(r&&r!=q))return 2;
        r=q;
    }return r;
}
/* "both X and Y" entails the ordinary conjunctive proposition. The
 * projection is a query aid only: evidence is the unmodified source. */
static char*ch_both_projection(const char*body){
    ChatBuf b={0};const char*p=body,*cursor=body;bool changed=false;
    while(*p){
        if((p==body||!ch_char((unsigned char)p[-1]))&&
           (!strncmp(p,"both ",5)||!strncmp(p,"Both ",5))){
            const char*q=p+5;
            while(*q&&*q!='.'&&*q!='!'&&*q!='?'&&*q!='\n'){
                if((q==p+5||!ch_char((unsigned char)q[-1]))&&!strncmp(q,"and ",4))break;
                q++;
            }
            if(*q&&*q!='.'&&*q!='!'&&*q!='?'&&*q!='\n'){
                if(!cb_addn(&b,cursor,(size_t)(p-cursor))){free(b.s);return NULL;}
                p+=5;cursor=p;changed=true;continue;
            }
        }
        p++;
    }
    if(!changed){free(b.s);return NULL;}
    if(!cb_add(&b,cursor)){free(b.s);return NULL;}
    return cb_take(&b);
}
static bool ch_observe(const Knowledge*k,const char*body,const char*q,int*r,Evidence*out){
    Evidence a={0},b={0};bool pa=false,pb=false;
    bool ok=reading_broad_polar(k,body,q,&a,&pa)&&reading_grounded_reason(k,body,q,&b,&pb);
    int x=ch_polarity(&a,pa),y=ch_polarity(&b,pb);*r=x?x:y;
    if(x==2||y==2||(x&&y&&x!=y))*r=2;
    if(ok&&*r==1){if(x==1){*out=a;a=(Evidence){0};}else{*out=b;b=(Evidence){0};}}
    evidence_free(&a);evidence_free(&b);
    if(ok&&!*r){
        char*projection=ch_both_projection(body);
        if(projection){
            Evidence ev={0};bool pol=false;
            ok=reading_broad_polar(k,projection,q,&ev,&pol);
            if(ok&&ch_polarity(&ev,pol)==1){
                *r=1;
                ok=evidence_add(out,"一致","提示資料（明示連言の射影）",body,"reading-broad-choice-both-v1");
            }
            evidence_free(&ev);free(projection);
        }
    }
    return ok;
}
static bool ch_pick(ChChoice*c,const char*value,const Evidence*e){
    if(c->answer&&!ch_same(c->answer,value)){c->conflict=true;return true;}
    if(c->answer)return true;
    c->answer=chat_dup(value);if(!c->answer)return false;
    for(size_t i=0;i<e->n;i++){
        if(!e->e[i].document||!*e->e[i].document)return false;
        if(!evidence_add(&c->e,value,"提示資料（同一意味座標の選択肢照合）",e->e[i].document,"reading-broad-choice-v1"))return false;
    }
    return true;
}
static bool ch_plan_check(const Knowledge*k,const char*body,const ChTokens*t,const ChPlan*p,ChChoice*c){
    size_t n=0;int positive=-1;bool conflict=false,ok=true;Evidence proof={0};
    for(size_t i=0;i<p->n&&ok;i++){
        char*q=ch_closed(t,p,p->v[i]);if(!q){ok=false;break;}
        Evidence ev={0};int pol=0;
        ok=ch_observe(k,body,q,&pol,&ev);free(q);
        if(pol==2)conflict=true;
        if(pol==1){
            n++;positive=(int)i;
            if(!proof.n){proof=ev;ev=(Evidence){0};}
        }
        evidence_free(&ev);
    }
    if(ok&&n==1&&!conflict){
        char*v=ch_range_dup(t,p->v[(size_t)positive]);
        ok=v&&ch_pick(c,v,&proof);free(v);
    }else if(ok&&(n>1||conflict))c->conflict=true;
    evidence_free(&proof);return ok;
}
static bool ch_extract_options(const Knowledge*k,const char*body,const ChTokens*t,size_t a,ChChoice*c){
    ChPlan p;
    if(!ch_plan(t,a,t->n,&p)||!ch_option_shape(k,t,&p,false))return true;
    ChatBuf q={0};bool ok=ch_range_add(&q,t,0,a)&&cb_add(&q,"?");
    Evidence ev={0};
    if(ok)ok=reading_broad_extract(k,body,q.s,&ev);
    free(q.s);
    if(!ok){evidence_free(&ev);return false;}
    size_t hit=0;char*value=NULL;
    for(size_t i=0;i<p.n;i++){
        char*v=ch_range_dup(t,p.v[i]);if(!v){ok=false;break;}
        bool all=ev.n!=0;
        for(size_t j=0;j<ev.n;j++)if(!ch_same(ev.e[j].value,v))all=false;
        if(all){hit++;free(value);value=v;}else free(v);
    }
    if(ok&&hit==1)ok=ch_pick(c,value,&ev);
    if(hit>1)c->conflict=true;
    free(value);evidence_free(&ev);return ok;
}
/* Pairwise comparison of explicitly listed alternatives. A winner must
 * strictly beat every other candidate on the requested scalar coordinate. */
static bool ch_comparative(const ChWord*w){
    size_t n=strlen(w->key);
    return n>3&&!strcmp(w->key+n-2,"er");
}
static bool ch_compare_options(const Knowledge*k,const char*body,const ChTokens*t,size_t a,ChChoice*c){
    if(a<3||!CH_IS(t->w,"which","who","what")||!ch_be(t->w+1))return true;
    bool comp=ch_comparative(t->w+2)||(a==4&&CH_IS(t->w+2,"more","less"));
    if(!comp||(a!=3&&a!=4))return true;
    ChPlan p;if(!ch_plan(t,a,t->n,&p)||!ch_option_shape(k,t,&p,false))return true;
    bool ok=true;
    for(size_t i=0;i<p.n&&ok;i++){
        Evidence proof={0};bool wins=true;
        for(size_t j=0;j<p.n&&ok&&wins;j++)if(i!=j){
            ChatBuf q={0};ok=ch_range_add(&q,t,1,2)&&cb_add(&q," ")&&ch_range_add(&q,t,p.v[i].a,p.v[i].z)&&cb_add(&q," ")&&ch_range_add(&q,t,2,a)&&cb_add(&q," than ")&&ch_range_add(&q,t,p.v[j].a,p.v[j].z)&&cb_add(&q,"?");
            Evidence ev={0};int pol=0;if(ok)ok=ch_observe(k,body,q.s,&pol,&ev);
            free(q.s);wins=pol==1;
            if(ok&&wins&&ev.n){
                bool known=false;
                for(size_t h=0;h<proof.n;h++)if(chat_equal(proof.e[h].document,ev.e[0].document))known=true;
                if(!known&&proof.n<CHAT_EVIDENCE_MAX)ok=evidence_add(&proof,"一致",ev.e[0].origin,ev.e[0].document,ev.e[0].version);
            }
            evidence_free(&ev);
        }
        if(ok&&wins){char*v=ch_range_dup(t,p.v[i]);ok=v&&ch_pick(c,v,&proof);free(v);}
        evidence_free(&proof);
    }
    return ok;
}
bool reading_broad_choice(const Knowledge*k,const char*body,const char*q,Evidence*out){
    if(!k||!body||!q||out->n)return true;
    ChTokens t={0};if(!ch_tokenize(q,&t))return true;
    size_t first=SIZE_MAX,last=0;
    for(size_t i=0;i<t.n;i++)if(ch_join(t.w+i)){if(first==SIZE_MAX)first=i;last=i;}
    if(first==SIZE_MAX||first<2||last+1>=t.n)return true;
    ChChoice c={0};bool ok=true;
    if(ch_wh(t.w)){
        for(size_t a=2;a<first&&ok&&!c.conflict;a++)if(ch_gap(t.w+a-1,t.w+a,",:")){
            ok=ch_compare_options(k,body,&t,a,&c)&&ch_extract_options(k,body,&t,a,&c);
            break;
        }
    }else if(ch_aux(t.w)){
        size_t plans=0;
        for(size_t a=1;a<first&&ok&&!c.conflict;a++)for(size_t z=last+2;z<=t.n&&ok&&!c.conflict;z++){
            ChPlan p;
            bool omitted=false;
            for(size_t j=1;j<=a;j++)if(ch_gap(t.w+j-1,t.w+j,","))omitted=true;
            if(omitted||!ch_plan(&t,a,z,&p)||!ch_coordinate(k,&t,&p))continue;
            if(++plans>CH_PLANS){c.conflict=true;break;}
            ok=ch_plan_check(k,body,&t,&p,&c);
        }
    }
    if(ok&&!c.conflict&&c.answer)for(size_t i=0;i<c.e.n&&ok;i++)ok=evidence_add(out,c.e.e[i].value,c.e.e[i].origin,c.e.e[i].document,c.e.e[i].version);
    free(c.answer);evidence_free(&c.e);return ok;
}
