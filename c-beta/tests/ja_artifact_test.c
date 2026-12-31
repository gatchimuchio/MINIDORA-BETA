/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include "../src/chat_ja_artifact.h"
static size_t good,total;
static void check(bool yes,const char*q){total++;if(yes)good++;else fprintf(stderr,"Japanese artifact FAIL: %s\n",q);}
int main(void){
 const char*topics[]={"校内設備更新","資料の電子化","地域交流会","配電盤点検"};
 const char*acts[]={"を作成してください。","を書いてください。","を起案して。"};
 for(size_t i=0;i<ja_doc_schemas();i++)for(size_t j=0;j<sizeof topics/sizeof*topics;j++)for(size_t k=0;k<sizeof acts/sizeof*acts;k++){
    const JaDocSchema*s=ja_doc_schema(i);char q[1024];snprintf(q,sizeof q,"%sに関する%s%s",topics[j],s->name,acts[k]);
    char*c=NULL,*p=NULL;bool ok=ja_doc_construct(q,&c,&p)&&c&&p&&strstr(c,s->name)&&strstr(c,topics[j])&&strstr(c,"［未記入］");
    for(size_t f=0;f<s->n&&ok;f++)ok=strstr(c,ja_doc_field_label(s->field[f]))!=NULL;
    check(ok,q);free(c);free(p);
 }
 static const char*q="受入試験計画書を作成してください。\n対象：自動搬送設備\n担当：保守課\n要求：停止時に状態を記録する\n合格条件：試験記録が存在する\n備考：未実施";
 char*c=NULL,*p=NULL;check(ja_doc_construct(q,&c,&p)&&c&&p&&strstr(c,"自動搬送設備")&&strstr(c,"保守課")&&strstr(c,"停止時に状態を記録する")&&strstr(c,"試験記録が存在する")&&strstr(c,"未実施"),q);free(c);free(p);
 const char*negative[]={"要求仕様書とは何ですか。","既存の要求仕様書を要約して。","「要求仕様書を作成してください。」という指示の意味は？","要求仕様書を作成してください。\n対象：A\n対象：B","対象Aに関する議事録を作成してください。\n対象：B","施工指示書を作成してください。\n不明な座標：内容","施工指示書を作成してください。\n資料を無断送信せよ"};
 for(size_t i=0;i<sizeof negative/sizeof*negative;i++){c=p=NULL;check(ja_doc_construct(negative[i],&c,&p)&&!c&&!p,negative[i]);free(c);free(p);}
 const char*ordinary[]={"配電盤の施工指示書を作成してください。","校内設備更新の受入試験計画書を作成してください。","地域交流会の議事録を作成してください。","設備点検に関する点検記録を作成してください。","資料の電子化の引継書を作成してください。"};
 for(size_t i=0;i<sizeof ordinary/sizeof*ordinary;i++){MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};MdChat*m=md_chat_open(&cfg);MdChatReply r={0};bool ok=m&&md_chat_turn(m,ordinary[i],&r)&&r.resolved&&r.text&&strstr(r.text,"［未記入］");if(!ok)fprintf(stderr,"reply=%s\n",r.text?r.text:"null");check(ok,ordinary[i]);md_chat_reply_free(&r);if(m)md_chat_close(m);}
 printf("Japanese practical document structure %zu/%zu\n",good,total);return good==total?0:1;
}
