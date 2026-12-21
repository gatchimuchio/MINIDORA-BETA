/* SPDX-License-Identifier: Apache-2.0
 * P14-P16: internal action contracts. Included in 状態.c to share its private
 * immutable-value arena; the external interfaces remain typed C. */
typedef struct {uint32_t *chars;size_t *offsets,n;MdText bytes;} UnicodeText;
static UnicodeText unicode_text(Arena *a,V *v){
    UnicodeText u={0};if(!v||v->type!=MD_STRING){bad(a);return u;}
    u.bytes=v->as.text;if(u.bytes.size==SIZE_MAX||(u.bytes.size&&!u.bytes.data)){bad(a);return u;}
    u.chars=alloc(a,u.bytes.size+1,sizeof(*u.chars));u.offsets=alloc(a,u.bytes.size+1,sizeof(*u.offsets));
    if(a->status!=MD_OK)return u;
    size_t i=0;while(i<u.bytes.size){
        u.offsets[u.n]=i;uint32_t c=u.bytes.data[i++];unsigned n=0;
        if(c<0x80)n=0;
        else if(c>=0xc2&&c<=0xdf){n=1;c&=31u;}
        else if(c>=0xe0&&c<=0xef){n=2;c&=15u;}
        else if(c>=0xf0&&c<=0xf4){n=3;c&=7u;}
        else{bad(a);return u;}
        if(n>u.bytes.size-i){bad(a);return u;}
        for(unsigned j=0;j<n;j++){unsigned b=u.bytes.data[i++];if((b&0xc0u)!=0x80u){bad(a);return u;}c=(c<<6)|(b&63u);}
        if((n==2&&c<0x800)||(n==3&&c<0x10000)||c>0x10ffff||(c>=0xd800&&c<=0xdfff)){bad(a);return u;}
        u.chars[u.n++]=c;
    }u.offsets[u.n]=i;return u;
}
static bool unicode_space(uint32_t c){
    return (c>=9&&c<=13)||(c>=0x1c&&c<=0x20)||c==0x85||c==0xa0||c==0x1680||
        (c>=0x2000&&c<=0x200a)||c==0x2028||c==0x2029||c==0x202f||c==0x205f||c==0x3000;
}
static void trim_unicode(UnicodeText u,size_t *left,size_t *right){
    while(*left<*right&&unicode_space(u.chars[*left]))(*left)++;
    while(*left<*right&&unicode_space(u.chars[*right-1]))(*right)--;
}
static V *slice_unicode(Arena *a,UnicodeText u,size_t l,size_t r){
    if(l>r||r>u.n){bad(a);return NULL;}
    return stringt(a,(MdText){u.bytes.data+u.offsets[l],u.offsets[r]-u.offsets[l]});
}
static bool slice_literal(UnicodeText u,size_t l,size_t r,const char *expected){
    return text_eq((MdText){u.bytes.data+u.offsets[l],u.offsets[r]-u.offsets[l]},text(expected));
}
static bool contains_text(MdText haystack,MdText needle){
    if(!needle.size)return true;
    if(needle.size>haystack.size)return false;
    for(size_t i=0;i<=haystack.size-needle.size;i++)if(!memcmp(haystack.data+i,needle.data,needle.size))return true;
    return false;
}
static bool unicode_punctuation(uint32_t c){return c==0x3002||c==0xff01||c==0xff1f||c=='!'||c=='?';}
static bool shortage_group(UnicodeText u,size_t l,size_t r){
    if(r-l<1||r-l>120)return false;
    for(size_t i=l;i<r;i++)if(unicode_punctuation(u.chars[i])||u.chars[i]=='\n')return false;
    return true;
}
static bool shortage_name(UnicodeText u,size_t l,size_t r){
    if(l==r)return false;
    for(size_t i=l;i<r;i++)if(u.chars[i]==0x306e||u.chars[i]==0x3001||u.chars[i]==';'||u.chars[i]==0xff1b)return false;
    return true;
}
static V *shortage_extract(Arena *a,V *raw){
    UnicodeText u=unicode_text(a,raw);if(a->status!=MD_OK)return NULL;
    if(!u.n||u.n>256)return nullv(a);
    const char *blocked[]={"ただし","ではない","ではなく","かもしれ","とされる","という文"};
    for(size_t i=0;i<6;i++)if(contains_text(raw->as.text,text(blocked[i])))return nullv(a);
    size_t l=0,r=u.n;trim_unicode(u,&l,&r);size_t end=r;
    if(end>l&&unicode_punctuation(u.chars[end-1]))end--;
    /* Regex priority: 不足 first, then 確認. Non-greedy target and relation.
     * A candidate containing an additional の is rejected by the original. */
    const char *suffix0[]={"不明","未観測","未確認","不足","分からない","わからない","判明していない"};
    const char *tail0[]={"","です","である"};
    const char *suffix1[]={"確認","調査","調べて","教えて"};
    const char *tail1[]={"","する","して","してください","ほしい"};
    for(size_t mode=0;mode<2;mode++){
        const char **suffix=mode?suffix1:suffix0,**tail=mode?tail1:tail0;
        size_t ns=mode?4:7,nt=mode?5:3;
        for(size_t i=l+1;i<end;i++)if(u.chars[i]==0x306e&&shortage_group(u,l,i)){
            for(size_t j=i+2;j<end;j++)if((mode?u.chars[j]==0x3092:u.chars[j]==0x304c||u.chars[j]==0x306f)&&shortage_group(u,i+1,j)){
                for(size_t k=0;k<ns;k++)for(size_t t=0;t<nt;t++){
                    char ending[96];snprintf(ending,sizeof(ending),"%s%s",suffix[k],tail[t]);
                    if(!slice_literal(u,j+1,end,ending))continue;
                    size_t x=l,y=i,z=i+1,w=j;trim_unicode(u,&x,&y);trim_unicode(u,&z,&w);
                    if(!shortage_name(u,x,y)||!shortage_name(u,z,w))return nullv(a);
                    const char *keys[]={"原文","対象","関係","開始","終了"};
                    return record(a,"minidora.統合駆動_v2.意味構成.HDS不足抽出",5,keys,
                        (V*[]){raw,slice_unicode(a,u,x,y),slice_unicode(a,u,z,w),uintv(a,l),uintv(a,r)});
                }
            }
        }
    }return nullv(a);
}
MdStatus md_shortage_extract(V *raw,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    return own_value(a,shortage_extract(a,raw),out);
}
static V *empty_tuple(Arena *a){return sequence(a,MD_TUPLE,(Vec){0});}
static V *empty_set(Arena *a){return sequence(a,MD_SET,(Vec){0});}
static V *make_recognition(Arena *a,V *id,V *target,V *relation,V *value,const char *kind0,V *sources,V *deps,V *scope,V *time,V *contract,V *revision){
    const char *keys[]={"ID","対象","関係","値","区分","根拠","反証","条件","依存","範囲","時点","検証契約","改訂"};
    V *empty=empty_tuple(a);
    return record(a,"minidora.統合駆動_v2.認識.HDS認識項目",13,keys,
      (V*[]){id,target,relation,value,enumv(a,"minidora.統合駆動_v2.認識.認識区分",kind0),sources,empty,empty,deps,scope,time,contract,revision});
}
static V *make_request(Arena *a,V *id,V *target,V *relation,V *why,V *scope,V *time,V *deps,V *residual){
    if(streqv(target,relation)){bad(a);return NULL;}
    const char *keys[]={"ID","対象","関係","必要性","範囲","時点","語群","依存","解消残差","手段"};
    return record(a,"minidora.統合駆動_v2.観測.HDS観測要求",10,keys,(V*[]){id,target,relation,why,scope,time,TUP(a,target,relation),
        deps,residual,TUP(a,string(a,"参照"),string(a,"計算"),string(a,"質問"))});
}
static V *default_op(Arena *a,V *id,V *input,const char *kind0){
    const char *keys[]={"作用ID","作用入力署名","入力状態","出力状態","解消対象","資源負荷","優先度","状態変更可能","根拠",
        "読取認識","読取成果","必要権限","識別対象","種別","契約版","未確定読取","作用定義ID","意味入力署名","期待","目的依存","読取ノード","生成ノード"};
    const char *ek[]={"追加状態","削除状態","解消残差","追加残差","根拠経験数"};
    V *empty=empty_tuple(a),*set=empty_set(a),*effect=record(a,"minidora.コア.効果.期待効果",5,ek,(V*[]){set,set,set,set,uintv(a,0)});
    MdValue *priority=make(a,MD_FLOAT);if(priority)priority->as.real=0.0;
    return record(a,"minidora.HDS実行主体.HDS作用機会",22,keys,(V*[]){
        id,input,set,set,set,uintv(a,1),priority,boolean(a,true),empty,empty,empty,empty,empty,string(a,kind0),string(a,"v1"),empty,
        id,input,effect,empty,empty,empty});
}
static V *default_result(Arena *a,const char *status){
    const char *keys[]={"状態","追加状態","削除状態","解消残差","追加残差","成果","主体状態差分","理由","停止要求","認識更新",
        "認識削除","依存追加","依存削除","仮説更新","観測要求追加","記憶更新","枝更新","草案更新","形成更新","成果削除",
        "検証依存","検証票追加","阻害","診断"};
    V *empty=empty_tuple(a),*set=empty_set(a),*nil=nullv(a);
    return record(a,"minidora.HDS実行主体.HDS作用結果",24,keys,(V*[]){
        enumv(a,"minidora.HDS実行主体.HDS作用状態",status),set,set,set,set,empty,empty,empty,boolean(a,false),
        empty,set,empty,empty,empty,empty,nil,empty,empty,empty,set,empty,empty,nil,nil});
}
static V *blocker_value(Arena *a,const char *kind0,V *id,V *details,bool repair){
    const char *keys[]={"種別","対象","詳細","修復可能","必要状態","必要認識"};
    return record(a,"minidora.統合駆動_v2.政策.HDS阻害",6,keys,(V*[]){enumv(a,"minidora.統合駆動_v2.政策.停止理由",kind0),id,details,
        boolean(a,repair),empty_tuple(a),empty_tuple(a)});
}
static void put_ordered(Arena *a,Vec *v,V *item){
    V *id=get(a,item,"ID");for(size_t i=0;i<v->n;i++)if(streqv(get(a,v->items[i],"ID"),id)){v->items[i]=item;return;}push(a,v,item);
}
static V *semantic_recognition_id(Arena *a,Vec rec,V *target,V *relation,V *scope,V *time){
    Vec matches={0};
    for(size_t i=0;i<rec.n;i++){
        V *x=rec.items[i];
        if(streqv(get(a,x,"対象"),target)&&streqv(get(a,x,"関係"),relation)&&streqv(get(a,x,"範囲"),scope)&&streqv(get(a,x,"時点"),time))
            push(a,&matches,get(a,x,"ID"));
    }
    if(matches.n>1){Vec filtered={0};for(size_t i=0;i<matches.n;i++){
        const char *k=cstr(a,matches.items[i]);if(a->status!=MD_OK)return NULL;
        if(!strstr(k,"/候補/")&&strncmp(k,"枝/",strlen("枝/")))push(a,&filtered,matches.items[i]);
    }matches=filtered;}
    if(matches.n>1){bad(a);return NULL;}
    if(matches.n)return matches.items[0];
    V *hash=sig(a,TUP(a,target,relation,scope,time));
    if(a->status!=MD_OK)return NULL;
    return join_strings(a,string(a,"命題:"),"",stringt(a,(MdText){hash->as.text.data,24}));
}
static V *shortage_generate(Arena *a,V *s){
    Vec residuals=group(a,s,"残差"),rec=group(a,s,"認識"),existing=group(a,s,"観測要求"),new_rec={0},requests={0};
    sort_strings(&residuals);V *unknown=string(a,"未指定"),*empty=empty_tuple(a);
    for(size_t i=0;i<residuals.n&&a->status==MD_OK;i++){
        V *ex=shortage_extract(a,residuals.items[i]);if(!ex||ex->type==MD_NULL)continue;
        V *target=get(a,ex,"対象"),*rel=get(a,ex,"関係"),*id=semantic_recognition_id(a,rec,target,rel,unknown,unknown);
        if(!find(a,rec,id,false))put_ordered(a,&new_rec,make_recognition(a,id,target,rel,nullv(a),"未観測",empty,empty,unknown,unknown,string(a,""),uintv(a,0)));
        V *old=find(a,existing,id,false);Vec needed=old?group(a,old,"解消残差"):(Vec){0};add(a,&needed,residuals.items[i]);
        char b[100];snprintf(b,sizeof(b),"原文範囲:%llu:%llu",uintread(a,get(a,ex,"開始")),uintread(a,get(a,ex,"終了")));
        put_ordered(a,&requests,make_request(a,id,target,rel,TUP(a,string(a,b)),unknown,unknown,empty,strings(a,needed,MD_TUPLE)));
    }
    return TUP(a,sequence(a,MD_TUPLE,new_rec),sequence(a,MD_TUPLE,requests));
}
static V *shortage_opportunity(Arena *a,V *s){
    V *gen=shortage_generate(a,s);Vec newrec=vec(a,at(a,gen,0)),req=vec(a,at(a,gen,1)),existing=group(a,s,"観測要求"),deps={0};
    bool changed0=newrec.n!=0;
    for(size_t i=0;i<req.n;i++){
        if(!equal(a,req.items[i],find(a,existing,get(a,req.items[i],"ID"),false)))changed0=true;
        deps=setunion(a,deps,qualified(a,"残差",group(a,req.items[i],"解消残差")));
    }
    if(!changed0)return nullv(a);
    V *op=default_op(a,string(a,"内的/不足意味構成"),sig(a,gen),"意味構成");
    op=replace(a,op,"優先度",uintv(a,3));return replace(a,op,"目的依存",strings(a,deps,MD_TUPLE));
}
static V *shortage_execute(Arena *a,V *s){
    V *gen=shortage_generate(a,s),*result=default_result(a,"成立");
    result=replace(a,result,"認識更新",at(a,gen,0));result=replace(a,result,"観測要求追加",at(a,gen,1));
    return replace(a,result,"理由",TUP(a,string(a,"原文中の対象・関係を観測要求へ射影。値と真偽は補完しない")));
}
MdStatus md_shortage_action(V *s,bool execute0,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    return own_value(a,execute0?shortage_execute(a,s):shortage_opportunity(a,s),out);
}
/* Original observation construction: neither absent recognition IDs nor
 * hypothetical predictions are silently promoted into facts. */
