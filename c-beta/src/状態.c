/* SPDX-License-Identifier: Apache-2.0 */
#include "状態.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <math.h>
#include <limits.h>

typedef struct Block { struct Block *next; max_align_t align; } Block;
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
MdStatus md_state_closed(V *s,bool *closed){
    if(!closed)return MD_INVALID;
    *closed=false;Arena a={0};
    Vec requested=group(&a,s,"要求状態"),established=group(&a,s,"成立状態"),recognized=group(&a,s,"要求認識"),goals={0};
    if(setdiff(&a,requested,established).n||group(&a,s,"残差").n)goto end;
    for(size_t i=0;i<requested.n;i++)add(&a,&goals,node(&a,"状態",requested.items[i]));
    for(size_t i=0;i<recognized.n;i++)add(&a,&goals,node(&a,"認識",recognized.items[i]));
    *closed=dependency_closed(&a,s,goals)&&instruction_closed(&a,s);
end:;MdStatus result=a.status;clear(&a);return result;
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
MdStatus md_purpose_contract_signature(V *s,char h[65]){
    Arena a={0};V *entry=get_item(&a,s,"主体状態",string(&a,"HDS目的正本"),true);
    V *original=entry?sequence(&a,MD_TUPLE,vec(&a,at(&a,entry,1))):sequence(&a,MD_TUPLE,(Vec){0});
    V *d=instruction(&a,s),*contract=NULL;
    if(d&&d->type==MD_NULL)contract=TUP(&a,get(&a,s,"目的"),get(&a,s,"要求状態"),get(&a,s,"要求認識"),original);
    else contract=TUP(&a,get(&a,s,"目的"),get(&a,s,"要求状態"),get(&a,s,"要求認識"),original,d,
        result_value(&a,s,"HDSコア入力"),subject_value(&a,s,"HDSコア入力署名"),subject_value(&a,s,"HDS入力案件"));
    V *v=sig(&a,contract);MdStatus e=copy_signature(&a,v,h);clear(&a);return e;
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
