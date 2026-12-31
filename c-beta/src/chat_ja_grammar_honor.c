/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_grammar.h"
/* Respect/humility have different social directions. These are explicit
   lexical correspondence entries, not a guess about speaker or addressee.
   Alternative meanings remain unresolved rather than selecting silently. */
static const struct{const char *base,*respect,*humble,*defer;} entries[]={
    {"言う","おっしゃる","申し上げる","申す"}, {"話す","お話しになる","お話しする",NULL},
    {"見る","ご覧になる","拝見する",NULL}, {"聞く","お聞きになる",NULL,NULL},
    {"尋ねる","お尋ねになる","伺う",NULL},{"質問する","ご質問なさる","お尋ねする",NULL},
    {"食べる","召し上がる","いただく",NULL},{"飲む","召し上がる","いただく",NULL},
    {"する","なさる",NULL,"いたす"},{"行く","いらっしゃる","伺う","参る"},
    {"来る","いらっしゃる",NULL,"参る"},{"いる","いらっしゃる",NULL,"おる"},
    {"会う","お会いになる","お目にかかる",NULL},{"知る","ご存じである","存じ上げる","存じる"},
    {"思う",NULL,NULL,"存じる"},{"もらう",NULL,"いただく",NULL},{"受け取る","お受け取りになる","拝受する",NULL},
    {"読む","お読みになる","拝読する",NULL},{"書く","お書きになる",NULL,NULL},
    {"教える","お教えになる","お教えする",NULL},{"伝える","お伝えになる","お伝えする",NULL},
    {"渡す","お渡しになる","お渡しする",NULL},{"送る","お送りになる","お送りする",NULL},
    {"待つ","お待ちになる","お待ちする",NULL},{"借りる","お借りになる","お借りする",NULL},
    {"貸す","お貸しになる","お貸しする",NULL},{"あげる",NULL,"差し上げる",NULL},
    {"くれる","くださる",NULL,NULL},{"寝る","お休みになる",NULL,NULL},
    {"帰る","お帰りになる",NULL,NULL},{"休む","お休みになる",NULL,NULL},
    {"持つ","お持ちになる",NULL,NULL},{"使う","お使いになる",NULL,NULL},
    {"選ぶ","お選びになる",NULL,NULL},{"買う","お買いになる",NULL,NULL},
    {"売る","お売りになる",NULL,NULL},{"作る","お作りになる",NULL,NULL},
    {"確認する","ご確認なさる",NULL,"確認いたす"},{"説明する","ご説明なさる","ご説明する",NULL},
    {"報告する","ご報告なさる","ご報告する",NULL},{"連絡する","ご連絡なさる","ご連絡する",NULL},
    {"案内する","ご案内なさる","ご案内する",NULL},{"紹介する","ご紹介なさる","ご紹介する",NULL},
    {"相談する","ご相談なさる","ご相談する",NULL},{"訪問する","ご訪問なさる","伺う",NULL}
};
bool jgr_honor(const JgrRequest*r,char out[MX_FORM_MAX]){
    if(r->kind!=JGR_AUTO&&r->kind!=JGR_VERB)return false;
    if(r->special!=JGR_HONOR&&r->special!=JGR_HUMBLE&&r->special!=JGR_HUMBLE_I&&r->special!=JGR_DEFERENCE)return false;
    for(size_t i=0;i<sizeof entries/sizeof *entries;i++)if(jq_is(r->lemma,entries[i].base)){
        if(r->special==JGR_HUMBLE&&entries[i].humble&&entries[i].defer){
            int n=snprintf(out,MX_FORM_MAX,"%s（謙譲語I）・%s（謙譲語II）",entries[i].humble,entries[i].defer);return n>0&&n<(int)MX_FORM_MAX;
        }
        const char*s=r->special==JGR_HONOR?entries[i].respect:r->special==JGR_HUMBLE_I?entries[i].humble:r->special==JGR_DEFERENCE?entries[i].defer:entries[i].humble?entries[i].humble:entries[i].defer;
        if(!s||strlen(s)>=MX_FORM_MAX)return false;
        strcpy(out,s);return true;
    }
    return false;
}
