/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp5_ref_private.h"

/* Definite descriptions refer to a previously introduced person/object
 * only where a literal class or appositional identity licenses it. The
 * description's explicit modifiers must survive; multiple independently
 * introduced members of the class prevent substitution. */
typedef struct{NDSpan name,desc,proof;unsigned tense;} R5Desc;
static unsigned r5d_tense(const Knowledge*k,const NDWord*w){
    if(ND_IS(w->key,"was","were","did","had","wasn't","weren't","didn't","hadn't"))return LX_PAST;
    if(ND_IS(w->key,"is","are","am","do","does","has","have","isn't","aren't","doesn't","don't","hasn't","haven't"))return LX_THIRD;
    LexVerb lex={0};
    if(!ec_verb(k,w,LX_BASE|LX_PAST|LX_THIRD,&lex))return 0;
    bool past=(lex.forms&LX_PAST)!=0,present=(lex.forms&(LX_BASE|LX_THIRD))!=0;
    return past!=present?(past?LX_PAST:LX_THIRD):0;
}
static bool r5d_name(const Knowledge*k,const NDWord*w,size_t a,size_t z){
    return a<z&&ec_np(k,w,a,z)&&isupper((unsigned char)*w[a].s.a)&&!ec_det(w[a].key);
}
static bool r5d_desc(const Knowledge*k,const NDWord*w,size_t a,size_t z){
    return a+1<z&&ND_IS(w[a].key,"a","an","the")&&ec_np(k,w,a,z)&&!r5_temporal(w[z-1].key);
}
static bool r5d_match(const Knowledge*k,NDSpan intro,NDSpan ref){
    NDWord x[R5_WORDS],y[R5_WORDS];size_t n=nd_words(intro,x,R5_WORDS),m=nd_words(ref,y,R5_WORDS);
    if(n<2||m<2||strcmp(y[0].key,"the"))return false;
    const char*head=x[n-1].key,*requested=y[m-1].key;
    bool match=lexical_noun_equal(head,requested)||(k->lexicon&&lexicon_equivalent(k->lexicon,head,requested,LEX_EN,LEX_NOUN));
    if(!match)return false;
    size_t l=1;
    for(size_t j=1;j+1<m;j++){
        while(l+1<n&&strcmp(y[j].key,x[l].key))l++;
        if(l+1>=n)return false;
        l++;
    }
    return true;
}
static bool r5d_identity(const Knowledge*k,NDSpan s,R5Desc*out){
    if(!r5_assertive(s))return false;
    NDWord w[R5_WORDS];size_t n=nd_words(s,w,R5_WORDS);if(n<3)return false;
    /* One finite copula and a source-literal descriptive complement. */
    R5Frame f={0};
    if(r5_frame(k,s,w,n,&f)&&!f.ref&&f.copula){
        if(r5d_name(k,w,f.a,f.v)&&r5d_desc(k,w,f.v+1,n)){
            *out=(R5Desc){f.actor,r5_span(w,f.v+1,n),s,r5d_tense(k,w+f.v)};return out->tense!=0;
        }
        if(r5d_desc(k,w,f.a,f.v)&&r5d_name(k,w,f.v+1,n)&&!strcmp(w[f.a].key,"the")){
            *out=(R5Desc){r5_span(w,f.v+1,n),f.actor,s,r5d_tense(k,w+f.v)};return out->tense!=0;
        }
    }
    /* Named apposition with two actual comma delimiters. */
    size_t a=0,z=0;
    for(size_t j=1;j<n;j++)if(r5_gap(w,j)){
        bool comma=false;
        for(const char*p=w[j-1].s.z;p<w[j].s.a;p++)if(*p==',')comma=true;
        if(!comma)return false;
        if(!a)a=j;
        else{z=j;break;}
    }
    if(a&&z&&r5d_name(k,w,0,a)&&r5d_desc(k,w,a,z)&&r5_finite(k,w+z)){
        *out=(R5Desc){r5_span(w,0,a),r5_span(w,a,z),s,r5d_tense(k,w+z)};return out->tense!=0;
    }
    return false;
}
static bool r5d_denied(const Knowledge*k,NDSpan s,NDSpan ref,NDSpan name){
    NDWord w[R5_WORDS];size_t n=nd_words(s,w,R5_WORDS);
    if(n<4||!ec_literal(s,name))return false;
    for(size_t j=1;j+1<n;j++){
        if(!ec_exact(r5_span(w,0,j),name))continue;
        size_t d=j+1;
        bool neg=ND_IS(w[j].key,"isn't","aren't","wasn't","weren't");
        if(ec_be(w[j].key)&&d<n&&ND_IS(w[d].key,"not","never")){neg=true;d++;}
        if(!neg||d>=n)continue;
        if(r5d_desc(k,w,d,n)&&r5d_match(k,r5_span(w,d,n),ref))return true;
    }
    return false;
}
static bool r5d_competing(const Knowledge*k,NDSpan s,NDSpan ref,NDSpan name){
    NDWord w[R5_WORDS];size_t n=nd_words(s,w,R5_WORDS);
    for(size_t j=0;j<n;j++)if(ND_IS(w[j].key,"a","an","another","each","every","two","three")){
        size_t z=j+1;while(z<n&&z-j<10&&!ec_prep(w[z].key)&&!ec_join(w[z].key)&&!ec_aux(w[z].key)&&!r5_gap(w,z)&&(z==j+1||!r5_finite(k,w+z)))z++;
        if(z==j+1)continue;
        NDSpan intro=r5_span(w,j,z);
        if(r5d_match(k,intro,ref)&&!ec_literal(s,name))return true;
    }
    return false;
}
bool reading_exp5_ref_definite(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!r5_valid(k,b,i,q,out,p))return true;
    *p=false;
    if(!chat_ascii_word_match(b,"the"))return true;
    const char*cur=b,*end=b+strlen(b);NDSpan s={0},history[R5_WINDOW]={0};size_t hn=0;ErPick pick={0};bool ok=true;
    while(ok&&!pick.conflict&&nd_next_sentence(&cur,end,&s)){
        if(hn&&!r5_same_paragraph(history[hn-1],s))hn=0;
        NDWord w[R5_WORDS];size_t n=nd_words(s,w,R5_WORDS);
        if(!n||!hn||!r5_assertive(s)){r5_window_push(history,&hn,s);continue;}
        R5Frame current={0};
        if(!r5_frame(k,s,w,n,&current)||current.ref){r5_window_push(history,&hn,s);continue;}
        unsigned tense=r5d_tense(k,w+current.v);
        if(!tense){r5_window_push(history,&hn,s);continue;}
        NDSpan ref={0};R5Desc chosen={0};bool collision=false;
        for(size_t a=0;a+1<n&&!collision;a++)if(!strcmp(w[a].key,"the")){
            size_t z=a+1;
            while(z<n&&z-a<=12&&!ec_prep(w[z].key)&&!ec_join(w[z].key)&&!ec_aux(w[z].key)&&!r5_gap(w,z)){
                if(z>a+1&&r5_finite(k,w+z))break;
                z++;
            }
            if(z<=a+1||!r5d_desc(k,w,a,z))continue;
            NDSpan candidate=r5_span(w,a,z);
            R5Desc found={0};
            for(size_t j=0;j<hn;j++){
                R5Desc d={0};
                if(r5d_identity(k,history[j],&d)&&r5d_match(k,d.desc,candidate)){
                    if(d.tense!=tense){collision=true;break;}
                    if(found.name.a&&!ec_exact(found.name,d.name)){collision=true;break;}
                    if(!found.name.a)found=d;
                }
            }
            if(collision||!found.name.a)continue;
            for(size_t j=0;j<hn;j++){
                if(history[j].a==found.proof.a)continue;
                if(!r5_assertive(history[j])||r5d_denied(k,history[j],candidate,found.name)||r5d_competing(k,history[j],candidate,found.name)){collision=true;break;}
            }
            if(ref.a){collision=true;break;}
            ref=candidate;chosen=found;
        }
        if(!collision&&ref.a){
            ChatBuf synthetic={0};
            ok=r5_substitute(&synthetic,s,ref,chosen.name,false)&&r5_project(k,b,q,synthetic.s,(NDSpan){chosen.proof.a,s.z},&pick,"exp5-source-definite-description-v1");
            free(synthetic.s);
        }
        r5_window_push(history,&hn,s);
    }
    return er_finish(&pick,out,p,ok);
}
