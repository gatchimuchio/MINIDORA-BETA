/* SPDX-License-Identifier: Apache-2.0 */
/* Append-only Japanese knowledge: raw prefix preservation, native loader
   fidelity, unique explicit coordinates and actual conversational use. */
#include "../src/chat_internal.h"
#include <stdint.h>

static size_t passed,total;
static void check(bool ok,const char *a,const char *b){
    ++total;
    if(ok)++passed;else fprintf(stderr,"FAIL: %s [%s]\n",a,b);
}
static uint64_t prefix_hash(const char *path,size_t n){
    FILE *f=fopen(path,"rb");if(!f)return 0;
    uint64_t h=UINT64_C(14695981039346656037);
    for(size_t i=0;i<n;i++){int ch=fgetc(f);if(ch==EOF){h=0;break;}h^=(unsigned char)ch;h*=UINT64_C(1099511628211);}
    fclose(f);return h;
}
static int compare_keys(const void *p,const void *q){
    const Fact *a=*(const Fact *const *)p,*b=*(const Fact *const *)q;
    int c=strcmp(a->subject,b->subject);
    return c?c:strcmp(a->relation,b->relation);
}
static bool is_added(const Fact *f){
    return strstr(f->origin,"広域増設")||strstr(f->origin,"広域地理")||
        strstr(f->origin,"ISO 3166-1")||strstr(f->origin,"Unicode 15.1.0 Unihan");
}
static void raw_and_loaded(Knowledge *k,const MdChatConfig *cfg){
    check(prefix_hash(cfg->knowledge_path,716184)==UINT64_C(0xbb1b83014c35d7a1),"既存6700事実","原文全バイト保持");
    check(prefix_hash(cfg->vocabulary_path,118761)==UINT64_C(0xb5c6c727fd1c0523),"既存3668語彙","原文全バイト保持");
    FILE *f=fopen(cfg->knowledge_path,"rb");
    char l[CHAT_TEXT_MAX*2];size_t i=0,new_count=0;
    bool good=f!=NULL;size_t unique_new=0,unicode_count=0,japanese_count=0;
    while(f&&fgets(l,sizeof l,f)){
        size_t n=strlen(l);if(n&&l[n-1]=='\n')l[--n]=0;
        if(!*l||*l=='#')continue;
        char *s=l,*r=strchr(s,'\t'),*v=NULL,*o=NULL;
        if(r){*r++=0;v=strchr(r,'\t');}
        if(v){*v++=0;o=strchr(v,'\t');}
        if(o)*o++=0;
        if(!r||!v||!o||i>=k->count){good=false;break;}
        const Fact *x=&k->facts[i];
        bool same=!strcmp(s,x->subject)&&!strcmp(kb_relation_key(r),x->relation)&&!strcmp(v,x->value)&&!strcmp(o,x->origin)&&!x->user;
        if(i>=6700){
            new_count++;
            check(same&&is_added(x)&&strstr(x->document,s)&&strstr(x->document,r)&&strstr(x->document,v),s,r);
            if(strstr(o,"Unicode 15.1.0 Unihan"))unicode_count++;
            if(!strcmp(r,"日本語読み")){japanese_count++;check(strstr(o,"常用漢字表の指定読みに限定しない")!=NULL,s,"読み資料と規範の区別");}
        }else if(!same)good=false;
        i++;
    }
    if(f){good=good&&!ferror(f);fclose(f);}
    check(good&&i==k->count&&new_count==14385,"日本語広域事実","全行読込");
    check(unicode_count==10687&&japanese_count==2136,"Unihan","2010年常用漢字全2136読み");
    const Fact **ordered=malloc(k->count*sizeof *ordered);
    check(ordered!=NULL,"座標索引","割当");
    if(ordered){
        for(size_t j=0;j<k->count;j++)ordered[j]=&k->facts[j];
        qsort(ordered,k->count,sizeof *ordered,compare_keys);
        for(size_t j=0;j<k->count;j++)if(is_added(ordered[j])){
            bool left=j==0||compare_keys(&ordered[j-1],&ordered[j])!=0;
            bool right=j+1==k->count||compare_keys(&ordered[j],&ordered[j+1])!=0;
            unique_new++;
            check(left&&right,ordered[j]->subject,ordered[j]->relation);
        }
        free(ordered);
    }
    check(unique_new==new_count,"新規座標","全件一意性");
    f=fopen(cfg->vocabulary_path,"rb");i=0;size_t aliases_added=0;good=f!=NULL;
    while(f&&fgets(l,sizeof l,f)){
        size_t n=strlen(l);if(n&&l[n-1]=='\n')l[--n]=0;
        if(!*l||*l=='#')continue;
        char *kind=l,*alias=strchr(kind,'\t'),*canonical=NULL;
        if(alias){*alias++=0;canonical=strchr(alias,'\t');}
        if(canonical)*canonical++=0;
        if(!alias||!canonical||i>=k->alias_count){good=false;break;}
        const Alias *x=&k->aliases[i];
        bool same=!strcmp(kind,x->kind)&&!strcmp(alias,x->alias)&&!strcmp(canonical,x->canonical);
        if(i>=3668){
            aliases_added++;
            const char *family=!strncmp(kind,"entity",6)?"entity":"relation";
            check(same&&(unsigned char)canonical[0]>=128u&&!strcmp(kb_alias(k,family,alias),canonical),alias,kind);
        }
        i++;
    }
    if(f){good=good&&!ferror(f);fclose(f);}
    check(good&&i==k->alias_count&&aliases_added==3138,"追加語彙","全件読込と正準");
}
static void property(Knowledge *k,const char *s,const char *r,const char *value,bool exact){
    Evidence ev={0};
    bool ok=kb_collect(k,s,r,&ev)&&ev.n==1&&(exact?!strcmp(ev.e[0].value,value):strstr(ev.e[0].value,value)!=NULL);
    if(!ok)fprintf(stderr,"expected %s / got %s\n",value,ev.n?ev.e[0].value:"(none)");
    check(ok,s,r);evidence_free(&ev);
}
static void independent_samples(Knowledge *k){
    static const char *const samples[][3]={
        {"ブラジル","首都","ブラジリア"},{"ブラジリア","所在地","ブラジル"},
        {"ペルー","首都","リマ"},{"ハンガリー","国コード3文字","HUN"},
        {"エジプト","国コード数字","818"},{"カナダ","国コード2文字","CA"},
        {"日本","首都","東京"},{"韓国","分類","国家"},
        {"漢字山","ユニコード符号位置","U+5C71"},{"漢字国","日本語読み","コク、くに"},
        {"漢字字","総画数資料値","6"},{"漢字一","分類","常用漢字"},
        {"漢字山","康熙部首画数資料値","46.0"},
        {"幾何分布","分類","離散確率分布"},{"直交行列","式","QᵀQ=I"},
        {"等積過程","分類","熱力学過程"},{"電圧フォロワ","分類","電子回路"},
        {"ボールねじ","分類","歯車・機械要素"},
        {"オーリング","分類","密封機構"},{"ネフロン","分類","生体構造"},
        {"転移RNA","略語","tRNA"},{"子葉","分類","植物器官"},
        {"連歌","分類","文学形式"},{"川柳","分類","文学形式"},
        {"連濁","分類","音韻現象"},{"主キー","分類","データ管理の仕組み"},
        {"損益分岐点","分類","会計・経済概念"},{"行政法","分類","法分野"}
    };
    for(size_t i=0;i<sizeof samples/sizeof *samples;i++){
        if(!strcmp(samples[i][0],"韓国")){check(!strcmp(kb_alias(k,"entity","韓国"),"大韓民国"),"韓国","正準同義語");continue;}
        property(k,samples[i][0],samples[i][1],samples[i][2],true);
    }
    static const char *const paths[][2]={{"漢字山","漢字"},{"漢字国","文字"},{"ブラジリア","都市"},{"ポアソン分布","確率分布"},{"幾何平均","数学的対象"},{"川柳","文化概念"},{"オーリング","機械要素"},{"転移RNA","核酸"},{"短歌","文化概念"},{"ハンガリー","国家"}};
    for(size_t i=0;i<sizeof paths/sizeof *paths;i++){
        Evidence ev={0};check(kb_is_a(k,paths[i][0],paths[i][1],&ev)&&ev.n==1,paths[i][0],paths[i][1]);evidence_free(&ev);
    }
    Evidence ev={0};check(kb_is_a(k,"漢字山","化学元素",&ev)&&!ev.n,"漢字山","化学元素ではない");evidence_free(&ev);
    check(kb_collect(k,"発電機","費用",&ev)&&!ev.n,"発電機","未観測費用");evidence_free(&ev);
    check(kb_collect(k,"電動機","費用",&ev)&&!ev.n,"電動機","未観測費用");evidence_free(&ev);
}
static void ordinary(const MdChatConfig *cfg){
    static const char *const qs[][2]={
        {"ブラジルの首都は何ですか？","ブラジリア"},
        {"リマの所在地は？","ペルー"},
        {"ハンガリーのISO国コード3文字は何ですか？","HUN"},
        {"エジプトのISO国コード数字は？","818"},
        {"漢字山の日本語読みは何ですか？","やま"},
        {"漢字国の日本語読みは？","コク"},
        {"漢字山のUnicode符号位置は？","U+5C71"},
        {"漢字字の総画数資料値は何ですか？","6"},
        {"漢字山は文字の一種ですか？","成立"},
        {"ブラジリアは都市の一種ですか？","成立"},
        {"ポアソン分布の式は何ですか？","λ"},
        {"直交行列の式は何ですか？","QᵀQ=I"},
        {"低域通過フィルタの用途は何ですか？","平滑化"},
        {"ボールねじの用途は何ですか？","位置決め"},
        {"ネフロンの構成は何ですか？","尿細管"},
        {"転移RNAの略語は？","tRNA"},
        {"連濁の具体例は何ですか？","手紙"},
        {"川柳の構成は何ですか？","五・七・五"},
        {"外部性の具体例は何ですか？","環境汚染"},
        {"民法の具体例は？","物権"},
        {"クリティカルパスの用途は何ですか？","日程管理"}
    };
    for(size_t i=0;i<sizeof qs/sizeof *qs;i++){
        MdChat *chat=md_chat_open(cfg);MdChatReply r={0};
        bool ok=chat&&md_chat_turn(chat,qs[i][0],&r)&&r.resolved&&r.decision_actions&&!r.web_searches&&r.text&&strstr(r.text,qs[i][1]);
        if(!ok)fprintf(stderr,"ordinary got %s expected %s\n",r.text?r.text:"(none)",qs[i][1]);
        check(ok,qs[i][0],"普通日本語入口");md_chat_reply_free(&r);if(chat)md_chat_close(chat);
    }
}
int main(void){
    Knowledge k={0};MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    if(!kb_open(&k,cfg.knowledge_path,cfg.vocabulary_path,NULL))return 1;
    raw_and_loaded(&k,&cfg);independent_samples(&k);ordinary(&cfg);
    printf("Japanese knowledge mass3: %zu/%zu, %zu facts, %zu aliases\n",passed,total,k.count,k.alias_count);
    kb_close(&k);return passed==total?0:1;
}
