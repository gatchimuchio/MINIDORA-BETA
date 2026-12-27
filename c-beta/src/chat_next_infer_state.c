/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_next_infer_private.h"
#include "chat_hds_meaning.h"

/* The state graph records effects of documented actions; textual order
 * alone does not establish event order. An explicit ordering edge is
 * needed before one incompatible effect can supersede another. */
#define NS_N 64u
typedef enum{NS_LOCATION,NS_CUSTODY,NS_APERTURE,NS_LOCK,NS_POWER} NsProperty;
typedef struct{NsProperty property;NiSpan entity,value;const char*prep;int sign;} NsEffect;
typedef struct{NiSpan actor,object,source,clause;char verb[32];NsEffect effect[3];size_t n;bool transition;} NsEvent;
typedef struct{NsEvent event[NS_N];NiSpan order[NS_N][NS_N],direct[NS_N][NS_N];size_t n;bool bad;} NsGraph;
typedef struct{NsProperty property;NiSpan entity,value,anchor;const char*prep;int sign;bool polar,explicit_time,before;} NsQuery;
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
    if(ni_empty(g->direct[a][b]))g->direct[a][b]=proof;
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
            for(size_t x=base;x<g->n;x++)for(size_t y=0;y<g->n;y++){g->order[x][y]=(NiSpan){0};g->order[y][x]=(NiSpan){0};g->direct[x][y]=(NiSpan){0};g->direct[y][x]=(NiSpan){0};}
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
static bool ns_parse(NsGraph*g,const char*body){
    const char*p=body;NiSpan sentence;size_t prior=SIZE_MAX;
    while(ni_next(&p,&sentence)){
        prior=ns_sentence(g,sentence,prior);
        if(g->bad)return false;
    }
    return true;
}
static bool ns_close(NsGraph*g){
    for(size_t m=0;m<g->n;m++)for(size_t a=0;a<g->n;a++)for(size_t b=0;b<g->n;b++)
        if(!ni_empty(g->order[a][m])&&!ni_empty(g->order[m][b])){
            if(a==b)return false;
            if(ni_empty(g->order[a][b]))g->order[a][b]=ni_union(g->order[a][m],g->order[m][b]);
        }
    return true;
}
static bool ns_build(NsGraph*g,const char*body){return ns_parse(g,body)&&ns_close(g);}
static bool ns_question_ex(const char*q,NsQuery*out,bool allow_before){
    NiText t=ni_tokens(ni_str(q));const NiWord*w=t.w;
    if(t.bad||t.n<3)return false;
    NsQuery r={0};size_t end=t.n;
    for(size_t j=2;j+1<t.n;j++)if(ni_eq(w+j,"after")||(allow_before&&ni_eq(w+j,"before"))){
        r.before=ni_eq(w+j,"before");r.anchor=ni_range(&t,j+1,t.n);end=j;r.explicit_time=true;break;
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
static bool ns_question(const char*q,NsQuery*out){return ns_question_ex(q,out,false);}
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
#define NS_PROOF 256u
typedef struct{NiSpan v[NS_PROOF];size_t n;bool bad;} NsProof;
static void ns_support(NsProof*p,NiSpan s){
    if(!p)return;
    if(ni_empty(s)){p->bad=true;return;}
    for(size_t j=0;j<p->n;j++)if(p->v[j].a==s.a&&p->v[j].z==s.z)return;
    if(p->n==NS_PROOF){p->bad=true;return;}
    p->v[p->n++]=s;
}
static void ns_order_support(const NsGraph*g,size_t a,size_t b,NsProof*p){
    if(!p||a==b)return;
    size_t queue[NS_N],prev[NS_N]={0},head=0,n=1;bool seen[NS_N]={0};
    queue[0]=a;seen[a]=true;
    while(head<n&&!seen[b]){
        size_t i=queue[head++];
        for(size_t j=0;j<g->n;j++)if(!seen[j]&&!ni_empty(g->direct[i][j])){
            seen[j]=true;prev[j]=i;queue[n++]=j;
        }
    }
    if(!seen[b]){p->bad=true;return;}
    for(size_t j=b;j!=a;j=prev[j])ns_support(p,g->direct[prev[j]][j]);
}
static bool ns_window(const NsGraph*g,const NsQuery*q,size_t j,size_t anchor){
    return anchor==SIZE_MAX||((j==anchor&&!q->before)||(j!=anchor&&!ni_empty(g->order[j][anchor])));
}
static bool ns_select(const NsGraph*g,const NsQuery*q,size_t anchor,Evidence*out,bool*polar,NsProof*supports){
    NsEffect pick={0};NiSpan proof={0};bool found=false,transition=false,conflict=false,negative=false;
    for(size_t j=0;j<g->n;j++){
        if(!ns_window(g,q,j,anchor))continue;
        const NsEvent*ev=g->event+j;
        for(size_t k=0;k<ev->n;k++){
            NsEffect e=ev->effect[k];if(!ns_relevant(e,q))continue;
            bool superseded=false;NiSpan reason=ev->source;
            for(size_t l=0;l<g->n;l++){
                if(!ns_window(g,q,l,anchor))continue;
                if(l==j||ni_empty(g->order[j][l]))continue;
                for(size_t m=0;m<g->event[l].n;m++)if(ns_overrides(e,g->event[l].effect[m],q)){
                    superseded=true;reason=ni_union(reason,g->order[j][l]);ns_support(supports,ev->source);ns_support(supports,g->event[l].source);ns_order_support(g,j,l,supports);break;
                }
            }
            if(superseded){proof=ni_union(proof,reason);continue;}
            if(!q->polar&&e.sign<0){negative=true;proof=ni_union(proof,reason);ns_support(supports,ev->source);continue;}
            if(found&&(!ns_coordinate(pick,e)||pick.sign!=e.sign)){conflict=true;continue;}
            pick=e;found=true;transition=transition||ev->transition;proof=ni_union(proof,reason);
            ns_support(supports,ev->source);
            if(anchor!=SIZE_MAX&&j!=anchor){proof=ni_union(proof,g->order[j][anchor]);ns_order_support(g,j,anchor,supports);}
        }
    }
    if(!found||conflict||(!transition&&!q->before))return true;
    if(!q->polar&&negative){
        /* An unordered negative update for the selected coordinate
         * contradicts a positive update. A negative source for a different
         * coordinate is merely a preserved previous-state exclusion. */
        for(size_t j=0;j<g->n;j++){
            if(!ns_window(g,q,j,anchor))continue;
            for(size_t k=0;k<g->event[j].n;k++){
                NsEffect e=g->event[j].effect[k];
                if(e.sign>=0||!ns_coordinate(e,pick))continue;
                bool later=false;
                for(size_t l=0;l<g->n;l++){
                    if(!ns_window(g,q,l,anchor))continue;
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
    bool ok=ns_select(g,&query,anchor,out,polar,NULL);free(g);return ok;
}

/* State transitions retain the action actor and affected entity separately,
 * signed effects, exact event identity and explicit ordering edges. No
 * source order is inferred from frame index or document position. */
static char*ns_owned(NiSpan s){return ni_empty(s)?NULL:chat_slice(s.a,(size_t)(s.z-s.a));}
static HmTime ns_observed_tense(const Knowledge*k,const NsEvent*e){
    NiText t=ni_tokens(e->clause);size_t j=0;
    if(e->actor.a>=e->clause.a&&e->actor.z<=e->clause.z)
        while(j<t.n&&t.w[j].s.a<e->actor.z)j++;
    if(j>=t.n)return HM_TENSE_ANY;
    const NiWord*w=t.w+j;int tm=ni_tense(w);
    if(tm)return tm==1?HM_PAST:HM_PRESENT;
    char pa[80],pr[80];bool p=ni_verb(k,w,LX_PAST,pa),r=ni_verb(k,w,LX_BASE|LX_THIRD,pr);
    if(p!=r)return p?HM_PAST:HM_PRESENT;
    if(p&&r&&!strcmp(pa,pr)){
        NiText actor=ni_tokens(e->actor);
        if(actor.n&&!lexical_nominal_plural(actor.w[actor.n-1].key))return HM_PAST;
    }
    return HM_TENSE_ANY;
}
static void ns_id(char id[64],size_t n){snprintf(id,64,"state-event-%zu",n);}
static bool ns_store_event(HmGraph*g,const NsEvent*e,HmTime tense,const char*body,size_t index){
    char id[64];ns_id(id,index);HmFrame f={0};f.relation=HM_TRANSITION;f.scope=HM_ASSERT;f.tense=tense;
    f.qualifier=chat_dup(e->transition?"state-transition":"state-initial");f.predicate=chat_dup(e->verb);
    f.action=chat_dup(id);f.complement=(unsigned)e->n;f.role[HM_SUBJECT]=ns_owned(e->actor);
    f.role[HM_OBJECT]=ns_owned(e->object);f.source=ns_owned(e->source);
    f.source_positioned=true;f.source_offset=(size_t)(e->source.a-body);
    bool ok=f.qualifier&&f.predicate&&f.action&&f.role[HM_SUBJECT]&&f.source&&
      (ni_empty(e->object)||f.role[HM_OBJECT])&&hm_graph_add(g,&f);
    hm_frame_free(&f);
    static const char*const property[]={"state-location","state-custody","state-aperture","state-lock","state-power"};
    for(size_t j=0;j<e->n&&ok;j++){
        const NsEffect*x=e->effect+j;f=(HmFrame){0};f.relation=HM_TRANSITION;f.scope=HM_ASSERT;f.tense=tense;
        f.qualifier=chat_dup(property[x->property]);f.predicate=chat_dup(x->prep?x->prep:property[x->property]);
        f.action=chat_dup(id);f.complement=(unsigned)e->n;f.multiple_roles=(unsigned)(j+1);f.negative=x->sign<0;
        f.role[HM_SUBJECT]=ns_owned(x->entity);f.role[HM_OBJECT]=ns_owned(x->value);f.source=ns_owned(e->source);
        f.source_positioned=true;f.source_offset=(size_t)(e->source.a-body);
        ok=f.qualifier&&f.predicate&&f.action&&f.role[HM_SUBJECT]&&f.source&&
           (ni_empty(x->value)||f.role[HM_OBJECT])&&hm_graph_add(g,&f);
        hm_frame_free(&f);
    }
    return ok;
}
bool hm_observe_state(const Knowledge*k,const char*body,HmGraph*g){
    if(!k||!body||!g)return false;
    if(strlen(body)>CHAT_DOCUMENT_MAX)return true;
    NsGraph*x=calloc(1,sizeof*x);if(!x)return false;
    if(!ns_parse(x,body)){free(x);return true;}
    HmTime tense[NS_N]={0};bool ok=true;
    for(size_t j=0;j<x->n&&ok;j++){
        tense[j]=ns_observed_tense(k,x->event+j);
        if(tense[j]!=HM_TENSE_ANY)ok=ns_store_event(g,x->event+j,tense[j],body,j);
    }
    for(size_t a=0;a<x->n&&ok;a++)for(size_t b=0;b<x->n&&ok;b++){
        NiSpan proof=x->direct[a][b];if(ni_empty(proof)||tense[a]==HM_TENSE_ANY||tense[b]!=tense[a])continue;
        char from[64],to[64];ns_id(from,a);ns_id(to,b);
        HmFrame f={0};f.relation=HM_TRANSITION;f.scope=HM_ASSERT;f.tense=tense[a];f.qualifier="state-order";f.predicate="before";
        f.role[HM_SUBJECT]=from;f.role[HM_OBJECT]=to;f.source=ns_owned(proof);
        f.source_positioned=true;f.source_offset=(size_t)(proof.a-body);
        ok=f.source&&hm_graph_add(g,&f);free(f.source);
    }
    free(x);return ok;
}
static bool ns_frame(const HmFrame*f,HmTime tense){
    return f->relation==HM_TRANSITION&&f->scope==HM_ASSERT&&f->tense==tense&&!f->japanese&&
        !f->speech&&!f->modal&&!f->aspect&&f->qualifier&&f->predicate;
}
static NiSpan ns_proof_span(const HmGraph*g,const HmFrame*f){
    if(!f->source||!*f->source)return(NiSpan){0};
    size_t n=strlen(f->source),z=strlen(g->body);
    if(f->source_positioned&&f->source_offset<=z&&n<=z-f->source_offset&&!memcmp(g->body+f->source_offset,f->source,n))
        return(NiSpan){g->body+f->source_offset,g->body+f->source_offset+n};
    const char*p=strstr(g->body,f->source);return p?(NiSpan){p,p+n}:(NiSpan){0};
}
static bool ns_from_effect(const HmFrame*f,NsEffect*out){
    NsEffect e={0};e.entity=ni_str(f->role[HM_SUBJECT]);e.value=ni_str(f->role[HM_OBJECT]);e.sign=f->negative?-1:1;
    if(!ns_nom(e.entity))return false;
    if(!strcmp(f->qualifier,"state-location")){
        e.property=NS_LOCATION;e.prep=f->predicate;
        NiText prep=ni_tokens(ni_str(f->predicate));
        if(prep.n!=1||!ns_prep(prep.w)||strcmp(ns_prep(prep.w),f->predicate)||!ns_nom(e.value))return false;
    }else if(!strcmp(f->qualifier,"state-custody")){e.property=NS_CUSTODY;if(!ns_nom(e.value))return false;}
    else if(!strcmp(f->qualifier,"state-aperture"))e.property=NS_APERTURE;
    else if(!strcmp(f->qualifier,"state-lock"))e.property=NS_LOCK;
    else if(!strcmp(f->qualifier,"state-power"))e.property=NS_POWER;
    else return false;
    if(e.property>=NS_APERTURE&&!ni_empty(e.value))return false;
    *out=e;return true;
}
static size_t ns_index(const HmFrame*const*frames,size_t n,const char*id){
    if(!id)return SIZE_MAX;
    for(size_t j=0;j<n;j++)if(frames[j]->action&&!strcmp(frames[j]->action,id))return j;
    return SIZE_MAX;
}
static HmTime ns_query_tense(const char*q){
    NiText t=ni_tokens(ni_str(q));if(!t.n)return HM_TENSE_ANY;
    size_t p=NI_IS(t.w,"who","where")?1:0;if(p>=t.n)return HM_TENSE_ANY;
    int tm=ni_tense(t.w+p);if(tm)return tm==1?HM_PAST:HM_PRESENT;
    if(ni_eq(t.w+p,"held"))return HM_PAST;
    if(ni_eq(t.w+p,"holds"))return HM_PRESENT;
    return HM_TENSE_ANY;
}
static bool ns_graph_emit(const HmGraph*g,Evidence*e,NsProof*supports,Evidence*out,bool*polar,bool p){
    if(!e->n||supports->bad)return true;
    ChatBuf proof={0};bool ok=true;
    for(size_t j=0;j<supports->n&&ok;j++){
        char*s=ns_owned(supports->v[j]);ok=s&&(j==0||cb_add(&proof,"\n"))&&cb_add(&proof,s);free(s);
    }
    if(ok&&proof.s&&hm_source_valid(g->body,proof.s)){
        ok=evidence_add(out,e->e[0].value,"提示資料（作用・状態・明示順序）",proof.s,"hds-state-transition-v1");
        if(ok)*polar=p;
    }
    free(proof.s);return ok;
}
bool hm_state_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar){
    if(!k||!g||!q||!out||!polar)return false;
    if(out->n||!ni_safe_source(g->body,q))return true;
    *polar=false;if(g->limited)return true;
    NsQuery query={0};HmTime tense=ns_query_tense(q);
    if(tense==HM_TENSE_ANY||!ns_question_ex(q,&query,true))return true;
    NsGraph*x=calloc(1,sizeof*x);if(!x)return false;
    const HmFrame*frames[NS_N]={0};bool complete=true;
    for(size_t j=0;j<g->n&&complete;j++){
        const HmFrame*f=g->v+j;
        if(!ns_frame(f,tense)||(strcmp(f->qualifier,"state-transition")&&strcmp(f->qualifier,"state-initial")))continue;
        if(x->n==NS_N||!f->action||f->negative||!f->complement||f->complement>3||strlen(f->predicate)>=sizeof x->event[0].verb||
           ns_index(frames,x->n,f->action)!=SIZE_MAX){complete=false;break;}
        size_t id=x->n++;frames[id]=f;NsEvent*e=x->event+id;e->transition=!strcmp(f->qualifier,"state-transition");
        e->actor=ni_str(f->role[HM_SUBJECT]);e->object=ni_str(f->role[HM_OBJECT]);e->source=ns_proof_span(g,f);
        if(!ns_nom(e->actor)||ni_empty(e->source)){complete=false;break;}
        strcpy(e->verb,f->predicate);e->n=f->complement;
    }
    bool filled[NS_N][3]={{0}};
    for(size_t j=0;j<g->n&&complete;j++){
        const HmFrame*f=g->v+j;if(!ns_frame(f,tense))continue;
        if(!strcmp(f->qualifier,"state-order")){
            size_t a=ns_index(frames,x->n,f->role[HM_SUBJECT]),b=ns_index(frames,x->n,f->role[HM_OBJECT]);
            NiSpan proof=ns_proof_span(g,f);
            if(a==SIZE_MAX||b==SIZE_MAX||ni_empty(proof)||f->negative||strcmp(f->predicate,"before")){complete=false;break;}
            ns_link(x,a,b,proof);continue;
        }
        if(!strcmp(f->qualifier,"state-transition")||!strcmp(f->qualifier,"state-initial"))continue;
        NsEffect e;if(!ns_from_effect(f,&e)){complete=false;break;}
        size_t id=ns_index(frames,x->n,f->action),ord=f->multiple_roles;
        if(id==SIZE_MAX||!ord||ord>x->event[id].n||f->complement!=x->event[id].n||filled[id][ord-1]||
           !f->source||strcmp(f->source,frames[id]->source)){complete=false;break;}
        x->event[id].effect[ord-1]=e;filled[id][ord-1]=true;
    }
    for(size_t j=0;j<x->n&&complete;j++)for(size_t z=0;z<x->event[j].n;z++)if(!filled[j][z])complete=false;
    if(!complete||x->bad||!ns_close(x)){free(x);return true;}
    size_t anchor=SIZE_MAX;
    if(!ni_empty(query.anchor)){
        NsEvent wanted={0};if(!ns_parse_clause(query.anchor,(NiSpan){0},&wanted)){free(x);return true;}
        for(size_t j=0;j<x->n;j++)if(ns_event_match(&x->event[j],&wanted)){
            if(anchor!=SIZE_MAX){free(x);return true;}anchor=j;
        }
        if(anchor==SIZE_MAX){free(x);return true;}
    }
    Evidence tmp={0};NsProof supports={0};bool p=false;
    bool ok=ns_select(x,&query,anchor,&tmp,&p,&supports);
    /* A direct departure edge asserts the origin prior to the departure.
       It does not assert the origin of an unrelated placement action. */
    if(ok&&!tmp.n&&query.before&&anchor!=SIZE_MAX&&query.property==NS_LOCATION){
        bool prior=false;
        for(size_t j=0;j<x->n;j++)if(ns_window(x,&query,j,anchor))for(size_t z=0;z<x->event[j].n;z++)
            if(ns_relevant(x->event[j].effect[z],&query))prior=true;
        const NsEvent*e=x->event+anchor;
        if(!prior&&(!strcmp(e->verb,"move")||!strcmp(e->verb,"leave"))){
            for(size_t j=0;j<e->n;j++){
                NsEffect r=e->effect[j];if(r.sign>=0||!ns_relevant(r,&query)||!r.prep)continue;
                supports=(NsProof){0};ns_support(&supports,e->source);
                if(query.polar)ok=ni_polar(&tmp,query.sign>0?1:-1,e->source,"提示資料（明示起点）","hds-state-transition-v1",&p);
                else{
                    char*v=ns_owned(r.value);ChatBuf value={0};ok=v&&cb_fmt(&value,"%s %s",r.prep,v)&&ni_answer(&tmp,value.s,e->source,"提示資料（明示起点）","hds-state-transition-v1");
                    free(v);free(value.s);
                }
                break;
            }
        }
    }
    if(ok)ok=ns_graph_emit(g,&tmp,&supports,out,polar,p);
    evidence_free(&tmp);free(x);return ok;
}
