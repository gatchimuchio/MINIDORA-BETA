/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_next_infer_private.h"
#include "chat_hds_meaning.h"

/* Typed source-local explanation edges. An asserted cause, prevention,
 * and an intended goal are different relations. Chained edges are only
 * traversed for questions explicitly asking for an ultimate/indirect
 * cause or result; intermediate evidence remains attached. */
#define CL_N 96u
typedef enum{CL_EVENT,CL_NOMINAL,CL_GOAL} ClKind;
typedef enum{CL_CAUSE,CL_PURPOSE,CL_ENABLE} ClRelation;
typedef enum{CL_WHY,CL_RESULT,CL_DO_GOAL,CL_ENABLE_Q} ClMode;
typedef struct{ClKind kind;NiSpan actor,tail,surface;char verb[80];bool neg;int tense;} ClFrame;
typedef struct{ClFrame cause,effect;ClRelation kind;NiSpan proof;int link_tense;bool prevention;} ClEdge;
typedef struct{ClEdge e[CL_N];size_t n;bool limited;} ClGraph;
typedef struct{ClFrame key;ClMode mode;NiSpan actor;bool ultimate,purpose_only,actual_only,prevent_only;int link_tense;} ClQuery;
typedef struct{NiSpan value,proof;bool found,conflict;} ClPick;

