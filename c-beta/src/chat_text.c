/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include <errno.h>
#ifdef _WIN32
#include <windows.h>
#endif
bool cb_addn(ChatBuf *b,const char *s,size_t n){
    if(b->failed||!s||n>SIZE_MAX-b->n-1){b->failed=true;return false;}
    size_t need=b->n+n+1;
    if(need>b->cap){
        size_t cap=b->cap?b->cap:128;
        while(cap<need){if(cap>SIZE_MAX/2){cap=need;break;}cap*=2;}
        char *p=realloc(b->s,cap);if(!p){b->failed=true;return false;}b->s=p;b->cap=cap;
    }memcpy(b->s+b->n,s,n);b->n+=n;b->s[b->n]=0;return true;
}
bool cb_add(ChatBuf *b,const char *s){return s?cb_addn(b,s,strlen(s)):false;}
bool cb_fmt(ChatBuf *b,const char *fmt,...){
    va_list ap,copy;va_start(ap,fmt);va_copy(copy,ap);int n=vsnprintf(NULL,0,fmt,ap);va_end(ap);
    if(n<0){va_end(copy);b->failed=true;return false;}
    char *p=malloc((size_t)n+1);if(!p){va_end(copy);b->failed=true;return false;}
    vsnprintf(p,(size_t)n+1,fmt,copy);va_end(copy);bool ok=cb_addn(b,p,(size_t)n);free(p);return ok;
}
char *cb_take(ChatBuf *b){
    if(b->failed){free(b->s);*b=(ChatBuf){0};return NULL;}
    char *s=b->s?b->s:chat_dup("");*b=(ChatBuf){0};return s;
}
char *chat_slice(const char *s,size_t n){if(!s||n==SIZE_MAX)return NULL;char *p=malloc(n+1);if(p){memcpy(p,s,n);p[n]=0;}return p;}
char *chat_dup(const char *s){return s?chat_slice(s,strlen(s)):NULL;}
static bool japanese_space(const char *p){return p[0]&&(unsigned char)p[0]==0xe3&&p[1]&&(unsigned char)p[1]==0x80&&p[2]&&(unsigned char)p[2]==0x80;}
char *chat_trim(const char *s){
    if(!s)return NULL;
    while(*s){if(isspace((unsigned char)*s))s++;else if(japanese_space(s))s+=3;else break;}
    size_t n=strlen(s);
    while(n){if(isspace((unsigned char)s[n-1]))n--;else if(n>=3&&!memcmp(s+n-3,"　",3))n-=3;else break;}
    return chat_slice(s,n);
}
char *chat_replace(const char *s,const char *from,const char *to){
    ChatBuf b={0};size_t n=strlen(from);if(!n)return chat_dup(s);
    for(;;){const char *p=strstr(s,from);if(!p){cb_add(&b,s);break;}cb_addn(&b,s,(size_t)(p-s));cb_add(&b,to);s=p+n;}
    return cb_take(&b);
}
bool chat_utf8(const char *s){
    if(!s)return false;
    const unsigned char *p=(const unsigned char*)s;
    while(*p){
        uint32_t c=*p++;unsigned n;
        if(c<0x80)continue;
        if(c>=0xc2&&c<=0xdf){n=1;c&=31u;}
        else if(c>=0xe0&&c<=0xef){n=2;c&=15u;}
        else if(c>=0xf0&&c<=0xf4){n=3;c&=7u;}
        else return false;
        for(unsigned i=0;i<n;i++){if(!*p||(*p&0xc0)!=0x80)return false;c=(c<<6)|(*p++&63);}
        if((n==2&&c<0x800)||(n==3&&c<0x10000)||c>0x10ffff||(c>=0xd800&&c<=0xdfff))return false;
    }return true;
}
static unsigned char fold_ascii(unsigned char c){return c>='A'&&c<='Z'?(unsigned char)(c+32):c;}
bool chat_equal(const char *a,const char *b){if(!a||!b)return false;while(*a&&*b){if(fold_ascii((unsigned char)*a++)!=fold_ascii((unsigned char)*b++))return false;}return *a==*b;}
static bool prefix_eq(const char *s,const char *p){while(*p){if(!*s||fold_ascii((unsigned char)*s++)!=fold_ascii((unsigned char)*p++))return false;}return true;}
bool chat_contains(const char *s,const char *part){if(!*part)return true;for(;*s;s++)if(prefix_eq(s,part))return true;return false;}
static bool word_char(unsigned char c){return isalnum(c)||c=='_';}
/* Recognize one locale-defined grouped integer, not a comma-separated
 * list or decimal. Return the first unconsumed byte; the original bytes
 * remain the quantity surface. Do not consume malformed groups. */
