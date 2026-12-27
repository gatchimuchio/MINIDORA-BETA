/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_EXP5_REF_PRIVATE_H
#define MD_EXP5_REF_PRIVATE_H
#include "chat_exp2_context_private.h"
#include "chat_exp_repair.h"
bool reading_exp5_direct(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool*);
bool reading_exp4_direct(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool*);
bool reading_registry_expanded_raw(const Knowledge*,const char*,const char*,Evidence*,bool*,bool*);
#define R5_MAX_MENTIONS 20u
#define R5_WORDS 72u
#define R5_WINDOW 3u

/* Original source coordinates and finite-clause surface are separated.
   A transient expanded sentence licenses a proof only through its source
   span and explicit identity binding; it never becomes memory. */
typedef struct{
 NDSpan actor;
 size_t a,v,n;
 unsigned ref;
 bool copula;
} R5Frame;
typedef struct{
 NDSpan name,proof;
 ECType type;
 unsigned gender;
 bool valid;
} R5Entity;
typedef struct{R5Entity e[R5_MAX_MENTIONS];size_t n;bool ambiguous;}R5Mentions;
static inline bool r5_valid(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,const Evidence*e,const bool*p){
    return k&&b&&q&&e&&p&&!e->n&&(!i||!i->hard_limited)&&strlen(b)<=65536&&strlen(q)<=1024&&
        er_head(q)&&!nd_reference(q);
}
static inline bool r5_order(const char*s){return ND_IS(s,"then","later","next","afterward","afterwards","subsequently","finally","thereafter","also","now");}
static inline bool r5_temporal(const char*s){
    return isdigit((unsigned char)*s)||ND_IS(s,"today","yesterday","tomorrow","monday","tuesday","wednesday","thursday","friday","saturday","sunday","january","february","march","april","may","june","july","august","september","october","november","december","morning","afternoon","evening","night","noon","midnight");
}
static inline NDSpan r5_span(const NDWord*w,size_t a,size_t z){
    return a<z?(NDSpan){w[a].s.a,w[z-1].s.z}:(NDSpan){0};
}
static inline bool r5_literal(NDSpan s,NDSpan x){return x.a&&ec_literal(s,x);}
static inline bool r5_assertive(NDSpan s){
    NDWord w[R5_WORDS];size_t n=nd_words(s,w,R5_WORDS);
    if(!n||nd_suffix(s,"?"))return false;
    for(const char*p=s.a;p<s.z;p++)if(*p=='"'||*p=='?'||*p==':'||*p==';'||*p=='('||*p==')'||(s.z-p>=3&&!memcmp(p,"“",3)))return false;
    for(size_t j=0;j<n;j++)if(ND_IS(w[j].key,"if","unless","whether","might","may","would","could","perhaps","possibly","probably","allegedly","claimed","reported","said","thought","believed","supposed","either","or","but","although","while","because"))return false;
    return true;
}
static inline bool r5_finite(const Knowledge*k,const NDWord*w){
    if(ec_be(w->key)||ND_IS(w->key,"do","does","did","has","have","had","didn't","doesn't","don't","isn't","wasn't","aren't","weren't","hasn't","haven't","hadn't"))return true;
    if(ec_ref(w->key)||ec_wh(w->key)||ec_det(w->key)||ec_prep(w->key)||ec_join(w->key)||ec_adverb(w->key))return false;
    LexVerbs candidates={0};
    if(!lexical_verbs(k,w->key,&candidates)||candidates.limited)return false;
    for(size_t j=0;j<candidates.count;j++)if(candidates.candidates[j].known&&(candidates.candidates[j].forms&(LX_BASE|LX_PAST|LX_THIRD)))return true;
    return false;
}
static inline bool r5_frame(const Knowledge*k,NDSpan s,const NDWord*w,size_t n,R5Frame*f){
    memset(f,0,sizeof*f);
    if(!n||!r5_assertive(s))return false;
    size_t a=0;while(a<n&&r5_order(w[a].key))a++;
    if(a+1>=n)return false;
    unsigned ref=ec_ref(w[a].key);
    if(ref){
        if(!ec2_gender_ref(w[a].key))return false;
        size_t v=a+1;while(v<n&&ec_adverb(w[v].key))v++;
        if(v>=n||!r5_finite(k,w+v))return false;
        *f=(R5Frame){w[a].s,a,v,n,ref,ec_be(w[v].key)};return true;
    }
    for(size_t z=a+1;z<n&&z-a<=12;z++){
        if(!ec_np(k,w,a,z))continue;
        size_t v=z;while(v<n&&ec_adverb(w[v].key))v++;
        if(v>=n||!r5_finite(k,w+v))continue;
        *f=(R5Frame){r5_span(w,a,z),a,v,n,0,ec_be(w[v].key)};return true;
    }
    return false;
}
static inline unsigned r5_gender(const NDWord*w,size_t n){
    if(!n)return 0;
    const char*h=w[n-1].key;
    if(isupper((unsigned char)*w[0].s.a)&&!ec_det(w[0].key)&&!ND_IS(w[0].key,"mr","mrs","ms","miss","sir"))return 0;
    if(ND_IS(h,"man","boy","father","son","husband","brother","king","prince","uncle","grandfather","male","gentleman")||ND_IS(w[0].key,"mr","sir"))return 1;
    if(ND_IS(h,"woman","girl","mother","daughter","wife","sister","queen","princess","aunt","grandmother","female","lady")||ND_IS(w[0].key,"mrs","ms","miss"))return 2;
    return 0;
}
static inline bool r5_class(const Knowledge*k,const char*s,const char*c){
    LexClassResult r=LEX_UNOBSERVED;
    return k->lexicon&&lexicon_classify(k->lexicon,s,c,&r,NULL)&&r==LEX_CONFIRMED;
}
static inline R5Entity r5_entity(const Knowledge*k,NDSpan name,NDSpan proof){
    R5Entity e={0};NDWord w[R5_WORDS];size_t n=name.a?nd_words(name,w,R5_WORDS):0;
    if(!n||!ec_np(k,w,0,n)||r5_temporal(w[n-1].key)||ec_ref(w[0].key))return e;
    e=(R5Entity){name,proof,ec_type(k,name,false),r5_gender(w,n),true};
    const char*h=w[n-1].key;
    if((ec_det(w[0].key)||!isupper((unsigned char)*w[0].s.a))&&lexical_nominal_plural(h)){e.type=EC_PLURAL;e.gender=0;return e;}
    if(e.gender)e.type=EC_HUMAN;
    if(e.type==EC_UNKNOWN){
        if(ND_IS(h,"child","person","teacher","doctor","worker","student","nurse","friend","neighbor","neighbour","captain","officer","scientist","engineer","farmer","pilot","baker","clerk","manager","driver")||r5_class(k,h,"person"))e.type=EC_HUMAN;
        else if(!isupper((unsigned char)*w[0].s.a)||ec_det(w[0].key)){
            if(ND_IS(h,"lamp","book","cup","car","truck","door","box","bridge","house","city","town","road","building","room","tool","letter","table","chair","tree","flower","bicycle","train","ship","bag","vase","kettle","plate","clock","stone")||
               r5_class(k,h,"artifact")||r5_class(k,h,"location")||r5_class(k,h,"plant")||r5_class(k,h,"substance"))e.type=EC_INANIMATE;
        }
    }
    return e;
}
static inline bool r5_compat(R5Entity e,unsigned ref){
    if(!e.valid||!ec2_compatible(e.type,ref))return false;
    return !e.gender||e.gender==ref;
}
static inline bool r5_add(R5Mentions*m,R5Entity e){
    if(!e.valid)return true;
    for(size_t j=0;j<m->n;j++)if(ec_exact(m->e[j].name,e.name)){
        R5Entity*x=m->e+j;
        if(x->gender&&e.gender&&x->gender!=e.gender)m->ambiguous=true;
        if(x->type!=EC_UNKNOWN&&e.type!=EC_UNKNOWN&&x->type!=e.type)m->ambiguous=true;
        if(!x->gender)x->gender=e.gender;
        if(x->type==EC_UNKNOWN)x->type=e.type;
        if(e.proof.a<x->proof.a)x->proof=e.proof;
        return true;
    }
    if(m->n>=R5_MAX_MENTIONS){m->ambiguous=true;return false;}
    m->e[m->n++]=e;return true;
}
static inline bool r5_gap(const NDWord*w,size_t j){
    if(!j)return false;
    for(const char*p=w[j-1].s.z;p<w[j].s.a;p++)if(strchr(",;:()",*p))return true;
    return false;
}
/* Extract every compatible participant in a simple antecedent clause.
   An unsupported subordinate or unresolved pronoun invalidates that
   antecedent window instead of silently omitting a competitor. */
