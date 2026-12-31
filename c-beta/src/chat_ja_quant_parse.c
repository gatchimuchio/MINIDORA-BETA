/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_quant.h"
#include <float.h>

static const long double jq_limit=1000000000000000.0L;
JqSpan jq_span(const char*s){return (JqSpan){s,s?s+strlen(s):s};}
size_t jq_len(JqSpan s){return s.a&&s.z&&s.z>=s.a?(size_t)(s.z-s.a):0;}
static bool bytes(JqSpan s,const char*t){size_t n=strlen(t);return jq_len(s)>=n&&!memcmp(s.a,t,n);}
JqSpan jq_trim(JqSpan s){
    while(jq_len(s)&&((unsigned char)*s.a<128&&isspace((unsigned char)*s.a)))s.a++;
    while(bytes(s,"　")){s.a+=3;while(jq_len(s)&&(unsigned char)*s.a<128&&isspace((unsigned char)*s.a))s.a++;}
    bool more=true;
    while(more&&jq_len(s)){
        more=false;
        if((unsigned char)s.z[-1]<128&&isspace((unsigned char)s.z[-1])){s.z--;more=true;}
        else if(jq_len(s)>=3&&!memcmp(s.z-3,"　",3)){s.z-=3;more=true;}
    }
    return s;
}
bool jq_eq(JqSpan a,JqSpan b){size_t n=jq_len(a);return n==jq_len(b)&&n&&memcmp(a.a,b.a,n)==0;}
bool jq_is(JqSpan s,const char*t){size_t n=strlen(t);return n==jq_len(s)&&(!n||!memcmp(s.a,t,n));}
bool jq_starts(JqSpan s,const char*t){return bytes(s,t);}
bool jq_ends(JqSpan s,const char*t){size_t n=strlen(t);return jq_len(s)>=n&&!memcmp(s.z-n,t,n);}
const char *jq_find(JqSpan s,const char*t){
    size_t n=strlen(t);if(!n||jq_len(s)<n)return NULL;
    for(const char*p=s.a;p<=s.z-n;p++)if(!memcmp(p,t,n))return p;
    return NULL;
}
bool jq_split(JqSpan s,const char*t,JqSpan*a,JqSpan*b){
    const char*p=jq_find(s,t);if(!p)return false;size_t n=strlen(t);
    if(jq_find((JqSpan){p+n,s.z},t))return false;
    *a=jq_trim((JqSpan){s.a,p});*b=jq_trim((JqSpan){p+n,s.z});
    return jq_len(*a)>0&&jq_len(*b)>0;
}
bool jq_cut_suffix(JqSpan*s,const char*t){if(!jq_ends(*s,t))return false;s->z-=strlen(t);*s=jq_trim(*s);return true;}
bool jq_copy(JqSpan s,char*out,size_t cap){
    size_t n=jq_len(s);if(!cap||n>=cap)return false;if(n)memcpy(out,s.a,n);out[n]=0;return true;
}
bool jq_coord(JqSpan s){
    size_t n=jq_len(s);
    if(!n||n>=JQ_COORD_MAX)return false;
    static const char*const bad[]={"。","、","，","？","！","「","」","『","』","（","）","＝","：","；","、","／","・","から","まで","または","あるいは","それぞれ","彼ら","これ","それ","あれ","どれ","誰","どこ","何","もし",NULL};
    for(size_t i=0;bad[i];i++)if(jq_find(s,bad[i]))return false;
    for(const char*p=s.a;p<s.z;p++)if((unsigned char)*p<128&&!(isalnum((unsigned char)*p)||*p=='_'||*p=='-'||*p==' '))return false;
    return true;
}
bool jq_join_key(JqSpan a,JqSpan b,char out[JQ_COORD_MAX]){
    size_t n=jq_len(a),m=jq_len(b);
    if(!jq_coord(a)||!jq_coord(b)||n+3+m>=JQ_COORD_MAX)return false;
    memcpy(out,a.a,n);memcpy(out+n,"の",3);memcpy(out+n+3,b.a,m);out[n+3+m]=0;return true;
}
bool jq_japanese(const char*s){if(!s)return false;for(const unsigned char*p=(const unsigned char*)s;*p;p++)if(*p==0xe3&&p[1]&&(p[1]==0x81||p[1]==0x82||p[1]==0x83)&&p[2])return true;return false;}
bool jq_safe(const char*b,const char*q){
    return b&&q&&*b&&*q&&strlen(b)<=JQ_INPUT_MAX&&strlen(q)<=CHAT_QUERY_MAX&&jq_japanese(q)&&chat_utf8(b)&&chat_utf8(q);
}
bool jq_risky(JqSpan s){
    static const char*const bad[]={"なら","場合","もし","仮定","仮に","予定","推定","およそ","概算","約","くらい","ぐらい","程度","可能性","らしい","かもしれ","不明","わからない","未確定","以上","以下","未満","超える","超えた","より多","より少","または","もしくは","ではない","じゃない","なく","なかった","と言","とされ","とのこと","という","と聞","と思","だろう","ほぼ",NULL};
    for(size_t j=0;bad[j];j++)if(jq_find(s,bad[j]))return true;
    return false;
}
JqSpan jq_question(const char*q){
    JqSpan s=jq_trim(jq_span(q));
    (void)(jq_cut_suffix(&s,"？")||jq_cut_suffix(&s,"?")||jq_cut_suffix(&s,"。"));
    (void)(jq_cut_suffix(&s,"ですか")||jq_cut_suffix(&s,"でしょうか")||jq_cut_suffix(&s,"だろうか")||jq_cut_suffix(&s,"ますか")||jq_cut_suffix(&s,"か"));
    return s;
}
JqSpan jq_assertion(JqSpan s){
    s=jq_trim(s);
    (void)(jq_cut_suffix(&s,"である")||jq_cut_suffix(&s,"です")||jq_cut_suffix(&s,"だ"));
    return s;
}
static size_t delim(const char*p){
    if(*p=='\n'||*p=='\r'||*p==';'||*p=='?'||*p=='!')return 1;
    if(!strncmp(p,"。",3)||!strncmp(p,"？",3)||!strncmp(p,"！",3)||!strncmp(p,"；",3))return 3;
    return 0;
}
/* 引用内の断片は事実として採用しない。質問文の数値を事実化しない。 */
bool jq_next(JqScan*scan,JqClause*out){
    if(!scan->pos)scan->pos=scan->body;
    while(*scan->pos){
        const char*a=scan->pos,*p=a;bool quoted=scan->quote!=0,question=false;
        size_t n=0;
        while(*p){
            if(!strncmp(p,"「",3)||!strncmp(p,"『",3)||!strncmp(p,"“",3)){scan->quote++;quoted=true;p+=3;continue;}
            if(!strncmp(p,"」",3)||!strncmp(p,"』",3)||!strncmp(p,"”",3)){if(!scan->quote)scan->invalid=true;else scan->quote--;quoted=true;p+=3;continue;}
            if(*p=='"'){if(scan->quote)scan->quote--;else scan->quote++;quoted=true;p++;continue;}
            n=delim(p);if(n){question=*p=='?'||!strncmp(p,"？",3);break;}
            p++;
        }
        scan->pos=p+n;
        JqSpan s=jq_trim((JqSpan){a,p});
        if(!quoted&&!question&&!scan->invalid&&jq_len(s)){
            *out=(JqClause){s,s};return true;
        }
    }
    if(scan->quote)scan->invalid=true;
    return false;
}

