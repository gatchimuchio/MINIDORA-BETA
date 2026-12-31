/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_ja_quant.h"

typedef bool(*Provider)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static size_t passed,failed;
static void expect(Provider f,const char*b,const char*q,const char*w,bool pol){
    Evidence e={0};bool p=false;bool ok=f(NULL,b,NULL,q,&e,&p);
    bool valid=ok&&(w?(e.n==1&&p==pol&&!strcmp(e.e[0].value,w)&&strstr(b,e.e[0].document)!=NULL):e.n==0&&!p);
    if(!valid){fprintf(stderr,"FAIL [%s] / [%s]: expected [%s/%d], observed [%s/%d]\n",b,q,w?w:"abstain",pol,e.n?e.e[0].value:"abstain",p);failed++;}
    else passed++;
    evidence_free(&e);
}
static void number(const char*s,long double wanted,const char*remainder,bool ok){
    long double n=0;JqSpan z={0};bool actual=jq_number(jq_span(s),&n,&z);
    if(actual!=ok||(actual&&(fabsl(n-wanted)>1e-10L||!jq_is(z,remainder)))){fprintf(stderr,"FAIL number [%s] -> %Lg\n",s,n);failed++;}else passed++;
}
#define M reading_ja_quant_measure
#define S reading_ja_quant_set
#define T reading_ja_quant_time
#define VALUE(f,b,q,w) expect(f,b,q,w,false)
#define POL(f,b,q,w) expect(f,b,q,w,true)
#define NONE(f,b,q) expect(f,b,q,NULL,false)

