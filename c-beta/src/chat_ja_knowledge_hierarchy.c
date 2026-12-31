/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_knowledge.h"

/* Only an explicit is-a edge belongs to classification closure. Other
 * relationships, composition, usage and lexical co-occurrence never do. */
static bool class_fact(const Fact*f){return chat_equal(f->relation,"分類");}
static bool path_in(const JaKNames*n,const char*name,size_t*idx){
    for(size_t i=0;i<n->n;i++)if(chat_equal(n->name[i],name)){*idx=i;return true;}
    return false;
}
bool jak_class_path(const Knowledge*k,const char*s,const char*t,JaKPath*out){
    *out=(JaKPath){0};if(chat_equal(s,t))return true;
    JaKNames visited={0};size_t parent[JA_K_LIST]={0};const Fact*edge[JA_K_LIST]={0};
    jak_names_add(&visited,s);
    for(size_t i=0;i<visited.n;i++){
        for(size_t j=0;j<k->count;j++){
            const Fact*f=&k->facts[j];if(!class_fact(f)||!chat_equal(f->subject,visited.name[i]))continue;
            const char *v=kb_alias(k,"entity",f->value);
            size_t old=0;if(path_in(&visited,v,&old))continue;
            size_t n=visited.n;jak_names_add(&visited,v);
            if(visited.overflow){out->overflow=true;return true;}
            parent[n]=i;edge[n]=f;
            if(chat_equal(v,t)){
                while(n&&out->n<JA_K_LIST){out->edge[out->n++]=edge[n];n=parent[n];}
                for(size_t a=0,b=out->n-1;a<b;a++,b--){const Fact*tmp=out->edge[a];out->edge[a]=out->edge[b];out->edge[b]=tmp;}
                return true;
            }
        }
    }
    return true;
}
static bool path_render(const Knowledge*k,const JaKPlan*p,ChatBuf*b,ChatBuf*proof,bool*complete){
    JaKPath path;if(!jak_class_path(k,p->subject[0],p->subject[1],&path))return false;
    if(path.overflow||!path.n)return true;
    if(!cb_fmt(b,"登録された分類経路：%s",p->subject[0]))return false;
    for(size_t i=0;i<path.n;i++){
        const Fact*f=path.edge[i];
        if(!cb_fmt(b," → %s",f->value)||!jak_proof_fact(proof,f->subject,f->relation,f->value,f->origin,f->document))return false;
    }
    if(!cb_add(b,"。\n各矢印は明示された分類関係であり、逆向きの所属は推定しない。"))return false;
    *complete=true;return true;
}
static bool hierarchy_list(const Knowledge*k,const JaKPlan*p,ChatBuf*b,ChatBuf*proof,bool*complete){
    JaKNames seen={0};jak_names_add(&seen,p->subject[0]);
    bool parent=p->kind==JA_K_PARENTS,transitive=p->kind==JA_K_DESCENDANTS;
    size_t layers=transitive?JA_K_LIST:1;
    for(size_t i=0;i<seen.n&&i<layers;i++){
        for(size_t j=0;j<k->count;j++){
            const Fact*f=&k->facts[j];if(!class_fact(f))continue;
            const char *v=kb_alias(k,"entity",f->value);
            const char *from=parent?f->subject:v,*to=parent?v:f->subject;
            if(!chat_equal(from,seen.name[i]))continue;
            size_t old=0;if(path_in(&seen,to,&old))continue;
            jak_names_add(&seen,to);if(seen.overflow)return true;
            if(!jak_proof_fact(proof,f->subject,f->relation,f->value,f->origin,f->document))return false;
        }
    }
    if(!cb_fmt(b,"%sの%s（登録された分類関係のみ）\n",p->subject[0],
        parent?"直接上位概念":transitive?"下位概念":"直接下位概念"))return false;
    if(seen.n==1){
        if(!cb_add(b,"- 該当する登録関係なし。現実世界で存在しないことを意味しない。\n")||
           !cb_fmt(proof,"登録分類全域の明示辺照合。対象=%s。対象辺なし。\n",p->subject[0]))return false;
    }else for(size_t i=1;i<seen.n;i++)if(!cb_fmt(b,"- %s\n",seen.name[i]))return false;
    *complete=true;return true;
}
bool jak_hierarchy(const Knowledge*k,const JaKPlan*p,ChatBuf*b,ChatBuf*proof,bool*complete){
    *complete=false;
    return p->kind==JA_K_PATH?path_render(k,p,b,proof,complete):hierarchy_list(k,p,b,proof,complete);
}