static unsigned codepoint(const char*p,const char*z,size_t*n){
    *n=0;if(!p||p>=z)return 0;
    unsigned a=(unsigned char)*p;
    if(a<128){*n=1;return a;}
    if((a&0xe0)==0xc0&&z-p>=2){*n=2;return ((a&31)<<6)|((unsigned char)p[1]&63);}
    if((a&0xf0)==0xe0&&z-p>=3){*n=3;return ((a&15)<<12)|(((unsigned char)p[1]&63)<<6)|((unsigned char)p[2]&63);}
    if((a&0xf8)==0xf0&&z-p>=4){*n=4;return ((a&7)<<18)|(((unsigned char)p[1]&63)<<12)|(((unsigned char)p[2]&63)<<6)|((unsigned char)p[3]&63);}
    return 0;
}
static int digit(unsigned c,bool *kanji){
    *kanji=false;
    if(c>='0'&&c<='9')return (int)(c-'0');
    if(c>=0xff10&&c<=0xff19)return (int)(c-0xff10);
    *kanji=true;
    switch(c){
    case 0x96f6:case 0x3007:return 0; /* 零〇 */
    case 0x4e00:case 0x58f1:return 1;
    case 0x4e8c:case 0x5f10:return 2;
    case 0x4e09:case 0x53c2:return 3;
    case 0x56db:return 4;
    case 0x4e94:return 5;
    case 0x516d:return 6;
    case 0x4e03:return 7;
    case 0x516b:return 8;
    case 0x4e5d:return 9;
    default:return -1;
    }
}
static long double place(unsigned c){
    switch(c){case 0x5341:case 0x62fe:return 10;case 0x767e:return 100;case 0x5343:return 1000;
        case 0x4e07:case 0x842c:return 10000;case 0x5104:return 100000000;
        case 0x5146:return 1000000000000.0L;default:return 0;}
}
/* 有限十進値と漢数字の位取りを分離。小単位・大単位はそれぞれ厳密降順。
   混在した万/億単位も扱うが、異常な並びや桁区切りは棄権する。 */
