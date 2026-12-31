/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_ja_read_private.h"
#include <assert.h>

bool reading_ja_coordinates_scope(const Knowledge*,const char*);
bool reading_ja_coordinates_status(const Knowledge*,const char*,const char*,Evidence*,bool*,bool*,bool*);
typedef struct {const char*b,*q,*v;} Case;
static const Case cases[]={
    {"田中は装置を検査した。","田中は何を検査しましたか？","装置"},
    {"佐藤は金具を固定した。田中は装置を検査した。","装置を検査したのは誰ですか？",NULL},
    {"田中は装置を検査した。","誰が装置を検査しましたか？","田中"},
    {"田中は装置を検査した。","田中は装置を検査しましたか？","一致"},
    {"田中は装置を検査しなかった。","田中は装置を検査しましたか？","反証"},
    {"田中は装置を検査しませんでした。","田中は装置を検査しなかったか？","一致"},
    {"田中は装置を検査した。","田中は装置を検査していますか？",NULL},
    {"田中は装置を検査している。","田中は装置を検査しましたか？",NULL},
    {"田中は装置を検査していた。","田中は何を検査していましたか？","装置"},
    {"田中は装置を検査していませんでした。","田中は装置を検査していましたか？","反証"},
    {"佐藤は配管を点検した。田中は装置を検査した。","佐藤は何を検査しましたか？",NULL},
    {"佐藤は配管を点検した。田中は装置を検査した。","田中は何を検査しましたか？","装置"},
    {"田中は装置を検査した。田中は装置を検査しなかった。","田中は何を検査しましたか？",NULL},
    {"田中は装置を検査した。田中は配管を検査した。","田中は何を検査しましたか？",NULL},
    {"田中は装置を検査した。田中は装置を検査した。","田中は何を検査しましたか？","装置"},
    {"田中は装置を検査した。","田中は配管を検査しましたか？",NULL},
    {"田中は装置を検査した。","田中は何を検査しますか？",NULL},
    {"田中は装置を検査したかもしれない。","田中は装置を検査しましたか？",NULL},
    {"もし田中は装置を検査したら、佐藤は記録した。","田中は装置を検査しましたか？",NULL},
    {"「田中は装置を検査した。」と佐藤は述べた。","田中は装置を検査しましたか？",NULL},
    {"「田中は装置を検査した。」と佐藤は述べた。田中は配管を検査した。","田中は何を検査しましたか？","配管"},
    {"田中は装置を検査したと思う。","田中は装置を検査しましたか？",NULL},
    {"田中は装置を検査したらしい。","田中は装置を検査しましたか？",NULL},
    {"田中は装置を検査する予定だ。","田中は装置を検査しますか？",NULL},
    {"田中または佐藤は装置を検査した。","田中は装置を検査しましたか？",NULL},
    {"田中は工場で装置を検査した。","田中はどこで装置を検査しましたか？","工場"},
    {"田中はレンチで装置を固定した。","田中は何で装置を固定しましたか？","レンチ"},
    {"田中は工場で装置を固定した。","田中は何で装置を固定しましたか？",NULL},
    {"田中はレンチで装置を固定した。","田中はどこで装置を固定しましたか？",NULL},
    {"田中は工場でレンチを使って装置を固定した。","田中は何を使って装置を固定しましたか？","レンチ"},
    {"田中は工場でレンチを用いて装置を固定した。","田中は何を使って装置を固定しましたか？","レンチ"},
    {"田中は工場でレンチを使って装置を固定した。","田中はどこで装置を固定しましたか？","工場"},
    {"田中は8時に装置を検査した。","田中はいつ装置を検査しましたか？","8時"},
    {"田中は昨日装置を検査した。","田中はいつ装置を検査しましたか？","昨日"},
    {"昨日、田中は装置を検査した。","田中はいつ装置を検査しましたか？","昨日"},
    {"田中は明日装置を検査する。","田中は明日装置を検査しますか？","一致"},
    {"田中は昨日装置を検査した。","田中は明日装置を検査しますか？",NULL},
    {"田中は工場から倉庫へ装置を移動した。","田中はどこから装置を移動しましたか？","工場"},
    {"田中は工場から倉庫へ装置を移動した。","田中はどこへ装置を移動しましたか？","倉庫"},
    {"田中は佐藤と一緒に装置を検査した。","田中は誰と装置を検査しましたか？","佐藤"},
    {"田中は佐藤に部品を渡した。","田中は誰に部品を渡しましたか？","佐藤"},
    {"田中は装置を慎重に固定した。","田中はどのように装置を固定しましたか？","慎重"},
    {"田中は装置をゆっくり移動した。","田中はどう装置を移動しましたか？","ゆっくり"},
    {"田中は故障を理由に装置を交換した。","田中はなぜ装置を交換しましたか？","故障"},
    {"田中は装置を工場で検査しなかった。","田中は装置を検査しましたか？",NULL},
    {"田中は装置を工場で検査しなかった。","田中は装置を工場で検査しましたか？","反証"},
    {"装置Aの容量は60Lです。","装置Aの容量は何ですか？","60L"},
    {"装置Aの容量は60L。","装置Aの容量は何ですか？",NULL},
    {"装置Aの容量は60Lです。","装置Aの容量は？","60L"},
    {"装置Aは容量が60Lです。","装置Aの容量はいくつですか？","60L"},
    {"装置Aの容量は60Lです。","装置Bの容量は何ですか？",NULL},
    {"装置Aの容量は40Lでした。装置Aの容量は60Lです。","装置Aの容量は何でしたか？","40L"},
    {"装置Aの容量は40Lでした。装置Aの容量は60Lです。","装置Aの容量は何ですか？","60L"},
    {"装置Aの容量は40Lです。装置Aの容量は60Lです。","装置Aの容量は何ですか？",NULL},
    {"装置Aの容量は60Lではない。","装置Aの容量は60Lですか？","反証"},
    {"装置Aの容量は60Lではありませんでした。","装置Aの容量は60Lでしたか？","反証"},
    {"装置Aの容量は60Lです。装置Aの容量は60Lではない。","装置Aの容量は何ですか？",NULL},
    {"装置Aの容量は60Lらしい。","装置Aの容量は何ですか？",NULL},
    {"「装置Aの容量は60Lです。」と田中は報告した。","装置Aの容量は何ですか？",NULL},
    {"装置Aの蓋の材質は鉄です。","装置Aの蓋の材質は何ですか？","鉄"},
    {"装置Aの蓋の材質は鉄です。","装置Aの材質は何ですか？",NULL},
    {"装置Aの色は赤です。","装置Aは何色ですか？","赤"},
    {"田中は監督です。","田中は何ですか？","監督"},
    {"田中は監督です。","誰が監督ですか？","田中"},
    {"田中は監督です。佐藤は監督です。","誰が監督ですか？",NULL},
    {"倉庫に箱が3個ある。","倉庫に箱はいくつありますか？","3個"},
    {"倉庫に箱が3個あった。","倉庫に箱はいくつありましたか？","3個"},
    {"倉庫に箱が3個あった。","倉庫に箱はいくつありますか？",NULL},
    {"倉庫に箱が3個ある。工場に箱が5個ある。","工場に箱は何個ありますか？","5個"},
    {"倉庫に箱が3個ある。倉庫に箱が5個ある。","倉庫に箱は何個ありますか？",NULL},
    {"倉庫に箱がある。","倉庫には何がありますか？","箱"},
    {"倉庫に箱がない。","倉庫に箱がありますか？","反証"},
    {"倉庫に箱がある。倉庫に箱がない。","倉庫に箱がありますか？",NULL},
    {"箱が倉庫にある。","箱はどこにありますか？","倉庫"},
    {"田中には子供が二人いる。","田中には子供が何人いますか？","二人"},
    {"田中には子供が二人いる。","佐藤には子供が何人いますか？",NULL},
    {"倉庫に箱が3個あるらしい。","倉庫に箱は何個ありますか？",NULL},
    {"倉庫に箱が3個ある。","倉庫に配管は何個ありますか？",NULL},
    {"「倉庫に箱が3個ある。」","倉庫に箱はいくつありますか？",NULL},
    {"倉庫に箱が3個ある。倉庫に箱が4個あるかもしれない。","倉庫に箱は何個ありますか？","3個"}
};

