/* SPDX-License-Identifier: Apache-2.0 */
#include "駆動.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <math.h>
#include <limits.h>

/* MSVC's C runtime headers lack max_align_t; allocate with the maximum
 * alignment of the fundamental types used by this arena on that target. */
#if defined(_MSC_VER) && !defined(__clang__)
typedef union { long double real; long long integer; void *pointer; } MdArenaAlignment;
#else
typedef max_align_t MdArenaAlignment;
#endif
typedef struct Block { struct Block *next; MdArenaAlignment align; } Block;
typedef struct { Block *blocks;MdStatus status; } Arena;
typedef const MdValue V;
typedef struct { V **items;size_t n,cap; } Vec;
static void clear(Arena *a){Block *b=a->blocks;while(b){Block *next=b->next;free(b);b=next;}a->blocks=NULL;}
static void bad(Arena *a){if(a->status==MD_OK)a->status=MD_INVALID;}
static void *alloc(Arena *a,size_t n,size_t size){
    if(a->status!=MD_OK)return NULL;
    if(size&&n>(SIZE_MAX-sizeof(Block))/size){a->status=MD_NOMEM;return NULL;}
    Block *b=calloc(1,sizeof(*b)+n*size);
    if(!b){a->status=MD_NOMEM;return NULL;}
    b->next=a->blocks;a->blocks=b;return b+1;
}
static bool text_eq(MdText a,MdText b){return a.size==b.size&&(!a.size||(a.data&&b.data&&!memcmp(a.data,b.data,a.size)));}
static MdText text(const char *s){return (MdText){(const unsigned char*)s,strlen(s)};}
static bool str_eq(V *v,const char *s){return v&&v->type==MD_STRING&&text_eq(v->as.text,text(s));}
static bool enum_eq(V *v,const char *s){return v&&v->type==MD_ENUM&&str_eq(v->as.named.value,s);}
static bool typed(V *v,const char *name){return v&&v->type==MD_STRUCTURE&&text_eq(v->as.structure.name,text(name));}
static int tcmp(MdText a,MdText b){size_t n=a.size<b.size?a.size:b.size;int c=n?memcmp(a.data,b.data,n):0;return c?c:(a.size>b.size)-(a.size<b.size);}
static MdText copied(Arena *a,MdText t){
    if(t.size==SIZE_MAX||(t.size&&!t.data)){bad(a);return (MdText){0};}
    unsigned char *p=alloc(a,t.size+1,1);if(p&&t.size)memcpy(p,t.data,t.size);return (MdText){p,t.size};
}
static const char *cstr(Arena *a,V *v){
    if(!v||v->type!=MD_STRING||!v->as.text.size||!v->as.text.data||memchr(v->as.text.data,0,v->as.text.size)){bad(a);return "";}
    return (const char*)copied(a,v->as.text).data;
}
static MdValue *make(Arena *a,MdValueType t){MdValue *v=alloc(a,1,sizeof(*v));if(v)v->type=t;return v;}
static V *nullv(Arena *a){return make(a,MD_NULL);}
static V *boolean(Arena *a,bool x){MdValue *v=make(a,MD_BOOL);if(v)v->as.boolean=x;return v;}
static V *stringt(Arena *a,MdText t){MdValue *v=make(a,MD_STRING);if(v)v->as.text=copied(a,t);return v;}
static V *string(Arena *a,const char *s){return stringt(a,text(s));}
static V *uintv(Arena *a,unsigned long long n){char b[32];snprintf(b,sizeof(b),"%llu",n);MdValue *v=make(a,MD_INT);if(v)v->as.text=copied(a,text(b));return v;}
static unsigned long long uintread(Arena *a,V *v){
    if(!v||v->type!=MD_INT||!v->as.text.size||!v->as.text.data){bad(a);return 0;}
    for(size_t i=0;i<v->as.text.size;i++)if(v->as.text.data[i]<'0'||v->as.text.data[i]>'9'){bad(a);return 0;}
    MdText t=copied(a,v->as.text);if(!t.data)return 0;errno=0;unsigned long long n=strtoull((const char*)t.data,NULL,10);if(errno)bad(a);return n;
}
static V *increment(Arena *a,V *v){unsigned long long n=uintread(a,v);if(n==UINT64_MAX){bad(a);return NULL;}return uintv(a,n+1);}
static V *enumv(Arena *a,const char *type,const char *value){MdValue *v=make(a,MD_ENUM);if(v){v->as.named.name=copied(a,text(type));v->as.named.value=string(a,value);}return v;}
static void push(Arena *a,Vec *v,V *x){
    if(!x){bad(a);return;}if(a->status!=MD_OK)return;
    if(v->n==v->cap){size_t cap=v->cap?v->cap*2:8;if(cap<v->cap){a->status=MD_NOMEM;return;}
        V **p=alloc(a,cap,sizeof(*p));if(!p)return;if(v->n)memcpy(p,v->items,v->n*sizeof(*p));v->items=p;v->cap=cap;}
    v->items[v->n++]=x;
}
static Vec vec(Arena *a,V *v){
    Vec r={0};if(!v||(v->type!=MD_TUPLE&&v->type!=MD_SET&&v->type!=MD_LIST)||(v->as.sequence.count&&!v->as.sequence.items)){bad(a);return r;}
    for(size_t i=0;i<v->as.sequence.count;i++)push(a,&r,v->as.sequence.items[i]);
    return r;
}
static V *sequence(Arena *a,MdValueType type,Vec x){MdValue *v=make(a,type);if(v){v->as.sequence.items=x.items;v->as.sequence.count=x.n;}return v;}
static V *tuple(Arena *a,size_t n,V *const *xs){Vec x={0};for(size_t i=0;i<n;i++)push(a,&x,xs[i]);return sequence(a,MD_TUPLE,x);}
#define TUP(a,...) tuple((a),sizeof((V*[]){__VA_ARGS__})/sizeof(V*),(V*[]){__VA_ARGS__})
static V *get(Arena *a,V *v,const char *name){
    if(v&&v->type==MD_STRUCTURE&&(!v->as.structure.count||v->as.structure.fields))
        for(size_t i=0;i<v->as.structure.count;i++)if(text_eq(v->as.structure.fields[i].name,text(name)))return v->as.structure.fields[i].value;
    bad(a);return NULL;
}
static V *at(Arena *a,V *v,size_t i){if(!v||v->type!=MD_TUPLE||i>=v->as.sequence.count||!v->as.sequence.items){bad(a);return NULL;}return v->as.sequence.items[i];}
static V *record(Arena *a,const char *name,size_t n,const char *const *keys,V *const *values){
    MdValue *v=make(a,MD_STRUCTURE);MdField *f=alloc(a,n,sizeof(*f));if(!v||(!f&&n))return NULL;
    for(size_t i=0;i<n;i++){if(!values[i]){bad(a);return NULL;}f[i]=(MdField){copied(a,text(keys[i])),values[i],true};}
    v->as.structure.name=copied(a,text(name));v->as.structure.fields=f;v->as.structure.count=n;return v;
}
static V *replace(Arena *a,V *v,const char *name,V *value){
    if(!v||v->type!=MD_STRUCTURE||!value){bad(a);return NULL;}
    size_t n=v->as.structure.count;MdValue *r=make(a,MD_STRUCTURE);MdField *f=alloc(a,n,sizeof(*f));
    if(!r||(!f&&n))return NULL;
    bool found=false;for(size_t i=0;i<n;i++){f[i]=v->as.structure.fields[i];if(text_eq(f[i].name,text(name))){f[i].value=value;found=true;}}
    if(!found){bad(a);return NULL;}*r=*v;r->as.structure.fields=f;return r;
}
static V *clone(Arena *a,V *v,size_t depth){
    if(!v||depth>=512){bad(a);return NULL;}MdValue *r=make(a,v->type);if(!r)return NULL;*r=*v;
    switch(v->type){
    case MD_NULL:case MD_BOOL:case MD_FLOAT:break;
    case MD_INT:case MD_STRING:case MD_BYTES:r->as.text=copied(a,v->as.text);break;
    case MD_ENUM:case MD_CONTRACT:r->as.named.name=copied(a,v->as.named.name);r->as.named.value=clone(a,v->as.named.value,depth+1);break;
    case MD_TUPLE:case MD_SET:case MD_LIST:{size_t n=v->as.sequence.count;
        if(n&&!v->as.sequence.items){bad(a);return NULL;}V **p=alloc(a,n,sizeof(*p));if(!p&&n)return NULL;
        for(size_t i=0;i<n;i++)p[i]=clone(a,v->as.sequence.items[i],depth+1);
        r->as.sequence.items=p;break;}
    case MD_MAPPING:{size_t n=v->as.mapping.count;if(n&&!v->as.mapping.items){bad(a);return NULL;}MdPair *p=alloc(a,n,sizeof(*p));if(!p&&n)return NULL;
        for(size_t i=0;i<n;i++)p[i]=(MdPair){clone(a,v->as.mapping.items[i].key,depth+1),clone(a,v->as.mapping.items[i].value,depth+1)};
        r->as.mapping.items=p;break;}
    case MD_STRUCTURE:{size_t n=v->as.structure.count;if(n&&!v->as.structure.fields){bad(a);return NULL;}MdField *p=alloc(a,n,sizeof(*p));if(!p&&n)return NULL;
        for(size_t i=0;i<n;i++)p[i]=(MdField){copied(a,v->as.structure.fields[i].name),clone(a,v->as.structure.fields[i].value,depth+1),v->as.structure.fields[i].semantic};
        r->as.structure.name=copied(a,v->as.structure.name);r->as.structure.fields=p;break;}
    default:bad(a);return NULL;
    }return r;
}
static V *sig(Arena *a,V *v){char h[65];if(a->status!=MD_OK)return NULL;MdStatus e=md_value_signature(v,h);if(e!=MD_OK){a->status=e;return NULL;}return string(a,h);}
static bool equal(Arena *a,V *x,V *y){
    if(!x||!y)return x==y;
    char h[65],j[65];MdStatus e=md_value_signature(x,h);if(e==MD_OK)e=md_value_signature(y,j);if(e!=MD_OK){a->status=e;return false;}return !strcmp(h,j);
}
static bool streqv(V *a,V *b){return a&&b&&a->type==MD_STRING&&b->type==MD_STRING&&text_eq(a->as.text,b->as.text);}
static bool contains(Vec v,V *x){for(size_t i=0;i<v.n;i++)if(streqv(v.items[i],x))return true;return false;}
static void add(Arena *a,Vec *v,V *x){if(!contains(*v,x))push(a,v,x);}
static void removev(Vec *v,V *x){for(size_t i=0;i<v->n;i++)if(streqv(v->items[i],x)){memmove(v->items+i,v->items+i+1,(v->n-i-1)*sizeof(*v->items));v->n--;return;}}
static int compare_strings(const void *x,const void *y){V *a=*(V*const*)x,*b=*(V*const*)y;return tcmp(a->as.text,b->as.text);}
static void sort_strings(Vec *v){if(v->n>1)qsort(v->items,v->n,sizeof(*v->items),compare_strings);}
static Vec setvec(Arena *a,V *v){Vec out={0},raw=vec(a,v);for(size_t i=0;i<raw.n;i++){if(raw.items[i]->type!=MD_STRING){bad(a);return out;}add(a,&out,raw.items[i]);}return out;}
static V *strings(Arena *a,Vec v,MdValueType type){sort_strings(&v);return sequence(a,type,v);}
static Vec setdiff(Arena *a,Vec x,Vec y){Vec r={0};for(size_t i=0;i<x.n;i++)if(!contains(y,x.items[i]))add(a,&r,x.items[i]);return r;}
static Vec setunion(Arena *a,Vec x,Vec y){Vec r={0};for(size_t i=0;i<x.n;i++)add(a,&r,x.items[i]);for(size_t i=0;i<y.n;i++)add(a,&r,y.items[i]);return r;}
static Vec intersection(Arena *a,Vec x,Vec y){Vec r={0};for(size_t i=0;i<x.n;i++)if(contains(y,x.items[i]))add(a,&r,x.items[i]);return r;}
static V *node(Arena *a,const char *kind,V *id){
    const char *s=cstr(a,id);if(a->status!=MD_OK)return NULL;
    size_t n=strlen(kind),m=strlen(s);if(m>SIZE_MAX-n-2){a->status=MD_NOMEM;return NULL;}
    char *p=alloc(a,n+m+2,1);if(!p)return NULL;memcpy(p,kind,n);p[n]=':';memcpy(p+n+1,s,m+1);return string(a,p);
}
static V *id_of(Arena *a,V *v,bool pair){return pair?at(a,v,0):get(a,v,"ID");}
static V *find(Arena *a,Vec group,V *id,bool pair){for(size_t i=0;i<group.n;i++)if(streqv(id_of(a,group.items[i],pair),id))return group.items[i];return NULL;}
static void sort_group(Arena *a,Vec *v,bool pair){
    for(size_t i=1;i<v->n;i++){V *x=v->items[i],*key=id_of(a,x,pair);size_t j=i;
        while(j&&key&&id_of(a,v->items[j-1],pair)&&tcmp(id_of(a,v->items[j-1],pair)->as.text,key->as.text)>0){v->items[j]=v->items[j-1];j--;}v->items[j]=x;}
}
static Vec update_group(Arena *a,Vec prev,Vec updates,Vec deletes,bool pair){
    Vec out={0};
    for(size_t i=0;i<prev.n;i++){V *id=id_of(a,prev.items[i],pair);if(!contains(deletes,id)&&!find(a,updates,id,pair))push(a,&out,prev.items[i]);}
    for(size_t i=0;i<updates.n;i++)push(a,&out,updates.items[i]);
    sort_group(a,&out,pair);return out;
}
static Vec group(Arena *a,V *state,const char *name){return vec(a,get(a,state,name));}
static V *get_item(Arena *a,V *state,const char *group_name,V *id,bool pair){return find(a,group(a,state,group_name),id,pair);}
static V *doc_signature(Arena *a,V *doc){
    V *body=get(a,doc,"本文");if(!body||body->type!=MD_STRING){bad(a);return NULL;}
    char h[65];MdStatus e=md_sha256(body->as.text.data,body->as.text.size,h);if(e!=MD_OK){a->status=e;return NULL;}return string(a,h);
}
static V *memory_signature(Arena *a,V *mem){
    Vec docs=group(a,mem,"正本"),rows={0};sort_group(a,&docs,false);
    for(size_t i=0;i<docs.n;i++){V *x=docs.items[i];push(a,&rows,TUP(a,get(a,x,"ID"),get(a,x,"版"),doc_signature(a,x),get(a,x,"出所"),get(a,x,"時点"),get(a,x,"語彙")));}
    return sig(a,sequence(a,MD_TUPLE,rows));
}
static const char *const recog_fields[]={"対象","関係","値","区分","根拠","反証","条件","依存","範囲","時点","検証契約"};
static V *recognition_signature(Arena *a,V *rec){
    Vec xs={0};
    for(size_t i=0;i<sizeof(recog_fields)/sizeof(*recog_fields);i++){
        V *val=get(a,rec,recog_fields[i]);
        if(i==4||i==5){Vec refs=vec(a,val),keys={0};for(size_t j=0;j<refs.n;j++)push(a,&keys,sig(a,refs.items[j]));
            for(size_t j=1;j<refs.n&&a->status==MD_OK;j++){V *v=refs.items[j],*k=keys.items[j];size_t p=j;
                while(p&&tcmp(keys.items[p-1]->as.text,k->as.text)>0){refs.items[p]=refs.items[p-1];keys.items[p]=keys.items[p-1];p--;}refs.items[p]=v;keys.items[p]=k;}
            val=sequence(a,MD_TUPLE,refs);}
        push(a,&xs,val);
    }return sig(a,sequence(a,MD_TUPLE,xs));
}
static V *draft_signature(Arena *a,V *draft){return sig(a,TUP(a,get(a,draft,"ID"),get(a,draft,"成果"),get(a,draft,"検証器ID"),get(a,draft,"依存署名"),get(a,draft,"追加状態"),get(a,draft,"解消残差")));}
static const char *const edge_keys[]={"前提","後続"};
static V *edge(Arena *a,V *parent,V *child){
    const char *p=cstr(a,parent),*c=cstr(a,child);if(a->status!=MD_OK||!md_edge_valid((MdEdge){p,c})){bad(a);return NULL;}
    return record(a,"minidora.統合駆動_v2.依存.HDS依存辺",2,edge_keys,(V*[]){parent,child});
}
static bool edgeeq(Arena *a,V *x,V *y){return streqv(get(a,x,"前提"),get(a,y,"前提"))&&streqv(get(a,x,"後続"),get(a,y,"後続"));}
static bool edgehas(Arena *a,Vec v,V *x){for(size_t i=0;i<v.n;i++)if(edgeeq(a,v.items[i],x))return true;return false;}
static void edgeadd(Arena *a,Vec *v,V *x){if(x&&!edgehas(a,*v,x))push(a,v,x);}
static int edgecmp(Arena *a,V *x,V *y){V *p=get(a,x,"前提"),*q=get(a,y,"前提");if(!p||!q||p->type!=MD_STRING||q->type!=MD_STRING){bad(a);return 0;}int r=tcmp(p->as.text,q->as.text);
    p=get(a,x,"後続");q=get(a,y,"後続");if(!p||!q||p->type!=MD_STRING||q->type!=MD_STRING){bad(a);return 0;}return r?r:tcmp(p->as.text,q->as.text);}