static inline bool r5_scan_bound(const Knowledge*k,NDSpan s,R5Mentions*m,R5Entity subject,NDSpan replaced,R5Entity argument){
    NDWord w[R5_WORDS];size_t n=nd_words(s,w,R5_WORDS);R5Frame f={0};
    if(!r5_frame(k,s,w,n,&f)||(f.ref&&!subject.valid))return false;
    R5Entity actor=f.ref?subject:r5_entity(k,f.actor,s);if(!actor.valid)return false;
    size_t j=f.v+1;
    if(f.copula&&j<n&&ND_IS(w[j].key,"a","an","the")){
        size_t z=j+1;while(z<n&&!ec_prep(w[z].key)&&!ec_join(w[z].key)&&!r5_gap(w,z))z++;
        R5Entity cls=r5_entity(k,r5_span(w,j,z),s);
        if(cls.valid&&(cls.type==EC_HUMAN||cls.type==EC_INANIMATE||cls.type==EC_PLURAL)){
            actor.type=cls.type;actor.gender=cls.gender;j=z;
        }
    }
    if(!r5_add(m,actor))return false;
    /* Skip verb particles/auxiliary continuations before the first
       argument, but never skip a source noun just because its spelling
       is also an infinitive. */
    if(j==f.v+1){
        while(j<n&&(ec_adverb(w[j].key)||(!strcmp(w[j].key,"not"))))j++;
        if(ec_aux(w[f.v].key)&&!f.copula&&j<n&&ec_verb(k,w+j,LX_BASE|LX_PART|LX_ING,NULL))j++;
        else if(f.copula&&j<n&&(ec_verb(k,w+j,LX_PART|LX_ING,NULL)))j++;
    }
    while(j<n){
        const char*t=w[j].key;
        if(replaced.a&&w[j].s.a==replaced.a){if(!r5_add(m,argument))return false;j++;continue;}
        if(ec_ref(t)||ND_IS(t,"that","which","who","whom","whose")||ec_aux(t))return false;
        if(ec_prep(t)||r5_order(t)||ec_adverb(t)||!strcmp(t,"and")||r5_temporal(t)){j++;continue;}
        size_t z=j+1;
        while(z<n&&!ec_prep(w[z].key)&&!ec_join(w[z].key)&&!ec_adverb(w[z].key)&&!r5_gap(w,z)&&!r5_temporal(w[z].key)){
            if(ec_ref(w[z].key)||ec_aux(w[z].key))return false;
            z++;
        }
        if(!ec_np(k,w,j,z)){
            if(z!=j+1||!ec_verb(k,w+j,LX_BASE|LX_PAST|LX_THIRD|LX_PART|LX_ING,NULL))return false;
        }else{
            R5Entity e=r5_entity(k,r5_span(w,j,z),s);if(e.valid&&!r5_add(m,e))return false;
        }
        j=z;
    }
    return !m->ambiguous;
}
static inline bool r5_scan(const Knowledge*k,NDSpan s,R5Mentions*m){return r5_scan_bound(k,s,m,(R5Entity){0},(NDSpan){0},(R5Entity){0});}
static inline bool r5_same_paragraph(NDSpan prev,NDSpan s){
    size_t nl=0;for(const char*p=prev.z;p<s.a;p++)if(*p=='\n'&&++nl>1)return false;
    return true;
}
static inline void r5_window_push(NDSpan*h,size_t*n,NDSpan s){
    if(*n&&(!s.a||!r5_same_paragraph(h[*n-1],s)))*n=0;
    if(*n==R5_WINDOW){memmove(h,h+1,(R5_WINDOW-1)*sizeof*h);(*n)--;}
    h[(*n)++]=s;
}
static inline R5Entity r5_unique(const R5Mentions*m,unsigned ref,NDSpan exclude){
    R5Entity hit={0};if(m->ambiguous)return hit;
    for(size_t j=0;j<m->n;j++)if(r5_compat(m->e[j],ref)&&(!exclude.a||!ec_exact(exclude,m->e[j].name))){
        if(hit.valid)return (R5Entity){0};
        hit=m->e[j];
    }
    return hit;
}
static inline bool r5_overlap(const Knowledge*k,const char*q,const char*synthetic){
    NDWord a[R5_WORDS],b[R5_WORDS];size_t n=nd_words(nd_question(nd_text(q)),a,R5_WORDS),m=nd_words(nd_text(synthetic),b,R5_WORDS);if(!n||!m)return false;
    size_t matches=0;
    for(size_t j=0;j<n;j++){
        if(ec_wh(a[j].key)||ec_aux(a[j].key)||ec_prep(a[j].key)||ec_det(a[j].key)||ec_adverb(a[j].key)||ND_IS(a[j].key,"many","much","long","often","else"))continue;
        bool same=false;
        for(size_t l=0;l<m&&!same;l++){
            if(!strcmp(a[j].key,b[l].key)||lexical_noun_equal(a[j].key,b[l].key)){same=true;break;}
            LexVerb x={0},y={0};
            if(ec_verb(k,a+j,LX_BASE|LX_THIRD|LX_PAST|LX_PART|LX_ING,&x)&&ec_verb(k,b+l,LX_BASE|LX_THIRD|LX_PAST|LX_PART|LX_ING,&y)&&chat_equal(x.lemma,y.lemma))same=true;
        }
        if(!same&&((j>0&&isupper((unsigned char)*a[j].s.a))||r5_temporal(a[j].key)))return false;
        matches+=same;
    }
    return matches>0;
}
/* Use the same independent direct operators as the normal path. Every
   returned nonpolar answer must be present in the unmodified proof;
   the temporary view itself is never exposed as evidence. */
