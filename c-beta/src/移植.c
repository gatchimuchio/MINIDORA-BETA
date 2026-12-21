/* SPDX-License-Identifier: Apache-2.0 */
#include "移植.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static bool whitespace(uint32_t c) {
    return (c >= 9 && c <= 13) || (c >= 28 && c <= 32) || c == 0x85 ||
        c == 0xa0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200a) ||
        c == 0x2028 || c == 0x2029 || c == 0x202f || c == 0x205f || c == 0x3000;
}
static bool nonempty(const char *s) {
    if (!s) return false;
    const unsigned char *p = (const unsigned char *)s;
    bool nonspace = false;
    while (*p) {
        uint32_t c; unsigned n;
        if (*p < 0x80) { c=*p++; n=0; }
        else if (*p>=0xc2 && *p<=0xdf) { c=*p++ & 31u; n=1; }
        else if (*p>=0xe0 && *p<=0xef) { c=*p++ & 15u; n=2; }
        else if (*p>=0xf0 && *p<=0xf4) { c=*p++ & 7u; n=3; }
        else return false;
        unsigned k=n;
        while (k--) { if ((*p & 0xc0u)!=0x80u) return false; c=(c<<6)|(*p++ & 63u); }
        if ((n==2 && c<0x800)||(n==3 && c<0x10000)||c>0x10ffff||(c>=0xd800 && c<=0xdfff)) return false;
        if (!whitespace(c)) nonspace=true;
    }
    return nonspace;
}
static bool same(const char *a, const char *b) { return a && b && strcmp(a,b)==0; }
static bool has(MdStrings list,const char *s) {
    if (!s || (list.count && !list.items)) return false;
    for (size_t i=0;i<list.count;i++) if (same(list.items[i],s)) return true;
    return false;
}
static size_t indexof(const MdSet *set,const char *s) {
    for (size_t i=0;i<set->count;i++) if (same(set->items[i],s)) return i;
    return SIZE_MAX;
}
void md_set_free(MdSet *set) { if (set) { free(set->items); *set=(MdSet){0}; } }
static MdStatus add(MdSet *set,const char *s) {
    if (indexof(set,s)!=SIZE_MAX) return MD_OK;
    if (set->count>=SIZE_MAX/sizeof(*set->items)) return MD_NOMEM;
    const char **p=realloc(set->items,(set->count+1)*sizeof(*p));
    if (!p) return MD_NOMEM;
    set->items=p; set->items[set->count++]=s; return MD_OK;
}
static bool node_valid(const char *node) {
    static const char *const kinds[]={"認識","仮説","資料","成果","状態","草案","形成","主体","枝"};
    if (!nonempty(node)) return false;
    const char *colon=strchr(node,':');
    if (!colon || !nonempty(colon+1)) return false;
    for (size_t i=0;i<sizeof(kinds)/sizeof(kinds[0]);i++)
        if ((size_t)(colon-node)==strlen(kinds[i]) && !memcmp(node,kinds[i],(size_t)(colon-node))) return true;
    return false;
}
bool md_edge_valid(MdEdge e) { return node_valid(e.parent)&&node_valid(e.child)&&!same(e.parent,e.child); }
MdStatus md_reachable(MdStrings roots,const MdEdge *edges,size_t n,bool upstream,MdSet *out) {
    if (!out) return MD_INVALID;
    *out=(MdSet){0};
    if ((n&&!edges)||(roots.count&&!roots.items)) return MD_INVALID;
    MdSet queue={0}; MdStatus status=MD_OK;
    for (size_t i=0;i<n;i++) if (!md_edge_valid(edges[i])) return MD_INVALID;
    for (size_t i=0;i<roots.count;i++) {
        if (!roots.items[i]) { status=MD_INVALID; goto finish; }
        if ((status=add(&queue,roots.items[i]))!=MD_OK) goto finish;
    }
    for (size_t j=0;j<queue.count;j++) for (size_t i=0;i<n;i++) {
        const char *from=upstream?edges[i].child:edges[i].parent;
        const char *to=upstream?edges[i].parent:edges[i].child;
        if (same(from,queue.items[j])) {
            if ((status=add(out,to))!=MD_OK) goto finish;
            if ((status=add(&queue,to))!=MD_OK) goto finish;
        }
    }
finish:
    md_set_free(&queue);
    if (status!=MD_OK) md_set_free(out);
    return status;
}
MdStatus md_graph_closed(MdStrings goals,const MdEdge *edges,size_t n,MdNodeValid valid,void *ctx,bool *closed) {
    if (!closed || !valid) return MD_INVALID;
    *closed=false;
    MdSet related={0}; MdStatus status=md_reachable(goals,edges,n,true,&related);
    if (status!=MD_OK) return status;
    size_t *degree=NULL; bool *done=NULL;
    for (size_t i=0;i<goals.count;i++) if ((status=add(&related,goals.items[i]))!=MD_OK) goto finish;
    for (size_t i=0;i<related.count;i++) if (!valid(related.items[i],ctx)) goto finish;
    if (related.count) {
        degree=calloc(related.count,sizeof(*degree)); done=calloc(related.count,sizeof(*done));
        if (!degree||!done) { status=MD_NOMEM; goto finish; }
    }
    for (size_t i=0;i<n;i++) {
        size_t p=indexof(&related,edges[i].parent), c=indexof(&related,edges[i].child);
        if (p!=SIZE_MAX&&c!=SIZE_MAX) degree[c]++;
    }
    for (size_t processed=0;processed<related.count;processed++) {
        size_t k=0;
        while (k<related.count && (done[k]||degree[k])) k++;
        if (k==related.count) goto finish;
        done[k]=true;
        for (size_t e=0;e<n;e++) if (same(edges[e].parent,related.items[k])) {
            size_t target=indexof(&related,edges[e].child);
            if (target!=SIZE_MAX) degree[target]--;
        }
    }
    *closed=true;
finish:
    free(degree); free(done); md_set_free(&related); return status;
}
static size_t recognition_index(const MdRecognitionState *s,const char *id) {
    for (size_t i=0;i<s->recognition_count;i++) if (same(s->recognitions[i].id,id)) return i;
    return SIZE_MAX;
}
static bool pending(const MdRecognitionState *s,const char *id) {
    const char *prefix="認識:"; size_t len=strlen(prefix);
    for (size_t i=0;i<s->reevaluation.count;i++) {
        const char *n=s->reevaluation.items[i];
        if (n && !strncmp(n,prefix,len) && same(n+len,id)) return true;
    }
    return false;
}
static bool evidence_current(const MdRecognitionState *s,const MdSource *e) {
    for (size_t i=0;i<s->document_count;i++) {
        const MdDocument *d=&s->documents[i];
        if (same(d->id,e->document_id)) return same(d->version,e->version)&&same(d->signature,e->signature);
    }
    return false;
}
/* 訪問中の再出現はFalse。明示スタックで任意の有限深度に対応。 */
typedef struct { size_t index,next; } Frame;
MdStatus md_recognition_valid(const MdRecognitionState *s,const char *id,bool *valid) {
    if (!s||!id||!valid||(s->recognition_count&&!s->recognitions)||
        (s->document_count&&!s->documents)||(s->reevaluation.count&&!s->reevaluation.items)) return MD_INVALID;
    *valid=false;
    for(size_t i=0;i<s->recognition_count;i++) {
        const MdRecognition *r=&s->recognitions[i];
        if (!nonempty(r->id)||(r->evidence_count&&!r->evidence)||(r->dependencies.count&&!r->dependencies.items)) return MD_INVALID;
        for(size_t j=0;j<i;j++) if(same(r->id,s->recognitions[j].id)) return MD_INVALID;
        if(r->kind==MD_CONFIRMED&&(!r->verification_contract||!*r->verification_contract||
             (!r->evidence_count&&!r->dependencies.count)||r->condition_count||r->counterevidence_count)) return MD_INVALID;
    }
    for(size_t i=0;i<s->document_count;i++) {
        const MdDocument *d=&s->documents[i];
        if(!nonempty(d->id)||!nonempty(d->version)||!nonempty(d->signature)) return MD_INVALID;
        for(size_t j=0;j<i;j++) if(same(d->id,s->documents[j].id)) return MD_INVALID;
    }
    size_t root=recognition_index(s,id);
    if (root==SIZE_MAX) return MD_OK;
    if(s->recognition_count>SIZE_MAX/sizeof(Frame)) return MD_NOMEM;
    Frame *stack=calloc(s->recognition_count,sizeof(*stack));
    unsigned char *mark=calloc(s->recognition_count,1);
    if(!stack||!mark) { free(stack);free(mark);return MD_NOMEM; }
    size_t depth=1;stack[0]=(Frame){root,0};mark[root]=1;
    while(depth) {
        Frame *f=&stack[depth-1]; const MdRecognition *r=&s->recognitions[f->index];
        if(r->kind!=MD_CONFIRMED||r->condition_count||r->counterevidence_count||pending(s,r->id)) goto end;
        if(f->next==0) for(size_t i=0;i<r->evidence_count;i++) if(!evidence_current(s,&r->evidence[i])) goto end;
        if(f->next==r->dependencies.count) { mark[f->index]=2;depth--;continue; }
        size_t child=recognition_index(s,r->dependencies.items[f->next++]);
        if(child==SIZE_MAX||mark[child]==1) goto end;
        if(mark[child]==2) continue;
        stack[depth++]=(Frame){child,0}; mark[child]=1;
    }
    *valid=true;
end:
    free(stack);free(mark);return MD_OK;
}
MdPermission md_permission(const char *action,MdStrings forbidden,MdStrings required,MdStrings allowed) {
    if(has(forbidden,action)) return MD_POLICY_RESTRICTION;
    if(required.count&&!required.items) return MD_PERMISSION_RESTRICTION;
    for(size_t i=0;i<required.count;i++) if(!has(allowed,required.items[i])) return MD_PERMISSION_RESTRICTION;
    return MD_ALLOWED;
}
static MdEnvelope locked(const void *baseline,const void *extension,const char *reason) {
    return (MdEnvelope){.output=baseline,.baseline=baseline,.extension=extension,.baseline_locked=true,
        .reasons={reason},.reason_count=1};
}
static MdEnvelope adopted(const void *baseline,const void *extension,const char *reason) {
    return (MdEnvelope){.output=extension,.baseline=baseline,.extension=extension,.extension_adopted=true,
        .reasons={reason},.reason_count=1};
}
static MdEnvelope evaluate(const void *baseline,const void *extension,bool approved,bool proof,bool superior) {
    if(approved&&proof) return adopted(baseline,extension,superior?
        "HDS_APPROVED_BASELINE_REPLACED_WITH_SUPERIOR_EVIDENCE":"HDS_EXTENSION_ADOPTED_WITH_PROOF");
    MdEnvelope r=locked(baseline,extension,superior?"HDS_APPROVED_BASELINE_PRESERVED":"HDS_BASELINE_FLOOR_PRESERVED");
    if(!approved) r.reasons[r.reason_count++]="HDS_EXTENSION_NOT_APPROVED";
    if(!proof) r.reasons[r.reason_count++]=superior?"HDS_SUPERIOR_EVIDENCE_PROOF_MISSING":"HDS_EXTENSION_PROOF_MISSING";
    return r;
}
MdStatus md_nonregression(const void *baseline,MdApproval ba,MdExtension run,MdApproval ea,MdProof proof,void *ctx,MdEnvelope *out) {
    if(!ba||!out) return MD_INVALID;
    if(ba(baseline,ctx)) { *out=locked(baseline,NULL,"HDS_BASELINE_APPROVAL_LOCKED"); return MD_OK; }
    if(!run) { *out=locked(baseline,NULL,"HDS_BASELINE_UNAPPROVED_NO_EXTENSION"); return MD_OK; }
    const void *extension=run(ctx);
    bool a=ea&&ea(extension,ctx);
    bool p=proof&&proof(baseline,extension,ctx);
    *out=evaluate(baseline,extension,a,p,false);
    return MD_OK;
}
MdStatus md_superior_evidence(const void *baseline,const void *extension,MdApproval ba,MdApproval ea,MdProof proof,void *ctx,MdEnvelope *out) {
    if(!ba||!ea||!proof||!out) return MD_INVALID;
    bool base=ba(baseline,ctx);
    /* Python版は未承認時に非退行包絡へ委譲し、基準判定を再度呼ぶ。 */
    if(!base&&ba(baseline,ctx)) { *out=locked(baseline,NULL,"HDS_BASELINE_APPROVAL_LOCKED"); return MD_OK; }
    bool a=ea(extension,ctx);
    bool p=(!base||a)&&proof(baseline,extension,ctx);
    *out=evaluate(baseline,extension,a,p,base);
    return MD_OK;
}