static void sort_edges(Arena *a,Vec *v){for(size_t i=1;i<v->n;i++){V *x=v->items[i];size_t j=i;while(j&&edgecmp(a,v->items[j-1],x)>0){v->items[j]=v->items[j-1];j--;}v->items[j]=x;}}
static Vec edge_union(Arena *a,Vec x,Vec y){Vec v={0};for(size_t i=0;i<x.n;i++)edgeadd(a,&v,x.items[i]);for(size_t i=0;i<y.n;i++)edgeadd(a,&v,y.items[i]);sort_edges(a,&v);return v;}
static Vec edge_diff(Arena *a,Vec x,Vec y){Vec r={0};for(size_t i=0;i<x.n;i++)if(!edgehas(a,y,x.items[i]))edgeadd(a,&r,x.items[i]);sort_edges(a,&r);return r;}
static Vec all_edges(Arena *a,V *s){
    Vec out=group(a,s,"依存"),rec=group(a,s,"認識"),hyp=group(a,s,"仮説"),draft=group(a,s,"草案");
    for(size_t i=0;i<rec.n;i++){V *x=rec.items[i],*id=get(a,x,"ID"),*child=node(a,"認識",id);
        Vec deps=group(a,x,"依存");
        for(size_t j=0;j<deps.n;j++)if(!streqv(id,deps.items[j]))edgeadd(a,&out,edge(a,node(a,"認識",deps.items[j]),child));
        for(size_t g=0;g<2;g++){Vec refs=group(a,x,g?"反証":"根拠");for(size_t j=0;j<refs.n;j++)edgeadd(a,&out,edge(a,node(a,"資料",get(a,refs.items[j],"資料ID")),child));}}
    for(size_t i=0;i<hyp.n;i++){V *x=hyp.items[i],*child=node(a,"仮説",get(a,x,"ID"));Vec ds=group(a,x,"依存"),ps=group(a,x,"予測");
        for(size_t j=0;j<ds.n;j++)edgeadd(a,&out,edge(a,node(a,"認識",ds.items[j]),child));
        for(size_t j=0;j<ps.n;j++)edgeadd(a,&out,edge(a,node(a,"認識",get(a,ps.items[j],"観測ID")),child));}
    for(size_t i=0;i<draft.n;i++){V *x=draft.items[i],*child=node(a,"草案",get(a,x,"ID"));Vec ds=group(a,x,"依存署名");
        for(size_t j=0;j<ds.n;j++){V *p=at(a,ds.items[j],0);if(!streqv(p,child))edgeadd(a,&out,edge(a,p,child));}}
    sort_edges(a,&out);return out;
}
static MdEdge *cedges(Arena *a,Vec es){MdEdge *r=alloc(a,es.n,sizeof(*r));if(!r&&es.n)return NULL;for(size_t i=0;i<es.n;i++)r[i]=(MdEdge){cstr(a,get(a,es.items[i],"前提")),cstr(a,get(a,es.items[i],"後続"))};return r;}
static MdStrings cstrings(Arena *a,Vec xs){const char **p=alloc(a,xs.n,sizeof(*p));if(!p&&xs.n)return (MdStrings){0};for(size_t i=0;i<xs.n;i++)p[i]=cstr(a,xs.items[i]);return (MdStrings){p,xs.n};}
static Vec reachable(Arena *a,Vec root,Vec es,bool upstream){
    Vec out={0};MdStrings rs=cstrings(a,root);MdEdge *ed=cedges(a,es);if(a->status!=MD_OK)return out;
    MdSet result={0};MdStatus e=md_reachable(rs,ed,es.n,upstream,&result);if(e!=MD_OK){a->status=e;return out;}
    for(size_t i=0;i<result.count;i++)add(a,&out,string(a,result.items[i]));
    md_set_free(&result);return out;
}
typedef enum { K_STATE,K_REC,K_HYP,K_DOC,K_DRAFT,K_FORM,K_BRANCH,K_RESULT,K_SUBJECT,K_INVALID } Kind;
static Kind node_kind(Arena *a,V *n,V **id){
    const char *s=cstr(a,n);if(a->status!=MD_OK)return K_INVALID;const char *p=strchr(s,':');if(!p||!p[1]){bad(a);return K_INVALID;}
    const char *kinds[]={"状態","認識","仮説","資料","草案","形成","枝","成果","主体"};
    for(size_t i=0;i<9;i++)if((size_t)(p-s)==strlen(kinds[i])&&!memcmp(s,kinds[i],(size_t)(p-s))){*id=string(a,p+1);return (Kind)i;}
    bad(a);return K_INVALID;
}
static const char *const group_names[]={"成立状態","認識","仮説","正本","草案","形成関係","枝","成果","主体状態"};
static V *node_item(Arena *a,V *s,Kind k,V *id){
    if(k==K_INVALID||k==K_STATE)return NULL;
    return get_item(a,k==K_DOC?get(a,s,"記憶"):s,group_names[k],id,k==K_RESULT||k==K_SUBJECT);
}
static V *node_value(Arena *a,V *s,V *n){
    V *id=NULL;Kind k=node_kind(a,n,&id);if(k==K_INVALID)return NULL;
    if(k==K_STATE)return TUP(a,string(a,"存在"),boolean(a,contains(group(a,s,"成立状態"),id)));
    V *x=node_item(a,s,k,id);if(!x)return TUP(a,string(a,"不存在"));
    V *value=k==K_REC?recognition_signature(a,x):k==K_DRAFT?draft_signature(a,x):(k==K_RESULT||k==K_SUBJECT)?at(a,x,1):x;
    return TUP(a,string(a,"存在"),value);
}
static V *node_signature(Arena *a,V *s,V *n){
    Vec es=all_edges(a,s),roots={0};add(a,&roots,n);Vec related=setunion(a,roots,reachable(a,roots,es,true)),rows={0},connections={0};
    sort_strings(&related);
    for(size_t i=0;i<related.n;i++)push(a,&rows,TUP(a,related.items[i],node_value(a,s,related.items[i])));
    for(size_t i=0;i<es.n;i++)if(contains(related,get(a,es.items[i],"前提"))&&contains(related,get(a,es.items[i],"後続")))push(a,&connections,es.items[i]);
    return sig(a,TUP(a,string(a,"依存意味署名-v3"),n,sequence(a,MD_TUPLE,rows),sequence(a,MD_TUPLE,connections)));
}
static V *state_signature(Arena *a,V *s){
    if(!typed(s,"minidora.HDS実行主体.HDS実行状態")){bad(a);return NULL;}
    Vec rec=group(a,s,"認識"),pairs={0},edges=group(a,s,"依存");
    sort_group(a,&rec,false);sort_edges(a,&edges);
    for(size_t i=0;i<rec.n;i++)push(a,&pairs,TUP(a,get(a,rec.items[i],"ID"),recognition_signature(a,rec.items[i])));
    Vec hyp=group(a,s,"仮説"),obs=group(a,s,"観測要求");sort_group(a,&hyp,false);sort_group(a,&obs,false);
    V *mem=get(a,s,"記憶");
    return sig(a,TUP(a,get(a,s,"目的"),strings(a,setvec(a,get(a,s,"要求状態")),MD_TUPLE),strings(a,setvec(a,get(a,s,"成立状態")),MD_TUPLE),
        strings(a,setvec(a,get(a,s,"残差")),MD_TUPLE),get(a,s,"成果"),get(a,s,"主体状態"),sequence(a,MD_TUPLE,pairs),get(a,s,"要求認識"),
        sequence(a,MD_TUPLE,edges),sequence(a,MD_TUPLE,hyp),sequence(a,MD_TUPLE,obs),memory_signature(a,mem),get(a,mem,"圧縮"),
        get(a,s,"枝"),get(a,s,"草案"),get(a,s,"形成関係"),get(a,s,"再評価待ち"),get(a,s,"指示関係")));
}
static bool source_matches(Arena *a,V *s,V *src){
    V *doc=node_item(a,s,K_DOC,get(a,src,"資料ID"));return doc&&streqv(get(a,doc,"版"),get(a,src,"版"))&&streqv(doc_signature(a,doc),get(a,src,"内容署名"));
}
static MdRecognitionKind kind(Arena *a,V *v){
    const char *kinds[]={"確定","暫定","弱支持","競合","条件付き","未観測","保留","棄却","失効"};
    for(size_t i=0;i<9;i++)if(enum_eq(v,kinds[i]))return (MdRecognitionKind)i;
    bad(a);return MD_EXPIRED;
}
static bool rec_valid(Arena *a,V *s,V *id,bool ignore_pending){
    Vec rec=group(a,s,"認識"),docs=group(a,get(a,s,"記憶"),"正本");
    MdRecognition *rs=alloc(a,rec.n,sizeof(*rs));MdDocument *ds=alloc(a,docs.n,sizeof(*ds));if(a->status!=MD_OK)return false;
    for(size_t i=0;i<docs.n;i++)ds[i]=(MdDocument){cstr(a,get(a,docs.items[i],"ID")),cstr(a,get(a,docs.items[i],"版")),cstr(a,doc_signature(a,docs.items[i]))};
    for(size_t i=0;i<rec.n;i++){
        V *x=rec.items[i];Vec ev=group(a,x,"根拠");MdSource *src=alloc(a,ev.n,sizeof(*src));if(a->status!=MD_OK)return false;
        for(size_t j=0;j<ev.n;j++)src[j]=(MdSource){cstr(a,get(a,ev.items[j],"資料ID")),cstr(a,get(a,ev.items[j],"版")),cstr(a,get(a,ev.items[j],"内容署名"))};
        V *contract=get(a,x,"検証契約");
        const char *c=contract&&contract->type==MD_STRING&&!contract->as.text.size?"":cstr(a,contract);
        rs[i]=(MdRecognition){cstr(a,get(a,x,"ID")),kind(a,get(a,x,"区分")),src,ev.n,group(a,x,"条件").n,group(a,x,"反証").n,cstrings(a,group(a,x,"依存")),c};
    }
    MdStrings pending=ignore_pending?(MdStrings){0}:cstrings(a,group(a,s,"再評価待ち"));
    const char *key=cstr(a,id);if(a->status!=MD_OK)return false;bool valid=false;MdStatus e=md_recognition_valid(&(MdRecognitionState){rs,rec.n,ds,docs.n,pending},key,&valid);if(e!=MD_OK)a->status=e;return valid;
}
static bool node_valid(Arena *a,V *s,V *n){
    if(contains(group(a,s,"再評価待ち"),n))return false;
    V *id=NULL;Kind k=node_kind(a,n,&id);
    if(k==K_REC)return rec_valid(a,s,id,false);
    if(k==K_STATE)return contains(group(a,s,"成立状態"),id);
    V *x=node_item(a,s,k,id);if(!x)return false;
    if(k==K_HYP)return !enum_eq(get(a,x,"区分"),"失効")&&!enum_eq(get(a,x,"区分"),"棄却");
    if(k==K_DRAFT)return str_eq(get(a,x,"区分"),"検証済み");
    if(k==K_FORM){V *contract=get(a,x,"検証契約");return enum_eq(get(a,x,"採用状態"),"有効")&&contract&&contract->type==MD_STRING&&contract->as.text.size&&!group(a,x,"未解決反例").n;}
    return true;
}
static MdStatus copy_signature(Arena *a,V *v,char out[65]){
    if(a->status!=MD_OK)return a->status;
    if(!out||!v||v->type!=MD_STRING||v->as.text.size!=64)return MD_INVALID;
    memcpy(out,v->as.text.data,64);out[64]=0;return MD_OK;
}
MdStatus md_state_signature(V *s,char h[65]){Arena a={0};V *v=state_signature(&a,s);MdStatus e=copy_signature(&a,v,h);clear(&a);return e;}
MdStatus md_state_node_signature(V *s,const char *n,char h[65]){if(!n)return MD_INVALID;Arena a={0};V *v=node_signature(&a,s,string(&a,n));MdStatus e=copy_signature(&a,v,h);clear(&a);return e;}
MdStatus md_state_recognition_signature(V *r,char h[65]){Arena a={0};V *v=recognition_signature(&a,r);MdStatus e=copy_signature(&a,v,h);clear(&a);return e;}
MdStatus md_state_node_valid(V *s,const char *n,bool *valid){if(!n||!valid)return MD_INVALID;Arena a={0};*valid=node_valid(&a,s,string(&a,n));MdStatus e=a.status;clear(&a);return e;}
typedef struct{Arena *a;V *s;} ValidContext;
static bool valid_adapter(const char *n,void *ctx){ValidContext *v=ctx;return node_valid(v->a,v->s,string(v->a,n));}
static bool dependency_closed(Arena *a,V *s,Vec goals){
    Vec es=all_edges(a,s);MdStrings g=cstrings(a,goals);MdEdge *edges=cedges(a,es);
    if(a->status!=MD_OK)return false;
    bool closed=false;ValidContext ctx={a,s};
    MdStatus e=md_graph_closed(g,edges,es.n,valid_adapter,&ctx,&closed);
    if(e!=MD_OK)a->status=e;
    return a->status==MD_OK&&closed;
}
static bool prefix(Arena *a,V *n,const char *kind,V **id){
    const char *p=cstr(a,n);if(a->status!=MD_OK)return false;
    size_t l=strlen(kind);if(strlen(p)<=l||memcmp(p,kind,l)||p[l]!=':')return false;
    if(!p[l+1]){bad(a);return false;}
    *id=string(a,p+l+1);return true;
}
static bool purpose_valid(Arena *a,V *s,V *n);
static V *condition_observation(Arena *a,V *s,V *condition);
static V *instruction(Arena *a,V *s){
    V *v=get(a,s,"指示関係");
    if(v&&v->type!=MD_NULL&&!typed(v,"minidora.コア.指示関係.HDS指示関係"))bad(a);
    return v;
}
static V *condition_item(Arena *a,V *s,V *id){
    V *d=instruction(a,s);return d&&d->type!=MD_NULL?find(a,group(a,d,"条件"),id,false):NULL;
}
static bool purpose_valid(Arena *a,V *s,V *n){
    V *id=NULL;
    if(prefix(a,n,"残差",&id))return !contains(group(a,s,"残差"),id);
    if(prefix(a,n,"認識座標",&id))return get_item(a,s,"認識",id,false)!=NULL;
    if(prefix(a,n,"観測要求",&id))return get_item(a,s,"観測要求",id,false)!=NULL;
    if(prefix(a,n,"指示条件",&id)){
        V *c=condition_item(a,s,id);
        return c&&str_eq(get(a,condition_observation(a,s,c),"判定"),"成立");
    }
    return node_valid(a,s,n);
}
static V *purpose_signature(Arena *a,V *s,V *n){
    V *id=NULL,*x=NULL;
    if(prefix(a,n,"残差",&id))return sig(a,TUP(a,n,boolean(a,contains(group(a,s,"残差"),id))));
    if(prefix(a,n,"認識座標",&id)){x=get_item(a,s,"認識",id,false);return sig(a,TUP(a,n,x?x:nullv(a)));}
    if(prefix(a,n,"観測要求",&id)){x=get_item(a,s,"観測要求",id,false);return sig(a,TUP(a,n,x?x:nullv(a)));}
    if(prefix(a,n,"指示条件",&id)){
        V *d=instruction(a,s),*c=condition_item(a,s,id);
        return sig(a,TUP(a,d&&d->type!=MD_NULL?sig(a,d):nullv(a),c?c:nullv(a),c?condition_observation(a,s,c):nullv(a)));
    }
    return node_signature(a,s,n);
}
/* 指示条件の実値。元版と同じく依存全体の有効性・非循環も要求する。 */
static V *instruction_value(Arena *a,V *s,V *n,bool *valid){
    *valid=false;
    V *id=NULL;
    /* 指示条件は別の指示条件の判定を再帰参照しない（正本の型制約）。 */
    if(prefix(a,n,"指示条件",&id)){bad(a);return nullv(a);}
    if(!purpose_valid(a,s,n))return nullv(a);
    if(prefix(a,n,"残差",&id)){*valid=true;return boolean(a,true);}
    if(prefix(a,n,"認識座標",&id)){*valid=true;return get_item(a,s,"認識",id,false);}
    if(prefix(a,n,"観測要求",&id)){*valid=true;return get_item(a,s,"観測要求",id,false);}
    Vec goals={0};add(a,&goals,n);if(!dependency_closed(a,s,goals))return nullv(a);
    *valid=true;
    if(prefix(a,n,"認識",&id))return get(a,get_item(a,s,"認識",id,false),"値");
    return at(a,node_value(a,s,n),1);
}
static bool blocked_coordinate(Arena *a,Vec coords,V *id){
    V *c=find(a,coords,id,false);if(!c)return false;
    V *state=get(a,c,"状態");return enum_eq(state,"矛盾")||enum_eq(state,"留保");
}
static V *condition_observation(Arena *a,V *s,V *c){
    V *n=get(a,c,"ノード");bool valid=false;V *value=instruction_value(a,s,n,&valid);
    V *d=instruction(a,s),*coord=get(a,c,"座標ID");Vec coords=group(a,d,"座標"),refs=group(a,c,"参照座標");
    bool blocked=blocked_coordinate(a,coords,coord);
    for(size_t i=0;i<refs.n;i++)if(blocked_coordinate(a,coords,refs.items[i]))blocked=true;
    const char *status,*reason;
    if(blocked){status="未確定";reason="評価が依拠する座標に矛盾または留保がある";}
    else if(!valid){status="未確定";reason="必要なノードが未成立または依存失効";}
    else if(str_eq(get(a,c,"判定"),"有効")){status="成立";reason="実ノードと依存の有効性を確認";}
    else{
        bool ok=equal(a,value,get(a,c,"期待値"));
        if(str_eq(get(a,c,"判定"),"不一致"))ok=!ok;
        status=ok?"成立":"不成立";reason=ok?"期待内容との型付き照合が成立":"期待内容と実際の内容が不一致";
    }
    const char *const keys[]={"ID","座標ID","ノード","判定","観測署名","理由"};
    return record(a,"minidora.統合駆動_v2.指示接続.HDS条件観測",6,keys,(V*[]){
        get(a,c,"ID"),coord,n,string(a,status),sig(a,TUP(a,n,boolean(a,valid),value)),string(a,reason)});
}
static bool instruction_closed(Arena *a,V *s){
    V *d=instruction(a,s);if(!d||a->status!=MD_OK)return false;
    if(d->type==MD_NULL)return true;
    Vec conditions=group(a,d,"条件"),recipients=group(a,d,"帰還先"),
        needed=group(a,d,"要接続座標"),connected={0},ops=group(a,d,"作用対応");
    for(size_t i=0;i<conditions.n;i++){
        V *c=conditions.items[i];add(a,&connected,get(a,c,"座標ID"));
        connected=setunion(a,connected,group(a,c,"参照座標"));
    }
    for(size_t i=0;i<recipients.n;i++)add(a,&connected,get(a,recipients.items[i],"座標ID"));
    for(size_t i=0;i<ops.n;i++){
        connected=setunion(a,connected,group(a,ops.items[i],"対象座標"));add(a,&connected,get(a,ops.items[i],"作用座標"));
    }
    if(setdiff(a,needed,connected).n)return false;
    bool achievement=false;
    for(size_t i=0;i<conditions.n;i++){
        V *c=conditions.items[i],*stage=get(a,c,"段階");
        if(str_eq(stage,"達成"))achievement=true;
        if((str_eq(stage,"維持")||str_eq(stage,"達成")||str_eq(stage,"返却"))&&
            !str_eq(get(a,condition_observation(a,s,c),"判定"),"成立"))return false;
    }
    if(!achievement)return false;
    for(size_t i=0;i<recipients.n;i++){
        bool valid=false;(void)instruction_value(a,s,get(a,recipients.items[i],"ノード"),&valid);if(!valid)return false;
    }
    return a->status==MD_OK;
}
static bool state_closed(Arena *a,V *s){
    Vec requested=group(a,s,"要求状態"),established=group(a,s,"成立状態"),recognized=group(a,s,"要求認識"),goals={0};
    if(setdiff(a,requested,established).n||group(a,s,"残差").n)return false;
    for(size_t i=0;i<requested.n;i++)add(a,&goals,node(a,"状態",requested.items[i]));
    for(size_t i=0;i<recognized.n;i++)add(a,&goals,node(a,"認識",recognized.items[i]));
    return dependency_closed(a,s,goals)&&instruction_closed(a,s);
}
MdStatus md_state_closed(V *s,bool *closed){
    if(!closed)return MD_INVALID;
    Arena a={0};*closed=state_closed(&a,s);MdStatus result=a.status;clear(&a);return result;
}
MdStatus md_purpose_node_valid(V *s,const char *n,bool *valid){
    if(!n||!valid)return MD_INVALID;
    Arena a={0};*valid=purpose_valid(&a,s,string(&a,n));MdStatus e=a.status;clear(&a);return e;
}
MdStatus md_purpose_node_signature(V *s,const char *n,char h[65]){
    if(!n)return MD_INVALID;
    Arena a={0};V *v=purpose_signature(&a,s,string(&a,n));MdStatus e=copy_signature(&a,v,h);clear(&a);return e;
}
static V *subject_value(Arena *a,V *s,const char *key){
    V *p=get_item(a,s,"主体状態",string(a,key),true);return p?at(a,p,1):nullv(a);
}
static V *result_value(Arena *a,V *s,const char *key){
    V *p=get_item(a,s,"成果",string(a,key),true);return p?at(a,p,1):nullv(a);
}
static V *purpose_contract(Arena *a,V *s){
    V *entry=get_item(a,s,"主体状態",string(a,"HDS目的正本"),true);
    V *original=entry?sequence(a,MD_TUPLE,vec(a,at(a,entry,1))):sequence(a,MD_TUPLE,(Vec){0});
    V *d=instruction(a,s),*contract=NULL;
    if(d&&d->type==MD_NULL)contract=TUP(a,get(a,s,"目的"),get(a,s,"要求状態"),get(a,s,"要求認識"),original);
    else contract=TUP(a,get(a,s,"目的"),get(a,s,"要求状態"),get(a,s,"要求認識"),original,d,
        result_value(a,s,"HDSコア入力"),subject_value(a,s,"HDSコア入力署名"),subject_value(a,s,"HDS入力案件"));
    return sig(a,contract);
}
MdStatus md_purpose_contract_signature(V *s,char h[65]){
    Arena a={0};V *v=purpose_contract(&a,s);MdStatus e=copy_signature(&a,v,h);clear(&a);return e;
}
static Vec ids(Arena *a,Vec g,bool pair){Vec r={0};for(size_t i=0;i<g.n;i++){V *id=id_of(a,g.items[i],pair);if(!id||id->type!=MD_STRING){bad(a);break;}add(a,&r,id);}return r;}
static Vec changed(Arena *a,Vec old,Vec newv,bool pair,bool draft){
    Vec all=setunion(a,ids(a,old,pair),ids(a,newv,pair)),out={0};sort_strings(&all);
    for(size_t i=0;i<all.n;i++){V *id=all.items[i],*x=find(a,old,id,pair),*y=find(a,newv,id,pair);
        if(x&&y&&draft){x=draft_signature(a,x);y=draft_signature(a,y);}
        if(x&&y&&pair){x=at(a,x,1);y=at(a,y,1);}
        if(!equal(a,x,y))add(a,&out,id);}
    return out;
}
static Vec recognition_diff(Arena *a,Vec old,Vec newv){
    Vec all=setunion(a,ids(a,old,false),ids(a,newv,false)),out={0};sort_strings(&all);
    const char *keys[]={"ID","変更項目","前署名","後署名"};
    for(size_t i=0;i<all.n;i++){
        V *id=all.items[i],*x=find(a,old,id,false),*y=find(a,newv,id,false);
        V *xs=x?recognition_signature(a,x):nullv(a),*ys=y?recognition_signature(a,y):nullv(a);
        Vec fields={0};
        if(!x||!y)push(a,&fields,string(a,x?"削除":"追加"));
        else if(!streqv(xs,ys))for(size_t j=0;j<sizeof(recog_fields)/sizeof(*recog_fields);j++)
            if(!equal(a,get(a,x,recog_fields[j]),get(a,y,recog_fields[j])))push(a,&fields,string(a,recog_fields[j]));
        if(!x||!y||!streqv(xs,ys)){
            push(a,&out,record(a,"minidora.統合駆動_v2.認識.HDS認識差",4,keys,(V*[]){id,sequence(a,MD_TUPLE,fields),xs,ys}));}
    }return out;
}
static Vec qualified(Arena *a,const char *k,Vec xs){Vec out={0};for(size_t i=0;i<xs.n;i++)add(a,&out,node(a,k,xs.items[i]));return out;}
static Vec change_nodes(Arena *a,V *old,V *newv,const char *group_name,const char *kind_name,bool pair,bool draft){
    return qualified(a,kind_name,changed(a,group(a,old,group_name),group(a,newv,group_name),pair,draft));
}
static V *expired_recognition(Arena *a,V *x){
    if(enum_eq(get(a,x,"区分"),"失効"))return x;
    x=replace(a,x,"区分",enumv(a,"minidora.統合駆動_v2.認識.認識区分","失効"));
    return replace(a,x,"改訂",increment(a,get(a,x,"改訂")));
}
static V *invalidate(Arena *a,V *s,V *n,bool *exists){
    V *id=NULL;Kind k=node_kind(a,n,&id);*exists=false;
    if(k==K_STATE){
        Vec xs=group(a,s,"成立状態");if(!contains(xs,id))return s;
        *exists=true;removev(&xs,id);return replace(a,s,"成立状態",strings(a,xs,MD_SET));}
    if(k==K_DOC||k==K_SUBJECT||k==K_INVALID)return s;
    Vec g=group(a,s,group_names[k]);V *x=find(a,g,id,k==K_RESULT);if(!x)return s;
    *exists=true;Vec updates={0},deletes={0};
    if(k==K_RESULT)add(a,&deletes,id);
    else{
        if(k==K_REC)x=expired_recognition(a,x);
        else if(k==K_HYP)x=replace(a,x,"区分",enumv(a,"minidora.統合駆動_v2.認識.認識区分","失効"));
        else if(k==K_DRAFT)x=replace(a,x,"区分",string(a,"失効"));
        else if(k==K_BRANCH){Vec rec=group(a,x,"認識"),out={0};for(size_t j=0;j<rec.n;j++)push(a,&out,expired_recognition(a,rec.items[j]));x=replace(a,x,"認識",sequence(a,MD_TUPLE,out));}
        else if(k==K_FORM&&!enum_eq(get(a,x,"採用状態"),"棄却")){
            x=replace(a,x,"検証契約",string(a,""));
            x=replace(a,x,"復帰検証契約",string(a,""));
            x=replace(a,x,"採用状態",enumv(a,"minidora.統合駆動_v2.形成.HDS形成採用状態","隔離"));
            x=replace(a,x,"版",increment(a,get(a,x,"版")));}
        push(a,&updates,x);
    }
    return replace(a,s,group_names[k],sequence(a,MD_TUPLE,update_group(a,g,updates,deletes,k==K_RESULT)));
}
/* 再検証判定は、Python正本の新状態（失効処理前）で一貫して実施。 */
static bool revalid(Arena *a,V *s,V *n,Vec candidates,Vec new_edges,Vec proofs,Vec origin,Vec direct_rec){
    if(!contains(candidates,n))return false;
    V *id=NULL;Kind k=node_kind(a,n,&id);if(k==K_INVALID)return false;
    V *r=k==K_REC?find(a,direct_rec,id,false):NULL;
    for(size_t i=0;i<new_edges.n;i++){
        V *e=new_edges.items[i];if(!streqv(get(a,e,"後続"),n))continue;
        V *p=get(a,e,"前提"),*pid=NULL;Kind pk=node_kind(a,p,&pid);
        if(pk==K_DOC&&r){
            bool refers=false,matches=true;
            for(size_t g=0;g<2;g++){Vec refs=group(a,r,g?"反証":"根拠");for(size_t j=0;j<refs.n;j++){
                if(streqv(get(a,refs.items[j],"資料ID"),pid))refers=true;
                if(!source_matches(a,s,refs.items[j]))matches=false;}}
            V *contract=get(a,r,"検証契約");
            if(refers&&matches&&(!enum_eq(get(a,r,"区分"),"確定")||
               (contract&&contract->type==MD_STRING&&contract->as.text.size&&rec_valid(a,s,id,true))))continue;
        }
        bool provisional=k==K_HYP||k==K_BRANCH||(r&&!enum_eq(get(a,r,"区分"),"確定"));
        V *proof=find(a,proofs,p,true);
        if(contains(origin,p)||!proof||!streqv(at(a,proof,1),node_signature(a,s,p))||(!provisional&&!node_valid(a,s,p)))return false;
    }
    return a->status==MD_OK;
}
static V *initial_update(Arena *a,V *prev,V *act){
    Vec add_states=group(a,act,"追加状態"),del_states=group(a,act,"削除状態"),
        clear_res=group(a,act,"解消残差"),add_res=group(a,act,"追加残差");
    V *status=get(a,act,"状態");
    if((!enum_eq(status,"成立")&&!enum_eq(status,"保留")&&!enum_eq(status,"失敗")&&!enum_eq(status,"非適用"))||
       (!enum_eq(status,"成立")&&(add_states.n||clear_res.n))||intersection(a,add_states,del_states).n||intersection(a,clear_res,add_res).n){bad(a);return NULL;}
    Vec proofs=group(a,act,"検証依存");
    for(size_t i=0;i<proofs.n;i++)if(!streqv(at(a,proofs.items[i],1),node_signature(a,prev,at(a,proofs.items[i],0)))){bad(a);return NULL;}
    V *next=replace(a,prev,"成立状態",strings(a,setunion(a,setdiff(a,group(a,prev,"成立状態"),del_states),add_states),MD_SET));
    next=replace(a,next,"残差",strings(a,setunion(a,setdiff(a,group(a,prev,"残差"),clear_res),add_res),MD_SET));
    static const char *groups[][3]={{"成果","成果","成果削除"},{"主体状態","主体状態差分",NULL},{"認識","認識更新","認識削除"},
        {"仮説","仮説更新",NULL},{"観測要求","観測要求追加",NULL},{"枝","枝更新",NULL},{"草案","草案更新",NULL},{"形成関係","形成更新",NULL}};
    for(size_t i=0;i<8;i++){
        Vec update=group(a,act,groups[i][1]),del=groups[i][2]?group(a,act,groups[i][2]):(Vec){0};
        if(intersection(a,ids(a,update,i<2),del).n){bad(a);return NULL;}
        next=replace(a,next,groups[i][0],sequence(a,MD_TUPLE,update_group(a,group(a,prev,groups[i][0]),update,del,i<2)));
    }
    Vec edadd=group(a,act,"依存追加"),eddel=group(a,act,"依存削除");
    for(size_t i=0;i<edadd.n;i++)if(edgehas(a,eddel,edadd.items[i])){bad(a);return NULL;}
    next=replace(a,next,"依存",sequence(a,MD_TUPLE,edge_union(a,edge_diff(a,group(a,prev,"依存"),eddel),edadd)));
    V *mem=get(a,act,"記憶更新");if(mem&&mem->type!=MD_NULL)next=replace(a,next,"記憶",mem);
    Vec tickets=group(a,prev,"検証票"),newtickets=group(a,act,"検証票追加");
    size_t old_count=tickets.n;
    for(size_t i=0;i<newtickets.n;i++){bool seen=false;for(size_t j=0;j<old_count;j++)if(equal(a,newtickets.items[i],tickets.items[j])){seen=true;break;}if(!seen)push(a,&tickets,newtickets.items[i]);}
    return replace(a,next,"検証票",sequence(a,MD_TUPLE,tickets));
}
void md_state_update_free(MdStateUpdate *r){if(r){Arena *a=r->owner;if(a){clear(a);free(a);}*r=(MdStateUpdate){0};}}
MdStatus md_state_update(V *before,V *action,MdStateUpdate *out){
    if(!out)return MD_INVALID;
    *out=(MdStateUpdate){0};
    if(!typed(before,"minidora.HDS実行主体.HDS実行状態")||!typed(action,"minidora.HDS実行主体.HDS作用結果"))return MD_INVALID;
    Arena *a=calloc(1,sizeof(*a));if(!a)return MD_NOMEM;
    V *prev=clone(a,before,0),*act=clone(a,action,0);
    V *directive=instruction(a,prev);
    V *prev_sig=state_signature(a,prev),*next=initial_update(a,prev,act);
    if(a->status!=MD_OK)goto fail;
    V *supplied=subject_value(a,next,"HDS指示関係");
    if(supplied&&supplied->type!=MD_NULL){
        if(!typed(supplied,"minidora.コア.指示関係.HDS指示関係")||
           (directive&&directive->type!=MD_NULL&&!equal(a,directive,supplied))){bad(a);goto fail;}
        next=replace(a,next,"指示関係",supplied);
    }
    if(a->status!=MD_OK)goto fail;
    Vec direct=recognition_diff(a,group(a,prev,"認識"),group(a,next,"認識")),origins=qualified(a,"認識",ids(a,direct,false));
    Vec changed_docs=changed(a,group(a,get(a,prev,"記憶"),"正本"),group(a,get(a,next,"記憶"),"正本"),false,false);
    origins=setunion(a,origins,qualified(a,"資料",changed_docs));
    origins=setunion(a,origins,change_nodes(a,prev,next,"成果","成果",true,false));
    Vec ps=group(a,prev,"成立状態"),ns=group(a,next,"成立状態");
    origins=setunion(a,origins,qualified(a,"状態",setunion(a,setdiff(a,ps,ns),setdiff(a,ns,ps))));
    static const char *pairs[][2]={{"主体状態","主体"},{"枝","枝"},{"草案","草案"},{"仮説","仮説"},{"形成関係","形成"}};
    for(size_t i=0;i<5;i++)origins=setunion(a,origins,change_nodes(a,prev,next,pairs[i][0],pairs[i][1],i==0,i==2));
    Vec old_edges=all_edges(a,prev),new_edges=all_edges(a,next),
        changed_edges=edge_union(a,edge_diff(a,old_edges,new_edges),edge_diff(a,new_edges,old_edges));
    Vec impacts=reachable(a,origins,edge_union(a,old_edges,new_edges),false);
    for(size_t i=0;i<changed_edges.n;i++)add(a,&impacts,get(a,changed_edges.items[i],"後続"));
    const char *const candidate_fields[][2]={{"認識更新","認識"},{"成果","成果"},{"仮説更新","仮説"},{"草案更新","草案"},{"枝更新","枝"},{"形成更新","形成"}};
    Vec candidates=qualified(a,"状態",group(a,act,"追加状態"));
    for(size_t i=0;i<6;i++)candidates=setunion(a,candidates,qualified(a,candidate_fields[i][1],ids(a,group(a,act,candidate_fields[i][0]),i==1)));
    Vec previous_pending=group(a,prev,"再評価待ち"),pending=setunion(a,previous_pending,(Vec){0}),invalidated={0},
        inspect=setunion(a,impacts,intersection(a,candidates,previous_pending)),proofs=group(a,act,"検証依存"),direct_rec=group(a,act,"認識更新");
    sort_strings(&inspect);
    V *newbase=next;
    for(size_t i=0;i<inspect.n&&a->status==MD_OK;i++){
        V *n=inspect.items[i];if(revalid(a,newbase,n,candidates,new_edges,proofs,origins,direct_rec)){removev(&pending,n);continue;}
        bool exists=false;next=invalidate(a,next,n,&exists);
        if(exists||contains(pending,n)){add(a,&pending,n);if(!contains(previous_pending,n))add(a,&invalidated,n);}
    }
    next=replace(a,next,"再評価待ち",strings(a,pending,MD_SET));
    Vec recdiff=recognition_diff(a,group(a,prev,"認識"),group(a,next,"認識")),recids=ids(a,recdiff,false),
        history=group(a,prev,"認識履歴"),old_rec=group(a,prev,"認識");
    for(size_t i=0;i<old_rec.n;i++)if(contains(recids,get(a,old_rec.items[i],"ID")))push(a,&history,old_rec.items[i]);
    next=replace(a,next,"認識履歴",sequence(a,MD_TUPLE,history));
    V *next_sig=state_signature(a,next),*revision=get(a,prev,"版");
    if(!streqv(prev_sig,next_sig))revision=increment(a,revision);
    next=replace(a,next,"版",revision);
    Vec after_states=group(a,next,"成立状態"),old_res=group(a,prev,"残差"),after_res=group(a,next,"残差");
    const char *const names[]={"前状態署名","後状態署名","追加状態","削除状態","解消残差","追加残差","変更成果","変更主体状態","認識差","影響対象","失効対象","変更依存","変更資料"};
    V *delta=record(a,"minidora.HDS実行主体.HDS状態差",13,names,(V*[]){
        prev_sig,next_sig,strings(a,setdiff(a,after_states,ps),MD_TUPLE),strings(a,setdiff(a,ps,after_states),MD_TUPLE),
        strings(a,setdiff(a,old_res,after_res),MD_TUPLE),strings(a,setdiff(a,after_res,old_res),MD_TUPLE),
        strings(a,changed(a,group(a,prev,"成果"),group(a,next,"成果"),true,false),MD_TUPLE),
        strings(a,changed(a,group(a,prev,"主体状態"),group(a,next,"主体状態"),true,false),MD_TUPLE),
        sequence(a,MD_TUPLE,recdiff),strings(a,setunion(a,impacts,origins),MD_TUPLE),strings(a,invalidated,MD_TUPLE),
        sequence(a,MD_TUPLE,changed_edges),strings(a,changed_docs,MD_TUPLE)});
    if(a->status!=MD_OK)goto fail;
    out->state=next;out->difference=delta;out->owner=a;return MD_OK;
fail:;MdStatus e=a->status==MD_OK?MD_INVALID:a->status;clear(a);free(a);return e;
}

