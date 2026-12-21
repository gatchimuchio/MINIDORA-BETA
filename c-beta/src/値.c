/* SPDX-License-Identifier: Apache-2.0 */
#include "値.h"
#include <float.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

typedef struct { char *ptr;size_t n,cap; } Buffer;
static MdStatus reserve(Buffer *b,size_t add){
    if(add>SIZE_MAX-b->n-1)return MD_NOMEM;
    size_t need=b->n+add+1;if(need<=b->cap)return MD_OK;
    size_t cap=b->cap?b->cap:64;
    while(cap<need){if(cap>SIZE_MAX/2){cap=need;break;}cap*=2;}
    char *p=realloc(b->ptr,cap);if(!p)return MD_NOMEM;b->ptr=p;b->cap=cap;return MD_OK;
}
static MdStatus append(Buffer *b,const char *s,size_t n){
    MdStatus e=reserve(b,n);if(e!=MD_OK)return e;
    if(n)memcpy(b->ptr+b->n,s,n);
    b->n+=n;b->ptr[b->n]=0;return MD_OK;
}
static MdStatus literal(Buffer *b,const char *s){return append(b,s,strlen(s));}
static bool utf8(MdText t){
    if(t.size&&!t.data)return false;
    for(size_t i=0;i<t.size;){
        uint32_t c=t.data[i++];unsigned n;
        if(c<0x80)continue;
        if(c>=0xc2&&c<=0xdf){n=1;c&=31u;}
        else if(c>=0xe0&&c<=0xef){n=2;c&=15u;}
        else if(c>=0xf0&&c<=0xf4){n=3;c&=7u;}
        else return false;
        if(n>t.size-i)return false;
        for(unsigned k=0;k<n;k++){unsigned z=t.data[i++];if((z&0xc0u)!=0x80u)return false;c=(c<<6)|(z&63u);}
        if((n==2&&c<0x800)||(n==3&&c<0x10000)||c>0x10ffff||(c>=0xd800&&c<=0xdfff))return false;
    }
    return true;
}
static const char hex_digits[]="0123456789abcdef";
static MdStatus quoted(Buffer *b,MdText t){
    if(!utf8(t))return MD_INVALID;
    MdStatus e=literal(b,"\"");if(e!=MD_OK)return e;
    for(size_t i=0;i<t.size;i++){
        unsigned c=t.data[i];const char *esc=NULL;
        switch(c){case '"':esc="\\\"";break;case '\\':esc="\\\\";break;case 8:esc="\\b";break;case 9:esc="\\t";break;case 10:esc="\\n";break;case 12:esc="\\f";break;case 13:esc="\\r";break;default:break;}
        if(esc)e=literal(b,esc);
        else if(c<32){char tmp[6]={'\\','u','0','0',hex_digits[c>>4],hex_digits[c&15]};e=append(b,tmp,6);}
        else e=append(b,(const char *)t.data+i,1);
        if(e!=MD_OK)return e;
    }
    return literal(b,"\"");
}
static MdText ctext(const char *s){return (MdText){(const unsigned char*)s,strlen(s)};}
static bool integer(MdText t){
    if(!t.data||!t.size)return false;
    size_t i=t.data[0]=='-'?1:0;
    if(i==t.size|| (t.data[i]=='0'&&(i||t.size-i!=1)))return false;
    for(;i<t.size;i++)if(t.data[i]<'0'||t.data[i]>'9')return false;
    return true;
}
static bool realhex(double x,char out[64]){
    if(!isfinite(x)||sizeof(double)!=8||DBL_MANT_DIG!=53||DBL_MAX_EXP!=1024)return false;
    uint64_t bits;memcpy(&bits,&x,8);
    const char *sign=bits>>63?"-":"";
    unsigned exp=(unsigned)((bits>>52)&0x7ffu);uint64_t f=bits&UINT64_C(0xfffffffffffff);
    if(!exp&&!f){snprintf(out,64,"%s0x0.0p+0",sign);return true;}
    char frac[14];for(size_t i=0;i<13;i++)frac[i]=hex_digits[(f>>(48-4*i))&15u];frac[13]=0;
    snprintf(out,64,"%s0x%c.%sp%+d",sign,exp?'1':'0',frac,exp?(int)exp-1023:-1022);return true;
}
typedef struct { const MdValue *v[512];size_t depth; } Path;
static MdStatus normalize(const MdValue *v,Buffer *b,Path *path);
typedef struct { char *key,*sort,*value; } Row;
static void clear_rows(Row *r,size_t n){if(r){for(size_t i=0;i<n;i++){free(r[i].key);free(r[i].sort);free(r[i].value);}free(r);}}
static int compare_rows(const void *a,const void *b){return strcmp(((const Row*)a)->sort,((const Row*)b)->sort);}
/* Python sorting key uses json.dumps() default spaces, not signature separators. */
static MdStatus spaced(const char *compact,char **out){
    Buffer b={0};bool in=false,escape=false;MdStatus e=MD_OK;
    for(const char *p=compact;*p;p++){
        if((e=append(&b,p,1))!=MD_OK)goto done;
        if(in){if(escape)escape=false;else if(*p=='\\')escape=true;else if(*p=='"')in=false;}
        else if(*p=='"')in=true;
        else if(*p==','||*p==':'){if((e=literal(&b," "))!=MD_OK)goto done;}
    }
done:
    if(e!=MD_OK)free(b.ptr);else *out=b.ptr;
    return e;
}
static MdStatus normalized_string(const MdValue *v,Path *path,char **out){
    Buffer b={0};MdStatus e=normalize(v,&b,path);
    if(e!=MD_OK)free(b.ptr);else *out=b.ptr;
    return e;
}
static MdStatus emit_sequence(const MdValue *v,Buffer *b,Path *path){
    size_t n=v->as.sequence.count;const MdValue *const *items=v->as.sequence.items;
    if(n&&!items)return MD_INVALID;
    const char *prefix=v->type==MD_TUPLE?"{\"組\":[":v->type==MD_LIST?"{\"列\":[":"{\"集合\":[";
    MdStatus e=literal(b,prefix);if(e!=MD_OK)return e;
    if(v->type==MD_SET){
        if(n>SIZE_MAX/sizeof(Row))return MD_NOMEM;
        Row *rows=calloc(n,sizeof(*rows));if(n&&!rows)return MD_NOMEM;
        for(size_t i=0;i<n;i++){
            if((e=normalized_string(items[i],path,&rows[i].value))!=MD_OK||(e=spaced(rows[i].value,&rows[i].sort))!=MD_OK)goto done;
        }
        if(n>1)qsort(rows,n,sizeof(*rows),compare_rows);
        for(size_t i=0;i<n;i++){
            if(i&&(e=literal(b,","))!=MD_OK)goto done;
            if((e=literal(b,rows[i].value))!=MD_OK)goto done;
        }
done:
        clear_rows(rows,n);if(e!=MD_OK)return e;
    }else for(size_t i=0;i<n;i++){
        if(i&&(e=literal(b,","))!=MD_OK)return e;
        if((e=normalize(items[i],b,path))!=MD_OK)return e;
    }
    return literal(b,"]}");
}
static MdStatus emit_mapping(const MdValue *v,Buffer *b,Path *path){
    size_t n=v->as.mapping.count;if(n&&!v->as.mapping.items)return MD_INVALID;
    if(n>SIZE_MAX/sizeof(Row))return MD_NOMEM;
    Row *rows=calloc(n,sizeof(*rows));if(n&&!rows)return MD_NOMEM;
    MdStatus e=MD_OK;
    for(size_t i=0;i<n;i++){
        const MdPair *p=&v->as.mapping.items[i];
        if((e=normalized_string(p->key,path,&rows[i].key))!=MD_OK||
           (e=spaced(rows[i].key,&rows[i].sort))!=MD_OK||
           (e=normalized_string(p->value,path,&rows[i].value))!=MD_OK)goto done;
    }
    /* Python's sorted is stable in case normalized keys compare equal. */
    for(size_t i=1;i<n;i++){Row current=rows[i];size_t j=i;while(j&&strcmp(rows[j-1].sort,current.sort)>0){rows[j]=rows[j-1];j--;}rows[j]=current;}
    if((e=literal(b,"{\"写像\":["))!=MD_OK)goto done;
    for(size_t i=0;i<n;i++){
        if(i&&(e=literal(b,","))!=MD_OK)goto done;
        if((e=literal(b,"["))!=MD_OK||(e=literal(b,rows[i].key))!=MD_OK||
           (e=literal(b,","))!=MD_OK||(e=literal(b,rows[i].value))!=MD_OK||(e=literal(b,"]"))!=MD_OK)goto done;
    }
    e=literal(b,"]}");
done:
    clear_rows(rows,n);return e;
}
static int field_order(const void *a,const void *b){
    const MdField *x=*(const MdField *const *)a,*y=*(const MdField *const *)b;
    size_t n=x->name.size<y->name.size?x->name.size:y->name.size;
    int d=n?memcmp(x->name.data,y->name.data,n):0;
    return d?d:(x->name.size<y->name.size?-1:x->name.size>y->name.size?1:0);
}
static MdStatus emit_structure(const MdValue *v,Buffer *b,Path *path){
    size_t n=v->as.structure.count;if(n&&!v->as.structure.fields)return MD_INVALID;
    if(n>SIZE_MAX/sizeof(MdField*))return MD_NOMEM;
    const MdField **fields=malloc(n*sizeof(*fields));if(n&&!fields)return MD_NOMEM;
    size_t count=0;MdStatus e=MD_OK;
    for(size_t i=0;i<n;i++)if(v->as.structure.fields[i].semantic){
        const MdField *f=&v->as.structure.fields[i];
        if(!utf8(f->name)){e=MD_INVALID;goto done;}fields[count++]=f;
    }
    if(count>1)qsort(fields,count,sizeof(*fields),field_order);
    if((e=literal(b,"{\"構造型\":"))!=MD_OK||(e=quoted(b,v->as.structure.name))!=MD_OK||(e=literal(b,",\"項目\":{"))!=MD_OK)goto done;
    for(size_t i=0;i<count;i++){
        if(i){
            if(!field_order(&fields[i-1],&fields[i])){e=MD_INVALID;goto done;}
            if((e=literal(b,","))!=MD_OK)goto done;
        }
        if((e=quoted(b,fields[i]->name))!=MD_OK||(e=literal(b,":"))!=MD_OK||
           (e=normalize(fields[i]->value,b,path))!=MD_OK)goto done;
    }
    e=literal(b,"}}");
done:
    free(fields);return e;
}
static MdStatus normalize(const MdValue *v,Buffer *b,Path *path){
    if(!v||path->depth>=sizeof(path->v)/sizeof(path->v[0]))return MD_INVALID;
    for(size_t i=0;i<path->depth;i++)if(path->v[i]==v)return MD_INVALID;
    path->v[path->depth++]=v;
    MdStatus e=MD_OK;
    switch(v->type){
    case MD_NULL:e=literal(b,"null");break;
    case MD_BOOL:e=literal(b,v->as.boolean?"true":"false");break;
    case MD_INT:e=integer(v->as.text)?append(b,(const char*)v->as.text.data,v->as.text.size):MD_INVALID;break;
    case MD_STRING:e=quoted(b,v->as.text);break;
    case MD_FLOAT:{
        char h[64];
        if(!realhex(v->as.real,h)){e=MD_INVALID;break;}
        if((e=literal(b,"{\"実数\":"))==MD_OK&&(e=quoted(b,ctext(h)))==MD_OK)e=literal(b,"}");
        break;
    }
    case MD_BYTES:{
        MdText t=v->as.text;if(t.size&&!t.data){e=MD_INVALID;break;}
        if((e=literal(b,"{\"バイト列\":\""))!=MD_OK)break;
        for(size_t i=0;i<t.size;i++){char h[2]={hex_digits[t.data[i]>>4],hex_digits[t.data[i]&15]};if((e=append(b,h,2))!=MD_OK)break;}
        if(e==MD_OK)e=literal(b,"\"}");
        break;
    }
    case MD_TUPLE:case MD_LIST:case MD_SET:e=emit_sequence(v,b,path);break;
    case MD_MAPPING:e=emit_mapping(v,b,path);break;
    case MD_ENUM:case MD_CONTRACT:
        /* '値' sorts before '列挙型' and '契約型' in Python sort_keys=True. */
        if((e=literal(b,"{\"値\":"))==MD_OK&&(e=normalize(v->as.named.value,b,path))==MD_OK&&
           (e=literal(b,v->type==MD_ENUM?",\"列挙型\":":",\"契約型\":"))==MD_OK&&
           (e=quoted(b,v->as.named.name))==MD_OK)e=literal(b,"}");
        break;
    case MD_STRUCTURE:e=emit_structure(v,b,path);break;
    default:e=MD_INVALID;break;
    }
    path->depth--;return e;
}
MdStatus md_normalize_value(const MdValue *v,char **json){
    if(!json)return MD_INVALID;
    *json=NULL;Path path={0};return normalized_string(v,&path,json);
}
static bool immutable(const MdValue *v,Path *p){
    if(!v||p->depth>=sizeof(p->v)/sizeof(p->v[0]))return false;
    switch(v->type){
    case MD_NULL:case MD_BOOL:return true;
    case MD_INT:return integer(v->as.text);
    case MD_STRING:return utf8(v->as.text);
    case MD_FLOAT:return isfinite(v->as.real);
    case MD_TUPLE:
        for(size_t i=0;i<p->depth;i++)if(p->v[i]==v)return false;
        if(v->as.sequence.count&&!v->as.sequence.items)return false;
        p->v[p->depth++]=v;
        for(size_t i=0;i<v->as.sequence.count;i++)if(!immutable(v->as.sequence.items[i],p)){p->depth--;return false;}
        p->depth--;return true;
    default:return false;
    }
}
bool md_immutable_value(const MdValue *v){Path p={0};return immutable(v,&p);}

