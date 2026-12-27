/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_polar_private.h"

/* Argument alignment uses actor, finite time, modality, lexical predicate,
 * direct patient and separately keyed prepositional slots. Extra positive
 * circumstances may specialize an event; a negative statement with extra
 * circumstances cannot refute the generalized event. */
#define P4_SLOTS 12
typedef struct {const char*role;EpRange value;} A4Slot;
typedef struct {P4Time time;EpRange actor,object;char verb[80];A4Slot pp[P4_SLOTS];size_t n;bool object_np;} A4Frame;

static bool a4_verb_eq(const Knowledge*k,const char*q,const char*s,bool pos){
    if(p4_same_lex(k,q,s,LEX_VERB))return true;
    /* These pairs preserve grammatical argument order and the named
       action, unlike arbitrary cosine or overlapping-sense matches. */
    static const char*const pairs[][2]={
        {"buy","purchase"},{"begin","start"},{"choose","select"},
        {"construct","build"},{"assist","help"},{"repair","fix"},
        {"finish","complete"},{"resemble","look like"},{"enter","go into"},
        {"answer","respond to"},{"reply to","respond to"},
        {"live in","reside in"},{"arrive at","reach"},{"depart from","leave"},
        {"return to","go back to"},
        {"discover","find out"},{"inhabit","live in"},{"participate in","take part in"}
    };
    for(size_t i=0;i<sizeof pairs/sizeof*pairs;i++)
        if((!strcmp(q,pairs[i][0])&&!strcmp(s,pairs[i][1]))||(!strcmp(q,pairs[i][1])&&!strcmp(s,pairs[i][0])))return true;
    return pos&&k->lexicon&&lexicon_verb_entails(k->lexicon,s,q);
}
static bool a4_adj_eq(const Knowledge*k,const char*q,const char*s){
    if(p4_same_lex(k,q,s,LEX_ADJ))return true;
    static const char*const pairs[][2]={
        {"large","big"},{"joyful","happy"},{"glad","happy"},{"tiny","minute"},
        {"angry","mad"},{"accurate","correct"},{"incorrect","wrong"},
        {"ill","sick"},{"frightened","scared"},{"afraid","scared"},
        {"fast","quick"},
        {"deceased","dead"},{"exhausted","worn-out"},
        {"wealthy","rich"},{"fortunate","lucky"},{"unfortunate","unlucky"}
    };
    for(size_t i=0;i<sizeof pairs/sizeof*pairs;i++)
        if((!strcmp(q,pairs[i][0])&&!strcmp(s,pairs[i][1]))||(!strcmp(q,pairs[i][1])&&!strcmp(s,pairs[i][0])))return true;
    return false;
}
static bool a4_role(const char*s){return ep_prep(s)&&!EP_IS(s,"of","as","about","against","during","while","since","until","before","after");}
static bool a4_timeword(const char*s){return EP_IS(s,"yesterday","today","tomorrow","tonight","now","then","recently","earlier","later");}
static bool a4_tailnoun(const Knowledge*k,const EpTokens*t,EpRange r){
    if(!ep_np(t,r,false))return false;
    for(size_t j=r.a;j<r.z;j++)if(a4_timeword(t->w[j].k)||ep_neg(t->w[j].k)||ep_report(t->w[j].k)||ep_aux(t->w[j].k))return false;
    const EpWord*h=t->w+r.z-1;LexSenses s={0};
    return h->name||(k->lexicon&&lexicon_nominal_senses(k->lexicon,h->k,LEX_EN,&s)&&s.n&&!s.limited);
}
static bool a4_slot(A4Frame*f,const char*role,EpRange r){
    if(r.a>=r.z||f->n==P4_SLOTS)return false;
    for(size_t i=0;i<f->n;i++)if(!strcmp(f->pp[i].role,role))return false;
    f->pp[f->n++]=(A4Slot){role,r};return true;
}
static bool a4_tail(const Knowledge*k,const EpTokens*t,size_t a,A4Frame*f){
    while(a<t->n&&p4_adv(t->w[a].k)&&!a4_timeword(t->w[a].k))a++;
    size_t z=t->n;
    while(z>a&&p4_adv(t->w[z-1].k)&&!a4_timeword(t->w[z-1].k))z--;
    size_t p=a;
    while(p<z&&!a4_role(t->w[p].k)&&!a4_timeword(t->w[p].k))p++;
    f->object=(EpRange){a,p};
    f->object_np=a4_tailnoun(k,t,f->object);
    if(a<p&&f->time.aspect!=P4_COPULA&&!f->object_np)return false;
    if(a<p&&f->time.aspect==P4_COPULA){
        for(size_t j=a;j<p;j++)if(ep_aux(t->w[j].k)||ep_neg(t->w[j].k)||ep_report(t->w[j].k)||a4_role(t->w[j].k))return false;
    }
    while(p<z){
        const char*role=t->w[p].k;
        if(a4_timeword(role)){
            if(!a4_slot(f,"@time",(EpRange){p,p+1}))return false;
            p++;continue;
        }
        if(!a4_role(role))return false;
        size_t b=++p;while(p<z&&!a4_role(t->w[p].k)&&!a4_timeword(t->w[p].k))p++;
        if(!a4_tailnoun(k,t,(EpRange){b,p})||!a4_slot(f,role,(EpRange){b,p}))return false;
    }
    return f->object.a<f->object.z||f->n||f->time.aspect!=P4_COPULA;
}
static bool a4_parse(const Knowledge*k,const EpTokens*t,size_t j,bool query,int tense,A4Frame*f){
    size_t start=query?1:0;
    P4Time tm=query?p4_aux(t->w[0].k):(P4Time){0};
    if(query&&!tm.aspect)return false;
    if(query&&ep_eq(t,start,"not")){tm.neg=true;start++;}
    size_t ae=j;while(ae>start&&p4_adv(t->w[ae-1].k))ae--;
    if(j>=t->n||!p4_subject(t,(EpRange){start,ae}))return false;
    f->actor=(EpRange){start,ae};
    size_t v=j;
    if(!query){
        tm=p4_aux(t->w[v].k);
        if(tm.aspect)v++;
        else tm=(P4Time){tense,P4_SIMPLE,false};
    }
    while(v<t->n&&p4_adv(t->w[v].k))v++;
    if(v<t->n&&EP_IS(t->w[v].k,"not","never")){if(tm.neg)return false;tm.neg=true;v++;}
    while(v<t->n&&p4_adv(t->w[v].k))v++;
    if(v>=t->n)return false;
    unsigned forms=0;
    if(tm.aspect==P4_COPULA){
        if(ep_lemma(k,t->w[v].k,LX_ING,NULL,f->verb)){
            tm.aspect=P4_PROGRESS;v++;
        }else strcpy(f->verb,"be");
    }else{
        if(tm.aspect==P4_SIMPLE)forms=query||p4_aux(t->w[j].k).aspect?LX_BASE:tm.tense==1?LX_PAST:LX_THIRD|LX_BASE;
        else forms=tm.aspect==P4_PERFECT?LX_PART:LX_BASE;
        if(!ep_lemma(k,t->w[v].k,forms,NULL,f->verb)||!p4_action_safe(f->verb))return false;
        v++;
    }
    if(tm.aspect==P4_PROGRESS&&!p4_action_safe(f->verb))return false;
    f->time=tm;
    /* Explicit phrasal equivalents keep the particle's argument in the
       same slot as the corresponding single-word transitive predicate. */
    static const struct{const char*verb,*part,*norm;} particle[]={
        {"look","like","look like"},{"go","into","go into"},{"respond","to","respond to"},
        {"reply","to","reply to"},{"live","in","live in"},{"reside","in","reside in"},
        {"arrive","at","arrive at"},{"depart","from","depart from"},{"return","to","return to"},
        {"find","out","find out"},{"participate","in","participate in"},
        {"inhabit","","inhabit"}
    };
    if(strcmp(f->verb,"be")&&v<t->n){
        if(!strcmp(f->verb,"go")&&ep_eq(t,v,"back")&&ep_eq(t,v+1,"to")){strcpy(f->verb,"go back to");v+=2;}
        else if(!strcmp(f->verb,"take")&&ep_eq(t,v,"part")&&ep_eq(t,v+1,"in")){strcpy(f->verb,"take part in");v+=2;}
        else for(size_t j2=0;j2<sizeof particle/sizeof*particle;j2++)if(!strcmp(f->verb,particle[j2].verb)&&ep_eq(t,v,particle[j2].part)){
            strcpy(f->verb,particle[j2].norm);v++;break;
        }
    }
    return a4_tail(k,t,v,f);
}
static bool a4_location_slot(const char*s){
    return EP_IS(s,"in","on","at","with","by","near","inside","outside","behind","beside","under","over","around","through","across","from","to","into","@time");
}
static bool a4_safe_omit(const A4Frame*f,const char*s){
    /* No omission of a selected complement of a prepositional/particle
       verb, including looked at, depended on, listened to. */
    return f->object.a<f->object.z&&a4_location_slot(s)&&!EP_IS(s,"to","into","from","with")&&strcmp(f->verb,"be");
}
static bool a4_object(const Knowledge*k,const EpTokens*q,const A4Frame*a,const EpTokens*s,const A4Frame*b,bool exact){
    EpRange x=a->object,y=b->object;
    if(x.a==x.z||y.a==y.z)return x.a==x.z&&y.a==y.z;
    if(!strcmp(a->verb,"be")&&x.z-x.a==1&&y.z-y.a==1)
        return a4_adj_eq(k,q->w[x.a].k,s->w[y.a].k);
    if(p4_range_same(k,q,x,s,y,LEX_NOUN))return true;
    if(exact||!a->object_np||!b->object_np)return false;
    /* A more specific nominal head implies a requested indefinite
       class, but not identity with an arbitrary named entity. */
    if(ep_det(q->w[x.a].k))x.a++;
    if(ep_det(s->w[y.a].k))y.a++;
    if(x.a>=x.z||y.a>=y.z||x.z-x.a!=1||q->w[x.a].name||s->w[y.z-1].name)return false;
    if(!EP_IS(q->w[a->object.a].k,"a","an","some","any"))return false;
    const char*want=q->w[x.a].k,*actual=s->w[y.z-1].k;
    if(p4_same_lex(k,want,actual,LEX_NOUN))return true;
    LexClassResult c=LEX_UNOBSERVED;
    return k->lexicon&&lexicon_classify(k->lexicon,actual,want,&c,NULL)&&c==LEX_CONFIRMED;
}
static int a4_match(const Knowledge*k,const EpTokens*q,const A4Frame*a,const EpTokens*s,const A4Frame*b){
    if(!p4_time_same(a->time,b->time)||!p4_range_same(k,q,a->actor,s,b->actor,0)||
       !a4_verb_eq(k,a->verb,b->verb,!b->time.neg)||!a4_object(k,q,a,s,b,b->time.neg))return 0;
    unsigned matches=0;
    for(size_t j=0;j<a->n;j++){
        bool found=false;
        for(size_t l=0;l<b->n;l++)if(!(matches&(1u<<l))&&!strcmp(a->pp[j].role,b->pp[l].role)&&
          p4_range_same(k,q,a->pp[j].value,s,b->pp[l].value,LEX_NOUN)){matches|=1u<<l;found=true;break;}
        if(!found)return 0;
    }
    for(size_t j=0;j<b->n;j++)if(!(matches&(1u<<j))&&(b->time.neg||!a4_safe_omit(b,b->pp[j].role)))return 0;
    return a->time.neg==b->time.neg?1:-1;
}
bool reading_exp4_polar_alignment(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!p4_input(k,body,q,out,polar))return true;
    *polar=false;EpTokens qt=ep_tokens((EpSpan){q,q+strlen(q)});
    if(qt.n<3||!p4_aux(qt.w[0].k).aspect||!p4_words_safe(&qt,0,qt.n))return true;
    /* A requested manner/frequency modifier is not an optional source
       specification. Leave that coordinate to a dedicated provider. */
    for(size_t j=1;j<qt.n;j++)if(p4_adv(qt.w[j].k)&&!a4_timeword(qt.w[j].k))return true;
    A4Frame requests[12];size_t n=0;
    for(size_t j=2;j<qt.n&&j<=12;j++){A4Frame a={0};if(a4_parse(k,&qt,j,true,0,&a))requests[n++]=a;}
    if(!n)return true;
    const char*p=body;EpSpan s;EpPick pick={0};size_t count=0;
    while(ep_sentence(&p,&s)&&++count<=1024){
        if(!ep_clean(s))continue;
        EpTokens st=ep_tokens(s);if(st.n<2||!p4_words_safe(&st,0,st.n))continue;
        for(size_t r=0;r<n;r++)for(size_t z=1;z<st.n&&z<=11;z++){
            A4Frame b={0};if(!a4_parse(k,&st,z,false,requests[r].time.tense,&b))continue;
            if(b.time.neg){bool restricted=false;for(size_t j=1;j<st.n;j++)if(p4_adv(st.w[j].k)&&!a4_timeword(st.w[j].k))restricted=true;if(restricted)continue;}
            ep_pick(&pick,a4_match(k,&qt,requests+r,&st,&b),s,(EpSpan){0});
        }
    }
    return ep_finish(&pick,out,polar,"提示資料（述語同一性・項と付加詞の座標整合）","reading-exp4-polar-alignment-v1");
}
