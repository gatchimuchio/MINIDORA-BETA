/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_ja_table.h"
static size_t passed,failed;
static void expect(const char*b,const char*q,const char*w){
    Evidence e={0};bool p=false;
    bool ok=reading_ja_table_coordinates(NULL,b,NULL,q,&e,&p);
    bool good=ok&&!p&&(w?(e.n==1&&!strcmp(e.e[0].value,w)&&strstr(b,e.e[0].document)!=NULL):!e.n);
    if(good)passed++;
    else{failed++;fprintf(stderr,"FAIL [%s] / [%s] -> [%s] expected [%s]\n",b,q,e.n?e.e[0].value:"none",w?w:"none");}
    evidence_free(&e);
}
#define V(b,q,w) expect(b,q,w)
#define N(b,q) expect(b,q,NULL)
static void scope(const char*b,const char*q,bool explicit,bool implicit){
    bool e=reading_ja_table_scope(q),i=reading_ja_table_source_scope(b,q);
    if(e==explicit&&i==implicit)passed++;else{failed++;fprintf(stderr,"FAIL scope %s %d/%d expected %d/%d\n",q,e,i,explicit,implicit);}
}
static void ordinary(MdChat*c,const char*body,const char*q,const char*w){
    char input[8192];int len=body?snprintf(input,sizeof input,"資料：%s\n質問：%s",body,q):snprintf(input,sizeof input,"%s",q);
    MdChatReply reply={0};bool ok=len>0&&(size_t)len<sizeof input&&md_chat_turn(c,input,&reply)&&reply.decision_actions&&!reply.web_searches&&reply.resolved==(w!=NULL)&&(!w||(reply.text&&strstr(reply.text,w)));
    if(ok)passed++;else{failed++;fprintf(stderr,"FAIL ordinary [%s] -> [%s/%d] expected [%s]\n",q,reply.text?reply.text:"none",reply.resolved,w?w:"unresolved");}
    md_chat_reply_free(&reply);
}
int main(void){
    const char*b="ID,地域,商品,数量（個）,売上（円）,承認\n01,東,袋,2,200,はい\n02,西,箱,3,300,いいえ\n03,東,箱,5,500,真\n04,北,袋,8,800,偽\n";
    V(b,"表の行数は何行？","4行");
    V(b,"CSVの列数は何列？","6列");
    V(b,"表の列名一覧は何？","ID、地域、商品、数量（個）、売上（円）、承認");
    V(b,"表でIDが01の行の地域はどこ？","東");
    V(b,"表でIDが01の行の数量は何？","2");
    N(b,"表でIDが1の行の地域はどこ？");
    N(b,"表で地域が東の行の数量は何？");
    V(b,"表の第3データ行のIDは何？","03");
    N(b,"表の第5データ行のIDは何？");
    V(b,"表の売上の合計は何円？","1800円");
    V(b,"表の売上の合計は何万円？","0.18万円");
    V(b,"売上の合計は何円？","1800円");
    V(b,"表の売上の平均は何円？","450円");
    V(b,"表の数量の中央値は何個？","4個");
    V(b,"表の数量の最大値は何個？","8個");
    V(b,"表の数量の最小値は何個？","2個");
    V(b,"表の数量の範囲は何個？","6個");
    V(b,"表の数量の標準偏差は何個？","2.29128784747792個");
    V(b,"表の数量の分散は何？","5.25個²");
    V(b,"表の地域の種類数は何種類？","3種類");
    V(b,"表の地域の重複数は何件？","1件");
    V(b,"表の地域の一意な値は何？","東、西、北");
    V(b,"表の地域の最頻値は何？","東");
    N(b,"表の商品の最頻値は何？");
    V(b,"表の数量の値一覧は何？","2、3、5、8");
    V(b,"表の承認の真の件数は何件？","2件");
    V(b,"表の承認の偽の件数は何件？","2件");
    V(b,"表の承認がfalseの行の売上の合計は何円？","1100円");
    V(b,"表で地域が東かつ商品が箱の行の数量の合計は何個？","5個");
    V(b,"表で地域が東または地域が北の行の数量の合計は何個？","15個");
    V(b,"表で地域が東かつ商品が箱または地域が北の行の数量の合計は何個？","13個");
    V(b,"表で数量が3以上の行の売上の合計は何円？","1600円");
    V(b,"表で数量>=3の行の売上の合計は何円？","1600円");
    V(b,"表で数量が5以下の行の売上の合計は何円？","1000円");
    V(b,"表で数量が5未満の行の売上の合計は何円？","500円");
    V(b,"表で数量が5より大きいの行の売上の合計は何円？","800円");
    V(b,"表で数量が3以上5以下の行の売上の合計は何円？","800円");
    V(b,"表で数量が3から5までの行の売上の合計は何円？","800円");
    V(b,"表で商品が箱以外の行の売上の合計は何円？","1000円");
    V(b,"表で商品!=箱の行の売上の合計は何円？","1000円");
    V(b,"表で数量が100以上の行の行数は何行？","0行");
    N(b,"表で数量が100以上の行の売上の合計は何円？");
    V(b,"表の地域別の売上の合計は何円？","東：700円、西：300円、北：800円");
    V(b,"表の地域ごとの数量の平均は何個？","東：3.5個、西：3個、北：8個");
    V(b,"表の売上が最大の行のIDは何？","04");
    V(b,"表の売上が最小の行のIDは何？","01");
    V(b,"表の売上の上位2件のIDは何？","04、03");
    V(b,"表の売上の下位2件のIDは何？","01、02");
    V(b,"表の地域が東の行の割合は何%？","50%");
    V(b,"表の地域が北または地域が西の行の比率は何%？","50%");
    N(b,"表の数量に対する売上の割合は何%？");
    const char*ratio="項目,総数（件）,成功数（件）\nA,12,6\nB,18,12\n";
    V(ratio,"表の総数の合計に対する成功数の合計の割合は何%？","60%");
    const char*missing="ID,分類,量（kg）,承認\n1,A,500g,真\n2,B,,偽\n3,A,1.5,\n4,A,2kg,はい\n";
    N(missing,"表の量の合計は何kg？");
    V(missing,"表の欠損を除いて量の合計は何kg？","4kg");
    V(missing,"表の欠損を除いて量の平均は何g？","1333.33333333333g");
    V(missing,"表の量の欠損数は何件？","1件");
    V(missing,"表の量の完備率は何%？","75%");
    V(missing,"表の量の有効件数は何件？","3件");
    V(missing,"表で量が欠損の行のIDは何？","2");
    V(missing,"表で量が入力済みの行の行数は何行？","3行");
    N(missing,"表で量が500g以上の行の行数は何行？");
    V(missing,"表で分類がAかつ量が500g以上の行の行数は何行？","3行");
    V(missing,"表で分類がBまたは量が500g以上の行の行数は何行？","4行");
    N(missing,"表の承認の真の件数は何件？");
    V(missing,"表の欠損を除いて承認の真の件数は何件？","2件");
    const char*md="| 品名 | 長さ（cm） | 備考 |\n| :--- | ---: | --- |\n| A | 1m | a\\|b |\n| B | 50cm | z |\n";
    V(md,"Markdown表の長さの合計は何cm？","150cm");
    V(md,"Markdown表で品名がAの行の備考は何？","a|b");
    V(md,"表で長さが1mの行の品名は何？","A");
    const char*tsv="案件\t費用（円）\t備考\nA\t300\t\nB\t400\tx\n";
    V(tsv,"TSVの費用の合計は何円？","700円");
    V(tsv,"TSVの備考の欠損数は何件？","1件");
    const char*csv="ID,備考,価値\nA,\"x,y\",5\nB,\"a\"\"b\",6\n";
    V(csv,"CSVでIDがAの行の備考は何？","x,y");
    V(csv,"CSVでIDがBの行の備考は何？","a\"b");
    const char*rec="記録：X\n状態：有効\n金額（円）：100\n\n記録：Y\n状態：停止\n金額（円）：300\n\n記録：Z\n状態：有効\n";
    V(rec,"記録表の行数は何行？","3行");
    V(rec,"記録表で記録がYの行の金額は何？","300");
    V(rec,"記録表の金額の欠損数は何件？","1件");
    N(rec,"記録表の金額の合計は何円？");
    V(rec,"記録表の欠損を除いて金額の合計は何円？","400円");
    const char*join="表：実績\nID,数量（個）,分類\n01,5,A\n02,7,B\n01,2,A\n\n表：商品\nID,品名,分類\n01,青,X\n02,赤,Y\n";
    V(join,"表「実績」の数量の合計は何個？","14個");
    V(join,"表「商品」でIDが02の行の品名は何？","赤");
    N(join,"表の数量の合計は何個？");
    V(join,"表「実績」と表「商品」をIDで結合した表の数量の合計は何個？","14個");
    V(join,"表「実績」と表「商品」をIDで結合した表の品名別の数量の合計は何個？","青：7個、赤：7個");
    V(join,"表「実績」と表「商品」をIDで結合した表で商品.分類がXの行の数量の合計は何個？","7個");
    N(join,"表「実績」と表「商品」をIDで結合した表で分類がXの行の数量の合計は何個？");
    const char*incomp="表：A\nID,値\n01,2\n02,3\n表：B\nID,名称\n01,M\n";
    N(incomp,"表「A」と表「B」をIDで結合した表の行数は何行？");
    V(incomp,"表「A」と表「B」をIDで内部結合した表の行数は何行？","1行");
    V(incomp,"表「A」と表「B」をIDで左結合した表の名称の欠損数は何件？","1件");
    const char*badjoin="表：A\nID,値\n01,2\n表：B\nID,名称\n01,M\n01,N\n";
    N(badjoin,"表「A」と表「B」をIDで内部結合した表の行数は何行？");
    const char*series="年月,売上（円）\n2025-03,240\n2025-01,100\n2025-02,200\n";
    V(series,"表の年月順の売上の推移は何？","2025-01：100円、2025-02：200円、2025-03：240円");
    V(series,"表の年月順の売上の前期差は何？","2025-02：100円、2025-03：40円");
    V(series,"表の年月順の売上の前期増減率は何？","2025-02：100%、2025-03：20%");
    V(series,"表の年月順の売上の初回から最終回の増減は何？","140円");
    V(series,"表の年月順の売上の初回から最終回の増減率は何？","140%");
    N("年月,値\n2025-01,2\n2025-01,3\n","表の年月順の値の前期差は何？");
    N("年月,値\n2025-13,2\n2025-01,3\n","表の年月順の値の前期差は何？");
    N("日付,値\n2025-02-29,2\n2025-03-01,3\n","表の日付順の値の前期差は何？");
    V("日付,値\n2024-02-29,2\n2024-03-01,3\n","表の日付順の値の前期差は何？","2024-03-01：1");
    const char*conf="ID,状態\n1,可\n2,不可\n1,不可\n3,保留\n1,可\n2,不可\n";
    V(conf,"表のIDごとの状態の矛盾件数は何件？","1件");
    V("ID,長さ（m）\nA,1m\nA,100cm\n","表のIDごとの長さの矛盾件数は何件？","0件");
    N("ID,長さ（m）\nA,1m\nA,\n","表のIDごとの長さの矛盾件数は何件？");
    N("名称,値\nA,1\nB,1\n","表の値が最大の行の名称は何？");
    N("名称,値\nA,1\nB,1\nC,2\n","表の値の下位1件の名称は何？");
    N("名称,値\nA,1\nB,1\nC,2\n","表の値の上位2件の名称は何？");
    N("名称,値\nA,1\nB,1\nC,2\n","表の値の上位3件の名称は何？");
    N("名称,値,値\nA,2,3\n","表の値の合計は何？");
    N("名前,値\nA,1,余分\n","表の値の合計は何？");
    N("名前,値\nA,\"1\nB,2\n","表の値の合計は何？");
    N("名前,値\nA,\"1\"残\n","表の値の合計は何？");
    N("| 名称 | 値 |\n| A | 1 |\n","表の値の合計は何？");
    N("| 名称 | 値 |\n| --- | --- |\n| A |\n","表の値の合計は何？");
    N("記録：A\n状態：可\n状態：不可\n","表の状態の値一覧は何？");
    N("名称,長さ（m）\nA,1m\nB,5kg\n","表の長さの合計は何m？");
    N("名称,量\nA,1m\nB,5\n","表の量の合計は何？");
    N("名称,温度（℃）\nA,20\nB,10\n","表の温度の合計は何？");
    V("名称,温度（℃）\nA,20\nB,10\n","表の温度の平均は何？","15℃");
    scope(b,"売上の合計は何円？",false,true);
    scope(b,"表で意味不明な操作は何？",true,false);
    scope(b,"存在しない列の合計は何？",false,false);
    scope("売上は100円。","売上の合計は何円？",false,false);
    scope(b,"Aの母は誰？",false,false);
    /* Deterministic generated tables test operations across changing quantities,
       row positions, labels, and filters, not a fixed survey or benchmark. */
    for(int k=1;k<=40;k++){
        char body[512],ans[128],query[128];snprintf(body,sizeof body,"ID,群,値（個）\nA,東,%d\nB,西,%d\nC,東,%d\n",k,2*k,3*k);
        snprintf(ans,sizeof ans,"%d個",6*k);V(body,"表の値の合計は何個？",ans);
        snprintf(ans,sizeof ans,"%d個",2*k);V(body,"表の値の中央値は何個？",ans);
        snprintf(ans,sizeof ans,"%d個",4*k);V(body,"表で群が東の行の値の合計は何個？",ans);
        snprintf(query,sizeof query,"表で値が%d以上の行の行数は何行？",2*k);V(body,query,"2行");
        V(body,"表の値の上位2件のIDは何？","C、B");
    }
    V("ID,収支（円）\nA,-200\nB,400\n","表の収支の合計は何円？","200円");
    V("ID,質量（kg）\nA,250g\n","表でIDがAの行の質量は何kg？","0.25kg");
    N("ID,質量（kg）\nA,5m\n","表で質量が1kg以上の行の行数は何行？");
    N("ID,質量（kg）\nA,5m\n","表で質量が1kgの行の行数は何行？");
    V("記録：A\n値：\n記録：B\n値：1\n","表の値の欠損数は何件？","1件");
    N("日付,値\n2024-02,2\n2024-03-01,3\n","表の日付順の値の前期差は何？");
    N("日付,値\n20240000000000000000000000-02-01,2\n2024-03-01,3\n","表の日付順の値の前期差は何？");
    N("記録：A\nキー：1\n状態：可\n記録：B\n状態：不可\n","表のキーごとの状態の矛盾件数は何件？");
    V("ID,状態\n1,可\n2,有\n","表で状態が可の行の行数は何行？","1行");
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};MdChat*c=md_chat_open(&cfg);
    if(!c){fprintf(stderr,"FAIL ordinary open\n");failed++;}
    else{
        ordinary(c,b,"表の売上の合計は何円？","1800円");
        ordinary(c,NULL,"表で地域が東の行の売上の合計は何円？","700円");
        ordinary(c,NULL,"数量の平均は何個？","4.5個");
        ordinary(c,md,"Markdown表の長さの合計は何cm？","150cm");
        ordinary(c,tsv,"TSVの費用の合計は何円？","700円");
        ordinary(c,missing,"表の量の合計は何kg？",NULL);
        ordinary(c,NULL,"表の欠損を除いて量の合計は何kg？","4kg");
        ordinary(c,join,"表「実績」と表「商品」をIDで結合した表の数量の合計は何個？","14個");
        ordinary(c,NULL,"表「実績」と表「商品」をIDで結合した表の品名別の数量の合計は何個？","青：7個");
        ordinary(c,badjoin,"表「A」と表「B」をIDで結合した表の行数は何行？",NULL);
        ordinary(c,conf,"表のIDごとの状態の矛盾件数は何件？","1件");
        ordinary(c,NULL,"表でIDが1の行の状態は何？",NULL);
        ordinary(c,series,"表の年月順の売上の前期差は何？","2025-02：100円");
        md_chat_close(c);
    }
    fprintf(stderr,"ja_table: %zu passed, %zu failed\n",passed,failed);return failed?1:0;
}