static V *observation_requests(Arena *a,Vec rec,Vec requested,Vec hypotheses,Vec existing,size_t capacity,bool *exhausted){
    Vec needed=setunion(a,requested,(Vec){0}),rows={0};
    for(size_t i=0;i<existing.n;i++)put_ordered(a,&rows,existing.items[i]);
    for(size_t i=0;i<hypotheses.n;i++)if(active_hyp(a,hypotheses.items[i])){
        Vec preds=group(a,hypotheses.items[i],"予測");
        for(size_t j=0;j<preds.n;j++){V *id=get(a,preds.items[j],"観測ID");if(discrimination(a,hypotheses,(Vec){&id,1,1}))add(a,&needed,id);}
    }
    sort_strings(&needed);
    for(size_t i=0;i<needed.n;i++){
        V *id=needed.items[i],*x=find(a,rec,id,false);
        if(!x||enum_eq(get(a,x,"区分"),"確定")||find(a,rows,id,false))continue;
        put_ordered(a,&rows,make_request(a,id,get(a,x,"対象"),get(a,x,"関係"),
            TUP(a,string(a,contains(requested,id)?"要求認識の充足":"競合仮説の識別")),
            get(a,x,"範囲"),get(a,x,"時点"),get(a,x,"依存"),empty_tuple(a)));
    }
    Vec out={0};
    for(size_t i=0;i<rows.n;i++){V *x=find(a,rec,get(a,rows.items[i],"ID"),false);if(!x||!enum_eq(get(a,x,"区分"),"確定"))push(a,&out,rows.items[i]);}
    *exhausted=out.n>capacity;if(*exhausted)return nullv(a);
    for(size_t i=1;i<out.n;i++){
        V *x=out.items[i],*id=get(a,x,"ID");size_t rank=discrimination(a,hypotheses,(Vec){&id,1,1}),j=i;
        while(j){V *prev=get(a,out.items[j-1],"ID");size_t p=discrimination(a,hypotheses,(Vec){&prev,1,1});
            if(p>rank||(p==rank&&tcmp(prev->as.text,id->as.text)<=0))break;
            out.items[j]=out.items[j-1];j--;
        }out.items[j]=x;
    }return sequence(a,MD_TUPLE,out);
}
MdStatus md_observation_requests(V *recognitions,V *requested,V *hypotheses,V *existing,size_t capacity,MdOwnedValue *out){
    if(!out||!capacity||capacity>1000000)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    bool exhausted=false;V *v=observation_requests(a,vec(a,recognitions),vec(a,requested),vec(a,hypotheses),vec(a,existing),capacity,&exhausted);
    if(exhausted)bad(a);
    return own_value(a,v,out);
}
/* Unicode 15.1 full-fold table independently matches the 15.0 Python runtime.
 * Matching remains by Unicode scalar sequence, never lowercasing only ASCII. */