static bool cl_neg(const NiWord*w){
    return NI_IS(w,"not","never","didn't","doesn't","don't","couldn't","can't","wasn't","weren't","isn't","aren't");
}
static bool cl_risk(const NiWord*w){
    return !cl_neg(w)&&ni_prohibited(w);
}
static bool cl_clean(const NiText*t,size_t a,size_t z,bool goal){
    if(a>=z||t->bad)return false;
    for(size_t j=a;j<z;j++){
        const NiWord*w=t->w+j;
        if(goal&&NI_IS(w,"could","would","can","will","might"))continue;
        if(cl_risk(w)||NI_IS(w,"if","unless","whether","suppose","imagined","claimed","said","reported","according","hypothetically","perhaps","possibly","probably"))return false;
    }
    return true;
}
static bool cl_actor(NiSpan s,bool pron){
    NiText t=ni_tokens(s);
    if(t.bad||!t.n||t.n>8)return false;
    if(pron&&t.n==1&&ni_pron(t.w))return true;
    if(!ni_nominal(s))return false;
    for(size_t j=0;j<t.n;j++)if(NI_IS(t.w+j,"then","therefore","thus","because","so","otherwise","purpose","reason","result","ultimately"))return false;
    return true;
}
static bool cl_tail(NiSpan s){
    if(ni_empty(s))return true;
    NiText t=ni_tokens(s);if(t.bad||t.n>24)return false;
    for(size_t j=0;j<t.n;j++)if(NI_IS(t.w+j,"because","therefore","thus","hence","consequently","so","since","although","whereas","while","but","if","unless","otherwise","whether","then")||cl_risk(t.w+j))return false;
    return true;
}
static int cl_tense(const Knowledge*k,const NiWord*w,char verb[80]){
    if(NI_IS(w,"has","have","had")){strcpy(verb,"have");return ni_eq(w,"had")?1:2;}
    char a[80],b[80];bool past=ni_verb(k,w,LX_PAST,a),present=ni_verb(k,w,LX_THIRD|LX_BASE,b);
    if(!past&&!present)return 0;
    if(past&&present){if(strcmp(a,b))return 0;strcpy(verb,a);return 3;}
    strcpy(verb,past?a:b);return past?1:2;
}
static int cl_aux(const NiWord*w){
    if(NI_IS(w,"did","didn't","was","were","wasn't","weren't","could","couldn't"))return 1;
    if(NI_IS(w,"does","doesn't","do","don't","is","are","am","isn't","aren't","can","can't"))return 2;
    return 0;
}
static bool cl_be(const NiWord*w){return ni_be(w)||NI_IS(w,"wasn't","weren't","isn't","aren't","be");}
static bool cl_frame_mode(const Knowledge*k,NiSpan s,ClFrame*out,bool goal){
    NiText t=ni_tokens(s);const NiWord*w=t.w;
    if(t.n<2||!cl_clean(&t,0,t.n,goal))return false;
    for(size_t v=1;v<t.n;v++){
        NiSpan a=ni_range(&t,0,v);if(!cl_actor(a,true))continue;
        ClFrame f={0};f.actor=a;f.surface=s;f.kind=CL_EVENT;
        size_t end=v+1;
        if(cl_be(w+v)){
            f.tense=cl_aux(w+v);f.neg=cl_neg(w+v);
            if(end<t.n&&cl_neg(w+end)){f.neg=true;end++;}
            if(end>=t.n)return false;
            strcpy(f.verb,"be");
        }else if(cl_aux(w+v)){
            f.tense=cl_aux(w+v);f.neg=cl_neg(w+v);
            if(end<t.n&&cl_neg(w+end)){f.neg=true;end++;}
            if(end>=t.n||!ni_verb(k,w+end,LX_BASE,f.verb))continue;
            end++;
        }else{
            f.tense=cl_tense(k,w+v,f.verb);
            if(!f.tense)continue;
        }
        /* Explicit failure is an asserted negative result rather than
         * evidence that its infinitive actually occurred. */
        if(!strcmp(f.verb,"fail")&&end+1<t.n&&ni_eq(w+end,"to")){
            if(f.neg||!ni_verb(k,w+end+1,LX_BASE,f.verb))continue;
            f.neg=true;end+=2;
        }
        f.tail=ni_range(&t,end,t.n);
        if(!cl_tail(f.tail))continue;
        *out=f;return true;
    }
    return false;
}
static bool cl_frame(const Knowledge*k,NiSpan s,ClFrame*out){return cl_frame_mode(k,s,out,false);}
static bool cl_nominal(NiSpan s,ClFrame*out){
    NiText t=ni_tokens(s);if(!t.n||t.bad||t.n>18||!cl_clean(&t,0,t.n,false)||!cl_tail(s))return false;
    for(size_t j=0;j<t.n;j++)if(cl_aux(t.w+j)||NI_IS(t.w+j,"then","and","when","why","where","who","what","how","to","because","so"))return false;
    *out=(ClFrame){CL_NOMINAL,{0},s,s,"",false,0};return true;
}
static bool cl_gerund(const Knowledge*k,NiSpan s,ClFrame*out){
    NiText t=ni_tokens(s);
    if(t.n<2||!cl_clean(&t,0,t.n,false))return false;
    for(size_t j=1;j<t.n;j++){
        ClFrame f={0};f.actor=ni_range(&t,0,j);f.tail=ni_range(&t,j+1,t.n);
        if(!cl_actor(f.actor,false)||!cl_tail(f.tail)||!ni_verb(k,t.w+j,LX_ING,f.verb))continue;
        f.kind=CL_EVENT;f.surface=s;*out=f;return true;
    }
    return false;
}
static bool cl_any(const Knowledge*k,NiSpan s,ClFrame*out){
    return cl_frame(k,s,out)||cl_gerund(k,s,out)||cl_nominal(s,out);
}
static bool cl_nonfinite(const Knowledge*k,NiSpan s,NiSpan actor,ClFrame*out){
    NiText t=ni_tokens(s);if(!t.n||t.bad||!cl_clean(&t,0,t.n,true))return false;
    size_t a=0;
    if(t.n>=3&&ni_eq(t.w,"in")&&ni_eq(t.w+1,"order")&&ni_eq(t.w+2,"to"))a=3;
    else if(ni_eq(t.w,"to"))a=1;
    else if(t.n>=2&&NI_IS(t.w,"hoping","wishing","intending","aiming","planning")&&ni_eq(t.w+1,"to"))a=2;
    else if(t.n>=2&&ni_eq(t.w,"so")&&ni_eq(t.w+1,"that")){
        /* Modal inside an explicitly expressed purpose is not an
         * observed event. Keep its own subject coordinate. */
        if(!cl_frame_mode(k,ni_range(&t,2,t.n),out,true))return false;
        out->kind=CL_GOAL;out->surface=s;out->tense=0;return true;
    }
    if(a>=t.n)return false;
    bool neg=ni_eq(t.w+a,"not");if(neg)a++;
    if(a>=t.n)return false;
    ClFrame f={0};f.kind=CL_GOAL;f.actor=actor;f.surface=s;f.neg=neg;
    if(!ni_verb(k,t.w+a,LX_BASE|LX_ING,f.verb))return false;
    f.tail=ni_range(&t,a+1,t.n);if(!cl_tail(f.tail))return false;
    *out=f;return true;
}
static bool cl_same_span(NiSpan a,NiSpan b){return ni_empty(a)?ni_empty(b):ni_same(a,b);}
static bool cl_same(const ClFrame*a,const ClFrame*b,bool loose_tail){
    if(a->kind!=b->kind)return false;
    if(a->kind==CL_NOMINAL)return ni_noun_same(a->tail,b->tail);
    if(a->neg!=b->neg||strcmp(a->verb,b->verb)||!cl_same_span(a->actor,b->actor))return false;
    if(a->tense&&b->tense&&a->tense!=3&&b->tense!=3&&a->tense!=b->tense)return false;
    return loose_tail&&ni_empty(a->tail)?true:cl_same_span(a->tail,b->tail);
}
static bool cl_pronoun_frame(const ClFrame*f){
    NiText t=ni_tokens(f->actor);
    return t.n==1&&ni_pron(t.w);
}
static bool cl_join(const ClFrame*a,const ClFrame*b){
    return !cl_pronoun_frame(a)&&!cl_pronoun_frame(b)&&cl_same(a,b,false);
}
static void cl_add(ClGraph*g,ClFrame source,ClFrame target,ClRelation kind,NiSpan proof){
    if(g->n==CL_N){g->limited=true;return;}
    if(ni_empty(source.surface)||ni_empty(target.surface)||ni_empty(proof))return;
    g->e[g->n++]=(ClEdge){.cause=source,.effect=target,.kind=kind,.proof=proof};
}
static size_t cl_marker(const NiText*t,size_t j,bool*reverse){
    *reverse=false;
    if(ni_eq(t->w+j,"because")){
        *reverse=true;
        return j+1<t->n&&ni_eq(t->w+j+1,"of")?2:1;
    }
    if(j+1<t->n&&NI_IS(t->w+j,"due","owing")&&ni_eq(t->w+j+1,"to")){*reverse=true;return 2;}
    if(NI_IS(t->w+j,"therefore","thus","hence","consequently"))return 1;
    if(ni_eq(t->w+j,"so")&&j+1<t->n&&!ni_eq(t->w+j+1,"that")&&(j==0||ni_gap(t->w+j-1,t->w+j,',')))return 1;
    if(j+2<t->n&&ni_eq(t->w+j,"as")&&ni_eq(t->w+j+1,"a")&&ni_eq(t->w+j+2,"result")){
        if(j+3<t->n&&ni_eq(t->w+j+3,"of")){*reverse=true;return 4;}
        return 3;
    }
    return 0;
}
static size_t cl_purpose_marker(const NiText*t,size_t j){
    if(j+2<t->n&&ni_eq(t->w+j,"in")&&ni_eq(t->w+j+1,"order")&&ni_eq(t->w+j+2,"to"))return 3;
    if(j+1<t->n&&ni_eq(t->w+j,"so")&&ni_eq(t->w+j+1,"that"))return 2;
    if(j+1<t->n&&NI_IS(t->w+j,"hoping","wishing","intending","aiming","planning")&&ni_eq(t->w+j+1,"to"))return 2;
    return j==0&&ni_eq(t->w+j,"to")?1:0;
}
static size_t cl_comma(const NiText*t,size_t a){
    for(size_t j=a+1;j<t->n;j++)if(ni_gap(t->w+j-1,t->w+j,','))return j;
    return t->n;
}
static size_t cl_boundary(const NiText*t,size_t a){
    for(size_t j=a+1;j<t->n;j++){
        bool rev;
        if(cl_marker(t,j,&rev)||cl_purpose_marker(t,j))return j;
        if((NI_IS(t->w+j,"and","but")&&ni_gap(t->w+j-1,t->w+j,','))||
            (ni_eq(t->w+j,"and")&&j+1<t->n&&ni_eq(t->w+j+1,"then")))return j;
    }
    return t->n;
}
static void cl_chain(const Knowledge*k,const NiText*t,NiSpan sentence,ClGraph*g,NiSpan prior){
    if(!t->n)return;
    bool rev=false;size_t lead=cl_marker(t,0,&rev);
    if(lead){
        if(rev){
            size_t z=cl_comma(t,lead);
            if(z<t->n){
                ClFrame cause,effect;
                size_t end=cl_boundary(t,z);
                if(cl_any(k,ni_range(t,lead,z),&cause)&&cl_frame(k,ni_range(t,z,end),&effect))cl_add(g,cause,effect,CL_CAUSE,sentence);
            }
            return;
        }
        if(!ni_empty(prior)){
            ClFrame a,b;size_t end=cl_boundary(t,lead);
            if(cl_frame(k,prior,&a)&&cl_frame(k,ni_range(t,lead,end),&b))cl_add(g,a,b,CL_CAUSE,ni_union(prior,sentence));
        }
        /* The first relation's tail remains eligible as the left member
         * of further explicitly marked clauses. */
    }
    size_t begin=lead&&!rev?lead:0;
    for(size_t j=begin+1;j<t->n;j++){
        bool reverse=false;size_t marker=cl_marker(t,j,&reverse);
        if(!marker)continue;
        size_t next=j+marker,z=cl_boundary(t,next);
        ClFrame a,b;
        if(cl_any(k,ni_range(t,begin,j),&a)&&cl_any(k,ni_range(t,next,z),&b)){
            if(a.kind==CL_EVENT||b.kind==CL_EVENT)cl_add(g,reverse?b:a,reverse?a:b,CL_CAUSE,sentence);
        }
        begin=next;j=next-1;
    }
}
static void cl_purpose(const Knowledge*k,const NiText*t,NiSpan sentence,ClGraph*g){
    size_t p=cl_purpose_marker(t,0);
    if(p){
        size_t z=cl_comma(t,p);
        if(z<t->n){
            ClFrame act,goal;
            size_t end=cl_boundary(t,z);
            if(cl_frame(k,ni_range(t,z,end),&act)&&!act.neg&&cl_nonfinite(k,ni_range(t,0,z),act.actor,&goal))
                cl_add(g,goal,act,CL_PURPOSE,sentence);
        }
        return;
    }
    for(size_t j=2;j+1<t->n;j++){
        if(!cl_purpose_marker(t,j))continue;
        /* Locate the last complete causal clause before the goal, rather
         * than absorbing previous because/therefore clauses. */
        size_t a=0;
        for(size_t l=0;l<j;l++){
            bool reverse;size_t n=cl_marker(t,l,&reverse);
            if(n&&l+n<j)a=l+n;
        }
        ClFrame act,goal;size_t z=cl_boundary(t,j+1);
        if(cl_frame(k,ni_range(t,a,j),&act)&&!act.neg&&cl_nonfinite(k,ni_range(t,j,z),act.actor,&goal))
            cl_add(g,goal,act,CL_PURPOSE,sentence);
    }
}
static bool cl_causative(const NiWord*w,ClRelation*kind,bool*prevent,const char**connector){
    *kind=CL_CAUSE;*prevent=false;*connector=NULL;
    if(NI_IS(w,"caused","causes","cause","forced","forces","force","prompted","prompts","prompt","compelled","compels","compel","motivated","motivates","motivate")){*connector="to";return true;}
    if(NI_IS(w,"made","makes","make"))return true;
    if(NI_IS(w,"prevented","prevents","prevent","stopped","stops","stop","kept","keeps","keep")){*connector="from";*prevent=true;return true;}
    if(NI_IS(w,"allowed","allows","allow","enabled","enables","enable","permitted","permits","permit")){*connector="to";*kind=CL_ENABLE;return true;}
    return false;
}
static void cl_causative_edges(const Knowledge*k,const NiText*t,NiSpan sentence,ClGraph*g){
    for(size_t j=1;j+2<t->n;j++){
        ClRelation kind;bool prevent;const char*connector;
        if(cl_causative(t->w+j,&kind,&prevent,&connector)){
            ClFrame a,b={0};NiSpan source=ni_range(t,0,j);
            if(!cl_nominal(source,&a))continue;
            for(size_t z=j+2;z<t->n;z++){
                size_t v=z;
                if(connector){if(!ni_eq(t->w+z,connector)||z+1>=t->n)continue;v++;}
                NiSpan entity=ni_range(t,j+1,z);if(!cl_actor(entity,true))continue;
                if(!ni_verb(k,t->w+v,prevent?LX_ING:LX_BASE,b.verb))continue;
                size_t end=cl_boundary(t,v);NiSpan tail=ni_range(t,v+1,end);if(!cl_tail(tail))continue;
                b.kind=CL_EVENT;b.actor=entity;b.tail=tail;b.surface=ni_range(t,j+1,end);b.neg=prevent;b.tense=0;
                size_t old=g->n;cl_add(g,a,b,kind,sentence);
                if(g->n>old){char lemma[80];g->e[old].link_tense=cl_tense(k,t->w+j,lemma);g->e[old].prevention=prevent;}
                break;
            }
        }
        size_t skip=0;
        if(NI_IS(t->w+j,"led","leads","lead")&&ni_eq(t->w+j+1,"to"))skip=2;
        if(NI_IS(t->w+j,"resulted","results","result")&&ni_eq(t->w+j+1,"in"))skip=2;
        if(NI_IS(t->w+j,"triggered","triggers","trigger","caused","causes","cause","produced","produces","produce"))skip=1;
        if(skip){
            ClFrame a,b;
            if(cl_nominal(ni_range(t,0,j),&a)&&cl_nominal(ni_range(t,j+skip,t->n),&b)){
                size_t old=g->n;cl_add(g,a,b,CL_CAUSE,sentence);
                if(g->n>old){char lemma[80];g->e[old].link_tense=cl_tense(k,t->w+j,lemma);}
            }
        }
    }
}
static bool cl_query_event(const Knowledge*k,const NiText*t,size_t a,size_t z,ClFrame*out){
    if(a>=z)return false;
    const NiWord*w=t->w;
    int tense=cl_aux(w+a);
    if(!tense)return cl_any(k,ni_range(t,a,z),out);
    for(size_t j=a+2;j<z;j++){
        ClFrame f={0};size_t v=j;bool neg=cl_neg(w+a);
        if(ni_eq(w+v,"not")){neg=true;v++;}
        f.actor=ni_range(t,a+1,j);if(v>=z||!cl_actor(f.actor,false))continue;
        f.kind=CL_EVENT;f.tense=tense;f.neg=neg;f.surface=ni_range(t,a,z);
        if(cl_be(w+a)){strcpy(f.verb,"be");}
        else{
            if(!ni_verb(k,w+v,LX_BASE,f.verb))continue;
            v++;
            if(!strcmp(f.verb,"fail")&&v+1<z&&ni_eq(w+v,"to")){
                if(neg||!ni_verb(k,w+v+1,LX_BASE,f.verb))continue;
                f.neg=true;v+=2;
            }
        }
        f.tail=ni_range(t,v,z);
        if(!cl_tail(f.tail))continue;
        *out=f;return true;
    }
    return false;
}
static bool cl_query(const Knowledge*k,const char*q,ClQuery*out){
    NiText t=ni_tokens(ni_str(q));const NiWord*w=t.w;
    if(t.bad||t.n<3)return false;
    ClQuery r={0};
    if(ni_eq(w,"why")){
        size_t a=1;
        if(NI_IS(w+a,"ultimately","originally")){r.ultimate=true;a++;}
        if(!cl_query_event(k,&t,a,t.n,&r.key))return false;
        r.mode=CL_WHY;*out=r;return true;
    }
    if(!ni_eq(w,"what"))return false;
    size_t a=1;
    if(NI_IS(w+a,"ultimately","originally")){r.ultimate=true;a++;}
    if(a+1>=t.n)return false;
    if(NI_IS(w+a,"caused","made","forced","prevented","enabled","allowed")){
        bool prevent=ni_eq(w+a,"prevented");
        r.prevent_only=prevent;r.actual_only=!prevent&&!NI_IS(w+a,"enabled","allowed");
        {char lemma[80];r.link_tense=cl_tense(k,w+a,lemma);}
        for(size_t j=a+2;j<t.n;j++){
            size_t v=j;
            bool marker=NI_IS(w+j,"to","from");if(marker)v++;
            if(v>=t.n||(!marker&&!ni_eq(w+a,"made")))continue;
            NiSpan actor=ni_range(&t,a+1,j);
            if(!cl_actor(actor,false)||!ni_verb(k,w+v,prevent?LX_ING:LX_BASE,r.key.verb))continue;
            r.key.kind=CL_EVENT;r.key.actor=actor;r.key.tail=ni_range(&t,v+1,t.n);r.key.neg=prevent;
            r.mode=NI_IS(w+a,"enabled","allowed")?CL_ENABLE_Q:CL_WHY;
            if(cl_tail(r.key.tail)){*out=r;return true;}
        }
        if(cl_any(k,ni_range(&t,a+1,t.n),&r.key)){r.mode=CL_WHY;*out=r;return true;}
    }
    if(NI_IS(w+a,"happened","resulted")&&a+2<t.n){
        size_t b=a+1;
        if(ni_eq(w+b,"as")&&b+3<t.n&&ni_eq(w+b+1,"a")&&ni_eq(w+b+2,"result")&&ni_eq(w+b+3,"of"))b+=4;
        else if(NI_IS(w+b,"because","from"))b+=1;
        else b=t.n;
        if(b<t.n&&cl_any(k,ni_range(&t,b,t.n),&r.key)){r.mode=CL_RESULT;*out=r;return true;}
    }
    if(cl_aux(w+a)){
        if(a+3<t.n&&NI_IS(w+a+1,"the")&&NI_IS(w+a+2,"cause","reason","purpose","goal","result","consequence","effect")){
            size_t b=a+3;
            r.mode=NI_IS(w+a+2,"result","consequence","effect")?CL_RESULT:CL_WHY;
            r.purpose_only=NI_IS(w+a+2,"purpose","goal");
            r.actual_only=ni_eq(w+a+2,"cause");
            if(b<t.n&&NI_IS(w+b,"of","for"))b++;
            if(b<t.n&&cl_any(k,ni_range(&t,b,t.n),&r.key)){*out=r;return true;}
        }
        for(size_t j=a+2;j<t.n;j++){
            NiSpan key=ni_range(&t,a+1,j);
            if(NI_IS(w+j,"lead","result")&&j+2==t.n&&NI_IS(w+j+1,"to","in")&&cl_any(k,key,&r.key)){
                r.mode=CL_RESULT;r.link_tense=cl_aux(w+a);*out=r;return true;
            }
            if(NI_IS(w+j,"cause","trigger","produce")&&j+1==t.n&&cl_any(k,key,&r.key)){
                r.mode=CL_RESULT;r.link_tense=cl_aux(w+a);*out=r;return true;
            }
            if(ni_eq(w+j,"do")&&j+1<t.n&&cl_actor(key,false)){
                ClFrame goal;
                if(cl_nonfinite(k,ni_range(&t,j+1,t.n),key,&goal)){
                    r.mode=CL_DO_GOAL;r.key=goal;r.actor=key;*out=r;return true;
                }
            }
        }
    }
    return false;
}
static void cl_pick(ClPick*p,NiSpan value,NiSpan proof){
    if(ni_empty(value))return;
    if(!p->found){bool conflict=p->conflict;*p=(ClPick){value,proof,true,conflict};return;}
    if(!ni_same(p->value,value))p->conflict=true;
    else p->proof=ni_union(p->proof,proof);
}
static void cl_terminal(const ClGraph*g,const ClFrame*node,bool backward,NiSpan proof,bool*path,ClPick*p,size_t depth){
    if(depth>=CL_N){p->conflict=true;return;}
    bool extended=false;
    for(size_t j=0;j<g->n;j++){
        const ClEdge*e=g->e+j;if(e->kind!=CL_CAUSE)continue;
        const ClFrame*from=backward?&e->effect:&e->cause,*to=backward?&e->cause:&e->effect;
        if(!cl_join(node,from))continue;
        if(path[j]){p->conflict=true;continue;}
        extended=true;path[j]=true;
        cl_terminal(g,to,backward,ni_union(proof,e->proof),path,p,depth+1);path[j]=false;
    }
    if(!extended)cl_pick(p,node->surface,proof);
}
/* One source extraction pass, shared by the compatibility provider
 * and the common-meaning adapter. Query parsing and old answer handling
 * remain unchanged. */
