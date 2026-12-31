/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_read_private.h"

typedef bool (*Parse)(const Knowledge*,JaReadSpan,bool,JaReadFrame*);
static Parse parser(JaReadKind kind){
    switch(kind){case JR_EVENT:return jr_event_parse;case JR_NOMINAL:return jr_nominal_parse;case JR_EXISTENCE:return jr_exist_parse;}
    return NULL;
}
static bool japan(JaReadSpan q){
    for(size_t i=0;i<q.n;){
        uint32_t c;size_t n;
        if(!jr_codepoint(q,i,&c,&n))return false;
        if((c>=0x3040&&c<=0x30ff)||(c>=0x3400&&c<=0x9fff))return true;
        i+=n;
    }
    return false;
}
static bool compatible(const JaReadFrame*q,const JaReadFrame*f){
    if(q->kind!=f->kind||strcmp(q->predicate,f->predicate)||q->aspect!=f->aspect||
       (q->tense!=EV_UNSPEC&&q->tense!=f->tense)||!jr_eq(q->attribute,f->attribute))return false;
    for(int i=0;i<JR_ROLE_COUNT;i++)if(q->role[i].n&&!jr_eq(q->role[i],f->role[i]))return false;
    if(q->ask>=0&&q->ask<JR_ROLE_COUNT&&!f->role[q->ask].n)return false;
    return true;
}
static bool exact_coordinate(const JaReadFrame*a,const JaReadFrame*b){
    if(a->kind!=b->kind||strcmp(a->predicate,b->predicate)||a->tense!=b->tense||
        a->aspect!=b->aspect||!jr_eq(a->attribute,b->attribute))return false;
    for(int r=0;r<JR_ROLE_COUNT;r++)if(!jr_eq(a->role[r],b->role[r]))return false;
    return true;
}
static bool extra_bound(const JaReadFrame*q,const JaReadFrame*f){
    for(int r=0;r<JR_ROLE_COUNT;r++)if(r!=q->ask&&f->role[r].n&&!q->role[r].n)return true;
    return false;
}
static bool emit(Evidence*out,JaReadSpan v,JaReadSpan proof,JaReadKind kind){
    const char*family=kind==JR_EVENT?"提示資料（日本語の主体・作用・格・相・時制）":
        kind==JR_NOMINAL?"提示資料（日本語の所有格・属性・命題時制）":"提示資料（日本語の領域・存在・対象・数量）";
    char *value=chat_slice(v.s,v.n),*source=chat_slice(proof.s,proof.n);
    if(!value||!source){free(value);free(source);return false;}
    bool ok=evidence_add(out,value,family,source,"ja-coordinate-provider-v1");
    free(value);free(source);return ok;
}
/* 優先順位は事実の優先順位ではなく、質問構造の排他判定。
   存在の「ある」を照合するときは行為の格へ転用しない。 */
static bool select_query(const Knowledge*k,const char*q,JaReadFrame*frame){
    if(!q||!*q||!japan(jr_cspan(q)))return false;
    JaReadSpan s=jr_cspan(q);
    if(jr_exist_parse(k,s,true,frame))return true;
    if(jr_nominal_parse(k,s,true,frame))return true;
    return jr_event_parse(k,s,true,frame);
}
bool reading_ja_coordinates_scope(const Knowledge*k,const char*q){
    JaReadFrame f={0};return select_query(k,q,&f);
}

/* 全関連原文を検査してから単一候補を公開。別の出来事や
   異なる日時の明示否定を、直前の肯定命題の反証にしない。 */
static bool project_selected(const Knowledge*k,const char*body,const JaReadFrame*q,Evidence*out,bool*polar,bool*contrary){
    *polar=false;*contrary=false;
    if(!body||!*body||out->n)return true;
    Parse fparse=parser(q->kind);if(!fparse)return true;
    JaReadFrame *related=NULL;size_t count=0,capacity=0;
    JaReadScanner sc={body,0,false};JaReadSpan sentence;bool ok=true;
    while(jr_next_clause(&sc,&sentence)){
        JaReadFrame f={0};
        if(!fparse(k,sentence,false,&f)||!compatible(q,&f))continue;
        f.proof=sentence;
        if(count==512){sc.incomplete=true;break;}
        if(count==capacity){
            size_t cap=capacity?capacity*2:16;
            JaReadFrame *r=realloc(related,cap*sizeof*related);
            if(!r){ok=false;break;}
            related=r;capacity=cap;
        }
        related[count++]=f;
    }
    JaReadSpan picked={0},proof={0};bool have=false,conflict=false;
    if(ok&&!sc.incomplete){
        for(size_t i=0;i<count&&!conflict;i++){
            const JaReadFrame*f=related+i;
            bool opposed=false;
            for(size_t j=0;j<count;j++)if(related[j].negative!=f->negative&&exact_coordinate(f,related+j)){opposed=true;break;}
            if(opposed){conflict=true;break;}
            JaReadSpan value={0};
            if(q->ask==JR_POLAR){
                /* 部分条件での非発生から、条件なしの非発生は導かない。 */
                if(f->negative&&extra_bound(q,f))continue;
                value=jr_cspan(q->negative==f->negative?"一致":"反証");
            }else{
                if(q->negative!=f->negative)continue;
                if(f->negative&&extra_bound(q,f))continue;
                if(q->ask>=0&&q->ask<JR_ROLE_COUNT)value=f->role[q->ask];
            }
            if(!value.n)continue;
            if(have&&!jr_eq(picked,value))conflict=true;
            else if(!have){have=true;picked=value;proof=f->proof;}
        }
        if(have&&!conflict){ok=emit(out,picked,proof,q->kind);if(ok)*polar=q->ask==JR_POLAR;}
        if(conflict)*contrary=true;
    }
    free(related);
    return ok;
}
bool reading_ja_coordinates_status(const Knowledge*k,const char*body,const char*q,Evidence*out,bool*polar,bool*recognized,bool*contrary){
    *recognized=false;*contrary=false;*polar=false;
    JaReadFrame f={0};
    if(!select_query(k,q,&f))return true;
    *recognized=true;
    return project_selected(k,body,&f,out,polar,contrary);
}
bool jr_project(const Knowledge*k,const char*body,const char*q,Evidence*out,bool*polar,JaReadKind kind){
    *polar=false;
    JaReadFrame f={0};bool conflict=false;
    if(!select_query(k,q,&f)||f.kind!=kind)return true;
    return project_selected(k,body,&f,out,polar,&conflict);
}
bool reading_ja_event_coordinates(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){
    (void)i;return jr_project(k,b,q,e,p,JR_EVENT);
}
bool reading_ja_nominal_coordinates(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){
    (void)i;return jr_project(k,b,q,e,p,JR_NOMINAL);
}
bool reading_ja_existential_coordinates(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){
    (void)i;return jr_project(k,b,q,e,p,JR_EXISTENCE);
}