typedef struct {uint32_t key,mapped[3];uint8_t n;} FoldEntry;
static const FoldEntry fold_table[]={
#include "Unicode15-casefold.inc"
};
static const FoldEntry *fold_find(uint32_t c){
    size_t l=0,r=sizeof(fold_table)/sizeof(*fold_table);
    while(l<r){size_t m=l+(r-l)/2;if(fold_table[m].key<c)l=m+1;else r=m;}
    return l<sizeof(fold_table)/sizeof(*fold_table)&&fold_table[l].key==c?&fold_table[l]:NULL;
}
static size_t encode_scalar(unsigned char *dst,uint32_t c){
    if(c<0x80){dst[0]=(unsigned char)c;return 1;}
    if(c<0x800){dst[0]=(unsigned char)(0xc0|(c>>6));dst[1]=(unsigned char)(0x80|(c&63));return 2;}
    if(c<0x10000){dst[0]=(unsigned char)(0xe0|(c>>12));dst[1]=(unsigned char)(0x80|((c>>6)&63));dst[2]=(unsigned char)(0x80|(c&63));return 3;}
    dst[0]=(unsigned char)(0xf0|(c>>18));dst[1]=(unsigned char)(0x80|((c>>12)&63));dst[2]=(unsigned char)(0x80|((c>>6)&63));dst[3]=(unsigned char)(0x80|(c&63));return 4;
}
static V *casefold_text(Arena *a,V *v){
    UnicodeText u=unicode_text(a,v);if(a->status!=MD_OK)return NULL;
    unsigned char *buf=alloc(a,u.n,12);if(a->status!=MD_OK)return NULL;
    size_t n=0;for(size_t i=0;i<u.n;i++){
        const FoldEntry *f=fold_find(u.chars[i]);
        if(f)for(size_t j=0;j<f->n;j++)n+=encode_scalar(buf+n,f->mapped[j]);
        else n+=encode_scalar(buf+n,u.chars[i]);
    }return stringt(a,(MdText){buf,n});
}
static V *memory_update(Arena *a,V *mem,Vec docs){
    Vec current=group(a,mem,"正本"),old=group(a,mem,"旧版"),seen={0};
    V *before=memory_signature(a,mem);
    for(size_t i=0;i<docs.n;i++){
        V *d=docs.items[i],*id=get(a,d,"ID"),*prev=find(a,current,id,false);
        if(!typed(d,"minidora.統合駆動_v2.記憶.HDS資料")||contains(seen,id)){bad(a);return NULL;}
        add(a,&seen,id);
        if(prev&&equal(a,prev,d))continue;
        if(prev&&streqv(get(a,prev,"版"),get(a,d,"版"))){bad(a);return NULL;}
        if(prev)push(a,&old,prev);
        put_ordered(a,&current,d);
    }
    sort_group(a,&current,false);V *next=replace(a,mem,"正本",sequence(a,MD_TUPLE,current));
    next=replace(a,next,"旧版",sequence(a,MD_TUPLE,old));
    if(!streqv(before,memory_signature(a,next)))next=replace(a,next,"計画",nullv(a));
    return next;
}
static V *memory_plan(Arena *a,V *mem,V *query,Vec words,V *evidence,size_t count){
    Vec docs=group(a,mem,"正本"),selected={0},folded={0};
    if(!count||count>1000000){bad(a);return NULL;}
    for(size_t i=0;i<words.n;i++)add(a,&folded,casefold_text(a,words.items[i]));
    for(size_t i=0;i<docs.n;i++){
        Vec terms=group(a,docs.items[i],"語彙");
        for(size_t j=0;j<terms.n;j++)if(contains(folded,casefold_text(a,terms.items[j]))){add(a,&selected,get(a,docs.items[i],"ID"));break;}
    }
    const char *keys[]={"問い署名","正本署名","証拠署名","資料ID群","残使用回数"};
    V *value=record(a,"minidora.統合駆動_v2.記憶.HDS参照計画",5,keys,
        (V*[]){sig(a,query),memory_signature(a,mem),evidence,strings(a,selected,MD_TUPLE),uintv(a,count)});
    if(value)((MdField*)value->as.structure.fields)[4].semantic=false; /* Python metadata */
    return value;
}
static bool reusable_plan(Arena *a,V *plan,V *mem,V *query,V *evidence){
    if(!plan||plan->type==MD_NULL)return false;
    return uintread(a,get(a,plan,"残使用回数"))>0&&streqv(get(a,plan,"問い署名"),sig(a,query))&&
        streqv(get(a,plan,"正本署名"),memory_signature(a,mem))&&streqv(get(a,plan,"証拠署名"),evidence)&&
        !setdiff(a,group(a,plan,"資料ID群"),ids(a,group(a,mem,"正本"),false)).n;
}
MdStatus md_memory_update(V *mem,V *docs,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    return own_value(a,memory_update(a,mem,vec(a,docs)),out);
}
MdStatus md_memory_plan(V *mem,V *query,V *words,V *evidence,size_t count,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    return own_value(a,memory_plan(a,mem,query,vec(a,words),evidence,count),out);
}
MdStatus md_memory_consume(V *plan,V *mem,V *query,V *evidence,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    if(!reusable_plan(a,plan,mem,query,evidence)){bad(a);return release_arena(a);}
    Vec docs=group(a,mem,"正本"),selected=group(a,plan,"資料ID群"),r={0};
    for(size_t i=0;i<selected.n;i++)push(a,&r,find(a,docs,selected.items[i],false));
    V *next=replace(a,plan,"残使用回数",uintv(a,uintread(a,get(a,plan,"残使用回数"))-1));
    return own_value(a,TUP(a,sequence(a,MD_TUPLE,r),next),out);
}
static V *observation_meta(Arena *a,const MdNativeObserver *p){
    if(!p||!native_id(p->id)||!native_id(p->version)||!native_id(p->verification_version)||!native_id(p->method)
        ||!p->get||!p->verify||(p->permission_count&&!p->permissions)||p->cost>1000000){bad(a);return NULL;}
    Vec rights={0};for(size_t i=0;i<p->permission_count;i++){
        if(!native_id(p->permissions[i])){bad(a);return NULL;}
        V *id=string(a,p->permissions[i]);if(contains(rights,id)){bad(a);return NULL;}push(a,&rights,id);
    }
    const char *keys[]={"ID","版","検証版","手段","資源負荷","必要権限"};
    return record(a,"minidora.統合駆動_v2.観測.HDS観測器",6,keys,(V*[]){
        string(a,p->id),string(a,p->version),string(a,p->verification_version),string(a,p->method),uintv(a,p->cost),sequence(a,MD_TUPLE,rights)});
}
static V *observation_id(Arena *a,V *request,const MdNativeObserver *p){
    return join_strings(a,join_strings(a,string(a,"内的/観測"),"/",string(a,p->id)),"/",get(a,request,"ID"));
}
static V *observation_op(Arena *a,V *s,V *q,const MdNativeObserver *p){
    V *meta=observation_meta(a,p);if(a->status!=MD_OK)return NULL;
    if(!contains(group(a,q,"手段"),get(a,meta,"手段"))||rec_valid(a,s,get(a,q,"ID"),false))return nullv(a);
    V *input=sig(a,TUP(a,q,meta,signature_rows(a,s,group(a,q,"依存"),"認識"),memory_signature(a,get(a,s,"記憶"))));
    V *op=default_op(a,observation_id(a,q,p),input,"観測");
    op=replace(a,op,"解消対象",strings(a,group(a,q,"解消残差"),MD_SET));
    op=replace(a,op,"資源負荷",get(a,meta,"資源負荷"));op=replace(a,op,"根拠",get(a,q,"必要性"));
    op=replace(a,op,"読取認識",get(a,q,"依存"));op=replace(a,op,"必要権限",get(a,meta,"必要権限"));
    op=replace(a,op,"識別対象",TUP(a,get(a,q,"ID")));
    return replace(a,op,"契約版",join_strings(a,get(a,meta,"版"),"/",get(a,meta,"検証版")));
}
static bool observation_scope(Arena *a,V *q,V *v){
    return streqv(get(a,q,"対象"),get(a,v,"対象"))&&streqv(get(a,q,"関係"),get(a,v,"関係"))&&
        (str_eq(get(a,q,"範囲"),"未指定")||streqv(get(a,q,"範囲"),get(a,v,"範囲")))&&
        (str_eq(get(a,q,"時点"),"未指定")||streqv(get(a,q,"時点"),get(a,v,"時点")));
}
static V *observation_query(Arena *a,V *q){
    V *v=join_strings(a,string(a,"対象="),"",get(a,q,"対象"));
    const char *keys[]={"関係","範囲","時点"};
    for(size_t i=0;i<3;i++)v=join_strings(a,join_strings(a,v,"\n",string(a,keys[i])),"=",get(a,q,keys[i]));
    return v;
}
static Vec unique_sources(Arena *a,Vec observations){
    Vec sources={0},keys={0};
    for(size_t i=0;i<observations.n;i++){
        Vec e=group(a,observations.items[i],"出典群");for(size_t j=0;j<e.n;j++){
            V *h=sig(a,e.items[j]);if(!contains(keys,h)){push(a,&keys,h);push(a,&sources,e.items[j]);}
        }
    }
    for(size_t i=1;i<sources.n;i++){V *e=sources.items[i],*k=keys.items[i];size_t j=i;
        while(j&&tcmp(keys.items[j-1]->as.text,k->as.text)>0){sources.items[j]=sources.items[j-1];keys.items[j]=keys.items[j-1];j--;}
        sources.items[j]=e;keys.items[j]=k;
    }return sources;
}
static bool observation_value_valid(Arena *a,V *v){
    if(!typed(v,"minidora.統合駆動_v2.観測.HDS観測値")||!md_immutable_value(get(a,v,"値"))){bad(a);return false;}
    Vec sources=group(a,v,"出典群"),docs=group(a,v,"資料群");
    if(!sources.n){bad(a);return false;}
    for(size_t i=0;i<sources.n;i++)if(!typed(sources.items[i],"minidora.統合駆動_v2.認識.HDS出典")){bad(a);return false;}
    for(size_t i=0;i<docs.n;i++)if(!typed(docs.items[i],"minidora.統合駆動_v2.記憶.HDS資料")){bad(a);return false;}
    return a->status==MD_OK;
}
static V *observation_execute(Arena *a,V *s,V *q,const MdNativeObserver *p,size_t reuse){
    V *meta=observation_meta(a,p);if(a->status!=MD_OK)return NULL;
    V *query=observation_query(a,q),*evidence=sig(a,signature_rows(a,s,group(a,q,"依存"),"認識")),*mem=get(a,s,"記憶"),*plan=get(a,mem,"計画");
    if(!reusable_plan(a,plan,mem,query,evidence))plan=memory_plan(a,mem,query,group(a,q,"語群"),evidence,reuse);
    if(a->status!=MD_OK)return NULL;
    plan=replace(a,plan,"残使用回数",uintv(a,uintread(a,get(a,plan,"残使用回数"))-1));
    V *workmem=replace(a,mem,"計画",plan),*read=clone(a,replace(a,s,"記憶",workmem),0),*rq=clone(a,q,0),
        *before=state_signature(a,read),*rqhash=sig(a,rq),*response=NULL;
    if(a->status==MD_OK)a->status=p->get(read,rq,p->context,&response);
    if(a->status!=MD_OK)return NULL;
    if(!streqv(before,state_signature(a,read))||!streqv(rqhash,sig(a,rq))){bad(a);return NULL;}
    response=clone(a,response,0);
    if(a->status!=MD_OK||!response)return NULL;
    Vec values=typed(response,"minidora.統合駆動_v2.観測.HDS観測値")?(Vec){&response,1,1}:vec(a,response);
    if(values.n>256||(response->type!=MD_TUPLE&&!typed(response,"minidora.統合駆動_v2.観測.HDS観測値"))){bad(a);return NULL;}
    Vec accepted={0},docs={0};
    for(size_t i=0;i<values.n;i++){
        V *v=values.items[i];if(!observation_value_valid(a,v))return NULL;
        if(!observation_scope(a,q,v))continue;
        V *qr=clone(a,q,0),*vr=clone(a,v,0),*qh=sig(a,qr),*vh=sig(a,vr),*ok=NULL;
        if(a->status==MD_OK)a->status=p->verify(qr,vr,p->context,&ok);
        if(a->status!=MD_OK)return NULL;
        if(!streqv(qh,sig(a,qr))||!streqv(vh,sig(a,vr))){bad(a);return NULL;}
        bool valid0=truth(a,ok);if(a->status!=MD_OK)return NULL;if(!valid0)continue;
        Vec values_docs=group(a,v,"資料群");
        for(size_t j=0;j<values_docs.n;j++){
            V *d=values_docs.items[j],*prev=find(a,docs,get(a,d,"ID"),false);
            if(prev&&!equal(a,prev,d)){bad(a);return NULL;}put_ordered(a,&docs,d);
        }push(a,&accepted,v);
    }
    sort_group(a,&docs,false);V *newmem=memory_update(a,workmem,docs);
    if(a->status!=MD_OK)return NULL;
    V *result=replace(a,default_result(a,"成立"),"記憶更新",newmem);
    Vec allowed={0};V *wstate=replace(a,s,"記憶",newmem);
    for(size_t i=0;i<accepted.n;i++){
        Vec sources=group(a,accepted.items[i],"出典群");bool valid=true;
        for(size_t j=0;j<sources.n;j++)if(!source_matches(a,wstate,sources.items[j])){valid=false;break;}
        if(valid)push(a,&allowed,accepted.items[i]);
    }
    if(!allowed.n){
        result=replace(a,result,"状態",enumv(a,"minidora.HDS実行主体.HDS作用状態","保留"));
        result=replace(a,result,"理由",TUP(a,string(a,"観測資料が不足または検証不成立")));
        return replace(a,result,"阻害",blocker_value(a,"観測不足",observation_id(a,q,p),
            string(a,"対象・範囲・時点・出典・検証を満たす観測がない"),true));
    }
    Vec hashes={0},first={0};
    for(size_t i=0;i<allowed.n;i++){V *h=sig(a,get(a,allowed.items[i],"値"));if(!contains(hashes,h)){push(a,&hashes,h);push(a,&first,allowed.items[i]);}}
    /* Hash order controls conflict tuple and candidate IDs, never retrieval order. */
    for(size_t i=1;i<hashes.n;i++){V *h=hashes.items[i],*v=first.items[i];size_t j=i;
        while(j&&tcmp(hashes.items[j-1]->as.text,h->as.text)>0){hashes.items[j]=hashes.items[j-1];first.items[j]=first.items[j-1];j--;}hashes.items[j]=h;first.items[j]=v;
    }
    bool unique=hashes.n==1;Vec vals={0},items={0};for(size_t i=0;i<first.n;i++)push(a,&vals,get(a,first.items[i],"値"));
    V *id=get(a,q,"ID"),*target=get(a,q,"対象"),*rel=get(a,q,"関係"),*scope=get(a,q,"範囲"),*time=get(a,q,"時点"),
        *prev=get_item(a,s,"認識",id,false),*empty=empty_tuple(a),*contract=join_strings(a,get(a,meta,"ID"),"/",get(a,meta,"検証版"));
    push(a,&items,make_recognition(a,id,target,rel,unique?vals.items[0]:sequence(a,MD_TUPLE,vals),unique?"確定":"競合",
        sequence(a,MD_TUPLE,unique_sources(a,allowed)),get(a,q,"依存"),scope,time,contract,prev?increment(a,get(a,prev,"改訂")):uintv(a,0)));
    if(!unique)for(size_t i=0;i<hashes.n;i++){
        Vec subset={0};for(size_t j=0;j<allowed.n;j++)if(streqv(hashes.items[i],sig(a,get(a,allowed.items[j],"値"))))push(a,&subset,allowed.items[j]);
        V *cid=join_strings(a,id,"/候補/",stringt(a,(MdText){hashes.items[i]->as.text.data,16}));
        push(a,&items,make_recognition(a,cid,target,rel,vals.items[i],"暫定",sequence(a,MD_TUPLE,unique_sources(a,subset)),empty,scope,time,string(a,""),uintv(a,0)));
    }
    result=replace(a,result,"認識更新",sequence(a,MD_TUPLE,items));
    result=replace(a,result,"解消残差",unique?strings(a,group(a,q,"解消残差"),MD_SET):empty_set(a));
    result=replace(a,result,"理由",TUP(a,string(a,unique?"検証された同範囲の観測を受理":"競合値と出典を分離保持")));
    if(!unique)result=replace(a,result,"阻害",blocker_value(a,"証拠競合",id,string(a,"検証を通った観測が一致しない"),true));
    return result;
}
MdStatus md_observation_action(V *s,V *request,const MdNativeObserver *observer,size_t reuse,bool execute0,MdOwnedValue *out){
    if(!out||!reuse||reuse>1000000)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    return own_value(a,execute0?observation_execute(a,s,request,observer,reuse):observation_op(a,s,request,observer),out);
}
/* P16: draft/validation contracts. Acceptance creates new state, evidence edges,
 * and a versioned ticket; rejection creates only the rejected draft and ticket. */
