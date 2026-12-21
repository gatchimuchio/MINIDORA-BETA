/* SPDX-License-Identifier: Apache-2.0
 * Application-neutral wrapper of the actual Python-derived C normal actor.
 * No language parsing, retrieval, rendering or prompt-answer pairs here. */
#include "判断.h"
typedef struct {V **ids,**values;size_t count;V *accepted,*denied;} DecisionProvider;
static MdStatus decision_acquire(V *state,V *request,void *context,V **out){
    (void)state;DecisionProvider *p=context;Arena a={0};
    V *id=get(&a,request,"ID");*out=NULL;
    for(size_t i=0;i<p->count;i++)if(streqv(p->ids[i],id)){*out=p->values[i];break;}
    MdStatus e=a.status;clear(&a);return *out?e:MD_INVALID;
}
static MdStatus decision_verify(V *request,V *value,void *context,V **out){
    DecisionProvider *p=context;Arena a={0};*out=p->denied;
    V *id=get(&a,request,"ID");
    /* Only the actually registered values/documents for this coordinate pass;
     * the normal observation action separately checks source hashes/version. */
    for(size_t i=0;i<p->count;i++)if(streqv(p->ids[i],id)){
        Vec candidates=vec(&a,p->values[i]);
        for(size_t j=0;j<candidates.n;j++)if(equal(&a,value,candidates.items[j])){*out=p->accepted;break;}
    }
    MdStatus e=a.status;clear(&a);return e;
}
static V *decision_state(Arena *a,Vec rec,Vec ids){
    V *empty=empty_tuple(a),*set=empty_set(a),*nil=nullv(a);
    const char *mk[]={"正本","旧版","圧縮","計画"};
    V *memory=record(a,"minidora.統合駆動_v2.記憶.HDS記憶",4,mk,(V*[]){empty,empty,empty,nil});
    const char *keys[]={"目的","要求状態","成立状態","残差","成果","主体状態","版","認識","要求認識","依存","仮説","観測要求",
        "記憶","枝","草案","形成関係","再評価待ち","認識履歴","検証票","指示関係"};
    return record(a,"minidora.HDS実行主体.HDS実行状態",20,keys,(V*[]){TUP(a,string(a,"要求された意味座標を証拠により評価")),
      set,set,set,empty,empty,uintv(a,0),sequence(a,MD_TUPLE,rec),strings(a,ids,MD_SET),empty,empty,empty,memory,empty,empty,empty,set,empty,empty,nil});
}
static V *decision_policy(Arena *a){
    V *empty=empty_tuple(a);
    const char *keys[]={"最大資源","初期作用予算","予算増分","大域間隔","探索深さ","最大探索状態","最大内部生成","最大観測要求",
        "参照再利用回数","禁止作用","許可権限","圧縮開始文字数","圧縮最大文字数","自動形成","版","最大機会検討"};
    return record(a,"minidora.統合駆動_v2.政策.HDS運用政策",16,keys,(V*[]){
        uintv(a,128),uintv(a,16),uintv(a,16),uintv(a,3),uintv(a,12),uintv(a,256),uintv(a,128),uintv(a,32),uintv(a,3),
        empty,empty,uintv(a,1000000),uintv(a,512),boolean(a,false),string(a,"HDS運用政策-v3"),uintv(a,4096)});
}
static bool decision_input(const char *s,size_t max){return s&&*s&&strlen(s)<=max;}
static V *decision_candidate(Arena *a,V *target,V *relation,V *scope,V *time,const MdDecisionEvidence *e){
    if(!decision_input(e->value,8192)||!decision_input(e->origin,2048)||!decision_input(e->document,8192)||!decision_input(e->version,128)){
        bad(a);return NULL;
    }
    V *body=string(a,e->document),*origin=string(a,e->origin),*version=string(a,e->version);
    V *id=join_strings(a,string(a,"doc:"),"",sig(a,TUP(a,origin,version,body)));
    const char *dk[]={"ID","版","本文","出所","時点","語彙"};
    Vec words={0};add(a,&words,target);add(a,&words,relation);
    V *doc=record(a,"minidora.統合駆動_v2.記憶.HDS資料",6,dk,(V*[]){id,version,body,origin,time,strings(a,words,MD_TUPLE)});
    const char *vk[]={"値","出典群","対象","関係","範囲","時点","資料群"};
    return record(a,"minidora.統合駆動_v2.観測.HDS観測値",7,vk,(V*[]){
        string(a,e->value),TUP(a,document_source(a,doc)),target,relation,scope,time,TUP(a,doc)});
}
static char *decision_strdup(V *v){
    if(!v||v->type!=MD_STRING||v->as.text.size==SIZE_MAX)return NULL;
    char *p=malloc(v->as.text.size+1);if(p){memcpy(p,v->as.text.data,v->as.text.size);p[v->as.text.size]=0;}return p;
}
void md_decision_result_free(MdDecisionResult *r){
    if(!r)return;
    for(size_t i=0;i<r->count;i++){
        for(size_t j=0;j<r->items[i].value_count;j++)free(r->items[i].values[j]);
        for(size_t j=0;j<r->items[i].origin_count;j++)free(r->items[i].origins[j]);
        free(r->items[i].values);free(r->items[i].origins);
    }
    free(r->items);free(r->stop_reason);*r=(MdDecisionResult){0};
}
void md_decision_session_free(MdDecisionSession *s){if(s)md_owned_value_free(&s->prior);}
static bool decision_strings(Vec v,char ***out,size_t *count){
    *out=NULL;*count=0;if(!v.n)return true;
    char **p=calloc(v.n,sizeof(*p));if(!p)return false;*out=p;
    for(size_t i=0;i<v.n;i++){p[i]=decision_strdup(v.items[i]);if(!p[i])return false;(*count)++;}
    return true;
}
MdStatus md_decide(MdDecisionSession *session,const MdDecisionQuery *q,size_t n,MdDecisionResult *out){
    if(!out)return MD_INVALID;
    *out=(MdDecisionResult){0};if(!session||!q||!n||n>16)return MD_INVALID;
    Arena a={0};Vec rec={0},ids0={0};DecisionProvider provider={alloc(&a,n,sizeof(V*)),alloc(&a,n,sizeof(V*)),n,boolean(&a,true),boolean(&a,false)};
    V *nil=nullv(&a),*empty=empty_tuple(&a),*unspecified=string(&a,"未指定");
    for(size_t i=0;i<n&&a.status==MD_OK;i++){
        if(!decision_input(q[i].subject,1024)||!decision_input(q[i].relation,1024)||!strcmp(q[i].subject,q[i].relation)||
           q[i].evidence_count>32||(q[i].evidence_count&&!q[i].evidence)){bad(&a);break;}
        V *target=string(&a,q[i].subject),*relation=string(&a,q[i].relation),
          *scope=q[i].scope?string(&a,q[i].scope):unspecified,*time=q[i].time?string(&a,q[i].time):unspecified;
        V *key=sig(&a,TUP(&a,target,relation,scope,time)),*id=join_strings(&a,string(&a,"query:"),"",key);
        if(contains(ids0,id)){bad(&a);break;}
        push(&a,&ids0,id);provider.ids[i]=id;
        push(&a,&rec,make_recognition(&a,id,target,relation,nil,"未観測",empty,empty,scope,time,string(&a,""),uintv(&a,0)));
        Vec candidates={0};for(size_t j=0;j<q[i].evidence_count&&a.status==MD_OK;j++)push(&a,&candidates,decision_candidate(&a,target,relation,scope,time,&q[i].evidence[j]));
        provider.values[i]=sequence(&a,MD_TUPLE,candidates);
    }
    if(a.status!=MD_OK){MdStatus e=a.status;clear(&a);return e;}
    V *initial=decision_state(&a,rec,ids0),*policy=decision_policy(&a),
        *local=session->prior.value?at(&a,session->prior.value,1):empty,*paths=session->prior.value?at(&a,session->prior.value,2):empty;
    MdNativeObserver observer={"decision-evidence","v1","v1","参照",1,NULL,0,decision_acquire,decision_verify,&provider};
    MdCycleExtensions extensions={&observer,1,NULL,0,NULL,0};MdOwnedValue run={0};
    MdStatus e=a.status==MD_OK?md_run_cycle_ex(initial,NULL,0,NULL,0,policy,empty,local,paths,64,64,NULL,NULL,&extensions,&run):a.status;
    if(e!=MD_OK){clear(&a);return e;}
    V *res=at(&a,run.value,0),*final_state=get(&a,res,"状態");Vec rows=group(&a,final_state,"認識"),docs=group(&a,get(&a,final_state,"記憶"),"正本");
    out->items=calloc(n,sizeof(*out->items));if(!out->items){e=MD_NOMEM;goto fail;}
    out->count=n;out->closed=enum_eq(get(&a,res,"終端"),"COMMIT");out->actions=group(&a,res,"履歴").n;
    out->stop_reason=decision_strdup(get(&a,res,"停止種別")->as.named.value);if(!out->stop_reason){e=MD_NOMEM;goto fail;}
    for(size_t i=0;i<n&&a.status==MD_OK;i++){
        V *x=find(&a,rows,provider.ids[i],false);MdDecisionItem *it=&out->items[i];Vec values={0},origins={0};
        if(!x)continue;
        if(rec_valid(&a,final_state,provider.ids[i],false)){it->kind=MD_DECISION_CONFIRMED;push(&a,&values,get(&a,x,"値"));}
        else if(enum_eq(get(&a,x,"区分"),"競合")){it->kind=MD_DECISION_CONFLICT;values=group(&a,x,"値");}
        if(it->kind!=MD_DECISION_UNKNOWN){
            Vec roots=group(&a,x,"根拠");
            for(size_t j=0;j<roots.n;j++){V *d=find(&a,docs,get(&a,roots.items[j],"資料ID"),false);if(d)add(&a,&origins,get(&a,d,"出所"));}
            if(!decision_strings(values,&it->values,&it->value_count)||!decision_strings(origins,&it->origins,&it->origin_count)){e=MD_NOMEM;goto fail;}
        }
    }
    if(a.status!=MD_OK){e=a.status;goto fail;}
    md_owned_value_free(&session->prior);session->prior=run;clear(&a);return MD_OK;
fail:
    md_decision_result_free(out);md_owned_value_free(&run);clear(&a);return e;
}