/* 標準HDS作用選択器: 固定Python版の辞書式順位を保持する。 */
typedef struct {
    size_t direct, discrimination;
    double specificity, priority;
    int64_t experience;
    unsigned long long length, cost;
    V *id;
} SelectionRank;
static bool truth(Arena *a,V *v){
    if(!v||v->type!=MD_BOOL){bad(a);return false;}
    return v->as.boolean;
}
static double realread(Arena *a,V *v){
    double x=0;
    if(v&&v->type==MD_FLOAT)x=v->as.real;
    else if(v&&v->type==MD_INT){
        MdText t=copied(a,v->as.text);if(!t.data)return 0;
        char *end=NULL;x=strtod((const char*)t.data,&end);
        if(end!=(const char*)t.data+t.size)bad(a);
    }else bad(a);
    if(!isfinite(x))bad(a);
    return x;
}
static bool nonempty_string(V *v){return v&&v->type==MD_STRING&&v->as.text.size;}
static bool active_hyp(Arena *a,V *h){
    V *k=get(a,h,"区分");return !enum_eq(k,"棄却")&&!enum_eq(k,"失効");
}
static V *prediction(Arena *a,V *h,V *id){
    Vec rows=group(a,h,"予測");V *result=NULL;
    for(size_t i=0;i<rows.n;i++)if(streqv(get(a,rows.items[i],"観測ID"),id))result=get(a,rows.items[i],"値");
    return result;
}
static size_t discrimination(Arena *a,Vec hypotheses,Vec obs){
    size_t n=0;
    for(size_t o=0;o<obs.n;o++)for(size_t i=0;i<hypotheses.n;i++){
        V *x=hypotheses.items[i],*g=get(a,x,"排他群");
        if(!active_hyp(a,x)||!nonempty_string(g))continue;
        V *xp=prediction(a,x,obs.items[o]);if(!xp)continue;
        for(size_t j=i+1;j<hypotheses.n;j++){
            V *y=hypotheses.items[j];if(!active_hyp(a,y)||!streqv(g,get(a,y,"排他群")))continue;
            V *yp=prediction(a,y,obs.items[o]);
            if(yp&&!equal(a,xp,yp)){if(n==SIZE_MAX){bad(a);return 0;}n++;}
        }
    }
    return n;
}
static void experience_rank(Arena *a,V *op,Vec residual,Vec undone,Vec experiences,SelectionRank *r){
    if(!residual.n&&!undone.n)return;
    V *def=get(a,op,"作用定義ID");
    if(!nonempty_string(def))def=get(a,op,"作用ID");
    V *rv=strings(a,residual,MD_TUPLE),*uv=strings(a,undone,MD_TUPLE);
    Vec support={0},counter={0};unsigned long long shortest=ULLONG_MAX;
    for(size_t i=0;i<experiences.n;i++){
        V *x=experiences.items[i];
        if(!streqv(get(a,x,"作用定義ID"),def)||!equal(a,get(a,x,"対象残差"),rv)||!equal(a,get(a,x,"対象未達状態"),uv))continue;
        V *signature=get(a,x,"経験署名");
        if(!nonempty_string(signature))continue;
        if(truth(a,get(a,x,"支持"))){
            add(a,&support,signature);unsigned long long l=uintread(a,get(a,x,"経路長"));if(l<shortest)shortest=l;
        }else add(a,&counter,signature);
    }
    if(support.n>INT64_MAX||counter.n>INT64_MAX){bad(a);return;}
    if(support.n>=2&&support.n>counter.n){r->experience=(int64_t)support.n-(int64_t)counter.n;r->length=shortest;}
    if(counter.n>=2&&counter.n>support.n)r->experience=(int64_t)support.n-(int64_t)counter.n;
}
static bool rank_better(SelectionRank a,SelectionRank b){
    if(a.direct!=b.direct)return a.direct>b.direct;
    if(a.discrimination!=b.discrimination)return a.discrimination>b.discrimination;
    if(a.specificity!=b.specificity)return a.specificity>b.specificity;
    if(a.experience!=b.experience)return a.experience>b.experience;
    if(a.experience>0&&a.length!=b.length)return a.length<b.length;
    if(a.priority!=b.priority)return a.priority>b.priority;
    if(a.cost!=b.cost)return a.cost<b.cost;
    return tcmp(a.id->as.text,b.id->as.text)<0;
}
MdStatus md_state_select(V *state,V *opportunities,V *history,V *path_experiences,size_t *selected){
    if(!selected)return MD_INVALID;
    *selected=SIZE_MAX;
    if(!typed(state,"minidora.HDS実行主体.HDS実行状態"))return MD_INVALID;
    Arena a={0};
    Vec ops=vec(&a,opportunities),hist=vec(&a,history),exp=vec(&a,path_experiences),
        established=group(&a,state,"成立状態"),residual=group(&a,state,"残差"),
        undone=setdiff(&a,group(&a,state,"要求状態"),established),hyp=group(&a,state,"仮説"),
        requested=group(&a,state,"要求認識");
    SelectionRank best={0};size_t index=SIZE_MAX;
    for(size_t i=0;i<ops.n&&a.status==MD_OK;i++){
        V *op=ops.items[i];
        if(!typed(op,"minidora.HDS実行主体.HDS作用機会")){bad(&a);break;}
        if(!truth(&a,get(&a,op,"状態変更可能"))||setdiff(&a,group(&a,op,"入力状態"),established).n)continue;
        V *id=get(&a,op,"作用ID"),*input=get(&a,op,"作用入力署名");
        if(!nonempty_string(id)||!nonempty_string(input)){bad(&a);break;}
        bool used=false;
        for(size_t j=0;j<hist.n;j++)if(streqv(id,get(&a,hist.items[j],"作用ID"))&&streqv(input,get(&a,hist.items[j],"作用入力署名"))){used=true;break;}
        if(used)continue;
        V *expect=get(&a,op,"期待");
        Vec planres=setunion(&a,group(&a,op,"解消対象"),group(&a,expect,"解消残差")),
            planout=setunion(&a,group(&a,op,"出力状態"),group(&a,expect,"追加状態")),
            obs=group(&a,op,"識別対象"),r=intersection(&a,residual,planres),u=intersection(&a,undone,planout),
            q=intersection(&a,obs,requested);
        SelectionRank rank={0};
        rank.id=id;rank.direct=r.n+u.n+q.n;
        rank.discrimination=discrimination(&a,hyp,obs);
        size_t den=planres.n+planout.n;
        rank.specificity=rank.direct?(double)rank.direct/(double)(den?den:1):0.0;
        experience_rank(&a,op,r,u,exp,&rank);
        rank.priority=realread(&a,get(&a,op,"優先度"));
        rank.cost=uintread(&a,get(&a,op,"資源負荷"));
        if(a.status==MD_OK&&(index==SIZE_MAX||rank_better(rank,best))){best=rank;index=i;}
    }
    MdStatus status=a.status;clear(&a);
    if(status==MD_OK)*selected=index;
    return status;
}