static bool check(const Knowledge*k,const char*b,const char*q,const char*v){
    Evidence e={0};bool polar=false,recognized=false,contrary=false;
    bool ok=reading_ja_coordinates_status(k,b,q,&e,&polar,&recognized,&contrary);
    bool good=ok&&(v?(recognized&&e.n==1&&!strcmp(e.e[0].value,v)&&strstr(b,e.e[0].document)):
                          !e.n);
    if(good&&v&&(!strcmp(v,"一致")||!strcmp(v,"反証")))good=polar;
    if(!good)printf("FAIL [%s] [%s] got [%s] want [%s] recog=%d contra=%d\n",b,q,e.n?e.e[0].value:"",v?v:"",recognized,contrary);
    evidence_free(&e);return good;
}
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    size_t pass=0,total=0;
    for(size_t i=0;i<sizeof cases/sizeof*cases;i++){pass+=check(&k,cases[i].b,cases[i].q,cases[i].v);total++;}
    static const char*const actors[]={"松本","白川","ウミネコ","技師A","主任B","工事班"};
    static const char*const objects[]={"安全弁","制御盤","冷却水ポンプ","ケーブル","受電設備","主軸"};
    static const char*const actions[]={"点検","組立","絶縁測定","分解","洗浄","試運転"};
    for(size_t i=0;i<sizeof actors/sizeof*actors;i++)for(size_t j=0;j<sizeof objects/sizeof*objects;j++){
        const char *a=actors[i],*v=objects[j],*act=actions[(i+j)%6];
        char b[512],q[512];
        snprintf(b,sizeof b,"%sは%sを%sした。",a,v,act);
        snprintf(q,sizeof q,"%sは何を%sしましたか？",a,act);
        pass+=check(&k,b,q,v);total++;
        snprintf(q,sizeof q,"誰が%sを%sしましたか？",v,act);
        pass+=check(&k,b,q,a);total++;
        snprintf(q,sizeof q,"%sは%sを%sしましたか？",a,v,act);
        pass+=check(&k,b,q,"一致");total++;
        snprintf(b,sizeof b,"%sは%sを%sしなかった。",a,v,act);
        pass+=check(&k,b,q,"反証");total++;
    }
    for(size_t i=0;i<sizeof objects/sizeof*objects;i++)for(unsigned j=1;j<=3;j++){
        char b[512],q[512],v[80];
        snprintf(v,sizeof v,"%u個",j+2);
        snprintf(b,sizeof b,"倉庫には%sが%sある。",objects[i],v);
        snprintf(q,sizeof q,"倉庫には%sが何個ありますか？",objects[i]);
        pass+=check(&k,b,q,v);total++;
    }
    printf("Japanese original-source coordinate cases %zu/%zu\n",pass,total);
    kb_close(&k);
    static const Case ordinary[]={
        {"田中は工場でレンチを用いて装置を固定した。","田中は何を使って装置を固定しましたか？","レンチ"},
        {"田中は工場でレンチを使って装置を固定した。","田中はどこで装置を固定しましたか？","工場"},
        {"田中は昨日装置を検査した。","田中はいつ装置を検査しましたか？","昨日"},
        {"田中は配管を慎重に固定した。","田中はどのように配管を固定しましたか？","慎重"},
        {"装置Aは容量が64Lです。","装置Aの容量はいくつですか？","64L"},
        {"装置Aの蓋の材質は鉄です。","装置Aの蓋の材質は何ですか？","鉄"},
        {"倉庫に箱が3個ある。","倉庫に箱はいくつありますか？","3個"},
        {"田中には子供が二人いる。","田中には子供は何人いますか？","二人"},
        {"田中は装置を検査した。田中は装置を検査しなかった。","田中は何を検査しましたか？",NULL},
        {"装置Aの容量は40Lです。装置Aの容量は60Lです。","装置Aの容量はいくつですか？",NULL}
    };
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat *chat=md_chat_open(&cfg);assert(chat);
    size_t a_pass=0,a_total=sizeof ordinary/sizeof*ordinary;
    for(size_t j=0;j<a_total;j++){
        char input[1024];snprintf(input,sizeof input,"資料：%s\n質問：%s",ordinary[j].b,ordinary[j].q);
        MdChatReply r={0};bool ok=md_chat_turn(chat,input,&r);
        bool good=ok&&r.decision_actions&&!r.web_searches&&r.resolved==(ordinary[j].v!=NULL)&&
            (!ordinary[j].v||strstr(r.text,ordinary[j].v));
        if(!good)printf("ordinary FAIL [%s] got [%s] expected [%s] resolved=%d\n",ordinary[j].q,r.text?r.text:"",ordinary[j].v?ordinary[j].v:"",r.resolved);
        a_pass+=good;md_chat_reply_free(&r);
    }
    md_chat_close(chat);
    printf("Japanese coordinate ordinary-entry cases %zu/%zu\n",a_pass,a_total);
    return pass==total&&a_pass==a_total?0:1;
}
