/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
typedef struct {uint32_t a,z;unsigned flags;} UcRange;
typedef struct {uint32_t cp,map[3];unsigned n;} UcMap;
#include "chat_unicode_data.h"
uint32_t chat_uc_next(const char **p,const char *end){
    if(*p>=end)return 0;
    const unsigned char *s=(const unsigned char*)*p;uint32_t cp=*s;size_t n=1;
    if(*s>=0xc2&&*s<=0xdf){cp=*s&31u;n=2;}else if(*s>=0xe0&&*s<=0xef){cp=*s&15u;n=3;}else if(*s>=0xf0&&*s<=0xf4){cp=*s&7u;n=4;}
    else if(*s>=0x80){(*p)++;return 0xfffdu;}
    if((size_t)(end-*p)<n){(*p)++;return 0xfffdu;}
    for(size_t j=1;j<n;j++){if((s[j]&0xc0)!=0x80){(*p)++;return 0xfffdu;}cp=(cp<<6)|(s[j]&63u);}
    if((n==2&&cp<0x80)||(n==3&&cp<0x800)||(n==4&&cp<0x10000)||(cp>=0xd800&&cp<=0xdfff)||cp>0x10ffff){(*p)++;return 0xfffdu;}
    *p+=n;return cp;
}
unsigned chat_uc_flags(uint32_t cp){
    size_t a=0,z=sizeof(uc_properties)/sizeof(*uc_properties);
    while(a<z){size_t m=a+(z-a)/2;const UcRange *r=&uc_properties[m];if(cp<r->a)z=m;else if(cp>r->z)a=m+1;else return r->flags;}
    return 0;
}
/* Whitespace/token-class measurement is not linguistic segmentation for
 * scripts commonly written without word separators. Reject exact word
 * constraints in those scripts until their segmenter is connected. */
bool chat_uc_needs_word_segmentation(uint32_t c){
    return (c>=0x0e00&&c<=0x0eff)||(c>=0x0f00&&c<=0x0fff)||(c>=0x1000&&c<=0x109f)||
           (c>=0x1780&&c<=0x17ff)||(c>=0x3040&&c<=0x30ff)||(c>=0x31f0&&c<=0x31ff)||
           (c>=0x3400&&c<=0x4dbf)||(c>=0x4e00&&c<=0x9fff)||(c>=0xaa60&&c<=0xaa7f)||
           (c>=0xf900&&c<=0xfaff)||(c>=0xff66&&c<=0xff9f)||(c>=0x1b000&&c<=0x1b16f)||(c>=0x20000&&c<=0x323af);
}
static const UcMap *lookup(const UcMap *v,size_t n,uint32_t cp){
    size_t a=0,z=n;while(a<z){size_t m=a+(z-a)/2;if(cp<v[m].cp)z=m;else if(cp>v[m].cp)a=m+1;else return &v[m];}return NULL;
}
static bool write_cp(ChatBuf *b,uint32_t cp){
    char s[4];size_t n=1;
    if(cp<0x80)s[0]=(char)cp;
    else if(cp<0x800){s[0]=(char)(0xc0|(cp>>6));s[1]=(char)(0x80|(cp&63));n=2;}
    else if(cp<0x10000){s[0]=(char)(0xe0|(cp>>12));s[1]=(char)(0x80|((cp>>6)&63));s[2]=(char)(0x80|(cp&63));n=3;}
    else{s[0]=(char)(0xf0|(cp>>18));s[1]=(char)(0x80|((cp>>12)&63));s[2]=(char)(0x80|((cp>>6)&63));s[3]=(char)(0x80|(cp&63));n=4;}
    return cb_addn(b,s,n);
}
char *chat_uc_map(const char *s,size_t n,UcMapping mapping){
    const UcMap *table=uc_upper;size_t count=sizeof(uc_upper)/sizeof(*uc_upper);
    if(mapping==UC_TO_LOWER){table=uc_lower;count=sizeof(uc_lower)/sizeof(*uc_lower);}
    else if(mapping==UC_TO_FOLD){table=uc_fold;count=sizeof(uc_fold)/sizeof(*uc_fold);}
    ChatBuf b={0};for(const char *p=s;p<s+n;){
        uint32_t cp=chat_uc_next(&p,s+n);const UcMap *m=lookup(table,count,cp);
        if(m){for(size_t j=0;j<m->n;j++)if(!write_cp(&b,m->map[j])){free(b.s);return NULL;}}
        else if(!write_cp(&b,cp)){free(b.s);return NULL;}
    }return cb_take(&b);
}