/* P06: 目的観測と同一目的下の有限な進展台帳。 */
static Arena *new_arena(void){return calloc(1,sizeof(Arena));}
static MdStatus release_arena(Arena *a){
    MdStatus e=a->status;clear(a);free(a);return e;
}
void md_owned_value_free(MdOwnedValue *v){
    if(v){if(v->owner)release_arena(v->owner);*v=(MdOwnedValue){0};}
}
static MdStatus own_value(Arena *a,V *v,MdOwnedValue *out){
    if(a->status==MD_OK&&v){
        V *copy=clone(a,v,0);
        if(a->status==MD_OK&&copy){out->value=copy;out->owner=a;return MD_OK;}
    }
    if(a->status==MD_OK)bad(a);
    return release_arena(a);
}
static Vec instruction_targets(Arena *a,V *s){
    Vec out={0};V *d=instruction(a,s);if(!d||d->type==MD_NULL)return out;
    Vec cs=group(a,d,"条件"),rs=group(a,d,"帰還先");
    for(size_t i=0;i<cs.n;i++){
        V *c=cs.items[i],*stage=get(a,c,"段階");
        if(str_eq(stage,"達成")||str_eq(stage,"返却"))add(a,&out,node(a,"指示条件",get(a,c,"ID")));
    }
    for(size_t i=0;i<rs.n;i++)add(a,&out,get(a,rs.items[i],"ノード"));
    return out;
}
static Vec unsatisfied_recognition(Arena *a,V *s,Vec required){
    Vec out={0};
    for(size_t i=0;i<required.n;i++)if(!rec_valid(a,s,required.items[i],false))add(a,&out,required.items[i]);
    return out;
}
static V *purpose_observe(Arena *a,V *s,V *contract,Vec necessary){
    V *current=purpose_contract(a,s);
    if(contract&&contract->type!=MD_NULL&&!streqv(contract,current)){bad(a);return NULL;}
    necessary=setunion(a,necessary,instruction_targets(a,s));
    Vec fulfilled={0};
    for(size_t i=0;i<necessary.n;i++)if(purpose_valid(a,s,necessary.items[i]))add(a,&fulfilled,necessary.items[i]);
    const char *keys[]={"契約署名","未達状態","未達認識","残差","閉包済み","必要ノード","充足ノード"};
    return record(a,"minidora.統合駆動_v2.目的保持.HDS目的観測",7,keys,(V*[]){
        current,strings(a,setdiff(a,group(a,s,"要求状態"),group(a,s,"成立状態")),MD_SET),
        strings(a,unsatisfied_recognition(a,s,group(a,s,"要求認識")),MD_SET),get(a,s,"残差"),
        boolean(a,state_closed(a,s)),strings(a,necessary,MD_SET),strings(a,fulfilled,MD_SET)});
}
MdStatus md_purpose_observe(V *s,V *contract,V *necessary,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    V *v=purpose_observe(a,s,contract,vec(a,necessary));return own_value(a,v,out);
}
static Vec unsatisfied_nodes(Arena *a,V *s,Vec required_rec,Vec repair_state,Vec repair_rec,Vec necessary){
    Vec req=setunion(a,setunion(a,group(a,s,"要求認識"),required_rec),repair_rec);
    Vec states=setunion(a,group(a,s,"要求状態"),repair_state),
        out=qualified(a,"状態",setdiff(a,states,group(a,s,"成立状態")));
    out=setunion(a,out,qualified(a,"残差",group(a,s,"残差")));
    out=setunion(a,out,qualified(a,"認識",unsatisfied_recognition(a,s,req)));
    for(size_t i=0;i<necessary.n;i++)if(!purpose_valid(a,s,necessary.items[i]))add(a,&out,necessary.items[i]);
    return out;
}
MdStatus md_purpose_unsatisfied(V *s,V *required_rec,V *repair_state,V *repair_rec,V *necessary,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    Vec v=unsatisfied_nodes(a,s,vec(a,required_rec),vec(a,repair_state),vec(a,repair_rec),vec(a,necessary));
    return own_value(a,strings(a,v,MD_SET),out);
}
static Vec spec_output(Arena *a,V *spec){
    Vec v=qualified(a,"状態",group(a,spec,"追加状態"));
    v=setunion(a,v,qualified(a,"残差",group(a,spec,"解消残差")));
    v=setunion(a,v,qualified(a,"成果",group(a,spec,"生成成果")));
    return setunion(a,v,group(a,spec,"生成ノード"));
}
static Vec spec_input(Arena *a,V *spec){
    Vec v=qualified(a,"状態",group(a,spec,"入力状態"));
    v=setunion(a,v,qualified(a,"認識",group(a,spec,"読取認識")));
    v=setunion(a,v,qualified(a,"成果",group(a,spec,"読取成果")));
    return setunion(a,setunion(a,v,group(a,spec,"読取ノード")),group(a,spec,"観測入力"));
}
MdStatus md_purpose_action_related(V *s,V *op,V *spec,V *related,V *required_rec,V *repair_state,V *repair_rec,V *necessary,bool *result){
    if(!result)return MD_INVALID;
    *result=false;Arena a={0};
    Vec nodes=unsatisfied_nodes(&a,s,vec(&a,required_rec),vec(&a,repair_state),vec(&a,repair_rec),vec(&a,necessary));
    if(nodes.n){
        if(contains(vec(&a,related),get(&a,op,"作用ID")))*result=true;
        else{
            Vec outputs={0};
            if(spec&&spec->type!=MD_NULL)outputs=spec_output(&a,spec);
            else{
                outputs=qualified(&a,"状態",group(&a,op,"出力状態"));
                outputs=setunion(&a,outputs,qualified(&a,"残差",group(&a,op,"解消対象")));
                outputs=setunion(&a,outputs,group(&a,op,"生成ノード"));
            }
            outputs=setunion(&a,outputs,qualified(&a,"認識",group(&a,op,"識別対象")));
            outputs=setunion(&a,outputs,group(&a,op,"目的依存"));
            *result=intersection(&a,outputs,nodes).n!=0;
        }
    }
    MdStatus e=a.status;clear(&a);return e;
}
MdStatus md_purpose_effect_observed(V *delta,V *spec,bool *result){
    if(!result)return MD_INVALID;
    *result=false;Arena a={0};
    if(spec&&spec->type!=MD_NULL){
        *result=intersection(&a,group(&a,delta,"追加状態"),group(&a,spec,"追加状態")).n||
            intersection(&a,group(&a,delta,"解消残差"),group(&a,spec,"解消残差")).n||
            intersection(&a,group(&a,delta,"変更成果"),group(&a,spec,"生成成果")).n;
    }
    MdStatus e=a.status;clear(&a);return e;
}
static Vec progress_nodes(Arena *a,V *before,V *after){
    Vec nodes={0};
    if(!streqv(get(a,before,"契約署名"),get(a,after,"契約署名"))){bad(a);return nodes;}
    const char *fields[][2]={{"未達状態","状態"},{"未達認識","認識"},{"残差","残差"}};
    for(size_t i=0;i<3;i++)nodes=setunion(a,nodes,qualified(a,fields[i][1],
        setdiff(a,group(a,before,fields[i][0]),group(a,after,fields[i][0]))));
    nodes=setunion(a,nodes,intersection(a,setdiff(a,group(a,after,"充足ノード"),group(a,before,"充足ノード")),group(a,before,"必要ノード")));
    if(truth(a,get(a,after,"閉包済み"))&&!truth(a,get(a,before,"閉包済み")))add(a,&nodes,string(a,"目的:閉包"));
    return nodes;
}
static V *direct_measure(Arena *a,V *o){
    return TUP(a,uintv(a,truth(a,get(a,o,"閉包済み"))?0:1),
        uintv(a,group(a,o,"未達状態").n+group(a,o,"未達認識").n),uintv(a,group(a,o,"残差").n));
}
MdStatus md_purpose_unfulfilled_signature(V *o,char h[65]){
    Arena a={0};V *v=sig(&a,TUP(&a,get(&a,o,"未達状態"),get(&a,o,"未達認識"),get(&a,o,"残差"),
        strings(&a,setdiff(&a,group(&a,o,"必要ノード"),group(&a,o,"充足ノード")),MD_SET)));
    MdStatus e=copy_signature(&a,v,h);clear(&a);return e;
}
static bool scale_lt(Arena *a,V *l,V *r){
    for(size_t i=0;i<3;i++){unsigned long long x=uintread(a,at(a,l,i)),y=uintread(a,at(a,r,i));if(x!=y)return x<y;}
    return false;
}
/* 返回 (新規進展有無,最良直接尺度,新規進展ノード,更新台帳)。
 * 台帳は入力変更せず、循環の所有者が帰還として受け取る。 */
MdStatus md_purpose_progress(V *before,V *after,V *best,V *ledger,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    Vec progress=progress_nodes(a,before,after),existing=vec(a,ledger),fresh=setdiff(a,progress,existing);
    V *scale=direct_measure(a,after);V *chosen=scale_lt(a,scale,best)?scale:best;
    return own_value(a,TUP(a,boolean(a,fresh.n!=0),chosen,strings(a,fresh,MD_SET),
        strings(a,setunion(a,existing,fresh),MD_SET)),out);
}

/* P07: 指示観測・開始/適用/維持・作用対応・契約と帰還。 */
static V *join_strings(Arena *a,V *left,const char *separator,V *right){
    if(!left||!right||left->type!=MD_STRING||right->type!=MD_STRING){bad(a);return NULL;}
    size_t x=left->as.text.size,y=right->as.text.size,k=strlen(separator);
    if(x>SIZE_MAX-k||y>SIZE_MAX-x-k){a->status=MD_NOMEM;return NULL;}
    size_t n=x+k+y;unsigned char *p=alloc(a,n,1);if(!p&&n)return NULL;
    if(x)memcpy(p,left->as.text.data,x);
    if(k)memcpy(p+x,separator,k);
    if(y)memcpy(p+x+k,right->as.text.data,y);
    return stringt(a,(MdText){p,n});
}
static Vec instruction_missing(Arena *a,V *d){
    Vec conditions=group(a,d,"条件"),recipients=group(a,d,"帰還先"),needed=group(a,d,"要接続座標"),
        connected={0},ops=group(a,d,"作用対応"),missing={0};
    for(size_t i=0;i<conditions.n;i++){
        V *c=conditions.items[i];add(a,&connected,get(a,c,"座標ID"));
        connected=setunion(a,connected,group(a,c,"参照座標"));
    }
    for(size_t i=0;i<recipients.n;i++)add(a,&connected,get(a,recipients.items[i],"座標ID"));
    for(size_t i=0;i<ops.n;i++){
        connected=setunion(a,connected,group(a,ops.items[i],"対象座標"));add(a,&connected,get(a,ops.items[i],"作用座標"));
    }
    for(size_t i=0;i<needed.n;i++)if(!contains(connected,needed.items[i]))push(a,&missing,needed.items[i]);
    return missing;
}
static Vec instruction_conditions(Arena *a,V *s,const char *stage){
    Vec out={0};V *d=instruction(a,s);if(!d||d->type==MD_NULL)return out;
    Vec cs=group(a,d,"条件");
    for(size_t i=0;i<cs.n;i++){
        V *c=cs.items[i];if(!str_eq(get(a,c,"段階"),stage))continue;
        V *status=get(a,condition_observation(a,s,c),"判定");
        if(!str_eq(status,"成立"))push(a,&out,join_strings(a,get(a,c,"ID"),":",status));
    }
    return out;
}
static V *instruction_observe(Arena *a,V *s){
    V *d=instruction(a,s);if(!d||d->type==MD_NULL)return nullv(a);
    Vec cs=group(a,d,"条件"),rs=group(a,d,"帰還先"),nodes={0},rows={0},conditions={0};
    for(size_t i=0;i<cs.n;i++){add(a,&nodes,get(a,cs.items[i],"ノード"));push(a,&conditions,condition_observation(a,s,cs.items[i]));}
    for(size_t i=0;i<rs.n;i++)add(a,&nodes,get(a,rs.items[i],"ノード"));
    sort_strings(&nodes);
    for(size_t i=0;i<nodes.n;i++)push(a,&rows,TUP(a,nodes.items[i],purpose_signature(a,s,nodes.items[i])));
    const char *keys[]={"指示署名","状態署名","状態版","条件","現在状態"};
    return record(a,"minidora.統合駆動_v2.指示接続.HDS指示観測",5,keys,(V*[]){
        sig(a,d),state_signature(a,s),get(a,s,"版"),sequence(a,MD_TUPLE,conditions),sequence(a,MD_TUPLE,rows)});
}
MdStatus md_instruction_observe(V *s,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    return own_value(a,instruction_observe(a,s),out);
}
MdStatus md_instruction_targets(V *s,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    return own_value(a,strings(a,instruction_targets(a,s),MD_SET),out);
}
MdStatus md_instruction_start(V *s,V *verifier_contracts,bool start_conditions,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    Vec problems={0};V *d=instruction(a,s);
    if(d&&d->type!=MD_NULL){
        Vec cs=group(a,d,"条件");bool achievement=false;
        for(size_t i=0;i<cs.n;i++)if(str_eq(get(a,cs.items[i],"段階"),"達成"))achievement=true;
        if(!achievement)push(a,&problems,string(a,"目的の到達状態と評価規則が実行へ未接続"));
        else{
            Vec missing=instruction_missing(a,d);
            if(missing.n)for(size_t i=0;i<missing.n;i++)
                push(a,&problems,join_strings(a,string(a,"原入力の実行接続が不足"),":",missing.items[i]));
            else{
                Vec actual=vec(a,verifier_contracts),required=group(a,d,"検証契約");
                for(size_t i=0;i<required.n;i++){
                    bool found=false;for(size_t j=0;j<actual.n;j++)if(equal(a,required.items[i],actual.items[j])){found=true;break;}
                    if(!found)bad(a);
                }
                V *input=result_value(a,s,"HDSコア入力"),*signed_input=get(a,d,"原入力署名");
                if(input&&input->type!=MD_NULL&&signed_input&&signed_input->type==MD_STRING&&signed_input->as.text.size&&
                    !streqv(sig(a,input),signed_input))bad(a);
                if(start_conditions)problems=instruction_conditions(a,s,"開始");
            }
        }
    }
    return own_value(a,sequence(a,MD_TUPLE,problems),out);
}
MdStatus md_instruction_maintain(V *s,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    return own_value(a,sequence(a,MD_TUPLE,instruction_conditions(a,s,"維持")),out);
}
static V *by_action(Arena *a,Vec v,V *id){
    for(size_t i=0;i<v.n;i++)if(streqv(get(a,v.items[i],"作用ID"),id))return v.items[i];
    return NULL;
}
static V *instruction_correspondence(Arena *a,V *s,V *id,V *spec){
    V *d=instruction(a,s);if(!d||d->type==MD_NULL)return nullv(a);
    V *fixed=by_action(a,group(a,d,"作用対応"),id),*supplied=spec&&spec->type!=MD_NULL?get(a,spec,"指示対応"):NULL;
    if(supplied&&supplied->type==MD_NULL)supplied=NULL;
    if(fixed&&supplied&&!equal(a,fixed,supplied)){bad(a);return NULL;}
    V *m=fixed?fixed:supplied;if(!m)return nullv(a);
    if(!typed(m,"minidora.コア.指示関係.HDS作用対応")||!streqv(get(a,m,"作用ID"),id)){bad(a);return NULL;}
    Vec coords=group(a,d,"座標"),conds=group(a,d,"条件"),refs=group(a,m,"対象座標"),cids=group(a,m,"条件ID");
    push(a,&refs,get(a,m,"作用座標"));
    for(size_t i=0;i<refs.n;i++)if(!find(a,coords,refs.items[i],false))bad(a);
    for(size_t i=0;i<cids.n;i++){
        V *c=find(a,conds,cids.items[i],false);
        if(!c||!str_eq(get(a,c,"段階"),"適用"))bad(a);
    }
    return m;
}
MdStatus md_instruction_correspondence(V *s,V *id,V *spec,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    return own_value(a,instruction_correspondence(a,s,id,spec),out);
}
MdStatus md_instruction_action(V *s,V *id,V *spec,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    Vec problems={0};V *d=instruction(a,s);
    if(d&&d->type!=MD_NULL){
        V *m=instruction_correspondence(a,s,id,spec);
        if(m&&m->type==MD_NULL)push(a,&problems,string(a,"対象・作用への対応が未構成"));
        else if(a->status==MD_OK){
            Vec coords=group(a,d,"座標"),refs=group(a,m,"対象座標");push(a,&refs,get(a,m,"作用座標"));
            for(size_t i=0;i<refs.n;i++){
                V *coord=find(a,coords,refs.items[i],false),*value=get(a,coord,"内容"),*status=get(a,coord,"状態");
                if(!value||value->type==MD_NULL||enum_eq(status,"矛盾")||enum_eq(status,"留保")||enum_eq(status,"未観測"))
                    push(a,&problems,join_strings(a,string(a,"座標の適用が未確定"),":",refs.items[i]));
            }
            if(!problems.n){
                Vec cs=group(a,d,"条件"),keys=group(a,m,"条件ID");
                for(size_t i=0;i<keys.n;i++){
                    V *c=find(a,cs,keys.items[i],false),*status=get(a,condition_observation(a,s,c),"判定");
                    if(!str_eq(status,"成立"))push(a,&problems,join_strings(a,keys.items[i],":",status));
                }
            }
        }
    }
    return own_value(a,sequence(a,MD_TUPLE,problems),out);
}
static V *instruction_spec(Arena *a,V *s,V *spec){
    V *d=instruction(a,s);if(!d||d->type==MD_NULL)return spec;
    V *m=instruction_correspondence(a,s,get(a,spec,"作用ID"),spec);
    Vec inputs=group(a,spec,"読取ノード"),outputs=group(a,spec,"生成ノード"),cs=group(a,d,"条件"),
        declared=spec_output(a,spec);
    if(m&&m->type!=MD_NULL)inputs=setunion(a,inputs,qualified(a,"指示条件",group(a,m,"条件ID")));
    for(size_t i=0;i<cs.n;i++)if(contains(declared,get(a,cs.items[i],"ノード")))add(a,&outputs,node(a,"指示条件",get(a,cs.items[i],"ID")));
    V *v=replace(a,spec,"読取ノード",strings(a,inputs,MD_TUPLE));
    return replace(a,v,"生成ノード",strings(a,outputs,MD_TUPLE));
}
MdStatus md_instruction_connect_spec(V *s,V *spec,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    return own_value(a,instruction_spec(a,s,spec),out);
}
static Vec condition_sources(Arena *a,V *s,Vec nodes){
    Vec out={0};V *d=instruction(a,s);if(!d||d->type==MD_NULL)return out;
    Vec ids0={0},cs=group(a,d,"条件");
    for(size_t i=0;i<nodes.n;i++){V *id=NULL;if(prefix(a,nodes.items[i],"指示条件",&id))add(a,&ids0,id);}
    for(size_t i=0;i<cs.n;i++)if(contains(ids0,get(a,cs.items[i],"ID")))add(a,&out,get(a,cs.items[i],"ノード"));
    return out;
}
MdStatus md_instruction_condition_sources(V *s,V *nodes,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    return own_value(a,strings(a,condition_sources(a,s,vec(a,nodes)),MD_SET),out);
}
static V *instruction_feedback(Arena *a,V *s,bool accepted,V *maintenance){
    V *d=instruction(a,s);if(!d||d->type==MD_NULL)return nullv(a);
    Vec rows={0},rs=group(a,d,"帰還先");
    if(accepted){
        if(!instruction_closed(a,s)){bad(a);return NULL;}
        for(size_t i=0;i<rs.n;i++){
            V *r=rs.items[i],*n=get(a,r,"ノード");bool valid=false;
            V *v=instruction_value(a,s,n,&valid);
            if(!valid){bad(a);return NULL;}push(a,&rows,TUP(a,get(a,r,"利用先"),n,v));
        }
    }
    const char *keys[]={"指示","観測","内容","保守待ち"};
    return record(a,"minidora.統合駆動_v2.指示接続.HDS指示帰還",4,keys,(V*[]){
        d,instruction_observe(a,s),sequence(a,MD_TUPLE,rows),maintenance});
}
MdStatus md_instruction_feedback(V *s,bool accepted,V *maintenance,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    return own_value(a,instruction_feedback(a,s,accepted,maintenance),out);
}
MdStatus md_instruction_read_feedback(V *result,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    V *f=get(a,result,"指示帰還"),*s=get(a,result,"状態");
    if(!enum_eq(get(a,result,"終端"),"COMMIT")||!f||f->type==MD_NULL||!state_closed(a,s)){bad(a);return release_arena(a);}
    V *expected=instruction_feedback(a,s,true,get(a,f,"保守待ち"));
    if(!equal(a,expected,f)){bad(a);return release_arena(a);}
    return own_value(a,f,out);
}