bool jq_number(JqSpan s,long double*out,JqSpan*rest){
    s=jq_trim(s);const char*p=s.a;size_t n=0;
    unsigned c=codepoint(p,s.z,&n);int sign=1;
    if(c=='-'||c==0xff0d||c==0x2212||c=='+'||c==0xff0b){if(c!='+'&&c!=0xff0b)sign=-1;p+=n;}
    long double total=0,group=0,pending=0,small=10000,big=jq_limit+1;
    size_t digits=0,group_digits=0,integer_digits=0;
    bool any=false,comma=false,kanji_digits=false,arabic_digits=false,hier=false,small_seen=false,large_seen=false;
    for(;;){
        c=codepoint(p,s.z,&n);bool k=false;int d=digit(c,&k);long double m=place(c);
        if(d>=0){
            if((k&&arabic_digits)||(!k&&kanji_digits))return false;
            if(pending>(jq_limit-d)/10)return false;
            pending=pending*10+d;digits++;group_digits++;integer_digits++;
            if(k)kanji_digits=true;else arabic_digits=true;
            any=true;p+=n;continue;
        }
        if(c==','||c==0xff0c){
            /* A comma separating list elements is not a numeric separator. */
            size_t nn;bool kk;
            if(digit(codepoint(p+n,s.z,&nn),&kk)<0||kk)break;
            if(!digits||kanji_digits||hier||(!comma&&(group_digits<1||group_digits>3))||(comma&&group_digits!=3))return false;
            comma=true;group_digits=0;p+=n;continue;
        }
        if(m){
            if(comma&&group_digits!=3)return false;
            if(m<10000){
                if(m>=small||digits>1||(digits&&pending==0))return false;
                group+=(digits?pending:1)*m;small=m;small_seen=true;
            }else{
                if(m>=big||(small_seen&&pending>=small))return false;
                long double coefficient=group+pending;
                if(coefficient==0){if(digits||large_seen)return false;coefficient=1;}
                if(coefficient>=10000||coefficient>jq_limit/m||total>jq_limit-coefficient*m)return false;
                total+=coefficient*m;big=m;group=0;small=10000;small_seen=false;large_seen=true;
            }
            any=true;hier=true;p+=n;pending=0;digits=0;group_digits=0;comma=false;kanji_digits=false;arabic_digits=false;continue;
        }
        break;
    }
    if(!any||(comma&&group_digits!=3)||(small_seen&&pending>=small)||(large_seen&&group+pending>=big))return false;
    long double val=total+group+pending;
    c=codepoint(p,s.z,&n);
    if(c=='.'||c==0xff0e||c==0x70b9){
        size_t nn;bool k;
        if(digit(codepoint(p+n,s.z,&nn),&k)>=0){
            p+=n;long double scale=0.1L;size_t dec=0;
            for(;;){
                c=codepoint(p,s.z,&n);int d=digit(c,&k);if(d<0)break;
                if(++dec>12)return false;
                val+=(long double)d*scale;scale/=10;p+=n;
            }
            if(c=='.'||c==0xff0e||c==0x70b9)return false;
        }
    }
    if(!integer_digits&&!hier)return false;
    if(!isfinite(val)||val>jq_limit)return false;
    *out=sign*val;*rest=jq_trim((JqSpan){p,s.z});return true;
}

typedef struct {const char*alias,*unit,*dimension;long double scale;bool discrete,affine;} JqUnit;
/* SIと既存の数量正規化に整合する尺度。個数の助数詞は同じ型のみ。
   通貨、暦年・月、温度は線形時間または個数として混ぜない。 */
