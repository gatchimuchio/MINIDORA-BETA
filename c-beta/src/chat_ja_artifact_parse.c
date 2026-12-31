/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include "chat_ja_artifact.h"

static bool ends(const char*p,size_t n,const char*s){size_t k=strlen(s);return n>=k&&!memcmp(p+n-k,s,k);}
static bool listed(const char *span,size_t n,const char *list){
    for(const char*a=list;*a;){const char*z=strchr(a,'|');size_t k=z?(size_t)(z-a):strlen(a);if(n==k&&!memcmp(span,a,k))return true;if(!z)break;
        a=z+1;}
    return false;
}
static const char *const aliases[JA_D_FIELDS]={
 "目的|ゴール|目標","適用範囲|範囲","責任主体|担当|担当者|責任者|実施主体","対象|対象物|件名|主題","前提条件|前提|条件",
 "手段・方法|手段|方法|手順|施工方法","境界・除外|境界|除外|禁止事項|対象外","要求事項|要求|要件|必要事項","入力|入力資料|材料","成果物|出力|納品物|結果",
 "工程・期限|工程|期限|予定|日程","実施場所|場所|所在地","関係者|出席者|参加者|対象者","現状|事象|状態|発生事象",
 "原因|根本原因","影響|影響範囲","対応|対策|処置|対処","確認証拠|証拠|根拠|記録","受入条件|合格条件|完了条件|検証条件",
 "停止条件|中断条件","リスク|危険|危険要因","決定事項|決定|承認","次の作業|次工程|残件|次の対応|未完事項",
 "費用|予算","期待効果|効果|便益","背景|経緯","変更事項|変更内容|変更","版・改訂|版|改訂|バージョン",
 "日時|日付|実施日時","権限・アクセス|権限|アクセス|許可","備考|補足"
};
void ja_doc_free(JaDocPlan*p){
 free(p->topic);for(size_t i=0;i<JA_D_FIELDS;i++)free(p->values[i]);*p=(JaDocPlan){0};
}
static char *slice_trim(const char*a,size_t n) {
 char*s=chat_slice(a,n);if(!s)return NULL;
 char*t=chat_trim(s);free(s);return t;
}
/* Header is an exact creation act and optional explicitly owned topic.
 * Reject quotation, translation, existing document summaries, external actions. */
static bool command(const char *raw,JaDocPlan *p){
 char*s=chat_trim(raw);if(!s)return false;size_t n=strlen(s);
 const char*const stops[]={"。","！","？",".","!"};
 for(size_t i=0;i<sizeof stops/sizeof *stops;i++)if(ends(s,n,stops[i])){n-=strlen(stops[i]);s[n]=0;break;}
 const char*const actions[]={"を新規作成してください","を作成してください","を作ってください","を作成して","を作って","を書いてください","を書いて","を起案してください","を起案して","を作成","を作る","を用意してください","を作成せよ","のひな形を作成してください","の雛形を作成してください","のテンプレートを作成してください"};
 size_t stem=n;bool action=false;
 for(size_t i=0;i<sizeof actions/sizeof *actions;i++)if(ends(s,n,actions[i])){stem=n-strlen(actions[i]);action=true;break;}
 if(!action){free(s);return true;}
 for(size_t i=0;i<ja_doc_schemas();i++){
    const JaDocSchema*g=ja_doc_schema(i);
    for(const char*a=g->aliases;*a;){
        const char*z=strchr(a,'|');size_t k=z?(size_t)(z-a):strlen(a);
        if(stem>=k&&!memcmp(s+stem-k,a,k)){
            const size_t head=stem-k;
            /* Bare genre is valid; any preceding content must bind by a
               closed genitive marker, not a guessed substring. */
            size_t t=head;
            const char*const markers[]={"についての","に関する","のための","向けの","に係る","に対する","用の","の"};
            bool owned=head==0;
            for(size_t m=0;m<sizeof markers/sizeof *markers;m++)if(ends(s,head,markers[m])){t=head-strlen(markers[m]);owned=t>0;break;}
            if(owned){
                char*topic=head?slice_trim(s,t):NULL;
                if(head&&!topic){free(s);return false;}
                /* Topic is opaque. Prohibit multiline, outer instruction
                   delimiters, requests about editing, and quoted examples. */
                if(topic&&(!*topic||strlen(topic)>512||strchr(topic,'\n')||strstr(topic,"要約")||strstr(topic,"翻訳")||strstr(topic,"を修正")||strstr(topic,"を送信")||strstr(topic,"とは")||strstr(topic,"という命令")||strstr(topic,"：")||strchr(topic,':'))){free(topic);free(s);return true;}
                if(p->recognized){free(topic);free(s);return true;}
                p->schema=g;p->topic=topic;p->recognized=true;free(s);return true;
            }
        }
        if(!z)break;
        a=z+1;
    }
 }
 free(s);return true;
}
static bool field_line(JaDocPlan*p,const char*line,size_t n){
 char*s=slice_trim(line,n);if(!s)return false;
 if(!*s){free(s);return true;}
 const char*sep=strstr(s,"：");size_t w=3;
 const char*ascii=strchr(s,':');if(!sep||(ascii&&ascii<sep)){sep=ascii;w=1;}
 if(!sep){p->conflict=true;free(s);return true;}
 char*key=slice_trim(s,(size_t)(sep-s));char*value=chat_trim(sep+w);free(s);
 if(!key||!value){free(key);free(value);return false;}
 size_t f=JA_D_FIELDS;
 for(size_t i=0;i<JA_D_FIELDS;i++)if(listed(key,strlen(key),aliases[i])){f=i;break;}
 if(f==JA_D_FIELDS||!*value||strlen(value)>4096){p->conflict=true;free(key);free(value);return true;}
 if(p->values[f]){if(strcmp(p->values[f],value))p->conflict=true;free(value);}
 else p->values[f]=value;
 free(key);return true;
}
bool ja_doc_parse(const char *text,JaDocPlan *p){
 *p=(JaDocPlan){0};if(!text||!*text||strlen(text)>CHAT_TEXT_MAX||!chat_utf8(text))return true;
 const char*z=strchr(text,'\n');size_t n=z?(size_t)(z-text):strlen(text);
 char*h=chat_slice(text,n);if(!h)return false;
 bool ok=command(h,p);free(h);
 if(!ok||!p->recognized)return ok;
 while(z&&*z){
    const char*a=z+1;z=strchr(a,'\n');n=z?(size_t)(z-a):strlen(a);
    if(!field_line(p,a,n))return false;
 }
 if(p->topic&&p->values[JA_D_OBJECT]&&strcmp(p->topic,p->values[JA_D_OBJECT]))p->conflict=true;
 return true;
}
