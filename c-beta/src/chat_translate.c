/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
/* Bilingual realization of parsed relation questions. This is not a
 * dictionary substitution over raw text and does not claim unrestricted MT. */
static bool at(const char *s,const char *p){while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;}
static bool label(const Knowledge *k,const char *kind,const char *raw,bool en,const char **out){
    const char *canonical=kb_alias(k,kind,raw);
    char tag[32];snprintf(tag,sizeof(tag),"%s-%s",kind,en?"en":"ja");
    for(size_t i=0;i<k->alias_count;i++)if(chat_equal(k->aliases[i].kind,tag)&&chat_equal(k->aliases[i].canonical,canonical)){*out=k->aliases[i].alias;return true;}
    return false;
}
bool sem_translate(const Knowledge *k,const SemFocus *focus,const char *input,bool *handled,Evidence *e){
    *handled=false;const char *s=NULL;bool en=false;
    const char *const to_en[]={"英訳:","英訳：","英語に訳して:","英語に訳して：","Translate to English:"};
    const char *const to_ja[]={"和訳:","和訳：","日本語に訳して:","日本語に訳して：","Translate to Japanese:"};
    for(size_t i=0;i<5;i++){
        if(at(input,to_en[i])){s=input+strlen(to_en[i]);en=true;break;}
        if(at(input,to_ja[i])){s=input+strlen(to_ja[i]);break;}
    }
    if(!s)return true;
    *handled=true;
    char *text=chat_trim(s);if(!text)return false;
    SemPlan p={0};bool ok=sem_parse(k,text,focus,&p);
    if(!ok||!p.handled||!p.count||p.ambiguous){sem_plan_free(&p);if(ok)ok=event_translate(k,text,en,e);free(text);return ok;}
    /* Only translate explicit relation questions, not arbitrary statements
       that happen to contain a recognized concept name. */
    bool question=chat_contains(text,"?")||chat_contains(text,"？")||chat_contains(text,"教えて")||chat_contains(text,"what ")||chat_contains(text,"which ");
    ChatBuf b={0};
    for(size_t i=0;i<p.count&&question;i++){
        const SemFrame *f=&p.frames[i];const char *subject=NULL,*relation=NULL,*expected=NULL;
        if(!label(k,"entity",f->subject,en,&subject)||!label(k,"relation",f->relation,en,&relation)||
            (f->expected&&!label(k,"entity",f->expected,en,&expected))){question=false;break;}
        if(i)cb_add(&b,"\n");
        if(en){
            if(f->op==SEM_REVERSE)cb_fmt(&b,"Which %s has %s as its %s?",subject,expected,relation);
            else if(f->op==SEM_VERIFY)cb_fmt(&b,"Is the %s of %s %s%s?",relation,subject,f->negative?"not ":"",expected);
            else if(chat_equal(f->relation,"definition"))cb_fmt(&b,"What is %s?",subject);
            else cb_fmt(&b,"What is the %s of %s?",relation,subject);
        }else{
            if(f->op==SEM_REVERSE)cb_fmt(&b,"%sが%sである%sは何ですか？",relation,expected,subject);
            else if(f->op==SEM_VERIFY)cb_fmt(&b,"%sの%sは%s%s？",subject,relation,expected,f->negative?"ではないですか":"ですか");
            else if(chat_equal(f->relation,"definition"))cb_fmt(&b,"%sとは何ですか？",subject);
            else cb_fmt(&b,"%sの%sは何ですか？",subject,relation);
        }
    }
    if(question){char *v=cb_take(&b);ok=v&&evidence_add(e,v,"明示意味座標と対訳語彙からの質問文生成",text,"relation-translation-v1");free(v);}
    else{free(b.s);ok=event_translate(k,text,en,e);}
    sem_plan_free(&p);free(text);return ok;
}