/* P08: 取得した作用結果の射影と、通常循環の記録境界。 */
static V *project_action(Arena *a,V *before,V *result,Vec reads,Vec products){
    Vec proof=group(a,result,"検証依存"),edges=group(a,result,"依存追加");
    for(size_t i=0;i<reads.n;i++){
        V *key=reads.items[i],*current=node_signature(a,before,key),*old=find(a,proof,key,true);
        if(old&&!streqv(at(a,old,1),current)){bad(a);return NULL;}
        if(!old)push(a,&proof,TUP(a,key,current));
    }
    if(enum_eq(get(a,result,"状態"),"成立")){
        Vec parents=setdiff(a,reads,products);
        for(size_t i=0;i<parents.n;i++)for(size_t j=0;j<products.n;j++)
            if(!streqv(parents.items[i],products.items[j]))edgeadd(a,&edges,edge(a,parents.items[i],products.items[j]));
    }
    sort_group(a,&proof,true);sort_edges(a,&edges);
    V *out=replace(a,result,"依存追加",sequence(a,MD_TUPLE,edges));
    out=replace(a,out,"検証依存",sequence(a,MD_TUPLE,proof));
    Vec deletes=group(a,out,"依存削除");
    for(size_t i=0;i<edges.n;i++)if(edgehas(a,deletes,edges.items[i])){bad(a);return NULL;}
    return out;
}
static V *project(Arena *a,V *before,V *action,Vec reads,Vec products){
    V *result=project_action(a,before,action,reads,products);
    if(a->status!=MD_OK)return NULL;
    MdStateUpdate update={0};MdStatus e=md_state_update(before,result,&update);
    if(e!=MD_OK){a->status=e;return NULL;}
    V *state=clone(a,update.state,0),*delta=clone(a,update.difference,0);
    md_state_update_free(&update);
    return TUP(a,state,delta,result);
}
MdStatus md_action_project(V *before,V *action,V *read,V *produced,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    V *v=project(a,before,action,vec(a,read),vec(a,produced));
    return own_value(a,v,out);
}
static bool observation_gate(Arena *a,V *n,bool directive){
    V *id=NULL;
    return prefix(a,n,"残差",&id)||prefix(a,n,"認識座標",&id)||prefix(a,n,"観測要求",&id)||
        (directive&&prefix(a,n,"指示条件",&id));
}
static Vec action_reads(Arena *a,V *before,V *op){
    Vec reads=qualified(a,"認識",setunion(a,group(a,op,"読取認識"),group(a,op,"未確定読取")));
    reads=setunion(a,reads,qualified(a,"成果",group(a,op,"読取成果")));
    reads=setunion(a,reads,qualified(a,"状態",group(a,op,"入力状態")));
    Vec explicit=group(a,op,"読取ノード"),sources=condition_sources(a,before,explicit);
    for(size_t i=0;i<explicit.n;i++)if(!observation_gate(a,explicit.items[i],true))add(a,&reads,explicit.items[i]);
    for(size_t i=0;i<sources.n;i++)if(!observation_gate(a,sources.items[i],false))add(a,&reads,sources.items[i]);
    return reads;
}
static Vec action_products(Arena *a,V *r){
    Vec out=qualified(a,"状態",group(a,r,"追加状態"));
    const char *fields[][2]={{"認識更新","認識"},{"仮説更新","仮説"},{"成果","成果"},
        {"枝更新","枝"},{"草案更新","草案"},{"形成更新","形成"}};
    for(size_t i=0;i<6;i++)out=setunion(a,out,qualified(a,fields[i][1],ids(a,group(a,r,fields[i][0]),i==2)));
    return out;
}
/* 通常循環の記録に先立つ実際の帰還・維持・目的進展を一括受理。
 * 失敗は状態変更なし。呼出元の通常循環が失敗記録を所有する。 */
MdStatus md_action_feedback(V *before,V *op,V *action,V *contract,V *necessary,V *best,V *ledger,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    Vec nodes=vec(a,necessary),reads=action_reads(a,before,op),products=action_products(a,action);
    V *pre=purpose_observe(a,before,contract,nodes);
    V *tr=project(a,before,action,reads,products);
    if(a->status!=MD_OK)return release_arena(a);
    V *after=at(a,tr,0);
    if(instruction_conditions(a,after,"維持").n){bad(a);return release_arena(a);}
    V *post=purpose_observe(a,after,contract,nodes);
    Vec existing=vec(a,ledger),fresh=setdiff(a,progress_nodes(a,pre,post),existing);
    V *scale=direct_measure(a,post),*chosen=scale_lt(a,scale,best)?scale:best;
    V *progress=TUP(a,boolean(a,fresh.n!=0),chosen,strings(a,fresh,MD_SET),
        strings(a,setunion(a,existing,fresh),MD_SET));
    return own_value(a,TUP(a,at(a,tr,0),at(a,tr,1),at(a,tr,2),pre,post,progress,strings(a,reads,MD_SET),strings(a,products,MD_SET)),out);
}
/* P08: 条件付き未来効果の監査。予測を確定認識へ昇格させない。 */
static bool future_violation(Arena *a,V *constraint,Vec states){
    if(setdiff(a,group(a,constraint,"維持状態"),states).n)return true;
    Vec forbidden=group(a,constraint,"同時禁止");
    for(size_t i=0;i<forbidden.n;i++)if(!setdiff(a,vec(a,forbidden.items[i]),states).n)return true;
    return false;
}
MdStatus md_future_trace(V *established,V *residual,V *actions,V *specs,V *constraints,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    Vec states=vec(a,established),res=vec(a,residual),steps=vec(a,actions),definitions=vec(a,specs),rules=vec(a,constraints),rows={0};
    for(size_t i=0;i<steps.n&&a->status==MD_OK;i++){
        V *id=steps.items[i],*spec=by_action(a,definitions,id);
        if(!spec||setdiff(a,group(a,spec,"入力状態"),states).n){bad(a);break;}
        states=setunion(a,setdiff(a,states,group(a,spec,"削除状態")),group(a,spec,"追加状態"));
        res=setunion(a,setdiff(a,res,group(a,spec,"解消残差")),group(a,spec,"追加残差"));
        Vec violations={0};
        for(size_t j=0;j<rules.n;j++)if(future_violation(a,rules.items[j],states))push(a,&violations,get(a,rules.items[j],"ID"));
        const char *keys[]={"作用ID","成立状態","残差","契約版","制約違反","区分"};
        push(a,&rows,record(a,"minidora.統合駆動_v2.未来.HDS未来状態",6,keys,(V*[]){
            id,strings(a,states,MD_SET),strings(a,res,MD_SET),get(a,spec,"版"),sequence(a,MD_TUPLE,violations),string(a,"条件付き予測")}));
    }
    return own_value(a,sequence(a,MD_TUPLE,rows),out);
}

/* P09: 作用契約と機会の合成、入力条件および実行署名。 */
static V *default_spec(Arena *a,V *id,V *version){
    const char *keys[]={"作用ID","入力状態","追加状態","削除状態","解消残差","追加残差",
        "読取認識","必要権限","資源負荷","版","純粋","読取成果","生成成果","読取ノード","生成ノード","目的依存",
        "契約完全","探索","指示対応","観測入力","観測専用"};
    V *empty=sequence(a,MD_TUPLE,(Vec){0}),*set=sequence(a,MD_SET,(Vec){0}),*no=boolean(a,false),*nil=nullv(a);
    return record(a,"minidora.統合駆動_v2.計画.HDS作用仕様",21,keys,(V*[]){id,set,set,set,set,set,empty,empty,
        uintv(a,1),version,no,empty,empty,empty,empty,empty,no,nil,nil,empty,no});
}
static V *merge_field(Arena *a,V *spec,V *op,const char *target,const char *source,MdValueType type){
    Vec v=setunion(a,group(a,spec,target),group(a,op,source));
    return replace(a,spec,target,strings(a,v,type));
}
static V *opportunity_spec(Arena *a,V *original,V *op){
    V *spec=original&&typed(original,"minidora.統合駆動_v2.計画.HDS作用仕様")?original:default_spec(a,get(a,op,"作用ID"),get(a,op,"契約版"));
    const char *sets[][2]={{"入力状態","入力状態"},{"追加状態","出力状態"},{"解消残差","解消対象"}};
    for(size_t i=0;i<3;i++)spec=merge_field(a,spec,op,sets[i][0],sets[i][1],MD_SET);
    const char *tuples[]={"読取認識","読取成果","読取ノード","生成ノード","目的依存","必要権限"};
    for(size_t i=0;i<6;i++)spec=merge_field(a,spec,op,tuples[i],tuples[i],MD_TUPLE);
    Vec generated=group(a,spec,"生成ノード");
    generated=setunion(a,generated,qualified(a,"認識",group(a,op,"識別対象")));
    spec=replace(a,spec,"生成ノード",strings(a,generated,MD_TUPLE));
    unsigned long long cost=uintread(a,get(a,spec,"資源負荷")),opcost=uintread(a,get(a,op,"資源負荷"));
    spec=replace(a,spec,"資源負荷",uintv(a,cost>opcost?cost:opcost));
    if(intersection(a,group(a,spec,"追加状態"),group(a,spec,"削除状態")).n||
        intersection(a,group(a,spec,"解消残差"),group(a,spec,"追加残差")).n)bad(a);
    return spec;
}
MdStatus md_opportunity_spec(V *original,V *op,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    return own_value(a,opportunity_spec(a,original,op),out);
}
MdStatus md_spec_nodes(V *spec,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    return own_value(a,TUP(a,strings(a,spec_input(a,spec),MD_SET),strings(a,spec_output(a,spec),MD_SET)),out);
}
MdStatus md_expected_spec(V *spec,V *op,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    V *expect=get(a,op,"期待"),*v=spec;
    const char *reads[]={"入力状態","読取認識","読取成果","読取ノード","必要権限"};
    for(size_t i=0;i<5;i++)v=replace(a,v,reads[i],get(a,op,reads[i]));
    const char *effects[][2]={{"追加状態","削除状態"},{"削除状態","追加状態"},{"解消残差","追加残差"},{"追加残差","解消残差"}};
    for(size_t i=0;i<4;i++){
        const char *field=effects[i][0],*opposite=effects[i][1];
        Vec effect=setdiff(a,setunion(a,group(a,spec,field),group(a,expect,field)),group(a,spec,opposite));
        v=replace(a,v,field,strings(a,effect,MD_SET));
    }
    if(intersection(a,group(a,v,"追加状態"),group(a,v,"削除状態")).n||
        intersection(a,group(a,v,"解消残差"),group(a,v,"追加残差")).n)bad(a);
    return own_value(a,v,out);
}
static V *signature_rows(Arena *a,V *state,Vec keys,const char *kind){
    Vec rows={0};
    for(size_t i=0;i<keys.n;i++){
        V *n=kind?node(a,kind,keys.items[i]):keys.items[i];
        V *v=kind?node_signature(a,state,n):purpose_signature(a,state,n);
        push(a,&rows,TUP(a,keys.items[i],v));
    }
    return sequence(a,MD_TUPLE,rows);
}
static bool prepared_nodes(Arena *a,V *s,Vec nodes){
    for(size_t i=0;i<nodes.n;i++)if(!purpose_valid(a,s,nodes.items[i]))return false;
    return a->status==MD_OK;
}
/* 通常循環が元機会と仕様・失敗修復契約を重ねて生成する入力署名。
 * callbackによる意味入力署名は信頼された作用からの取得結果を渡す。
 * 戻りは (補完機会,準備済み)。経験による補正は別の元版境界。 */
MdStatus md_opportunity_prepare(V *s,V *op,V *spec,V *repair_states,V *repair_rec,V *semantic_sig,V *exploration_count,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    bool has_spec=spec&&spec->type!=MD_NULL;
    Vec repair=vec(a,repair_states),rr=vec(a,repair_rec),
        rights=setunion(a,group(a,op,"必要権限"),has_spec?group(a,spec,"必要権限"):(Vec){0}),
        rec=setunion(a,setunion(a,group(a,op,"読取認識"),rr),has_spec?group(a,spec,"読取認識"):(Vec){0}),
        inputs=setunion(a,setunion(a,group(a,op,"入力状態"),repair),has_spec?group(a,spec,"入力状態"):(Vec){0}),
        results=setunion(a,group(a,op,"読取成果"),has_spec?group(a,spec,"読取成果"):(Vec){0}),
        nodes=setunion(a,group(a,op,"読取ノード"),has_spec?group(a,spec,"読取ノード"):(Vec){0}),
        obs=has_spec?group(a,spec,"観測入力"):(Vec){0};
    sort_strings(&rights);sort_strings(&rec);sort_strings(&inputs);sort_strings(&results);sort_strings(&nodes);
    V *input=get(a,op,"作用入力署名"),*exploration=has_spec?get(a,spec,"探索"):NULL;
    if(exploration&&exploration->type!=MD_NULL){
        if(!exploration_count||exploration_count->type!=MD_INT){bad(a);return release_arena(a);}
        input=sig(a,TUP(a,input,get(a,exploration,"ID"),exploration_count));
    }
    Vec allrec={0};
    for(size_t i=0;i<rec.n;i++)push(a,&allrec,rec.items[i]);
    Vec uncertain=group(a,op,"未確定読取");
    for(size_t i=0;i<uncertain.n;i++)push(a,&allrec,uncertain.items[i]);
    V *input_signature=sig(a,TUP(a,input,get(a,op,"契約版"),
        signature_rows(a,s,allrec,"認識"),signature_rows(a,s,results,"成果"),
        signature_rows(a,s,nodes,NULL),signature_rows(a,s,obs,NULL),signature_rows(a,s,inputs,"状態")));
    bool ready=!setdiff(a,inputs,group(a,s,"成立状態")).n&&!unsatisfied_recognition(a,s,rec).n&&
        prepared_nodes(a,s,qualified(a,"成果",results))&&prepared_nodes(a,s,nodes)&&prepared_nodes(a,s,obs);
    V *meaning=get(a,op,"意味入力署名");
    if(ready){
        if(semantic_sig&&semantic_sig->type!=MD_NULL)meaning=semantic_sig;
        if(repair.n||rr.n){
            Vec rec_sigs={0},state_sigs={0};sort_strings(&repair);
            for(size_t i=0;i<rr.n;i++)push(a,&rec_sigs,node_signature(a,s,node(a,"認識",rr.items[i])));
            for(size_t i=0;i<repair.n;i++)push(a,&state_sigs,node_signature(a,s,node(a,"状態",repair.items[i])));
            meaning=sig(a,TUP(a,meaning,sequence(a,MD_TUPLE,rec_sigs),sequence(a,MD_TUPLE,state_sigs)));
        }
    }
    V *v=replace(a,op,"作用入力署名",input_signature);
    v=replace(a,v,"意味入力署名",meaning);
    v=replace(a,v,"必要権限",strings(a,rights,MD_TUPLE));
    v=replace(a,v,"読取認識",strings(a,rec,MD_TUPLE));
    v=replace(a,v,"読取成果",strings(a,results,MD_TUPLE));
    v=replace(a,v,"読取ノード",strings(a,nodes,MD_TUPLE));
    v=replace(a,v,"入力状態",strings(a,inputs,MD_SET));
    return own_value(a,TUP(a,v,boolean(a,ready)),out);
}
/* HDS関数作用.意味入力を署名 の既定契約分岐。明示callbackがある場合はその戻りを受領する。 */
MdStatus md_function_meaning_signature(V *s,V *spec,V *definition,V *version,V *explicit_meaning,V *explicit_input,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    Vec observations=group(a,spec,"観測入力"),read_rec=group(a,spec,"読取認識"),
        read_results=group(a,spec,"読取成果"),read_nodes=group(a,spec,"読取ノード"),inputs=group(a,spec,"入力状態");
    V *v=NULL;
    if(observations.n&&!prepared_nodes(a,s,observations)){
        v=sig(a,TUP(a,definition,version,string(a,"観測入力準備待ち"),signature_rows(a,s,observations,NULL)));
    }else if(explicit_meaning&&explicit_meaning->type!=MD_NULL)v=explicit_meaning;
    else if(explicit_input&&explicit_input->type!=MD_NULL)v=explicit_input;
    else if(read_rec.n||read_results.n||read_nodes.n||inputs.n||observations.n){
        Vec rows[3]={{0},{0},{0}};sort_strings(&inputs);
        Vec keys[3]={read_rec,read_results,inputs};const char *kinds[]={"認識","成果","状態"};
        for(size_t j=0;j<3;j++)for(size_t i=0;i<keys[j].n;i++)
            push(a,&rows[j],TUP(a,keys[j].items[i],sig(a,node_value(a,s,node(a,kinds[j],keys[j].items[i])))));
        Vec combined={0};
        for(size_t i=0;i<read_nodes.n;i++)push(a,&combined,read_nodes.items[i]);
        for(size_t i=0;i<observations.n;i++)push(a,&combined,observations.items[i]);
        v=sig(a,TUP(a,definition,version,sequence(a,MD_TUPLE,rows[0]),sequence(a,MD_TUPLE,rows[1]),
            sequence(a,MD_TUPLE,rows[2]),signature_rows(a,s,combined,NULL)));
    }else v=sig(a,TUP(a,definition,version,string(a,"明示意味入力なし")));
    return own_value(a,v,out);
}

