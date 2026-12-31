/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_read_private.h"

typedef struct{const char*s;EvTense t;bool neg;} Surface;
static const Surface copulas[]={
    {"ではありませんでした",EV_PAST,true},{"じゃありませんでした",EV_PAST,true},
    {"ではなかった",EV_PAST,true},{"じゃなかった",EV_PAST,true},{"でなかった",EV_PAST,true},
    {"ではありません",EV_NONPAST,true},{"じゃありません",EV_NONPAST,true},
    {"ではない",EV_NONPAST,true},{"じゃない",EV_NONPAST,true},
    {"であった",EV_PAST,false},{"でした",EV_PAST,false},{"だった",EV_PAST,false},
    {"である",EV_NONPAST,false},{"です",EV_NONPAST,false},{"だ",EV_NONPAST,false}
};
static bool is_nominal_question(JaReadSpan s){
    static const char*const w[]={"何","なに","誰","だれ","どれ","いくつ","何歳","何色","何人","何kg","何キロ","何リットル","何円","何メートル","何センチ","何度","何個","何台","何本","何枚","何冊","どのくらい","どんな","どのよう","どのようなもの","どんなもの","どう"};
    for(size_t i=0;i<sizeof w/sizeof*w;i++)if(jr_is(s,w[i]))return true;
    return false;
}
static bool property_wh(JaReadSpan s,JaReadSpan*attr){
    static const struct{const char*q,*a;} forms[]={{"何色","色"},{"何歳","年齢"},{"何kg","重量"},{"何キロ","重量"},{"何円","価格"},{"何度","温度"}};
    for(size_t i=0;i<sizeof forms/sizeof*forms;i++)if(jr_is(s,forms[i].q)){*attr=jr_cspan(forms[i].a);return true;}
    return false;
}
static bool copula(JaReadSpan*s,EvTense*t,bool*negative){
    if(jr_suffix(*s,"ませんでした")&&!jr_suffix(*s,"ではありませんでした")&&!jr_suffix(*s,"じゃありませんでした"))return false;
    for(size_t i=0;i<sizeof copulas/sizeof*copulas;i++)
        if(jr_cut_tail(s,copulas[i].s)){*t=copulas[i].t;*negative=copulas[i].neg;return true;}
    return false;
}
static bool adjective(const Knowledge*k,JaReadSpan s){
    if(!k->lexicon||s.n>=128||!s.n)return false;
    char word[128];memcpy(word,s.s,s.n);word[s.n]=0;LexSenses m={0};
    return lexicon_senses(k->lexicon,word,LEX_JA,LEX_ADJ,&m)&&m.n&&!m.limited;
}
static bool plain_value(const Knowledge*k,JaReadSpan s){
    if(jr_nominal_atom(k,s,false))return true;
    if(adjective(k,s))return true;
    /* 数値と単位の資料表記は形態を維持したまま採用候補にする。
       数値比較・単位変換はこの観測作用の責務ではない。 */
    if(s.n&&s.n<192){
        char text[192];memcpy(text,s.s,s.n);text[s.n]=0;
        long double n;char*unit=NULL;
        bool ok=quantity_read(text,&n,&unit)&&unit&&*unit&&isfinite(n);
        free(unit);if(ok)return true;
    }
    return false;
}
static bool split_genitive(const Knowledge*k,JaReadSpan s,JaReadSpan*owner,JaReadSpan*attr){
    *owner=s;*attr=(JaReadSpan){0};
    const char*last=NULL;
    for(size_t i=0;i<s.n;){
        uint32_t cp;size_t z;if(!jr_codepoint(s,i,&cp,&z))return false;
        (void)cp;
        if(i&&i+3<s.n&&jr_prefix((JaReadSpan){s.s+i,s.n-i},"の"))last=s.s+i;
        i+=z;
    }
    if(last){
        JaReadSpan a=jr_trim((JaReadSpan){s.s,(size_t)(last-s.s)}),b=jr_trim((JaReadSpan){last+3,(size_t)(s.s+s.n-last-3)});
        if(jr_nominal_atom(k,a,false)&&jr_nominal_atom(k,b,false)){*owner=a;*attr=b;return true;}
    }
    return jr_nominal_atom(k,s,false);
}
static bool nominal_candidate(const Knowledge*k,JaReadSpan subject,JaReadSpan attr,JaReadSpan value,bool query,bool qmark,bool has_copula,JaReadFrame f,JaReadFrame*out){
    if(!subject.n)return false;
    bool subject_wh=jr_interrogative(subject,JR_SUBJECT)>=0;
    if(!subject_wh&&!jr_nominal_atom(k,subject,false))return false;
    if(attr.n&&!jr_nominal_atom(k,attr,false))return false;
    bool what=is_nominal_question(value)||(qmark&&!value.n);
    if(!query&&(subject_wh||what||!value.n))return false;
    if(query&&subject_wh&&what)return false;
    if(!what&&!plain_value(k,value))return false;
    if(!has_copula&&!query&&!adjective(k,value))return false;
    if(!has_copula&&query&&!what&&!qmark&&!subject_wh)return false;
    if(!has_copula&&!value.n&&!qmark)return false;
    f.role[JR_SUBJECT]=subject_wh?(JaReadSpan){0}:subject;
    if(!attr.n&&what)property_wh(value,&attr);
    strcpy(f.predicate,attr.n?"属性":"状態");
    f.attribute=attr;
    f.ask=subject_wh?JR_SUBJECT:what?JR_OBJECT:query&&qmark?JR_POLAR:JR_NO_ASK;
    if(query&&f.ask==JR_NO_ASK)return false;
    if(!what)f.role[JR_OBJECT]=value;
    *out=f;return true;
}
static void offer(JaReadFrame*pick,const JaReadFrame*x,bool*found,bool*conflict){
    if(*found&&!jr_frame_same(pick,x))*conflict=true;
    else if(!*found){*pick=*x;*found=true;}
}
bool jr_nominal_parse(const Knowledge*k,JaReadSpan clause,bool query,JaReadFrame*out){
    *out=(JaReadFrame){0};
    bool qmark=false;
    if(query){if(!jr_question_scope(&clause,&qmark))return false;}
    else{if(!jr_assertion_scope(clause))return false;jr_cut_tail(&clause,"。");}
    if(!clause.n||clause.n>JR_CLAUSE_MAX)return false;
    JaReadFrame f={0};f.kind=JR_NOMINAL;f.ask=JR_NO_ASK;f.tense=EV_UNSPEC;
    bool has_copula=copula(&clause,&f.tense,&f.negative);
    if(!has_copula&&!query)f.tense=EV_NONPAST;
    bool found=false,conflict=false;
    for(size_t i=0;i<clause.n&&!conflict;){
        uint32_t cp;size_t z;if(!jr_codepoint(clause,i,&cp,&z))return false;
        if(i&&(cp==0x306f||cp==0x304c)){ /* は, が */
            JaReadSpan lhs=jr_trim((JaReadSpan){clause.s,i}),rhs=jr_trim((JaReadSpan){clause.s+i+z,clause.n-i-z});
            JaReadSpan owner,attr;
            JaReadFrame x;
            if(split_genitive(k,lhs,&owner,&attr)&&nominal_candidate(k,owner,attr,rhs,query,qmark,has_copula,f,&x))offer(out,&x,&found,&conflict);
            if(query&&jr_interrogative(lhs,JR_SUBJECT)>=0&&nominal_candidate(k,lhs,(JaReadSpan){0},rhs,query,qmark,has_copula,f,&x))offer(out,&x,&found,&conflict);
            /* 「設備Aは容量が60L」の二重格を、所有者・属性・
               値へ分ける。単なる二つの主体の結合とは区別する。 */
            if(cp==0x306f&&jr_nominal_atom(k,lhs,false)){
                for(size_t j=0;j<rhs.n;){
                    uint32_t c;size_t w;if(!jr_codepoint(rhs,j,&c,&w))return false;
                    if(j&&c==0x304c){
                        JaReadSpan a=jr_trim((JaReadSpan){rhs.s,j}),v=jr_trim((JaReadSpan){rhs.s+j+w,rhs.n-j-w});
                        if(nominal_candidate(k,lhs,a,v,query,qmark,has_copula,f,&x))offer(out,&x,&found,&conflict);
                    }
                    j+=w;
                }
            }
        }
        i+=z;
    }
    if(conflict||!found){*out=(JaReadFrame){0};return false;}
    return true;
}