static const MdNativeVerifier *verifier_find(const MdNativeVerifier *ps,size_t n,V *id){
    for(size_t i=n;i>0;i--)if(str_eq(id,ps[i-1].id))return &ps[i-1];
    return NULL;
}
static bool verifiers_valid(Arena *a,const MdNativeVerifier *ps,size_t n){
    if(n&&!ps){bad(a);return false;}
    for(size_t i=0;i<n;i++)if(!native_id(ps[i].id)||!native_id(ps[i].version)||!ps[i].verify){bad(a);return false;}
    return true;
}
static Vec draft_contract(Arena *a,V *draft,const MdNativeVerifier *ps,size_t n,bool include_missing){
    Vec contract={0},keys=group(a,draft,"検証器ID");
    for(size_t i=0;i<keys.n;i++){
        const MdNativeVerifier *v=verifier_find(ps,n,keys.items[i]);
        if(v||include_missing)push(a,&contract,TUP(a,keys.items[i],string(a,v?v->version:"未接続")));
    }return contract;
}
static V *draft_opportunity(Arena *a,V *s,V *id,const MdNativeVerifier *ps,size_t n){
    if(!verifiers_valid(a,ps,n))return NULL;
    V *draft=get_item(a,s,"草案",id,false);
    if(!draft||(!str_eq(get(a,draft,"区分"),"未検証")&&!str_eq(get(a,draft,"区分"),"失効")))return nullv(a);
    Vec deps=group(a,draft,"依存署名"),keys={0};
    for(size_t i=0;i<deps.n;i++){
        V *k=at(a,deps.items[i],0);
        if(!streqv(node_signature(a,s,k),at(a,deps.items[i],1)))return nullv(a);
        push(a,&keys,k);
    }
    V *input=sig(a,TUP(a,draft_signature(a,draft),sequence(a,MD_TUPLE,draft_contract(a,draft,ps,n,true)),
        signature_rows(a,s,keys,NULL)));
    /* for ordinary HDS nodes purpose_signature is node_signature. */
    V *op=default_op(a,join_strings(a,string(a,"内的/草案検証"),"/",id),input,"草案検証");
    MdValue *priority=make(a,MD_FLOAT);if(priority)priority->as.real=1.0;
    op=replace(a,op,"優先度",priority);op=replace(a,op,"出力状態",get(a,draft,"追加状態"));
    return replace(a,op,"解消対象",get(a,draft,"解消残差"));
}
static V *join_reasons(Arena *a,Vec reasons,const char *sep){
    if(!reasons.n)return string(a,"");
    V *str=reasons.items[0];for(size_t i=1;i<reasons.n;i++)str=join_strings(a,str,sep,reasons.items[i]);return str;
}
static V *draft_execute(Arena *a,V *s,V *id,const MdNativeVerifier *ps,size_t n){
    if(!verifiers_valid(a,ps,n))return NULL;
    V *draft=get_item(a,s,"草案",id,false);if(!draft){bad(a);return NULL;}
    Vec deps=group(a,draft,"依存署名"),reasons={0},contract=draft_contract(a,draft,ps,n,false),keys=group(a,draft,"検証器ID");
    for(size_t i=0;i<deps.n;i++){
        V *k=at(a,deps.items[i],0);
        if(!streqv(node_signature(a,s,k),at(a,deps.items[i],1)))push(a,&reasons,join_strings(a,string(a,"草案の前提が変更された:"),"",k));
    }
    for(size_t i=0;i<keys.n;i++){
        const MdNativeVerifier *verifier=verifier_find(ps,n,keys.items[i]);
        if(!verifier){push(a,&reasons,join_strings(a,string(a,"検証器未接続:"),"",keys.items[i]));continue;}
        if(reasons.n)continue;
        V *read=clone(a,s,0),*target=clone(a,draft,0),*before=state_signature(a,read),*dhash=sig(a,target),*ok=NULL;
        if(a->status==MD_OK)a->status=verifier->verify(read,target,verifier->context,&ok);
        if(a->status!=MD_OK)return NULL;
        if(!streqv(before,state_signature(a,read))||!streqv(dhash,sig(a,target))){bad(a);return NULL;}
        if(!truth(a,ok))push(a,&reasons,join_strings(a,string(a,"検証不成立:"),"",keys.items[i]));
    }
    bool accepted=!reasons.n;
    const char *ticket_keys[]={"草案ID","内容署名","検証契約","合格","理由"};
    V *ticket=record(a,"minidora.統合駆動_v2.検証.HDS検証票",5,ticket_keys,(V*[]){
        id,draft_signature(a,draft),sequence(a,MD_TUPLE,contract),boolean(a,accepted),sequence(a,MD_TUPLE,reasons)});
    V *result=default_result(a,"成立");
    result=replace(a,result,"草案更新",TUP(a,replace(a,draft,"区分",string(a,accepted?"検証済み":"棄却"))));
    result=replace(a,result,"検証票追加",TUP(a,ticket));
    if(!accepted){
        result=replace(a,result,"理由",sequence(a,MD_TUPLE,reasons));
        return replace(a,result,"阻害",blocker_value(a,"検証不成立",id,join_reasons(a,reasons,";"),true));
    }
    V *root=node(a,"草案",id);Vec results=group(a,draft,"成果"),states=group(a,draft,"追加状態"),edges={0};
    sort_strings(&states);
    for(size_t i=0;i<results.n;i++)push(a,&edges,edge(a,root,node(a,"成果",at(a,results.items[i],0))));
    for(size_t i=0;i<states.n;i++)push(a,&edges,edge(a,root,node(a,"状態",states.items[i])));
    Vec proofs={0};bool found=false;
    for(size_t i=0;i<deps.n;i++){
        if(streqv(at(a,deps.items[i],0),root)){push(a,&proofs,TUP(a,root,node_signature(a,s,root)));found=true;}else push(a,&proofs,deps.items[i]);
    }
    if(!found)push(a,&proofs,TUP(a,root,node_signature(a,s,root)));
    result=replace(a,result,"成果",get(a,draft,"成果"));result=replace(a,result,"追加状態",get(a,draft,"追加状態"));result=replace(a,result,"解消残差",get(a,draft,"解消残差"));
    result=replace(a,result,"依存追加",sequence(a,MD_TUPLE,edges));result=replace(a,result,"検証依存",sequence(a,MD_TUPLE,proofs));
    return replace(a,result,"理由",TUP(a,string(a,"指定検証契約に合格。目的全体の採否は通常循環で再評価")));
}
MdStatus md_draft_action(V *s,V *id,const MdNativeVerifier *verifiers,size_t count,bool execute0,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    return own_value(a,execute0?draft_execute(a,s,id,verifiers,count):draft_opportunity(a,s,id,verifiers,count),out);
}
static V *final_validation_op(Arena *a,V *s,const MdNativeVerifier *ps,size_t n){
    Vec contract={0};
    if(!verifiers_valid(a,ps,n))return NULL;
    for(size_t i=0;i<n;i++)push(a,&contract,TUP(a,string(a,ps[i].id),string(a,ps[i].version)));
    return default_op(a,string(a,"内的/目的検証"),sig(a,TUP(a,state_signature(a,s),sequence(a,MD_TUPLE,contract))),"目的検証");
}
static V *final_validation_execute(Arena *a,V *s,const MdNativeVerifier *ps,size_t n){
    MdOwnedValue rejected={0};MdStatus rc=md_verify_group(s,nullv(a),ps,n,&rejected);
    if(rc!=MD_OK){a->status=rc;md_owned_value_free(&rejected);return NULL;}
    V *res=clone(a,rejected.value,0);md_owned_value_free(&rejected);
    Vec failures=vec(a,res);
    V *result=replace(a,default_result(a,"成立"),"理由",TUP(a,string(a,"目的契約検証")));
    Vec residuals=qualified(a,"検証",failures);
    result=replace(a,result,"追加残差",strings(a,residuals,MD_SET));
    if(failures.n)result=replace(a,result,"阻害",blocker_value(a,"検証不成立",string(a,"内的/目的検証"),join_reasons(a,failures,","),true));
    return result;
}
MdStatus md_final_validation_action(V *s,const MdNativeVerifier *verifiers,size_t count,bool execute0,MdOwnedValue *out){
    if(!out||!count)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    return own_value(a,execute0?final_validation_execute(a,s,verifiers,count):final_validation_op(a,s,verifiers,count),out);
}
typedef struct {size_t from,to,score;bool qualifier,keep;} TextSegment;
static bool segment_break(uint32_t c){return c==0x3002||c==0xff01||c==0xff1f||c=='\n';}
static int segment_rank(const void *x,const void *y){
    const TextSegment *a=x,*b=y;
    if(a->score!=b->score)return a->score>b->score?-1:1;
    if(a->qualifier!=b->qualifier)return a->qualifier?-1:1;
    return (a->from>b->from)-(a->from<b->from);
}
static int segment_position(const void *x,const void *y){
    const TextSegment *a=x,*b=y;return (a->from>b->from)-(a->from<b->from);
}
static V *document_source(Arena *a,V *doc){
    const char *keys[]={"資料ID","版","内容署名","範囲","取得時点","種別"};
    return record(a,"minidora.統合駆動_v2.認識.HDS出典",6,keys,(V*[]){
        get(a,doc,"ID"),get(a,doc,"版"),doc_signature(a,doc),string(a,"全体"),get(a,doc,"時点"),string(a,"外部資料")});
}
static V *compress_document(Arena *a,V *doc,Vec words,size_t max_chars){
    if(max_chars<32||max_chars>1000000){bad(a);return NULL;}
    UnicodeText u=unicode_text(a,get(a,doc,"本文"));TextSegment *segs=alloc(a,u.n,sizeof(*segs));size_t n=0;
    if(a->status!=MD_OK)return NULL;
    for(size_t i=0;i<u.n;){
        if(segment_break(u.chars[i])){i++;continue;}
        size_t start=i;while(i<u.n&&!segment_break(u.chars[i]))i++;if(i<u.n)i++;
        V *v=slice_unicode(a,u,start,i);if(a->status!=MD_OK)return NULL;
        MdText str=v->as.text;size_t score=0;
        for(size_t j=0;j<words.n;j++){if(words.items[j]->type!=MD_STRING){bad(a);return NULL;}if(contains_text(str,words.items[j]->as.text))score++;}
        segs[n++]=(TextSegment){start,i,score,contains_text(str,text("ただし"))||contains_text(str,text("場合"))||
            contains_text(str,text("ない"))||contains_text(str,text("除く")),false};
    }
    if(n>1)qsort(segs,n,sizeof(*segs),segment_rank);
    size_t count=0,bytes=0,selected=0;
    for(size_t i=0;i<n;i++){
        size_t cost=segs[i].to-segs[i].from+!!selected;
        if(cost<=max_chars-count){segs[i].keep=true;count+=cost;bytes+=u.offsets[segs[i].to]-u.offsets[segs[i].from]+!!selected;selected++;}
    }
    if(n>1)qsort(segs,n,sizeof(*segs),segment_position);
    Vec covered={0},omitted={0};unsigned char *body=alloc(a,bytes+1,1);if(a->status!=MD_OK)return NULL;
    size_t pos=0,k=0;for(size_t i=0;i<n;i++)if(segs[i].keep){
        size_t l=segs[i].from,r=segs[i].to;if(pos<l)push(a,&omitted,TUP(a,uintv(a,pos),uintv(a,l)));pos=r;
        push(a,&covered,TUP(a,uintv(a,l),uintv(a,r)));if(k)body[k++]='\n';size_t m=u.offsets[r]-u.offsets[l];memcpy(body+k,u.bytes.data+u.offsets[l],m);k+=m;
    }if(pos<u.n)push(a,&omitted,TUP(a,uintv(a,pos),uintv(a,u.n)));
    const char *keys[]={"ID","要約","出典群","抽出範囲","未収録範囲","方式","契約署名"};
    return record(a,"minidora.統合駆動_v2.記憶.HDS圧縮記憶",7,keys,(V*[]){
        join_strings(a,string(a,"自動圧縮:"),"",get(a,doc,"ID")),k?stringt(a,(MdText){body,k}):string(a,"原資料参照が必要（収録可能な完全文なし）"),
        TUP(a,document_source(a,doc)),sequence(a,MD_TUPLE,covered),sequence(a,MD_TUPLE,omitted),string(a,"原文範囲付き抽出-v1"),
        sig(a,TUP(a,sequence(a,MD_TUPLE,words),uintv(a,max_chars)))});
}
MdStatus md_compress_document(V *doc,V *words,size_t max_chars,MdOwnedValue *out){
    if(!out)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    return own_value(a,compress_document(a,doc,vec(a,words),max_chars),out);
}
static V *compression_action(Arena *a,V *s,size_t threshold,size_t max_chars,bool execute0){
    Vec rec=group(a,s,"認識"),words=setunion(a,group(a,s,"目的"),(Vec){0}),docs=group(a,get(a,s,"記憶"),"正本"),expected={0},present={0},other={0};
    for(size_t i=0;i<rec.n;i++){add(a,&words,get(a,rec.items[i],"対象"));add(a,&words,get(a,rec.items[i],"関係"));}
    sort_strings(&words);
    for(size_t i=0;i<docs.n;i++)if(unicode_text(a,get(a,docs.items[i],"本文")).n>=threshold)push(a,&expected,compress_document(a,docs.items[i],words,max_chars));
    Vec cmp=group(a,get(a,s,"記憶"),"圧縮");for(size_t i=0;i<cmp.n;i++){
        const char *id=cstr(a,get(a,cmp.items[i],"ID"));if(a->status!=MD_OK)return NULL;
        push(a,!strncmp(id,"自動圧縮:",strlen("自動圧縮:"))?&present:&other,cmp.items[i]);
    }
    V *v=sequence(a,MD_TUPLE,expected);
    if(!execute0){
        if(equal(a,v,sequence(a,MD_TUPLE,present)))return nullv(a);
        return default_op(a,string(a,"内的/記憶圧縮"),sig(a,TUP(a,memory_signature(a,get(a,s,"記憶")),v)),"記憶圧縮");
    }
    for(size_t i=0;i<expected.n;i++)push(a,&other,expected.items[i]);
    V *result=replace(a,default_result(a,"成立"),"記憶更新",replace(a,get(a,s,"記憶"),"圧縮",sequence(a,MD_TUPLE,other)));
    return replace(a,result,"理由",TUP(a,string(a,"原資料を保持した抽出圧縮。未収録範囲を明示し、圧縮物を確定証拠にしない")));
}
MdStatus md_compression_action(V *s,size_t threshold,size_t max_chars,bool execute0,MdOwnedValue *out){
    if(!out||!threshold||max_chars<32||max_chars>1000000)return MD_INVALID;
    *out=(MdOwnedValue){0};Arena *a=new_arena();if(!a)return MD_NOMEM;
    return own_value(a,compression_action(a,s,threshold,max_chars,execute0),out);
}
