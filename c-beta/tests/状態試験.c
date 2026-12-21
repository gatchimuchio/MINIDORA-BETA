/* SPDX-License-Identifier: Apache-2.0 */
#include "状態.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define TEXT(x) (MdText){(const unsigned char *)(x),sizeof(x)-1}
#define F(n,v) {TEXT(n),&(v),true}
#define STRUCT(n,fs) {.type=MD_STRUCTURE,.as.structure={TEXT(n),fs,sizeof(fs)/sizeof(*fs)}}
#define SEQ(t,vs) {.type=t,.as.sequence={vs,sizeof(vs)/sizeof(*vs)}}
int main(void){
    MdValue empty={.type=MD_TUPLE}, set={.type=MD_SET}, nil={.type=MD_NULL},
        zero={.type=MD_INT,.as.text=TEXT("0")}, yes={.type=MD_BOOL,.as.boolean=true},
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
        F("枝更新",empty),F("草案更新",empty),F("形成更新",empty),F("成果削除",set),F("検証依存",empty),F("検証票追加",empty)};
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
    MdField ef[]={F("追加状態",set),F("解消残差",set)};
    MdValue effect=STRUCT("minidora.コア.効果.期待効果",ef);
    MdField oa[]={F("作用ID",aid),F("作用定義ID",aid),F("作用入力署名",input),
        F("状態変更可能",yes),F("入力状態",set),F("出力状態",required),F("解消対象",residual),
        F("識別対象",empty),F("期待",effect),F("優先度",zero),F("資源負荷",zero)};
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
    puts("C17 state update, evidence, goal, directive and selection tests passed");
}
