/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_relations_private.h"

bool hr_kin_single(HmGraph*,size_t);
bool hr_kin_compose(HmGraph*,size_t,size_t);

/* Structural equality here deliberately retains determiners. The
 * graph's lexical matcher alone cannot establish co-reference. */
static bool hr_exact(const char*a,const char*b){return a&&b?chat_equal(a,b):a==b;}
static bool hr_same_coordinates(const HmFrame*a,const HmFrame*b){
    if(a->relation!=b->relation||a->aspect!=b->aspect||a->complement!=b->complement||
       a->speech!=b->speech||a->multiple_roles!=b->multiple_roles||!hr_domain(a,b))return false;
    for(size_t j=0;j<HM_ROLES;j++)if(!hr_exact(a->role[j],b->role[j]))return false;
    return true;
}
bool hr_insert(HmGraph*g,const HmFrame*f,size_t a,size_t b){
    if(!f->predicate)return true;
    for(size_t j=0;j<g->n;j++){
        const HmFrame*x=g->v+j;
        if(x->negative==f->negative&&hr_exact(x->predicate,f->predicate)&&
           hr_same_coordinates(x,f)&&hr_exact(x->qualifier,f->qualifier)&&
           hr_exact(x->alias,f->alias)&&hr_exact(x->action,f->action))return true;
    }
    return hm_graph_derive(g,f,a,b);
}
bool hr_opposed(const Knowledge*k,const HmGraph*g,const HmFrame*f){
    for(size_t j=0;j<g->n;j++){
        const HmFrame*x=g->v+j;
        if(x->negative!=f->negative&&hr_same_coordinates(x,f)&&
           hm_predicate_same(k,x->predicate,f->predicate))return true;
        if(f->relation==HM_EQUAL&&x->relation==HM_EQUAL&&x->negative!=f->negative&&hr_domain(x,f)&&
           hr_pair(f)&&hr_pair(x)&&hm_same(x->role[HM_SUBJECT],f->role[HM_OBJECT])&&hm_same(x->role[HM_OBJECT],f->role[HM_SUBJECT]))return true;
    }
    return false;
}
/* Strictly ordered relations must not use a circular path as a
 * premise. Observe a local cycle without discarding any source edge.
 * The bounded walk uses borrowed strings only while the graph is stable. */
static bool hr_ordered(const HmFrame*f){
    if(f->relation==HM_CONTAIN)return chat_equal(f->predicate,"contain");
    if(f->relation==HM_BEFORE)return chat_equal(f->predicate,"before");
    return f->relation==HM_KINSHIP&&(chat_equal(f->predicate,"parent")||chat_equal(f->predicate,"grandparent")||
      chat_equal(f->predicate,"great-grandparent")||chat_equal(f->predicate,"ancestor"));
}
static bool hr_order_same(HmRelation rel,const char*a,const char*b){
    return rel==HM_BEFORE?hr_exact(a,b):hm_same(a,b);
}
static bool hr_cycle(const HmGraph*g,const HmFrame*edge){
    if(!hr_ordered(edge)||!hr_pair(edge))return false;
    const char*queue[128]={edge->role[HM_OBJECT]};size_t head=0,tail=1;
    const char*target=edge->role[HM_SUBJECT];
    while(head<tail){
        const char*node=queue[head++];
        for(size_t j=0;j<g->n;j++){
            const HmFrame*f=g->v+j;
            if(f->relation!=edge->relation||!hr_asserted(f)||!hr_domain(f,edge)||!hr_ordered(f)||!hr_pair(f)||
               !hr_order_same(edge->relation,node,f->role[HM_SUBJECT]))continue;
            const char*next=f->role[HM_OBJECT];
            if(hr_order_same(edge->relation,target,next))return true;
            bool seen=false;for(size_t h=0;h<tail;h++)if(hr_order_same(edge->relation,queue[h],next)){seen=true;break;}
            if(!seen){if(tail==sizeof queue/sizeof*queue)return true;queue[tail++]=next;}
        }
    }
    return false;
}
static bool hr_description(const char*s){return hr_after(s,"the")!=NULL;}
static bool hr_link(const HmFrame*f,const char*s,const char**other){
    if(f->relation!=HM_EQUAL||!hr_asserted(f)||!hr_pair(f))return false;
    if(hm_same(s,f->role[HM_SUBJECT]))*other=f->role[HM_OBJECT];
    else if(hm_same(s,f->role[HM_OBJECT]))*other=f->role[HM_SUBJECT];
    else return false;
    return true;
}
/* Two distinct names attached to an identical description are not
 * proof that the names belong to a single object. Do not transitively
 * substitute that description; retain the original hypotheses. */
