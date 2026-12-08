#include "web_privacy.h"
#include "../common/json.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <icu.h>
#pragma comment(lib,"icu.lib")
#define MD_HAS_ICU 1
#elif defined(MD_USE_ICU)
#include <unicode/unorm2.h>
#include <unicode/uregex.h>
#include <unicode/ustring.h>
#include <unicode/uchar.h>
#define MD_HAS_ICU 1
#endif

void md_private_release(MdPrivateTurn *t) {
    free(t->values); *t=(MdPrivateTurn){0};
}

#ifdef MD_HAS_ICU
/* The distinction between a label, a declared value and an inherently
   private wire form follows the stable public-send contract. */
static const char declarations[] =
    "(?:パスワード|暗証番号|秘密鍵|api[ _-]?(?:key|キー)|access[ _-]?token|認証トークン|"
    "password|passphrase|(?:my )?secret|私の氏名|氏名|私の住所|住所|非公開情報|機密情報|秘密情報|秘密|"
    "private information|confidential information|my name|my address)"
    "\\s*(?:は|が|[=:]|is\\b)\\s*(?:[「『\"“]([^」』\"”]+)[」』\"”]|([^\\n、。;；]+))"
    "|[a-z0-9.!#$%&'*+/=?^_\x60{|}~-]+@[a-z0-9-]+(?:\\.[a-z0-9-]+)+"
    "|(?<!\\d)(?:\\+81[ -]?|0)(?:\\d[ -]?){8,11}\\d(?!\\d)"
    "|\\bbearer\\s+[a-z0-9._~+/=-]+|\\beyj[a-z0-9_-]+\\.[a-z0-9_-]+\\.[a-z0-9_-]+\\b"
    "|-----begin [a-z ]*private key-----[\\s\\S]*?(?:-----end [a-z ]*private key-----|$)"
    "|https?://[^\\s<>「」\"]*[?&](?:key|token|password|secret|signature|credential)=[^\\s<>「」\"]*";

static UChar *from_utf8(const char *text,size_t bytes,int32_t *length)
{
    if (bytes>(size_t)INT32_MAX/4u) return NULL;
    UChar *result=malloc((bytes+1u)*sizeof(*result));
    UErrorCode error=U_ZERO_ERROR;
    if (result) u_strFromUTF8(result,(int32_t)bytes+1,length,text,(int32_t)bytes,&error);
    if (U_FAILURE(error)) { free(result);return NULL; }
    return result;
}

static UChar *normalize(const char *text,size_t bytes,int32_t *length)
{
    int32_t input_size;
    UChar *input=from_utf8(text,bytes,&input_size);
    if (!input) return NULL;
    UErrorCode error=U_ZERO_ERROR;
    const UNormalizer2 *normalizer=unorm2_getNFKCCasefoldInstance(&error);
    int32_t needed=unorm2_normalize(normalizer,input,input_size,NULL,0,&error);
    UChar *output=NULL;
    if ((U_SUCCESS(error)||error==U_BUFFER_OVERFLOW_ERROR) && needed>=0 && needed<INT32_MAX/4) {
        output=malloc(((size_t)needed+1u)*sizeof(*output));error=U_ZERO_ERROR;
        if (output) *length=unorm2_normalize(normalizer,input,input_size,output,needed+1,&error);
        if (U_FAILURE(error)) { free(output); output=NULL; }
    }
    free(input);
    return output;
}

static bool remember(MdPrivateTurn *t,const UChar *s,int32_t n)
{
    while (n && u_isUWhiteSpace(s[n-1])) --n;
    if (!n) return true;
    size_t required=t->used+(size_t)n+1u;
    if (required>65536u) return false;
    uint16_t *p=realloc(t->values,required*sizeof(*p));
    if (!p) return false;
    t->values=p;
    memcpy(p+t->used,s,(size_t)n*sizeof(*p));
    p[required-1u]=0;t->used=required;
    return true;
}