static void cl_observe(const Knowledge*k,const char*body,ClGraph*g){
    const char*p=body;NiSpan sentence,prior={0};
    while(ni_next(&p,&sentence)){
        if(ni_empty(sentence)||ni_quoted(sentence)){prior=(NiSpan){0};continue;}
        NiText t=ni_tokens(sentence);
        if(t.bad||!t.n){prior=(NiSpan){0};continue;}
        cl_chain(k,&t,sentence,g,prior);cl_purpose(k,&t,sentence,g);cl_causative_edges(k,&t,sentence,g);
        if(g->limited)return;
        prior=sentence;
    }
}
bool reading_next_causal_link(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;*polar=false;
    if(!ni_safe_source(body,q))return true;
    ClQuery query={0};if(!cl_query(k,q,&query))return true;
    ClGraph*g=calloc(1,sizeof*g);if(!g)return false;
    cl_observe(k,body,g);
    if(g->limited){free(g);return true;}
    ClPick pick={0};
    for(size_t j=0;j<g->n;j++){
        ClEdge*e=g->e+j;const ClFrame*anchor=NULL,*answer=NULL;
        if(query.mode==CL_RESULT&&e->kind==CL_CAUSE){anchor=&e->cause;answer=&e->effect;}
        else if(query.mode==CL_WHY&&((!query.purpose_only&&e->kind==CL_CAUSE)||(e->kind==CL_PURPOSE&&!query.ultimate))){anchor=&e->effect;answer=&e->cause;}
        else if(query.mode==CL_DO_GOAL&&e->kind==CL_PURPOSE&&ni_same(query.actor,e->effect.actor)){anchor=&e->cause;answer=&e->effect;}
        else if(query.mode==CL_ENABLE_Q&&e->kind==CL_ENABLE){anchor=&e->effect;answer=&e->cause;}
        if(!anchor||!cl_same(&query.key,anchor,true))continue;
        if(query.ultimate){
            bool path[CL_N]={0};path[j]=true;
            cl_terminal(g,answer,query.mode==CL_WHY,e->proof,path,&pick,1);
        }else{
            NiSpan value=answer->surface;
            if(query.mode==CL_DO_GOAL){
                NiText t=ni_tokens(value);NiText actor=ni_tokens(answer->actor);
                if(actor.n<t.n)value=ni_range(&t,actor.n,t.n);
            }
            cl_pick(&pick,value,e->proof);
        }
    }
    bool ok=true;
    if(pick.found&&!pick.conflict)ok=ni_answer_span(out,pick.value,pick.proof,"提示資料（因果・目的の節間接続）","reading-next-causal-link-v1");
    free(g);return ok;
}

