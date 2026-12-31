/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_ja_story.h"
#include <assert.h>
static size_t passed,total;
static void check(bool ok,const char*label){total++;if(ok)passed++;else fprintf(stderr,"FAIL %s\n",label);}
static bool direct(const char*q,bool complete,const char*a,const char*b){
 JsAnswer x={0};bool ok=ja_story_construct(q,&x)&&x.recognized&&x.complete==complete;
 if(complete)ok=ok&&x.text&&x.proof&&(!a||strstr(x.text,a))&&(!b||strstr(x.text,b))&&strstr(x.proof,"創作");
 else ok=ok&&!x.text&&!x.proof;
 if(!ok)fprintf(stderr,"%s => %s\n",q,x.text?x.text:"なし");
 ja_story_free(&x);return ok;
}
static void ordinary(const char*q,bool resolved,const char*want){
 const MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};MdChat*c=md_chat_open(&cfg);assert(c);
 MdChatReply r={0};bool ok=md_chat_turn(c,q,&r)&&r.resolved==resolved&&r.decision_actions&&r.web_searches==0&&(!want||strstr(r.text,want));
 if(!ok)fprintf(stderr,"%s => [%d] %s\n",q,r.resolved,r.text?r.text:"なし");
 check(ok,"ordinary");md_chat_reply_free(&r);md_chat_close(c);
}
int main(void){
 char q[2048];const char*const genres[]={"冒険","SF","ミステリー","ファンタジー","日常","青春","友情","恋愛","童話","寓話","ホラー","サスペンス","歴史風","仕事","旅","コメディ","自然","社会","音楽","スポーツ"};
 const char*const modes[]={"短編小説","脚本","創作日記","寓話"};
 const char*const ends[]={"解決","余韻","苦い結末"};
 for(size_t g=0;g<sizeof genres/sizeof*genres;g++){
  check(js_genre_at(g)&&!strcmp(js_genre_at(g)->name,genres[g]),"genre catalog");
  for(size_t m=0;m<4;m++)for(size_t e=0;e<3;e++){
   snprintf(q,sizeof q,"次の設定で%sを書いて：\n題名：新しい道\nジャンル：%s\n主題：観測\n主人公：星\n協力者：月\n対立者：風\n舞台：丘\n目的：手がかりを集める\n障害：道が閉じる\n象徴：地図\n場面数：6\n結末：%s",modes[m],genres[g],ends[e]);
   check(direct(q,true,"手がかりを集める",m==2?"記録 6":"第6"),"composed story");
  }
 }
 check(direct("次の設定で長編小説を書いて：\n主題：観察\n視点：一人称\n場面数：12\n結末：余韻",true,"私は","第12"),"long first person");
 check(direct("次の設定で創作日記を書いて：\n主題：道\n視点：三人称",false,NULL,NULL),"incompatible narrator");
 check(direct("次の設定で脚本を書いて：\n主題：道\n視点：一人称",false,NULL,NULL),"no narrator lane for script");
 check(direct("次の設定で短編小説を書いて：\n主人公：A\n主人公：B\n主題：観測",false,NULL,NULL),"conflicting roles");
 check(direct("次の設定で短編小説を書いて：\n主題：観測\n場面数：20",false,NULL,NULL),"limit");
 check(direct("次の設定で短編小説を書いて：\n主題：観測\nジャンル：未登録",false,NULL,NULL),"unsupported genre");
 ordinary("次の設定で短編小説を書いて：\n題名：新しい道\n主題：勇気\n主人公：星\n舞台：丘\nジャンル：冒険",true,"星");
 ordinary("次の設定で脚本を書いて：\n主題：友情\n主人公：春\n協力者：海\nジャンル：友情",true,"春：「");
 ordinary("次の設定で創作日記を書いて：\n主題：旅\n視点：三人称",false,"確定");
 printf("Japanese original narrative %zu/%zu\n",passed,total);return total==passed?0:1;
}
