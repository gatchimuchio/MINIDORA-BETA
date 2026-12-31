/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_grammar.h"
static const char*const i_words[]={
    "高い","低い","大きい","小さい","長い","短い","広い","狭い","深い","浅い","厚い","薄い","太い","細い","重い","軽い","速い","早い","遅い","近い","遠い","強い","弱い","硬い","固い","堅い","柔らかい","熱い","暑い","寒い","冷たい","暖かい","温かい","涼しい","新しい","古い","若い","明るい","暗い","赤い","青い","白い","黒い","黄色い","丸い","四角い","甘い","辛い","苦い","酸っぱい","塩辛い","美味しい","おいしい","まずい","難しい","易しい","優しい","厳しい","怖い","恐ろしい","痛い","辛い","つらい","悲しい","嬉しい","楽しい","寂しい","さびしい","恥ずかしい","悔しい","懐かしい","面白い","つまらない","忙しい","珍しい","詳しい","正しい","おかしい","怪しい","危ない","危うい","汚い","美しい","可愛い","かわいい","醜い","うるさい","眠い","だるい","鋭い","鈍い","賢い","愚かしい","狡い","ずるい","多い","少ない","欲しい","ほしい","よろしい","悪い","良い","いい","よい","かっこいい","格好いい","気持ちいい","心地よい","頼もしい","たくましい","ありがたい","もったいない","そそっかしい","しつこい","すごい","ひどい","すばらしい","素晴らしい",NULL
};
static const char*const na_words[]={
    "静か","賑やか","にぎやか","きれい","綺麗","美麗","元気","健康","丈夫","便利","不便","簡単","複雑","丁寧","親切","冷静","穏やか","安全","危険","確実","不確実","明確","曖昧","必要","不要","可能","不可能","適切","不適切","妥当","不当","正確","不正確","迅速","慎重","大胆","重要","重大","深刻","軽微","豊か","貧弱","好き","嫌い","得意","苦手","上手","下手","真面目","まじめ","正直","誠実","不誠実","素直","自由","不自由","平等","公平","不公平","公正","不公正","一般的","具体的","抽象的","客観的","主観的","論理的","合理的","効果的","効率的","現実的","積極的","消極的","自動的","代表的","典型的","科学的","技術的","専門的","社会的","個人的","文化的","歴史的","経済的","政治的","心理的","物理的","数学的","自然","不自然","鮮やか","滑らか","なめらか","細か","緩やか","ゆるやか","爽やか","さわやか","華やか","晴れやか","健やか","清らか","朗らか","確か","密か","ひそか","微妙","特殊","普通","特別","立派","優秀","有能","無能","幸福","不幸","幸せ","残念","平和","平穏","孤独","快適","不快","愉快","不愉快","愚か","ばか","馬鹿","奇妙","不思議","有名","無名","新鮮","安価","高価","地味","派手","簡素","豪華","素敵","魅力的",NULL
};
static bool cat(char out[MX_FORM_MAX],const char*a,const char*b){size_t n=strlen(a),m=strlen(b);if(n+m>=MX_FORM_MAX)return false;memmove(out,a,n);memmove(out+n,b,m+1);return true;}
static bool member(JqSpan s,const char*const*x){for(size_t i=0;x[i];i++)if(jq_is(s,x[i]))return true;return false;}
static bool i_form(const JgrRequest*r,JqSpan lemma,char out[MX_FORM_MAX]){
    char stem[MX_FORM_MAX],base[MX_FORM_MAX];if(!jq_copy(lemma,base,sizeof base))return false;
    if(!jq_cut_suffix(&lemma,"い")||!jq_copy(lemma,stem,sizeof stem))return false;
    /* いい and its lexicalized compounds have a よ- inflectional stem. */
    if(!strcmp(base,"いい"))strcpy(stem,"よ");
    else if(!strcmp(base,"かっこいい"))strcpy(stem,"かっこよ");
    else if(!strcmp(base,"格好いい"))strcpy(stem,"格好よ");
    else if(!strcmp(base,"気持ちいい"))strcpy(stem,"気持ちよ");
    if(!strcmp(base,"良い"))strcpy(stem,"良");
    switch(r->special){
        case JGR_TE:return cat(out,stem,"くて");
        case JGR_STEM:return cat(out,stem,"");
        case JGR_RENYO:{int n=snprintf(out,MX_FORM_MAX,"%sく・%sかっ",stem,stem);return n>0&&n<(int)MX_FORM_MAX;}
        case JGR_ATTR:return cat(out,base,"");
        case JGR_ADVERB:return cat(out,stem,"く");
        case JGR_MIZEN:return cat(out,stem,"かろ");
        case JGR_NOMINAL:return cat(out,stem,"さ");
        case JGR_TYPE:return cat(out,"形容詞活用","");
        case JGR_WORDCLASS:return cat(out,"形容詞","");
        case JGR_FINITE:break;default:return false;
    }
    if(r->voice!=MX_ACTIVE||r->aspect!=MX_BARE)return false;
    if(r->mood==MX_IF){
        if(r->polite)return false;
        if(r->tense==EV_PAST)return cat(out,stem,r->negative?"くなかったら":"かったら");
        return cat(out,stem,r->negative?"くなければ":"ければ");
    }
    if(r->mood!=MX_ASSERT)return false;
    if(r->negative)return cat(out,stem,r->polite?(r->tense==EV_PAST?"くありませんでした":"くありません"):(r->tense==EV_PAST?"くなかった":"くない"));
    if(r->tense==EV_PAST)return cat(out,stem,r->polite?"かったです":"かった");
    return cat(out,base,r->polite?"です":"");
}
static bool na_form(const JgrRequest*r,JqSpan lemma,char out[MX_FORM_MAX]){
    char stem[MX_FORM_MAX];if(!jq_copy(lemma,stem,sizeof stem))return false;
    switch(r->special){
        case JGR_TE:return cat(out,stem,"で");
        case JGR_STEM:return cat(out,stem,"");
        case JGR_RENYO:{int n=snprintf(out,MX_FORM_MAX,"%sだっ・%sで・%sに",stem,stem,stem);return n>0&&n<(int)MX_FORM_MAX;}
        case JGR_ATTR:return cat(out,stem,"な");
        case JGR_ADVERB:return cat(out,stem,"に");
        case JGR_MIZEN:return cat(out,stem,"だろ");
        case JGR_NOMINAL: /* さ名詞 is productive only within lexicalized cases. */
            if(jq_is(lemma,"静か")||jq_is(lemma,"便利")||jq_is(lemma,"正確")||jq_is(lemma,"重要")||jq_is(lemma,"安全")||jq_is(lemma,"危険")||jq_is(lemma,"丁寧")||jq_is(lemma,"豊か")||jq_is(lemma,"確か"))return cat(out,stem,"さ");
            return false;
        case JGR_TYPE:return cat(out,"形容動詞活用（ダ型）","");
        case JGR_WORDCLASS:return cat(out,"形容動詞","");
        case JGR_FINITE:break;default:return false;
    }
    if(r->voice!=MX_ACTIVE||r->aspect!=MX_BARE)return false;
    if(r->mood==MX_IF){if(r->polite)return false;return cat(out,stem,r->negative?(r->tense==EV_PAST?"ではなかったら":"でなければ"):(r->tense==EV_PAST?"だったら":"なら"));}
    if(r->mood!=MX_ASSERT)return false;
    if(r->negative)return cat(out,stem,r->polite?(r->tense==EV_PAST?"ではありませんでした":"ではありません"):(r->tense==EV_PAST?"ではなかった":"ではない"));
    return cat(out,stem,r->polite?(r->tense==EV_PAST?"でした":"です"):(r->tense==EV_PAST?"だった":"だ"));
}
bool jgr_adjective(const JgrRequest*r,char out[MX_FORM_MAX]){
    if(r->kind==JGR_VERB||r->kind==JGR_NOUN||r->voice!=MX_ACTIVE||r->aspect!=MX_BARE)return false;
    JqSpan s=r->lemma;
    /* Registered lexical items, not 'anything ending in い'. */
    if(r->kind!=JGR_NA&&member(s,i_words)){
        if(!jq_ends(s,"い")||jq_find(s,"でない"))return false;
        return i_form(r,s,out);
    }
    (void)jq_cut_suffix(&s,"だ");
    if(r->kind!=JGR_ADJ&&member(s,na_words))return na_form(r,s,out);
    return false;
}
