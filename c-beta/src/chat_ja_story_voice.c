/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_story.h"
bool js_dialogue(const JsPlan*p,size_t k,ChatBuf*b){
 const char*h=p->v[JS_HERO],*f=p->v[JS_FRIEND],*r=p->v[JS_RIVAL];
 if(k==0)return cb_fmt(b,"（%s、%s。%s。）\n%s：「%sについて考えたい。今日の目標は%sだ。」\n%s：「一緒に考えよう。%sを持って行こう。」\n",p->v[JS_TIME],p->v[JS_PLACE],p->g->landscape,h,p->v[JS_THEME],p->v[JS_GOAL],f,p->v[JS_OBJECT]);
 if(k+1==p->scenes){
  const char*end=p->end==JS_GOOD?p->g->resolution:p->end==JS_OPEN?"結論は出なかったが、次の手がかりは残った":"目的を果たせず、考えることが残った";
  return cb_fmt(b,"（%s。）\n%s：「今日のことを忘れないようにしよう。」\n%s：「そうだね。変わったことも、まだ変わらないことも。」\n（%s。）\n",end,h,f,p->g->memory);
 }
 if(k==p->scenes/2)return cb_fmt(b,"（%s。）\n%s：「%sが気になっている。」\n%s：「事情を聞かないまま決めてほしくない。」\n%s：「条件を確かめよう。誰のために、何を変えるのか。」\n",p->g->turn,h,p->v[JS_OBSTACLE],r,f);
 if(k+2==p->scenes)return cb_fmt(b,"%s：「違う手段を試してみよう。」\n（%sは%s。）\n%s：「できたことから確かめるよ。」\n",h,h,p->g->response,f);
 if(k%2)return cb_fmt(b,"（%s。）\n%s：「この変化に気づいた？」\n%s：「見えたものを分けて考えよう。」\n",p->g->clue,h,f);
 return cb_fmt(b,"%s：「%sにも、まだ分からない事情がある。」\n%s：「では、急いで判断しないようにしよう。」\n",f,r,h);
}
bool js_journal(const JsPlan*p,size_t k,ChatBuf*b){
 if(k==0)return cb_fmt(b,"%s、%s。\n%s。今日は%sについて考えることにした。目標は「%s」。\n%sを持ち、%sと会った。\n",p->v[JS_TIME],p->v[JS_PLACE],p->g->landscape,p->v[JS_THEME],p->v[JS_GOAL],p->v[JS_OBJECT],p->v[JS_FRIEND]);
 if(k+1==p->scenes){
  if(p->end==JS_GOOD)return cb_fmt(b,"%s。少し前へ進めた。\n今日のことを%sに書いておく。\n",p->g->resolution,p->v[JS_OBJECT]);
  return cb_fmt(b,"まだ答えはない。%sへの思いと、今の状態を%sにそのまま書く。\n",p->v[JS_THEME],p->v[JS_OBJECT]);
 }
 if(k==p->scenes/2)return cb_fmt(b,"%s。%sは思っていた以上に大きな問題だった。\n%sにも事情がある。自分から見えるものが全てではないと気づいた。\n",p->g->turn,p->v[JS_OBSTACLE],p->v[JS_RIVAL]);
 if(k+2==p->scenes)return cb_fmt(b,"私は%s。\n%sも力を貸してくれた。\n",p->g->response,p->v[JS_FRIEND]);
 return cb_fmt(b,"%s。\n観察したことを%sに残した。\n",p->g->clue,p->v[JS_OBJECT]);
}
