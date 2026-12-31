/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_grammar.h"
static bool cat(char out[MX_FORM_MAX],const char*a,const char*b){size_t n=strlen(a),m=strlen(b);if(n+m>=MX_FORM_MAX)return false;memmove(out,a,n);memmove(out+n,b,m+1);return true;}
static bool strip(char out[MX_FORM_MAX],const char*end){size_t n=strlen(out),m=strlen(end);if(m>n||strcmp(out+n-m,end))return false;out[n-m]=0;return true;}
static const MxLex *lookup(JqSpan lemma){
    size_t n=0;const MxLex*all=mx_lexicon(&n);const MxLex*found=NULL;
    for(size_t i=0;i<n;i++)if(jq_is(lemma,all[i].lemma)){
        if(found&&(found->cls!=all[i].cls||found->frame!=all[i].frame))return NULL;
        found=all+i;
    }
    /* 'する' itself is a productive independent verb even if the lexicon has
       only registered compound サ変 predicates. Kana spelling is explicit. */
    static const MxLex extra[]={{"する",MX_SURU,MX_TRANS,NULL},{"くる",MX_KURU,MX_INTRANS|MX_TO|MX_FROM|MX_PATH,NULL},{"いく",MX_IKU,MX_INTRANS|MX_TO|MX_FROM|MX_PATH,NULL}};
    if(!found)for(size_t i=0;i<sizeof extra/sizeof *extra;i++)if(jq_is(lemma,extra[i].lemma))found=extra+i;
    return found;
}
static bool generate(const MxLex*l,const JgrRequest*r,MxMood m,EvTense t,bool neg,bool pol,char out[MX_FORM_MAX]){
    /* mx shares the kanji skeleton of 来る. Preserve user spelling explicitly;
       do not replace unrelated 見る verbs by kana. */
    if(!mx_generate(l,r->voice,r->aspect,m,t,neg,pol,out))return false;
    if(!strcmp(l->lemma,"くる")&&jq_starts(jq_span(out),"来")){
        const char*rest=out+3;const char*stem=NULL;
        if(r->voice==MX_POTENTIAL||r->voice==MX_PASSIVE||r->voice==MX_CAUSATIVE||r->voice==MX_CAUSATIVE_PASSIVE)stem="こ";
        else if(r->aspect!=MX_BARE)stem="き";
        else if(m==MX_IF&&t==EV_NONPAST&&!neg)stem="く";
        else if(m==MX_WILL&&!pol)stem="こ";
        else if(m==MX_ASSERT&&t==EV_NONPAST&&!neg&&!pol)stem="く";
        else if(neg&&!pol&&m!=MX_DESIRE)stem="こ";
        else stem="き";
        char tmp[MX_FORM_MAX];if(!cat(tmp,stem,rest))return false;strcpy(out,tmp);
    }
    return true;
}
static bool renyo(const MxLex*l,const JgrRequest*r,char out[MX_FORM_MAX]){return generate(l,r,MX_ASSERT,EV_NONPAST,false,true,out)&&strip(out,"ます");}
static bool command(const MxLex*l,const JgrRequest*r,char out[MX_FORM_MAX]){
    if(r->voice!=MX_ACTIVE){if(!generate(l,r,MX_ASSERT,EV_NONPAST,false,false,out)||!strip(out,"る"))return false;return cat(out,out,"ろ");}
    if(l->cls==MX_KURU)return cat(out,!strcmp(l->lemma,"くる")?"こい":"来い","");
    if(l->cls==MX_SURU){if(!cat(out,l->lemma,"")||!strip(out,"する"))return false;return cat(out,out,"しろ");}
    if(l->cls==MX_ICHIDAN){if(!cat(out,l->lemma,"")||!strip(out,"る"))return false;return cat(out,out,"ろ");}
    /* 五段の命令は仮定形から「ば」を除いた語面。 */
    return generate(l,r,MX_IF,EV_NONPAST,false,false,out)&&strip(out,"ば");
}
static bool mizen(const MxLex*l,const JgrRequest*r,char out[MX_FORM_MAX]){
    if(!strcmp(l->lemma,"ある"))return false; /* ない is suppletive, not the stem */
    char a[MX_FORM_MAX],b[MX_FORM_MAX];if(!generate(l,r,MX_ASSERT,EV_NONPAST,true,false,a)||!strip(a,"ない"))return false;
    if(r->voice!=MX_ACTIVE||l->cls==MX_ICHIDAN||l->cls==MX_KURU)return cat(out,a,"");
    if(l->cls==MX_SURU){if(!cat(out,l->lemma,"")||!strip(out,"する"))return false;char base[MX_FORM_MAX];strcpy(base,out);int n=snprintf(out,MX_FORM_MAX,"%sし・%sせ・%sさ",base,base,base);return n>0&&n<(int)MX_FORM_MAX;}
    if(!generate(l,r,MX_WILL,EV_NONPAST,false,false,b)||!strip(b,"う"))return false;
    int n=snprintf(out,MX_FORM_MAX,"%s・%s",a,b);return n>0&&n<(int)MX_FORM_MAX;
}
bool jgr_verb(const JgrRequest*r,char out[MX_FORM_MAX]){
    if(r->kind==JGR_ADJ||r->kind==JGR_NA||r->kind==JGR_NOUN)return false;
    const MxLex*l=lookup(r->lemma);if(!l)return false;
    switch(r->special){
        case JGR_FINITE:return generate(l,r,r->mood,r->tense,r->negative,r->polite,out);
        case JGR_ATTR:return generate(l,r,MX_ASSERT,EV_NONPAST,false,false,out);
        case JGR_TE:return generate(l,r,MX_REQUEST,EV_NONPAST,false,true,out)&&strip(out,"ください");
        case JGR_RENYO:return renyo(l,r,out);
        case JGR_STEM:if(r->voice!=MX_ACTIVE)return false;if(l->cls==MX_KURU||l->cls==MX_SURU)return false;
            if(!cat(out,l->lemma,"")||strlen(out)<3)return false;
            out[strlen(out)-3]=0;return *out!=0;
        case JGR_IMPERATIVE:return command(l,r,out);
        case JGR_PROHIBIT:return generate(l,r,MX_ASSERT,EV_NONPAST,false,false,out)&&cat(out,out,"な");
        case JGR_MIZEN:return mizen(l,r,out);
        case JGR_NOMINAL:return generate(l,r,MX_ASSERT,EV_NONPAST,false,false,out)&&cat(out,out,"こと");
        case JGR_TYPE:{
            static const char*const types[]={"ワ行五段活用","カ行五段活用","ガ行五段活用","サ行五段活用","タ行五段活用","ナ行五段活用","バ行五段活用","マ行五段活用","ラ行五段活用","一段活用","サ行変格活用","カ行変格活用","カ行五段活用（音便例外）"};return cat(out,types[l->cls],"");}
        case JGR_WORDCLASS:return cat(out,"動詞","");
        default:return false;
    }
}
