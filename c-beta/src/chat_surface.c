/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
/* Render only adopted values or explicitly competing values. Formatting is
 * independent of the knowledge provider and cannot establish a recognition. */
static const char *tr(bool en,const char *ja,const char *eng){return en?eng:ja;}
static bool cell(ChatBuf *b,const char *s){
    for(;*s;s++){if(*s=='|')cb_add(b,"\\|");else if(*s=='\n'||*s=='\r')cb_add(b," ");else cb_addn(b,s,1);}
    return !b->failed;
}
static bool origins(ChatBuf *b,const MdDecisionItem *it){
    for(size_t i=0;i<it->origin_count;i++){if(i)cb_add(b,"; ");cb_add(b,it->origins[i]);}return !b->failed;
}
static bool values(ChatBuf *b,const Knowledge *k,const SemFrame *f,const MdDecisionItem *it,bool en){
    if(it->kind==MD_DECISION_UNKNOWN)return cb_add(b,tr(en,"確認できる根拠がありません。","I don't have sufficient evidence."));
    if(it->kind==MD_DECISION_CONFLICT)cb_add(b,tr(en,"根拠が競合しています。候補: ","Conflicting evidence; candidates: "));
    for(size_t j=0;j<it->value_count;j++){
        if(j)cb_add(b," / ");
        cb_add(b,chat_equal(f->relation,"is_a")?kb_label(k,"entity",it->values[j],en):it->values[j]);
    }return !b->failed;
}
static bool verification(ChatBuf *b,const Knowledge *k,const SemFrame *f,const MdDecisionItem *it,bool en){
    if(it->kind!=MD_DECISION_CONFIRMED||it->value_count!=1)return values(b,k,f,it,en);
    bool equal=chat_equal(kb_alias(k,"entity",it->values[0]),kb_alias(k,"entity",f->expected));
    if(!f->negative&&equal)cb_add(b,tr(en,"はい。提示された値は根拠と一致します。","Yes. The proposed value matches the evidence."));
    else if(f->negative&&equal)cb_add(b,tr(en,"否定の提示とは一致しません。","The proposed negation does not match the evidence."));
    else if(f->negative)cb_add(b,tr(en,"提示された値とは異なる値が確認されています。","The recorded value differs from the proposed value."));
    else cb_add(b,tr(en,"提示された値とは一致しません。","The proposed value does not match the recorded value."));
    cb_fmt(b,"%s%s",tr(en," 確認値: "," Recorded value: "),it->values[0]);return !b->failed;
}
bool sem_render(ChatBuf *b,const Knowledge *k,const SemPlan *p,const MdDecisionResult *d,const size_t *map){
    if(p->style==SEM_TABLE&&p->count)cb_add(b,tr(p->english,"| 対象 | 関係・条件 | 結果 | 根拠 |\n|---|---|---|---|\n","| Subject | Relation / condition | Result | Evidence |\n|---|---|---|---|\n"));
    for(size_t i=0;i<p->count;i++){
        const SemFrame *f=&p->frames[i];const MdDecisionItem *it=&d->items[map[i]];
        const char *s=kb_label(k,"entity",f->subject,p->english),*r=kb_label(k,"relation",f->relation,p->english);
        ChatBuf val={0},source={0};
        if(f->op==SEM_VERIFY)verification(&val,k,f,it,p->english);else values(&val,k,f,it,p->english);
        origins(&source,it);char *v=cb_take(&val),*o=cb_take(&source);
        if(!v||!o){free(v);free(o);return false;}
        if(p->style==SEM_TABLE){
            cb_add(b,"| ");cell(b,s);cb_add(b," | ");cell(b,r);
            if(f->expected){cb_add(b," = ");cell(b,f->expected);}
            cb_add(b," | ");cell(b,v);cb_add(b," | ");cell(b,o);cb_add(b," |\n");
        }else{
            if(i)cb_add(b,"\n");
            if(p->style==SEM_BULLETS)cb_add(b,"- ");
            if(f->op==SEM_REVERSE)cb_fmt(b,tr(p->english,"%sが%sである%s（確認できた範囲）: ","%s = %s, matching %s (known records only): "),r,f->expected,s);
            else if(f->op==SEM_VERIFY)cb_fmt(b,tr(p->english,"%sの%sについて: ","%s / %s: "),s,r);
            else if(p->style==SEM_BRIEF&&p->count==1){}
            else if(p->style==SEM_BULLETS||p->style==SEM_BRIEF||p->count>1||p->english)cb_fmt(b,"%s / %s: ",s,r);
            else if(chat_equal(f->relation,"definition"))cb_fmt(b,"%sとは、",s);
            else if(it->kind==MD_DECISION_CONFIRMED)cb_fmt(b,"%sの%sは、",s,r);
            else cb_fmt(b,"%sの%s: ",s,r);
            cb_add(b,v);
            if(!p->english&&it->kind==MD_DECISION_CONFIRMED&&f->op==SEM_LOOKUP&&p->style==SEM_PROSE&&p->count==1&&!chat_equal(f->relation,"definition")&&!chat_contains(v,"。")&&!chat_contains(v,"\n"))cb_add(b,"です。");
            if(*o)cb_fmt(b,tr(p->english,"\n根拠: %s","\nEvidence: %s"),o);
        }free(v);free(o);
    }
    if(p->ambiguous){if(p->count)cb_add(b,"\n");cb_add(b,tr(p->english,"一部または全部の対象・関係を一意に解釈できません。対象を明示してください。","Some or all requested references are ambiguous or exceed the supported scope; please specify the target."));}
    return !b->failed;
}