static inline bool r5_project(const Knowledge*k,const char*body,const char*q,const char*synthetic,NDSpan proof,ErPick*pick,const char*id){
    if(!synthetic||!proof.a||proof.z<=proof.a||proof.z-proof.a>EC_PROOF_LIMIT||!r5_overlap(k,q,synthetic))return true;
    char*original=nd_slice(proof);if(!original)return false;
    if(!nd_proof_in(body,original)){free(original);return true;}
    Evidence e={0};bool polar=false,conf=false,ok=true;ReadIndex empty={0};
    ok=reading_exp4_direct(k,synthetic,&empty,q,&e,&polar,&conf);
    if(ok&&!conf&&!e.n)ok=reading_exp5_direct(k,synthetic,&empty,q,&e,&polar,&conf);
    if(ok&&!conf&&!e.n){char*focus=NULL;
        if(nd_polar(q)){polar=true;ok=reading_polar_exact(k,synthetic,q,&e);}
        else{polar=false;ok=reading_span_query(k,synthetic,q,&e,&focus);}
        free(focus);
    }
    if(ok&&!conf&&!e.n)ok=reading_registry_raw_status(k,synthetic,q,&e,&polar,&conf);
    if(ok&&!conf&&!e.n)ok=reading_registry_expanded_raw(k,synthetic,q,&e,&polar,&conf);
    if(conf)pick->conflict=true;
    if(ok&&!conf&&e.n&&reading_raw_proof_valid(synthetic,&e)){
        bool valid=true;
        for(size_t j=1;j<e.n;j++)if(!ec_same_value(e.e[0].value,e.e[j].value))valid=false;
        if(!polar&&!ec_literal(nd_text(original),nd_text(e.e[0].value)))valid=false;
        if(polar&&!chat_equal(e.e[0].value,"一致")&&!chat_equal(e.e[0].value,"反証"))valid=false;
        if(valid){
            Evidence x={0};ok=evidence_add(&x,e.e[0].value,"原文事象・参照先の独立照合",original,id);
            if(ok)er_offer(pick,body,&x,polar);
            evidence_free(&x);
        }
    }
    evidence_free(&e);free(original);return ok;
}
static inline bool r5_substitute(ChatBuf*b,NDSpan raw,NDSpan at,NDSpan target,bool possessive){
    return cb_addn(b,raw.a,(size_t)(at.a-raw.a))&&ec_add_name(b,target)&&(!possessive||cb_add(b,"'s"))&&cb_addn(b,at.z,(size_t)(raw.z-at.z));
}
#endif
