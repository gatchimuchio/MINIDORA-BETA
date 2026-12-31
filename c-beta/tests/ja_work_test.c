/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_ja_work.h"
#include <assert.h>
static size_t total,passed;
static void check(bool ok,const char*label){total++;if(ok)passed++;else fprintf(stderr,"FAIL: %s\n",label);}
static bool direct(const char*q,bool complete,const char*a,const char*b){
 JwAnswer x={0};bool ok=ja_work_construct(q,&x)&&x.recognized&&x.complete==complete;
 if(complete)ok=ok&&x.text&&x.proof&&(!a||strstr(x.text,a))&&(!b||strstr(x.text,b));
 else ok=ok&&!x.text&&!x.proof;
 if(!ok)fprintf(stderr,"%s => %s\n",q,x.text?x.text:"なし");
 ja_work_free(&x);return ok;
}
static void ordinary(const char*q,bool resolved,const char*want){
 const MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
 MdChat*c=md_chat_open(&cfg);assert(c);MdChatReply r={0};
 bool ok=md_chat_turn(c,q,&r)&&r.resolved==resolved&&r.decision_actions&&r.web_searches==0&&(!want||strstr(r.text,want));
 if(!ok)fprintf(stderr,"%s => [%d] %s\n",q,r.resolved,r.text?r.text:"なし");
 check(ok,"ordinary");md_chat_reply_free(&r);md_chat_close(c);
}
int main(void){
 char q[4096],e[200];const char* schedule="次の工程のクリティカルパスを計算して：\n";
 const char* trace="次の要求と試験結果の追跡表を作成して：\n";
 const char* argument="次の議論の支持と反証を構造化して：\n";
 const char* compare="次の選択肢を重み付き評価して：\n";
 const char* resource="次の資源配分の不足を計算して：\n";
 const char* responsibility="次の作業の責任分担表を作成して：\n";
 const char* cover="次の候補の最小被覆を計算して：\n";
 const char* network="次のネットワークの最大流量を計算して：\n";
 const char* state="次の状態遷移を検証して：\n";
 for(unsigned i=1;i<=32;i++){
  snprintf(q,sizeof q,"%s作業|A|%u|設計\n作業|B|2|検査\n作業|C|%u|準備\n作業|D|1|受入\n依存|A|B\n依存|C|D\n依存|B|D",schedule,i,i);
  snprintf(e,sizeof e,"最短完了：%u 日",i+3);check(direct(q,true,e,"B | 検査"),"schedule");
  snprintf(q,sizeof q,"%s資源|部品|個|%u\n消費|部品|%u|個\n供給|部品|4|個",resource,i,i+2);
  check(direct(q,true,"最大不足2 個","終了残量2"),"resource");
  snprintf(q,sizeof q,"%s基準|価格|1|最小|0|%u\n基準|精度|1|最大|0|%u\n案|A\n案|B\n評価|A|価格|0\n評価|A|精度|%u\n評価|B|価格|%u\n評価|B|精度|0",compare,i,i,i,i);
  check(direct(q,true,"1位：A（A） 100点","2位：B（B） 0点"),"compare");
  snprintf(q,sizeof q,"%s始点|入口\n終点|出口\n流路|入口|A|%u\n流路|入口|B|%u\n流路|A|出口|%u\n流路|B|出口|%u",network,i,i,i,i+1);
  snprintf(e,sizeof e,"最大流量：%u",i*2);check(direct(q,true,e,"最小切断容量"),"network");
  snprintf(q,sizeof q,"%s要求|A\n要求|B\n候補|一|%u\n候補|二|%u\n候補|両方|%u\n被覆|一|A\n被覆|二|B\n被覆|両方|A\n被覆|両方|B",cover,i,i,i+1);
  snprintf(e,sizeof e,"最小費用：%u",i+1);check(direct(q,true,e,"選択例： 両方"),"cover");
  snprintf(q,sizeof q,"%s要求|R%u|点検\n要求|S%u|承認\n試験|T%u|R%u|合格|ログ%u\n試験|U%u|S%u|不合格|記録%u",trace,i,i,i,i,i,i,i,i);
  check(direct(q,true,"記載試験合格=1、不適合=1","全要求の合格は成立していません"),"trace");
  snprintf(q,sizeof q,"%s主張|C%u|論点\n根拠|E%u|根拠文\n根拠|F%u|反例\n支持|E%u|C%u\n反証|F%u|C%u",argument,i,i,i,i,i,i,i);
  check(direct(q,true,"支持と反証が併存","支持・反証併存=1"),"argument");
  snprintf(q,sizeof q,"%s作業|W%u\n人員|A%u\n人員|B%u\n分担|W%u|A%u|実行\n分担|W%u|B%u|承認",responsibility,i,i,i,i,i,i,i);
  check(direct(q,true,"必要責任欠落=0","承認責任の多重指定=0"),"responsibility");
  snprintf(q,sizeof q,"%s状態|A%u\n状態|B%u\n状態|C%u\n初期|A%u\n終端|B%u\n遷移|A%u|点検|B%u\n実行|点検",state,i,i,i,i,i,i,i);
  snprintf(e,sizeof e,"最終状態：B%u（終端）",i);check(direct(q,true,e,"到達不能"),"state");
 }
 const char*path="次の経路の最短距離を計算して：\n";
 const char*match="次の人員と作業の最大割当を計算して：\n";
 const char*knapsack="次の候補を容量内で最適選択して：\n";
 const char*linear="次の連立一次方程式を解いて：\n";
 const char*probability="次の仮説の事後確率を計算して：\n";
 const char*regression="次の観測点の線形回帰を計算して：\n";
 for(unsigned i=1;i<=32;i++){
  snprintf(q,sizeof q,"%s始点|A\n終点|C\n経路|A|B|%u\n経路|B|C|%u\n経路|A|C|%u",path,i,i,i*2+1);
  snprintf(e,sizeof e,"経路重みの最小値：%u",i*2);check(direct(q,true,e,"A → B → C"),"shortest path");
  snprintf(q,sizeof q,"%s人員|A%u\n人員|B%u\n作業|X\n作業|Y\n適合|A%u|X\n適合|A%u|Y\n適合|B%u|X",match,i,i,i,i,i);
  check(direct(q,true,"最大割当数：2","未割当作業：0"),"augmenting matching");
  snprintf(q,sizeof q,"%s容量|%u\n候補|A|%u|6\n候補|B|%u|5\n候補|C|%u|5",knapsack,2*i,2*i,i,i);
  check(direct(q,true,"最大価値：10","選択例： B C"),"knapsack");
  snprintf(q,sizeof q,"%s変数|x|y\n式|1|1|%u\n式|2|-1|%u",linear,i+2,2*i-2);
  snprintf(e,sizeof e,"x = %u",i);check(direct(q,true,e,"y = 2"),"linear solve");
  snprintf(q,sizeof q,"%s仮定|排他的かつ網羅的\n観測|信号%u\n仮説|A|0.25|0.9\n仮説|B|0.75|0.1",probability,i);
  check(direct(q,true,"A：0.75","B：0.25"),"Bayes");
  snprintf(q,sizeof q,"%s観測|1|%u\n観測|2|%u\n観測|3|%u\n予測|4",regression,i+2,i+4,i+6);
  snprintf(e,sizeof e,"x=4 の予測値：%u",i+8);check(direct(q,true,"傾き：2",e),"regression");
 }
 snprintf(q,sizeof q,"%s始点|A\n終点|B\n経路|B|A|2",path);check(direct(q,true,"到達可能な経路はありません",NULL),"directed no path");
 snprintf(q,sizeof q,"%s容量|1\n候補|A|0|5\n候補|B|1|7",knapsack);check(direct(q,true,"最大価値：12","選択例： A B"),"zero weight");
 snprintf(q,sizeof q,"%s変数|x|y\n式|1|1|2\n式|2|2|4",linear);check(direct(q,true,"一意解を確定できません",NULL),"rank deficient");
 snprintf(q,sizeof q,"%s変数|x|y\n式|1|1|2\n式|2|2|5",linear);check(direct(q,true,"解なし",NULL),"inconsistent linear");
 snprintf(q,sizeof q,"%s仮説|A|0.25|0.9\n仮説|B|0.75|0.1",probability);check(direct(q,false,NULL,NULL),"missing partition");
 snprintf(q,sizeof q,"%s観測|2|1\n観測|2|3",regression);check(direct(q,false,NULL,NULL),"nonidentifiable slope");
 ordinary("次の経路の最小費用を計算して：\n始点|A\n終点|B\n経路|A|B|4",true,"経路重みの最小値：4");
 ordinary("次の人員と作業の最大割当を計算して：\n人員|青\n作業|検査\n適合|青|検査",true,"最大割当数：1");
 ordinary("次の候補を容量内で最適選択して：\n容量|3\n候補|A|3|9",true,"最大価値：9");
 ordinary("次の連立一次方程式を解いて：\n変数|x|y\n式|1|1|5\n式|1|-1|1",true,"x = 3");
 ordinary("次の仮説の事後確率を計算して：\n仮定|排他的かつ網羅的\n仮説|A|0.25|0.9\n仮説|B|0.75|0.1",true,"A：0.75");
 ordinary("次の観測点の線形回帰を計算して：\n観測|1|2\n観測|2|4\n観測|3|6",true,"傾き：2");
 snprintf(q,sizeof q,"%s作業|A|2\n作業|B|3\n依存|A|B\n依存|B|A",schedule);check(direct(q,true,"循環",NULL),"cycle");
 snprintf(q,sizeof q,"%s作業|A|2\n依存|A|U",schedule);check(direct(q,false,NULL,NULL),"unknown predecessor");
 snprintf(q,sizeof q,"%s要求|R|検査\n試験|T|R|合格|-",trace);check(direct(q,false,NULL,NULL),"missing pass evidence");
 snprintf(q,sizeof q,"%s要求|R|「a|b」\n試験|T|R|保留|確認中",trace);check(direct(q,true,"「a|b」","保留=1"),"quoted pipe");
 snprintf(q,sizeof q,"%s主張|A|主張\n主張|B|前提\n支持|B|A\n支持|A|B",argument);check(direct(q,true,"循環関係に含まれる主張=2",NULL),"circular argument");
 snprintf(q,sizeof q,"%s資源|A|kg|2\n消費|A|1|g",resource);check(direct(q,false,NULL,NULL),"unit mismatch");
 snprintf(q,sizeof q,"%s基準|A|1|最大|0|10\n案|B\n評価|B|A|5\n評価|B|A|6",compare);check(direct(q,false,NULL,NULL),"competing assessment");
 snprintf(q,sizeof q,"%s要求|A\n要求|B\n候補|X|3\n被覆|X|A",cover);check(direct(q,true,"未被覆要求： B",NULL),"infeasible cover");
 snprintf(q,sizeof q,"%s始点|A\n終点|C\n流路|B|C|5",network);check(direct(q,true,"最大流量：0",NULL),"disconnected flow");
 snprintf(q,sizeof q,"%s状態|A\n状態|B\n状態|C\n初期|A\n遷移|A|x|B\n遷移|A|x|C\n実行|x",state);check(direct(q,true,"非決定的","単一経路として実行しません"),"nondeterministic state");
 snprintf(q,sizeof q,"%s作業|A\n人員|田中\n人員|森\n分担|A|田中|承認\n分担|A|森|承認",responsibility);check(direct(q,true,"必要責任欠落=1","多重指定=1"),"responsibility conflict");
 ordinary("次の工程のクリティカルパスを計算して：\n作業|A|2\n作業|B|3\n依存|A|B",true,"最短完了：5 日");
 ordinary("次の要求と実績の適合表を作成して：\n要求|R|動作\n試験|T|R|合格|ログ",true,"記載試験合格=1");
 ordinary("次の議論の支持と反証を構造化して：\n主張|A|主張\n根拠|B|根拠\n支持|B|A",true,"支持：B");
 ordinary("次の選択肢を重み付き評価して：\n基準|精度|1|最大|0|10\n案|A\n評価|A|精度|5",true,"50点");
 ordinary("次の資源配分の不足を計算して：\n資源|板|個|3\n消費|板|4|個",true,"最大不足1");
 ordinary("次の作業の責任分担表を作成して：\n作業|A\n人員|森\n分担|A|森|実行",true,"必要責任欠落=1");
 ordinary("次の候補の最小被覆を計算して：\n要求|A\n候補|B|7\n被覆|B|A",true,"最小費用：7");
 ordinary("次のネットワークの最大流量を計算して：\n始点|A\n終点|B\n流路|A|B|12",true,"最大流量：12");
 ordinary("次の状態遷移を検証して：\n状態|A\n状態|B\n初期|A\n終端|B\n遷移|A|開始|B\n実行|開始",true,"最終状態：B");
 ordinary("次の工程のクリティカルパスを計算して：\n作業|A|2\n依存|A|B",false,"保留");
 JwAnswer a={0};check(ja_work_construct("今日の話をしよう。",&a)&&!a.recognized,"unowned");ja_work_free(&a);
 printf("Japanese structured work %zu/%zu\n",passed,total);return total==passed?0:1;
}
