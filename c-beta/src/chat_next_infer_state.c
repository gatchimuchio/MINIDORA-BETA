/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_next_infer_private.h"

/* The state graph records effects of documented actions; textual order
 * alone does not establish event order. An explicit ordering edge is
 * needed before one incompatible effect can supersede another. */
#define NS_N 64u
typedef enum{NS_LOCATION,NS_CUSTODY,NS_APERTURE,NS_LOCK,NS_POWER} NsProperty;
typedef struct{NsProperty property;NiSpan entity,value;const char*prep;int sign;} NsEffect;
typedef struct{NiSpan actor,object,source,clause;char verb[32];NsEffect effect[3];size_t n;bool transition;} NsEvent;
typedef struct{NsEvent event[NS_N];NiSpan order[NS_N][NS_N];size_t n;bool bad;} NsGraph;
typedef struct{NsProperty property;NiSpan entity,value,anchor;const char*prep;int sign;bool polar,explicit_time;} NsQuery;
static bool ns_nom(NiSpan s){
    if(!ni_nominal(s))return false;
    NiText t=ni_tokens(s);
    for(size_t j=0;j<t.n;j++)if(NI_IS(t.w+j,"then","later","earlier","afterward","afterwards","now","previously","finally","first","last","next","already","again","only","just","still","before","after","home"))return false;
    return true;
}
static bool ns_clean(const NiText*t){
    if(t->bad||!t->n)return false;
    for(size_t j=0;j<t->n;j++)if(ni_prohibited(t->w+j)||NI_IS(t->w+j,"not","never","no","neither","said","told","asked","try","tried","wanted","planned","hoping","hoped","pretending","pretended","or","might","possibly"))return false;
    return true;
}
static const char*ns_prep(const NiWord*w){
    if(ni_eq(w,"in")||ni_eq(w,"into")||ni_eq(w,"inside"))return "in";
    if(ni_eq(w,"on")||ni_eq(w,"onto"))return "on";
    if(ni_eq(w,"under")||ni_eq(w,"beneath"))return "under";
    if(ni_eq(w,"at"))return "at";
    if(ni_eq(w,"behind"))return "behind";
    if(ni_eq(w,"beside"))return "beside";
    if(ni_eq(w,"near"))return "near";
    return NULL;
}
static bool ns_bool(const NiWord*w,NsProperty*property,int*value){
    if(NI_IS(w,"open","closed","shut")){*property=NS_APERTURE;*value=ni_eq(w,"open")?1:-1;return true;}
    if(NI_IS(w,"locked","unlocked")){*property=NS_LOCK;*value=ni_eq(w,"locked")?1:-1;return true;}
    if(NI_IS(w,"on","off")){*property=NS_POWER;*value=ni_eq(w,"on")?1:-1;return true;}
    return false;
}
static const char*ns_state_verb(const NiWord*w,NsProperty*property,int*value){
    if(NI_IS(w,"opened","opens","open")){*property=NS_APERTURE;*value=1;return"open";}
    if(NI_IS(w,"closed","closes","close","shut","shuts")){*property=NS_APERTURE;*value=-1;return"close";}
    if(NI_IS(w,"locked","locks","lock")){*property=NS_LOCK;*value=1;return"lock";}
    if(NI_IS(w,"unlocked","unlocks","unlock")){*property=NS_LOCK;*value=-1;return"unlock";}
    return NULL;
}
static bool ns_transfer_object(NiSpan s){
    /* Abstract transfer (information, permissions, advice, etc.) does not
     * establish an exclusive physical custody coordinate. Require a
     * singular, definite source item rather than an indefinite amount. */
    if(!ns_nom(s))return false;
    NiText t=ni_tokens(s);
    if(!t.n||!NI_IS(t.w,"the"))return false;
    static const char*const abstract[]={"advice","information","permission","news","knowledge","help","support","attention","time","money","access","credit","opportunity","idea","answer","power","respect","love","hope","notice","rights","responsibility","message","instructions","order",NULL};
    if(ni_in(t.w+t.n-1,abstract))return false;
    return true;
}
static void ns_add_effect(NsEvent*e,NsProperty p,NiSpan target,NiSpan value,const char*prep,int sign){
    if(!ni_empty(target)&&e->n<3)e->effect[e->n++]=(NsEffect){p,target,value,prep,sign};
}
static bool ns_end(NsEvent*e,NiSpan actor,NiSpan object,const char*verb,NiSpan clause,bool transition){
    if(!e->n)return false;
    e->actor=actor;e->object=object;e->clause=clause;e->source=clause;e->transition=transition;
    snprintf(e->verb,sizeof e->verb,"%s",verb);return true;
}
static bool ns_parse_clause(NiSpan clause,NiSpan carried_actor,NsEvent*out){
    NiText t=ni_tokens(clause);const NiWord*w=t.w;
    if(t.n<2||!ns_clean(&t))return false;
    for(size_t v=ni_empty(carried_actor)?1:0;v<t.n;v++){
        NiSpan actor=v?ni_range(&t,0,v):carried_actor;
        if(!ns_nom(actor))continue;
        NsEvent e={0};NsProperty bp;int bv;
        if(ni_be(w+v)){
            if(v+2==t.n&&ns_bool(w+v+1,&bp,&bv)){
                ns_add_effect(&e,bp,actor,(NiSpan){0},NULL,bv);
                if(ns_end(&e,actor,(NiSpan){0},"be",clause,false)){*out=e;return true;}
            }else if(v+2<t.n){
                const char*prep=ns_prep(w+v+1);NiSpan loc=ni_range(&t,v+2,t.n);
                if(prep&&ns_nom(loc)){
                    ns_add_effect(&e,NS_LOCATION,actor,loc,prep,1);
                    if(ns_end(&e,actor,loc,"be",clause,false)){*out=e;return true;}
                }
            }
            continue;
        }
        const char*state=ns_state_verb(w+v,&bp,&bv);
        if(state&&v+1<t.n){
            NiSpan item=ni_range(&t,v+1,t.n);
            if(ns_nom(item)){
                ns_add_effect(&e,bp,item,(NiSpan){0},NULL,bv);
                if(ns_end(&e,actor,item,state,clause,true)){*out=e;return true;}
            }
        }
        if(NI_IS(w+v,"turned","turns","turn","switched","switches","switch")&&v+2<t.n){
            NiSpan item;size_t q=t.n-1;
            if(NI_IS(w+v+1,"on","off")){q=v+1;item=ni_range(&t,v+2,t.n);}
            else item=ni_range(&t,v+1,t.n-1);
            if(NI_IS(w+q,"on","off")&&ns_nom(item)){
                ns_add_effect(&e,NS_POWER,item,(NiSpan){0},NULL,ni_eq(w+q,"on")?1:-1);
                if(ns_end(&e,actor,item,"switch",clause,true)){*out=e;return true;}
            }
        }
        if(NI_IS(w+v,"entered","enters","enter","left","leaves","leave","exited","exits","exit","arrived","arrives","arrive")&&v+1<t.n){
            bool entering=NI_IS(w+v,"entered","enters","enter","arrived","arrives","arrive");
            size_t a=v+1;const char*prep="in";
            if(NI_IS(w+v,"arrived","arrives","arrive")){
                if(a+1>=t.n||!NI_IS(w+a,"at","in"))continue;
                prep=ns_prep(w+a++);
            }
            NiSpan location=ni_range(&t,a,t.n);
            if(ns_nom(location)){
                ns_add_effect(&e,NS_LOCATION,actor,location,prep,entering?1:-1);
                if(ns_end(&e,actor,location,entering?"enter":"leave",clause,true)){*out=e;return true;}
            }
        }
        bool put=NI_IS(w+v,"put","puts","placed","places","place","set","sets","laid","lays","lay");
        bool moved=NI_IS(w+v,"moved","moves","move","transferred","transfers","transfer");
        bool removed=NI_IS(w+v,"removed","removes","remove","took","takes","take","pulled","pulls","pull");
        if(put||moved||removed){
            for(size_t j=v+2;j+1<t.n;j++){
                NiSpan item=ni_range(&t,v+1,j);if(!ns_nom(item))continue;
                const char*prep=ns_prep(w+j);
                if((put||moved)&&prep){
                    NiSpan loc=ni_range(&t,j+1,t.n);
                    if(ns_nom(loc)){
                        ns_add_effect(&e,NS_LOCATION,item,loc,prep,1);
                        if(ns_end(&e,actor,item,moved?"move":"put",clause,true)){*out=e;return true;}
                    }
                }
                if((moved||removed)&&NI_IS(w+j,"from","out")){
                    size_t start=j+1;
                    if(ni_eq(w+j,"out")){if(start+1>=t.n||!ni_eq(w+start,"of"))continue;start++;}
                    size_t sep=start;
                    while(sep<t.n&&!NI_IS(w+sep,"to","into","onto"))sep++;
                    NiSpan loc=ni_range(&t,start,sep);if(!ns_nom(loc))continue;
                    NsEvent temp={0};ns_add_effect(&temp,NS_LOCATION,item,loc,"in",-1);
                    if(sep<t.n){
                        NiSpan dst=ni_range(&t,sep+1,t.n);if(!ns_nom(dst)||ni_same(loc,dst))continue;
                        const char*newprep=ns_prep(w+sep);if(!newprep)newprep="at";
                        ns_add_effect(&temp,NS_LOCATION,item,dst,newprep,1);
                    }
                    if(ns_end(&temp,actor,item,"move",clause,true)){*out=temp;return true;}
                }
                if(moved&&ni_eq(w+j,"to")){
                    NiSpan loc=ni_range(&t,j+1,t.n);if(!ns_nom(loc))continue;
                    ns_add_effect(&e,NS_LOCATION,item,loc,"at",1);
                    if(ns_end(&e,actor,item,"move",clause,true)){*out=e;return true;}
                }
            }
        }
        bool give=NI_IS(w+v,"gave","gives","give","handed","hands","hand");
        bool receive=NI_IS(w+v,"received","receives","receive","accepted","accepts","accept");
        if(give||receive){
            for(size_t j=v+2;j+1<t.n;j++)if(ni_eq(w+j,give?"to":"from")){
                NiSpan item=ni_range(&t,v+1,j),other=ni_range(&t,j+1,t.n);
                if(!ns_transfer_object(item)||!ns_nom(other)||ni_same(actor,other))continue;
                ns_add_effect(&e,NS_CUSTODY,item,give?other:actor,NULL,1);
                ns_add_effect(&e,NS_CUSTODY,item,give?actor:other,NULL,-1);
                if(ns_end(&e,actor,item,give?"give":"receive",clause,true)){*out=e;return true;}
            }
        }
        if(NI_IS(w+v,"had","has","have","held","holds","hold")&&v+1<t.n){
            NiSpan item=ni_range(&t,v+1,t.n);
            if(ns_transfer_object(item)){
                ns_add_effect(&e,NS_CUSTODY,item,actor,NULL,1);
                if(ns_end(&e,actor,item,"have",clause,false)){*out=e;return true;}
            }
        }
    }
    return false;
}
static size_t ns_push(NsGraph*g,NsEvent e,NiSpan proof){
    if(g->n==NS_N){g->bad=true;return SIZE_MAX;}
    size_t j=g->n++;e.source=proof;g->event[j]=e;return j;
}
static void ns_link(NsGraph*g,size_t a,size_t b,NiSpan proof){
    if(a==SIZE_MAX||b==SIZE_MAX)return;
    if(a==b){g->bad=true;return;}
    if(ni_empty(g->order[a][b]))g->order[a][b]=proof;
}
static bool ns_after_marker(const NiWord*w){return NI_IS(w,"then","later","next","afterward","afterwards","subsequently","finally");}
static bool ns_before_marker(const NiWord*w){return NI_IS(w,"earlier","previously","beforehand");}
static size_t ns_sentence(NsGraph*g,NiSpan sentence,size_t prior){
    if(ni_quoted(sentence))return SIZE_MAX;
    NiText t=ni_tokens(sentence);const NiWord*w=t.w;
    if(!ns_clean(&t)||t.n<2)return SIZE_MAX;
    /* Explicit temporal subordinate coordinate: after A, B / B after A. */
    for(size_t j=0;j+2<t.n;j++)if(NI_IS(w+j,"after","before")){
        size_t sep=j;
        if(j==0){for(size_t z=2;z<t.n;z++)if(ni_gap(w+z-1,w+z,',')){sep=z;break;}}
        if(j==0&&sep==0)continue;
        NiSpan left=ni_range(&t,j==0?1:0,j==0?sep:j),right=ni_range(&t,j==0?sep:j+1,t.n);
        NsEvent a={0},b={0};
        if(ns_parse_clause(left,(NiSpan){0},&a)&&ns_parse_clause(right,(NiSpan){0},&b)){
            size_t x=ns_push(g,a,sentence),y=ns_push(g,b,sentence);
            bool left_before=ni_eq(w+j,"after")==(j==0);
            ns_link(g,left_before?x:y,left_before?y:x,sentence);return left_before?y:x;
        }
    }
    size_t start=0;int marker=0;
    if(ns_after_marker(w)){start=1;marker=1;}
    else if(ns_before_marker(w)){start=1;marker=-1;}
    size_t base=g->n,last=prior,begin=start;NiSpan carried={0};
    for(size_t j=start+1;j<=t.n;j++){
        bool sep=j<t.n&&ns_after_marker(w+j)&&(ni_eq(w+j,"then")||ni_gap(w+j-1,w+j,','));
        if(j!=t.n&&!sep)continue;
        size_t end=j;
        if(end>begin&&ni_eq(w+end-1,"and"))end--;
        NsEvent e={0};
        if(!ns_parse_clause(ni_range(&t,begin,end),carried,&e)){
            for(size_t x=base;x<g->n;x++)for(size_t y=0;y<g->n;y++){g->order[x][y]=(NiSpan){0};g->order[y][x]=(NiSpan){0};}
            g->n=base;return SIZE_MAX;
        }
        size_t id=ns_push(g,e,sentence);if(id==SIZE_MAX)return SIZE_MAX;
        if(last!=SIZE_MAX&&marker){
            NiSpan source=ni_union(g->event[last].source,sentence);
            ns_link(g,marker>0?last:id,marker>0?id:last,source);
        }
        last=id;carried=e.actor;begin=j+1;marker=1;
    }
    return last;
}
static bool ns_build(NsGraph*g,const char*body){
    const char*p=body;NiSpan sentence;size_t prior=SIZE_MAX;
    while(ni_next(&p,&sentence)){
        prior=ns_sentence(g,sentence,prior);
        if(g->bad)return false;
    }
    for(size_t m=0;m<g->n;m++)for(size_t a=0;a<g->n;a++)for(size_t b=0;b<g->n;b++)
        if(!ni_empty(g->order[a][m])&&!ni_empty(g->order[m][b])){
            if(a==b)return false;
            if(ni_empty(g->order[a][b]))g->order[a][b]=ni_union(g->order[a][m],g->order[m][b]);
        }
    return true;
}
static bool ns_question(const char*q,NsQuery*out){
    NiText t=ni_tokens(ni_str(q));const NiWord*w=t.w;
    if(t.bad||t.n<3)return false;
    NsQuery r={0};size_t end=t.n;
    for(size_t j=2;j+1<t.n;j++)if(ni_eq(w+j,"after")){
        r.anchor=ni_range(&t,j+1,t.n);end=j;r.explicit_time=true;break;
    }
    if(!r.explicit_time){
        if(NI_IS(w+end-1,"afterwards","afterward","then","now","finally")){end--;r.explicit_time=true;}
        else if(end>=3&&ni_eq(w+end-3,"in")&&ni_eq(w+end-2,"the")&&ni_eq(w+end-1,"end")){end-=3;r.explicit_time=true;}
        else if(end>=3&&ni_eq(w+end-3,"at")&&ni_eq(w+end-2,"the")&&ni_eq(w+end-1,"end")){end-=3;r.explicit_time=true;}
    }
    if(!r.explicit_time||end<3)return false;
    if(ni_eq(w,"where")&&ni_be(w+1)){
        NiSpan entity=ni_range(&t,2,end);
        if(ns_nom(entity)){r.entity=entity;r.property=NS_LOCATION;*out=r;return true;}
    }
    if(ni_eq(w,"who")&&NI_IS(w+1,"had","has","holds","held")){
        NiSpan item=ni_range(&t,2,end);
        if(ns_nom(item)){r.entity=item;r.property=NS_CUSTODY;*out=r;return true;}
    }
    if(ni_be(w)){
        r.polar=true;
        NsProperty bp;int bv;
        if(ns_bool(w+end-1,&bp,&bv)){
            size_t z=end-1;bool neg=z>1&&ni_eq(w+z-1,"not");if(neg)z--;
            NiSpan entity=ni_range(&t,1,z);
            if(ns_nom(entity)){r.entity=entity;r.property=bp;r.sign=neg?-bv:bv;*out=r;return true;}
        }
        for(size_t j=2;j+1<end;j++){
            const char*prep=ns_prep(w+j);if(!prep)continue;
            size_t z=j;bool neg=z>1&&ni_eq(w+z-1,"not");if(neg)z--;
            NiSpan entity=ni_range(&t,1,z),value=ni_range(&t,j+1,end);
            if(ns_nom(entity)&&ns_nom(value)){
                r.entity=entity;r.value=value;r.property=NS_LOCATION;r.prep=prep;r.sign=neg?-1:1;*out=r;return true;
            }
        }
    }
    if(NI_IS(w,"did","does","do")){
        for(size_t j=2;j+1<end;j++)if(NI_IS(w+j,"have","hold")){
            bool neg=j>1&&ni_eq(w+j-1,"not");NiSpan actor=ni_range(&t,1,neg?j-1:j),item=ni_range(&t,j+1,end);
            if(ns_nom(actor)&&ns_nom(item)){r.entity=item;r.value=actor;r.property=NS_CUSTODY;r.sign=neg?-1:1;r.polar=true;*out=r;return true;}
        }
    }
    return false;
}
static bool ns_event_match(const NsEvent*a,const NsEvent*b){
    if(!a->transition||!b->transition||strcmp(a->verb,b->verb)||!ni_same(a->actor,b->actor)||!ni_same(a->object,b->object)||a->n!=b->n)return false;
    for(size_t j=0;j<a->n;j++){
        NsEffect x=a->effect[j],y=b->effect[j];
        if(x.property!=y.property||x.sign!=y.sign||!ni_same(x.entity,y.entity)||
           (ni_empty(x.value)?!ni_empty(y.value):!ni_same(x.value,y.value))||
           (x.prep&&y.prep?strcmp(x.prep,y.prep)!=0:x.prep!=y.prep))return false;
    }
    return true;
}
static bool ns_coordinate(NsEffect a,NsEffect b){
    return a.property==b.property&&ni_same(a.entity,b.entity)&&
      (ni_empty(a.value)?ni_empty(b.value):ni_same(a.value,b.value))&&
      (a.prep&&b.prep?!strcmp(a.prep,b.prep):a.prep==b.prep);
}
static bool ns_relevant(NsEffect e,const NsQuery*q){
    if(e.property!=q->property||!ni_same(e.entity,q->entity))return false;
    if(!q->polar||q->property==NS_APERTURE||q->property==NS_POWER||q->property==NS_LOCK)return true;
    return ni_same(e.value,q->value)&&(e.prep&&q->prep?!strcmp(e.prep,q->prep):e.prep==q->prep);
}
static bool ns_overrides(NsEffect old,NsEffect later,const NsQuery*q){
    if(old.property!=later.property||!ni_same(old.entity,later.entity))return false;
    if(ns_coordinate(old,later))return true;
    if(q->polar&&old.sign<0)return false;
    /* Two distinct positive destinations/custodians are only ranked for
     * a resulting-coordinate question; one cannot be used as negative
     * evidence of the other coordinate. */
    return old.sign>0&&later.sign>0;
}
static bool ns_select(const NsGraph*g,const NsQuery*q,size_t anchor,Evidence*out,bool*polar){
    NsEffect pick={0};NiSpan proof={0};bool found=false,transition=false,conflict=false,negative=false;
    for(size_t j=0;j<g->n;j++){
        if(anchor!=SIZE_MAX&&j!=anchor&&ni_empty(g->order[j][anchor]))continue;
        const NsEvent*ev=g->event+j;
        for(size_t k=0;k<ev->n;k++){
            NsEffect e=ev->effect[k];if(!ns_relevant(e,q))continue;
            bool superseded=false;NiSpan reason=ev->source;
            for(size_t l=0;l<g->n;l++){
                if(anchor!=SIZE_MAX&&l!=anchor&&ni_empty(g->order[l][anchor]))continue;
                if(l==j||ni_empty(g->order[j][l]))continue;
                for(size_t m=0;m<g->event[l].n;m++)if(ns_overrides(e,g->event[l].effect[m],q)){
                    superseded=true;reason=ni_union(reason,g->order[j][l]);break;
                }
            }
            if(superseded){proof=ni_union(proof,reason);continue;}
            if(!q->polar&&e.sign<0){negative=true;proof=ni_union(proof,reason);continue;}
            if(found&&(!ns_coordinate(pick,e)||pick.sign!=e.sign)){conflict=true;continue;}
            pick=e;found=true;transition=transition||ev->transition;proof=ni_union(proof,reason);
            if(anchor!=SIZE_MAX&&j!=anchor)proof=ni_union(proof,g->order[j][anchor]);
        }
    }
    if(!found||conflict||!transition)return true;
    if(!q->polar&&negative){
        /* An unordered negative update for the selected coordinate
         * contradicts a positive update. A negative source for a different
         * coordinate is merely a preserved previous-state exclusion. */
        for(size_t j=0;j<g->n;j++){
            if(anchor!=SIZE_MAX&&j!=anchor&&ni_empty(g->order[j][anchor]))continue;
            for(size_t k=0;k<g->event[j].n;k++){
                NsEffect e=g->event[j].effect[k];
                if(e.sign>=0||!ns_coordinate(e,pick))continue;
                bool later=false;
                for(size_t l=0;l<g->n;l++){
                    if(anchor!=SIZE_MAX&&l!=anchor&&ni_empty(g->order[l][anchor]))continue;
                    if(ni_empty(g->order[j][l]))continue;
                    for(size_t m=0;m<g->event[l].n;m++)if(g->event[l].effect[m].sign>0&&ns_coordinate(e,g->event[l].effect[m]))later=true;
                }
                if(!later)return true;
            }
        }
    }
    const char*label="提示資料（明示作用・状態遷移）",*version="reading-next-state-v1";
    if(q->polar)return ni_polar(out,pick.sign==q->sign?1:-1,proof,label,version,polar);
    if(q->property==NS_LOCATION&&pick.prep){
        char*value=chat_slice(pick.value.a,(size_t)(pick.value.z-pick.value.a));if(!value)return false;
        ChatBuf b={0};bool ok=cb_fmt(&b,"%s %s",pick.prep,value);free(value);
        if(ok)ok=ni_answer(out,b.s,proof,label,version);
        free(b.s);return ok;
    }
    return ni_answer_span(out,pick.value,proof,label,version);
}
bool reading_next_infer_state(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)k;(void)i;*polar=false;
    if(!ni_safe_source(body,q))return true;
    NsQuery query={0};if(!ns_question(q,&query))return true;
    NsGraph*g=calloc(1,sizeof*g);if(!g)return false;
    if(!ns_build(g,body)){free(g);return true;}
    size_t anchor=SIZE_MAX;
    if(!ni_empty(query.anchor)){
        NsEvent wanted={0};
        if(!ns_parse_clause(query.anchor,(NiSpan){0},&wanted)){free(g);return true;}
        for(size_t j=0;j<g->n;j++)if(ns_event_match(&g->event[j],&wanted)){
            if(anchor!=SIZE_MAX){free(g);return true;}
            anchor=j;
        }
        if(anchor==SIZE_MAX){free(g);return true;}
    }
    bool ok=ns_select(g,&query,anchor,out,polar);free(g);return ok;
}
