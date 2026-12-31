/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_read_private.h"

static bool one_of(JaReadSpan s,const char*const*words,size_t n){
    for(size_t i=0;i<n;i++)if(jr_is(s,words[i]))return true;
    return false;
}
static bool suffix_one_of(JaReadSpan s,const char*const*words,size_t n){
    for(size_t i=0;i<n;i++)if(jr_suffix(s,words[i]))return true;
    return false;
}
static bool dictionary(const Knowledge*k,JaReadSpan s,unsigned pos){
    if(!k||!k->lexicon||!s.n||s.n>=128)return false;
    char word[128];memcpy(word,s.s,s.n);word[s.n]=0;
    LexSenses m={0};
    return lexicon_senses(k->lexicon,word,LEX_JA,pos,&m)&&m.n&&!m.limited;
}
static bool atom_script(JaReadSpan s){
    if(!s.n||s.n>192)return false;
    bool content=false,h=false;
    for(size_t i=0;i<s.n;){
        uint32_t cp;size_t z;
        if(!jr_codepoint(s,i,&cp,&z))return false;
        if(cp>=0x3041&&cp<=0x3096)h=true;
        else if((cp>=0x3400&&cp<=0x9fff)||(cp>=0x20000&&cp<=0x2fa1f)||
            (cp>=0x30a1&&cp<=0x30fa)||cp==0x30fc||cp==0x3005||cp==0x30fb||
            (cp>=0xff10&&cp<=0xff19)||(cp>=0xff21&&cp<=0xff3a)||(cp>=0xff41&&cp<=0xff5a)||
            (cp<128&&isalnum((unsigned char)cp)))content=true;
        else if(cp!='-'&&cp!='_'&&cp!='.'&&cp!=0xff0e&&cp!='%'&&cp!=0xff05&&cp!=0x00b0&&cp!=0x2103&&cp!=0x2109&&cp!=0x00b5&&cp!=0x03bc&&cp!=0x03a9&&cp!=0x03c9)
            return false;
        i+=z;
    }
    return content&&!h;
}
static bool nominal_simple(const Knowledge*k,JaReadSpan s){
    if(atom_script(s))return true;
    if(dictionary(k,s,LEX_NOUN))return true;
    const char*const honorific[]={"さん","氏","様"};
    for(size_t j=0;j<sizeof honorific/sizeof*honorific;j++){
        JaReadSpan v=s;if(jr_cut_tail(&v,honorific[j])&&v.n&&atom_script(v))return true;
    }
    /* 指示語・所有節は別の実在主体へ推測で変換しない。 */
    return false;
}
int jr_interrogative(JaReadSpan s,JaReadRole r){
    static const char*const what[]={"何","なに","どれ","どの物","どの対象","何物"};
    static const char*const who[]={"誰","だれ","どなた","どの人","どの担当者"};
    static const char*const where[]={"どこ","何処","どの場所","どの施設","どの地点"};
    static const char*const when[]={"いつ","何時","何日","何月","何年","どの時点"};
    static const char*const method[]={"何","なに","どんな道具","何の道具","どの工具","どの方法","どの手段","何の手段"};
    static const char*const manner[]={"どのよう","どんなふう","どう","どんな方法"};
    if(one_of(s,who,sizeof who/sizeof*who)){
        return r==JR_SUBJECT||r==JR_OBJECT||r==JR_DESTINATION||r==JR_ORIGIN||r==JR_COMPANION?(int)r:JR_NO_ASK;
    }
    if(one_of(s,where,sizeof where/sizeof*where)){
        return r==JR_PLACE||r==JR_DESTINATION||r==JR_ORIGIN||r==JR_ENDPOINT?(int)r:JR_NO_ASK;
    }
    if(one_of(s,when,sizeof when/sizeof*when))return r==JR_TIME?JR_TIME:JR_NO_ASK;
    if(one_of(s,method,sizeof method/sizeof*method)&&r==JR_INSTRUMENT)return JR_INSTRUMENT;
    if(one_of(s,manner,sizeof manner/sizeof*manner)&&r==JR_MANNER)return JR_MANNER;
    if(one_of(s,what,sizeof what/sizeof*what))return r==JR_OBJECT||r==JR_SUBJECT||r==JR_RESULT||r==JR_TOPIC||r==JR_CAUSE?(int)r:JR_NO_ASK;
    if(jr_is(s,"なぜ")||jr_is(s,"何故")||jr_is(s,"どうして"))return r==JR_CAUSE?JR_CAUSE:JR_NO_ASK;
    return JR_NO_ASK;
}
bool jr_nominal_atom(const Knowledge*k,JaReadSpan s,bool query){
    s=jr_trim(s);
    if(!s.n||s.n>192)return false;
    /* 文脈未解決の指示・量化・時間相対表現を固有実体とは扱わない。 */
    static const char*const deny[]={"私","僕","俺","自分","あなた","彼","彼女","我々","弊社","当社","それ","これ","あれ","ここ","そこ","あそこ","こちら","そちら","前者","後者","みんな","全員","誰か","何か","どこか","どれか","ある","何らか","いくつか","全部"};
    if(one_of(s,deny,sizeof deny/sizeof*deny))return false;
    static const char*const time_prefix[]={"一昨日","昨日","今日","明日","明後日","今朝","昨夜","先週","今週","来週","先月","今月","来月","昨年","今年","来年"};
    for(size_t j=0;j<sizeof time_prefix/sizeof*time_prefix;j++)if(s.n>strlen(time_prefix[j])&&jr_prefix(s,time_prefix[j]))return false;
    if(jr_prefix(s,"その")||jr_prefix(s,"この")||jr_prefix(s,"あの")||jr_prefix(s,"どの")||
        jr_prefix(s,"そんな")||jr_prefix(s,"こんな")||jr_prefix(s,"あんな"))return false;
    for(int r=0;r<JR_ROLE_COUNT;r++)if(jr_interrogative(s,(JaReadRole)r)>=0)return query;
    if(jr_contains(s,"だけ")||jr_contains(s,"のみ")||jr_contains(s,"など")||
       jr_contains(s,"または")||jr_contains(s,"かつ")||jr_contains(s,"なかった"))return false;
    if(nominal_simple(k,s))return true;
    /* 既知の名詞・未知の漢字/片仮名名詞を「の」の鎖として保持する。 */
    for(size_t i=0;i<s.n;){
        uint32_t cp;size_t n;if(!jr_codepoint(s,i,&cp,&n))return false;
        (void)cp;
        if(i&&jr_prefix((JaReadSpan){s.s+i,s.n-i},"の")&&i+3<s.n){
            JaReadSpan left={s.s,i},right={s.s+i+3,s.n-i-3};
            if(nominal_simple(k,jr_trim(left))&&jr_nominal_atom(k,right,false))return true;
        }
        i+=n;
    }
    return false;
}
bool jr_time_span(JaReadSpan s){
    static const char*const t[]={"一昨日","昨日","今日","明日","明後日","今朝","昨朝","昨夜","今夜","先週","今週","来週","先月","今月","来月","昨年","今年","来年","正午","午前","午後","早朝","夕方","朝","昼","夜","現在","当時","昔","後日","日前","月曜日","火曜日","水曜日","木曜日","金曜日","土曜日","日曜日","いつ","何時","何日","何月","何年","どの時点"};
    if(one_of(s,t,sizeof t/sizeof*t))return true;
    /* 日付・時刻・期間の座標を数字と単位から直接識別。任意の数値は時刻にしない。 */
    bool num=false,unit=false;
    size_t i=0;
    while(i<s.n){
        uint32_t cp;size_t z;if(!jr_codepoint(s,i,&cp,&z))return false;
        if((cp>='0'&&cp<='9')||(cp>=0xff10&&cp<=0xff19)||cp==0x4e00||cp==0x4e8c||cp==0x4e09||cp==0x56db||cp==0x4e94||cp==0x516d||cp==0x4e03||cp==0x516b||cp==0x4e5d||cp==0x5341||cp==0x767e||cp==0x5343||cp==0x96f6){num=true;i+=z;continue;}
        JaReadSpan rest={s.s+i,s.n-i};
        static const char*const labels[]={"時間","週間","か月","ヶ月","年度","年","月","日","時","分","秒","半","前","後","間","午前","午後"};
        size_t n=0;for(size_t j=0;j<sizeof labels/sizeof*labels;j++)if(jr_prefix(rest,labels[j])){n=strlen(labels[j]);break;}
        if(n){unit=true;i+=n;continue;}
        if(cp=='/'||cp=='-'||cp==':'){i+=z;continue;}
        return false;
    }
    return num&&unit;
}
bool jr_place_span(const Knowledge*k,JaReadSpan s){
    const char*const where[]={"どこ","何処","どの場所","どの施設","どの地点"};
    if(one_of(s,where,sizeof where/sizeof*where))return true;
    if(!jr_nominal_atom(k,s,false))return false;
    /* 助詞「で」を道具から場所へ推測で置換しない。明示位置名と
       地理/施設名の形態標識だけを受理する。 */
    static const char*const suf[]={"場所","地点","施設","市","町","村","区","県","都","府","郡","国","室","階","駅","港","空港","工場","作業場","会場","公園","庭","庭園","学校","大学","病院","診療所","倉庫","店舗","店","工房","山","島","川","海","広場","会館","研究所","事務所","営業所","棟","ビル","基地","地下","地上","屋上","屋内","屋外","室内","車内","船内","台所","浴室","構内","現場","敷地","道路","路上","海岸","浜","岸","橋","図書館","美術館","博物館","自宅","実家","部屋","教室","格納庫","車庫","駐車場","本社","支社","支店","本店","ホール","センター","ホテル","キッチン","ロビー","体育館","競技場","球場"};
    return suffix_one_of(s,suf,sizeof suf/sizeof*suf);
}
bool jr_tool_span(const Knowledge*k,JaReadSpan s){
    if(!jr_nominal_atom(k,s,false))return false;
    static const char*const tools[]={"工具","治具","計器","測定器","機械","装置","計算機","端末","パソコン","ドライバー","スパナ","レンチ","ハンマー","ノギス","鍵","筆","ペン","カメラ","ハサミ","鋏","ナイフ","針","センサー","試験機","測定機","クレーン","台車","ポンプ","ブラシ","刷毛","定規","ファイル","研磨機","電動機","電流計","電圧計","温度計","テスター","ドリル","板","棒","ロープ","紐"};
    return suffix_one_of(s,tools,sizeof tools/sizeof*tools);
}
bool jr_manner_span(const Knowledge*k,JaReadSpan s){
    const char*const q[]={"どのよう","どんなふう","どう","どんな方法"};
    if(one_of(s,q,sizeof q/sizeof*q))return true;
    const char*const a[]={"慎重","丁寧","静か","安全","迅速","正確","簡潔","厳密","厳格","着実","確実","柔軟","適切","緩やか","穏やか","鮮明","精密","明確","詳細","容易","円滑","均等","平等","個別","同時","順番","手動","自動","独立","直接","間接","共同","一斉","連続","反復","限定","段階的","定期的","継続的","逐次的","機械的","効率的","計画的"};
    return one_of(s,a,sizeof a/sizeof*a)||dictionary(k,s,LEX_ADJ);
}
bool jr_frame_bind(JaReadFrame*f,JaReadRole r,JaReadSpan v,bool query){
    if(f->role[r].n||f->ask==(int)r)return false;
    int ask=jr_interrogative(v,r);
    if(ask>=0){
        if(!query||f->ask>=0)return false;
        f->ask=ask;
    }else f->role[r]=v;
    return true;
}
bool jr_frame_same(const JaReadFrame*a,const JaReadFrame*b){
    if(a->kind!=b->kind||a->tense!=b->tense||a->aspect!=b->aspect||a->negative!=b->negative||a->ask!=b->ask||
       strcmp(a->predicate,b->predicate)||!jr_eq(a->attribute,b->attribute))return false;
    for(size_t i=0;i<JR_ROLE_COUNT;i++)if(!jr_eq(a->role[i],b->role[i]))return false;
    return true;
}