/* P10: 適応記憶の正本。経験列(作用差)と経路経験列を混同しない。 */
static bool is_internal(V *id){
    const char *p="内的/";size_t n=strlen(p);
    return id&&id->type==MD_STRING&&id->as.text.size>=n&&!memcmp(id->as.text.data,p,n);
}
static V *action_context(Arena *a,V *op){
    V *id=get(a,op,"作用ID"),*def=get(a,op,"作用定義ID"),*meaning=get(a,op,"意味入力署名");
    if(!nonempty_string(def))def=id;
    if(!nonempty_string(meaning))meaning=get(a,op,"作用入力署名");
    if(!nonempty_string(meaning))meaning=sig(a,TUP(a,def,strings(a,setvec(a,get(a,op,"入力状態")),MD_TUPLE),
        get(a,op,"読取認識"),get(a,op,"読取成果")));
    const char *keys[]={"作用定義ID","意味入力署名","種別","契約版"};
    return record(a,"minidora.統合駆動_v2.適応記憶._作用文脈",4,keys,(V*[]){def,meaning,get(a,op,"種別"),get(a,op,"契約版")});
}
static void append_bounded(Arena *a,Vec *v,V *item,size_t capacity){
    if(v->n>=capacity){size_t remove=v->n-capacity+1;memmove(v->items,v->items+remove,(v->n-remove)*sizeof(*v->items));v->n-=remove;}
    push(a,v,item);
}
static bool valid_capacity(Arena *a,size_t capacity,Vec items){
    if(!capacity||capacity>4096||items.n>capacity){bad(a);return false;}
    return true;
}
static bool changed_state(Arena *a,V *difference){
    return !streqv(get(a,difference,"前状態署名"),get(a,difference,"後状態署名"));
}
MdStatus md_experience_record(V *experiences,size_t capacity,V *op,V *result,V *delta,V *before,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    Vec rows=vec(a,experiences);if(!valid_capacity(a,capacity,rows))return release_arena(a);
    if(!is_internal(get(a,op,"作用ID"))){
        bool success=enum_eq(get(a,result,"状態"),"成立"),change=changed_state(a,delta),already=false;
        if(before&&before->type!=MD_NULL)already=!setdiff(a,group(a,op,"出力状態"),group(a,before,"成立状態")).n&&
            !intersection(a,group(a,op,"解消対象"),group(a,before,"残差")).n;
        bool refuted=!success||(success&&!change&&!already);
        const char *keys[]={"文脈","成立","変化有無","追加状態","削除状態","解消残差","追加残差","反証"};
        V *row=record(a,"minidora.統合駆動_v2.適応記憶._経験",8,keys,(V*[]){
            action_context(a,op),boolean(a,success),boolean(a,change),
            strings(a,group(a,delta,"追加状態"),MD_SET),strings(a,group(a,delta,"削除状態"),MD_SET),
            strings(a,group(a,delta,"解消残差"),MD_SET),strings(a,group(a,delta,"追加残差"),MD_SET),boolean(a,refuted)});
        append_bounded(a,&rows,row,capacity);
    }
    return own_value(a,sequence(a,MD_TUPLE,rows),out);
}
static V *stable_effect(Arena *a,V *op,Vec experiences){
    V *context=action_context(a,op);Vec valid={0};
    for(size_t i=0;i<experiences.n;i++){
        V *x=experiences.items[i];if(!equal(a,context,get(a,x,"文脈")))continue;
        if(truth(a,get(a,x,"反証")))valid.n=0;
        else if(truth(a,get(a,x,"成立"))&&truth(a,get(a,x,"変化有無")))push(a,&valid,x);
    }
    const char *keys[]={"追加状態","削除状態","解消残差","追加残差","根拠経験数"};
    V *values[5]={0};
    for(size_t i=0;i<4;i++){
        Vec effects=valid.n?group(a,valid.items[0],keys[i]):(Vec){0};
        for(size_t j=1;j<valid.n;j++)effects=intersection(a,effects,group(a,valid.items[j],keys[i]));
        values[i]=strings(a,effects,MD_SET);
    }
    values[4]=uintv(a,valid.n);
    return record(a,"minidora.コア.効果.期待効果",5,keys,values);
}
MdStatus md_experience_correct(V *experiences,V *op,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    V *v=op;
    if(!is_internal(get(a,op,"作用ID"))){
        V *effect=stable_effect(a,op,vec(a,experiences));
        if(group(a,effect,"追加状態").n||group(a,effect,"削除状態").n||
            group(a,effect,"解消残差").n||group(a,effect,"追加残差").n)v=replace(a,op,"期待",effect);
    }
    return own_value(a,v,out);
}
MdStatus md_experience_record_run(V *experiences,size_t capacity,V *run,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    Vec rows=vec(a,experiences);if(!valid_capacity(a,capacity,rows))return release_arena(a);
    Vec history=group(a,run,"履歴"),existing={0};
    bool overall=enum_eq(get(a,run,"終端"),"COMMIT")&&state_closed(a,get(a,run,"状態"));
    V *signature=history.n?get(a,history.items[0],"前状態署名"):NULL;
    if(nonempty_string(signature)){
        size_t length=0;
        for(size_t i=0;i<rows.n;i++)push(a,&existing,rows.items[i]);
        for(size_t i=0;i<history.n;i++)if(!is_internal(get(a,history.items[i],"作用ID")))length++;
        for(size_t i=0;i<history.n;i++){
            V *h=history.items[i],*id=get(a,h,"作用ID"),*def=get(a,h,"作用定義ID");
            if(!nonempty_string(id)||is_internal(id))continue;
            if(!nonempty_string(def))def=id;
            Vec res=group(a,h,"対象残差"),undone=group(a,h,"対象未達状態");
            if(!res.n&&!undone.n)continue;
            bool success=enum_eq(get(a,h,"作用状態"),"成立"),
                progress=truth(a,get(a,h,"目的進展"))||group(a,h,"進展根拠").n||changed_state(a,get(a,h,"状態差"));
            bool support=overall&&success&&progress;
            if(!support&&overall&&success)continue;
            const char *keys[]={"作用定義ID","対象残差","対象未達状態","経験署名","支持","経路長"};
            V *row=record(a,"minidora.統合駆動_v2.適応記憶._経路経験",6,keys,(V*[]){
                def,strings(a,res,MD_TUPLE),strings(a,undone,MD_TUPLE),signature,boolean(a,support),uintv(a,length?length:1)});
            bool seen=false;
            for(size_t j=0;j<existing.n;j++)if(equal(a,row,existing.items[j])){seen=true;break;}
            if(!seen){append_bounded(a,&rows,row,capacity);push(a,&existing,row);}
        }
    }
    return own_value(a,sequence(a,MD_TUPLE,rows),out);
}
MdStatus md_experience_signature(V *local,V *paths,char out[65]){
    Arena a={0};V *v=sig(&a,TUP(&a,local,paths));MdStatus e=copy_signature(&a,v,out);clear(&a);return e;
}
MdStatus md_experience_path_evaluate(V *s,V *op,V *paths,int64_t *score,unsigned long long *length){
    if(!score||!length)return MD_INVALID;
    Arena a={0};SelectionRank rank={0};
    V *effect=get(&a,op,"期待");Vec res=intersection(&a,group(&a,s,"残差"),
        setunion(&a,group(&a,op,"解消対象"),group(&a,effect,"解消残差")));
    Vec undone=setdiff(&a,group(&a,s,"要求状態"),group(&a,s,"成立状態"));
    undone=intersection(&a,undone,setunion(&a,group(&a,op,"出力状態"),group(&a,effect,"追加状態")));
    experience_rank(&a,op,res,undone,vec(&a,paths),&rank);
    *score=rank.experience;*length=rank.length;MdStatus e=a.status;clear(&a);return e;
}

/* P11: 元版の取得/変換/検証器の read-only callback 境界をCへ置換。
 * 元のC状態は callbackへ渡さない。署名を再照合して返却値を受領する。 */
static bool native_id(const char *id){return id&&*id;}
static bool native_action_valid(const MdNativeAction *p){
    return p&&native_id(p->id)&&strncmp(p->id,"内的/",strlen("内的/"))&&p->opportunity&&p->execute;
}
void md_native_actions_free(MdNativeActions *out){
    if(out){free(out->actions);*out=(MdNativeActions){0};}
}
static MdStatus supply_append(MdNativeActions *out,const MdNativeAction *items,size_t n){
    if(n&&!items)return MD_INVALID;
    for(size_t i=0;i<n;i++){
        if(!native_action_valid(&items[i]))return MD_INVALID;
        for(size_t j=0;j<out->count;j++)if(!strcmp(items[i].id,out->actions[j].id))return MD_INVALID;
        if(out->count==SIZE_MAX/sizeof(*items))return MD_NOMEM;
        MdNativeAction *p=realloc(out->actions,(out->count+1)*sizeof(*p));if(!p)return MD_NOMEM;
        out->actions=p;out->actions[out->count++]=items[i];
    }
    return MD_OK;
}
MdStatus md_acquire_actions(V *s,const MdNativeAction *base,size_t base_count,const MdNativeSupplier *suppliers,size_t count,size_t capacity,MdNativeActions *out){
    if(!out||(count&&!suppliers))return MD_INVALID;
    *out=(MdNativeActions){0};MdStatus e=supply_append(out,base,base_count);if(e!=MD_OK)goto fail;
    size_t supplied=0;
    for(size_t i=0;i<count;i++){
        const MdNativeSupplier *p=&suppliers[i];
        if(!native_id(p->id)||!native_id(p->version)||!p->supply){e=MD_INVALID;goto fail;}
        for(size_t j=0;j<i;j++)if(!strcmp(p->id,suppliers[j].id)){e=MD_INVALID;goto fail;}
        Arena a={0};V *copy=clone(&a,s,0),*before=state_signature(&a,copy);
        const MdNativeAction *items=NULL;size_t n=0;
        if(a.status==MD_OK)e=p->supply(copy,p->context,&items,&n);else e=a.status;
        V *after=state_signature(&a,copy);
        if(e==MD_OK&&!streqv(before,after))e=MD_INVALID;
        if(e==MD_OK)e=a.status;
        if(e==MD_OK&&n>capacity-supplied){
            clear(&a);md_native_actions_free(out);out->capacity_exhausted=true;return MD_OK;
        }
        if(e==MD_OK){e=supply_append(out,items,n);supplied+=n;}
        clear(&a);if(e!=MD_OK)goto fail;
    }
    return MD_OK;
fail:md_native_actions_free(out);return e;
}
MdStatus md_acquire_opportunity(V *s,const MdNativeAction *action,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};
    if(!action||!native_id(action->id)||!action->opportunity)return MD_INVALID;
    Arena *a=new_arena();if(!a)return MD_NOMEM;
    V *copy=clone(a,s,0),*before=state_signature(a,copy),*result=NULL;
    if(a->status==MD_OK)a->status=action->opportunity(copy,NULL,action->context,&result);
    if(!streqv(before,state_signature(a,copy)))bad(a);
    if(!result)result=nullv(a);
    if(result&&result->type!=MD_NULL&&(!typed(result,"minidora.HDS実行主体.HDS作用機会")||
        !str_eq(get(a,result,"作用ID"),action->id)))bad(a);
    return own_value(a,result,out);
}
static V *failed_action(Arena *a,V *blocker){
    bool repair=truth(a,get(a,blocker,"修復可能"));
    V *empty=sequence(a,MD_TUPLE,(Vec){0}),*set=sequence(a,MD_SET,(Vec){0}),*nil=nullv(a);
    const char *keys[]={"状態","追加状態","削除状態","解消残差","追加残差","成果","主体状態差分","理由","停止要求",
        "認識更新","認識削除","依存追加","依存削除","仮説更新","観測要求追加","記憶更新","枝更新","草案更新",
        "形成更新","成果削除","検証依存","検証票追加","阻害","診断"};
    return record(a,"minidora.HDS実行主体.HDS作用結果",24,keys,(V*[]){
        enumv(a,"minidora.HDS実行主体.HDS作用状態",repair?"保留":"失敗"),set,set,set,set,empty,empty,
        TUP(a,get(a,blocker,"詳細")),boolean(a,!repair),empty,set,empty,empty,empty,empty,nil,empty,empty,empty,set,empty,empty,blocker,nil});
}
MdStatus md_execute_action(V *s,const MdNativeAction *action,V *selected,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};
    if(!action||!native_id(action->id)||!action->execute)return MD_INVALID;
    Arena *a=new_arena();if(!a)return MD_NOMEM;
    if(!str_eq(get(a,selected,"作用ID"),action->id)){bad(a);return release_arena(a);}
    V *copy=clone(a,s,0),*before=state_signature(a,copy),*result=NULL,*target=clone(a,selected,0);
    if(a->status==MD_OK)a->status=action->execute(copy,target,action->context,&result);
    if(!streqv(before,state_signature(a,copy)))bad(a);
    if(typed(result,"minidora.統合駆動_v2.政策.HDS阻害"))result=failed_action(a,result);
    if(!typed(result,"minidora.HDS実行主体.HDS作用結果"))bad(a);
    return own_value(a,result,out);
}
MdStatus md_verify_group(V *s,V *target,const MdNativeVerifier *ps,size_t n,MdOwnedValue *out){
    if(!out||(n&&!ps))return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    Vec rejected={0};
    for(size_t i=0;i<n&&a->status==MD_OK;i++){
        const MdNativeVerifier *p=&ps[i];
        if(!native_id(p->id)||!native_id(p->version)||!p->verify){bad(a);break;}
        V *sc=clone(a,s,0),*tc=clone(a,target,0),*before=sig(a,sc),*target_before=sig(a,tc),*result=NULL;
        if(a->status==MD_OK)a->status=p->verify(sc,tc,p->context,&result);
        if(!streqv(before,sig(a,sc))||!streqv(target_before,sig(a,tc)))bad(a);
        if(!truth(a,result))push(a,&rejected,string(a,p->id));
    }
    return own_value(a,sequence(a,MD_TUPLE,rejected),out);
}

/* P12: 通常循環のHDS作用記録生成（射影成功経路）。
 * 選択・予算・阻害再選択や例外時の終端は上位の通常循環が所有する。 */
MdStatus md_action_record(V *before,V *op,V *action,V *original_spec,V *contract,V *necessary,V *best,V *ledger,
    V *planned,V *future,V *exploration,size_t number,MdOwnedValue *out){
    if(!out||!number)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    MdOwnedValue feedback={0};
    MdStatus e=md_action_feedback(before,op,action,contract,necessary,best,ledger,&feedback);
    if(e!=MD_OK){a->status=e;return release_arena(a);}
    V *bundle=clone(a,feedback.value,0);md_owned_value_free(&feedback);
    V *after=at(a,bundle,0),*delta=at(a,bundle,1),*result=at(a,bundle,2),*progress=at(a,bundle,5);
    V *id=get(a,op,"作用ID"),*correspondence=instruction_correspondence(a,before,id,original_spec);
    Vec coords={0};
    if(correspondence&&correspondence->type!=MD_NULL){
        coords=group(a,correspondence,"対象座標");push(a,&coords,get(a,correspondence,"作用座標"));
    }
    V *definition=get(a,op,"作用定義ID");if(!nonempty_string(definition))definition=id;
    V *version=original_spec&&original_spec->type!=MD_NULL?get(a,original_spec,"版"):get(a,op,"契約版");
    V *ex_id=string(a,""),*ex_sig=string(a,"");
    if(exploration&&exploration->type!=MD_NULL){ex_id=get(a,exploration,"ID");ex_sig=sig(a,exploration);}
    const char *keys[]={"番号","作用ID","作用入力署名","作用状態","前状態署名","後状態署名","状態差","対象残差","対象未達状態",
        "理由","消費認識","消費資源","阻害","計画由来","未来状態","診断","目的進展","目的契約","目的依存","必要ノード","進展根拠",
        "探索契約ID","探索契約署名","指示前観測","指示後観測","対応座標","作用対応","対応契約版","作用定義ID"};
    V *row=record(a,"minidora.HDS実行主体.HDS作用記録",29,keys,(V*[]){
        uintv(a,number),id,get(a,op,"作用入力署名"),get(a,result,"状態"),state_signature(a,before),state_signature(a,after),delta,
        strings(a,intersection(a,group(a,before,"残差"),group(a,op,"解消対象")),MD_TUPLE),
        strings(a,intersection(a,setdiff(a,group(a,before,"要求状態"),group(a,before,"成立状態")),group(a,op,"出力状態")),MD_TUPLE),
        get(a,result,"理由"),strings(a,setunion(a,group(a,op,"読取認識"),group(a,op,"未確定読取")),MD_TUPLE),get(a,op,"資源負荷"),
        get(a,result,"阻害"),planned,future,get(a,result,"診断"),at(a,progress,0),contract,get(a,op,"目的依存"),
        strings(a,vec(a,necessary),MD_TUPLE),strings(a,vec(a,at(a,progress,2)),MD_TUPLE),ex_id,ex_sig,
        instruction_observe(a,before),instruction_observe(a,after),sequence(a,MD_TUPLE,coords),correspondence,version,definition});
    return own_value(a,TUP(a,after,delta,row,at(a,progress,1),at(a,progress,3),result),out);
}

/* P12: 型付き作用仕様をP01の経路・有界計画に接続する。 */
static MdActionSpec *project_specs(Arena *a,Vec specs,Vec explicit_deps){
    MdActionSpec *rows=alloc(a,specs.n,sizeof(*rows));if(!rows&&specs.n)return NULL;
    for(size_t i=0;i<specs.n&&a->status==MD_OK;i++){
        V *s=specs.items[i],*id=get(a,s,"作用ID"),*exp=get(a,s,"探索");
        Vec deps={0},targets={0},acquires={0};
        for(size_t j=0;j<explicit_deps.n;j++)if(streqv(at(a,explicit_deps.items[j],0),id))deps=vec(a,at(a,explicit_deps.items[j],1));
        bool exploration=exp&&exp->type!=MD_NULL;
        if(exploration){targets=group(a,exp,"利用先");acquires=group(a,exp,"取得ノード");}
        unsigned long long cost=uintread(a,get(a,s,"資源負荷"));
        if(cost>SIZE_MAX){bad(a);break;}
        rows[i]=(MdActionSpec){
            cstr(a,id),cstrings(a,spec_input(a,s)),cstrings(a,spec_output(a,s)),cstrings(a,group(a,s,"目的依存")),
            cstrings(a,deps),cstrings(a,targets),cstrings(a,acquires),
            cstrings(a,qualified(a,"状態",group(a,s,"削除状態"))),cstrings(a,qualified(a,"残差",group(a,s,"追加残差"))),
            truth(a,get(a,s,"契約完全")),exploration,(size_t)cost};
    }
    return rows;
}
static Vec set_from_c(Arena *a,MdSet set){
    Vec out={0};for(size_t i=0;i<set.count;i++)push(a,&out,string(a,set.items[i]));return out;
}
static int tuple_order(const void *x,const void *y){
    V *a=*(V*const*)x,*b=*(V*const*)y;
    for(size_t i=0;i<3;i++){
        int r=tcmp(a->as.sequence.items[i]->as.text,b->as.sequence.items[i]->as.text);if(r)return r;
    }
    return 0;
}
static V *typed_route(Arena *a,Vec roots,Vec specs,Vec explicit_deps){
    MdActionSpec *rows=project_specs(a,specs,explicit_deps);
    MdStrings goal=cstrings(a,roots);if(a->status!=MD_OK)return NULL;
    MdPurposeRoute route={0};MdStatus e=md_purpose_route(goal,rows,specs.n,&route);
    if(e!=MD_OK){a->status=e;return NULL;}
    Vec related={0},connections={0};
    for(size_t i=0;i<route.related.count;i++){
        V *v=by_action(a,specs,string(a,route.related.items[i]));push(a,&related,v);
    }
    const char *kinds[]={"生成","消費","前処理","探索先","取得予定"};
    for(size_t i=0;i<route.connection_count;i++){
        MdConnection x=route.connections[i];push(a,&connections,TUP(a,string(a,x.action),string(a,x.node),string(a,kinds[x.kind])));
    }
    if(connections.n>1&&a->status==MD_OK)qsort(connections.items,connections.n,sizeof(*connections.items),tuple_order);
    const char *keys[]={"根","必要ノード","仕様群","接続","未構成作用","無関係作用"};
    V *out=record(a,"minidora.統合駆動_v2.計画.HDS目的経路",6,keys,(V*[]){
        strings(a,roots,MD_SET),strings(a,set_from_c(a,route.necessary),MD_SET),sequence(a,MD_TUPLE,related),
        sequence(a,MD_TUPLE,connections),strings(a,set_from_c(a,route.unconstructed),MD_TUPLE),strings(a,set_from_c(a,route.unrelated),MD_TUPLE)});
    md_purpose_route_free(&route);return out;
}
MdStatus md_route_specs(V *roots,V *specs,V *explicit_deps,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    return own_value(a,typed_route(a,vec(a,roots),vec(a,specs),vec(a,explicit_deps)),out);
}
typedef struct {Arena *arena;Vec constraints;} FutureContext;
static bool future_constraint_adapter(MdStrings qualified_states,void *context){
    FutureContext *ctx=context;Arena local={0};Vec states={0};
    for(size_t i=0;i<qualified_states.count;i++){
        V *id=NULL;if(prefix(&local,string(&local,qualified_states.items[i]),"状態",&id))push(&local,&states,id);
        else bad(&local);
    }
    bool violation=false;
    for(size_t i=0;i<ctx->constraints.n;i++)if(future_violation(&local,ctx->constraints.items[i],states)){violation=true;break;}
    if(local.status!=MD_OK){ctx->arena->status=local.status;violation=true;}
    clear(&local);return violation;
}
MdStatus md_plan_specs(V *states,V *residual,V *required,V *available,V *required_nodes,V *specs,V *constraints,
        size_t max_depth,size_t max_states,size_t max_cost,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    Vec group0=vec(a,specs);MdActionSpec *rows=project_specs(a,group0,(Vec){0});
    MdStrings s=cstrings(a,qualified(a,"状態",vec(a,states))),r=cstrings(a,qualified(a,"残差",vec(a,residual))),
        req=cstrings(a,qualified(a,"状態",vec(a,required))),av=cstrings(a,vec(a,available)),rn=cstrings(a,vec(a,required_nodes));
    FutureContext ctx={a,vec(a,constraints)};
    if(a->status!=MD_OK)return release_arena(a);
    MdPlan plan={0};MdStatus e=md_plan(s,r,req,av,rn,rows,group0.n,max_depth,max_states,max_cost,
        ctx.constraints.n?future_constraint_adapter:NULL,&ctx,&plan);
    if(e!=MD_OK){a->status=e;md_plan_free(&plan);return release_arena(a);}
    const char *keys[]={"作用列","探索状態数","打切り","予定資源"};
    V *result=record(a,"minidora.統合駆動_v2.計画.HDS構成計画",4,keys,(V*[]){
        sequence(a,MD_TUPLE,set_from_c(a,plan.actions)),uintv(a,plan.explored),boolean(a,plan.truncated),uintv(a,plan.cost)});
    md_plan_free(&plan);return own_value(a,result,out);
}

/* P13: 通常循環の移植済み領域を単一のC主体として実行する。
 * 未移植機能を入力された場合、COMMIT/SUSPENDの偽装ではなくMD_UNSUPPORTED。
 * 内部観測・意味形成・草案検証・再開・最終検証は次の接続対象。 */
