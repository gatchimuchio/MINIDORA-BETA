/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
static bool at(const char *s,const char *p){
    while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;
}
static bool end(const char *s,const char *p){size_t n=strlen(s),m=strlen(p);return n>=m&&at(s+n-m,p);}
static bool strip(char *s,const char *p){if(!end(s,p))return false;s[strlen(s)-strlen(p)]=0;return true;}
static const char *loc(const char *s,const char *p){for(;*s;s++)if(at(s,p))return s;return NULL;}
static bool same(const char *a,const char *b){return a&&b&&chat_equal(a,b);}
static char *span(const char *a,const char *z){
    char *v=chat_slice(a,z?(size_t)(z-a):strlen(a));if(!v)return NULL;
    char *s=chat_trim(v);free(v);return s;
}
static bool term(const char *s){
    if(!s||!*s||strlen(s)>240||strpbrk(s,"\r\n?!;:"))return false;
    const char *const bad[]={"？","。","！","、","なら","ので","という主張","ではない"," and "," or "," because "," if "," is not "};
    for(size_t i=0;i<sizeof(bad)/sizeof(*bad);i++)if(loc(s,bad[i]))return false;
    return true;
}
static void unquote(char *s){
    const char *const left[]={"「","『","\"","“"},*const right[]={"」","』","\"","”"};
    for(size_t i=0;i<4;i++)if(at(s,left[i])&&end(s,right[i])&&strlen(s)>strlen(left[i])+strlen(right[i])){
        strip(s,right[i]);memmove(s,s+strlen(left[i]),strlen(s+strlen(left[i]))+1);return;
    }
}
bool concept_definition(const char *text,bool en,char **name,char **referent){
    *name=*referent=NULL;char *s=meaning_key(text);if(!s)return false;
    const char *a=s,*z=NULL,*b=NULL,*last=NULL;
    if(en){
        const char *const ops[]={" is another name for "," is an alias for "," means the same thing as "," means the same as "};
        for(size_t i=0;i<sizeof(ops)/sizeof(*ops);i++)if((z=loc(s,ops[i]))){b=z+strlen(ops[i]);break;}
    }else{
        const char *const tails[]={"の別名","の別称","のことを指す","のことを指します"};
        for(size_t i=0;i<sizeof(tails)/sizeof(*tails);i++)if(end(s,tails[i])){
            z=loc(s,"は");if(z){b=z+3;last=s+strlen(s)-strlen(tails[i]);}break;
        }
        if(!z&&(end(s,"は同義")||end(s,"は同じ意味"))){
            z=loc(s,"と");if(z){b=z+3;last=loc(b,"は");}
        }
    }
    if(z&&z>a&&b&&(!last||last>b)){
        *name=span(a,z);*referent=span(b,last);
        if(*name&&*referent){unquote(*name);unquote(*referent);}
    }
    bool ok=term(*name)&&term(*referent)&&!same(*name,*referent);
    free(s);if(!ok){free(*name);free(*referent);*name=*referent=NULL;}
    return ok;
}
void concept_free(Concept *c){free(c->subject);free(c->predicate);free(c->object);free(c->time);*c=(Concept){0};}
static bool remember_source(Concept *c,const char *s){
    for(size_t i=0;i<c->source_count;i++)if(c->sources[i]==s)return true;
    if(c->source_count==CONCEPT_PROVENANCE){c->ambiguous=true;return false;}
    c->sources[c->source_count++]=s;return true;
}
/* A directed naming declaration can be chained. Conflicting definitions,
 * cycles and unbounded chains are not collapsed. All original definitions
 * used by a canonical coordinate survive as proof provenance. */
static char *name_key(const Knowledge *k,const MeaningGraph *g,const char *s,bool en,Concept *c,bool *mapped){
    *mapped=false;const char *value=s,*visited[CONCEPT_PROVENANCE+1]={s};size_t n=1,original=c->source_count;
    if(g)for(size_t pass=0;pass<CONCEPT_PROVENANCE;pass++){
        const MeaningRecord *chosen=NULL;
        for(size_t i=0;i<g->count;i++){
            const MeaningRecord *r=&g->records[i];if(r->withdrawn||r->english!=en||r->relation!=ME_EQUIVALENT||!same(r->left,value))continue;
            if(chosen&&!same(chosen->right,r->right)){c->ambiguous=true;break;}
            chosen=r;
        }
        if(c->ambiguous||!chosen)break;
        for(size_t j=0;j<n;j++)if(same(visited[j],chosen->right))c->ambiguous=true;
        if(c->ambiguous||!remember_source(c,chosen->source))break;
        value=chosen->right;visited[n++]=value;*mapped=true;
        if(n==CONCEPT_PROVENANCE+1){c->ambiguous=true;break;}
    }
    if(c->ambiguous){c->source_count=original;*mapped=false;return chat_dup(s);}
    const char *alias=kb_alias(k,"entity",value);*mapped|=!same(alias,s);
    return chat_dup(alias);
}
static bool guards(const char *s){
    const char *const bad[]={"もし","なら","と思","かもしれ","はず","べき","かどうか","という","「","『","（","、","?","？"," if "," might "," may "," should "," must "," because "," or "," and "," not only "," probably ","\"","("};
    for(size_t i=0;i<sizeof(bad)/sizeof(*bad);i++)if(loc(s,bad[i]))return false;
    return true;
}
/* Only recognized state families permit particle/cross-expression
 * equivalence. Arbitrary predicates stay raw; e.g. capable of operating
 * does not mean actually operating. */