static bool pref(const char *s,const char *p) { return s&&!strncmp(s,p,strlen(p)); }
static bool plan_node(const char *s) {
    static const char *const extra[]={"残差:","認識座標:","観測要求:","指示条件:"};
    if(node_valid(s)) return true;
    for(size_t i=0;i<sizeof(extra)/sizeof(extra[0]);i++)
        if(pref(s,extra[i])&&nonempty(s+strlen(extra[i]))) return true;
    return false;
}
static MdStrings view(const MdSet *s) { return (MdStrings){s->items,s->count}; }
static bool intersect(MdStrings a,MdStrings b) {
    for(size_t i=0;i<a.count;i++) if(has(b,a.items[i])) return true;
    return false;
}
static MdStatus extend(MdSet *s,MdStrings a) {
    for(size_t i=0;i<a.count;i++) { MdStatus e=add(s,a.items[i]); if(e!=MD_OK)return e; }
    return MD_OK;
}
static bool validate_list(MdStrings a,const char *prefix) {
    if(a.count&&!a.items) return false;
    for(size_t i=0;i<a.count;i++) {
        if(!plan_node(a.items[i])||(prefix&&!pref(a.items[i],prefix))) return false;
        for(size_t j=0;j<i;j++) if(same(a.items[i],a.items[j])) return false;
    }
    return true;
}
static int cmp_strings(const void *aa,const void *bb) {
    const char *a=*(const char *const *)aa,*b=*(const char *const *)bb;
    return strcmp(a,b);
}
static void sortset(MdSet *s) { if(s->count>1)qsort(s->items,s->count,sizeof(*s->items),cmp_strings); }
static bool spec_valid(const MdActionSpec *a) {
    if(!nonempty(a->id)||a->cost>1000000) return false;
    MdStrings lists[]={a->inputs,a->outputs,a->purpose_dependencies,a->explicit_dependencies,
                      a->exploration_targets,a->exploration_acquires};
    for(size_t i=0;i<sizeof(lists)/sizeof(lists[0]);i++) if(!validate_list(lists[i],NULL))return false;
    if(!validate_list(a->delete_states,"状態:")||!validate_list(a->add_residuals,"残差:")||
        intersect(a->outputs,a->delete_states)||intersect(a->outputs,a->add_residuals))return false;
    if(a->exploration!= (a->exploration_targets.count>0&&a->exploration_acquires.count>0)) return false;
    if(!a->exploration&&(a->exploration_targets.count||a->exploration_acquires.count))return false;
    for(size_t i=0;i<a->exploration_acquires.count;i++)
        if(pref(a->exploration_acquires.items[i],"状態:")||pref(a->exploration_acquires.items[i],"残差:"))return false;
    return true;
}
static MdStatus connect(MdPurposeRoute *r,const char *action,MdStrings nodes,MdConnectionKind kind,bool filter) {
    for(size_t i=0;i<nodes.count;i++) {
        const char *node=nodes.items[i];
        if(filter&&!has(view(&r->necessary),node))continue;
        bool exists=false;
        for(size_t j=0;j<r->connection_count;j++)
            if(same(action,r->connections[j].action)&&same(node,r->connections[j].node)&&kind==r->connections[j].kind){exists=true;break;}
        if(exists)continue;
        if(r->connection_count>=SIZE_MAX/sizeof(*r->connections))return MD_NOMEM;
        MdConnection *p=realloc(r->connections,(r->connection_count+1)*sizeof(*p));
        if(!p)return MD_NOMEM;
        r->connections=p;p[r->connection_count++]=(MdConnection){action,node,kind};
    }
    return MD_OK;
}
static const char *connection_name(MdConnectionKind k) {
    static const char *const names[]={"生成","消費","前処理","探索先","取得予定"};
    return names[k];
}
static int compare_connections(const void *pa,const void *pb) {
    const MdConnection *a=pa,*b=pb;int n=strcmp(a->action,b->action);if(n)return n;
    n=strcmp(a->node,b->node);return n?n:strcmp(connection_name(a->kind),connection_name(b->kind));
}
void md_purpose_route_free(MdPurposeRoute *r) {
    if(!r)return;
    md_set_free(&r->necessary);md_set_free(&r->related);md_set_free(&r->unconstructed);md_set_free(&r->unrelated);
    free(r->connections);*r=(MdPurposeRoute){0};
}
MdStatus md_purpose_route(MdStrings roots,const MdActionSpec *specs,size_t n,MdPurposeRoute *r) {
    if(!r)return MD_INVALID;
    *r=(MdPurposeRoute){0};
    if((n&&!specs)||!validate_list(roots,NULL))return MD_INVALID;
    for(size_t i=0;i<n;i++){
        if(!spec_valid(&specs[i]))return MD_INVALID;
        for(size_t j=0;j<i;j++)if(same(specs[i].id,specs[j].id))return MD_INVALID;
    }
    MdStatus status=extend(&r->necessary,roots);if(status!=MD_OK)goto fail;
    bool change=true;
    while(change){
        change=false;
        for(size_t i=0;i<n;i++){
            const MdActionSpec *a=&specs[i]; MdStrings needed=view(&r->necessary);
            if(has(view(&r->related),a->id))continue;
            if(!intersect(a->outputs,needed)&&!intersect(a->purpose_dependencies,needed)&&
               !intersect(a->explicit_dependencies,needed)&&!intersect(a->exploration_targets,needed))continue;
            change=true;
            if((status=add(&r->related,a->id))!=MD_OK||
               (status=extend(&r->necessary,a->inputs))!=MD_OK||
               (status=extend(&r->necessary,a->exploration_acquires))!=MD_OK||
               (status=extend(&r->necessary,a->add_residuals))!=MD_OK)goto fail;
        }
    }
    for(size_t i=0;i<n;i++){
        const MdActionSpec *a=&specs[i];
        if(!has(view(&r->related),a->id)){
            if((status=add(a->complete_contract?&r->unrelated:&r->unconstructed,a->id))!=MD_OK)goto fail;
            continue;
        }
        if((status=connect(r,a->id,a->outputs,MD_GENERATE,true))!=MD_OK||
           (status=connect(r,a->id,a->inputs,MD_CONSUME,false))!=MD_OK||
           (status=connect(r,a->id,a->purpose_dependencies,MD_PREPROCESS,true))!=MD_OK||
           (status=connect(r,a->id,a->explicit_dependencies,MD_PREPROCESS,true))!=MD_OK||
           (status=connect(r,a->id,a->exploration_targets,MD_EXPLORE,true))!=MD_OK||
           (status=connect(r,a->id,a->exploration_acquires,MD_EXPECTED_ACQUISITION,false))!=MD_OK)goto fail;
    }
    sortset(&r->necessary);sortset(&r->related);sortset(&r->unconstructed);sortset(&r->unrelated);
    if(r->connection_count>1)qsort(r->connections,r->connection_count,sizeof(*r->connections),compare_connections);
    return MD_OK;
fail:
    md_purpose_route_free(r);return status;
}
typedef struct { MdSet s,r,n,path; size_t cost; bool queued; } Search;
static void free_search(Search *x) {
    md_set_free(&x->s);md_set_free(&x->r);md_set_free(&x->n);md_set_free(&x->path);
}
static bool same_set(const MdSet *a,const MdSet *b) {
    if(a->count!=b->count)return false;
    for(size_t i=0;i<a->count;i++)if(!has(view(b),a->items[i]))return false;
    return true;
}
static bool same_state(const Search *a,const Search *b) {
    return same_set(&a->s,&b->s)&&same_set(&a->r,&b->r)&&same_set(&a->n,&b->n);
}
static bool goal_met(const Search *x,MdStrings s,MdStrings nodes) {
    if(x->r.count)return false;
    for(size_t i=0;i<s.count;i++)if(!has(view(&x->s),s.items[i]))return false;
    for(size_t i=0;i<nodes.count;i++){
        const char *k=nodes.items[i];
        if(pref(k,"残差:"))continue;
        if(!has(view(&x->s),k)&&!has(view(&x->n),k))return false;
    }
    return true;
}
static bool ready(const Search *x,const MdActionSpec *a) {
    for(size_t i=0;i<a->inputs.count;i++){
        const char *k=a->inputs.items[i];
        if(pref(k,"残差:")){if(has(view(&x->r),k))return false;}
        else if(!has(view(&x->s),k)&&!has(view(&x->n),k))return false;
    }
    return true;
}
static void remove_item(MdSet *s,const char *k){
    size_t i=indexof(s,k);if(i!=SIZE_MAX){s->items[i]=s->items[--s->count];}
}
static MdStatus step(const Search *x,const MdActionSpec *a,Search *y) {
    *y=(Search){0};MdStatus e;
    if((e=extend(&y->s,view(&x->s)))!=MD_OK||(e=extend(&y->r,view(&x->r)))!=MD_OK||
       (e=extend(&y->n,view(&x->n)))!=MD_OK)return e;
    if(x->path.count>=SIZE_MAX/sizeof(*x->path.items))return MD_NOMEM;
    y->path.items=malloc((x->path.count+1)*sizeof(*y->path.items));if(!y->path.items)return MD_NOMEM;
    if(x->path.count)memcpy(y->path.items,x->path.items,x->path.count*sizeof(*y->path.items));
    y->path.count=x->path.count+1;y->path.items[x->path.count]=a->id;
    for(size_t i=0;i<a->delete_states.count;i++)remove_item(&y->s,a->delete_states.items[i]);
    for(size_t i=0;i<a->outputs.count;i++){
        const char *k=a->outputs.items[i];
        if(pref(k,"状態:"))e=add(&y->s,k);
        else if(pref(k,"残差:")){remove_item(&y->r,k);e=MD_OK;}
        else e=add(&y->n,k);
        if(e!=MD_OK)return e;
    }
    if((e=extend(&y->r,a->add_residuals))!=MD_OK)return e;
    y->cost=x->cost+a->cost;y->queued=true;return MD_OK;
}
static int order(const Search *a,const Search *b) {
    if(a->cost!=b->cost)return a->cost<b->cost?-1:1;
    if(a->path.count!=b->path.count)return a->path.count<b->path.count?-1:1;
    for(size_t i=0;i<a->path.count;i++){int n=strcmp(a->path.items[i],b->path.items[i]);if(n)return n;}
    return 0;
}
void md_plan_free(MdPlan *p){if(p){md_set_free(&p->actions);*p=(MdPlan){0};}}
MdStatus md_plan(MdStrings states,MdStrings residuals,MdStrings required_states,
    MdStrings available,MdStrings required_nodes,const MdActionSpec *specs,size_t count,
    size_t max_depth,size_t max_states,size_t max_cost,MdPlanConstraint constraint,void *ctx,MdPlan *out){
    if(!out)return MD_INVALID;
    *out=(MdPlan){0};
    if(!max_depth||max_depth>1000000||!max_states||max_states>1000000||max_cost>1000000||
       !validate_list(states,"状態:")||!validate_list(residuals,"残差:")||
       !validate_list(required_states,"状態:")||!validate_list(available,NULL)||!validate_list(required_nodes,NULL))return MD_INVALID;
    MdSet roots={0};MdPurposeRoute route={0};Search *seen=NULL;size_t used=0;MdStatus e;
    if((e=extend(&roots,required_states))!=MD_OK||(e=extend(&roots,residuals))!=MD_OK||
       (e=extend(&roots,required_nodes))!=MD_OK)goto finish;
    if((e=md_purpose_route(view(&roots),specs,count,&route))!=MD_OK)goto finish;
    if(max_states>SIZE_MAX/sizeof(*seen)){e=MD_NOMEM;goto finish;}
    seen=calloc(max_states,sizeof(*seen));if(!seen){e=MD_NOMEM;goto finish;}
    used=1;seen[0].queued=true;
    if((e=extend(&seen[0].s,states))!=MD_OK||(e=extend(&seen[0].r,residuals))!=MD_OK)goto finish;
    for(size_t i=0;i<available.count;i++)if(!pref(available.items[i],"状態:")&&!pref(available.items[i],"残差:"))
        if((e=add(&seen[0].n,available.items[i]))!=MD_OK)goto finish;
    while(out->explored<max_states){
        size_t best=SIZE_MAX;
        for(size_t i=0;i<used;i++)if(seen[i].queued&&(best==SIZE_MAX||order(&seen[i],&seen[best])<0))best=i;
        if(best==SIZE_MAX)break;
        Search x=seen[best];seen[best].queued=false;out->explored++;
        /* 後続候補が同じ状態を書き換えても現在の探索記録を保持する。 */
        x=(Search){0};
        if((e=extend(&x.s,view(&seen[best].s)))!=MD_OK||(e=extend(&x.r,view(&seen[best].r)))!=MD_OK||
           (e=extend(&x.n,view(&seen[best].n)))!=MD_OK){free_search(&x);goto finish;}
        x.cost=seen[best].cost;x.path.count=seen[best].path.count;
        if(x.path.count){x.path.items=malloc(x.path.count*sizeof(*x.path.items));if(!x.path.items){e=MD_NOMEM;free_search(&x);goto finish;}
            memcpy(x.path.items,seen[best].path.items,x.path.count*sizeof(*x.path.items));}
        if(goal_met(&x,required_states,required_nodes)){
            out->actions=x.path;x.path=(MdSet){0};out->cost=x.cost;out->truncated=false;free_search(&x);goto finish;
        }
        if(x.path.count>=max_depth){out->truncated=true;free_search(&x);continue;}
        for(size_t k=0;k<route.related.count;k++){
            const MdActionSpec *a=NULL;
            for(size_t i=0;i<count;i++)if(same(specs[i].id,route.related.items[k])){a=&specs[i];break;}
            if(!a||a->exploration||!ready(&x,a))continue;
            Search y;
            e=step(&x,a,&y);if(e!=MD_OK){free_search(&y);free_search(&x);goto finish;}
            if(same_state(&x,&y)||(constraint&&constraint(view(&y.s),ctx))){free_search(&y);continue;}
            if(y.cost>max_cost){out->truncated=true;free_search(&y);continue;}
            size_t old=SIZE_MAX;for(size_t i=0;i<used;i++)if(same_state(&seen[i],&y)){old=i;break;}
            if(old!=SIZE_MAX&&(seen[old].cost<y.cost||(seen[old].cost==y.cost&&seen[old].path.count<=y.path.count))){free_search(&y);continue;}
            if(old==SIZE_MAX){if(used>=max_states){out->truncated=true;free_search(&y);continue;}old=used++;}
            else free_search(&seen[old]);
            seen[old]=y;
        }
        free_search(&x);
    }
    for(size_t i=0;i<used;i++)if(seen[i].queued){out->truncated=true;break;}
finish:
    for(size_t i=0;i<used;i++)free_search(&seen[i]);
    free(seen);md_set_free(&roots);md_purpose_route_free(&route);
    if(e!=MD_OK)md_plan_free(out);
    return e;
}
