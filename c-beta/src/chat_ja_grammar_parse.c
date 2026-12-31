/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_grammar.h"
enum {S_VOICE=1,S_ASP=2,S_MOOD=4,S_TIME=8,S_NEG=16,S_POLITE=32,S_SPECIAL=64,S_POS=128,S_PLAIN=256};
static bool pre(JqSpan*s,const char*p){if(!jq_starts(*s,p))return false;s->a+=strlen(p);return true;}
static bool exact(JqSpan*s,const char*p){return pre(s,p);}
static bool lemma_ok(JqSpan s){
    return jq_len(s)>0&&jq_len(s)<MX_FORM_MAX&&!jq_find(s,"\n")&&!jq_find(s,"。")&&!jq_find(s,"、")&&!jq_find(s,"？")&&!jq_find(s,"「")&&!jq_find(s,"」")&&!jq_find(s,"『")&&!jq_find(s,"』");
}
static bool read_lemma(JqSpan*s,JgrRequest*r){
    if(pre(s,"形容動詞"))r->kind=JGR_NA;else if(pre(s,"形容詞"))r->kind=JGR_ADJ;else if(pre(s,"動詞"))r->kind=JGR_VERB;else if(pre(s,"名詞"))r->kind=JGR_NOUN;
    bool open1=pre(s,"「"),open2=!open1&&pre(s,"『");
    if(open1||open2){
        const char*z=jq_find(*s,open1?"」":"』");if(!z)return false;
        r->lemma=(JqSpan){s->a,z};s->a=z+3;
        if(!pre(s,"の")&&!pre(s,"を"))return false;
    }else{
        JqSpan a,b;if(!jq_split(*s,"を",&a,&b)&&!jq_split(*s,"の",&a,&b)){
            const char*p=jq_find(*s,"の");if(!p||p==s->a)return false;a=(JqSpan){s->a,p};b=(JqSpan){p+3,s->z};
        }
        r->lemma=jq_trim(a);*s=b;
    }
    return lemma_ok(r->lemma);
}
static bool assign(JgrRequest*r,unsigned tag,int value){
    if(r->seen&tag)return false;
    r->seen|=tag;
    switch(tag){
        case S_VOICE:r->voice=(MxVoice)value;break;case S_ASP:r->aspect=(MxAspect)value;break;
        case S_MOOD:r->mood=(MxMood)value;break;case S_TIME:r->tense=(EvTense)value;break;
        case S_NEG:r->negative=true;break;case S_POLITE:r->polite=true;break;
        case S_SPECIAL:r->special=(JgrSpecial)value;break;case S_POS:case S_PLAIN:break;
        default:return false;
    }
    return true;
}
static const struct{const char*name;unsigned tag;int value;} terms[]={
    {"使役受身",S_VOICE,MX_CAUSATIVE_PASSIVE},{"使役受け身",S_VOICE,MX_CAUSATIVE_PASSIVE},{"使役受動",S_VOICE,MX_CAUSATIVE_PASSIVE},
    {"受け身",S_VOICE,MX_PASSIVE},{"受身",S_VOICE,MX_PASSIVE},{"受動",S_VOICE,MX_PASSIVE},{"可能",S_VOICE,MX_POTENTIAL},{"使役",S_VOICE,MX_CAUSATIVE},{"能動",S_VOICE,MX_ACTIVE},
    {"進行",S_ASP,MX_ONGOING},{"完了",S_ASP,MX_FINISHED},{"準備",S_ASP,MX_PREPARED},{"結果状態",S_ASP,MX_RESULTATIVE},{"試行",S_ASP,MX_TRY},{"継続",S_ASP,MX_CONTINUE},{"開始",S_ASP,MX_START},{"終了",S_ASP,MX_END},
    {"意向",S_MOOD,MX_WILL},{"意志",S_MOOD,MX_WILL},{"願望",S_MOOD,MX_DESIRE},{"希望",S_MOOD,MX_DESIRE},{"依頼",S_MOOD,MX_REQUEST},{"義務",S_MOOD,MX_OBLIGATION},{"許可",S_MOOD,MX_PERMISSION},
    {"条件",S_MOOD,MX_IF},{"仮定",S_MOOD,MX_IF},{"ば形",S_MOOD,MX_IF},{"たら形",S_MOOD,MX_IF},
    {"非過去",S_TIME,EV_NONPAST},{"現在",S_TIME,EV_NONPAST},{"過去",S_TIME,EV_PAST},{"否定",S_NEG,1},{"肯定",S_POS,1},{"丁寧",S_POLITE,1},{"ます形",S_POLITE,1},{"普通",S_PLAIN,1},{"常体",S_PLAIN,1},
    {"辞書形",S_SPECIAL,JGR_FINITE},{"終止形",S_SPECIAL,JGR_FINITE},{"て形",S_SPECIAL,JGR_TE},{"テ形",S_SPECIAL,JGR_TE},{"た形",S_TIME,EV_PAST},{"ない形",S_NEG,1},
    {"連用形",S_SPECIAL,JGR_RENYO},{"語幹",S_SPECIAL,JGR_STEM},{"連体形",S_SPECIAL,JGR_ATTR},{"命令形",S_SPECIAL,JGR_IMPERATIVE},{"禁止形",S_SPECIAL,JGR_PROHIBIT},{"未然形",S_SPECIAL,JGR_MIZEN},{"副詞形",S_SPECIAL,JGR_ADVERB},{"名詞化",S_SPECIAL,JGR_NOMINAL},
    {"尊敬語",S_SPECIAL,JGR_HONOR},{"謙譲語I",S_SPECIAL,JGR_HUMBLE_I},{"謙譲語Ⅰ",S_SPECIAL,JGR_HUMBLE_I},{"謙譲語II",S_SPECIAL,JGR_DEFERENCE},{"謙譲語Ⅱ",S_SPECIAL,JGR_DEFERENCE},{"謙譲語",S_SPECIAL,JGR_HUMBLE},{"丁重語",S_SPECIAL,JGR_DEFERENCE},{"敬語",S_SPECIAL,JGR_AMBIG_HONOR},
    {"活用の種類",S_SPECIAL,JGR_TYPE},{"活用型",S_SPECIAL,JGR_TYPE},{"品詞",S_SPECIAL,JGR_WORDCLASS}
};
/* Ownership needs an actual grammatical coordinate, not just the presence
   of a word like '可能' in a general question. */