/* ---- Common meaning observation adapter (not a second answer engine) ---- */
static HmTime clh_time(int t){return t==1?HM_PAST:t==2?HM_PRESENT:HM_TENSE_ANY;}
static char*clh_copy(NiSpan s){return ni_empty(s)?NULL:chat_slice(s.a,(size_t)(s.z-s.a));}
static bool clh_inside(NiSpan outer,NiSpan inner){
    return !ni_empty(outer)&&!ni_empty(inner)&&inner.a>=outer.a&&inner.z<=outer.z;
}
/* Some accepted old edges are marker-local: text outside the extracted
 * segment could still make the whole relation conditional/reported. A
 * local edge must not inherit assertion status from a quoted, conditional
 * or interrogative enclosing source. This is an observation scope gate,
 * not a new grammar for selecting causal clauses. */
static bool clh_scope(NiSpan proof){
    if(ni_empty(proof)||ni_quoted(proof)||*proof.z=='?'||memchr(proof.a,'?',(size_t)(proof.z-proof.a)))return false;
    NiText t=ni_tokens(proof);
    if(t.bad||!t.n)return false;
    for(size_t j=0;j<t.n;j++){
        if(NI_IS(t.w+j,"if","unless","whether","suppose","supposed","hypothetically","imagined","claimed","reported","said","says","told","according","allegedly","reportedly","perhaps","possibly","probably","maybe","thought","believed","pretended","seemed"))return false;
    }
    return true;
}
static const char*clh_modal(NiSpan action){
    static const struct{const char*word,*lemma;} modal[]={
        {"can","can"},{"could","could"},{"cannot","can"},{"can't","can"},{"couldn't","could"},
        {"may","may"},{"might","might"},{"must","must"},{"would","would"},{"should","should"},
        {"will","will"},{"shall","shall"},{"won't","will"},{"wouldn't","would"},{"shouldn't","should"},{"mustn't","must"}
    };
    NiText t=ni_tokens(action);
    if(t.bad)return "unresolved";
    for(size_t j=0;j<t.n;j++)for(size_t m=0;m<sizeof modal/sizeof *modal;m++)
        if(ni_eq(t.w+j,modal[m].word))return modal[m].lemma;
    return NULL;
}
static bool clh_eq(const char*a,const char*b){return a&&b?chat_equal(a,b):a==b;}
/* Reuse a previously observed complete grammatical frame where its
 * subject, exact predicate phrase, scope, time and occurrence coincide.
 * The old Cl parser's tail is not automatically a direct patient. */
