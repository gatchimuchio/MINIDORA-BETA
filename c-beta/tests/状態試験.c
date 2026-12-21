/* SPDX-License-Identifier: Apache-2.0 */
#include "駆動.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define TEXT(x) (MdText){(const unsigned char *)(x),sizeof(x)-1}
#define F(n,v) {TEXT(n),&(v),true}
#define STRUCT(n,fs) {.type=MD_STRUCTURE,.as.structure={TEXT(n),fs,sizeof(fs)/sizeof(*fs)}}
#define SEQ(t,vs) {.type=t,.as.sequence={vs,sizeof(vs)/sizeof(*vs)}}
/* Trust-boundary callbacks used only by native tests. */
typedef struct {const MdValue *op,*result;bool mutate;} CallbackContext;
typedef struct {const MdValue *value,*accepted;size_t acquisitions,verifications;} ObservationContext;
static MdStatus observe_value(const MdValue *s,const MdValue *q,void *ctx,const MdValue **out){
    (void)s;(void)q;ObservationContext *c=ctx;c->acquisitions++;*out=c->value;return MD_OK;
}
static MdStatus verify_value(const MdValue *q,const MdValue *v,void *ctx,const MdValue **out){
    (void)q;(void)v;ObservationContext *c=ctx;c->verifications++;*out=c->accepted;return MD_OK;
}
static MdStatus observe(const MdValue *s,const MdValue *target,void *ctx,const MdValue **out){
    (void)target;CallbackContext *c=ctx;
    if(c->mutate){MdValue *v=(MdValue *)s;v->type=MD_NULL;}
    *out=c->op;return MD_OK;
}
static MdStatus execute(const MdValue *s,const MdValue *target,void *ctx,const MdValue **out){
    (void)s;(void)target;*out=((CallbackContext *)ctx)->result;return MD_OK;
}
static MdStatus verify(const MdValue *s,const MdValue *target,void *ctx,const MdValue **out){
    (void)s;(void)target;*out=ctx;return MD_OK;
}
static const MdValue *field(const MdValue *v,const char *name){
    assert(v&&v->type==MD_STRUCTURE);
    size_t n=strlen(name);
    for(size_t i=0;i<v->as.structure.count;i++){
        MdField f=v->as.structure.fields[i];
        if(f.name.size==n&&!memcmp(f.name.data,name,n))return f.value;
    }
    return NULL;
}
static MdStatus supply(const MdValue *s,void *context,const MdNativeAction **out,size_t *count){
    (void)s;*out=context;*count=1;return MD_OK;
}
int main(void){
    MdValue empty={.type=MD_TUPLE}, set={.type=MD_SET}, nil={.type=MD_NULL},
        zero={.type=MD_INT,.as.text=TEXT("0")}, yes={.type=MD_BOOL,.as.boolean=true}, no={.type=MD_BOOL,.as.boolean=false},
        done={.type=MD_STRING,.as.text=TEXT("done")}, res={.type=MD_STRING,.as.text=TEXT("r")};
    const MdValue *ds[]={&done},*rs[]={&res};
    MdValue required=SEQ(MD_SET,ds),residual=SEQ(MD_SET,rs);
    MdField mf[]={F("正本",empty),F("旧版",empty),F("圧縮",empty),F("計画",nil)};
    MdValue memory=STRUCT("minidora.統合駆動_v2.記憶.HDS記憶",mf);
    MdField sf[]={F("目的",empty),F("要求状態",required),F("成立状態",set),F("残差",residual),
        F("成果",empty),F("主体状態",empty),F("版",zero),F("認識",empty),F("要求認識",set),
        F("依存",empty),F("仮説",empty),F("観測要求",empty),F("記憶",memory),
        F("枝",empty),F("草案",empty),F("形成関係",empty),F("再評価待ち",set),F("認識履歴",empty),
        F("検証票",empty),F("指示関係",nil)};
    MdValue before=STRUCT("minidora.HDS実行主体.HDS実行状態",sf);
    MdValue success={.type=MD_STRING,.as.text=TEXT("成立")};
    MdValue status={.type=MD_ENUM,.as.named={TEXT("minidora.HDS実行主体.HDS作用状態"),&success}};
    MdField af[]={F("状態",status),F("追加状態",required),F("削除状態",set),F("解消残差",residual),
        F("追加残差",set),F("成果",empty),F("主体状態差分",empty),F("認識更新",empty),F("認識削除",set),
        F("依存追加",empty),F("依存削除",empty),F("仮説更新",empty),F("観測要求追加",empty),F("記憶更新",nil),
        F("枝更新",empty),F("草案更新",empty),F("形成更新",empty),F("成果削除",set),F("検証依存",empty),F("検証票追加",empty),F("理由",empty),F("停止要求",no),F("阻害",nil),F("診断",nil)};
    MdValue operation=STRUCT("minidora.HDS実行主体.HDS作用結果",af);
    bool closed=true;char before_hash[65],after_hash[65],same_hash[65];
    assert(md_state_signature(&before,before_hash)==MD_OK);
    assert(md_state_closed(&before,&closed)==MD_OK&&!closed);
    MdStateUpdate update={0};
    assert(md_state_update(&before,&operation,&update)==MD_OK);
    assert(update.owner&&update.difference);
    assert(md_state_closed(update.state,&closed)==MD_OK&&closed);
    assert(md_state_node_valid(update.state,"状態:done",&closed)==MD_OK&&closed);
    assert(md_state_signature(update.state,after_hash)==MD_OK&&strcmp(before_hash,after_hash));
    assert(md_state_signature(&before,same_hash)==MD_OK&&!strcmp(before_hash,same_hash));
    md_state_update_free(&update);assert(!update.owner&&!update.state&&!update.difference);
    MdValue node={.type=MD_STRING,.as.text=TEXT("状態:done")},stale={.type=MD_STRING,.as.text=TEXT("stale")};
    const MdValue *pv[]={&node,&stale};MdValue proof=SEQ(MD_TUPLE,pv);
    const MdValue *ps[]={&proof};MdValue proofs=SEQ(MD_TUPLE,ps);
    af[18].value=&proofs;
    assert(md_state_update(&before,&operation,&update)==MD_INVALID&&!update.owner);
    af[18].value=&empty;
    MdValue aid={.type=MD_STRING,.as.text=TEXT("a")},bid={.type=MD_STRING,.as.text=TEXT("b")},
        input={.type=MD_STRING,.as.text=TEXT("input")};
    MdField ef[]={F("追加状態",set),F("削除状態",set),F("解消残差",set),F("追加残差",set),F("根拠経験数",zero)};
    MdValue effect=STRUCT("minidora.コア.効果.期待効果",ef);
    MdValue normal={.type=MD_STRING,.as.text=TEXT("通常")};
    MdField oa[]={F("作用ID",aid),F("作用定義ID",aid),F("作用入力署名",input),
        F("状態変更可能",yes),F("入力状態",set),F("出力状態",required),F("解消対象",residual),
        F("識別対象",empty),F("期待",effect),F("優先度",zero),F("資源負荷",zero),
        F("読取認識",empty),F("未確定読取",empty),F("読取成果",empty),F("読取ノード",empty),F("目的依存",empty),
        F("契約版",input),F("意味入力署名",input),F("種別",normal),F("生成ノード",empty),F("根拠",empty),F("必要権限",empty)};
    MdField ob[sizeof(oa)/sizeof(*oa)];memcpy(ob,oa,sizeof(oa));ob[0].value=&bid;ob[1].value=&bid;
    MdValue a=STRUCT("minidora.HDS実行主体.HDS作用機会",oa),
        b=STRUCT("minidora.HDS実行主体.HDS作用機会",ob);
    const MdValue *os[]={&b,&a};MdValue opportunities=SEQ(MD_TUPLE,os);
    size_t selected=SIZE_MAX;
    assert(md_state_select(&before,&opportunities,&empty,&empty,&selected)==MD_OK&&selected==1);
    MdField hf[]={F("作用ID",aid),F("作用入力署名",input)};
    MdValue hist=STRUCT("minidora.HDS実行主体.HDS作用記録",hf);
    const MdValue *hs[]={&hist};MdValue history=SEQ(MD_TUPLE,hs);
    assert(md_state_select(&before,&opportunities,&history,&empty,&selected)==MD_OK&&selected==0);
    assert(md_state_select(&before,&empty,&empty,&empty,&selected)==MD_OK&&selected==SIZE_MAX);
    /* 実行と状態帰還の分離、提供者の重複・容量・変異拒否。 */
    CallbackContext ctx={&a,&operation,false};
    MdNativeAction native={"a",NULL,observe,execute,&ctx},native2={"b",NULL,observe,execute,&ctx};
    MdOwnedValue opportunity={0},acted={0},recorded={0},goal={0};
    assert(md_acquire_opportunity(&before,&native,&opportunity)==MD_OK);
    assert(md_execute_action(&before,&native,opportunity.value,&acted)==MD_OK);
    assert(md_purpose_observe(&before,&nil,&empty,&goal)==MD_OK);
    assert(md_purpose_contract_signature(&before,same_hash)==MD_OK);
    MdValue contract={.type=MD_STRING,.as.text={(const unsigned char*)same_hash,64}},
        one={.type=MD_INT,.as.text=TEXT("1")};
    const MdValue *sc[]={&one,&one,&one};MdValue scale=SEQ(MD_TUPLE,sc);
    assert(md_action_record(&before,opportunity.value,acted.value,&nil,&contract,&empty,&scale,&set,&empty,&empty,&nil,1,&recorded)==MD_OK);
    assert(md_state_closed(recorded.value->as.sequence.items[0],&closed)==MD_OK&&closed);
    assert(md_state_closed(&before,&closed)==MD_OK&&!closed);
    MdOwnedValue experiences={0};
    assert(md_experience_record(&empty,4,opportunity.value,acted.value,recorded.value->as.sequence.items[1],&before,&experiences)==MD_OK);
    assert(experiences.value->as.sequence.count==1);
    md_owned_value_free(&experiences);md_owned_value_free(&goal);md_owned_value_free(&recorded);
    md_owned_value_free(&acted);md_owned_value_free(&opportunity);
    ctx.mutate=true;
    assert(md_acquire_opportunity(&before,&native,&opportunity)==MD_INVALID&&!opportunity.owner);
    assert(md_state_signature(&before,same_hash)==MD_OK&&!strcmp(before_hash,same_hash));
    ctx.mutate=false;
    MdNativeSupplier supplier={"s","v1",supply,&native2};MdNativeActions actions={0};
    assert(md_acquire_actions(&before,&native,1,&supplier,1,1,&actions)==MD_OK&&actions.count==2);
    md_native_actions_free(&actions);
    assert(md_acquire_actions(&before,&native,1,&supplier,1,0,&actions)==MD_OK&&actions.capacity_exhausted);
    md_native_actions_free(&actions);
    supplier.context=&native;
    assert(md_acquire_actions(&before,&native,1,&supplier,1,1,&actions)==MD_INVALID&&!actions.actions);
    MdNativeVerifier verifiers[]={{"v1","v",verify,&yes},{"v2","v",verify,&no}};
    MdOwnedValue rejected={0};
    assert(md_verify_group(&before,&nil,verifiers,2,&rejected)==MD_OK&&rejected.value->as.sequence.count==1);
    md_owned_value_free(&rejected);
    /* 通常循環: native action→計画→選択→実行→射影→帰還→終端。 */
    MdField specf[]={F("作用ID",aid),F("入力状態",set),F("追加状態",required),
        F("削除状態",set),F("解消残差",residual),F("追加残差",set),F("読取認識",empty),
        F("必要権限",empty),F("資源負荷",zero),F("版",input),F("純粋",yes),
        F("読取成果",empty),F("生成成果",empty),F("読取ノード",empty),F("生成ノード",empty),
        F("目的依存",empty),F("契約完全",yes),F("探索",nil),F("指示対応",nil),F("観測入力",empty),F("観測専用",no)};
    MdValue spec=STRUCT("minidora.統合駆動_v2.計画.HDS作用仕様",specf),
        eight={.type=MD_INT,.as.text=TEXT("8")},sixtyfour={.type=MD_INT,.as.text=TEXT("64")};
    MdField policyf[]={F("自動形成",no),F("初期作用予算",eight),F("予算増分",eight),
        F("最大資源",sixtyfour),F("最大内部生成",eight),F("最大機会検討",sixtyfour),
        F("探索深さ",eight),F("最大探索状態",sixtyfour),F("禁止作用",empty),F("許可権限",empty),
        F("最大観測要求",eight),F("参照再利用回数",eight),F("大域間隔",eight),F("圧縮開始文字数",sixtyfour),F("圧縮最大文字数",sixtyfour)};
    MdValue policy=STRUCT("minidora.統合駆動_v2.政策.HDS運用政策",policyf);
    native.spec=&spec;
    MdOwnedValue run={0};
    assert(md_run_cycle(&before,&native,1,NULL,0,&policy,&empty,&empty,&empty,4,8,NULL,NULL,&run)==MD_OK);
    const MdValue *result=run.value->as.sequence.items[0],*terminus=field(result,"終端");
    assert(terminus&&terminus->type==MD_ENUM&&terminus->as.named.value->as.text.size==6&&
        !memcmp(terminus->as.named.value->as.text.data,"COMMIT",6));
    assert(field(result,"履歴")->as.sequence.count==1);
    assert(md_state_closed(field(result,"状態"),&closed)==MD_OK&&closed);
    assert(run.value->as.sequence.items[1]->as.sequence.count==1);
    assert(md_state_closed(&before,&closed)==MD_OK&&!closed);
    md_owned_value_free(&run);
    policyf[0].value=&yes;
    assert(md_run_cycle(&before,&native,1,NULL,0,&policy,&empty,&empty,&empty,4,8,NULL,NULL,&run)==MD_UNSUPPORTED&&!run.owner);
    policyf[0].value=&no;
    /* C-only natural residual -> observation request -> source acquisition ->
     * confirmed recognition -> final validation. No Python callbacks. */
    MdValue shortage_text={.type=MD_STRING,.as.text=TEXT("装置の状態が不明")};
    const MdValue *ur[]={&shortage_text};MdValue shortage=SEQ(MD_SET,ur);
    sf[1].value=&set;sf[3].value=&shortage;
    MdValue sourceid={.type=MD_STRING,.as.text=TEXT("source")},v1={.type=MD_STRING,.as.text=TEXT("v1")},
        body={.type=MD_STRING,.as.text=TEXT("装置の状態: 検査済み")},source_name={.type=MD_STRING,.as.text=TEXT("inspection")},
        unspecified={.type=MD_STRING,.as.text=TEXT("未指定")},all={.type=MD_STRING,.as.text=TEXT("全体")},
        sourcekind={.type=MD_STRING,.as.text=TEXT("外部資料")},target={.type=MD_STRING,.as.text=TEXT("装置")},
        relation={.type=MD_STRING,.as.text=TEXT("状態")};
    char digest[65];assert(md_sha256(body.as.text.data,body.as.text.size,digest)==MD_OK);
    MdValue content_sig={.type=MD_STRING,.as.text={(const unsigned char*)digest,64}};
    MdField docf[]={F("ID",sourceid),F("版",v1),F("本文",body),F("出所",source_name),F("時点",unspecified),F("語彙",empty)};
    MdValue doc=STRUCT("minidora.統合駆動_v2.記憶.HDS資料",docf);
    MdField srcf[]={F("資料ID",sourceid),F("版",v1),F("内容署名",content_sig),F("範囲",all),F("取得時点",unspecified),F("種別",sourcekind)};
    MdValue source=STRUCT("minidora.統合駆動_v2.認識.HDS出典",srcf);
    const MdValue *docv[]={&doc},*srcv[]={&source};MdValue dt=SEQ(MD_TUPLE,docv),st=SEQ(MD_TUPLE,srcv);
    MdField obsf[]={F("値",yes),F("出典群",st),F("対象",target),F("関係",relation),F("範囲",unspecified),F("時点",unspecified),F("資料群",dt)};
    MdValue obs=STRUCT("minidora.統合駆動_v2.観測.HDS観測値",obsf);
    ObservationContext oc={&obs,&yes,0,0};
    MdNativeObserver observer={"inspection","v1","v1","計算",1,NULL,0,observe_value,verify_value,&oc};
    MdNativeVerifier final_verifier={"final","v1",verify,&yes};
    MdCycleExtensions extensions={&observer,1,NULL,0,&final_verifier,1};
    assert(md_run_cycle_ex(&before,NULL,0,NULL,0,&policy,&empty,&empty,&empty,4,8,NULL,NULL,&extensions,&run)==MD_OK);
    assert(oc.acquisitions==1&&oc.verifications==1);
    result=run.value->as.sequence.items[0];terminus=field(result,"終端");
    assert(terminus->as.named.value->as.text.size==6&&!memcmp(terminus->as.named.value->as.text.data,"COMMIT",6));
    assert(field(result,"履歴")->as.sequence.count==3);
    assert(field(field(result,"状態"),"認識")->as.sequence.count==1);
    assert(field(field(field(result,"状態"),"記憶"),"正本")->as.sequence.count==1);
    assert(md_state_closed(field(result,"状態"),&closed)==MD_OK&&closed);
    assert(md_state_closed(&before,&closed)==MD_OK&&!closed);
    md_owned_value_free(&run);
    sf[1].value=&required;sf[3].value=&residual;
    /* 指示閉包: 元の要求達成だけでは採用不可。実ノードと期待値を検査する。 */
    MdValue cid={.type=MD_STRING,.as.text=TEXT("c")},coordid={.type=MD_STRING,.as.text=TEXT("coord")},
        criterion={.type=MD_STRING,.as.text=TEXT("一致")},stage={.type=MD_STRING,.as.text=TEXT("達成")},
        conditionnode={.type=MD_STRING,.as.text=TEXT("状態:done")},
        coordstatus={.type=MD_STRING,.as.text=TEXT("確定値")},
        blockedstatus={.type=MD_STRING,.as.text=TEXT("留保")};
    MdValue coordinate_state={.type=MD_ENUM,.as.named={TEXT("minidora.コア.指示関係.座標状態"),&coordstatus}};
    MdField cf[]={F("ID",coordid),F("状態",coordinate_state)};
    MdValue coordinate=STRUCT("minidora.コア.指示関係.HDS指示座標",cf);
    MdField condf[]={F("ID",cid),F("座標ID",coordid),F("ノード",conditionnode),F("判定",criterion),
        F("期待値",yes),F("段階",stage),F("参照座標",empty)};
    MdValue cond=STRUCT("minidora.コア.指示関係.HDS指示条件",condf);
    const MdValue *coords[]={&coordinate},*conds[]={&cond};
    MdValue coordinates=SEQ(MD_TUPLE,coords),conditions=SEQ(MD_TUPLE,conds);
    MdField df[]={F("座標",coordinates),F("条件",conditions),F("帰還先",empty),F("要接続座標",empty),F("作用対応",empty)};
    MdValue direction=STRUCT("minidora.コア.指示関係.HDS指示関係",df);
    sf[2].value=&required;sf[3].value=&set;sf[19].value=&direction;
    assert(md_state_closed(&before,&closed)==MD_OK&&closed);
    assert(md_purpose_node_valid(&before,"指示条件:c",&closed)==MD_OK&&closed);
    assert(md_purpose_node_signature(&before,"指示条件:c",same_hash)==MD_OK);
    assert(md_purpose_contract_signature(&before,same_hash)==MD_OK);
    coordinate_state.as.named.value=&blockedstatus;
    assert(md_state_closed(&before,&closed)==MD_OK&&!closed);
    assert(md_purpose_node_valid(&before,"指示条件:c",&closed)==MD_OK&&!closed);
    puts("C17 state update, evidence, goal, directive, selection and native cycle tests passed");
}