const char *chat_grouped_integer_end(const char*s){
    const char*p=s;
    while(isdigit((unsigned char)*p))p++;
    if(p==s||p-s>3)return p;
    while(*p==','&&isdigit((unsigned char)p[1])&&isdigit((unsigned char)p[2])&&
          isdigit((unsigned char)p[3])&&!isdigit((unsigned char)p[4]))p+=4;
    return p;
}
bool chat_ascii_word_match(const char *s,const char *needle){
    bool ascii=true;for(const unsigned char *p=(const unsigned char*)needle;*p;p++)if(*p>=128)ascii=false;
    if(!ascii)return chat_contains(s,needle);
    size_t n=strlen(needle);if(!n)return false;
    for(size_t i=0;s[i];i++)if((!i||!word_char((unsigned char)s[i-1]))&&prefix_eq(s+i,needle)&&!word_char((unsigned char)s[i+n]))return true;
    return false;
}
bool chat_is_english(const char *s){
    /* Script selection, not full language identification: typographic
     * apostrophes, quotation marks and dashes do not turn English into JA. */
    size_t latin=0,east=0,other=0;const unsigned char *p=(const unsigned char*)s;
    while(*p){
        uint32_t c=*p++;unsigned n=0;
        if(c<128){if(isalpha((unsigned char)c))latin++;continue;}
        if(c>=0xc2&&c<=0xdf){n=1;c&=31u;}
        else if(c>=0xe0&&c<=0xef){n=2;c&=15u;}
        else if(c>=0xf0&&c<=0xf4){n=3;c&=7u;}
        else return false;
        for(unsigned i=0;i<n;i++){if(!*p||(*p&0xc0)!=0x80)return false;c=(c<<6)|(*p++&63);}
        if((c>=0x3040&&c<=0x30ff)||(c>=0x3400&&c<=0x9fff)||(c>=0xff66&&c<=0xff9f))east++;
        else if((c>=0xc0&&c<=0x24f))latin++;
        else if((c>=0x370&&c<=0x1fff)||(c>=0xac00&&c<=0xd7af))other++;
    }
    return latin>0&&east==0&&other==0;
}
bool chat_text(char **out,const char *s){char *p=chat_dup(s);if(!p)return false;free(*out);*out=p;return true;}
bool evidence_add(Evidence *ev,const char *val,const char *source,const char *doc,const char *version){
    if(!val||!*val||!source||!*source||!doc||!*doc||!version||!*version||ev->n>=CHAT_EVIDENCE_MAX)return false;
    for(size_t i=0;i<ev->n;i++)if(!strcmp(ev->e[i].value,val)&&!strcmp(ev->e[i].origin,source)&&!strcmp(ev->e[i].document,doc))return true;
    const char *parts[]={val,source,doc,version};char *copies[4];
    for(size_t i=0;i<4;i++){copies[i]=chat_dup(parts[i]);if(!copies[i]){for(size_t j=0;j<i;j++)free(copies[j]);return false;}}
    for(size_t i=0;i<4;i++)ev->owned[ev->allocated++]=copies[i];
    ev->e[ev->n++]=(MdDecisionEvidence){copies[0],copies[1],copies[2],copies[3]};return true;
}
void evidence_free(Evidence *ev){for(size_t i=0;i<ev->allocated;i++)free(ev->owned[i]);*ev=(Evidence){0};}

#ifdef _WIN32
static wchar_t *wide_path(const char *s){
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,-1,NULL,0);
    wchar_t *w=n>0?malloc((size_t)n*sizeof(*w)):NULL;
    if(!w||!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,-1,w,n)){free(w);return NULL;}
    return w;
}
#endif
FILE *chat_fopen(const char *path,const char *mode){
#ifdef _WIN32
    wchar_t *w=wide_path(path),*m=wide_path(mode);FILE *f=NULL;
    if(w&&m){
#ifdef _MSC_VER
        if(_wfopen_s(&f,w,m)!=0)f=NULL;
#else
        f=_wfopen(w,m);
#endif
    }else errno=EINVAL;
    free(w);free(m);return f;
#else
    return fopen(path,mode);
#endif
}
bool chat_replace_file(const char *from,const char *to){
#ifdef _WIN32
    wchar_t *a=wide_path(from),*b=wide_path(to);bool ok=a&&b&&MoveFileExW(a,b,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
    free(a);free(b);return ok;
#else
    return rename(from,to)==0;
#endif
}
void chat_remove_file(const char *path){
#ifdef _WIN32
    wchar_t *w=wide_path(path);if(w){_wremove(w);free(w);}
#else
    remove(path);
#endif
}