static uint32_t rotate(uint32_t x,unsigned n){return (x>>n)|(x<<(32u-n));}
static void sha_block(uint32_t h[8],const unsigned char block[64]){
    static const uint32_t k[64]={
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    uint32_t w[64];
    for(unsigned i=0;i<16;i++)w[i]=(uint32_t)block[4*i]<<24|(uint32_t)block[4*i+1]<<16|(uint32_t)block[4*i+2]<<8|block[4*i+3];
    for(unsigned i=16;i<64;i++){
        uint32_t a=w[i-15],b=w[i-2];
        w[i]=w[i-16]+(rotate(a,7)^rotate(a,18)^(a>>3))+w[i-7]+(rotate(b,17)^rotate(b,19)^(b>>10));
    }
    uint32_t a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],z=h[7];
    for(unsigned i=0;i<64;i++){
        uint32_t t1=z+(rotate(e,6)^rotate(e,11)^rotate(e,25))+((e&f)^(~e&g))+k[i]+w[i];
        uint32_t t2=(rotate(a,2)^rotate(a,13)^rotate(a,22))+((a&b)^(a&c)^(b&c));
        z=g;g=f;f=e;e=d+t1;d=c;c=b;b=a;a=t1+t2;
    }
    h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=z;
}
MdStatus md_sha256(const unsigned char *data,size_t bytes,char out[65]){
    if(!out||(bytes&&!data)||bytes>UINT64_MAX/8)return MD_INVALID;
    uint32_t h[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    size_t original=bytes;
    while(bytes>=64){sha_block(h,data);data+=64;bytes-=64;}
    unsigned char tail[128]={0};if(bytes)memcpy(tail,data,bytes);tail[bytes]=0x80;
    size_t length=bytes<56?64:128;uint64_t bits=(uint64_t)original*8;
    for(unsigned i=0;i<8;i++)tail[length-1-i]=(unsigned char)(bits>>(8*i));
    sha_block(h,tail);if(length==128)sha_block(h,tail+64);
    for(unsigned i=0;i<8;i++)for(unsigned j=0;j<8;j++)out[i*8+j]=hex_digits[(h[i]>>(28-4*j))&15u];
    out[64]=0;return MD_OK;
}
MdStatus md_value_signature(const MdValue *v,char out[65]){
    if(!out)return MD_INVALID;
    char *s=NULL;MdStatus e=md_normalize_value(v,&s);
    if(e==MD_OK)e=md_sha256((const unsigned char*)s,strlen(s),out);
    free(s);return e;
}