static bool hr_stable_name(const HmGraph*g,const HmFrame*f,const char*s){
    if(!hr_reference(s))return false;
    if(!hr_description(s))return true;
    const char*seen=NULL;
    for(size_t j=0;j<g->n;j++){
        const HmFrame*x=g->v+j;const char*o=NULL;
        if(!hr_domain(x,f)||!hr_link(x,s,&o))continue;
        if(seen&&!hm_same(seen,o))return false;
        seen=o;
    }
    return true;
}
static bool hr_equal_stable(const HmGraph*g,const HmFrame*f){
    return hr_pair(f)&&hr_stable_name(g,f,f->role[HM_SUBJECT])&&hr_stable_name(g,f,f->role[HM_OBJECT]);
}
static bool hr_prepend(const char*p,const char*s,char**out){
    ChatBuf b={0};bool ok=cb_add(&b,p)&&cb_add(&b," ")&&cb_add(&b,s);
    *out=ok?cb_take(&b):NULL;if(!*out){free(b.s);return false;}return true;
}
static bool hr_alias_single(HmGraph*g,size_t i){
    const HmFrame f=g->v[i];const char*s=f.role[HM_SUBJECT],*a=f.alias;
    if(!hr_asserted(&f)||!hr_reference(s)||!hr_reference(a)||hm_same(s,a)||
       !isupper((unsigned char)*s)||!hr_description(a))return true;
    /* Only definite appositional descriptions are identity hypotheses.
       An indefinite apposition instead supplies a class membership. */
    HmFrame x=hr_coordinates(&f,HM_EQUAL,"equal",s,a);
    return hr_insert(g,&x,i,SIZE_MAX);
}
static bool hr_inverse_transfer(HmGraph*g,size_t i){
    const HmFrame f=g->v[i];const char*s=f.role[HM_SUBJECT],*o=f.role[HM_OBJECT];
    if(!hr_asserted(&f)||!hr_reference(s)||!o)return true;
    static const char*const pairs[][2]={{"give","receive"},{"lend","borrow"},{"sell","buy"}};
    for(size_t j=0;j<sizeof pairs/sizeof*pairs;j++){
        const char*forward=pairs[j][0],*reverse=pairs[j][1],*r=f.role[HM_RECIPIENT];
        if(chat_equal(f.predicate,forward)&&hr_reference(r)&&hr_only(&f,HR_PAIR|HR_ROLE(HM_RECIPIENT))){
            char*origin=NULL;if(!hr_prepend("from",s,&origin))return false;
            HmFrame v=hr_coordinates(&f,HM_TRANSFER,reverse,r,o);v.role[HM_ORIGIN]=origin;
            bool ok=hr_insert(g,&v,i,SIZE_MAX);free(origin);return ok;
        }
        const char*source=hr_after(f.role[HM_ORIGIN],"from");
        if(chat_equal(f.predicate,reverse)&&hr_reference(source)&&hr_only(&f,HR_PAIR|HR_ROLE(HM_ORIGIN))){
            HmFrame v=hr_coordinates(&f,HM_TRANSFER,forward,source,o);v.role[HM_RECIPIENT]=(char*)s;
            return hr_insert(g,&v,i,SIZE_MAX);
        }
    }
    return true;
}
bool hr_single(const Knowledge*k,HmGraph*g,size_t i){
    const HmFrame f=g->v[i];if(!hr_atomic(&f))return true;
    if(f.relation==HM_PREDICATE){
        if(f.derived){
            HmFrame n={0};if(!hm_relation_view(k,&f,&n))return false;
            bool ok=!n.predicate||hr_insert(g,&n,i,SIZE_MAX);hm_frame_free(&n);if(!ok)return false;
        }
        /* Passive syntax already has semantic actor/patient coordinates.
         * A finite active view is possible only if both are explicitly
         * present. Its tense, assertion scope and sign do not change. */
        if((f.aspect&HM_PASSIVE)&&f.role[HM_SUBJECT]&&f.role[HM_OBJECT]&&!f.alias){
            HmFrame v=f;v.aspect&=~HM_PASSIVE;v.action=NULL;v.projection=true;
            if(!hr_insert(g,&v,i,SIZE_MAX))return false;
        }
        return true;
    }
    if(f.aspect)return true;
    if(f.relation==HM_TRANSFER)return hr_opposed(k,g,&f)?true:hr_inverse_transfer(g,i);
    if(!hr_pair(&f))return true;
    const char*s=f.role[HM_SUBJECT],*o=f.role[HM_OBJECT];
    if(f.relation==HM_EQUAL){
        HmFrame v=hr_coordinates(&f,HM_EQUAL,"equal",o,s);return hr_insert(g,&v,i,SIZE_MAX);
    }
    if(f.relation==HM_CONTAIN&&chat_equal(f.predicate,"contain")){
        char*place=NULL;if(!hr_prepend("in",s,&place))return false;
        HmFrame v=hr_coordinates(&f,HM_PREDICATE,"be",o,NULL);v.role[HM_PLACE]=place;
        bool ok=hr_insert(g,&v,i,SIZE_MAX);free(place);return ok;
    }
    if(f.relation==HM_KINSHIP){
        if(hr_opposed(k,g,&f))return true;
        return hr_kin_single(g,i);
    }
    if(f.relation==HM_BEFORE&&chat_equal(f.predicate,"before")){
        HmFrame v=hr_coordinates(&f,HM_BEFORE,"after",o,s);return hr_insert(g,&v,i,SIZE_MAX);
    }
    if(f.relation==HM_BEFORE&&chat_equal(f.predicate,"after")){
        HmFrame v=hr_coordinates(&f,HM_BEFORE,"before",o,s);return hr_insert(g,&v,i,SIZE_MAX);
    }
    if(f.relation==HM_CAUSAL&&chat_equal(f.predicate,"cause")){
        HmFrame v=hr_coordinates(&f,HM_CAUSAL,"effect",o,s);return hr_insert(g,&v,i,SIZE_MAX);
    }
    if(f.relation==HM_CAUSAL&&chat_equal(f.predicate,"effect")){
        HmFrame v=hr_coordinates(&f,HM_CAUSAL,"cause",o,s);return hr_insert(g,&v,i,SIZE_MAX);
    }
    return true;
}
static bool hr_substitute(const Knowledge*k,HmGraph*g,size_t i,size_t j){
    const HmFrame a=g->v[i],b=g->v[j];
    if(a.relation!=HM_EQUAL||!hr_equal_stable(g,&a)||b.relation==HM_EQUAL||
       b.relation==HM_BEFORE||b.relation==HM_CAUSAL||b.relation==HM_COOCCURRENCE||b.relation==HM_CONTRAST)return true;
    const char*old=a.role[HM_SUBJECT],*new_name=a.role[HM_OBJECT];bool candidate=false;
    for(unsigned r=0;r<HM_ROLES;r++){
        if(r!=HM_SUBJECT&&r!=HM_OBJECT&&r!=HM_RECIPIENT)continue;
        if(r==HM_OBJECT&&b.relation==HM_CLASS)continue;
        const char*x=b.role[r];if(hr_reference(x)&&hm_same(old,x))candidate=true;
    }
    if(!candidate||hr_opposed(k,g,&a)||hr_opposed(k,g,&b))return true;
    for(unsigned r=0;r<HM_ROLES;r++){
        if((r!=HM_SUBJECT&&r!=HM_OBJECT&&r!=HM_RECIPIENT)||(r==HM_OBJECT&&b.relation==HM_CLASS))continue;
        if(!hr_reference(b.role[r])||!hm_same(old,b.role[r]))continue;
        /* If a predicate has both participants named, substitute only
         * the established binding, and keep every other coordinate. */
        HmFrame v=b;v.role[r]=(char*)new_name;v.action=NULL;v.alias=NULL;v.relative_head=NULL;v.relative_full=NULL;v.projection=true;
        if(v.role[HM_SUBJECT]&&v.role[HM_OBJECT]&&b.relation!=HM_PREDICATE&&hm_same(v.role[HM_SUBJECT],v.role[HM_OBJECT]))continue;
        /* Reflexive identity derived by alias substitution adds no new
           observation, and may otherwise compete with the requested name. */
        if(v.relation==HM_PREDICATE&&chat_equal(v.predicate,"be")&&v.role[HM_SUBJECT]&&v.role[HM_OBJECT]&&
           hm_same(v.role[HM_SUBJECT],v.role[HM_OBJECT]))continue;
        /* A defining description is not the informative value of the same
           field that defines it; keep the original relation instead. */
        if(v.relation==HM_PROPERTY&&v.role[HM_OBJECT]&&v.role[HM_SUBJECT]){
            char*owner=NULL,*field=NULL;bool circular=false;
            if(hm_nominal_split(v.role[HM_OBJECT],&owner,&field))circular=hm_same(owner,v.role[HM_SUBJECT])&&
                chat_equal(kb_alias(k,"relation",field),v.predicate);
            free(owner);free(field);if(circular)continue;
        }
        if(!hr_insert(g,&v,i,j))return false;
    }
    return true;
}
bool hr_compose(const Knowledge*k,HmGraph*g,size_t i,size_t j){
    const HmFrame a=g->v[i],b=g->v[j];
    if(!hr_asserted(&a)||!hr_asserted(&b)||!hr_domain(&a,&b))return true;
    if(a.relation==HM_EQUAL&&b.relation!=HM_EQUAL)return hr_substitute(k,g,i,j);
    if(a.relation!=b.relation||!hr_pair(&a)||!hr_pair(&b))return true;
    const char*s=a.role[HM_SUBJECT],*m=a.role[HM_OBJECT],*u=b.role[HM_SUBJECT],*o=b.role[HM_OBJECT];
    if(a.relation==HM_CLASS){
        if(!hr_class_match(m,u)||hm_same(s,o)||hr_opposed(k,g,&a)||hr_opposed(k,g,&b))return true;
        HmFrame v=hr_coordinates(&a,HM_CLASS,"be",s,o);return hr_insert(g,&v,i,j);
    }
    if(a.relation==HM_KINSHIP){
        if((!hm_same(m,u)&&!hm_same(s,u))||hr_opposed(k,g,&a)||hr_opposed(k,g,&b)||hr_cycle(g,&a)||hr_cycle(g,&b))return true;
        return hr_kin_compose(g,i,j);
    }
    if(!hr_order_same(a.relation,m,u)||hr_order_same(a.relation,s,o))return true;
    if(a.relation==HM_EQUAL){
        if(!hr_equal_stable(g,&a)||!hr_equal_stable(g,&b))return true;
    }else if(a.relation==HM_CONTAIN){
        if(!chat_equal(a.predicate,"contain")||!chat_equal(b.predicate,"contain")||
           !hr_reference(s)||!hr_reference(m)||!hr_reference(u)||!hr_reference(o))return true;
    }else if(a.relation==HM_BEFORE){
        if(!chat_equal(a.predicate,"before")||!chat_equal(b.predicate,"before"))return true;
    }else return true; /* neither causation nor spouse links are transitive */
    if(hr_opposed(k,g,&a)||hr_opposed(k,g,&b)||hr_cycle(g,&a)||hr_cycle(g,&b))return true;
    HmFrame v=hr_coordinates(&a,a.relation,a.predicate,s,o);return hr_insert(g,&v,i,j);
}
bool hm_expand_relations(const Knowledge*k,HmGraph*g){
    if(!g)return false;
    const size_t original=g->n;size_t pairs=0;
    /* Normalize every observation first, including its negation, before
       using any of those edges as a composition premise. */
    for(size_t i=0;i<original;i++){
        HmFrame v={0};
        if(!hm_relation_view(k,g->v+i,&v))return false;
        bool ok=!v.predicate||hr_insert(g,&v,i,SIZE_MAX);hm_frame_free(&v);
        if(!ok||!hr_alias_single(g,i))return false;
        /* An explicit indefinite apposition classifies, rather than
           identifying its subject with all members of that category. */
        const HmFrame f=g->v[i];const char*s=f.role[HM_SUBJECT],*a=f.alias;
        if(hr_asserted(&f)&&hr_reference(s)&&a&&(hr_after(a,"a")||hr_after(a,"an"))){
            HmFrame x=hr_coordinates(&f,HM_CLASS,"be",s,a);
            if(!hr_insert(g,&x,i,SIZE_MAX))return false;
        }
    }
    /* Saturate all unary views, including inverse negative edges, before
       any multi-premise propagation. This makes an explicit denial
       visible regardless of the order of the source sentences. */
    for(size_t i=0;i<g->n;i++){
        if(g->n-original>1024u){g->limited=true;return true;}
        if(!hr_single(k,g,i))return false;
    }
    size_t unary_end=g->n;
    /* Finite work-list. No pointer to an array element survives an
       insertion/realloc; each operation uses a shallow frame snapshot.
       Saturation is explicitly marked if the work budget is exceeded. */
    for(size_t i=0;i<g->n;i++){
        if(g->n-original>1024u||pairs>1000000u){g->limited=true;break;}
        if(i>=unary_end&&!hr_single(k,g,i))return false;
        HmRelation kind=g->v[i].relation;
        for(size_t j=0;j<i;j++){
            HmRelation other=g->v[j].relation;
            if(kind==HM_PREDICATE&&other!=HM_EQUAL)continue;
            if(other==HM_PREDICATE&&kind!=HM_EQUAL)continue;
            if(kind!=other&&kind!=HM_EQUAL&&other!=HM_EQUAL)continue;
            if(++pairs>1000000u||g->n-original>1024u){g->limited=true;return true;}
            if(!hr_compose(k,g,i,j)||!hr_compose(k,g,j,i))return false;
        }
    }
    return true;
}