static const HmFrame*clh_observed(const HmGraph*g,const HmFrame*endpoint,const char*proof){
    const HmFrame*found=NULL;
    for(size_t j=0;j<g->n;j++){
        const HmFrame*f=g->v+j;
        if(f->relation!=HM_PREDICATE||!f->source||!strstr(proof,f->source)||
           !clh_eq(f->predicate,endpoint->predicate)||!clh_eq(f->role[HM_SUBJECT],endpoint->role[HM_SUBJECT])||
           !clh_eq(f->action,endpoint->action)||f->negative!=endpoint->negative||f->tense!=endpoint->tense||
           f->scope!=HM_ASSERT||f->speech||f->qualifier||f->modal||f->japanese)continue;
        if(found){
            /* A divergent grammatical parse is not an arbitrary choice. */
            bool identical=f->aspect==found->aspect&&f->complement==found->complement;
            for(size_t r=0;r<HM_ROLES;r++)if(!clh_eq(f->role[r],found->role[r]))identical=false;
            if(!identical)return NULL;
        }else found=f;
    }
    return found;
}
static bool clh_add_parent(HmGraph*g,HmFrame*f,size_t*out){
    *out=hm_graph_locate(g,f);
    if(*out!=SIZE_MAX)return true;
    if(!hm_graph_add(g,f))return false;
    *out=hm_graph_locate(g,f);
    return true;
}
typedef enum{CLH_ACTUAL,CLH_INTENDED,CLH_ENABLED,CLH_PREVENTED} ClhStatus;
static bool clh_parent(HmGraph*g,const ClFrame*e,const char*proof,ClhStatus status,size_t*out){
    HmFrame f={0};f.relation=HM_PREDICATE;f.tense=clh_time(e->tense);f.scope=HM_ASSERT;
    f.negative=e->neg;f.projection=true;f.parent[0]=f.parent[1]=SIZE_MAX;
    f.source=chat_dup(proof);
    if(!f.source)return false;
    bool ok=true;
    if(e->kind==CL_NOMINAL){
        /* A nominal endpoint has no independent asserted finite action.
         * Keep the exact term as an operand, rather than inventing one. */
        f.predicate=chat_dup("causal-nominal");f.role[HM_OBJECT]=clh_copy(e->surface);
        ok=f.predicate&&f.role[HM_OBJECT];
    }else{
        f.predicate=chat_dup(e->verb);f.role[HM_SUBJECT]=clh_copy(e->actor);
        f.role[HM_COMPLEMENT]=clh_copy(e->tail);
        NiSpan action=e->surface;
        if(clh_inside(e->surface,e->actor)&&e->actor.z<action.z){
            action.a=e->actor.z;while(action.a<action.z&&isspace((unsigned char)*action.a))action.a++;
        }
        f.action=clh_copy(action);
        ok=f.predicate&&f.role[HM_SUBJECT]&&f.action&&(ni_empty(e->tail)||f.role[HM_COMPLEMENT]);
        const char*modal=clh_modal(action);
        if(status!=CLH_ACTUAL||e->kind==CL_GOAL||modal){
            f.scope=HM_MODAL;
            const char*kind=status==CLH_ENABLED?"enabled":status==CLH_PREVENTED?"prevented":
                status==CLH_INTENDED||e->kind==CL_GOAL?"purpose":modal;
            f.modal=chat_dup(kind);
            /* A purpose's own finite modal word is separate from its
             * non-asserted intention coordinate. */
            if(modal&&status!=CLH_ACTUAL)f.qualifier=chat_dup(modal);
            if(!f.modal||(modal&&status!=CLH_ACTUAL&&!f.qualifier))ok=false;
        }
        if(ok&&status==CLH_ACTUAL&&f.scope==HM_ASSERT){
            const HmFrame*x=clh_observed(g,&f,proof);
            if(x){
                HmFrame exact={0};ok=hm_frame_clone(&exact,x);
                if(ok){
                    free(exact.source);exact.source=chat_dup(proof);ok=exact.source!=NULL;
                    exact.parent[0]=exact.parent[1]=SIZE_MAX;exact.derived=false;
                    hm_frame_free(&f);f=exact;
                }
            }
        }
    }
    if(ok)ok=clh_add_parent(g,&f,out);
    hm_frame_free(&f);return ok;
}
/* "A did not do X because B" can deny X or deny its alleged cause.
 * An explicitly nonaccomplished event ("failed to") and a fronted
 * because-clause do not have the same surface-scope ambiguity. */