static void ordinary(MdChat*c,const char*b,const char*q,const char*wanted,bool resolved){
    char input[1024];int len=snprintf(input,sizeof input,"資料：%s\n質問：%s",b,q);
    MdChatReply reply={0};bool ok=len>0&&len<(int)sizeof input&&md_chat_turn(c,input,&reply);
    bool match=ok&&reply.text&&strstr(reply.text,wanted)&&reply.resolved==resolved&&reply.decision_actions&&!reply.web_searches;
    if(!match){fprintf(stderr,"FAIL ordinary [%s] -> [%s] expected [%s/%d]\n",q,reply.text?reply.text:"none",wanted,resolved);failed++;}else passed++;
    md_chat_reply_free(&reply);
}
int main(void){
    number("１２３．４５個",123.45L,"個",true);
    number("1,345,678個",1345678,"個",true);
    number("１，２３４円",1234,"円",true);
    number("一億二千三百四十五万六千七百八十九",123456789,"",true);
    number("一兆二億三万四",1000200030004.0L,"",true);
    number("拾弐",12,"",true);
    number("三点一四",3.14L,"",true);
    number("二〇二六年",2026,"年",true);
    number("3万5000円",35000,"円",true);
    number("-五℃",-5,"℃",true);
    number("3,4個",0,"",false);
    number("二十三百",0,"",false);
    number("万億",0,"",false);
    number("１２３４５６７８９０１２３４５６",0,"",false);
    number("十十",0,"",false);
    number("一万零",10000,"",true);

    const char*b="倉庫Aのボルトは二十本。倉庫Bのボルトは１５本。倉庫Cのボルトは5本。";
    VALUE(M,b,"倉庫Aのボルトは何本ですか？","20本");
    VALUE(M,b,"倉庫Aと倉庫Bのボルトの合計は何本？","35本");
    VALUE(M,b,"倉庫A、倉庫B、倉庫Cのボルトの合計は何本？","40本");
    VALUE(M,b,"倉庫Aと倉庫Cのボルトの差は何本？","15本");
    VALUE(M,b,"倉庫Aと倉庫Bのボルトの平均は何本？","17.5本");
    VALUE(M,b,"倉庫Aのボルトは倉庫Cのボルトの何倍？","4倍");
    VALUE(M,b,"倉庫Cのボルトは倉庫Aのボルトの何％？","25%");
    VALUE(M,b,"倉庫Cのボルトは倉庫Aのボルトの何割？","2.5割");
    VALUE(M,b,"倉庫Aと倉庫Cのボルトの比は何？","4:1");
    VALUE(M,b,"倉庫Aのボルトは倉庫Cのボルトより何本多い？","15本");
    VALUE(M,b,"倉庫Cのボルトは倉庫Aのボルトより何本少ない？","15本");
    VALUE(M,b,"倉庫Aと倉庫Bのボルトはどちらが多い？","倉庫A");
    VALUE(M,b,"倉庫Aと倉庫Bと倉庫Cのボルトはどれが少ない？","倉庫C");
    VALUE(M,b,"倉庫Aと倉庫Bではどちらのボルトが多い？","倉庫A");
    POL(M,b,"倉庫Aのボルトは倉庫Cのボルトより多い？","一致");
    POL(M,b,"倉庫Aのボルトは倉庫Cのボルトより少ない？","反証");
    POL(M,b,"倉庫Aのボルトは20本以上？","一致");
    POL(M,b,"倉庫Aのボルトは20本未満？","反証");
    POL(M,b,"倉庫Aのボルトは倉庫Cのボルトと同じ？","反証");
    POL(M,b,"倉庫Aのボルトは二十本ですか？","一致");
    POL(M,b,"倉庫Aのボルトは22本ですか？","反証");
    NONE(M,b,"倉庫Dのボルトは何本？");
    NONE(M,b,"倉庫Aと倉庫Aのボルトの合計は何本？");
    NONE(M,b,"倉庫Cのボルトは倉庫Aのボルトより何本多い？");
    NONE(M,"倉庫Aのボルトは五本。倉庫Aのボルトは六本。","倉庫Aのボルトは何本？");
    NONE(M,"倉庫Aのボルトは約五本。","倉庫Aのボルトは何本？");
    NONE(M,"倉庫Aのボルトは五本以上。","倉庫Aのボルトは何本？");
    NONE(M,"倉庫Aのボルトは五本。倉庫Bのボルトは五枚。","倉庫Aと倉庫Bのボルトの合計は何本？");
    NONE(M,"倉庫Aのボルトは零本。倉庫Bのボルトは五本。","倉庫Bのボルトは倉庫Aのボルトの何倍？");
    NONE(M,"倉庫Aのボルトは五本。倉庫Bのボルトは五本。","倉庫Aと倉庫Bのボルトはどちらが多い？");
    NONE(M,"「倉庫Aのボルトは5本。」と話した。","倉庫Aのボルトは何本？");
    NONE(M,"倉庫Aのボルトは5本？","倉庫Aのボルトは何本？");
    VALUE(M,"倉庫Aにはボルトが５本ある。","倉庫Aのボルトは何本？","5本");
    VALUE(M,"山田は鉛筆を七本持っている。","山田の鉛筆は何本？","7本");
    VALUE(M,"山田は鉛筆を七本持っている。","山田は鉛筆を何本持っていますか？","7本");
    VALUE(M,"山田は鉛筆が七本。","山田の鉛筆は何本？","7本");
    VALUE(M,"部材Aの長さは1.2m。部材Bの長さは80cm。","部材Aと部材Bの長さの合計は何cm？","200cm");
    VALUE(M,"部材Aの長さは1.2m。部材Bの長さは80cm。","部材Aと部材Bの長さの差は何cm？","40cm");
    VALUE(M,"部材Aの重さは1kg。部材Bの重さは500g。","部材Aと部材Bの重さの合計は何g？","1500g");
    VALUE(M,"反応器の電力は3kW。","反応器の電力は何W？","3000W");
    VALUE(M,"費用：3.5万円。","費用は何円？","35000円");
    VALUE(M,"部屋の面積は2平方メートル。","部屋の面積は何平方センチメートル？","20000cm²");
    VALUE(M,"試験Aの所要時間は三十分。","試験Aの所要時間は何秒？","1800秒");
    VALUE(M,"液体Aの体積は750ml。","液体Aの体積は何リットル？","0.75L");
    VALUE(M,"温度は-5℃。","温度は何℃？","-5℃");
    NONE(M,"温度Aは5℃。温度Bは8℃。","温度Aと温度Bの合計は何℃？");

    const char*sets="集合Aの要素は赤、青、黄色。集合Bの要素は青、緑。集合Cの要素は赤、青。集合Dの要素は空集合。";
    VALUE(S,sets,"集合Aの要素数は何個？","3");
    VALUE(S,sets,"集合Aの要素は何？","赤、青、黄色");
    VALUE(S,sets,"集合Aと集合Bの共通要素は何？","青");
    VALUE(S,sets,"集合Aと集合Bの共通要素の数は何個？","1");
    VALUE(S,sets,"集合Aと集合Bの和集合は何？","赤、青、黄色、緑");
    VALUE(S,sets,"集合Aと集合Bの和集合の要素数は何個？","4");
    VALUE(S,sets,"集合Aから集合Bの差集合は何？","赤、黄色");
    VALUE(S,sets,"集合Bから集合Aを除いた要素は何？","緑");
    VALUE(S,sets,"集合Aと集合Bの対称差は何？","赤、黄色、緑");
    VALUE(S,sets,"集合Dの要素数は何個？","0");
    POL(S,sets,"赤は集合Aの要素ですか？","一致");
    POL(S,sets,"緑は集合Aに含まれますか？","反証");
    POL(S,sets,"集合Cは集合Aの部分集合ですか？","一致");
    POL(S,sets,"集合Aは集合Cの部分集合ですか？","反証");
    POL(S,sets,"集合Aと集合Dは互いに素ですか？","一致");
    POL(S,sets,"集合Aと集合Bは同じ集合ですか？","反証");
    NONE(S,"集合Aの要素は赤、青など。","青は集合Aの要素ですか？");
    NONE(S,"集合Aの要素は赤、青。集合Aの要素は赤、緑。","集合Aの要素数は何個？");
    NONE(S,sets,"集合Aと集合Zの共通要素は何？");
    VALUE(S,"集合Aは{1,2,3}。集合Bは{２,４}。","集合Aと集合Bの積集合は何？","2");
    VALUE(S,"集合Aは{1,1,2}。","集合Aの要素数は何個？","2");
    VALUE(S,"集合Aは{}。","集合Aの要素数は何個？","0");

    const char*times="試験Aの開始時刻は午前九時三十分。試験Aの終了時刻は11時45分。";
    VALUE(T,times,"試験Aの開始時刻から試験Aの終了時刻までは何分？","135分");
    VALUE(T,times,"試験Aの開始時刻と試験Aの終了時刻の差は何時間？","2.25時間");
    VALUE(T,times,"試験Aの開始時刻は何時？","9時30分0秒");
    POL(T,times,"試験Aの開始時刻は試験Aの終了時刻より前ですか？","一致");
    POL(T,times,"試験Aの開始時刻は試験Aの終了時刻より後ですか？","反証");
    VALUE(T,"点検Aは9時に開始した。点検Aは午後1時に終了した。","点検Aの開始時刻から点検Aの終了時刻までは何時間？","4時間");
    VALUE(T,"日時Aは2024年2月28日。日時Bは2024年3月1日。","日時Aから日時Bまでは何日？","2日");
    VALUE(T,"日時Aは2023年2月28日。日時Bは2023年3月1日。","日時Aから日時Bまでは何日？","1日");
    VALUE(T,"日時Aは2026-12-31。日時Bは2027-01-01。","日時Aから日時Bまでは何時間？","24時間");
    VALUE(T,"日時Aは2026年12月31日23時30分。日時Bは2027年1月1日0時15分。","日時Aから日時Bまでは何分？","45分");
    VALUE(T,"実施日は2026年12月31日。","実施日は何曜日？","木曜日");
    VALUE(T,"日時Aは正午。日時Bは12:30。","日時Aから日時Bまでは何分？","30分");
    NONE(T,"日時Aは2023年2月29日。日時Bは2023年3月1日。","日時Aから日時Bまでは何日？");
    NONE(T,"日時Aは23時。日時Bは1時。","日時Aから日時Bまでは何時間？");
    NONE(T,"日時Aは25時。日時Bは1時。","日時Aから日時Bまでは何時間？");
    NONE(T,"日時Aは12時。日時Aは13時。日時Bは14時。","日時Aから日時Bまでは何時間？");
    NONE(T,"日時Aは2024年2月28日。日時Bは12時。","日時Aから日時Bまでは何時間？");

    const char*seq="検査工程の順序は受入、測定、判定、出荷。";
    VALUE(T,seq,"検査工程の第2番目は何？","測定");
    VALUE(T,seq,"検査工程の四番目は何？","出荷");
    VALUE(T,seq,"検査工程の最初は何？","受入");
    VALUE(T,seq,"検査工程の最後は何？","出荷");
    VALUE(T,seq,"検査工程で測定の次は何？","判定");
    VALUE(T,seq,"検査工程で測定の前は何？","受入");
    VALUE(T,seq,"検査工程で判定は何番目？","3番目");
    VALUE(T,seq,"検査工程の項目数はいくつ？","4");
    NONE(T,seq,"検査工程の第5番目は何？");
    NONE(T,seq,"検査工程で出荷の次は何？");
    NONE(T,"検査工程の順序は受入、測定、受入。","検査工程の第2番目は何？");
    NONE(T,"検査工程の順序は受入、測定。検査工程の順番は測定、受入。","検査工程の最初は何？");

    const char*order="組立は点検より前。点検は通電より前。通電は出荷より前。";
    POL(T,order,"組立は出荷より前ですか？","一致");
    POL(T,order,"出荷は組立より前ですか？","反証");
    VALUE(T,order,"通電と組立ではどちらが先？","組立");
    NONE(T,order,"組立は包装より前ですか？");
    NONE(T,"組立は点検より前。点検は組立より前。","組立は点検より前？");

    /* 生成的な汎化試験。数値、対象、関係の組合せをシステム的に変える。 */
    for(int a=0;a<12;a++)for(int b2=1;b2<12;b2++){
        char body[192],expected[128];
        snprintf(body,sizeof body,"設備Aの部品は%d個。設備Bの部品は%d個。",a,b2);
        snprintf(expected,sizeof expected,"%d個",a+b2);
        VALUE(M,body,"設備Aと設備Bの部品の合計は何個？",expected);
        snprintf(expected,sizeof expected,"%d個",abs(a-b2));
        VALUE(M,body,"設備Aと設備Bの部品の差は何個？",expected);
        POL(M,body,"設備Aの部品は設備Bの部品より多い？",a>b2?"一致":"反証");
    }
    for(int a=1;a<=12;a++)for(int m=0;m<60;m+=15){
        char body[192],expected[128];
        snprintf(body,sizeof body,"開始時刻は%d時%d分。終了時刻は%d時%d分。",a,m,a+2,m);
        snprintf(expected,sizeof expected,"%d分",120);
        VALUE(T,body,"開始時刻から終了時刻までは何分？",expected);
    }
    VALUE(M,"倉庫Aにはボルトが５本ある。","倉庫Aにはボルトが何本ありますか？","5本");
    POL(M,"山田は鉛筆を七本持っている。","山田は鉛筆を七本持っていますか？","一致");
    POL(M,b,"倉庫Aのボルトはちょうど二十本？","一致");
    NONE(T,"検査工程の順序は受入、測定。","検査工程の最初は測定？");
    NONE(T,"開始時刻は9時。","開始時刻は何日？");
    NONE(T,"開始日は2026年1月1日。","開始日は何時？");
    VALUE(T,"開始日時は2026年1月1日9時30分。","開始日時は何時？","9時30分0秒");

    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*c=md_chat_open(&cfg);if(!c){fprintf(stderr,"FAIL open runtime\n");failed++;}
    else{
        ordinary(c,"倉庫Aのボルトは二十本。倉庫Bのボルトは１５本。","倉庫Aと倉庫Bのボルトの合計は何本？","35本",true);
        ordinary(c,"集合Aの要素は赤、青、黄色。集合Bの要素は青、緑。","集合Aと集合Bの共通要素は何？","青",true);
        ordinary(c,"開始時刻は9時30分。終了時刻は11時45分。","開始時刻から終了時刻までは何分？","135分",true);
        ordinary(c,"組立は点検より前。点検は通電より前。通電は出荷より前。","組立は出荷より前ですか？","はい",true);
        ordinary(c,"倉庫Aのボルトは五本。倉庫Bのボルトは五枚。","倉庫Aと倉庫Bのボルトの合計は何本？","確定できません",false);
        ordinary(c,"倉庫Aのボルトは五本。倉庫Aのボルトは六本。","倉庫Aのボルトは何本？","確定できません",false);
        md_chat_close(c);
    }
    fprintf(stderr,"%zu passed, %zu failed\n",passed,failed);
    return failed?1:0;
}
