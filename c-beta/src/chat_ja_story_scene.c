/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_story.h"
static const char*speaker(const JsPlan*p){return p->voice==JS_FIRST?"私":p->v[JS_HERO];}
static bool say(ChatBuf*b,const char*s,const char*w){return cb_fmt(b,"%sは言った。\n「%s」\n",s,w);}
static bool opening(const JsPlan*p,ChatBuf*b){
 const char*h=speaker(p);return cb_fmt(b,"%s。%sでは、%s。\n%sは%sを手にしていた。そこには%sについての短い書き付けがあった。\n「%s」。それが今日の目標だった。\n%sが現れ、%sの隣に並んだ。\n",p->v[JS_TIME],p->v[JS_PLACE],p->g->landscape,h,p->v[JS_OBJECT],p->v[JS_THEME],p->v[JS_GOAL],p->v[JS_FRIEND],h);
}
static bool discovery(const JsPlan*p,ChatBuf*b){
 const char*h=speaker(p);return cb_fmt(b,"%sは、%sをいつもとは違う向きから眺めた。%s。\n%sに目を向けると、気づいたことを話した。\n",h,p->v[JS_OBJECT],p->g->clue,p->v[JS_FRIEND])&&
  say(b,p->v[JS_FRIEND],"決めつけないで、もう一度確かめよう。");
}
static bool collision(const JsPlan*p,ChatBuf*b){
 return cb_fmt(b,"ところが、%s。\n%sは%sに直面した。\n%sには別の事情があった。大切にしているものを失うことを恐れていたのだ。\n",p->g->turn,speaker(p),p->v[JS_OBSTACLE],p->v[JS_RIVAL])&&say(b,p->v[JS_RIVAL],"このまま進むことには賛成できない。");
}
static bool reflection(const JsPlan*p,ChatBuf*b,size_t k){
 const char*h=speaker(p);switch((p->variant+k)%4){
  case 0:return cb_fmt(b,"%sは足を止めた。%sを読み返す。\n何を守るべきかと、何を手段にするかは別だった。\n%sは分かったことを一つずつ書き出した。\n",h,p->v[JS_OBJECT],h);
  case 1:return cb_fmt(b,"周囲が静かになった時、%sは%sの言葉を思い返した。\n話を聞く前と後では、同じ景色が違って見える。\nまだ分からないことを残したまま、次に必要なことだけを選んだ。\n",h,p->v[JS_FRIEND]);
  case 2:return cb_fmt(b,"%sは%sに問いかけた。\n「何が変われば、先へ進めると思う？」\n二人はすぐに答えを出さなかった。条件の違いを確かめるうちに、小さな手がかりが見えてきた。\n",h,p->v[JS_RIVAL]);
  default:return cb_fmt(b,"%sのそばで、%sは短い話し合いを始めた。\n%sの意味を、今までよりも具体的に考えた。誰のために、何を残すのか。\n",p->v[JS_OBJECT],h,p->v[JS_THEME]);
 }
}
static bool action(const JsPlan*p,ChatBuf*b,size_t k){
 return cb_fmt(b,"%sは%s。\n%sもできることを引き受けた。\n",speaker(p),p->g->response,p->v[JS_FRIEND])&&reflection(p,b,k);
}
static bool close_scene(const JsPlan*p,ChatBuf*b){
 const char*h=speaker(p);
 if(p->end==JS_GOOD)return cb_fmt(b,"やがて、%s。\n%sは目的に向けて重ねてきた行動を思い返した。%sとも、違いを抱えたまま話し合うことができた。\n%sのそばに、%sは今日の日付と新しい一行を加えた。\n%sは静かに残った。\n",p->g->resolution,h,p->v[JS_RIVAL],p->v[JS_OBJECT],h,p->g->memory);
 if(p->end==JS_OPEN)return cb_fmt(b,"最後の問いに、まだ答えはなかった。\n%sは%sをしまい、%sに明日また会おうと伝えた。\n%sについて考える時間は続く。先へ向かう小さな手がかりだけが残った。\n",h,p->v[JS_OBJECT],p->v[JS_FRIEND],p->v[JS_THEME]);
 return cb_fmt(b,"すべてを元に戻すことはできなかった。\n%sは失われた時間を惜しみ、%sにそのままの結果を伝えた。\n%sを手放さず、叶わなかった目的も記録に残すことにした。\n%sだけが、静けさの中に残った。\n",h,p->v[JS_FRIEND],p->v[JS_OBJECT],p->g->memory);
}
bool js_scene(const JsPlan*p,size_t k,ChatBuf*b){
 if(k==0)return opening(p,b);
 if(k+1==p->scenes)return close_scene(p,b);
 if(p->scenes==3)return collision(p,b)&&action(p,b,k);
 if(k==1)return discovery(p,b);
 if(k==p->scenes/2)return collision(p,b);
 if(k+2==p->scenes)return action(p,b,k);
 return reflection(p,b,k);
}