static const JqUnit units[]={
    {"個","個","個",1,true,false},{"人","人","人",1,true,false},{"本","本","本",1,true,false},
    {"枚","枚","枚",1,true,false},{"冊","冊","冊",1,true,false},{"台","台","台",1,true,false},
    {"匹","匹","匹",1,true,false},{"頭","頭","頭",1,true,false},{"羽","羽","羽",1,true,false},
    {"件","件","件",1,true,false},{"回","回","回",1,true,false},{"箱","箱","箱",1,true,false},
    {"組","組","組",1,true,false},{"袋","袋","袋",1,true,false},{"杯","杯","杯",1,true,false},
    {"名","人","人",1,true,false},{"点","点","点",1,true,false},{"票","票","票",1,true,false},
    {"円","円","円",1,false,false},{"万円","万円","円",10000,false,false},
    {"%","%","割合",0.01L,false,false},{"％","%","割合",0.01L,false,false},
    {"パーセント","%","割合",0.01L,false,false},{"割","割","割合",0.1L,false,false},
    {"倍","倍","倍",1,false,false},{"歳","歳","歳",1,false,false},{"才","歳","歳",1,false,false},
    {"m","m","長さ",1,false,false},{"ｍ","m","長さ",1,false,false},{"メートル","m","長さ",1,false,false},
    {"cm","cm","長さ",0.01L,false,false},{"ｃｍ","cm","長さ",0.01L,false,false},{"センチメートル","cm","長さ",0.01L,false,false},
    {"mm","mm","長さ",0.001L,false,false},{"ｍｍ","mm","長さ",0.001L,false,false},{"ミリメートル","mm","長さ",0.001L,false,false},
    {"km","km","長さ",1000,false,false},{"ｋｍ","km","長さ",1000,false,false},{"キロメートル","km","長さ",1000,false,false},
    {"g","g","質量",0.001L,false,false},{"ｇ","g","質量",0.001L,false,false},{"グラム","g","質量",0.001L,false,false},
    {"kg","kg","質量",1,false,false},{"ｋｇ","kg","質量",1,false,false},{"キログラム","kg","質量",1,false,false},
    {"mg","mg","質量",0.000001L,false,false},{"ミリグラム","mg","質量",0.000001L,false,false},
    {"t","t","質量",1000,false,false},{"トン","t","質量",1000,false,false},
    {"L","L","体積",1,false,false},{"l","L","体積",1,false,false},{"リットル","L","体積",1,false,false},
    {"ml","mL","体積",0.001L,false,false},{"mL","mL","体積",0.001L,false,false},{"ミリリットル","mL","体積",0.001L,false,false},
    {"秒","秒","時間",1,false,false},{"s","秒","時間",1,false,false},{"分","分","時間",60,false,false},
    {"min","分","時間",60,false,false},{"時間","時間","時間",3600,false,false},{"h","時間","時間",3600,false,false},
    {"日","日","時間",86400,false,false},{"週間","週間","時間",604800,false,false},
    {"ミリ秒","ミリ秒","時間",0.001L,false,false},{"ms","ミリ秒","時間",0.001L,false,false},
    {"m²","m²","面積",1,false,false},{"m2","m²","面積",1,false,false},{"平方メートル","m²","面積",1,false,false},
    {"cm²","cm²","面積",0.0001L,false,false},{"cm2","cm²","面積",0.0001L,false,false},{"平方センチメートル","cm²","面積",0.0001L,false,false},
    {"km²","km²","面積",1000000,false,false},{"平方キロメートル","km²","面積",1000000,false,false},
    {"V","V","電圧",1,false,false},{"kV","kV","電圧",1000,false,false},{"mV","mV","電圧",0.001L,false,false},
    {"A","A","電流",1,false,false},{"mA","mA","電流",0.001L,false,false},
    {"W","W","電力",1,false,false},{"kW","kW","電力",1000,false,false},{"MW","MW","電力",1000000,false,false},
    {"J","J","エネルギー",1,false,false},{"kJ","kJ","エネルギー",1000,false,false},{"Wh","Wh","エネルギー",3600,false,false},{"kWh","kWh","エネルギー",3600000,false,false},
    {"Pa","Pa","圧力",1,false,false},{"kPa","kPa","圧力",1000,false,false},{"MPa","MPa","圧力",1000000,false,false},
    {"m/s","m/s","速度",1,false,false},{"km/h","km/h","速度",1.0L/3.6L,false,false},
    {"℃","℃","温度",1,false,true},{"度","度","角度",1,false,false}
};
static const JqUnit *getunit(JqSpan text){
    text=jq_trim(text);for(size_t j=0;j<sizeof units/sizeof*units;j++)if(jq_is(text,units[j].alias)||jq_is(text,units[j].unit))return units+j;return NULL;
}
const char *jq_unit(JqSpan s){const JqUnit*u=getunit(s);return u?u->unit:NULL;}
bool jq_measure(JqSpan s,JqMeasure*out){
    long double val;JqSpan rest;
    if(!jq_number(s,&val,&rest))return false;
    if(jq_is(rest,"分の")){
        return false;
    }
    /* 分母分の分子 のような明示された比率も構造として解釈。 */
    if(jq_starts(rest,"分の")){
        if(val<=0)return false;
        long double numerator;JqSpan r;
        if(!jq_number((JqSpan){rest.a+6,rest.z},&numerator,&r))return false;
        val=numerator/val;rest=r;
    }
    const JqUnit*u=getunit(rest);
    if(!u){
        if(jq_len(rest))return false;
        *out=(JqMeasure){val,"","無単位",1,false,false};return true;
    }
    if(u->discrete&&(val<0||floorl(val)!=val))return false;
    if(u->affine==false&&strcmp(u->dimension,"角度")&&val<0)return false;
    *out=(JqMeasure){val,u->unit,u->dimension,u->scale,u->discrete,u->affine};return true;
}
bool jq_convert(const JqMeasure*m,const char*want,long double*out){
    if(!want||!strcmp(want,m->unit)){*out=m->value;return true;}
    const JqUnit*u=getunit(jq_span(want));
    if(!u||strcmp(u->dimension,m->dimension)||u->affine||m->affine)return false;
    *out=m->value*m->scale/u->scale;return isfinite(*out)&&fabsl(*out)<=jq_limit;
}
bool jq_comparable(const JqMeasure*x,const JqMeasure*y){return !strcmp(x->dimension,y->dimension)&&x->affine==y->affine;}
bool jq_same_measure(const JqMeasure*x,const JqMeasure*y){
    long double v;if(!jq_comparable(x,y)||!jq_convert(y,x->unit,&v))return false;
    return fabsl(x->value-v)<=8*LDBL_EPSILON*fmaxl(1.0L,fmaxl(fabsl(x->value),fabsl(v)));
}
bool jq_format(long double v,const char*unit,char out[128]){
    if(!unit||fabsl(v)>jq_limit||!isfinite(v))return false;
    if(fabsl(v)<1e-15L)v=0;
    int n=snprintf(out,128,"%.15Lg%s",v,unit);
    return n>0&&n<128;
}
static uint64_t jq_gcd(uint64_t a,uint64_t b){while(b){uint64_t r=a%b;a=b;b=r;}return a;}
bool jq_ratio(long double a,long double b,unsigned multiplier,const char*unit,char out[128]){
    if(b<=0||a<0||!isfinite(a)||!isfinite(b)||!multiplier)return false;
    /* Preserve an exact reduced fraction instead of inventing a rounded observation. */
    if(a<=1.0e12L&&b<=1.0e12L&&floorl(a)==a&&floorl(b)==b){
        uint64_t n=(uint64_t)a*multiplier,d=(uint64_t)b,g=jq_gcd(n,d);n/=g;d/=g;
        uint64_t whole=n/d,rem=n%d;char decimal[13]={0};size_t j=0;
        while(rem&&j<12){rem*=10;decimal[j++]=(char)('0'+rem/d);rem%=d;}
        int k;
        if(rem)k=snprintf(out,128,"%llu/%llu%s",(unsigned long long)n,(unsigned long long)d,unit);
        else if(j)k=snprintf(out,128,"%llu.%s%s",(unsigned long long)whole,decimal,unit);
        else k=snprintf(out,128,"%llu%s",(unsigned long long)whole,unit);
        return k>0&&k<128;
    }
    return jq_format(a/b*multiplier,unit,out);
}
JqSpan jq_proof_union(JqSpan a,JqSpan b){
    if(!jq_len(a))return b;
    if(!jq_len(b))return a;
    return (JqSpan){a.a<b.a?a.a:b.a,a.z>b.z?a.z:b.z};
}
bool jq_evidence(Evidence*out,const char*value,JqSpan proof,const char*source,const char*version,bool*polar,bool p){
    if(!value||!*value||!jq_len(proof))return true;
    char*raw=chat_slice(proof.a,jq_len(proof));if(!raw)return false;
    bool ok=evidence_add(out,value,source,raw,version);free(raw);if(ok)*polar=p;return ok;
}
