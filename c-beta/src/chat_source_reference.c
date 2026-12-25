/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 資料内部の照応作用。外部の人物知識、名前からの性別推定、
 * 会話履歴の推測を用いない。原文上の明示同格、命名、局所参照、
 * 関係節だけで質問の意味座標の書き換え候補を構成する。 */
#define SR_MAX_WORD 20000u
#define SR_MAX_SENT 4000u
#define SR_MAX_MENTION 4096u
#define SR_Q_MAX 128u
typedef struct {const char*a,*z;char key[64];bool upper;} SRWord;
typedef struct {size_t a,z;} SRSpan;
typedef struct {SRSpan span;size_t sentence;unsigned kind;bool proper,subject;} SRMention;
typedef struct {SRWord*w;size_t n,cap;SRSpan*s;size_t ns,sc;SRMention*m;size_t nm,mc;} SRDoc;
enum {SR_HUMAN=1,SR_OTHER=2,SR_PLURAL=4};
typedef enum {SR_NONE,SR_MALE,SR_FEMALE,SR_SINGULAR,SR_GROUP,SR_FIRST} SRPron;
typedef struct {SRSpan span;bool found,conflict;} SRChoice;
static bool sr_wc(unsigned char c){return isalnum(c)!=0||c>=128;}
static bool sr_next(const char**p,SRWord*w){
    const char*a=*p;while(*a&&!sr_wc((unsigned char)*a))a++;
    if(!*a){*p=a;return false;}
    const char*z=a;size_t n=0;
    while(sr_wc((unsigned char)*z)||((*z=='\''||*z=='-')&&sr_wc((unsigned char)z[1]))){
        if(n+1<sizeof w->key)w->key[n++]=(char)tolower((unsigned char)*z);
        z++;
    }
    w->key[n]=0;w->a=a;w->z=z;w->upper=isupper((unsigned char)*a)!=0;*p=z;return true;
}
static bool sr_is(const SRWord*w,const char*s){return strcmp(w->key,s)==0;}
static bool sr_one(const SRWord*w,const char*const*a){for(;*a;a++)if(sr_is(w,*a))return true;return false;}
static SRPron sr_pron(const SRWord*w){
    static const char*const m[]={"he","him","his","himself",NULL},*const f[]={"she","her","hers","herself",NULL};
    static const char*const it[]={"it","its","itself",NULL},*const g[]={"they","them","their","theirs","themselves",NULL};
    static const char*const me[]={"i","me","my","mine","myself",NULL};
    return sr_one(w,m)?SR_MALE:sr_one(w,f)?SR_FEMALE:sr_one(w,it)?SR_SINGULAR:sr_one(w,g)?SR_GROUP:sr_one(w,me)?SR_FIRST:SR_NONE;
}
static bool sr_det(const SRWord*w){static const char*const a[]={"the","a","an","some","this","that","these","those","each","every","any","another",NULL};return sr_one(w,a);}
static bool sr_aux(const SRWord*w){static const char*const a[]={"is","am","are","was","were","be","been","being","do","did","does","have","has","had","can","could","would","will","may","might","must","shall","should",NULL};return sr_one(w,a);}
static bool sr_rel(const SRWord*w){static const char*const a[]={"and","or","but","to","of","from","by","with","without","in","on","at","about","for","through","over","under","near","behind","before","after","because","if","when","while","as","until","though","since","where","who","whose","whom","which","that","how","what","why",NULL};return sr_one(w,a);}
static bool sr_time(const SRWord*w){static const char*const a[]={"monday","tuesday","wednesday","thursday","friday","saturday","sunday","january","february","march","april","may","june","july","august","september","october","november","december","today","yesterday","tomorrow","morning","afternoon","night","evening","spring","summer","fall","autumn","winter",NULL};return sr_one(w,a);}
static bool sr_stop(const SRWord*w){static const char*const a[]={"not","never","please","then","there","here","later","also","very","really","only","even","no","yes","all","both","according","story","article","passage","text",NULL};return sr_one(w,a)||sr_time(w)||sr_rel(w)||sr_det(w)||sr_aux(w)||sr_pron(w)!=SR_NONE;}
static bool sr_gap(const SRWord*a,const SRWord*b,const char*marks){for(const char*p=a->z;p<b->a;p++)if(strchr(marks,*p))return true;return false;}
static bool sr_boundary(const SRWord*a,const SRWord*b){
    static const char*const t[]={"mr","mrs","ms","dr","prof","st","sr","jr",NULL};
    return sr_gap(a,b,"!?;\n\r")||(sr_gap(a,b,".")&&strlen(a->key)>1&&!sr_one(a,t));
}
static bool sr_sent(SRDoc*d,size_t a,size_t z){
    if(a>=z)return true;
    if(d->ns>=SR_MAX_SENT)return false;
    if(d->ns==d->sc){size_t n=d->sc?d->sc*2:64;SRSpan*p=realloc(d->s,n*sizeof(*p));if(!p)return false;d->s=p;d->sc=n;}
    d->s[d->ns++]=(SRSpan){a,z};return true;
}
static bool sr_doc(SRDoc*d,const char*body){
    SRWord w;const char*p=body;size_t a=0;
    while(sr_next(&p,&w)){
        if(d->n>=SR_MAX_WORD)return false;
        if(d->n==d->cap){size_t n=d->cap?d->cap*2:256;SRWord*v=realloc(d->w,n*sizeof(*v));if(!v)return false;d->w=v;d->cap=n;}
        if(d->n&&sr_boundary(d->w+d->n-1,&w)){if(!sr_sent(d,a,d->n))return false;a=d->n;}
        d->w[d->n++]=w;
    }
    return sr_sent(d,a,d->n);
}
static bool sr_verb(const Knowledge*k,const SRWord*w,unsigned mask){
    if(sr_aux(w))return true;
    if(sr_stop(w)||w->upper)return false;
    return k&&k->lexicon&&lexical_verb_known(k,w->key,mask);
}
static SRSpan sr_bare(const SRWord*w,SRSpan s){
    while(s.a<s.z&&sr_det(w+s.a))s.a++;
    return s;
}
static bool sr_exact(const SRWord*a,const SRWord*b,bool nominal){return !strcmp(a->key,b->key)||(nominal&&lexical_noun_equal(a->key,b->key));}
static bool sr_span_eq(const SRWord*w,SRSpan a,SRSpan b){
    a=sr_bare(w,a);b=sr_bare(w,b);
    if(a.z-a.a!=b.z-b.a)return false;
    for(size_t i=0;i<a.z-a.a;i++)if(!sr_exact(w+a.a+i,w+b.a+i,true))return false;
    return a.a<a.z;
}
static bool sr_across(const SRWord*w,SRSpan a,const SRWord*q,SRSpan b){
    a=sr_bare(w,a);b=sr_bare(q,b);
    if(a.z-a.a!=b.z-b.a)return false;
    for(size_t i=0;i<a.z-a.a;i++)if(!sr_exact(w+a.a+i,q+b.a+i,true))return false;
    return a.a<a.z;
}
static size_t sr_proper_end(const SRWord*w,size_t a,size_t z){
    if(a>=z||!w[a].upper||sr_stop(w+a)||isdigit((unsigned char)w[a].key[0]))return a;
    size_t i=a+1;while(i<z&&i-a<6&&w[i].upper&&!sr_stop(w+i)&&!sr_gap(w+i-1,w+i,",;:!?()[]\n\r\""))i++;
    return i;
}
static size_t sr_nominal_end(const Knowledge*k,const SRWord*w,size_t a,size_t z){
    size_t i=a+(sr_det(w+a)?1:0);if(i>=z||sr_stop(w+i))return a;
    size_t first=i;i++;
    while(i<z&&i-first<5&&!sr_gap(w+i-1,w+i,",;:!?()[]\"")&&!sr_rel(w+i)&&!sr_pron(w+i)&&!sr_aux(w+i)&&!sr_det(w+i)&&
        !sr_verb(k,w+i,LX_PAST|LX_THIRD|LX_ING)&&!sr_verb(k,w+i,LX_BASE))i++;
    return i;
}
static unsigned sr_kind(const Knowledge*k,const SRWord*w,SRSpan s,bool proper){
    if(s.a>=s.z)return 0;
    const SRWord*head=w+s.z-1;
    if(lexical_nominal_plural(head->key)&&!proper)return SR_PLURAL;
    if(proper)return SR_HUMAN|SR_OTHER; /* capitalization alone is not gender or type */
    if(k&&k->lexicon){
        LexClassResult c=LEX_UNOBSERVED;ChatBuf proof={0};
        bool ok=lexicon_classify(k->lexicon,head->key,"person",&c,&proof);
        free(proof.s);
        if(ok&&c==LEX_CONFIRMED)return SR_HUMAN;
        if(ok&&c==LEX_PARTIAL)return SR_HUMAN|SR_OTHER;
    }
    /* Generic natural objects can be grammatical singular referents. */
    return SR_OTHER;
}
static bool sr_add_mention(SRDoc*d,SRMention m){
    if(d->nm==SR_MAX_MENTION)return false;
    if(d->nm==d->mc){size_t n=d->mc?d->mc*2:128;SRMention*v=realloc(d->m,n*sizeof(*v));if(!v)return false;d->m=v;d->mc=n;}
    d->m[d->nm++]=m;return true;
}
static bool sr_locative(const Knowledge*k,const SRWord*w,size_t i,size_t start){
    if(i<start+2||(!sr_is(w+i-1,"to")&&!sr_is(w+i-1,"in")&&!sr_is(w+i-1,"at")&&!sr_is(w+i-1,"from")))return false;
    static const char*const verbs[]={"travel","move","go","walk","drive","fly","arrive","come","return","live","stay","reside","head","depart","settle",NULL};
    LexVerbs forms={0};if(!k||!lexical_verbs(k,w[i-2].key,&forms)||forms.limited)return false;
    for(size_t j=0;j<forms.count;j++)if(forms.candidates[j].known){
        for(size_t a=0;verbs[a];a++)if(!strcmp(forms.candidates[j].lemma,verbs[a]))return true;
    }
    return false;
}
static bool sr_mentions(const Knowledge*k,SRDoc*d){
    SRWord*w=d->w;
    for(size_t si=0;si<d->ns;si++){
        SRSpan s=d->s[si];
        for(size_t i=s.a;i<s.z;i++){
            if(sr_pron(w+i))continue;
            bool proper=false;size_t z=sr_proper_end(w,i,s.z);
            if(z>i){
                proper=true;
                /* Capitalization at a sentence boundary may denote a
                   common noun. Retain its nominal identity, not gender. */
                if(i==s.a&&z==i+1&&k&&k->lexicon){
                    LexSenses x={0};
                    if(lexicon_nominal_senses(k->lexicon,w[i].key,LEX_EN,&x)&&x.n&&lexical_nominal_plural(w[i].key))proper=false;
                }
            }else if(sr_det(w+i))z=sr_nominal_end(k,w,i,s.z);
            else if(i==s.a&&!sr_stop(w+i)&&!sr_verb(k,w+i,LX_PAST|LX_THIRD|LX_ING)&&!isdigit((unsigned char)w[i].key[0]))z=i+1;
            else continue;
            if(z<=i)continue;
            unsigned kind=sr_kind(k,w,(SRSpan){i,z},proper);
            if(proper&&sr_locative(k,w,i,s.a))kind=SR_OTHER;
            bool subject=i==s.a||(i==s.a+1&&sr_det(w+s.a));
            /* Coordinate explicit named participants before a predicate. */
            if(proper&&z+1<s.z&&sr_is(w+z,"and")){
                size_t end=sr_proper_end(w,z+1,s.z);
                if(end>z+1&&end<s.z&&sr_verb(k,w+end,LX_BASE|LX_THIRD|LX_PAST|LX_ING)){
                    if(!sr_add_mention(d,(SRMention){{i,end},si,SR_PLURAL,false,subject}))return false;
                    i=end-1;continue;
                }
            }
            if(kind&&!sr_add_mention(d,(SRMention){{i,z},si,kind,proper,subject}))return false;
            i=z-1;
        }
    }
    return true;
}
static bool sr_compatible(unsigned kind,SRPron p){
    if(p==SR_MALE||p==SR_FEMALE)return (kind&SR_HUMAN)!=0;
    if(p==SR_SINGULAR)return (kind&SR_OTHER)!=0;
    return p==SR_GROUP&&(kind&SR_PLURAL)!=0;
}
static void sr_choice(const SRDoc*d,SRChoice*r,SRSpan s){
    if(s.a>=s.z)return;
    if(r->found&&!sr_span_eq(d->w,r->span,s))r->conflict=true;
    if(!r->found){r->found=true;r->span=s;}
}
static bool sr_match(const Knowledge*k,const SRWord*a,const SRWord*b){
    if(sr_exact(a,b,true))return true;
    if(!k||!k->lexicon)return false;
    LexVerbs x={0},y={0};if(!lexical_verbs(k,a->key,&x)||!lexical_verbs(k,b->key,&y)||x.limited||y.limited)return false;
    for(size_t i=0;i<x.count;i++)for(size_t j=0;j<y.count;j++)if(x.candidates[i].known&&y.candidates[j].known&&!strcmp(x.candidates[i].lemma,y.candidates[j].lemma))return true;
    return false;
}
static bool sr_anchor(const SRWord*w){
    static const char*const a[]={"age","color","colour","size","name","old","long","many","much","year","date","place","time","number","kind","type",NULL};
    return !sr_stop(w)&&!sr_one(w,a);
}
static bool sr_relevant(const Knowledge*k,const SRDoc*d,const SRWord*q,size_t n,SRSpan s,SRSpan prior){
    size_t need=0,hits=0;
    for(size_t i=0;i<n;i++){
        if(!sr_anchor(q+i))continue;
        need++;bool found=false;
        for(size_t j=s.a;j<s.z&&!found;j++)found=sr_match(k,d->w+j,q+i);
        for(size_t j=prior.a;j<prior.z&&!found;j++)found=sr_match(k,d->w+j,q+i);
        if(found)hits++;
    }
    if(need)return hits==need;
    /* A property-only question can refer to a uniquely grounded source
       chain without containing an action lexical anchor. */
    static const char*const property[]={"age","color","colour","size","name","old",NULL};
    for(size_t i=0;i<n;i++)if(sr_one(q+i,property))return true;
    return false;
}
static SRChoice sr_previous(const SRDoc*d,size_t si,SRPron p){
    SRChoice r={0};
    if(!si)return r;
    for(size_t back=1;back<=3&&back<=si;back++){
        size_t s=si-back;bool any=false;
        for(size_t j=0;j<d->nm;j++){
            const SRMention*m=d->m+j;
            if(m->sentence!=s)continue;
            if(sr_compatible(m->kind,p)){
                SRSpan identity=m->span;
                /* Appositive person/class mention is the same locally
                   named subject, not a second actor behind the pronoun. */
                if(j&&d->m[j-1].sentence==s&&!m->proper&&d->m[j-1].proper&&
                   d->m[j-1].span.z==m->span.a&&m->span.z<d->s[s].z&&
                   sr_gap(d->w+m->span.a-1,d->w+m->span.a,",(")&&
                   sr_gap(d->w+m->span.z-1,d->w+m->span.z,",)"))identity=d->m[j-1].span;
                sr_choice(d,&r,identity);any=true;
            }
        }
        if(any)return r;
        /* Permit a continuous same-pronoun chain, but never cross an
           intervening incompatible subject or change in paragraph. */
        if(!d->s[s].z||sr_pron(d->w+d->s[s].a)!=p)return r;
        if(s+1<d->ns&&sr_gap(d->w+d->s[s].z-1,d->w+d->s[s+1].a,"\n\r"))return r;
    }
    return r;
}
static SRChoice sr_antecedent(const Knowledge*k,const SRDoc*d,const SRWord*q,size_t n,SRPron p){
    SRChoice r={0};
    for(size_t si=0;si<d->ns;si++){
        SRSpan s=d->s[si];const SRWord*w=d->w;
        /* Only subject-leading or possessor-leading pronouns have a
           well-defined local previous-clause candidate here. */
        if(sr_pron(w+s.a)!=p)continue;
        SRChoice local=sr_previous(d,si,p);
        SRSpan prev=si?d->s[si-1]:(SRSpan){0};
        if(!sr_relevant(k,d,q,n,s,prev))continue;
        if(local.conflict){r.conflict=true;continue;}
        if(!local.found)continue;
        sr_choice(d,&r,local.span);
    }
    return r;
}
static SRChoice sr_narrator(const SRDoc*d,const char*body){
    SRChoice r={0};const SRWord*w=d->w;
    const char*opening=body;while(isspace((unsigned char)*opening))opening++;if(*opening=='"'||*opening=='\'')return r;
    for(size_t j=0;j<d->ns;j++){
        SRSpan s=d->s[j];size_t a=s.a;
        /* A quote speaker is not necessarily the narrator. Only
           narrative-level identity outside paired quotation marks. */
        if(a&&sr_gap(w+a-1,w+a,"\"'"))continue;
        unsigned quotes=0;for(const char*p=body;p<w[a].a;p++)if(*p=='"')quotes++;
        if(quotes%2)continue;
        
        size_t at=SIZE_MAX;
        if(s.z-a>=4&&sr_is(w+a,"my")&&sr_is(w+a+1,"name")&&sr_is(w+a+2,"is"))at=a+3;
        else if(s.z-a>=3&&sr_is(w+a,"i")&&sr_is(w+a+1,"am"))at=a+2;
        if(at==SIZE_MAX)continue;
        size_t z=sr_proper_end(w,at,s.z);
        if(z>at&&(z==s.z||sr_gap(w+z-1,w+z,",")))sr_choice(d,&r,(SRSpan){at,z});
    }
    return r;
}
static bool sr_possess(const SRWord*q,size_t n,size_t i){
    if(sr_is(q+i,"his")||sr_is(q+i,"its")||sr_is(q+i,"their")||sr_is(q+i,"my")||sr_is(q+i,"hers")||sr_is(q+i,"theirs")||sr_is(q+i,"mine"))return true;
    if(sr_is(q+i,"her")&&i+1<n&&!sr_rel(q+i+1)&&!sr_aux(q+i+1)&&!sr_pron(q+i+1))return true;
    return false;
}
static bool sr_refl(const SRWord*w){static const char*const a[]={"himself","herself","itself","themselves","myself",NULL};return sr_one(w,a);}
static bool sr_render(const SRDoc*d,SRSpan span,ChatBuf*b,bool possess){
    const SRWord*w=d->w;bool indefinite=sr_is(w+span.a,"a")||sr_is(w+span.a,"an");
    if(indefinite||(sr_is(w+span.a,"the")&&span.a+1<span.z)){
        if(!cb_add(b,"the "))return false;
        span.a++;
    }
    if(!cb_addn(b,w[span.a].a,(size_t)(w[span.z-1].z-w[span.a].a)))return false;
    if(possess){bool plural=lexical_nominal_plural(w[span.z-1].key);return cb_add(b,plural?"'":"'s");}
    return true;
}
static void sr_out(ChatBuf*b,const char*original,char**out,size_t cap,size_t*n){
    char*s=cb_take(b);if(!s)return;
    if(!*s||strlen(s)>1024||chat_equal(s,original)||*n>=cap){free(s);return;}
    for(size_t i=0;i<*n;i++)if(chat_equal(s,out[i])){free(s);return;}
    out[(*n)++]=s;
}
static void sr_pron_alt(const SRDoc*d,const char*question,const SRWord*q,size_t n,const SRChoice*r,char**out,size_t cap,size_t*used){
    ChatBuf b={0};const char*p=question;bool ok=true;
    for(size_t i=0;i<n&&ok;i++){
        SRPron pron=sr_pron(q+i);
        if(!pron)continue;
        if(!r[pron].found||r[pron].conflict||sr_refl(q+i)){free(b.s);return;}
        const char *aux=NULL;
        if(pron==SR_FIRST&&i>0&&sr_is(q+i,"i")){
            if(sr_is(q+i-1,"am"))aux="is";
            else if(sr_is(q+i-1,"do"))aux="does";
            else if(sr_is(q+i-1,"have"))aux="has";
        }
        if(aux&&q[i-1].a>=p)ok=cb_addn(&b,p,(size_t)(q[i-1].a-p))&&cb_add(&b,aux)&&cb_addn(&b,q[i-1].z,(size_t)(q[i].a-q[i-1].z));
        else ok=cb_addn(&b,p,(size_t)(q[i].a-p));
        if(ok)ok=sr_render(d,r[pron].span,&b,sr_possess(q,n,i));
        p=q[i].z;
    }
    if(ok)ok=cb_add(&b,p);
    if(ok)sr_out(&b,question,out,cap,used);else free(b.s);
}
static void sr_replace(const SRDoc*d,const char*question,const SRWord*q,SRSpan from,SRSpan to,char**out,size_t cap,size_t*used){
    ChatBuf b={0};bool ok=cb_addn(&b,question,(size_t)(q[from.a].a-question))&&sr_render(d,to,&b,false)&&cb_add(&b,q[from.z-1].z);
    if(ok)sr_out(&b,question,out,cap,used);else free(b.s);
}
typedef struct{SRSpan name,alias;} SRAlias;
static size_t sr_aliases(const Knowledge*k,const SRDoc*d,SRAlias*a,size_t cap){
    size_t n=0;const SRWord*w=d->w;
    for(size_t j=0;j<d->nm&&n<cap;j++){
        const SRMention*m=d->m+j;
        SRSpan s=d->s[m->sentence];size_t i=m->span.z;
        if(i>=s.z)continue;
        size_t at=SIZE_MAX;
        if(sr_is(w+i,"named")||sr_is(w+i,"called"))at=i+1;
        else if(i+2<s.z&&sr_is(w+i,"also")&&sr_is(w+i+1,"known")&&sr_is(w+i+2,"as"))at=i+3;
        if(at<s.z){
            size_t z=sr_proper_end(w,at,s.z);
            if(z>at)a[n++]=(SRAlias){{at,z},m->span};
        }else if(m->proper&&sr_gap(w+i-1,w+i,",(")){
            size_t end=sr_det(w+i)?sr_nominal_end(k,w,i,s.z):sr_proper_end(w,i,s.z);
            if(end>i&&end<s.z&&sr_gap(w+end-1,w+end,",)"))a[n++]=(SRAlias){m->span,{i,end}};
        }
    }
    return n;
}
static void sr_alias_candidates(const Knowledge*k,const SRDoc*d,const char*question,const SRWord*q,size_t n,char**out,size_t cap,size_t*used){
    SRAlias aliases[128];size_t na=sr_aliases(k,d,aliases,128);
    for(size_t i=1;i<n&&*used<cap;i++){
        if(sr_rel(q+i)||sr_aux(q+i)||sr_pron(q+i)||(i>0&&q[i].upper&&q[i-1].upper&&!sr_rel(q+i-1)&&!sr_aux(q+i-1)))continue;
        for(size_t end=n-i>8?i+8:n;end>i;end--){
            size_t z=end;if(z<n&&q[z-1].upper&&q[z].upper&&!sr_aux(q+z)&&!sr_rel(q+z))continue;
            SRChoice pick={0};
            for(size_t a=0;a<na;a++){
                if(sr_across(d->w,aliases[a].alias,q,(SRSpan){i,z})){
                    bool independent=false;
                    for(size_t m=0;m<d->nm;m++){
                        SRSpan other=d->m[m].span;
                        if(other.a==aliases[a].alias.a)continue;
                        if((sr_is(d->w+other.a,"a")||sr_is(d->w+other.a,"an")||sr_is(d->w+other.a,"another"))&&sr_span_eq(d->w,other,aliases[a].alias))independent=true;
                    }
                    if(independent)pick.conflict=true;
                    else sr_choice(d,&pick,aliases[a].name);
                }
                if(sr_across(d->w,aliases[a].name,q,(SRSpan){i,z}))sr_choice(d,&pick,aliases[a].alias);
            }
            if(pick.found&&!pick.conflict){
                /* Prefer the widest matching coordinate including its
                   determiner; do not replace a token within a larger name. */
                if(i>0&&sr_det(q+i-1))continue;
                sr_replace(d,question,q,(SRSpan){i,z},pick.span,out,cap,used);break;
            }
        }
    }
}
static void sr_relative(const Knowledge*k,const SRDoc*d,const char*question,const SRWord*q,size_t n,char**out,size_t cap,size_t*used){
    for(size_t i=2;i+2<n;i++){
        if(!sr_is(q+i,"who")&&!sr_is(q+i,"that")&&!sr_is(q+i,"which"))continue;
        size_t a=i-1;
        if(a&&sr_det(q+a-1))a--;
        /* Restrict the removable head to a generic person/thing. Named
           modifiers and classification requirements are not discarded. */
        if(!sr_is(q+i-1,"person")&&!sr_is(q+i-1,"individual")&&!sr_is(q+i-1,"one"))continue;
        if(a==i-1)continue;
        SRChoice best={0};size_t consumed=0;
        for(size_t m=0;m<d->nm;m++){
            const SRMention*x=d->m+m;
            if(!(x->kind&SR_HUMAN)||!x->subject)continue;
            SRSpan s=d->s[x->sentence];size_t p=x->span.z,j=i+1;
            if(p<s.z&&(sr_is(d->w+p,"who")||sr_is(d->w+p,"that")))p++;
            if(p>=s.z||!sr_verb(k,d->w+p,LX_BASE|LX_THIRD|LX_PAST|LX_ING))continue;
            while(p<s.z&&j<n&&j-i<=16&&sr_match(k,d->w+p,q+j)){p++;j++;}
            size_t len=j-(i+1);
            if(len<2||j>=n||!sr_verb(k,q+j,LX_BASE|LX_THIRD|LX_PAST|LX_ING))continue;
            if(len>consumed){best=(SRChoice){0};consumed=len;}
            if(len==consumed)sr_choice(d,&best,x->span);
        }
        if(best.found&&!best.conflict)sr_replace(d,question,q,(SRSpan){a,i+1+consumed},best.span,out,cap,used);
    }
}
static void sr_inverse(const Knowledge*k,const SRDoc*d,const char*body,const char*question,const SRWord*q,size_t n,char**out,size_t cap,size_t*used){
    if(n<3)return;
    SRChoice refs[6]={0};bool seen[6]={0};
    for(size_t i=1;i<n&&*used<cap;i++){
        /* A subject coordinate directly following an inverted auxiliary
           is sufficient to preserve subject/object distinction. */
        if(!sr_aux(q+i-1)||sr_pron(q+i))continue;
        for(size_t z=i+1;z<n&&z-i<=7;z++){
            if(!sr_verb(k,q+z,LX_BASE|LX_PAST|LX_THIRD|LX_ING)&&!sr_rel(q+z))continue;
            SRSpan asked={i,z};
            for(SRPron kind=SR_MALE;kind<=SR_FIRST;kind++){
                if(!seen[kind]){refs[kind]=kind==SR_FIRST?sr_narrator(d,body):sr_antecedent(k,d,q,n,kind);seen[kind]=true;}
                SRChoice r=refs[kind];
                if(!r.found||r.conflict||!sr_across(d->w,r.span,q,asked))continue;
                const char*sub=kind==SR_MALE?"he":kind==SR_FEMALE?"she":kind==SR_SINGULAR?"it":kind==SR_GROUP?"they":"I";
                const char*aux=NULL;
                if(kind==SR_FIRST){if(sr_is(q+i-1,"is"))aux="am";else if(sr_is(q+i-1,"does"))aux="do";else if(sr_is(q+i-1,"has"))aux="have";}
                ChatBuf b={0};bool ok;
                if(aux)ok=cb_addn(&b,question,(size_t)(q[i-1].a-question))&&cb_add(&b,aux)&&cb_addn(&b,q[i-1].z,(size_t)(q[i].a-q[i-1].z));
                else ok=cb_addn(&b,question,(size_t)(q[i].a-question));
                if(ok)ok=cb_add(&b,sub)&&cb_add(&b,q[z-1].z);
                if(ok)sr_out(&b,question,out,cap,used);else free(b.s);
            }
        }
    }
}
size_t reading_source_reference_alternatives(const Knowledge*k,const char*body,const char*question,char**out,size_t cap){
    if(!k||!body||!question||!out||!cap)return 0;
    SRWord q[SR_Q_MAX];size_t n=0,used=0;const char*p=question;
    while(n<SR_Q_MAX&&sr_next(&p,q+n))n++;
    if(!n||n==SR_Q_MAX)return 0;
    SRDoc d={0};
    if(!sr_doc(&d,body)||!sr_mentions(k,&d))goto done;
    SRChoice r[6]={0};bool pron=false;
    for(size_t i=0;i<n;i++){
        SRPron x=sr_pron(q+i);if(!x)continue;pron=true;
        if(!r[x].found&&!r[x].conflict){
            if(x==SR_FIRST){ /* first-person identity requires explicit name and no opening quote */
                const char*t=body;while(isspace((unsigned char)*t))t++;
                if(*t!='"'&&*t!='\'')r[x]=sr_narrator(&d,body);
            }else r[x]=sr_antecedent(k,&d,q,n,x);
        }
    }
    if(pron)sr_pron_alt(&d,question,q,n,r,out,cap,&used);
    else sr_inverse(k,&d,body,question,q,n,out,cap,&used);
    sr_alias_candidates(k,&d,question,q,n,out,cap,&used);
    sr_relative(k,&d,question,q,n,out,cap,&used);
done:
    free(d.w);free(d.s);free(d.m);return used;
}
