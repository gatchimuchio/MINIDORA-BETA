/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_next_relation_private.h"

/* Explicit enumeration of a single role, preserving participant,
 * predicate, and field coordinates. Values from separate assertions are
 * combined only when the relation is accumulable; closed lists that
 * disagree do not become a larger invented list. */
#define NRL_MAX 32u
typedef enum{NRL_ACTIVE,NRL_ACTOR,NRL_FIELD} NrlKind;
typedef struct{
    NrlKind kind;NrxSpan actor,field,anchor;char verb[80],category[80];
    unsigned forms;size_t count;bool subset,whole,historical,generic;
} NrlQuestion;
typedef struct{char*value;const char*a,*z;} NrlItem;
typedef struct{NrlItem item[NRL_MAX];size_t n;bool overflow,conflict,failed,closed;} NrlSet;
static size_t nrl_number(const char*s){
    static const char*const words[]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve"};
    for(size_t j=1;j<sizeof words/sizeof words[0];j++)if(!strcmp(s,words[j]))return j;
    if(!strcmp(s,"both"))return 2;
    if(!*s)return 0;
    size_t n=0;for(const unsigned char*p=(const unsigned char*)s;*p;p++){if(!isdigit(*p))return 0;n=n*10+(*p-'0');if(n>NRL_MAX)return 0;}
    return n;
}
static bool nrl_generic(const char*s){return NRX_IS(s,"thing","things","item","items","object","objects","one","ones","name","names");}
static bool nrl_type(const NrxTokens*t,NrxSpan s,NrlQuestion*q){
    s=nrx_strip(t,s);if(s.a<s.z&&nrl_number(t->w[s.a].k))s.a++;
    if(s.a>=s.z||s.z-s.a>4)return false;
    const char*last=t->w[s.z-1].k;
    if(nrl_generic(last)){q->generic=true;strcpy(q->category,"thing");return true;}
    if(!lexical_nominal_plural(last)&&!NRX_IS(last,"people","children","men","women","members","countries","species","fish","sheep","deer"))return false;
    strcpy(q->category,last);size_t n=strlen(last);
    if(!strcmp(last,"people"))strcpy(q->category,"person");
    else if(!strcmp(last,"children"))strcpy(q->category,"child");
    else if(!strcmp(last,"women"))strcpy(q->category,"woman");
    else if(!strcmp(last,"men"))strcpy(q->category,"man");
    else if(n>3&&!strcmp(last+n-3,"ies")){q->category[n-3]='y';q->category[n-2]=0;}
    else if(n>3&&last[n-1]=='s'&&!NRX_IS(last,"species","series"))q->category[n-1]=0;
    return true;
}
static size_t nrl_find_verb(const Knowledge*k,const NrxTokens*t,size_t a,unsigned forms,char out[80]){
    for(size_t j=a+1;j<t->n&&j-a<=12;j++){
        if(nrx_conj(t->w[j].k)||nrx_prep(t->w[j].k))return t->n;
        if(!t->w[j].name&&!nrx_det(t->w[j-1].k)&&nrx_lemma(k,t,j,forms,out)&&nrx_np(t,(NrxSpan){a,j}))return j;
    }
    return t->n;
}
static bool nrl_parse(const Knowledge*k,const NrxTokens*t,NrlQuestion*q){
    if(t->overflow||t->n<3||nrx_risky(t))return false;
    size_t a=1;
    bool who=nrx_eq(t,0,"who"),what=nrx_eq(t,0,"what"),which=nrx_eq(t,0,"which"),name=nrx_eq(t,0,"name")||nrx_eq(t,0,"list");
    if(!who&&!what&&!which&&!name)return false;
    size_t cop=t->n;
    for(size_t j=a;j<t->n;j++)if(nrx_cop(t->w[j].k)){cop=j;break;}
    if(cop==a){
        q->kind=NRL_FIELD;q->whole=true;q->historical=NRX_IS(t->w[cop].k,"was","were");a++;
        while(a<t->n&&nrx_det(t->w[a].k))a++;
        if(a>=t->n)return false;
        q->count=nrl_number(t->w[a].k);if(q->count)a++;
        size_t split=a;while(split<t->n&&!nrx_eq(t,split,"of"))split++;
        q->field=(NrxSpan){a,split};
        if(!nrl_type(t,q->field,q))return false;
        if(split<t->n){q->anchor=(NrxSpan){split+1,t->n};if(!nrx_np(t,q->anchor))return false;}
        else if(q->generic)return false;
        return true;
    }
    if(name){
        q->count=nrl_number(t->w[a].k);q->subset=q->count>0;if(q->subset)a++;
        else while(a<t->n&&nrx_det(t->w[a].k))a++;
        if(a>=t->n)return false;
    }
    if(who){
        if(nrx_eq(t,a,"all"))a++;
        else return false; /* ordinary single-agent question is not a list request */
        if(a>=t->n||!nrx_lemma(k,t,a,LX_PAST|LX_THIRD|LX_BASE,q->verb))return false;
        q->kind=NRL_ACTOR;q->whole=false;q->forms=nrx_match(k,t,a,LX_PAST,q->verb)?LX_PAST:LX_THIRD|LX_BASE;
        q->anchor=(NrxSpan){a+1,t->n};strcpy(q->category,"person");
        return nrx_np(t,q->anchor);
    }
    size_t aux=t->n;
    for(size_t j=a;j<t->n;j++)if(nrx_do(t->w[j].k)){aux=j;break;}
    if(aux<t->n){
        if(a==aux)return false;
        if(!q->count){q->count=nrl_number(t->w[a].k);if(q->count)a++;}
        q->field=(NrxSpan){a,aux};
        if(!nrl_type(t,q->field,q))return false;
        size_t v=nrl_find_verb(k,t,aux+1,LX_BASE,q->verb);
        if(v>=t->n||v+1!=t->n)return false;
        q->kind=NRL_ACTIVE;q->actor=(NrxSpan){aux+1,v};
        q->forms=nrx_eq(t,aux,"did")?LX_PAST:LX_THIRD|LX_BASE;return true;
    }
    if(!name)return false;
    /* "Name two countries of the region" or "Name two things Theo bought". */
    size_t field_end=a+1;
    if(field_end>=t->n||nrx_eq(t,field_end,"of")){
        q->kind=NRL_FIELD;q->field=(NrxSpan){a,field_end};
        if(!nrl_type(t,q->field,q))return false;
        if(field_end<t->n)q->anchor=(NrxSpan){field_end+1,t->n};
        return !q->anchor.a||nrx_np(t,q->anchor);
    }
    for(size_t j=field_end;j<t->n;j++){
        NrlQuestion copy=*q;copy.field=(NrxSpan){a,j};
        if(!nrl_type(t,copy.field,&copy))continue;
        size_t v=nrl_find_verb(k,t,j,LX_PAST|LX_THIRD|LX_BASE,copy.verb);
        if(v+1!=t->n)continue;
        copy.kind=NRL_ACTIVE;copy.actor=(NrxSpan){j,v};
        copy.forms=nrx_match(k,t,v,LX_PAST,copy.verb)?LX_PAST:LX_THIRD|LX_BASE;*q=copy;return true;
    }
    return false;
}
static bool nrl_field_same(const NrxTokens*q,NrxSpan a,const NrxTokens*t,NrxSpan b){
    a=nrx_strip(q,a);b=nrx_strip(t,b);
    if(a.a<a.z&&nrl_number(q->w[a.a].k))a.a++;
    if(b.a<b.z&&nrl_number(t->w[b.a].k))b.a++;
    if(a.z-a.a!=b.z-b.a||a.a==a.z)return false;
    for(size_t j=0;j<a.z-a.a;j++)if(!lexical_noun_equal(q->w[a.a+j].k,t->w[b.a+j].k)&&strcmp(q->w[a.a+j].k,t->w[b.a+j].k))return false;
    return true;
}
static bool nrl_value_type(const Knowledge*k,const NrlQuestion*q,const NrxTokens*t,NrxSpan s,bool licensed){
    if(licensed||q->generic||q->kind==NRL_FIELD)return true;
    s=nrx_strip(t,s);if(s.a>=s.z)return false;
    const char*h=t->w[s.z-1].k;
    if(!strcmp(h,q->category)||lexical_noun_equal(h,q->category))return true;
    if(!strcmp(q->category,"person")&&t->w[s.a].name)return true;
    LexClassResult c=LEX_UNOBSERVED;char*v=nrx_slice(t,s);
    bool ok=v&&k->lexicon&&lexicon_classify(k->lexicon,v,q->category,&c,NULL)&&c==LEX_CONFIRMED;
    free(v);
    if(!ok&&k->lexicon){
        ok=lexicon_classify(k->lexicon,h,q->category,&c,NULL)&&c==LEX_CONFIRMED;
        if(!ok){
            size_t n=strlen(h);char singular[80];strcpy(singular,h);
            if(n>3&&!strcmp(h+n-3,"ies")){singular[n-3]='y';singular[n-2]=0;}
            else if(n>2&&h[n-1]=='s')singular[n-1]=0;
            c=LEX_UNOBSERVED;
            ok=lexicon_classify(k->lexicon,singular,q->category,&c,NULL)&&c==LEX_CONFIRMED;
            if(!ok&&NRX_IS(q->category,"fruit","vegetable","animal","plant","instrument","vehicle","book","food")){
                LexSenses narrowed={0};ok=lexicon_narrow(k->lexicon,singular,q->category,&narrowed)&&narrowed.n&&!narrowed.limited;
            }
        }
    }
    return ok;
}
static bool nrl_item(const Knowledge*k,const NrlQuestion*q,const NrxTokens*t,NrxSpan s,bool licensed){
    s=nrx_strip(t,s);if(!nrx_np(t,s)||s.z-s.a>12)return false;
    if(NRX_IS(t->w[s.a].k,"he","she","it","they","him","her","them","there","here","something","someone","others","etc","more","another","several"))return false;
    for(size_t j=s.a+1;j<s.z;j++){
        if(nrx_finite(k,t,j)&&!nrx_det(t->w[j-1].k)&&!t->w[j].name)return false;
        if(nrx_gap(t,j,"()\""))return false;
    }
    return nrl_value_type(k,q,t,s,licensed);
}
static void nrl_free(NrlSet*r){for(size_t j=0;j<r->n;j++)free(r->item[j].value);*r=(NrlSet){0};}
static bool nrl_has(const NrlSet*r,const char*v){for(size_t j=0;j<r->n;j++)if(chat_equal(r->item[j].value,v))return true;return false;}
static void nrl_add(NrlSet*r,char*v,const char*a,const char*z){
    if(!v){r->failed=true;return;}
    if(nrl_has(r,v)){free(v);return;}
    if(r->n==NRL_MAX){r->overflow=true;free(v);return;}
    r->item[r->n++]=(NrlItem){v,a,z};
}
static bool nrl_split(const Knowledge*k,const NrlQuestion*q,const NrxTokens*t,NrxSpan s,bool licensed,const char*a,const char*z,NrlSet*r){
    if(s.a>=s.z)return false;
    size_t begin=s.a,start=begin,explicit_count=0;
    if(nrl_number(t->w[start].k)){
        explicit_count=nrl_number(t->w[start].k);
        size_t j=start+1;while(j<s.z&&!nrx_gap(t,j,":"))j++;
        if(j<s.z){licensed=licensed||q->generic||lexical_noun_equal(t->w[j-1].k,q->category)||!strcmp(t->w[j-1].k,q->category);start=j;}
        else explicit_count=0; /* an ordinary quantified noun phrase */
    }
    bool saw_and=false,saw_comma=false;
    for(size_t j=start;j<=s.z;j++){
        bool and=j<s.z&&nrx_eq(t,j,"and");
        bool comma=j<s.z&&j>start&&nrx_gap(t,j,",");
        bool cut=j==s.z||and||comma;
        if(!cut)continue;
        if(and)saw_and=true;
        if(comma)saw_comma=true;
        if(j>start){
            NrxSpan item={start,j};
            if(!nrl_item(k,q,t,item,licensed))return false;
            /* A determiner plus coordinated adjectives sharing a nominal
               head denotes one object, not two. */
            if(and&&q->kind!=NRL_FIELD&&!licensed&&q->generic&&j==start+2&&nrx_det(t->w[start].k)&&j+2<s.z&&!nrx_det(t->w[j+1].k)){
                LexSenses x={0},y={0};
                if(k->lexicon&&lexicon_senses(k->lexicon,t->w[start+1].k,LEX_EN,LEX_ADJ,&x)&&x.n&&
                   lexicon_senses(k->lexicon,t->w[j+1].k,LEX_EN,LEX_ADJ,&y)&&y.n)return false;
            }
            /* A prepositional complement coordinated inside a noun
               phrase is not a list of independent event objects. */
            if(j<s.z)for(size_t b=start;b<j;b++)if(nrx_eq(t,b,"of"))return false;
            nrl_add(r,nrx_slice(t,item),a,z);
        }
        if(and)start=j+1;else start=j;
    }
    if(saw_comma&&!saw_and&&!explicit_count&&r->n<3)return false;
    if(explicit_count&&explicit_count!=r->n)return false;
    if(r->n>1){
        /* Shared adjective head, e.g. "the red and blue chair", is not
           two chairs. For typed fields the field itself supplies the role. */
        if(q->kind!=NRL_FIELD&&!licensed&&q->generic){
            for(size_t j=0;j+1<r->n;j++){
                LexSenses noun={0},adj={0};const char*v=r->item[j].value;
                if(!strchr(v,' ')&&k->lexicon&&lexicon_senses(k->lexicon,v,LEX_EN,LEX_ADJ,&adj)&&adj.n&&
                   (!lexicon_senses(k->lexicon,v,LEX_EN,LEX_NOUN,&noun)||!noun.n))return false;
            }
        }
    }
    (void)begin;return r->n>0&&!r->failed&&!r->overflow;
}
static size_t nrl_end(const NrxTokens*t,size_t a){
    size_t j=a;
    for(;j<t->n;j++){
        if(NRX_IS(t->w[j].k,"in","at","on","near","during","before","after","since","until","with","by","from","to","for","but","then","because","while","when","if","or"))break;
        if(j>a&&nrx_gap(t,j,":")&&!(j>a&&nrl_number(t->w[a].k)))break;
    }
    return j;
}
static bool nrl_find_active(const Knowledge*k,const NrxTokens*query,const NrlQuestion*q,const NrxTokens*t,NrxSpan*values){
    for(size_t j=1;j<t->n&&j<=20;j++){
        if(NRX_IS(t->w[j].k,"because","while","when","but","then","if"))return false;
        if(!nrx_match(k,t,j,q->forms,q->verb)||t->w[j].name||nrx_det(t->w[j-1].k))continue;
        size_t start=j+1,end=nrl_end(t,start);
        if(q->kind==NRL_ACTOR){
            if(!nrx_same(query,q->anchor,t,(NrxSpan){start,end}))return false;
            *values=(NrxSpan){0,j};return true;
        }
        if(!nrx_same(query,q->actor,t,(NrxSpan){0,j}))return false;
        *values=(NrxSpan){start,end};return start<end;
    }
    return false;
}
static bool nrl_nom_subject(const NrxTokens*query,const NrlQuestion*q,const NrxTokens*t,NrxSpan lhs){
    if(!q->anchor.a)return nrl_field_same(query,q->field,t,lhs);
    for(size_t j=lhs.a;j<lhs.z;j++){
        if(nrx_eq(t,j,"of")&&j+1<lhs.z){
            if(nrl_field_same(query,q->field,t,(NrxSpan){lhs.a,j})&&nrx_same(query,q->anchor,t,(NrxSpan){j+1,lhs.z}))return true;
        }
        size_t n=strlen(t->w[j].k);
        if(n>=3&&!strcmp(t->w[j].k+n-2,"'s")&&j+1<lhs.z){
            NrxTokens subject=nrx_tokenize(t->w[lhs.a].a,t->w[j].z-2);
            if(nrl_field_same(query,q->field,t,(NrxSpan){j+1,lhs.z})&&nrx_same(query,q->anchor,&subject,(NrxSpan){0,subject.n}))return true;
        }
    }
    return false;
}
static bool nrl_find_field(const NrxTokens*query,const NrlQuestion*q,const NrxTokens*t,NrxSpan*values,bool*closed){
    for(size_t j=1;j<t->n&&j<=20;j++){
        bool cop=NRX_IS(t->w[j].k,"are","were","is","was"),include=NRX_IS(t->w[j].k,"include","includes","included","comprise","comprises","comprised");
        if(!cop&&!include)continue;
        if(cop&&!q->historical&&NRX_IS(t->w[j].k,"was","were"))return false;
        if(!nrl_nom_subject(query,q,t,(NrxSpan){0,j}))return false;
        *closed=cop||NRX_IS(t->w[j].k,"comprise","comprises","comprised");
        *values=(NrxSpan){j+1,nrl_end(t,j+1)};return values->a<values->z;
    }
    /* Explicit category label and colon after a subject's list predicate:
       "The soup contains three ingredients: potatoes, beans and salt." */
    if(!q->anchor.a)return false;
    for(size_t j=1;j<t->n&&j<=16;j++){
        if(!NRX_IS(t->w[j].k,"has","have","had","contains","contain","contained","includes","include","included","uses","use","used"))continue;
        if(!nrx_same(query,q->anchor,t,(NrxSpan){0,j}))return false;
        size_t colon=j+1;while(colon<t->n&&!nrx_gap(t,colon,":"))colon++;
        if(colon==t->n||!nrl_field_same(query,q->field,t,(NrxSpan){j+1,colon}))return false;
        *values=(NrxSpan){j+1,nrl_end(t,j+1)}; /* preserves declared count */
        if(!nrl_number(t->w[j+1].k))*values=(NrxSpan){colon,t->n};
        return true;
    }
    return false;
}
static void nrl_merge(NrlSet*r,NrlSet*local,bool closed){
    if(local->failed)r->failed=true;
    if(local->overflow)r->overflow=true;
    if(r->closed){
        for(size_t j=0;j<local->n;j++)if(!nrl_has(r,local->item[j].value))r->conflict=true;
        if(closed&&r->n!=local->n)r->conflict=true;
    }
    if(closed)for(size_t j=0;j<r->n;j++)if(!nrl_has(local,r->item[j].value))r->conflict=true;
    if(!r->conflict){
        for(size_t j=0;j<local->n;j++){
            NrlItem*x=local->item+j;nrl_add(r,x->value,x->a,x->z);x->value=NULL;
        }
        if(closed)r->closed=true;
    }
    nrl_free(local);
}
static bool nrl_result(NrlSet*r,const NrlQuestion*q,Evidence*out){
    bool ok=!r->failed;size_t n=r->n;
    if(q->count){
        if(n<q->count||(!q->subset&&n!=q->count))n=0;
        else n=q->count;
    }else if(n<2)n=0;
    if(r->overflow||r->conflict)n=0;
    if(ok&&n){
        ChatBuf text={0},proof={0};
        for(size_t j=0;j<n&&ok;j++){
            NrlItem*x=r->item+j;
            if(j)ok=cb_add(&text,j+1==n?" and ":", ");
            if(ok)ok=cb_add(&text,x->value);
            bool seen=false;for(size_t i=0;i<j;i++)if(r->item[i].a==x->a&&r->item[i].z==x->z)seen=true;
            if(!seen&&ok){if(proof.n)ok=cb_add(&proof,"\n");if(ok)ok=cb_addn(&proof,x->a,(size_t)(x->z-x->a));}
        }
        if(ok&&proof.n<=CHAT_TEXT_MAX)ok=evidence_add(out,text.s,"提示資料（同一意味役割の明示列挙）",proof.s,"reading-role-list-v1");
        free(text.s);free(proof.s);
    }
    nrl_free(r);return ok;
}
bool reading_next_relation_lists(const Knowledge*k,const char*body,const ReadIndex*idx,const char*q,Evidence*out,bool*polar){
    (void)idx;*polar=false;if(!k||!body||!q||out->n||strlen(body)>CHAT_DOCUMENT_MAX)return true;
    NrxTokens query=nrx_tokenize(q,q+strlen(q));NrlQuestion request={0};
    if(!nrl_parse(k,&query,&request))return true;
    const char*p=body,*a,*z;NrlSet result={0};
    while(!result.conflict&&!result.failed&&!result.overflow&&nrx_sentence(&p,&a,&z)){
        NrxTokens t=nrx_tokenize(a,z);NrxSpan values={0};bool closed=false;
        if(t.overflow||nrx_risky(&t))continue;
        bool match=request.kind==NRL_FIELD?nrl_find_field(&query,&request,&t,&values,&closed):nrl_find_active(k,&query,&request,&t,&values);
        if(!match)continue;
        NrlSet local={0};
        if(nrl_split(k,&request,&t,values,request.kind==NRL_FIELD,a,z,&local))nrl_merge(&result,&local,closed);
        else{if(local.failed)result.failed=true;nrl_free(&local);}
    }
    return nrl_result(&result,&request,out);
}

