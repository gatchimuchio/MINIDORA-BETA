/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
void explain_free(ExplainPlan *p){for(size_t i=0;i<p->count;i++){free(p->subject[i]);free(p->relation[i]);}*p=(ExplainPlan){0};}
static bool contains(const char *s,const char *const *w,size_t n){for(size_t i=0;i<n;i++)if(chat_contains(s,w[i]))return true;return false;}
static bool add(ExplainPlan *p,const char *subject,const char *relation){
    for(size_t i=0;i<p->count;i++)if(chat_equal(p->subject[i],subject)&&chat_equal(p->relation[i],relation))return true;
    if(p->count>=8)return true;
    char *s=chat_dup(subject),*r=chat_dup(relation);if(!s||!r){free(s);free(r);return false;}
    p->subject[p->count]=s;p->relation[p->count++]=r;return true;
}
static bool property(const Knowledge *k,const char *s,const char *r){for(size_t i=0;i<k->count;i++)if(chat_equal(k->facts[i].subject,s)&&chat_equal(k->facts[i].relation,r))return true;return false;}
bool explain_plan(const Knowledge *k,const SemFocus *focus,const char *input,ExplainPlan *p){
    *p=(ExplainPlan){0};p->english=chat_is_english(input);
    const char *const triggers[]={"解説して","詳しく説明","わかりやすく説明","分かりやすく説明","初心者向け","小学生向け","仕組みを説明","どういう仕組み","詳しく教えて","もう少し詳しく","explain ","explain how","describe how","in detail","beginner","plain language","詳しく解説"};
    if(!contains(input,triggers,sizeof(triggers)/sizeof(*triggers)))return true;
    /* A request for translation or a different text artifact is not an
       explanation of a world concept. */
    if(chat_contains(input,"英訳")||chat_contains(input,"和訳")||chat_contains(input,"翻訳")||chat_contains(input,"メール")||chat_contains(input,"物語")||chat_contains(input,"translate"))return true;
    char *subjects[4]={0};size_t n=kb_entities(k,input,subjects,4);
    if(!n&&focus->active_valid&&focus->active<focus->count){subjects[0]=chat_dup(focus->subjects[focus->active]);if(!subjects[0])return false;n=1;}
    if(!n)return true;
    p->handled=true;
    const char *const brief[]={"簡潔","短く","brief","concise"};
    const char *const accessible[]={"初心者","小学生","わかりやすく","分かりやすく","beginner","plain language"};
    const char *const compare[]={"比較","違い","compare","difference"};
    const char *const bullet[]={"箇条書き","bullet"};
    p->brief=contains(input,brief,4);p->accessible=contains(input,accessible,6);p->compare=contains(input,compare,4);p->bullet=contains(input,bullet,2);
    const char *requested=kb_relation(k,input);
    /* Build coordinates from the actual data schema. A requested but
       unavailable property remains a required coordinate, never substituted. */
    bool ok=true;
    for(size_t i=0;i<n&&ok;i++)ok=add(p,subjects[i],"definition");
    if(requested&&!chat_equal(requested,"definition"))for(size_t i=0;i<n&&ok;i++)ok=add(p,subjects[i],requested);
    const char *const examples[]={"例を","具体例","example"};if(contains(input,examples,3))for(size_t i=0;i<n&&ok;i++)ok=add(p,subjects[i],"example");
    static const char *const order[]={"principle","input","output","use","cause","is_a","unit","formula","composition","location","period"};
    size_t cap=p->brief?4:8;
    for(size_t j=0;j<sizeof(order)/sizeof(*order)&&p->count<cap&&ok;j++){
        /* In a focused explanation retain mechanism-related context only. */
        if(requested&&chat_equal(requested,"cause")&&!chat_equal(order[j],"cause")&&!chat_equal(order[j],"principle"))continue;
        if(requested&&chat_equal(requested,"unit")&&!chat_equal(order[j],"unit")&&!chat_equal(order[j],"formula"))continue;
        if(requested&&chat_equal(requested,"use")&&!chat_equal(order[j],"use")&&!chat_equal(order[j],"principle"))continue;
        for(size_t i=0;i<n&&p->count<cap&&ok;i++)if(property(k,subjects[i],order[j]))ok=add(p,subjects[i],order[j]);
    }
    /* Data-defined properties need no new code branch. */
    if(!requested&&!p->brief)for(size_t i=0;i<n&&p->count<cap&&ok;i++){
        char *props[64]={0};kb_properties(k,subjects[i],props,64);
        for(size_t j=0;j<64;j++){if(props[j]&&p->count<cap&&!chat_contains(props[j],"_en")&&!chat_equal(props[j],"memory"))ok=ok&&add(p,subjects[i],props[j]);free(props[j]);}
    }
    for(size_t i=0;i<n;i++)free(subjects[i]);
    if(!ok)explain_free(p);
    return ok;
}
static const char *const ja_roles[][2]={{"principle","仕組みの中心は"},{"input","入力は"},{"output","出力は"},{"use","用途は"},{"cause","原因は"},{"is_a","分類上は"},{"unit","単位は"},{"formula","式で表すと"},{"composition","構成は"},{"location","所在地は"},{"period","時期は"},{"example","具体例は"}};
static const char *ja_role(const Knowledge *k,const char *r,ChatBuf *scratch){
    for(size_t i=0;i<sizeof(ja_roles)/sizeof(*ja_roles);i++)if(chat_equal(ja_roles[i][0],r))return ja_roles[i][1];
    cb_fmt(scratch,"%sは",kb_label(k,"relation",r,false));return scratch->s;
}
bool explain_render(ChatBuf *b,const Knowledge *k,const ExplainPlan *p,const MdDecisionResult *d){
    const char *origins[64];size_t origin_count=0;
    /* Group by subject instead of reading a scattered coordinate list. */
    const char *done[8];size_t dn=0;
    for(size_t i=0;i<p->count;i++){
        bool seen=false;for(size_t z=0;z<dn;z++)if(chat_equal(done[z],p->subject[i]))seen=true;
        if(seen)continue;
        done[dn++]=p->subject[i];
        if(dn>1)cb_add(b,"\n\n");
        const char *subject=kb_label(k,"entity",p->subject[i],p->english);
        if(p->bullet)cb_fmt(b,"%s\n",subject);
        bool first=true;
        for(size_t j=0;j<p->count;j++)if(chat_equal(p->subject[i],p->subject[j])){
            const MdDecisionItem *it=&d->items[j];const char *r=p->relation[j];
            if(p->bullet)cb_add(b,"- ");else if(!first&&p->accessible)cb_add(b,"\n");else if(!first&&p->english)cb_add(b," ");
            if(it->kind==MD_DECISION_CONFIRMED&&it->value_count){
                const char *v=it->values[0];if(chat_equal(r,"is_a"))v=kb_label(k,"entity",v,p->english);
                if(chat_equal(r,"definition"))cb_fmt(b,p->english?"%s: %s":"%sは、%s",subject,v);
                else if(p->english)cb_fmt(b,"%s: %s",kb_label(k,"relation",r,true),v);
                else{ChatBuf scratch={0};const char *lead=ja_role(k,r,&scratch);cb_fmt(b,"%s%s",lead?lead:r,v);free(scratch.s);}
                if(p->english){if(!*v||v[strlen(v)-1]!='.')cb_add(b,".");}
                else if(strlen(v)<3||strcmp(v+strlen(v)-3,"。"))cb_add(b,chat_equal(r,"definition")?"。":"です。");
            }else{
                cb_fmt(b,p->english?"%s: ":"%sについては、",kb_label(k,"relation",r,p->english));
                if(it->kind==MD_DECISION_CONFLICT){cb_add(b,p->english?"conflicting evidence: ":"根拠が競合しています: ");for(size_t z=0;z<it->value_count;z++){if(z)cb_add(b," / ");cb_add(b,it->values[z]);}}
                else cb_add(b,p->english?"insufficient evidence.":"確認できる根拠がありません。");
            }
            for(size_t z=0;z<it->origin_count;z++){bool already=false;for(size_t t=0;t<origin_count;t++)if(chat_equal(origins[t],it->origins[z]))already=true;if(!already&&origin_count<64)origins[origin_count++]=it->origins[z];}
            if(p->bullet)cb_add(b,"\n");
            first=false;
        }
    }
    if(p->compare){
        for(size_t i=0;i<p->count;i++)for(size_t j=i+1;j<p->count;j++)if(!chat_equal(p->subject[i],p->subject[j])&&chat_equal(p->relation[i],p->relation[j])&&!chat_equal(p->relation[i],"definition")&&d->items[i].kind==MD_DECISION_CONFIRMED&&d->items[j].kind==MD_DECISION_CONFIRMED&&d->items[i].value_count&&d->items[j].value_count){
            cb_fmt(b,p->english?"\n%s is %s.":"\n%sについては%s。",kb_label(k,"relation",p->relation[i],p->english),chat_equal(d->items[i].values[0],d->items[j].values[0])?(p->english?"the same":"同じです"):(p->english?"different":"異なります"));
        }
    }
    if(origin_count){cb_add(b,p->english?"\nEvidence: ":"\n根拠: ");for(size_t i=0;i<origin_count;i++){if(i)cb_add(b,"; ");cb_add(b,origins[i]);}}
    return !b->failed;
}