static bool clh_negation_scope(const ClEdge*e){
    if(e->kind!=CL_CAUSE||e->prevention||!e->effect.neg||e->effect.surface.a>e->cause.surface.a)return false;
    NiText t=ni_tokens(e->effect.surface);
    for(size_t j=0;j<t.n;j++)if(cl_neg(t.w+j))return true;
    return false;
}
bool hm_observe_causal(const Knowledge*k,const char*body,HmGraph*g){
    if(!k||!body||!g||!g->body||strlen(body)>CHAT_DOCUMENT_MAX||strcmp(body,g->body))return true;
    ClGraph*old=calloc(1,sizeof*old);if(!old)return false;
    cl_observe(k,body,old);
    /* A capacity-limited local extractor must not supply a truncated set
     * of mutually competing causal premises. Other observations survive. */
    if(old->limited){g->limited=true;free(old);return true;}
    bool ok=true;
    for(size_t j=0;j<old->n&&ok;j++){
        const ClEdge*e=old->e+j;
        if(!clh_scope(e->proof)||!clh_inside(e->proof,e->cause.surface)||!clh_inside(e->proof,e->effect.surface))continue;
        const ClFrame*from=&e->cause,*to=&e->effect;
        const char*predicate="cause";ClhStatus fs=CLH_ACTUAL,ts=CLH_ACTUAL;
        if(e->kind==CL_PURPOSE){
            /* Existing why-reading stores goal->action; the reusable
             * relation is directed from the performed act to its goal. */
            from=&e->effect;to=&e->cause;predicate="purpose";ts=CLH_INTENDED;
        }else if(e->kind==CL_ENABLE){predicate="enable";ts=CLH_ENABLED;}
        else if(e->prevention){predicate="prevent";ts=CLH_PREVENTED;}
        char*proof=clh_copy(e->proof),*a=clh_copy(from->surface),*b=clh_copy(to->surface);
        if(!proof||!a||!b){free(proof);free(a);free(b);ok=false;break;}
        if(!hm_source_valid(g->body,proof)){free(proof);free(a);free(b);continue;}
        size_t pi=SIZE_MAX,pj=SIZE_MAX;
        ok=clh_parent(g,from,proof,fs,&pi)&&clh_parent(g,to,proof,ts,&pj);
        if(ok&&pi!=SIZE_MAX&&pj!=SIZE_MAX&&pi!=pj){
            HmFrame f={0};f.predicate=(char*)predicate;f.relation=HM_CAUSAL;f.role[HM_SUBJECT]=a;f.role[HM_OBJECT]=b;
            f.tense=e->link_tense?clh_time(e->link_tense):g->v[pi].tense==g->v[pj].tense?g->v[pi].tense:HM_TENSE_ANY;
            f.scope=HM_ASSERT;f.projection=true;f.source=proof;
            /* A modal cause/result is a scoped link, not a fact. A goal,
             * permission or prevented action is independently nonactual;
             * the explicitly stated link itself remains asserted. */
            if(clh_negation_scope(e)){
                f.scope=HM_MODAL;f.modal="unresolved-causal-negation";
            }else if(g->v[pi].scope!=HM_ASSERT||(ts==CLH_ACTUAL&&g->v[pj].scope!=HM_ASSERT)){
                f.scope=HM_MODAL;f.modal=g->v[pi].scope!=HM_ASSERT?g->v[pi].modal:g->v[pj].modal;
            }
            ok=hm_graph_derive(g,&f,pi,pj);
        }
        free(proof);free(a);free(b);
    }
    free(old);return ok;
}