bool concept_parse(const Knowledge *k,const MeaningGraph *g,const char *text,bool en,Concept *out){
    *out=(Concept){0};out->english=en;
    if(!text||!*text||!guards(text))return true;
    bool neg=false;char *v=meaning_assertion_key(text,en,&neg);if(!v)return false;
    const char *p=NULL,*right=NULL,*time="nonpast";
    if(en){
        const char *const ops[]={" is "," are "," was "," were "};
        for(size_t i=0;i<4;i++)if((p=loc(v,ops[i]))&&p>v){
            right=p+strlen(ops[i]);if(i>=2)time="past";break;
        }
    }else{
        p=loc(v,"は");if(!p)p=loc(v,"が");
        if(p&&p>v)right=p+3;
    }
    if(!right||!*right||!p){free(v);return true;}
    char *sub=span(v,p),*state=chat_dup(right);
    if(!sub||!state){free(v);free(sub);free(state);return false;}
    /* Japanese past-state inflection is normalized only if the resulting
       state verb is actually in the concept vocabulary. */
    if(!en&&end(state,"ていた")){
        strip(state,"ていた");ChatBuf b={0};cb_add(&b,state);cb_add(&b,"ている");
        char *z=cb_take(&b);if(!z){free(v);free(sub);free(state);return false;}free(state);state=z;time="past";
    }
    const char *label=kb_alias(k,en?"state-en":"state-ja",state);
    bool known=!same(label,state),mapped=false;
    char *subject=name_key(k,g,sub,en,out,&mapped);
    if(!subject){free(v);free(sub);free(state);concept_free(out);return false;}
    /* A term alias can bind a nominal predicate too. State lexical IDs
       are not treated as general entity synonyms. */
    bool other=false;char *obj=known?chat_dup(label):name_key(k,g,state,en,out,&other);
    if(!obj){free(subject);free(v);free(sub);free(state);concept_free(out);return false;}
    if(!out->ambiguous&&(known||mapped||other)&&term(sub)&&term(state)){
        out->subject=subject;out->predicate=chat_dup(known?"state":"copula");out->object=obj;
        out->time=chat_dup(time);out->negative=neg;out->structured=true;
        if(!out->predicate||!out->time){free(v);free(sub);free(state);concept_free(out);return false;}
    }else{free(subject);free(obj);out->source_count=0;}
    free(v);free(sub);free(state);return true;
}
char *concept_key(const Concept *c){
    if(!c->structured)return NULL;
    /* Length-coded role identity prevents delimiter collisions in unknown
       labels; negation remains separate in the inference layer. */
    ChatBuf b={0};cb_fmt(&b,"@%zu:%s%zu:%s%zu:%s%zu:%s",strlen(c->subject),c->subject,strlen(c->predicate),c->predicate,
        strlen(c->object),c->object,strlen(c->time),c->time);return cb_take(&b);
}
bool concept_equal(const Concept *a,const Concept *b){
    return a->structured&&b->structured&&a->negative==b->negative&&same(a->subject,b->subject)&&same(a->predicate,b->predicate)&&same(a->object,b->object)&&same(a->time,b->time);
}
typedef struct {char *v[48];size_t n;} Tokens;
static void token_free(Tokens *t){for(size_t i=0;i<t->n;i++)free(t->v[i]);*t=(Tokens){0};}
static uint32_t cp(const unsigned char **p){
    const unsigned char *s=*p;uint32_t c=*s++;size_t n=0;
    if(c>=0xc2&&c<0xe0){c&=31;n=1;}else if(c>=0xe0&&c<0xf0){c&=15;n=2;}else if(c>=0xf0){c&=7;n=3;}
    for(size_t i=0;i<n&&*s;i++)c=(c<<6)|(*s++&63u);
    *p=s;return c;
}
static int kind(uint32_t c){if(c<128&&isalnum((unsigned char)c))return 1;if((c>=0x3400&&c<=0x9fff)||c==0x3005)return 2;if(c>=0x30a0&&c<=0x30ff)return 3;return 0;}
static bool stop(const char *v){
    const char *const words[]={"a","an","the","is","are","was","were","of","to","in","on","it","this","that","and","or","do","does","did","what","why","how","can","could","would","should","please","こと","意味","話","場合","前提","主張","説明","理由","結論","評価","関係","必要"};
    for(size_t i=0;i<sizeof(words)/sizeof(*words);i++)if(same(v,words[i]))return true;
    return false;
}
static bool tokens(const Knowledge *k,const char *s,Tokens *t){
    const unsigned char *p=(const unsigned char*)s;
    while(*p&&t->n<48){
        const unsigned char *a=p;int x=kind(cp(&p));if(!x)continue;
        while(*p){const unsigned char *q=p;int y=kind(cp(&q));if(y!=x)break;p=q;}
        char *v=chat_slice((const char*)a,(size_t)(p-a));if(!v)return false;
        const char *canon=kb_alias(k,"entity",v);if(!same(canon,v)){char *z=chat_dup(canon);free(v);if(!z)return false;v=z;}
        if(stop(v)||(x==1&&strlen(v)<=1)||(x==2&&strlen(v)<=3)){free(v);continue;}
        bool duplicate=false;for(size_t i=0;i<t->n;i++)if(same(t->v[i],v))duplicate=true;
        if(duplicate)free(v);else t->v[t->n++]=v;
    }return true;
}
size_t concept_overlap(const Knowledge *k,const char *a,const char *b){
    if(!a||!b)return 0;
    if(same(a,b))return 1000;
    Tokens x={0},y={0};size_t n=0;
    if(tokens(k,a,&x)&&tokens(k,b,&y))for(size_t i=0;i<x.n;i++)for(size_t j=0;j<y.n;j++)if(same(x.v[i],y.v[j])){n++;break;}
    token_free(&x);token_free(&y);return n;
}