/* HDS collection operator. The older parser still observes the request and
 * validates nominal enumeration syntax. Source operands now come from typed
 * graph roles, not from a second independent sentence scanner. */
#include "chat_hds_meaning.h"
static bool hm_nrl_anchor(const NrxTokens*query,NrxSpan span,const char*role){
    if(!role)return false;
    NrxTokens t=nrx_tokenize(role,role+strlen(role));
    NrxSpan s=nrx_strip(&t,(NrxSpan){0,t.n});
    if(t.overflow||!nrx_np(&t,s)||s.a==s.z)return false;
    if(NRX_IS(t.w[s.a].k,"he","she","it","they","we","i","you","his","her","their","its","our","this","that","these","those","a","an","some"))return false;
    /* A definite named request is not an unspecified instance. */
    if(nrx_eq(&t,0,"a")||nrx_eq(&t,0,"an")||nrx_eq(&t,0,"some"))return false;
    return nrx_same(query,span,&t,(NrxSpan){0,t.n});
}
static const char*hm_nrl_operand(const NrxTokens*query,const NrlQuestion*r,const HmFrame*f,bool*closed){
    if(r->kind!=NRL_FIELD){
        if(!chat_equal(f->predicate,r->verb)||f->relation!=HM_PREDICATE||
            f->tense!=((r->forms&LX_PAST)?HM_PAST:HM_PRESENT))return NULL;
        if(r->kind==NRL_ACTIVE&&hm_nrl_anchor(query,r->actor,f->role[HM_SUBJECT]))return f->role[HM_OBJECT];
        if(r->kind==NRL_ACTOR&&hm_nrl_anchor(query,r->anchor,f->role[HM_OBJECT]))return f->role[HM_SUBJECT];
        return NULL;
    }
    if(f->tense!=(r->historical?HM_PAST:HM_PRESENT))return NULL;
    if(f->relation==HM_PROPERTY&&r->anchor.a&&hm_nrl_anchor(query,r->anchor,f->role[HM_SUBJECT])){
        NrxTokens field=nrx_tokenize(f->predicate,f->predicate+strlen(f->predicate));
        if(!field.overflow&&nrl_field_same(query,r->field,&field,(NrxSpan){0,field.n})){
            *closed=true;return f->role[HM_OBJECT];
        }
    }
    if(f->relation!=HM_PREDICATE||!f->role[HM_SUBJECT])return NULL;
    if(!NRX_IS(f->predicate,"be","include","comprise"))return NULL;
    const char*s=f->role[HM_SUBJECT];NrxTokens nom=nrx_tokenize(s,s+strlen(s));
    if(nom.overflow||!nrl_nom_subject(query,r,&nom,(NrxSpan){0,nom.n}))return NULL;
    *closed=!chat_equal(f->predicate,"include");
    return f->role[HM_OBJECT];
}
static bool hm_nrl_plain(const HmFrame*f){
    return !f->japanese&&f->scope==HM_ASSERT&&!f->modal&&!f->qualifier&&!f->speech&&
        !f->aspect&&!f->complement&&!f->projection&&!f->multiple_roles;
}
static bool hm_nrl_part(const Knowledge*k,const NrlQuestion*r,const char*v,const char*proof,NrlSet*local){
    NrxTokens t=nrx_tokenize(v,v+strlen(v));
    if(t.overflow||nrx_risky(&t))return false;
    bool ok=nrl_split(k,r,&t,(NrxSpan){0,t.n},r->kind==NRL_FIELD,proof,proof+strlen(proof),local);
    /* A list of potentially unbounded bundles is not a list of distinct
       known members. Enumeration can contain plural categories, but not
       placeholders for unobserved members. */
    if(ok)for(size_t j=0;j<t.n;j++)if(NRX_IS(t.w[j].k,"some","many","several","others","other","etc","among","including","examples","more","another","various"))return false;
    return ok;
}
/* If the existing explicit grammar also recognizes the same statement,
 * its member span must agree with the graph role. This is a coverage
 * audit only: a source parser may withhold a candidate but never supply
 * an answer that the observed graph did not contain. */