static bool collect(MdPrivateTurn *out,const UChar *value,int32_t length)
{
    int32_t pattern_size;
    UChar *pattern=from_utf8(declarations,sizeof(declarations)-1u,&pattern_size);
    if (!pattern) return false;
    UErrorCode error=U_ZERO_ERROR;
    URegularExpression *re=uregex_open(pattern,pattern_size,0,NULL,&error);
    free(pattern);
    if (!re || U_FAILURE(error)) { if (re) uregex_close(re); return false; }
    uregex_setTimeLimit(re,50,&error);
    uregex_setText(re,value,length,&error);
    bool ok=true;
    while (ok && uregex_findNext(re,&error)) {
        int group=1;
        int32_t a=uregex_start(re,group,&error);
        if (a<0) { group=2; a=uregex_start(re,group,&error); }
        if (a<0) { group=0; a=uregex_start(re,group,&error); }
        int32_t b=uregex_end(re,group,&error);
        if (U_FAILURE(error) || a<0 || b<=a) { ok=false;break; }
        while (b>a && u_isUWhiteSpace(value[b-1])) --b;
        ok=remember(out,value+a,b-a);
        if (ok && group==2) {
            /* Ignore a trailing Japanese copula or prose attached to an
               unquoted machine value. Preserve the full original as well. */
            const UChar tails[][4]={{0x3067,0x3042,0x308b,0},{0x3067,0x3059,0,0},{0x3060,0,0,0}};
            for (size_t k=0;k<3u && ok;++k) {
                int32_t m=u_strlen(tails[k]);
                if (b-a>m && !u_memcmp(value+b-m,tails[k],m)) ok=remember(out,value+a,b-a-m);
            }
            int32_t e=a;
            while (e<b && value[e]<128 && !u_isUWhiteSpace(value[e]) && value[e]!='.' &&
                   value[e]!=',' && value[e]!='!' && value[e]!='?') ++e;
            if (ok && e>a && e<b) ok=remember(out,value+a,e-a);
        }
    }
    uregex_close(re);
    return ok && U_SUCCESS(error);
}

void md_private_read(MdPrivateTurn *out,const char *text,size_t bytes)
{
    md_private_release(out);
    if (!bytes) return;
    int32_t length;
    UChar *value=normalize(text,bytes,&length);
    out->unavailable=!value || !collect(out,value,length);
    free(value);
}

static bool overlap(const UChar *candidate,int32_t length,const uint16_t *secret)
{
    int32_t n=u_strlen(secret);
    if (u_strFindFirst(candidate,length,secret,n)) return true;
    if (n<4) return false;
    for (int32_t i=0;i<length;++i) {
        int32_t at=i, j=0;
        while (j<n) {
            while (j<n && u_isUWhiteSpace(secret[j])) ++j;
            while (at<length && u_isUWhiteSpace(candidate[at])) ++at;
            if (j==n) return true;
            if (at==length || candidate[at++]!=secret[j++]) break;
            if (j==n) return true;
        }
    }
    return false;
}

static bool permits_text(const MdWebDisclosure *policy,const char *text,size_t bytes)
{
    int32_t length;
    UChar *value=normalize(text,bytes,&length);
    if (!value) return false;
    MdPrivateTurn direct={0};
    bool ok=collect(&direct,value,length) && !direct.used;
    md_private_release(&direct);
    for (size_t i=0;ok && i<policy->count;++i) {
        const MdPrivateTurn *turn=&policy->turns[i];
        ok=!turn->unavailable;
        for (size_t at=0;ok && at<turn->used;at+=(size_t)u_strlen(turn->values+at)+1u)
            ok=!overlap(value,length,turn->values+at);
    }
    free(value);
    return ok;
}

static int hex_digit(unsigned char c)
{
    if (c>='0' && c<='9') return c-'0';
    if (c>='A' && c<='F') return c-'A'+10;
    return c>='a' && c<='f' ? c-'a'+10 : -1;
}
#endif

bool md_private_allows(const MdWebDisclosure *policy,const char *candidate,bool url)
{
    if (!policy || !candidate) return false;
    if (policy->replay) return !policy->withheld;
#ifdef MD_HAS_ICU
    size_t length=strlen(candidate);
    if (!permits_text(policy,candidate,length)) return false;
    if (!url) return true;
    char *decoded=malloc(length+1u);
    if (!decoded) return false;
    memcpy(decoded,candidate,length+1u);
    bool ok=true;
    for (unsigned pass=0;pass<4u;++pass) {
        size_t n=0;bool changed=false;
        for (size_t i=0;i<length;++i) {
            unsigned char c=(unsigned char)decoded[i];
            if (c=='%' && i+2u<length) {
                int high=hex_digit((unsigned char)decoded[i+1]),low=hex_digit((unsigned char)decoded[i+2]);
                if (high>=0 && low>=0) { c=(unsigned char)(high*16+low);i+=2;changed=true; }
            }
            if (!c) { ok=false;break; }
            decoded[n++]=(char)c;
        }
        decoded[n]=0;length=n;
        if (!ok || !changed) break;
        ok=permits_text(policy,decoded,n);
        if (!ok || (pass==3u && strchr(decoded,'%'))) { ok=false;break; }
    }
    /* Form-encoded query components can carry a space as '+'. Preserve
       the literal and percent-decoded checks above before testing this view. */
    char *query=strchr(decoded,'?');
    if (ok && query && strchr(query,'+')) {
        for (char *p=query;*p;++p) if (*p=='+') *p=' ';
        ok=permits_text(policy,decoded,length);
    }
    free(decoded);return ok;
#else
    (void)url;return false;
#endif
}

#ifndef MD_HAS_ICU
void md_private_read(MdPrivateTurn *out,const char *text,size_t bytes) {
    (void)text;md_private_release(out);out->unavailable=bytes!=0;
}
#endif