/* ---- Typed requests over shared causal observations ----
 * No source parser/provider is invoked here: original endpoint strings
 * and their grammar/temporal coordinates already belong to HmGraph. */
typedef struct{const HmFrame*link,*end[2];ClFrame key[2];} ClhEdge;
typedef struct{const char*value;char*proof;bool conflict;size_t work;} ClhPick;
static int clh_old_time(HmTime t){
    return t==HM_PAST?1:t==HM_PRESENT?2:t==HM_FUTURE?4:0;
}
/* Observation supplied a finite predicate and an exact original action.
 * Recover the predicate-local tail as a span of that action, not from a
 * second parse of the document. The known lemma constrains inflection. */
static bool clh_tail_key(const Knowledge*k,const HmFrame*f,NiSpan*out){
    *out=(NiSpan){0};
    if(!f->action||!f->predicate)return false;
    NiText t=ni_tokens(ni_str(f->action));if(t.bad||!t.n)return false;
    for(size_t j=0;j<t.n;j++){
        bool match=chat_equal(f->predicate,"be")&&cl_be(t.w+j);
        if(!match){
            LexVerbs v={0};LexVerb pick={0};
            match=lexical_verbs(k,t.w[j].key,&v)&&!v.limited&&
              lexical_select(&v,LX_BASE|LX_THIRD|LX_PAST|LX_PART|LX_ING,f->predicate,&pick)&&pick.known;
        }
        if(match){*out=ni_range(&t,j+1,t.n);return true;}
    }
    return false;
}
static bool clh_key(const Knowledge*k,const HmFrame*f,const char*literal,ClKind kind,ClFrame*out){
    *out=(ClFrame){0};
    if(!literal||!*literal||!f->predicate)return false;
    out->surface=ni_str(literal);out->neg=f->negative;out->tense=clh_old_time(f->tense);
    if(chat_equal(f->predicate,"causal-nominal")){
        out->kind=CL_NOMINAL;out->tail=ni_str(f->role[HM_OBJECT]);
        return !ni_empty(out->tail)&&ni_same(out->tail,out->surface)&&kind!=CL_GOAL;
    }
    if(!f->role[HM_SUBJECT]||!f->action||!strstr(literal,f->action)||strlen(f->predicate)>=sizeof out->verb)return false;
    out->kind=kind;out->actor=ni_str(f->role[HM_SUBJECT]);strcpy(out->verb,f->predicate);
    return clh_tail_key(k,f,&out->tail);
}
static bool clh_link_scoped(const HmFrame*f){
    return f->relation==HM_CAUSAL&&f->scope==HM_ASSERT&&!f->negative&&!f->speech&&!f->modal&&!f->qualifier&&
        f->source&&f->role[HM_SUBJECT]&&f->role[HM_OBJECT]&&f->predicate;
}
static bool clh_actual_endpoint(const HmFrame*f){
    return f->scope==HM_ASSERT&&!f->modal&&!f->qualifier&&!f->speech;
}
static bool clh_edge(const Knowledge*k,const HmGraph*g,size_t j,ClhEdge*out){
    const HmFrame*f=g->v+j;*out=(ClhEdge){0};
    if(!clh_link_scoped(f)||!f->derived||f->parent[0]>=j||f->parent[1]>=j||
       f->parent[0]==f->parent[1]||!hm_source_valid(g->body,f->source))return false;
    bool purpose=chat_equal(f->predicate,"purpose"),enabled=chat_equal(f->predicate,"enable"),prevented=chat_equal(f->predicate,"prevent");
    if(!purpose&&!enabled&&!prevented&&!chat_equal(f->predicate,"cause"))return false;
    out->link=f;
    for(unsigned side=0;side<2;side++){
        const HmFrame*x=g->v+f->parent[side];const char*l=f->role[side?HM_OBJECT:HM_SUBJECT];
        if(x->relation!=HM_PREDICATE||!x->source||!hm_source_valid(g->body,x->source)||!strstr(f->source,l))return false;
        out->end[side]=x;
        if(!clh_key(k,x,l,side&&purpose?CL_GOAL:CL_EVENT,&out->key[side]))return false;
    }
    if(!clh_actual_endpoint(out->end[0]))return false;
    const HmFrame*b=out->end[1];
    if(purpose||enabled||prevented){
        const char*scope=purpose?"purpose":enabled?"enabled":"prevented";
        if(b->scope!=HM_MODAL||!clh_eq(b->modal,scope)||b->speech||(prevented&&!b->negative))return false;
    }else if(!clh_actual_endpoint(b))return false;
    return true;
}
/* Require an observed finite time when the request fixes one. A
 * nonfinite target of an explicit link is not assigned a finite time
 * merely because the causative verb itself has one. */
