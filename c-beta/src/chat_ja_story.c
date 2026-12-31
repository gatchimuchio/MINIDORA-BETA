/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_story.h"
bool js_render(const JsPlan*p,ChatBuf*b){
 if(!cb_fmt(b,"# %s\n\n",p->v[JS_TITLE]))return false;
 for(size_t i=0;i<p->scenes;i++){
  if(!cb_fmt(b,"%s%zu%s\n\n",p->mode==JS_DIARY?"記録 ":"第",i+1,p->mode==JS_DIARY?"":"場面"))return false;
  bool ok=p->mode==JS_SCRIPT?js_dialogue(p,i,b):p->mode==JS_DIARY?js_journal(p,i,b):js_scene(p,i,b);
  if(!ok||!cb_add(b,"\n"))return false;
 }
 if(p->mode==JS_FABLE)return cb_fmt(b,"大切にしたいこと：%sを忘れず、手段と結果を確かめる。\n",p->v[JS_THEME]);
 return true;
}
bool ja_story_construct(const char*q,JsAnswer*a){
 JsPlan p={0};*a=(JsAnswer){0};
 if(!js_parse(q,&p)){js_free(&p);return false;}
 a->recognized=p.recognized;if(!p.valid){js_free(&p);return true;}
 ChatBuf b={0},proof={0};bool ok=js_fill(&p);
 if(ok)ok=js_render(&p,&b)&&cb_fmt(&proof,"創作（世界事実・利用者実績・外部操作への転用は禁止）／ジャンル=%s／場面=%zu／形式=%d／視点=%d／結末=%d／原文：\n%s",p.g->name,p.scenes,(int)p.mode,(int)p.voice,(int)p.end,p.source);
 if(ok){a->text=cb_take(&b);a->proof=cb_take(&proof);ok=a->text&&a->proof;a->complete=ok;}
 free(b.s);free(proof.s);js_free(&p);if(!ok)ja_story_free(a);return ok;
}
void ja_story_free(JsAnswer*a){free(a->text);free(a->proof);*a=(JsAnswer){0};}