static bool hm_nrl_source_consistent(const Knowledge*k,const NrxTokens*query,const NrlQuestion*r,const HmFrame*f,const char*v){
    NrxTokens t=nrx_tokenize(f->source,f->source+strlen(f->source));
    if(t.overflow||nrx_risky(&t))return false;
    NrxSpan span={0};bool closed=false;
    bool parsed=r->kind==NRL_FIELD?nrl_find_field(query,r,&t,&span,&closed):nrl_find_active(k,query,r,&t,&span);
    if(!parsed)return true;
    NrxTokens role=nrx_tokenize(v,v+strlen(v));
    return !role.overflow&&nrx_same(&t,span,&role,(NrxSpan){0,role.n});
}
bool hm_lists_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar){
    if(!k||!g||!g->body||!q||!out||!polar||out->n)return false;
    *polar=false;if(g->limited)return true;
    NrxTokens query=nrx_tokenize(q,q+strlen(q));NrlQuestion request={0};
    if(!nrl_parse(k,&query,&request))return true;
    NrlSet result={0};
    for(size_t j=0;j<g->n&&!result.conflict&&!result.failed&&!result.overflow;j++){
        const HmFrame*f=g->v+j;bool closed=false;
        const char*v=hm_nrl_operand(&query,&request,f,&closed);
        if(!v||!*v)continue;
        if(!hm_nrl_plain(f))continue;
        if(f->negative){result.conflict=true;break;}
        if(!hm_source_valid(g->body,f->source))continue;
        if(!hm_nrl_source_consistent(k,&query,&request,f,v)){result.conflict=true;break;}
        NrlSet local={0};
        if(hm_nrl_part(k,&request,v,f->source,&local)){
            /* Raw role spans must remain in an original source span (or,
               for derived nominal properties, in their original premise). */
            for(size_t z=0;z<local.n;z++)if(!strstr(f->source,local.item[z].value)){local.conflict=true;break;}
            if(!local.conflict)nrl_merge(&result,&local,closed);
            else{result.conflict=true;nrl_free(&local);}
        }else{
            /* A semantically relevant but uninterpretable frame cannot be
               silently discarded in favour of a smaller closed list. */
            if(local.failed)result.failed=true;
            else result.conflict=true;
            nrl_free(&local);
        }
    }
    Evidence local={0};bool ok=nrl_result(&result,&request,&local);
    if(ok&&local.n&&hm_source_valid(g->body,local.e[0].document))
        ok=evidence_add(out,local.e[0].value,"提示資料（意味座標の明示集合）",local.e[0].document,"hds-role-list-v1");
    evidence_free(&local);return ok;
}

