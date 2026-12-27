/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* Explicit explanation relations across clause and sentence coordinates.
 * A goal is not an outcome, a method is not a cause, and reported feelings
 * are not invented from their circumstances. The decision remains external. */
#define XC_W 100u
#define XC_S 128u
typedef struct{const char*a,*z;} XcSpan;
typedef struct{XcSpan s;char k[72];bool upper;} XcWord;
typedef struct{XcWord w[XC_W];size_t n;} XcWords;
typedef enum{XC_REASON,XC_PURPOSE,XC_METHOD,XC_FEEL,XC_INTENT,XC_RESULT} XcKind;
typedef struct{XcSpan actor,tail,raw,proof,raw_actor,condition;char verb[80];bool neg,hypothetical;} XcFrame;
typedef struct{XcFrame anchor,cond;XcSpan value,proof;XcKind kind;const char*prefix,*relation;bool cond_valid;} XcEdge;
typedef struct{XcFrame f,cond;XcKind kind;XcSpan condition,result_actor;const char*relation;bool cond_valid;} XcQuery;
typedef struct{XcEdge e[XC_S];size_t n;bool bad;} XcGraph;
static bool xc_valid(XcSpan s){return s.a&&s.z&&s.a<s.z;}
static XcSpan xc_union(XcSpan a,XcSpan b){if(!xc_valid(a))return b;if(!xc_valid(b))return a;return(XcSpan){a.a<b.a?a.a:b.a,a.z>b.z?a.z:b.z};}
static bool xc_eq(const XcWord*w,const char*s){return !strcmp(w->k,s);}
static bool xc_one(const char*s,const char*const*v){for(size_t j=0;v[j];j++)if(!strcmp(s,v[j]))return true;return false;}
#define XC_IS(w,...) xc_one((w)->k,(const char*const[]){__VA_ARGS__,NULL})
#define XC_STR(s,...) xc_one(s,(const char*const[]){__VA_ARGS__,NULL})
static bool xc_char(unsigned char c){return isalnum(c)||c>=128||c=='\''||c=='-';}
static XcWords xc_words(XcSpan s){
    XcWords t={0};if(!xc_valid(s))return t;
    const char*p=s.a;while(p<s.z&&t.n<XC_W){while(p<s.z&&!xc_char((unsigned char)*p))p++;if(p>=s.z)break;
        XcWord*w=t.w+t.n++;w->s.a=p;w->upper=isupper((unsigned char)*p)!=0;size_t n=0;
        while(p<s.z&&xc_char((unsigned char)*p)){if(n+1<sizeof w->k)w->k[n++]=(char)tolower((unsigned char)*p);p++;}
        w->k[n]=0;w->s.z=p;
    }return t;
}
static XcSpan xc_part(const XcWords*t,size_t a,size_t z){return a<z&&z<=t->n?(XcSpan){t->w[a].s.a,t->w[z-1].s.z}:(XcSpan){0};}
static bool xc_det(const XcWord*w){return XC_IS(w,"a","an","the");}
static bool xc_pers(const XcWord*w){return XC_IS(w,"he","she","him","her","his","hers");}
static bool xc_pron(const XcWord*w){return xc_pers(w)||XC_IS(w,"they","them","their","it","its","this","that","we","us","i","me","you");}
static bool xc_aux(const XcWord*w){return XC_IS(w,"is","are","am","was","were","be","been","did","do","does","has","have","had","isn't","aren't","wasn't","weren't","didn't","don't","doesn't","can't","cannot","couldn't","wouldn't");}
static bool xc_be(const XcWord*w){return XC_IS(w,"is","are","am","was","were","be","isn't","aren't","wasn't","weren't");}
static bool xc_negative(const XcWord*w){return XC_IS(w,"not","never","no","cannot")||strstr(w->k,"n't");}
static bool xc_marker(const XcWord*w){return XC_IS(w,"then","later","next","afterwards","afterward","subsequently","finally","now","still","also");}
static bool xc_adv(const XcWord*w){return xc_marker(w)||XC_IS(w,"really","very","rather","quite","extremely","so","too","only","just","already","suddenly","immediately","especially","deeply","completely");}
static bool xc_prep(const XcWord*w){return XC_IS(w,"to","from","of","for","in","on","at","with","by","about","after","before","when","while","because","since","through","via");}
static bool xc_unactual(const XcWord*w){return XC_IS(w,"if","unless","whether","might","may","would","could","perhaps","possibly","probably","allegedly","supposed","seemed","appeared","or");}
static bool xc_attitude(const char*v){return XC_STR(v,"say","tell","claim","report","think","believe","suppose","guess","imagine");}
static bool xc_intent(const char*v){return XC_STR(v,"want","wish","hope","intend","plan","decide","need","aim","try","seek","desire");}
static bool xc_feel(const char*v){return XC_STR(v,"feel","be","become","remain","grow","get","seem");}
static bool xc_verb(const Knowledge*k,const XcWord*w,unsigned forms,char out[80]){
    if(w->upper||xc_prep(w)||xc_adv(w)||xc_pron(w)||xc_det(w)||xc_aux(w))return false;
    LexVerbs x={0};LexVerb v={0};if(!lexical_verbs(k,w->k,&x)||x.limited||!lexical_select(&x,forms,NULL,&v)||!v.known)return false;
    snprintf(out,80,"%s",v.lemma);return true;
}
static bool xc_nominal(const XcWords*t,size_t a,size_t z){
    if(a>=z||z-a>10||xc_det(t->w+z-1))return false;
    for(size_t j=a;j<z;j++)if(xc_aux(t->w+j)||xc_adv(t->w+j)||XC_IS(t->w+j,"and","but","or","because","who","why","how","what","when")||(xc_prep(t->w+j)&&!xc_eq(t->w+j,"of")))return false;
    return true;
}
static bool xc_equal(XcSpan a,XcSpan b){
    XcWords x=xc_words(a),y=xc_words(b);size_t i=0,j=0;
    while(i<x.n&&xc_det(x.w+i))i++;
    while(j<y.n&&xc_det(y.w+j))j++;
    if(i==x.n||x.n-i!=y.n-j)return false;
    while(i<x.n){if(strcmp(x.w[i++].k,y.w[j++].k))return false;}return true;
}
static bool xc_person(const Knowledge*k,XcSpan s){
    XcWords t=xc_words(s);size_t a=0;while(a<t.n&&xc_det(t.w+a))a++;
    if(a>=t.n)return false;
    if(t.w[a].upper&&a==0)return true;
    LexSenses v={0};if(k->lexicon&&lexicon_narrow(k->lexicon,t.w[t.n-1].k,"person",&v)&&v.n)return true;
    v=(LexSenses){0};return k->lexicon&&lexicon_narrow(k->lexicon,t.w[t.n-1].k,"animal",&v)&&v.n;
}
static bool xc_competitor(const Knowledge*k,const XcFrame*f){
    if(!f||!xc_valid(f->tail))return false;
    XcWords t=xc_words(f->tail);
    for(size_t j=0;j<t.n;j++){
        if(t.w[j].upper&&!xc_equal(t.w[j].s,f->actor))return true;
        if(xc_pers(t.w+j))return true;
        if(xc_det(t.w+j)&&j+1<t.n){
            size_t z=j+1;while(z<t.n&&!xc_prep(t.w+z)&&!xc_aux(t.w+z)&&!XC_IS(t.w+z,"and","but","that","because"))z++;
            if(xc_person(k,xc_part(&t,j,z)))return true;
        }
    }return false;
}
static bool xc_bind(const Knowledge*k,XcFrame*f,const XcFrame*prior){
    XcWords t=xc_words(f->actor);if(t.n!=1||!xc_pron(t.w))return true;
    if(!prior||!xc_valid(prior->actor)||!xc_pers(t.w)||!xc_person(k,prior->actor)||xc_competitor(k,prior))return false;
    f->actor=prior->actor;f->proof=xc_union(f->proof,prior->proof);return true;
}
static bool xc_frame(const Knowledge*k,XcSpan clause,const XcFrame*prior,XcFrame*f){
    *f=(XcFrame){0};f->raw=f->proof=clause;XcWords t=xc_words(clause);if(t.n<2||t.n>=XC_W)return false;
    size_t a=0;while(a<t.n&&(xc_marker(t.w+a)||XC_IS(t.w+a,"and","but")))a++;
    if(a+1>=t.n)return false;
    size_t v=SIZE_MAX,subend=SIZE_MAX;
    for(size_t j=a+1;j<t.n&&j-a<12;j++){
        if(xc_be(t.w+j)){v=subend=j;strcpy(f->verb,"be");f->neg=xc_negative(t.w+j);break;}
        if(XC_IS(t.w+j,"did","does","do","didn't","doesn't","don't","couldn't","can't","cannot","wouldn't")){
            subend=j;size_t p=j+1;f->neg=xc_negative(t.w+j);
            if(p<t.n&&xc_negative(t.w+p)){f->neg=true;p++;}
            if(p<t.n&&xc_verb(k,t.w+p,LX_BASE,f->verb)){v=p;break;}return false;
        }
        if(XC_IS(t.w+j,"has","have","had")&&j+1<t.n&&xc_verb(k,t.w+j+1,LX_PART,f->verb)){subend=j;v=j+1;break;}
        if(j>a+1&&xc_det(t.w+j-1))continue;
        if(xc_verb(k,t.w+j,LX_PAST|LX_THIRD,f->verb)){v=subend=j;break;}
    }
    if(v==SIZE_MAX||!xc_nominal(&t,a,subend))return false;
    f->actor=f->raw_actor=xc_part(&t,a,subend);
    if(!xc_bind(k,f,prior))return false;
    size_t z=v+1;while(z<t.n&&(xc_marker(t.w+z)||xc_negative(t.w+z))){if(xc_negative(t.w+z))f->neg=true;z++;}
    f->tail=xc_part(&t,z,t.n);
    for(size_t j=a;j<t.n;j++)if(xc_unactual(t.w+j)&&!xc_eq(t.w+j,"couldn't"))f->hypothetical=true;
    return true;
}
static bool xc_question(const Knowledge*k,const char*q,const ReadIndex*index,XcQuery*out){
    (void)index;*out=(XcQuery){0};XcWords t=xc_words((XcSpan){q,q+strlen(q)});if(t.n<3||t.n>=XC_W)return false;
    size_t a=0;if(xc_eq(t.w,"and"))a++;
    if(a>=t.n)return false;
    if(xc_eq(t.w+a,"why")){out->kind=XC_REASON;a++;}
    else if(xc_eq(t.w+a,"how")){
        if(a+1<t.n&&XC_IS(t.w+a+1,"many","much","long","often","old","far","fast","tall","big","heavy","small"))return false;
        out->kind=XC_METHOD;a++;
    }else if(xc_eq(t.w+a,"what")){
        a++;
        if(a+1<t.n&&XC_IS(t.w+a,"happened","resulted")){
            size_t z=a+1;
            if(xc_eq(t.w+z,"because"))z++;
            else if(z+3<t.n&&xc_eq(t.w+z,"as")&&xc_eq(t.w+z+1,"a")&&xc_eq(t.w+z+2,"result")&&xc_eq(t.w+z+3,"of"))z+=4;
            else return false;
            out->kind=XC_RESULT;return xc_frame(k,xc_part(&t,z,t.n),NULL,&out->f);
        }
        if(a+2<t.n&&xc_be(t.w+a)&&XC_IS(t.w+t.n-1,"goal","aim","intention","wish")){
            size_t z=t.n-2,m=strlen(t.w[z].k);
            if(m>2&&t.w[z].k[m-2]=='\''&&t.w[z].k[m-1]=='s'){
                out->f.actor=(XcSpan){t.w[a+1].s.a,t.w[z].s.z-2};strcpy(out->f.verb,"goal");out->kind=XC_INTENT;return true;
            }
        }
        if(a<t.n&&XC_IS(t.w+a,"caused","made")){
            a++;out->kind=XC_REASON;size_t to=a;
            while(to<t.n&&!xc_eq(t.w+to,"to")&&!xc_eq(t.w+to,"feel"))to++;
            if(to<t.n&&to>a&&xc_nominal(&t,a,to)){
                out->f.actor=xc_part(&t,a,to);
                if(xc_eq(t.w+to,"feel")){strcpy(out->f.verb,"feel");out->f.tail=xc_part(&t,to+1,t.n);return xc_valid(out->f.tail);}
                if(to+1<t.n&&xc_verb(k,t.w+to+1,LX_BASE,out->f.verb)){out->f.tail=xc_part(&t,to+2,t.n);return true;}
            }
            /* "What made X sad?" is an explicit emotion-cause question. */
            if(to==t.n&&t.n>=a+2&&xc_nominal(&t,a,t.n-1)){out->f.actor=xc_part(&t,a,t.n-1);strcpy(out->f.verb,"feel");out->f.tail=xc_part(&t,t.n-1,t.n);return true;}
            return false;
        }
        if(a+2<t.n&&xc_be(t.w+a)&&XC_IS(t.w+a+1,"the")){
            a+=2;
            if(xc_eq(t.w+a,"reason"))out->kind=XC_REASON;
            else if(XC_IS(t.w+a,"purpose","goal","aim"))out->kind=XC_PURPOSE;
            else if(XC_IS(t.w+a,"method","way"))out->kind=XC_METHOD;
            else if(XC_IS(t.w+a,"result","consequence"))out->kind=XC_RESULT;
            else return false;
            a++;if(a<t.n&&XC_IS(t.w+a,"of","for"))a++;
            XcSpan clause=xc_part(&t,a,t.n);
            return xc_frame(k,clause,NULL,&out->f);
        }
        out->kind=XC_INTENT;
    }else return false;
    if(a>=t.n||!xc_aux(t.w+a))return false;
    bool be=xc_be(t.w+a);out->f.neg=xc_negative(t.w+a);
    size_t sa=a+1,v=SIZE_MAX,subz=SIZE_MAX;
    for(size_t j=sa+1;j<t.n;j++){
        if(be&&xc_eq(t.w+j,"feeling")){strcpy(out->f.verb,"feel");v=j;subz=j;break;}
        if(!be&&xc_verb(k,t.w+j,LX_BASE,out->f.verb)){v=j;subz=j;break;}
        if(j-sa>10)break;
    }
    if(be&&v==SIZE_MAX){
        /* For adjectival predicates, retain the complete explicit actor. */
        strcpy(out->f.verb,"be");subz=sa+1;v=sa;
        while(subz<t.n-1&&t.w[subz].upper)subz++;
        v=subz-1;
    }
    if(v==SIZE_MAX||!xc_nominal(&t,sa,subz))return false;
    out->f.actor=xc_part(&t,sa,subz);
    XcWords who=xc_words(out->f.actor);if(who.n==1&&xc_pron(who.w))return false;
    size_t z=v+1;
    if(!strcmp(out->f.verb,"feel")&&(out->kind==XC_METHOD||out->kind==XC_INTENT))out->kind=XC_FEEL;
    if(out->kind==XC_INTENT&&!xc_intent(out->f.verb))return false;
    if(out->kind==XC_METHOD&&!strcmp(out->f.verb,"be"))return false;
    if(out->kind==XC_FEEL||out->kind==XC_INTENT){
        if(out->kind==XC_INTENT&&z+1<t.n&&xc_eq(t.w+z,"to")&&xc_eq(t.w+z+1,"do"))z+=2;
        if(z<t.n&&XC_IS(t.w+z,"when","after","before","about","while")){
            out->condition=xc_part(&t,z+1,t.n);
            out->relation=xc_eq(t.w+z,"when")?"when":xc_eq(t.w+z,"after")?"after":xc_eq(t.w+z,"before")?"before":xc_eq(t.w+z,"while")?"while":"about";
            if(!xc_eq(t.w+z,"about"))out->cond_valid=xc_frame(k,out->condition,&out->f,&out->cond);
        }else if(z<t.n)return false;
        return true;
    }
    while(z<t.n&&xc_negative(t.w+z)){out->f.neg=true;z++;}
    out->f.tail=xc_part(&t,z,t.n);return true;
}
static bool xc_matchword(const Knowledge*k,const XcWord*a,const XcWord*b){
    if(xc_eq(a,b->k))return true;
    if(a->upper||b->upper)return false;
    if(lexical_noun_equal(a->k,b->k))return true;
    char u[80],v[80];return xc_verb(k,a,LX_BASE|LX_THIRD|LX_PAST|LX_ING|LX_PART,u)&&xc_verb(k,b,LX_BASE|LX_THIRD|LX_PAST|LX_ING|LX_PART,v)&&!strcmp(u,v);
}
static bool xc_tails(const Knowledge*k,XcSpan q,XcSpan s){
    if(!xc_valid(q))return true;
    XcWords a=xc_words(q),b=xc_words(s);size_t i=0,j=0;
    while(i<a.n&&j<b.n){
        if(xc_det(a.w+i)||xc_marker(a.w+i)){i++;continue;}
        if(xc_det(b.w+j)||(xc_adv(b.w+j)&&!xc_eq(b.w+j,a.w[i].k))){j++;continue;}
        if(!xc_matchword(k,a.w+i,b.w+j))return false;
        i++;j++;
    }
    while(i<a.n&&(xc_det(a.w+i)||xc_marker(a.w+i)))i++;
    return i==a.n;
}
static bool xc_actionmatch(const Knowledge*k,const XcFrame*q,const XcFrame*s){
    bool verb=!strcmp(q->verb,s->verb)||((!strcmp(q->verb,"feel")||!strcmp(q->verb,"be"))&&xc_feel(s->verb));
    return verb&&q->neg==s->neg&&xc_equal(q->actor,s->actor)&&xc_tails(k,q->tail,s->tail);
}
static bool xc_emotion(const Knowledge*k,XcSpan value){
    XcWords t=xc_words(value);size_t a=0;while(a<t.n&&(xc_adv(t.w+a)||xc_negative(t.w+a)))a++;
    if(a>=t.n)return false;
    if(XC_IS(t.w+a,"happy","sad","angry","upset","afraid","scared","frightened","terrified","worried","anxious"," nervous","nervous","excited","delighted","pleased","glad","joyful","proud","ashamed","embarrassed","surprised","shocked","disappointed","relieved","grateful","lonely","miserable","unhappy","confused","frustrated","annoyed","bored","tired","exhausted","hurt","jealous","hopeful","helpless","sorry","calm","content","uneasy","satisfied","comfortable","uncomfortable","depressed"))return true;
    LexSenses s={0};return k->lexicon&&lexicon_narrow(k->lexicon,t.w[a].k,"emotion",&s)&&s.n;
}
static void xc_add(XcGraph*g,XcKind kind,XcFrame f,XcSpan value,XcSpan proof,const char*prefix,const XcFrame*cond,XcSpan condition,const char*relation){
    if(!xc_valid(value)||!xc_valid(f.actor)||!f.verb[0]||value.z-value.a>1400)return;
    if(g->n>=XC_S){g->bad=true;return;}
    XcEdge*e=g->e+g->n++;*e=(XcEdge){.anchor=f,.value=value,.proof=xc_union(proof,f.proof),.kind=kind,.prefix=prefix,.relation=relation};
    if(cond){e->cond=*cond;e->cond_valid=true;e->proof=xc_union(e->proof,cond->proof);}
    else if(xc_valid(condition))e->cond.raw=condition;
}
static bool xc_sentence(const char**pp,XcSpan*s){
    const char*p=*pp;while(*p&&isspace((unsigned char)*p))p++;if(!*p)return false;
    const char*z=p;while(*z&&*z!='!'&&*z!='?'&&*z!='\n'&&*z!=';'&&(*z!='.'||(z>p&&isdigit((unsigned char)z[-1])&&isdigit((unsigned char)z[1]))))z++;
    *s=(XcSpan){p,z};*pp=*z?z+1:z;return true;
}
static bool xc_quote(XcSpan s){for(const char*p=s.a;p<s.z;p++)if(*p=='"'||((unsigned char)*p==0xe2&&p+2<s.z&&(unsigned char)p[1]==0x80&&((unsigned char)p[2]==0x9c||(unsigned char)p[2]==0x9d)))return true;return false;}
static bool xc_actual(XcFrame*f){return !f->hypothetical&&!xc_attitude(f->verb)&&!xc_intent(f->verb);}
static void xc_affect(const Knowledge*k,XcGraph*g,XcFrame f,const XcFrame*prior){
    if(f.hypothetical||xc_attitude(f.verb))return;
    XcWords t=xc_words(f.tail);if(!t.n)return;
    if(xc_feel(f.verb)){
        size_t a=0;if(xc_eq(t.w,"feeling"))a++;
        size_t z=a;
        while(z<t.n&&!XC_IS(t.w+z,"because","when","after","before","about","while","that","then","afterwards","afterward","later"))z++;
        XcSpan val=xc_part(&t,a,z);if(!xc_emotion(k,val))return;
        XcSpan cond={0};XcFrame cf={0};bool has=false;const char*rel=NULL;
        if(z<t.n&&xc_marker(t.w+z)&&prior&&xc_actual((XcFrame*)prior)){
            rel="after";cf=*prior;has=true;cond=prior->raw;
        }else if(z<t.n){
            rel=xc_eq(t.w+z,"because")?"because":xc_eq(t.w+z,"when")?"when":xc_eq(t.w+z,"after")?"after":xc_eq(t.w+z,"before")?"before":xc_eq(t.w+z,"while")?"while":xc_eq(t.w+z,"that")?"that":"about";
            size_t c=z+1;if(c<t.n&&xc_eq(t.w+z,"because")&&xc_eq(t.w+c,"of"))c++;
            cond=xc_part(&t,c,t.n);
            if(c+1==t.n&&XC_IS(t.w+c,"this","that")&&prior&&xc_actual((XcFrame*)prior)){cf=*prior;has=true;cond=prior->raw;}
            else has=xc_frame(k,cond,&f,&cf);
        }
        if(!has&&!xc_valid(cond)&&prior&&xc_actual((XcFrame*)prior)){
            XcWords raw=xc_words(f.raw);if(raw.n&&xc_marker(raw.w)){rel="after";cf=*prior;has=true;cond=prior->raw;}
        }
        /* Negation remains in the emotion answer; no opposite is invented. */
        xc_add(g,XC_FEEL,f,val,f.proof,f.neg?"not ":NULL,has?&cf:NULL,cond,rel);
    }else if(xc_intent(f.verb)&&!f.neg){
        size_t z=0;while(z<t.n&&!XC_IS(t.w+z,"when","after","before","while"))z++;
        XcSpan val=xc_part(&t,0,z),cond={0};XcFrame cf={0};bool has=false;const char*rel=NULL;
        if(z<t.n){rel=xc_eq(t.w+z,"when")?"when":xc_eq(t.w+z,"after")?"after":xc_eq(t.w+z,"before")?"before":"while";cond=xc_part(&t,z+1,t.n);has=xc_frame(k,cond,&f,&cf);}
        xc_add(g,XC_INTENT,f,val,f.proof,NULL,has?&cf:NULL,cond,rel);
    }
}
static bool xc_tail_ref(const XcWords*t,size_t a,size_t z){
    if(a>=z)return true;
    if(z-a==1&&XC_IS(t->w+a,"this","that","it"))return true;
    if(z-a==2&&XC_IS(t->w+a,"for","of")&&XC_IS(t->w+a+1,"this","that","it"))return true;
    if(z-a==3&&XC_IS(t->w+a,"for","in","of")&&xc_eq(t->w+a+1,"doing")&&xc_eq(t->w+a+2,"so"))return true;
    return false;
}
static bool xc_actor_link(const Knowledge*k,const XcWords*t,size_t a,size_t z,const XcFrame*prior,XcFrame*f){
    *f=(XcFrame){0};f->actor=f->raw_actor=xc_part(t,a,z);f->proof=prior->proof;
    return xc_nominal(t,a,z)&&xc_bind(k,f,prior)&&xc_equal(f->actor,prior->actor);
}
static void xc_causal_prior(const Knowledge*k,XcGraph*g,XcSpan s,const XcWords*t,const XcFrame*prior,XcFrame*now){
    if(!prior||!xc_valid(prior->raw)||prior->hypothetical)return;
    size_t a=SIZE_MAX;
    if(t->n>=2&&XC_IS(t->w,"that's","this's")&&xc_eq(t->w+1,"why"))a=2;
    if(t->n>=3&&XC_IS(t->w,"that","this")&&xc_be(t->w+1)&&xc_eq(t->w+2,"why"))a=3;
    if(t->n>=3&&XC_IS(t->w,"that","this")&&XC_IS(t->w+1,"explains","explained")&&xc_eq(t->w+2,"why"))a=3;
    if(a!=SIZE_MAX&&a<t->n){
        XcFrame effect={0};if(xc_frame(k,xc_part(t,a,t->n),prior,&effect)&&xc_actual(&effect)){
            xc_add(g,XC_REASON,effect,prior->raw,xc_union(prior->proof,s),NULL,prior,(XcSpan){0},"because");
            xc_add(g,XC_RESULT,*prior,effect.raw,xc_union(prior->proof,s),NULL,&effect,(XcSpan){0},"result");
            xc_affect(k,g,effect,prior);*now=effect;
        }
        return;
    }
    if(t->n>=3&&XC_IS(t->w,"this","that")&&XC_IS(t->w+1,"made","caused","prompted","forced","motivated","led")){
        size_t b=2;if(xc_eq(t->w+b,"to"))return;
        size_t m=b;while(m<t->n&&!XC_IS(t->w+m,"to","feel","feeling"))m++;
        XcFrame effect={0};effect.raw=s;effect.proof=xc_union(prior->proof,s);
        size_t end_actor=m;
        if(m==t->n&&m>b+1)end_actor=b+1; /* made her sad / made Mira angry */
        effect.actor=effect.raw_actor=xc_part(t,b,end_actor);
        if(!xc_nominal(t,b,end_actor)||!xc_bind(k,&effect,prior))return;
        XcSpan value={0};
        if(m<t->n&&xc_eq(t->w+m,"to")&&m+1<t->n&&xc_verb(k,t->w+m+1,LX_BASE,effect.verb)){
            effect.tail=xc_part(t,m+2,t->n);
            if(!strcmp(effect.verb,"feel"))value=effect.tail;
        }else if(m<t->n&&XC_IS(t->w+m,"feel","feeling")){
            strcpy(effect.verb,"feel");value=effect.tail=xc_part(t,m+1,t->n);
        }else if(end_actor<t->n&&xc_eq(t->w+1,"made")){
            strcpy(effect.verb,"feel");value=effect.tail=xc_part(t,end_actor,t->n);
            if(!xc_emotion(k,value))return;
        }else return;
        for(size_t j=end_actor;j<t->n;j++)if(xc_unactual(t->w+j))effect.hypothetical=true;
        if(!xc_actual(&effect))return;
        xc_add(g,XC_REASON,effect,prior->raw,effect.proof,NULL,prior,(XcSpan){0},"because");
        if(xc_valid(value)&&xc_emotion(k,value))xc_add(g,XC_FEEL,effect,value,effect.proof,NULL,prior,prior->raw,"because");
        xc_add(g,XC_RESULT,*prior,effect.raw,effect.proof,NULL,&effect,effect.raw,"result");
        *now=effect;return;
    }
    /* A subsequent explicit reason/purpose/method noun can identify the
       previous action, only when its referent does not specify another act. */
    if(!xc_actual((XcFrame*)prior))return;
    size_t role=0,owner=0;bool possessive=false;
    if(xc_eq(t->w,"the"))role=1;
    else if(XC_IS(t->w,"his","her","their","its")){role=1;possessive=true;}
    else {
        while(role<t->n&&role<8){
            size_t n=strlen(t->w[role].k);
            if(n>2&&t->w[role].k[n-2]=='\''&&t->w[role].k[n-1]=='s'){owner=role;role++;possessive=true;break;}
            role++;
        }
    }
    if(role>=t->n)return;
    XcKind kind;
    if(xc_eq(t->w+role,"reason"))kind=XC_REASON;
    else if(XC_IS(t->w+role,"purpose","aim","goal"))kind=XC_PURPOSE;
    else if(XC_IS(t->w+role,"method","way"))kind=XC_METHOD;
    else return;
    if(possessive){
        if(role==1&&xc_pron(t->w)){
            XcFrame f={0};if(!xc_actor_link(k,t,0,1,prior,&f))return;
        }else{
            XcSpan own={t->w[0].s.a,t->w[owner].s.z-2};if(!xc_equal(own,prior->actor))return;
        }
    }
    size_t verb=role+1;while(verb<t->n&&!xc_be(t->w+verb))verb++;
    if(verb+1>=t->n||xc_negative(t->w+verb)||!xc_tail_ref(t,role+1,verb))return;
    if(kind==XC_PURPOSE&&XC_IS(t->w+role,"goal","aim")&&verb==role+1)return; /* an unrelated goal is not the purpose of an act */
    size_t start=verb+1;if(xc_eq(t->w+start,"that"))start++;
    XcSpan answer=xc_part(t,start,t->n);
    xc_add(g,kind,*prior,answer,xc_union(prior->proof,s),NULL,NULL,(XcSpan){0},NULL);
}
static void xc_method_prior(const Knowledge*k,XcGraph*g,XcSpan s,const XcWords*t,const XcFrame*prior){
    if(!prior||!xc_actual((XcFrame*)prior)||prior->neg)return;
    size_t a=0;while(a<t->n&&xc_marker(t->w+a))a++;
    for(size_t j=a+1;j<t->n&&j-a<12;j++){
        XcFrame actor={0};if(!xc_actor_link(k,t,a,j,prior,&actor))continue;
        if(XC_IS(t->w+j,"did","does","accomplished","achieved","managed","completed")&&j+3<t->n&&XC_IS(t->w+j+1,"so","it","this","that")&&XC_IS(t->w+j+2,"by","with","using")){
            xc_add(g,XC_METHOD,*prior,xc_part(t,j+2,t->n),xc_union(prior->proof,s),NULL,NULL,(XcSpan){0},NULL);return;
        }
        if(XC_IS(t->w+j,"used","uses","employed","employs")){
            for(size_t z=j+2;z+1<t->n;z++){
                bool doso=z+2<t->n&&xc_eq(t->w+z,"to")&&xc_eq(t->w+z+1,"do")&&XC_IS(t->w+z+2,"so","this","that","it");
                bool forthis=xc_eq(t->w+z,"for")&&XC_IS(t->w+z+1,"this","that")&&z+2==t->n;
                if(doso||forthis){xc_add(g,XC_METHOD,*prior,xc_part(t,j+1,z),xc_union(prior->proof,s),"using ",NULL,(XcSpan){0},NULL);return;}
            }
        }
    }
}
static bool xc_gap(const XcWord*a,const XcWord*b){for(const char*p=a->s.z;p<b->s.a;p++)if(*p==','||*p==';'||*p==':')return true;return false;}
static void xc_local(const Knowledge*k,XcGraph*g,XcSpan s,const XcWords*t,const XcFrame*prior,XcFrame*now){
    for(size_t j=0;j<t->n;j++){
        XcKind kind;size_t b=j+1;bool cause=false,front=false;
        if(xc_eq(t->w+j,"because")||XC_IS(t->w+j,"since")){
            if(j&&xc_negative(t->w+j-1))return;
            kind=XC_REASON;cause=true;front=j==0;
            if(b<t->n&&xc_eq(t->w+b,"of"))b++;
        }else if(j+2<t->n&&xc_eq(t->w+j,"in")&&xc_eq(t->w+j+1,"order")&&xc_eq(t->w+j+2,"to")){kind=XC_PURPOSE;b=j+2;}
        else if(j&&j+1<t->n&&xc_eq(t->w+j,"so")&&xc_eq(t->w+j+1,"that")){kind=XC_PURPOSE;b=j+1;}
        else if(j&&xc_eq(t->w+j,"by")&&j+1<t->n&&lexical_verb_known(k,t->w[j+1].k,LX_ING)){kind=XC_METHOD;b=j;}
        else continue;
        if(b>=t->n)continue;
        XcFrame effect={0};XcSpan answer={0};
        if(front){
            size_t mid=b+1;while(mid<t->n&&!xc_gap(t->w+mid-1,t->w+mid))mid++;
            if(mid>=t->n)continue;
            answer=xc_part(t,b,mid);
            if(!xc_frame(k,xc_part(t,mid,t->n),prior,&effect))continue;
        }else{
            if(!xc_frame(k,xc_part(t,0,j),prior,&effect))continue;
            answer=xc_part(t,b,t->n);
        }
        if(!xc_actual(&effect))continue;
        if(cause){
            XcFrame reason={0};bool framed=xc_frame(k,answer,&effect,&reason);
            if(xc_eq(t->w+j,"since")&&!framed)continue; /* date/since not causality */
            if(framed&&reason.hypothetical)continue;
            if(!framed){XcWords x=xc_words(answer);bool risk=false;for(size_t z=0;z<x.n;z++)if(xc_unactual(x.w+z)||xc_eq(x.w+z,"because"))risk=true;if(risk)continue;}
            xc_add(g,kind,effect,answer,xc_union(s,effect.proof),NULL,framed?&reason:NULL,answer,"because");
            if(framed){xc_add(g,XC_RESULT,reason,effect.raw,xc_union(s,effect.proof),NULL,&effect,effect.raw,"result");}
            if(xc_feel(effect.verb)&&xc_emotion(k,effect.tail))
                xc_add(g,XC_FEEL,effect,effect.tail,xc_union(s,effect.proof),effect.neg?"not ":NULL,framed?&reason:NULL,answer,"because");
        }else xc_add(g,kind,effect,answer,xc_union(s,effect.proof),NULL,NULL,(XcSpan){0},NULL);
        *now=effect;
    }
}
/* Explicit so/intensity ... that expresses result, not the purpose
 * conjunction "so that". */