static bool clh_indef(NiSpan s){
    NiText t=ni_tokens(s);
    return t.n&&NI_IS(t.w,"a","an","some","any");
}
static bool clh_def(NiSpan s){
    NiText t=ni_tokens(s);
    return t.n&&ni_eq(t.w,"the");
}
static bool clh_span_exact(NiSpan a,NiSpan b){
    if(ni_empty(a)||ni_empty(b))return ni_empty(a)&&ni_empty(b);
    NiText x=ni_tokens(a),y=ni_tokens(b);
    if(x.bad||y.bad||x.n!=y.n)return false;
    for(size_t j=0;j<x.n;j++)if(strcmp(x.w[j].key,y.w[j].key))return false;
    return true;
}
static bool clh_match(const ClFrame*q,const ClFrame*f){
    if((q->tense==1||q->tense==2||q->tense==4)&&f->tense!=q->tense)return false;
    /* A shared noun spelling alone is not an identity witness for an
       indefinite source participant or nominal event. */
    if((clh_def(q->actor)&&clh_indef(f->actor))||(clh_def(q->tail)&&clh_indef(f->tail)))return false;
    return cl_same(q,f,true);
}
static bool clh_opposed(const HmGraph*g,const ClhEdge*e){
    const HmFrame*f=e->link;
    for(size_t j=0;j<g->n;j++){
        const HmFrame*x=g->v+j;
        if(x->relation==HM_CAUSAL&&x->negative&&x->scope==HM_ASSERT&&clh_eq(x->predicate,f->predicate)&&
           x->tense==f->tense&&clh_eq(x->role[HM_SUBJECT],f->role[HM_SUBJECT])&&clh_eq(x->role[HM_OBJECT],f->role[HM_OBJECT]))return true;
        if(x->relation!=HM_PREDICATE||!clh_actual_endpoint(x))continue;
        for(unsigned side=0;side<2;side++){
            const HmFrame*a=e->end[side];
            if(!clh_actual_endpoint(a)||a->negative==x->negative||a->tense!=x->tense||a->aspect!=x->aspect||
               !clh_eq(a->predicate,x->predicate)||a->complement!=x->complement)continue;
            bool same=true;for(size_t r=0;r<HM_ROLES;r++)if(!clh_eq(a->role[r],x->role[r]))same=false;
            if(same)return true;
        }
    }
    return false;
}
static bool clh_offer(const HmGraph*g,ClhPick*p,const char*value,const char*const*path,size_t n){
    if(!value||!*value)return true;
    if(p->value){
        if(!clh_eq(p->value,value))p->conflict=true;
        return true;
    }
    ChatBuf proof={0};bool ok=true;
    for(size_t j=0;j<n&&ok;j++){
        if(!path[j]||!hm_source_valid(g->body,path[j])){free(proof.s);return true;}
        bool duplicate=false;for(size_t l=0;l<j;l++)if(clh_eq(path[l],path[j])){duplicate=true;break;}
        if(duplicate)continue;
        if(proof.n)ok=cb_add(&proof,"\n");
        if(ok)ok=cb_add(&proof,path[j]);
    }
    if(!ok){free(proof.s);return false;}
    if(!proof.s||!hm_source_valid(g->body,proof.s)||!strstr(proof.s,value)){free(proof.s);return true;}
    p->proof=proof.s;p->value=value;return true;
}
static bool clh_join_keys(const ClFrame*a,const ClFrame*b){
    if(a->kind==CL_EVENT&&(a->tense==0||b->tense==0||a->tense!=b->tense))return false;
    if(clh_indef(a->actor)||clh_indef(b->actor)||clh_indef(a->tail)||clh_indef(b->tail)||
       !clh_span_exact(a->actor,b->actor)||!clh_span_exact(a->tail,b->tail))return false;
    return cl_join(a,b);
}
static bool clh_terminal(const Knowledge*k,const HmGraph*g,const ClFrame*node,const char*value,bool reverse,
                         size_t*used,const char**proof,size_t n,ClhPick*p){
    if(n>=CL_N){p->conflict=true;return true;}
    bool extended=false,ok=true;
    for(size_t j=0;j<g->n&&!p->conflict&&ok;j++){
        if(++p->work>1000000u){p->conflict=true;break;}
        if(g->v[j].relation!=HM_CAUSAL||!chat_equal(g->v[j].predicate,"cause"))continue;
        ClhEdge e;
        if(!clh_edge(k,g,j,&e))continue;
        unsigned side=reverse?1u:0u;
        if(!clh_join_keys(node,e.key+side)){
            /* A lexically compatible but unbound continuation is not
             * proof that the current node is terminal. */
            if(cl_join(node,e.key+side))p->conflict=true;
            continue;
        }
        if(clh_opposed(g,&e)){p->conflict=true;break;}
        for(size_t l=0;l<n;l++)if(used[l]==j){p->conflict=true;break;}
        if(p->conflict)break;
        extended=true;used[n]=j;proof[n]=e.link->source;
        const char*answer=e.link->role[side?HM_SUBJECT:HM_OBJECT];
        ok=clh_terminal(k,g,e.key+(side^1u),answer,reverse,used,proof,n+1,p);
    }
    if(ok&&!extended&&!p->conflict)ok=clh_offer(g,p,value,proof,n);
    return ok;
}
/* Scope of one requested operation, independent of the surface shape
 * of the answer: a purpose is not an achieved result, permission is
 * not completed action, and preventing X is not making X occur. */
static bool clh_select(const ClQuery*q,const ClhEdge*e,unsigned*side){
    bool cause=chat_equal(e->link->predicate,"cause"),purpose=chat_equal(e->link->predicate,"purpose");
    bool enable=chat_equal(e->link->predicate,"enable"),prevent=chat_equal(e->link->predicate,"prevent");
    if(q->ultimate&&!cause)return false;
    if(q->link_tense&&(q->link_tense==1||q->link_tense==2)&&clh_old_time(e->link->tense)!=q->link_tense)return false;
    if(q->mode==CL_RESULT&&cause){*side=0;return true;}
    if(q->mode==CL_ENABLE_Q&&enable){*side=1;return true;}
    if(q->mode==CL_DO_GOAL&&purpose&&ni_same(q->actor,e->key[0].actor)){*side=1;return true;}
    if(q->mode!=CL_WHY)return false;
    if(q->prevent_only){if(prevent){*side=1;return true;}return false;}
    if(cause&&!q->purpose_only){*side=1;return true;}
    if(purpose&&!q->actual_only&&!q->ultimate){*side=0;return true;}
    return false;
}
bool hm_causal_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar){
    if(!k||!g||!g->body||!q||!out||!polar||out->n)return false;
    *polar=false;
    if(g->limited||strlen(q)>CHAT_QUERY_MAX)return true;
    ClQuery ask={0};if(!cl_query(k,q,&ask))return true;
    ClhPick pick={0};bool ok=true;
    for(size_t j=0;j<g->n&&!pick.conflict&&ok;j++){
        if(g->v[j].relation!=HM_CAUSAL)continue;
        ClhEdge e;unsigned side=0;
        if(!clh_edge(k,g,j,&e)||!clh_select(&ask,&e,&side)||!clh_match(&ask.key,e.key+side))continue;
        if(clh_opposed(g,&e)){pick.conflict=true;break;}
        const char*v=e.link->role[side?HM_SUBJECT:HM_OBJECT];
        if(ask.mode==CL_DO_GOAL)v=e.end[0]->action;
        size_t path[CL_N]={j};const char*proof[CL_N]={e.link->source};
        if(ask.ultimate)ok=clh_terminal(k,g,e.key+(side^1u),v,side==1,path,proof,1,&pick);
        else ok=clh_offer(g,&pick,v,proof,1);
    }
    if(ok&&pick.value&&pick.proof&&!pick.conflict)
        ok=evidence_add(out,pick.value,"提示資料（共有因果・目的・可能化・阻止関係）",pick.proof,"hds-causal-projection-v1");
    free(pick.proof);return ok;
}
