/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_read_private.h"

JaReadSpan jr_cspan(const char *s){return (JaReadSpan){s,s?strlen(s):0};}
bool jr_eq(JaReadSpan a,JaReadSpan b){return a.n==b.n&&(!a.n||!memcmp(a.s,b.s,a.n));}
bool jr_is(JaReadSpan s,const char*w){return jr_eq(s,jr_cspan(w));}
bool jr_prefix(JaReadSpan s,const char*w){size_t n=strlen(w);return n<=s.n&&!memcmp(s.s,w,n);}
bool jr_suffix(JaReadSpan s,const char*w){size_t n=strlen(w);return n<=s.n&&!memcmp(s.s+s.n-n,w,n);}
const char *jr_find(JaReadSpan s,const char*w){
    size_t n=strlen(w);
    if(!n||n>s.n)return NULL;
    for(size_t i=0;i+n<=s.n;i++)if(!memcmp(s.s+i,w,n))return s.s+i;
    return NULL;
}
bool jr_contains(JaReadSpan s,const char*w){return jr_find(s,w)!=NULL;}
JaReadSpan jr_trim(JaReadSpan s){
    while(s.n){
        size_t n=(unsigned char)*s.s<128&&isspace((unsigned char)*s.s)?1:jr_prefix(s,"　")?3:0;
        if(!n)break;
        s.s+=n;s.n-=n;
    }
    while(s.n){
        size_t n=(unsigned char)s.s[s.n-1]<128&&isspace((unsigned char)s.s[s.n-1])?1:jr_suffix(s,"　")?3:0;
        if(!n)break;
        s.n-=n;
    }
    return s;
}
bool jr_cut_tail(JaReadSpan*s,const char*w){
    if(!jr_suffix(*s,w))return false;
    s->n-=strlen(w);*s=jr_trim(*s);return true;
}
bool jr_cut_head(JaReadSpan*s,const char*w){
    if(!jr_prefix(*s,w))return false;
    size_t n=strlen(w);s->s+=n;s->n-=n;*s=jr_trim(*s);return true;
}
bool jr_codepoint(JaReadSpan s,size_t i,uint32_t*cp,size_t*width){
    if(i>=s.n)return false;
    const unsigned char*c=(const unsigned char*)s.s+i;
    unsigned z=c[0],w=1,v=z;
    if(z>=0xc2&&z<=0xdf){w=2;v=z&31u;}
    else if(z>=0xe0&&z<=0xef){w=3;v=z&15u;}
    else if(z>=0xf0&&z<=0xf4){w=4;v=z&7u;}
    else if(z>=0x80)return false;
    if(i+w>s.n)return false;
    for(unsigned j=1;j<w;j++){
        if((c[j]&0xc0u)!=0x80u)return false;
        v=(v<<6)|(c[j]&63u);
    }
    if((w==3&&v<0x800)||(w==4&&v<0x10000)||(v>=0xd800&&v<=0xdfff)||v>0x10ffff)return false;
    *cp=v;*width=w;return true;
}
static uint32_t close_for(uint32_t cp){
    switch(cp){case 0x300c:return 0x300d;case 0x300e:return 0x300f;
    case 0x3010:return 0x3011;case 0x3008:return 0x3009;case 0x300a:return 0x300b;
    case 0xff08:return 0xff09;case '(':return ')';case '[':return ']';
    case 0xff3b:return 0xff3d;case 0x201c:return 0x201d;case 0x2018:return 0x2019;
    case 0xab:return 0xbb;case '"':return '"';default:return 0;}
}
static bool close_only(uint32_t cp){
    switch(cp){case 0x300d:case 0x300f:case 0x3011:case 0x3009:case 0x300b:
    case 0xff09:case ')':case ']':case 0xff3d:case 0x201d:case 0x2019:case 0xbb:return true;default:return false;}
}
static bool terminator(uint32_t cp){return cp==0x3002||cp==0xff01||cp==0xff1f||cp=='?'||cp=='!'||cp=='\n'||cp=='\r';}
bool jr_next_clause(JaReadScanner *x,JaReadSpan*out){
    *out=(JaReadSpan){0};
    if(!x->next||x->incomplete)return false;
    while(*x->next){
        if(x->scanned++>=JR_SCAN_MAX){x->incomplete=true;return false;}
        JaReadSpan rest=jr_cspan(x->next);
        uint32_t closing[32]; size_t depth=0,end=0;
        bool bad=false;
        while(end<rest.n){
            uint32_t cp;size_t w;
            if(!jr_codepoint(rest,end,&cp,&w)){x->incomplete=true;return false;}
            if(depth&&closing[depth-1]==cp){depth--;end+=w;continue;}
            uint32_t c=close_for(cp);
            if(c){if(depth==sizeof closing/sizeof*closing){x->incomplete=true;return false;}closing[depth++]=c;}
            else if(close_only(cp)){bad=true;}
            if(!depth&&terminator(cp)){end+=w;break;}
            end+=w;
        }
        if(depth){x->incomplete=true;return false;}
        *out=jr_trim((JaReadSpan){rest.s,end});
        x->next=rest.s+end;
        if(bad||out->n>JR_CLAUSE_MAX){x->incomplete=true;return false;}
        if(out->n)return true;
    }
    return false;
}
/* 引用、伝聞、仮定、選言、予定、疑義を真の実行事実へ昇格させない。 */
static bool clean_scope(JaReadSpan s){
    const char *const blocked[]={
        "「","」","『","』","【","】","〈","〉","《","》","（","）","(",")","[","]","\"","“","”","‘","’",
        "もし","仮に","ならば","であれば","だったら","としたら","の場合","場合は","すれば","したら",
        "かもしれ","かも知れ","おそらく","たぶん","多分","恐らく","可能性","推定","推測","未確認","らしい","ようだ","そうだ",
        "と聞","と述べ","と報","と考","と思","と言","と信","と主張","と仮定","とのこと","とされ","という",
        "予定","はず","べき","でしょう","だろう","したい","するつもり","ようと思","ことになって",
        "または","あるいは","もしくは","どちらか","か否か","ではなく","だけでなく","に限り","にかかわらず",
        "一方で","けれど","けれども","しかし","のに","にもかかわらず","ながら","及び","および",
        "さらに","それから","その後","そして","また、","ので","ため、","したため","するため","からには",
        "不明","未確定","不詳","未定","未測定","?","？","！","!","；",";","：",":"
    };
    for(size_t i=0;i<sizeof blocked/sizeof *blocked;i++)if(jr_contains(s,blocked[i]))return false;
    return true;
}
bool jr_assertion_scope(JaReadSpan s){
    if(jr_suffix(s,"。"))jr_cut_tail(&s,"。");
    if(!s.n||jr_suffix(s,"か")||jr_suffix(s,"か。"))return false;
    return clean_scope(s);
}
bool jr_question_scope(JaReadSpan *s,bool *question){
    *s=jr_trim(*s);*question=false;
    if(jr_cut_tail(s,"？")||jr_cut_tail(s,"?"))*question=true;
    else jr_cut_tail(s,"。");
    if(jr_cut_tail(s,"か"))*question=true;
    if(!s->n||s->n>JR_CLAUSE_MAX||!clean_scope(*s))return false;
    /* 説明要求の終端だけを剥がす。否定・時制を変換しない。 */
    if(*question){if(!jr_cut_tail(s,"のです"))jr_cut_tail(s,"んです");}
    return s->n!=0;
}
