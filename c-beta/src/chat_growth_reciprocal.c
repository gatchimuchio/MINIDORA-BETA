/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_growth_pairs.h"

/* The explicit reciprocal pronoun over exactly two source participants
 * admits two directed role records. It does not imply a relation between
 * members of larger or coordinated groups. A denied collective relation
 * is not the negation of either individual direction. */
typedef struct {
    GpPair pair;
    char verb[80];
    const char*prep;
    bool past,negative,valid;
    NDSpan proof;
} GrEvent;

static bool gr_preposition(const char*s){
    return ND_IS(s,"to","with","at","from","about","for","against","on","near","beside");
}
static bool gr_singular(NDSpan s){
    NDWord w[EC_LIMIT];size_t n=nd_words(s,w,EC_LIMIT);
    if(!n)return false;
    if(isupper((unsigned char)*w[0].s.a)&&!ec_det(w[0].key))return true;
    return lexical_nominal_number(w[n-1].key)==1;
}
static bool gr_do_tense(const char*s,bool*past){
    if(!ec_do(s))return false;
    *past=!strcmp(s,"did");return true;
}
static bool gr_source_verb(const Knowledge*k,const NDWord*w,bool*past,LexVerb*lex){
    if(!ec_verb(k,w,LX_BASE|LX_PAST,lex))return false;
    if((lex->forms&LX_PAST)&&(lex->forms&LX_BASE))return false; /* unspecified tense */
    *past=(lex->forms&LX_PAST)!=0;return true;
}
static GrEvent gr_frame(const Knowledge*k,NDSpan s,const NDWord*w,size_t n){
    if(n<6||gp_risky(s)||!(ND_IS(w[n-2].key,"each","one")&&
       ((!strcmp(w[n-2].key,"each")&&!strcmp(w[n-1].key,"other"))||
        (!strcmp(w[n-2].key,"one")&&!strcmp(w[n-1].key,"another")))))return(GrEvent){0};
    for(const char*p=s.a;p<s.z;p++)if(strchr(",;:!?()[]\"",*p))return(GrEvent){0};
    size_t z=n-2;const char*prep="";
    if(z&&gr_preposition(w[z-1].key)){prep=w[z-1].key;z--;}
    GrEvent result={0};
    for(size_t v=3;v<z;v++){
        GpPair pair=gp_pair(k,w,0,v);
        if(!pair.valid||!gr_singular(pair.item[0])||!gr_singular(pair.item[1]))continue;
        LexVerb lex={0};bool past=false,negative=false,found=false;
        if(v+1==z)found=gr_source_verb(k,w+v,&past,&lex);
        else if(v+2==z&&!strcmp(w[v].key,"never")){
            negative=true;found=gr_source_verb(k,w+v+1,&past,&lex);
        }else if(v+2==z&&ND_IS(w[v].key,"didn't","doesn't","don't")){
            negative=true;past=!strcmp(w[v].key,"didn't");
            found=ec_verb(k,w+v+1,LX_BASE,&lex);
        }else if(v+3==z&&gr_do_tense(w[v].key,&past)&&!strcmp(w[v+1].key,"not")){
            negative=true;found=ec_verb(k,w+v+2,LX_BASE,&lex);
        }
        if(!found)continue;
        if(!negative&&!gp_positive(s))continue;
        if(result.valid)return (GrEvent){0};
        result=(GrEvent){.pair=pair,.prep=prep,.past=past,.negative=negative,.valid=true,.proof=s};
        snprintf(result.verb,sizeof result.verb,"%s",lex.lemma);
    }
    return result;
}

typedef enum {GR_NONE,GR_AGENT,GR_OBJECT,GR_POLAR} GrMode;
typedef struct {GrMode mode;NDSpan subject,object;bool human,past;char lemma[80],prep[80];} GrAsk;