#include "観測施工.inc"

typedef struct {
 size_t executed,changes,downstream,invalidated,plans,learned,extensions,resources,explored,excluded,
    positive,negative,supplies,opportunities,preexcluded,unrelated,repeat_excluded,future_audits,
    observations,generated,meaning,compression,repair,verification_failures,diagnoses;
} CycleCounters;
static V *cycle_stats(Arena *a,CycleCounters c){
    const char *keys[]={"作用実行数","状態差発生数","後続消費数","依存失効数","観測実行数","動的計画数","学習計画補正数",
        "修復選択数","大域再照合数","予算拡張数","検証失敗数","消費資源","探索状態数","制約除外数","生成件数",
        "形成再利用数","外部入力数","自動形成数","形成再検証数","再現作用数","意味構成数","仮説生成数","枝生成数","圧縮数",
        "未来監査数","失敗診断数","目的進展数","目的無進展数","供給検討数","供給時間ns","探索実行数","探索予算拡張数",
        "探索上限除外数","機会検討数","機会時間ns","構成前除外数","目的関連除外数","無進展再試行除外数",
        "計画時間ns","作用時間ns","射影時間ns"};
    size_t values[]={c.executed,c.changes,c.downstream,c.invalidated,c.observations,c.plans,c.learned,c.repair,0,c.extensions,c.verification_failures,c.resources,c.explored,
        c.excluded,c.generated,0,0,0,0,0,c.meaning,0,0,c.compression,c.future_audits,c.diagnoses,c.positive,c.negative,c.supplies,0,0,0,0,c.opportunities,0,
        c.preexcluded,c.unrelated,c.repeat_excluded,0,0,0};
    V *vs[sizeof(keys)/sizeof(*keys)];
    for(size_t i=0;i<sizeof(keys)/sizeof(*keys);i++)vs[i]=uintv(a,values[i]);
    return record(a,"minidora.統合駆動_v2.政策.HDS計装",sizeof(keys)/sizeof(*keys),keys,vs);
}
static bool cycle_supported(Arena *a,V *s){
    const char *fields[]={"仮説","枝","形成関係"};
    for(size_t i=0;i<3;i++)if(group(a,s,fields[i]).n)return false;
    V *d=instruction(a,s);return d&&d->type==MD_NULL;
}
static bool plain_nodes(Arena *a,Vec nodes){
    const char *prefixes[]={"状態:","残差:","成果:","認識:","認識座標:","観測要求:","資料:","草案:","主体:"};
    for(size_t i=0;i<nodes.n;i++){
        const char *n=cstr(a,nodes.items[i]);
        if(a->status!=MD_OK)return false;
        bool supported=false;
        for(size_t j=0;j<sizeof(prefixes)/sizeof(*prefixes);j++)if(!strncmp(n,prefixes[j],strlen(prefixes[j])))supported=true;
        if(!supported)return false;
    }
    return true;
}
static bool op_supported(Arena *a,V *op){
    return plain_nodes(a,setunion(a,setunion(a,group(a,op,"読取ノード"),group(a,op,"生成ノード")),group(a,op,"目的依存")))&&str_eq(get(a,op,"種別"),"通常");
}
static bool spec_supported(Arena *a,V *spec){
    V *exp=get(a,spec,"探索"),*cor=get(a,spec,"指示対応");
    if(!plain_nodes(a,setunion(a,setunion(a,spec_input(a,spec),spec_output(a,spec)),group(a,spec,"目的依存"))))return false;
    return exp&&exp->type==MD_NULL&&cor&&cor->type==MD_NULL&&!truth(a,get(a,spec,"観測専用"))&&truth(a,get(a,spec,"純粋"));
}
static V *owned_take(Arena *a,MdOwnedValue *v,MdStatus status){
    if(status!=MD_OK){a->status=status;md_owned_value_free(v);return NULL;}
    V *copy=clone(a,v->value,0);md_owned_value_free(v);return copy;
}
static size_t sizefield(Arena *a,V *v,const char *key){
    unsigned long long n=uintread(a,get(a,v,key));if(n>SIZE_MAX){bad(a);return 0;}return (size_t)n;
}
static bool used_input(Arena *a,Vec history,V *op){
    for(size_t i=0;i<history.n;i++)if(streqv(get(a,history.items[i],"作用ID"),get(a,op,"作用ID"))&&
        streqv(get(a,history.items[i],"作用入力署名"),get(a,op,"作用入力署名")))return true;
    return false;
}
static V *node_input_signature(Arena *a,V *s,Vec needed){
    sort_strings(&needed);return sig(a,signature_rows(a,s,needed,NULL));
}
static V *cycle_result(Arena *a,V *state,Vec history,Vec blockers,V *route,CycleCounters counts,
    const char *terminal,const char *reason,const char *message,V *extra_reasons,V *waiting){
    Vec reasons={0};push(a,&reasons,string(a,message));
    if(extra_reasons){Vec extra=vec(a,extra_reasons);for(size_t i=0;i<extra.n;i++)add(a,&reasons,extra.items[i]);}
    const char *keys[]={"終端","状態","履歴","理由","停止種別","計装","観測待ち","阻害履歴","入力履歴",
        "目的経路","指示帰還","指示除外","指示開始署名"};
    V *empty=sequence(a,MD_TUPLE,(Vec){0});
    return record(a,"minidora.HDS実行主体.HDS実行結果",13,keys,(V*[]){
        enumv(a,"minidora.HDS実行主体.HDS終端",terminal),state,sequence(a,MD_TUPLE,history),sequence(a,MD_TUPLE,reasons),
        enumv(a,"minidora.統合駆動_v2.政策.停止理由",reason),cycle_stats(a,counts),waiting?waiting:empty,sequence(a,MD_TUPLE,blockers),empty,
        route?route:nullv(a),nullv(a),empty,string(a,"")});
}
static const MdNativeAction *action_by_id(Arena *a,const MdNativeActions *actions,V *id){
    const char *name=cstr(a,id);if(a->status!=MD_OK)return NULL;
    for(size_t i=0;i<actions->count;i++)if(!strcmp(actions->actions[i].id,name))return &actions->actions[i];
    bad(a);return NULL;
}
static Vec cycle_roots(Arena *a,V *s){
    return setunion(a,setunion(a,qualified(a,"状態",group(a,s,"要求状態")),qualified(a,"残差",group(a,s,"残差"))),qualified(a,"認識",group(a,s,"要求認識")));
}
static V *replace_spec_group(Arena *a,Vec *group0,V *spec){
    V *id=get(a,spec,"作用ID");
    for(size_t i=0;i<group0->n;i++)if(streqv(get(a,group0->items[i],"作用ID"),id)){group0->items[i]=spec;return spec;}
    push(a,group0,spec);return spec;
}
static MdPermission cycle_permission(Arena *a,V *policy,V *op){
    return md_permission(cstr(a,get(a,op,"作用ID")),cstrings(a,group(a,policy,"禁止作用")),
        cstrings(a,group(a,op,"必要権限")),cstrings(a,group(a,policy,"許可権限")));
}
static bool constraint_violated(Arena *a,Vec constraints,Vec established){
    for(size_t i=0;i<constraints.n;i++)if(future_violation(a,constraints.items[i],established))return true;
    return false;
}
/* Internal actions are constructed inside the same cycle, not supplied by
 * external callbacks. A blank probe is a real absence proof in the restricted
 * no-hypothesis/no-branch domain. */