bool jgr_parse(const char*q,JgrRequest*r,bool*recognized){
    *recognized=false;memset(r,0,sizeof *r);r->tense=EV_NONPAST;r->voice=MX_ACTIVE;r->aspect=MX_BARE;r->mood=MX_ASSERT;
    if(!q||strlen(q)>CHAT_QUERY_MAX||!chat_utf8(q)||!jq_japanese(q))return false;
    JqSpan s=jq_question(q);bool transform=jq_cut_suffix(&s,"にしてください")||jq_cut_suffix(&s,"にして")||jq_cut_suffix(&s,"に変換して")||jq_cut_suffix(&s,"に直して");
    if(!transform)(void)(jq_cut_suffix(&s,"を教えてください")||jq_cut_suffix(&s,"を教えて")||jq_cut_suffix(&s,"は何")||jq_cut_suffix(&s,"はどれ")||jq_cut_suffix(&s,"は"));
    if(!read_lemma(&s,r))return false;
    JqSpan desc=s;bool explicit=transform||jq_find(desc,"否定過去")||jq_find(desc,"肯定過去")||jq_find(desc,"形")||jq_find(desc,"語")||jq_find(desc,"品詞")||jq_find(desc,"活用")||jq_find(desc,"名詞化")||jq_find(desc,"語幹");
    if(!explicit)return false;
    bool found=false,contradiction=false;while(jq_len(s)){

        /* Longest match; 謙譲語II must not consume the I form first. */
        size_t pick=0,n=0;for(size_t i=0;i<sizeof terms/sizeof *terms;i++)if(jq_starts(s,terms[i].name)&&strlen(terms[i].name)>n){pick=i;n=strlen(terms[i].name);}
        if(!n){*recognized=false;return false;}
        const char*name=terms[pick].name;if(!assign(r,terms[pick].tag,terms[pick].value))contradiction=true;
        if(!strcmp(name,"たら形")){if(!assign(r,S_TIME,EV_PAST))contradiction=true;}
        if(!strcmp(name,"依頼"))r->polite=true;
        s.a+=n;found=true;
        if(!jq_ends(jq_span(name),"形"))(void)exact(&s,"形");
        if(jq_len(s)){bool sep=pre(&s,"の")||pre(&s,"・")||pre(&s,"、");if(sep&&!jq_len(s)){*recognized=true;return false;}}
    }
    *recognized=found;
    if(contradiction||((r->seen&S_NEG)&&(r->seen&S_POS))||(r->polite&&(r->seen&S_PLAIN)))return false;
    if(r->special!=JGR_FINITE&&(r->seen&(S_ASP|S_MOOD|S_TIME|S_NEG|S_POLITE|S_POS|S_PLAIN)))return false;
    if(r->special>=JGR_TYPE&&(r->seen&S_VOICE))return false;
    return found;
}