static void xc_intensity(const Knowledge*k,XcGraph*g,XcSpan s,const XcWords*t,const XcFrame*prior,XcFrame*now){
    for(size_t j=2;j+2<t->n;j++)if(xc_eq(t->w+j,"that")){
        size_t so=j;while(so>1&&!xc_eq(t->w+so-1,"so"))so--;
        if(so<=1||!xc_eq(t->w+so-1,"so")||so==j)continue;
        XcFrame a={0},b={0};
        if(!xc_frame(k,xc_part(t,0,j),prior,&a)||!xc_actual(&a)||!xc_frame(k,xc_part(t,j+1,t->n),&a,&b)||!xc_actual(&b))continue;
        xc_add(g,XC_REASON,b,a.raw,xc_union(s,b.proof),NULL,&a,a.raw,"because");
        xc_add(g,XC_RESULT,a,b.raw,xc_union(s,b.proof),NULL,&b,b.raw,"result");*now=b;
    }
}
static void xc_named_goal(const Knowledge*k,XcGraph*g,XcSpan s,const XcWords*t,const XcFrame*prior){
    size_t role=0;XcFrame f={0};f.proof=f.raw=s;strcpy(f.verb,"goal");
    if(t->n>=3&&XC_IS(t->w,"his","her")){
        role=1;f.actor=f.raw_actor=t->w[0].s;if(!xc_bind(k,&f,prior))return;
    }else{
        for(size_t j=0;j+2<t->n&&j<10;j++){
            size_t n=strlen(t->w[j].k);
            if(n>2&&t->w[j].k[n-2]=='\''&&t->w[j].k[n-1]=='s'){role=j+1;f.actor=f.raw_actor=(XcSpan){t->w[0].s.a,t->w[j].s.z-2};break;}
        }
    }
    if(!role||role+2>=t->n||!XC_IS(t->w+role,"goal","aim","intention","wish")||!xc_be(t->w+role+1)||xc_negative(t->w+role+1))return;
    XcSpan val=xc_part(t,role+2,t->n);
    xc_add(g,XC_INTENT,f,val,f.proof,NULL,NULL,(XcSpan){0},NULL);
}
static void xc_build(const Knowledge*k,const char*body,XcGraph*g){
    XcFrame previous={0};const char*p=body;XcSpan s;
    while(xc_sentence(&p,&s)&&!g->bad){
        if(!xc_valid(s)||s.z-s.a>2000||xc_quote(s)){previous=(XcFrame){0};continue;}
        XcWords t=xc_words(s);if(t.n<2||t.n>=XC_W){previous=(XcFrame){0};continue;}
        const XcFrame*prior=xc_valid(previous.raw)?&previous:NULL;
        XcFrame whole={0},now={0};
        if(xc_frame(k,s,prior,&whole)){now=whole;xc_affect(k,g,whole,prior);}
        xc_causal_prior(k,g,s,&t,prior,&now);
        xc_named_goal(k,g,s,&t,prior);
        xc_method_prior(k,g,s,&t,prior);
        xc_local(k,g,s,&t,prior,&now);
        xc_intensity(k,g,s,&t,prior,&now);
        previous=now;
    }
}
static char*xc_render(const XcEdge*e){
    ChatBuf b={0};bool ok=true;
    if(e->prefix)ok=cb_add(&b,e->prefix);
    XcSpan v=e->value;
    if(e->cond_valid&&v.a==e->cond.raw.a&&v.z==e->cond.raw.z&&xc_valid(e->cond.raw_actor)&&!xc_equal(e->cond.raw_actor,e->cond.actor)){
        if(ok&&v.a<e->cond.raw_actor.a)ok=cb_addn(&b,v.a,(size_t)(e->cond.raw_actor.a-v.a));
        if(ok)ok=cb_addn(&b,e->cond.actor.a,(size_t)(e->cond.actor.z-e->cond.actor.a));
        if(ok&&e->cond.raw_actor.z<v.z)ok=cb_addn(&b,e->cond.raw_actor.z,(size_t)(v.z-e->cond.raw_actor.z));
    }else if(ok)ok=cb_addn(&b,v.a,(size_t)(v.z-v.a));
    if(!ok){free(b.s);return NULL;}return b.s;
}
static bool xc_relation(const XcQuery*q,const XcEdge*e,const Knowledge*k){
    if(!xc_valid(q->condition))return true;
    if(!e->relation)return false;
    if(strcmp(q->relation,e->relation)&&!(XC_STR(q->relation,"when","after")&&!strcmp(e->relation,"because")))return false;
    if(q->cond_valid&&e->cond_valid)return xc_actionmatch(k,&q->cond,&e->cond);
    if(q->cond_valid!=e->cond_valid)return false;
    return xc_equal(q->condition,e->cond.raw);
}
bool reading_explanation_composition(const Knowledge*k,const char*body,const ReadIndex*index,const char*q,Evidence*out,bool*polar){
    if(!k||!body||!q||!out||!polar||out->n||strlen(body)>CHAT_DOCUMENT_MAX)return true;
    *polar=false;XcQuery query={0};if(!xc_question(k,q,index,&query))return true;
    XcGraph*g=calloc(1,sizeof*g);if(!g)return false;xc_build(k,body,g);if(g->bad){free(g);return true;}
    char*ans=NULL;XcSpan proof={0};bool found=false,conflict=false;
    for(size_t i=0;i<g->n;i++){
        XcEdge*e=g->e+i;
        bool kind=e->kind==query.kind||(query.kind==XC_REASON&&e->kind==XC_PURPOSE);
        if(!kind)continue;
        bool match=false;
        if(query.kind==XC_FEEL)match=xc_equal(query.f.actor,e->anchor.actor)&&(!query.f.neg||e->anchor.neg);
        else match=xc_actionmatch(k,&query.f,&e->anchor);
        if(!match||!xc_relation(&query,e,k))continue;
        char*v=xc_render(e);if(!v){free(ans);free(g);return false;}
        if(found&&!chat_equal(ans,v)){conflict=true;free(v);continue;}
        if(!found){ans=v;found=true;}else free(v);
        proof=xc_union(proof,e->proof);
    }
    bool ok=true;
    if(found&&!conflict&&xc_valid(proof)&&proof.z-proof.a<20000){
        char*p=chat_slice(proof.a,(size_t)(proof.z-proof.a));if(!p)ok=false;
        else {ok=evidence_add(out,ans,"提示資料（説明関係・感情・行動統合）",p,"reading-explanation-composition-v1");free(p);}
    }
    free(ans);free(g);return ok;
}