typedef enum { IN_SHORTAGE,IN_OBSERVE,IN_DRAFT,IN_EMPTY } InternalKind;
typedef struct {InternalKind kind;V *id,*target;const MdNativeObserver *observer;} InternalAction;
static Vec rec_ids_from_nodes(Arena *a,Vec nodes){
    Vec out={0};for(size_t i=0;i<nodes.n;i++){
        const char *n=cstr(a,nodes.items[i]);if(a->status!=MD_OK)return out;
        const char *prefix="認識:";if(!strncmp(n,prefix,strlen(prefix)))add(a,&out,string(a,n+strlen(prefix)));
    }return out;
}
static Vec required_recognitions(Arena *a,V *s,Vec necessary,Vec repair){
    Vec needed=setunion(a,setunion(a,group(a,s,"要求認識"),rec_ids_from_nodes(a,necessary)),repair);
    Vec rec=group(a,s,"認識");
    for(size_t i=0;i<needed.n;i++){
        V *r=find(a,rec,needed.items[i],false);if(!r)continue;
        Vec deps=group(a,r,"依存");for(size_t j=0;j<deps.n;j++)add(a,&needed,deps.items[j]);
    }return needed;
}
static Vec failure_needs(Arena *a,Vec failed,const char *key){
    Vec out={0};for(size_t i=0;i<failed.n;i++){
        V *b=at(a,failed.items[i],1);if(truth(a,get(a,b,"修復可能")))out=setunion(a,out,group(a,b,key));
    }return out;
}
static void failure_update(Arena *a,Vec *failed,V *id,V *result){
    V *blocker=get(a,result,"阻害");size_t pos=failed->n;
    for(size_t i=0;i<failed->n;i++)if(streqv(at(a,failed->items[i],0),id)){pos=i;break;}
    if(blocker&&blocker->type!=MD_NULL){
        V *entry=TUP(a,id,blocker);if(pos<failed->n)failed->items[pos]=entry;else push(a,failed,entry);
    }else if(pos<failed->n&&enum_eq(get(a,result,"状態"),"成立")){
        memmove(failed->items+pos,failed->items+pos+1,(failed->n-pos-1)*sizeof(*failed->items));failed->n--;
    }
}
static bool conflict_needed(Arena *a,V *s,Vec needed){
    Vec rec=group(a,s,"認識");for(size_t i=0;i<rec.n;i++)if(contains(needed,get(a,rec.items[i],"ID"))&&enum_eq(get(a,rec.items[i],"区分"),"競合"))return true;
    return false;
}
static bool draft_stale(Arena *a,V *s){
    Vec drafts=group(a,s,"草案");
    for(size_t i=0;i<drafts.n;i++){
        V *d=drafts.items[i];if(!str_eq(get(a,d,"区分"),"未検証")&&!str_eq(get(a,d,"区分"),"失効"))continue;
        Vec deps=group(a,d,"依存署名");for(size_t j=0;j<deps.n;j++)if(!streqv(node_signature(a,s,at(a,deps.items[j],0)),at(a,deps.items[j],1)))return true;
    }return false;
}
static bool cycle_record(Arena *a,V **state,V **local,V *chosen,V *result,V *spec,V *contract,Vec necessary,V **best,Vec *ledger,
    V *planned,V *future,size_t capacity,Vec *history,Vec *blockers,Vec *failed,Vec *nonprogress_ids,Vec *nonprogress_signatures,CycleCounters *stats){
    MdOwnedValue temp={0};V *id=get(a,chosen,"作用ID");
    MdStatus e=md_action_record(*state,chosen,result,spec,contract,strings(a,necessary,MD_SET),*best,strings(a,*ledger,MD_SET),
        planned,future,nullv(a),history->n+1,&temp);
    V *recorded=owned_take(a,&temp,e);if(a->status!=MD_OK)return false;
    V *after=at(a,recorded,0),*delta=at(a,recorded,1),*row=at(a,recorded,2);
    *best=at(a,recorded,3);*ledger=vec(a,at(a,recorded,4));
    if(!cycle_supported(a,after)){a->status=MD_UNSUPPORTED;return false;}
    e=md_experience_record(*local,capacity,chosen,at(a,recorded,5),delta,*state,&temp);
    *local=owned_take(a,&temp,e);if(a->status!=MD_OK)return false;
    if(history->n)stats->downstream+=intersection(a,group(a,get(a,history->items[history->n-1],"状態差"),"影響対象"),action_reads(a,*state,chosen)).n;
    push(a,history,row);*state=after;stats->executed++;stats->resources+=sizefield(a,chosen,"資源負荷");stats->changes+=changed_state(a,delta);
    stats->invalidated+=group(a,delta,"失効対象").n;
    if(vec(a,future).n)stats->future_audits++;
    V *kind0=get(a,chosen,"種別");
    if(str_eq(kind0,"観測"))stats->observations++;
    if(str_eq(kind0,"意味構成"))stats->meaning++;
    if(str_eq(kind0,"記憶圧縮"))stats->compression++;
    V *blocker=get(a,result,"阻害"),*diag=get(a,result,"診断");
    if(diag&&diag->type!=MD_NULL)stats->diagnoses++;
    if(blocker&&blocker->type!=MD_NULL){push(a,blockers,blocker);if(enum_eq(get(a,blocker,"種別"),"検証不成立"))stats->verification_failures++;}
    failure_update(a,failed,id,result);
    bool progressed=truth(a,get(a,row,"目的進展"));if(progressed)stats->positive++;else stats->negative++;
    size_t pos=nonprogress_ids->n;
    for(size_t j=0;j<nonprogress_ids->n;j++)if(streqv(nonprogress_ids->items[j],id)){pos=j;break;}
    if(pos<nonprogress_ids->n){
        if(progressed){
            memmove(nonprogress_ids->items+pos,nonprogress_ids->items+pos+1,(nonprogress_ids->n-pos-1)*sizeof(*nonprogress_ids->items));
            memmove(nonprogress_signatures->items+pos,nonprogress_signatures->items+pos+1,(nonprogress_signatures->n-pos-1)*sizeof(*nonprogress_signatures->items));
            nonprogress_ids->n--;nonprogress_signatures->n--;
        }else nonprogress_signatures->items[pos]=node_input_signature(a,*state,necessary);
    }else if(!progressed){push(a,nonprogress_ids,id);push(a,nonprogress_signatures,node_input_signature(a,*state,necessary));}
    return a->status==MD_OK;
}
MdStatus md_run_cycle_ex(V *initial,const MdNativeAction *base,size_t base_count,const MdNativeSupplier *suppliers,size_t supplier_count,
    V *policy,V *future_constraints,V *local_experiences,V *path_experiences,size_t experience_capacity,size_t max_actions,
    MdStopCall stop,void *stop_context,const MdCycleExtensions *extensions,MdOwnedValue *out){
    if(!out||!max_actions||max_actions>4096)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    V *state=clone(a,initial,0),*local=clone(a,local_experiences,0),*paths=clone(a,path_experiences,0),*empty=sequence(a,MD_TUPLE,(Vec){0}),
        *nil=nullv(a),*contract=purpose_contract(a,state),*route=NULL,*final=NULL,*extra=NULL;
    if(!valid_capacity(a,experience_capacity,vec(a,local))||!valid_capacity(a,experience_capacity,vec(a,paths)))return release_arena(a);
    if(truth(a,get(a,policy,"自動形成"))||!cycle_supported(a,state)){a->status=MD_UNSUPPORTED;return release_arena(a);}
    size_t soft=sizefield(a,policy,"初期作用予算"),increment0=sizefield(a,policy,"予算増分"),resources=sizefield(a,policy,"最大資源"),
        cap=sizefield(a,policy,"最大内部生成"),max_op=sizefield(a,policy,"最大機会検討"),
        depth=sizefield(a,policy,"探索深さ"),max_search=sizefield(a,policy,"最大探索状態");
    if(!soft||!increment0||!resources||!cap||!max_op||!depth||!max_search){bad(a);return release_arena(a);}
    size_t obs_cap=sizefield(a,policy,"最大観測要求"),reuse=sizefield(a,policy,"参照再利用回数"),
        global_interval=sizefield(a,policy,"大域間隔"),compress_threshold=sizefield(a,policy,"圧縮開始文字数"),compress_max=sizefield(a,policy,"圧縮最大文字数");
    MdCycleExtensions ext=extensions?*extensions:(MdCycleExtensions){0};
    if(!obs_cap||!reuse||!global_interval||!compress_threshold||compress_max<32||compress_max>1000000||
       (ext.observer_count&&!ext.observers)||!verifiers_valid(a,ext.draft_verifiers,ext.draft_verifier_count)||
       !verifiers_valid(a,ext.final_verifiers,ext.final_verifier_count)){bad(a);return release_arena(a);}
    for(size_t i=0;i<ext.draft_verifier_count;i++)for(size_t j=0;j<i;j++)
        if(!strcmp(ext.draft_verifiers[i].id,ext.draft_verifiers[j].id))bad(a);
    for(size_t i=0;i<ext.final_verifier_count;i++)for(size_t j=0;j<i;j++)
        if(!strcmp(ext.final_verifiers[i].id,ext.final_verifiers[j].id))bad(a);
    for(size_t i=0;i<ext.observer_count;i++){
        observation_meta(a,&ext.observers[i]);if(a->status!=MD_OK)break;
        for(size_t j=0;j<i;j++)if(!strcmp(ext.observers[i].id,ext.observers[j].id))bad(a);
    }
    if(a->status!=MD_OK)return release_arena(a);
    if(soft>max_actions)soft=max_actions;
    Vec history={0},blockers={0},ledger={0},seen_plans={0},constraints=vec(a,future_constraints);
    Vec nonprogress_ids={0},nonprogress_signatures={0},failed={0},generated={0},validated={0},necessary={0};
    V *waiting=empty;
    CycleCounters stats={0};
    V *best=direct_measure(a,purpose_observe(a,state,contract,(Vec){0}));
    const char *terminal="SUSPEND",*reason="作用不足",*message="HDS_NO_PRODUCTIVE_ACTION";
    MdNativeActions registry={0};
    while(a->status==MD_OK){
        md_native_actions_free(&registry);
        if(stop&&stop(stop_context)){reason="明示停止";message="HDS_USER_CANCELLED";break;}
        if(constraint_violated(a,constraints,group(a,state,"成立状態"))){
            /* 原版の契約違反阻害を保持する。 */
            const char *keys[]={"種別","対象","詳細","修復可能","必要状態","必要認識"};
            push(a,&blockers,record(a,"minidora.統合駆動_v2.政策.HDS阻害",6,keys,(V*[]){
                enumv(a,"minidora.統合駆動_v2.政策.停止理由","契約違反"),string(a,"状態制約"),
                string(a,"現在状態が明示不変条件に違反"),boolean(a,false),empty,empty}));
            terminal="FAIL";reason="契約違反";message="HDS_STATE_INVARIANT_VIOLATION";break;
        }
        if(state_closed(a,state)){
            if(ext.final_verifier_count&&!contains(validated,state_signature(a,state))){
                if(history.n>=max_actions||stats.resources>=resources){reason="予算枯渇";message="HDS_FINAL_VALIDATION_BUDGET_EXHAUSTED";break;}
                V *op=final_validation_op(a,state,ext.final_verifiers,ext.final_verifier_count);
                if(used_input(a,history,op)){reason="検証不成立";message="HDS_FINAL_VALIDATION_REPEATED";break;}
                V *result=final_validation_execute(a,state,ext.final_verifiers,ext.final_verifier_count);
                if(a->status!=MD_OK||!result)break;
                bool failure=get(a,result,"阻害")->type!=MD_NULL;
                if(!cycle_record(a,&state,&local,op,result,nil,contract,necessary,&best,&ledger,empty,empty,experience_capacity,
                    &history,&blockers,&failed,&nonprogress_ids,&nonprogress_signatures,&stats))break;
                if(failure)continue;
                add(a,&validated,state_signature(a,state));
            }
            V *op=compression_action(a,state,compress_threshold,compress_max,false);
            if(a->status!=MD_OK||!op)break;
            if(op->type!=MD_NULL&&!used_input(a,history,op)&&history.n<max_actions&&sizefield(a,op,"資源負荷")<=resources-stats.resources){
                V *result=compression_action(a,state,compress_threshold,compress_max,true);
                if(a->status!=MD_OK||!cycle_record(a,&state,&local,op,result,nil,contract,necessary,&best,&ledger,empty,empty,experience_capacity,
                    &history,&blockers,&failed,&nonprogress_ids,&nonprogress_signatures,&stats))break;
            }
            terminal="COMMIT";reason="目的達成";message="HDS_GOAL_CLOSED";break;
        }
        if(history.n>=max_actions||stats.resources>=resources){reason="予算枯渇";message="HDS_ACTION_BUDGET_EXHAUSTED";break;}
        bool soft_hold=false;
        if(history.n>=soft){
            bool progress=false;size_t begin=history.n>increment0?history.n-increment0:0;
            for(size_t i=begin;i<history.n;i++)if(truth(a,get(a,history.items[i],"目的進展")))progress=true;
            if(progress){soft=increment0>=max_actions-soft?max_actions:soft+increment0;stats.extensions++;}
            else soft_hold=true;
        }
        stats.supplies+=supplier_count;
        MdStatus e=md_acquire_actions(state,base,base_count,suppliers,supplier_count,cap,&registry);
        if(e!=MD_OK){a->status=e;break;}
        if(registry.capacity_exhausted){reason="予算枯渇";message="HDS_SUPPLY_CAPACITY_EXHAUSTED";break;}
        Vec repair_states=failure_needs(a,failed,"必要状態"),repair_rec=failure_needs(a,failed,"必要認識");
        Vec declared={0},roots=setunion(a,cycle_roots(a,state),qualified(a,"状態",repair_states));
        for(size_t i=0;i<registry.count;i++){
            V *spec=registry.actions[i].spec;
            if(!typed(spec,"minidora.統合駆動_v2.計画.HDS作用仕様")||!spec_supported(a,spec)){a->status=MD_UNSUPPORTED;break;}
            if(!str_eq(get(a,spec,"作用ID"),registry.actions[i].id)){bad(a);break;}
            if(!strncmp(registry.actions[i].id,"内的/",strlen("内的/"))){a->status=MD_UNSUPPORTED;break;}
            push(a,&declared,spec);
        }
        if(a->status!=MD_OK)break;
        route=typed_route(a,roots,declared,(Vec){0});necessary=group(a,route,"必要ノード");
        Vec needed_rec=required_recognitions(a,state,necessary,repair_rec);
        necessary=setunion(a,setunion(a,necessary,qualified(a,"認識",needed_rec)),qualified(a,"認識座標",needed_rec));
        Vec observation_rec=group(a,state,"認識");
        for(size_t i=0;i<observation_rec.n;i++){
            V *x=observation_rec.items[i];
            if(enum_eq(get(a,x,"区分"),"確定")&&!rec_valid(a,state,get(a,x,"ID"),false))
                observation_rec.items[i]=replace(a,x,"区分",enumv(a,"minidora.統合駆動_v2.認識.認識区分","失効"));
        }
        bool exhausted=false;V *requests=observation_requests(a,observation_rec,needed_rec,(Vec){0},group(a,state,"観測要求"),obs_cap,&exhausted);
        if(a->status!=MD_OK)break;
        if(exhausted){
            push(a,&blockers,blocker_value(a,"予算枯渇",string(a,"観測構成"),string(a,"観測要求数が政策上限を超えた。切捨ては行わない"),false));
            reason="予算枯渇";message="HDS_OBSERVATION_CAPACITY_EXHAUSTED";break;
        }
        waiting=requests;Vec reqs=vec(a,requests),drafts=group(a,state,"草案");
        if(reqs.n&&ext.observer_count>(SIZE_MAX-drafts.n-5)/reqs.n){bad(a);break;}
        InternalAction *internals=alloc(a,reqs.n*ext.observer_count+drafts.n+5,sizeof(*internals));size_t internal_count=0;
        if(a->status!=MD_OK)break;
        for(size_t i=0;i<reqs.n;i++)for(size_t j=0;j<ext.observer_count;j++)if(contains(group(a,reqs.items[i],"手段"),string(a,ext.observers[j].method))){
            internals[internal_count++]=(InternalAction){IN_OBSERVE,observation_id(a,reqs.items[i],&ext.observers[j]),reqs.items[i],&ext.observers[j]};
        }
        internals[internal_count++]=(InternalAction){IN_SHORTAGE,string(a,"内的/不足意味構成"),NULL,NULL};
        if(needed_rec.n){
            /* No hypotheses/branches are admitted by cycle_supported; their
             * original default branch generation and merge probes are empty. */
            internals[internal_count++]=(InternalAction){IN_EMPTY,string(a,"内的/自動分岐"),NULL,NULL};
            internals[internal_count++]=(InternalAction){IN_EMPTY,string(a,"内的/作業枝合流"),NULL,NULL};
        }
        for(size_t i=0;i<drafts.n;i++)if(str_eq(get(a,drafts.items[i],"区分"),"未検証")||str_eq(get(a,drafts.items[i],"区分"),"失効")){
            V *id=get(a,drafts.items[i],"ID");internals[internal_count++]=(InternalAction){IN_DRAFT,join_strings(a,string(a,"内的/草案検証"),"/",id),id,NULL};
        }
        bool changed_deps=history.n&&(group(a,get(a,history.items[history.n-1],"状態差"),"認識差").n||group(a,get(a,history.items[history.n-1],"状態差"),"変更依存").n);
        if(needed_rec.n&&(history.n%global_interval==0||changed_deps||conflict_needed(a,state,needed_rec)))
            internals[internal_count++]=(InternalAction){IN_EMPTY,string(a,"内的/仮説再照合"),NULL,NULL};
        for(size_t i=0;i<internal_count;i++)for(size_t j=0;j<i;j++)
            if(streqv(internals[i].id,internals[j].id))bad(a);
        if(a->status!=MD_OK)break;
        Vec merged={0},allops={0},eligible={0};
        for(size_t i=0;i<declared.n;i++)push(a,&merged,declared.items[i]);
        bool resource_excluded=false,dependency_excluded=false,static_rebuilt=false,op_budget=false;
        const char *exclusion_reason=NULL;size_t exclusions=0;
        /* Python stable sort: incomplete contracts first, then complete.
         * A complete action with a proven unrelated contract is not constructed. */
        for(size_t pass=0;pass<2&&a->status==MD_OK;pass++){
            for(size_t i=0;i<registry.count+internal_count&&a->status==MD_OK;i++){
                bool is_internal=i>=registry.count;
                InternalAction *internal=is_internal?&internals[i-registry.count]:NULL;
                V *spec=is_internal?nil:registry.actions[i].spec;bool complete=!is_internal&&truth(a,get(a,spec,"契約完全"));
                if((size_t)complete!=pass)continue;
                if(complete){
                    if(!static_rebuilt){route=typed_route(a,roots,merged,(Vec){0});static_rebuilt=true;}
                    if(contains(group(a,route,"無関係作用"),get(a,spec,"作用ID"))){stats.preexcluded++;continue;}
                }
                if(stats.opportunities>=max_op){op_budget=true;break;}
                stats.opportunities++;MdOwnedValue temp={0};
                V *raw=NULL;
                if(!is_internal){e=md_acquire_opportunity(state,&registry.actions[i],&temp);raw=owned_take(a,&temp,e);}
                else if(internal->kind==IN_OBSERVE)raw=observation_op(a,state,internal->target,internal->observer);
                else if(internal->kind==IN_SHORTAGE)raw=shortage_opportunity(a,state);
                else if(internal->kind==IN_DRAFT)raw=draft_opportunity(a,state,internal->target,ext.draft_verifiers,ext.draft_verifier_count);
                else raw=nullv(a);
                if(a->status!=MD_OK||!raw)break;
                if(raw->type==MD_NULL)continue;
                if(!is_internal&&!op_supported(a,raw)){a->status=MD_UNSUPPORTED;break;}
                Vec fix_states={0},fix_rec={0};V *action_id=get(a,raw,"作用ID");
                for(size_t j=0;j<failed.n;j++)if(streqv(at(a,failed.items[j],0),action_id)){
                    V *f=at(a,failed.items[j],1);if(truth(a,get(a,f,"修復可能"))){fix_states=group(a,f,"必要状態");fix_rec=group(a,f,"必要認識");}break;
                }
                e=md_opportunity_prepare(state,raw,spec,sequence(a,MD_TUPLE,fix_states),sequence(a,MD_TUPLE,fix_rec),nil,nil,&temp);
                V *prepared=owned_take(a,&temp,e);if(a->status!=MD_OK)break;
                V *op=at(a,prepared,0);bool ready=truth(a,at(a,prepared,1));
                if(ready){e=md_experience_correct(local,op,&temp);op=owned_take(a,&temp,e);}
                push(a,&allops,op);replace_spec_group(a,&merged,opportunity_spec(a,spec,op));
                if(is_internal){
                    V *key=sig(a,TUP(a,get(a,op,"作用ID"),get(a,op,"作用入力署名")));
                    if(!contains(generated,key)){add(a,&generated,key);stats.generated++;}
                }
                MdPermission permission=cycle_permission(a,policy,op);
                if(permission!=MD_ALLOWED){exclusions++;if(!exclusion_reason)exclusion_reason=permission==MD_POLICY_RESTRICTION?"方針制約":"権限制約";continue;}
                if(!truth(a,get(a,op,"状態変更可能"))||used_input(a,history,op))continue;
                if(!ready){dependency_excluded=true;continue;}
                if(sizefield(a,op,"資源負荷")>resources-stats.resources){resource_excluded=true;continue;}
                if(constraints.n&&spec->type!=MD_NULL){
                    e=md_expected_spec(spec,op,&temp);V *expected=owned_take(a,&temp,e);
                    if(constraint_violated(a,constraints,setunion(a,setdiff(a,group(a,state,"成立状態"),group(a,expected,"削除状態")),group(a,expected,"追加状態")))){
                        exclusions++;if(!exclusion_reason)exclusion_reason="検証不成立";continue;
                    }
                }
                push(a,&eligible,op);
            }
            if(op_budget)break;
        }
        if(a->status!=MD_OK)break;
        if(op_budget){reason="予算枯渇";message="HDS_OPPORTUNITY_BUDGET_EXHAUSTED";break;}
        stats.excluded+=exclusions;
        route=typed_route(a,roots,merged,(Vec){0});necessary=setunion(a,necessary,group(a,route,"必要ノード"));
        needed_rec=setunion(a,needed_rec,rec_ids_from_nodes(a,necessary));
        necessary=setunion(a,necessary,qualified(a,"認識座標",needed_rec));
        Vec related_specs=group(a,route,"仕様群"),related_ids={0};
        for(size_t i=0;i<related_specs.n;i++)add(a,&related_ids,get(a,related_specs.items[i],"作用ID"));
        Vec possible={0};V *progress_signature=node_input_signature(a,state,necessary);
        for(size_t i=0;i<eligible.n;i++){
            V *op=eligible.items[i],*id=get(a,op,"作用ID"),*spec=by_action(a,merged,id);bool related=false;
            e=md_purpose_action_related(state,op,spec,strings(a,related_ids,MD_SET),strings(a,needed_rec,MD_SET),strings(a,repair_states,MD_SET),empty,strings(a,necessary,MD_SET),&related);
            if(e!=MD_OK){a->status=e;break;}
            if(!related){stats.unrelated++;continue;}
            bool duplicate=false;for(size_t j=0;j<nonprogress_ids.n;j++)if(streqv(nonprogress_ids.items[j],id)&&streqv(nonprogress_signatures.items[j],progress_signature))duplicate=true;
            if(duplicate){
                V *previous=history.n?history.items[history.n-1]:NULL;size_t previous_count=0;
                for(size_t j=0;j<history.n;j++)if(streqv(get(a,history.items[j],"作用ID"),id)&&!truth(a,get(a,history.items[j],"目的進展")))previous_count++;
                bool staged=previous&&streqv(get(a,previous,"作用ID"),id)&&!truth(a,get(a,previous,"目的進展"))&&!soft_hold&&
                    intersection(a,group(a,get(a,previous,"状態差"),"追加状態"),group(a,op,"出力状態")).n&&
                    intersection(a,group(a,op,"出力状態"),group(a,state,"要求状態")).n&&previous_count==1;
                if(!staged){stats.repeat_excluded++;continue;}
            }
            if(!soft_hold)push(a,&possible,op);
        }
        if(a->status!=MD_OK)break;
        if(generated.n>cap){reason="予算枯渇";message="HDS_INTERNAL_CONSTRUCTION_BUDGET_EXHAUSTED";break;}
        V *plan=NULL;Vec plan_specs={0};
        if(related_specs.n&&stats.explored<max_search){
            for(size_t i=0;i<related_specs.n;i++){
                V *spec=related_specs.items[i],*op=by_action(a,allops,get(a,spec,"作用ID"));
                if(!op||used_input(a,history,op)||cycle_permission(a,policy,spec)!=MD_ALLOWED||cycle_permission(a,policy,op)!=MD_ALLOWED)continue;
                MdOwnedValue temp={0};e=md_expected_spec(spec,op,&temp);push(a,&plan_specs,owned_take(a,&temp,e));
            }
            Vec available={0};
            for(size_t i=0;i<plan_specs.n;i++){
                Vec inputs=spec_input(a,plan_specs.items[i]);for(size_t j=0;j<inputs.n;j++)if(purpose_valid(a,state,inputs.items[j]))add(a,&available,inputs.items[j]);
            }
            MdOwnedValue temp={0};
            e=md_plan_specs(get(a,state,"成立状態"),get(a,state,"残差"),strings(a,setunion(a,group(a,state,"要求状態"),repair_states),MD_SET),strings(a,available,MD_SET),
                strings(a,qualified(a,"認識",group(a,state,"要求認識")),MD_SET),sequence(a,MD_TUPLE,plan_specs),future_constraints,depth,max_search-stats.explored,resources-stats.resources,&temp);
            plan=owned_take(a,&temp,e);if(a->status!=MD_OK)break;
            stats.explored+=sizefield(a,plan,"探索状態数");
            if(group(a,plan,"作用列").n){
                V *key=sig(a,TUP(a,state_signature(a,state),get(a,plan,"作用列")));
                if(!contains(seen_plans,key)){add(a,&seen_plans,key);stats.plans++;}
            }
        }
        size_t selected=SIZE_MAX;
        e=md_state_select(state,sequence(a,MD_TUPLE,possible),sequence(a,MD_TUPLE,history),paths,&selected);
        if(e!=MD_OK){a->status=e;break;}
        V *chosen=selected!=SIZE_MAX?possible.items[selected]:NULL;
        Vec plan_actions=plan?group(a,plan,"作用列"):(Vec){0};
        if(plan_actions.n){
            V *first=by_action(a,possible,plan_actions.items[0]);
            if(first){
                int64_t first_score=0,other_score=0;unsigned long long len=0;
                if(chosen){e=md_experience_path_evaluate(state,chosen,paths,&other_score,&len);if(e!=MD_OK){a->status=e;break;}}
                e=md_experience_path_evaluate(state,first,paths,&first_score,&len);if(e!=MD_OK){a->status=e;break;}
                if(chosen&&other_score>first_score)stats.learned++;else chosen=first;
            }
        }
        if(!chosen){
            if(soft_hold){reason="無進展";message="HDS_NO_GOAL_PROGRESS_FOR_EFFORT_INCREASE";}
            else if(resource_excluded)reason="予算枯渇";
            else if(exclusion_reason)reason=exclusion_reason;
            else if(conflict_needed(a,state,needed_rec))reason="証拠競合";
            else if(vec(a,waiting).n)reason="観測不足";
            else if(draft_stale(a,state))reason="依存未閉包";
            else if(dependency_excluded||group(a,state,"再評価待ち").n||needed_rec.n)reason="依存未閉包";
            else if(failed.n){V *r=get(a,at(a,failed.items[failed.n-1],1),"種別");reason=cstr(a,r->as.named.value);}
            else if(plan&&truth(a,get(a,plan,"打切り")))reason="予算枯渇";
            break;
        }
        V *id=get(a,chosen,"作用ID"),*planned=plan_actions.n&&streqv(id,plan_actions.items[0])?get(a,plan,"作用列"):empty;
        V *future=empty;MdOwnedValue temp={0};
        if(vec(a,planned).n){
            e=md_future_trace(get(a,state,"成立状態"),get(a,state,"残差"),planned,sequence(a,MD_TUPLE,plan_specs),future_constraints,&temp);
            future=owned_take(a,&temp,e);
        }
        InternalAction *internal=NULL;
        for(size_t i=0;i<internal_count;i++)if(streqv(id,internals[i].id)){internal=&internals[i];break;}
        V *result=NULL,*original_spec=nil;
        bool repaired=false;for(size_t i=0;i<failed.n;i++)if(streqv(at(a,failed.items[i],0),id))repaired=true;
        if(failed.n&&(!repaired||group(a,chosen,"入力状態").n||group(a,chosen,"読取認識").n))stats.repair++;
        if(internal){
            if(internal->kind==IN_OBSERVE)result=observation_execute(a,state,internal->target,internal->observer,reuse);
            else if(internal->kind==IN_SHORTAGE)result=shortage_execute(a,state);
            else if(internal->kind==IN_DRAFT)result=draft_execute(a,state,internal->target,ext.draft_verifiers,ext.draft_verifier_count);
            else{bad(a);break;}
        }else{
            const MdNativeAction *native=action_by_id(a,&registry,id);
            if(a->status!=MD_OK)break;
            original_spec=native->spec;e=md_execute_action(state,native,chosen,&temp);result=owned_take(a,&temp,e);
        }
        if(a->status!=MD_OK||!result)break;
        if(!cycle_record(a,&state,&local,chosen,result,original_spec,contract,necessary,&best,&ledger,planned,future,experience_capacity,
            &history,&blockers,&failed,&nonprogress_ids,&nonprogress_signatures,&stats))break;
        if(truth(a,get(a,result,"停止要求"))){
            terminal=enum_eq(get(a,result,"状態"),"失敗")?"FAIL":"SUSPEND";reason="明示停止";V *blocker=get(a,result,"阻害");if(blocker&&blocker->type!=MD_NULL){V *r=get(a,blocker,"種別");reason=cstr(a,r->as.named.value);}message="HDS_ACTION_REQUESTED_STOP";extra=get(a,result,"理由");break;
        }
    }
    md_native_actions_free(&registry);
    if(a->status!=MD_OK)return release_arena(a);
    final=cycle_result(a,state,history,blockers,route,stats,terminal,reason,message,extra,waiting);
    MdOwnedValue learned={0};MdStatus e=md_experience_record_run(paths,experience_capacity,final,&learned);
    paths=owned_take(a,&learned,e);
    return own_value(a,TUP(a,final,local,paths),out);
}

MdStatus md_run_cycle(V *initial,const MdNativeAction *base,size_t base_count,const MdNativeSupplier *suppliers,size_t supplier_count,
    V *policy,V *future_constraints,V *local_experiences,V *path_experiences,size_t experience_capacity,size_t max_actions,
    MdStopCall stop,void *stop_context,MdOwnedValue *out){
    return md_run_cycle_ex(initial,base,base_count,suppliers,supplier_count,policy,future_constraints,local_experiences,path_experiences,
        experience_capacity,max_actions,stop,stop_context,NULL,out);
}

/* HDS関数作用.機会 の固定契約分岐。テンプレートは登録時の宣言。
 * predicate/入力署名/意味署名は準備済み時だけ評価されたcallbackの戻り値。 */
MdStatus md_function_opportunity(V *state,V *spec,V *declared,bool predicate,V *explicit_input,V *explicit_meaning,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    Vec inputs=spec_input(a,spec),rr=group(a,spec,"読取認識"),rf=group(a,spec,"読取成果"),rn=group(a,spec,"読取ノード"),
        in_states=group(a,spec,"入力状態");sort_strings(&in_states);
    bool ready=prepared_nodes(a,state,inputs);
    if(ready&&!predicate)return own_value(a,nullv(a),out);
    V *id=get(a,declared,"作用ID"),*version=get(a,declared,"契約版"),*definition=get(a,declared,"作用定義ID"),*input=NULL,*meaning=NULL;
    if(!ready){
        sort_strings(&inputs);input=sig(a,TUP(a,id,version,string(a,"入力準備待ち"),signature_rows(a,state,inputs,NULL)));
        meaning=input;
    }else{
        if(explicit_input&&explicit_input->type!=MD_NULL)input=explicit_input;
        else if(rr.n||rf.n)input=sig(a,TUP(a,version,signature_rows(a,state,rr,"認識"),
            signature_rows(a,state,rf,"成果"),signature_rows(a,state,in_states,"状態")));
        else input=state_signature(a,state);
        MdOwnedValue temp={0};MdStatus e=md_function_meaning_signature(state,spec,definition,version,explicit_meaning,explicit_input,&temp);
        meaning=owned_take(a,&temp,e);
    }
    V *v=replace(a,declared,"作用入力署名",input);v=replace(a,v,"意味入力署名",meaning);
    v=replace(a,v,"入力状態",get(a,spec,"入力状態"));v=replace(a,v,"読取認識",get(a,spec,"読取認識"));
    v=replace(a,v,"読取成果",get(a,spec,"読取成果"));v=replace(a,v,"読取ノード",strings(a,rn,MD_TUPLE));
    v=replace(a,v,"必要権限",get(a,spec,"必要権限"));v=replace(a,v,"資源負荷",get(a,spec,"資源負荷"));
    v=replace(a,v,"生成ノード",strings(a,setunion(a,group(a,spec,"生成ノード"),qualified(a,"成果",group(a,spec,"生成成果"))),MD_TUPLE));
    return own_value(a,v,out);
}

#include "判断包装.inc"