static bool gr_query_verb(const Knowledge*k,const NDWord*w,GrAsk*a,bool base){
    LexVerb lex={0};
    if(!ec_verb(k,w,base?LX_BASE:(LX_PAST|LX_THIRD),&lex))return false;
    if(!base){
        if((lex.forms&LX_PAST)&&(lex.forms&LX_THIRD))return false;
        a->past=(lex.forms&LX_PAST)!=0;
    }
    snprintf(a->lemma,sizeof a->lemma,"%s",lex.lemma);return true;
}
static GrAsk gr_request(const Knowledge*k,const char*q){
    NDSpan text=nd_question(nd_text(q));
    NDWord w[EC_LIMIT];size_t n=nd_words(text,w,EC_LIMIT);
    if(n<3||nd_reference(q))return(GrAsk){0};
    for(const char*x=text.a;x<text.z;x++)if(strchr(",;:!?()[]\"",*x))return(GrAsk){0};
    GrAsk result={0};size_t lead=0;
    const char*front="";
    if(gr_preposition(w[0].key)&&n>=5&&ND_IS(w[1].key,"who","whom","what")){front=w[0].key;lead=1;}
    bool wh=ND_IS(w[lead].key,"who","whom","what");size_t aux=lead+ (wh?1:0);
    if(wh&&aux<n&&!ec_do(w[aux].key)&&!lead){
        GrAsk a={.mode=GR_AGENT,.human=strcmp(w[0].key,"what")!=0};
        if(!gr_query_verb(k,w+aux,&a,false))return(GrAsk){0};
        size_t x=aux+1;
        if(x<n&&gr_preposition(w[x].key)){snprintf(a.prep,sizeof a.prep,"%.79s",w[x].key);x++;}
        if(!gp_nominal(k,w,x,n))return(GrAsk){0};
        a.object=ec_words_span(w,x,n);return a;
    }
    if(aux>=n||!gr_do_tense(w[aux].key,&result.past))return(GrAsk){0};
    for(size_t v=aux+2;v<n;v++){
        if(!gp_nominal(k,w,aux+1,v))continue;
        GrAsk a={.mode=wh?GR_OBJECT:GR_POLAR,.subject=ec_words_span(w,aux+1,v),.human=wh&&strcmp(w[lead].key,"what")!=0,.past=result.past};
        if(!gr_query_verb(k,w+v,&a,true))continue;
        size_t x=v+1;
        const char*prep=front;
        if(x<n&&gr_preposition(w[x].key)){
            if(*prep)continue;
            prep=w[x].key;x++;
        }
        snprintf(a.prep,sizeof a.prep,"%.79s",prep);
        if(wh){if(x!=n)continue;}
        else{
            if(!gp_nominal(k,w,x,n))continue;
            a.object=ec_words_span(w,x,n);
        }
        if(result.mode!=GR_NONE)return(GrAsk){0};
        result=a;
    }
    return result;
}
static NDSpan gr_answer(const Knowledge*k,const GrAsk*a,const GrEvent*f){
    if(!f->valid||a->past!=f->past||strcmp(a->lemma,f->verb)||strcmp(a->prep,f->prep))return(NDSpan){0};
    for(unsigned j=0;j<2;j++){
        NDSpan actor=f->pair.item[j],object=f->pair.item[j^1u];
        if(a->mode==GR_AGENT&&gp_equal(a->object,object)&&gp_compatible_subject(k,actor,a->human?"who":"what"))return actor;
        if(a->mode==GR_OBJECT&&gp_equal(a->subject,actor)&&gp_compatible_subject(k,object,a->human?"who":"what"))return object;
        if(a->mode==GR_POLAR&&gp_equal(a->subject,actor)&&gp_equal(a->object,object))return object;
    }
    return(NDSpan){0};
}
bool reading_growth_reciprocal(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!k||!b||!q||!out||!p||out->n||(i&&i->hard_limited)||
       strlen(b)>65536||strlen(q)>1024)return true;
    *p=false;GrAsk ask=gr_request(k,q);if(!ask.mode)return true;
    const char*cur=b,*end=b+strlen(b);NDSpan src,value={0},proof={0};bool blocked=false,conflict=false;size_t units=0;
    while(nd_next_sentence(&cur,end,&src)){
        if(++units>ND_UNIT_LIMIT)return true;
        NDWord w[EC_LIMIT];size_t n=nd_words(src,w,EC_LIMIT);
        GrEvent f=gr_frame(k,src,w,n);
        NDSpan v=gr_answer(k,&ask,&f);
        if(!v.a)continue;
        if(f.negative){blocked=true;continue;}
        if(value.a&&ask.mode!=GR_POLAR&&!gp_equal(value,v)){conflict=true;break;}
        if(!value.a){value=v;proof=src;}
    }
    if(blocked||conflict||!value.a)return true;
    char*v=ask.mode==GR_POLAR?chat_dup("一致"):nd_slice(value),*d=nd_slice(proof);
    bool ok=v&&d&&evidence_add(out,v,"明示二項の相互関係と方向別役割",d,"growth-reciprocal-v1");
    if(ok&&out->n)*p=ask.mode==GR_POLAR;
    free(v);free(d);return ok;
}
