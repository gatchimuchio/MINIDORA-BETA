/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_ja_morphx_private.h"
#include <assert.h>
bool reading_raw_proof_valid(const char*,const Evidence*);
static size_t total,passed;
static void result(bool good,const char*name){total++;passed+=good;if(!good)printf("FAIL %zu %s\n",total,name);}
typedef struct {const char*b,*q,*a;bool contrary;} Case;
#define Y(b,q,a) {b,q,a,false}
#define N(b,q) {b,q,NULL,false}
#define C(b,q) {b,q,NULL,true}
static const Case cases[]={
    Y("報告書は主任によって書かれた。","誰が報告書を書きましたか？","主任"),
    Y("主任は報告書を書いた。","報告書は誰によって書かれましたか？","主任"),
    Y("端末は技師に修理された。","技師は何を修理しましたか？","端末"),
    Y("技師は端末を修理した。","何が技師によって修理されましたか？","端末"),
    Y("標本は研究員に調べられた。","研究員は何を調べましたか？","標本"),
    Y("研究員は標本を調べた。","標本は研究員に調べられましたか？","一致"),
    Y("標本は研究員に調べられなかった。","研究員は標本を調べましたか？","反証"),
    Y("研究員は標本を調べなかった。","標本は研究員に調べられましたか？","反証"),
    N("標本は調べられた。","研究員は標本を調べましたか？"),
    N("標本は検査された。","誰が標本を検査しましたか？"),
    N("研究員は標本を調べられた。","研究員は標本を調べましたか？"),
    N("研究員は助手に標本を壊された。","助手は何を壊しましたか？"),
    C("書類は主任によって書かれた。主任は書類を書かなかった。","主任は書類を書きましたか？"),
    C("資料は秋山によって読まれた。資料は高橋によって読まれた。","誰が資料を読みましたか？"),
    N("資料は秋山によって昨日読まれなかった。","秋山は資料を読みましたか？"),
    Y("資料は秋山によって昨日読まれなかった。","秋山は昨日資料を読みましたか？","反証"),
    Y("秋山は工房で資料を読んだ。","資料は秋山によってどこで読まれましたか？","工房"),
    Y("資料は秋山によって工房で読まれた。","秋山はどこで資料を読みましたか？","工房"),
    Y("技師は監督に端末を修理させられた。","誰が技師に端末を修理させましたか？","監督"),
    Y("監督は技師に端末を修理させた。","技師は誰に端末を修理させられましたか？","監督"),
    Y("監督は技師に端末を修理させた。","監督は技師に何を修理させましたか？","端末"),
    Y("助手は主任に記録を読まされた。","主任は誰に記録を読ませましたか？","助手"),
    Y("主任は助手に記録を読ませた。","助手は主任に何を読まされましたか？","記録"),
    Y("監督は選手を走らせた。","誰が選手を走らせましたか？","監督"),
    Y("選手は監督に走らされた。","監督は誰を走らせましたか？","選手"),
    N("監督は選手を走らせた。","選手は走りましたか？"),
    N("監督は技師に端末を修理させた。","技師は端末を修理しましたか？"),
    N("技師は端末を修理した。","監督は技師に端末を修理させましたか？"),
    C("監督は技師に端末を修理させた。技師は監督に端末を修理させられなかった。","監督は技師に端末を修理させましたか？"),
    Y("学生は資料を読める。","学生は何を読むことができますか？","資料"),
    Y("学生は資料を読むことができた。","学生は資料を読めましたか？","一致"),
    Y("学生は装置を操作できる。","学生は何を操作することができますか？","装置"),
    Y("学生は装置を操作することができなかった。","学生は装置を操作できましたか？","反証"),
    Y("学生は書類が見られる。","学生は何を見ることができますか？","書類"),
    Y("学生は書類を見ることができる。","学生は書類が見られますか？","一致"),
    N("学生は資料が読める。","学生は資料を読みましたか？"),
    N("学生は資料を読んだ。","学生は資料が読めましたか？"),
    N("学生は書類を見られる。","学生は書類を見ることができますか？"),
    N("学生は謎語を羅散できた。","学生は謎語を羅散しましたか？"),
    C("学生は資料が読める。学生は資料が読めない。","学生は資料を読むことができますか？"),
    Y("技師は配線を直している。","技師は何を直していますか？","配線"),
    Y("技師は配線を直していた。","技師は配線を直していましたか？","一致"),
    N("技師は配線を直していた。","技師は配線を直しましたか？"),
    Y("技師は配線を直し続けた。","技師は何を直し続けましたか？","配線"),
    Y("技師は配線を直し始めた。","技師は何を直し始めましたか？","配線"),
    Y("技師は配線を直し終えた。","技師は何を直し終えましたか？","配線"),
    Y("技師は配線を直してしまった。","技師は配線を直してしまいましたか？","一致"),
    Y("技師は電源を切っておいた。","技師は何を切っておきましたか？","電源"),
    Y("予備鍵は置いてある。","何が置いてありますか？","予備鍵"),
    N("予備鍵は置いてある。","技師は予備鍵を置きましたか？"),
    Y("研究員は端末を調べてみた。","研究員は何を調べてみましたか？","端末"),
    N("研究員は端末を調べてみた。","研究員は端末を調べましたか？"),
    N("研究員は端末を調べてみなかった。","研究員は端末を調べませんでしたか？"),
    Y("係員は部品を運んでいった。","係員は何を運んでいきましたか？","部品"),
    Y("係員は部品を運んできた。","係員は何を運んできましたか？","部品"),
    Y("学生は資料を読みたい。","学生は何を読みたいですか？","資料"),
    N("学生は資料を読みたい。","学生は資料を読みましたか？"),
    N("学生は資料を読もう。","学生は資料を読みましたか？"),
    N("学生は資料を読んでください。","学生は資料を読みましたか？"),
    Y("学生は資料を読んでもいい。","学生は資料を読んでもいいですか？","一致"),
    N("学生は資料を読んでもいい。","学生は資料を読みましたか？"),
    N("学生は資料を読めば、主任は記録を保存する。","学生は資料を読みましたか？"),
    N("学生は資料を読んだと思う。","学生は何を読みましたか？"),
    N("学生は資料を読んだかもしれない。","学生は何を読みましたか？"),
    N("主任は「学生は資料を読んだ。」と言った。","学生は何を読みましたか？"),
    N("学生は資料を読む予定だ。","学生は資料を読みますか？"),
    N("彼は資料を読んだ。","誰が資料を読みましたか？"),
    Y("秋山は高橋に工具を貸した。","高橋は秋山から何を借りましたか？","工具"),
    Y("高橋は秋山から工具を借りた。","秋山は高橋に何を貸しましたか？","工具"),
    Y("秋山は高橋に記念品をあげた。","高橋は秋山から何をもらいましたか？","記念品"),
    Y("高橋は秋山から記念品をもらった。","秋山は高橋に何をくれましたか？","記念品"),
    N("高橋は記念品をもらった。","秋山は高橋に何をあげましたか？"),
    N("秋山は高橋に記念品を送った。","高橋は何を受け取りましたか？"),
    N("高橋は秋山から工具を借りられる。","秋山は工具を貸せますか？"),
    Y("高橋は秋山に端末を調べてもらった。","秋山は高橋に何を調べてあげましたか？","端末"),
    Y("秋山は高橋に端末を調べてくれた。","高橋は秋山に何を調べてもらいましたか？","端末"),
    N("高橋は秋山に端末を調べてもらった。","秋山は端末を調べましたか？"),
    N("秋山は端末を調べてくれた。","高橋は秋山に何を調べてもらいましたか？"),
    Y("主任は設計図を描いた。","設計図を描いたのは誰ですか？","主任"),
    Y("主任は設計図を描いた。","主任が描いたのは何ですか？","設計図"),
    Y("主任は昨日設計図を描いた。","主任が設計図を描いたのはいつですか？","昨日"),
    Y("主任は工房で設計図を描いた。","主任が設計図を描いたのはどこですか？","工房"),
    Y("主任が描いた設計図Aは青です。","主任は何を描きましたか？","設計図A"),
    Y("調査班が選んだ標本Aは良品です。","誰が標本Aを選びましたか？","調査班"),
    Y("設計図を描いたのは主任です。","誰が設計図を描きましたか？","主任"),
    Y("主任が描いたのは設計図です。","主任は何を描きましたか？","設計図"),
    N("主任が描いた設計図Aは青ではない。","主任は何を描きましたか？"),
    N("主任が描く設計図Aは青です。","主任は何を描きましたか？"),
    N("主任が描いた設計図Aは青かもしれない。","主任は何を描きましたか？"),
    N("「主任が描いた設計図Aは青です。」と秋山は語った。","主任は何を描きましたか？"),
    C("主任が描いた設計図Aは青です。主任は設計図Aを描かなかった。","主任は何を描きましたか？"),
    Y("技師は装置を旋回させた。","誰が装置を旋回させましたか？","技師"),
    Y("測定班は計器を校正した。","誰が計器を校正しましたか？","測定班"),
    Y("司書は資料を分類した。","司書は何を分類しましたか？","資料"),
    Y("担当者は鍵を握った。","誰が鍵を握りましたか？","担当者"),
    Y("利用者は水を汲んだ。","利用者は何を汲みましたか？","水"),
    Y("作業班は設備を取り外した。","設備は誰によって取り外されましたか？","作業班"),
    Y("選手は河川を泳いだ。","選手はどこを泳ぎましたか？","河川")
};
static void check(const Knowledge*k,Case c){
    Evidence e={0};bool p=false,r=false,x=false;
    bool ok=reading_ja_morphx_status(k,c.b,NULL,c.q,&e,&p,&r,&x);
    bool good=ok&&x==c.contrary&&(c.a?r&&e.n==1&&!strcmp(c.a,e.e[0].value)&&reading_raw_proof_valid(c.b,&e):!e.n);
    if(good&&c.a&&(!strcmp(c.a,"一致")||!strcmp(c.a,"反証")))good=p;
    if(!good)printf("  body=%s question=%s recognized=%d contrary=%d/%d actual=%s expected=%s\n",c.b,c.q,r,x,c.contrary,e.n?e.e[0].value:"",c.a?c.a:"");
    result(good,c.q);evidence_free(&e);
}
typedef struct {const char*lemma,*surface;MxVoice v;MxAspect a;MxMood mood;EvTense t;bool neg;} Form;
#define F(l,s,v,a,m,t,n) {l,s,v,a,m,t,n}
static const Form forms[]={
    F("買う","買った",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("書く","書いた",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("泳ぐ","泳いだ",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("直す","直した",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("待つ","待った",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("死ぬ","死んだ",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("運ぶ","運んだ",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("読む","読んだ",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("走る","走った",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("行く","行った",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("問う","問うた",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("食べる","食べた",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("検査する","検査した",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("来る","来た",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("買う","買わなかった",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,true),
    F("書く","書かなかった",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,true),
    F("泳ぐ","泳がなかった",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,true),
    F("直す","直さなかった",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,true),
    F("待つ","待たなかった",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,true),
    F("死ぬ","死ななかった",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,true),
    F("運ぶ","運ばなかった",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,true),
    F("読む","読まなかった",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,true),
    F("走る","走らなかった",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,true),
    F("見る","見なかった",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,true),
    F("来る","来なかった",MX_ACTIVE,MX_BARE,MX_ASSERT,EV_PAST,true),
    F("買う","買えた",MX_POTENTIAL,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("書く","書けた",MX_POTENTIAL,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("泳ぐ","泳げた",MX_POTENTIAL,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("直す","直せた",MX_POTENTIAL,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("待つ","待てた",MX_POTENTIAL,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("運ぶ","運べた",MX_POTENTIAL,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("読む","読めた",MX_POTENTIAL,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("走る","走れた",MX_POTENTIAL,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("食べる","食べられた",MX_POTENTIAL,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("食べる","食べられた",MX_PASSIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("検査する","検査された",MX_PASSIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("検査する","検査できた",MX_POTENTIAL,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("来る","来られた",MX_POTENTIAL,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("読む","読まれた",MX_PASSIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("書く","書かせた",MX_CAUSATIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("買う","買わせた",MX_CAUSATIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("見る","見させた",MX_CAUSATIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("検査する","検査させた",MX_CAUSATIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("来る","来させた",MX_CAUSATIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("読む","読ませられた",MX_CAUSATIVE_PASSIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("読む","読まされた",MX_CAUSATIVE_PASSIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("運ぶ","運ばされた",MX_CAUSATIVE_PASSIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("検査する","検査させられた",MX_CAUSATIVE_PASSIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("見る","見させられた",MX_CAUSATIVE_PASSIVE,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("読む","読んでいます",MX_ACTIVE,MX_ONGOING,MX_ASSERT,EV_NONPAST,false),
    F("読む","読んでいませんでした",MX_ACTIVE,MX_ONGOING,MX_ASSERT,EV_PAST,true),
    F("書く","書いてしまった",MX_ACTIVE,MX_FINISHED,MX_ASSERT,EV_PAST,false),
    F("固定する","固定しておきました",MX_ACTIVE,MX_PREPARED,MX_ASSERT,EV_PAST,false),
    F("並べる","並べてある",MX_ACTIVE,MX_RESULTATIVE,MX_ASSERT,EV_NONPAST,false),
    F("測る","測ってみた",MX_ACTIVE,MX_TRY,MX_ASSERT,EV_PAST,false),
    F("運ぶ","運び続けた",MX_ACTIVE,MX_CONTINUE,MX_ASSERT,EV_PAST,false),
    F("食べる","食べ始めた",MX_ACTIVE,MX_START,MX_ASSERT,EV_PAST,false),
    F("読む","読み終えた",MX_ACTIVE,MX_END,MX_ASSERT,EV_PAST,false),
    F("運ぶ","運んでいった",MX_ACTIVE,MX_DIRECTION_OUT,MX_ASSERT,EV_PAST,false),
    F("運ぶ","運んできた",MX_ACTIVE,MX_DIRECTION_IN,MX_ASSERT,EV_PAST,false),
    F("読む","読むことができた",MX_POTENTIAL,MX_BARE,MX_ASSERT,EV_PAST,false),
    F("調べる","調べてあげた",MX_ACTIVE,MX_BENEFIT_GIVE,MX_ASSERT,EV_PAST,false),
    F("調べる","調べてもらった",MX_ACTIVE,MX_BENEFIT_RECEIVE,MX_ASSERT,EV_PAST,false),
    F("調べる","調べてくれた",MX_ACTIVE,MX_BENEFIT_KURU,MX_ASSERT,EV_PAST,false),
    F("書く","書けば",MX_ACTIVE,MX_BARE,MX_IF,EV_NONPAST,false),
    F("書く","書かなければ",MX_ACTIVE,MX_BARE,MX_IF,EV_NONPAST,true),
    F("書く","書いたら",MX_ACTIVE,MX_BARE,MX_IF,EV_PAST,false),
    F("書く","書かなかったら",MX_ACTIVE,MX_BARE,MX_IF,EV_PAST,true),
    F("書く","書こう",MX_ACTIVE,MX_BARE,MX_WILL,EV_NONPAST,false),
    F("書く","書きましょう",MX_ACTIVE,MX_BARE,MX_WILL,EV_NONPAST,false),
    F("書く","書いてください",MX_ACTIVE,MX_BARE,MX_REQUEST,EV_NONPAST,false),
    F("書く","書かないでください",MX_ACTIVE,MX_BARE,MX_REQUEST,EV_NONPAST,true),
    F("書く","書きたい",MX_ACTIVE,MX_BARE,MX_DESIRE,EV_NONPAST,false),
    F("書く","書きたくなかった",MX_ACTIVE,MX_BARE,MX_DESIRE,EV_PAST,true),
    F("書く","書いてもいい",MX_ACTIVE,MX_BARE,MX_PERMISSION,EV_NONPAST,false)
};
static bool has_form(const Form*f){
    MxMorphs ms={0};if(!mx_conjugate(jr_cspan(f->surface),&ms))return false;
    for(size_t j=0;j<ms.n;j++){
        MxMorph*m=ms.v+j;
        if(!strcmp(m->lex->lemma,f->lemma)&&m->voice==f->v&&m->aspect==f->a&&m->mood==f->mood&&m->tense==f->t&&m->negative==f->neg)return true;
    }
    return false;
}
static void roundtrip(const MxLex*l,MxVoice v,MxAspect a,EvTense t,bool neg,bool polite){
    char text[MX_FORM_MAX];if(!mx_generate(l,v,a,MX_ASSERT,t,neg,polite,text))return;
    Form f={l->lemma,text,v,a,MX_ASSERT,t,neg};result(has_form(&f),text);
}
int main(int argc,char**argv){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    for(size_t j=0;j<sizeof forms/sizeof*forms;j++)result(has_form(forms+j),forms[j].surface);
    for(size_t j=0;j<sizeof cases/sizeof*cases;j++)check(&k,cases[j]);
    size_t n=0;const MxLex *words=mx_lexicon(&n);size_t distinct=0;
    for(size_t j=0;j<n;j++){
        bool unique=true;for(size_t i=0;i<j;i++)if(!strcmp(words[i].lemma,words[j].lemma)){unique=false;break;}
        result(unique,words[j].lemma);distinct+=unique;
        roundtrip(words+j,MX_ACTIVE,MX_BARE,EV_PAST,false,false);
        roundtrip(words+j,MX_ACTIVE,MX_BARE,EV_NONPAST,true,true);
        if(j%5==0){roundtrip(words+j,MX_POTENTIAL,MX_BARE,EV_PAST,false,true);roundtrip(words+j,MX_PASSIVE,MX_BARE,EV_PAST,false,false);roundtrip(words+j,MX_CAUSATIVE,MX_BARE,EV_PAST,false,false);roundtrip(words+j,MX_CAUSATIVE_PASSIVE,MX_BARE,EV_PAST,true,false);}
    }
    static const char*const names[]={"長谷川","森田","作業班","測定班","主任A","岡田"};
    static const char*const objects[]={"治具","測定器","端子","断熱板","金具","制御盤"};
    static const char*const acts[]={"固定","交換","分解","修理","測定","校正"};
    for(size_t j=0;j<6;j++)for(size_t h=0;h<6;h++){
        char b[1024],q[1024];const char*a=acts[(j+h)%6];
        snprintf(b,sizeof b,"%sは%sによって%sされた。",objects[h],names[j],a);snprintf(q,sizeof q,"誰が%sを%sしましたか？",objects[h],a);check(&k,(Case)Y(b,q,names[j]));
        snprintf(b,sizeof b,"%sは%sに%sを%sさせた。",names[j],names[(j+1)%6],objects[h],a);snprintf(q,sizeof q,"%sは誰に%sを%sさせられましたか？",names[(j+1)%6],objects[h],a);check(&k,(Case)Y(b,q,names[j]));
        snprintf(b,sizeof b,"%sは%sを%sできた。",names[j],objects[h],a);snprintf(q,sizeof q,"%sは何を%sすることができましたか？",names[j],a);check(&k,(Case)Y(b,q,objects[h]));
        snprintf(q,sizeof q,"%sは%sを%sしましたか？",names[j],objects[h],a);check(&k,(Case)N(b,q));
    }
    kb_close(&k);
    printf("Japanese morphx independent cases %zu/%zu, distinct lexemes %zu\n",passed,total,distinct);
    if(argc>1&&!strcmp(argv[1],"independent"))return passed==total?0:1;
    static const struct{const char*b,*q,*a;} ordinary[]={
        {"設計図は主任によって描かれた。","誰が設計図を描きましたか？","主任"},
        {"主任は設計図を描いた。","設計図は誰によって描かれましたか？","主任"},
        {"助手は監督に端末を修理させられた。","監督は誰に端末を修理させましたか？","助手"},
        {"学生は資料を読める。","学生は何を読むことができますか？","資料"},
        {"学生は資料を読むことができた。","学生は端末を読むことができますか？",NULL},
        {"主任は配線を直し続けた。","主任は何を直し続けましたか？","配線"},
        {"秋山は高橋に工具を貸した。","高橋は秋山から何を借りましたか？","工具"},
        {"主任は設計図を描いた。","設計図を描いたのは誰ですか？","主任"},
        {"主任が描いた設計図Aは青です。","主任は何を描きましたか？","設計図A"},
        {"主任が描いた設計図Aは青です。主任は設計図Aを描かなかった。","主任は何を描きましたか？",NULL},
        {"研究員は資料を読んだ。","研究員は資料を読んでみましたか？",NULL},
        {"学生は資料を読んだ。","学生は資料を読めますか？",NULL}
    };
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    size_t op=0,on=sizeof ordinary/sizeof*ordinary;
    for(size_t j=0;j<on;j++){
        char input[2048];snprintf(input,sizeof input,"資料：%s\n質問：%s",ordinary[j].b,ordinary[j].q);
        MdChat*c=md_chat_open(&cfg);assert(c);MdChatReply r={0};bool ok=md_chat_turn(c,input,&r);
        bool good=ok&&r.decision_actions&&!r.web_searches&&r.resolved==(ordinary[j].a!=NULL)&&(!ordinary[j].a||strstr(r.text,ordinary[j].a));
        if(!good)printf("ordinary FAIL [%s] got [%s] expected [%s] resolved=%d\n",ordinary[j].q,r.text?r.text:"",ordinary[j].a?ordinary[j].a:"",r.resolved);
        op+=good;md_chat_reply_free(&r);md_chat_close(c);
    }
    printf("Japanese morphx ordinary entry %zu/%zu\n",op,on);
    return passed==total&&op==on?0:1;
}