/* Coordinated role member view for other HDS operators. Return only explicit
 * grammatical enumerations, never separate words in an ordinary compound.
 * The caller owns all returned values and retains the original frame proof. */
bool hm_list_role_members(const Knowledge*k,const char*v,bool attribute,char**members,size_t cap,size_t*n){
    *n=0;if(!v||!members||cap<2)return true;
    NrlQuestion q={.kind=attribute?NRL_FIELD:NRL_ACTIVE,.generic=true};
    NrlSet local={0};
    bool parsed=hm_nrl_part(k,&q,v,v,&local);
    bool ok=!local.failed;
    if(parsed&&attribute&&local.n>=2&&k->lexicon){
        for(size_t j=0;j+1<local.n;j++){
            const char*a=local.item[j].value,*b=local.item[j+1].value;
            NrxTokens first=nrx_tokenize(a,a+strlen(a)),next=nrx_tokenize(b,b+strlen(b));
            if(first.n==1&&next.n>1){
                LexSenses adj={0},noun={0};
                if(lexicon_senses(k->lexicon,first.w[0].k,LEX_EN,LEX_ADJ,&adj)&&adj.n&&
                    lexicon_senses(k->lexicon,next.w[next.n-1].k,LEX_EN,LEX_NOUN,&noun)&&noun.n)parsed=false;
            }
        }
    }
    if(parsed&&local.n>=2&&local.n<=cap){
        for(size_t j=0;j<local.n;j++){members[j]=local.item[j].value;local.item[j].value=NULL;}
        *n=local.n;
    }
    nrl_free(&local);return ok;
}
