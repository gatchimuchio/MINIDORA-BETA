/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_story.h"
static bool pref(const char*s,const char*t){return !strncmp(s,t,strlen(t));}
static bool exact_number(const char*s,size_t*x){
 if(!*s)return false;
 size_t n=0;
 for(;*s;s++){if(!isdigit((unsigned char)*s)||n>1000)return false;n=n*10+(unsigned)(*s-'0');}
 *x=n;return true;
}
void js_free(JsPlan*p){for(size_t i=0;i<JS_FIELD_COUNT;i++)free(p->v[i]);*p=(JsPlan){0};}
static char*clip(const char*a,const char*b){
 char*t=chat_slice(a,(size_t)(b-a));if(!t)return NULL;
 char*s=chat_trim(t);free(t);return s;
}
bool js_parse(const char*input,JsPlan*p){
 *p=(JsPlan){0};if(!input||strlen(input)>CHAT_DOCUMENT_MAX)return true;
 static const struct {const char*word;JsMode mode;size_t scenes;} forms[]={
  {"次の設定で短編小説",JS_PROSE,5},{"次の設定で長編小説",JS_PROSE,9},{"次の設定で連作小説",JS_PROSE,9},
  {"次の設定で掌編小説",JS_PROSE,3},{"次の設定で創作物語",JS_PROSE,5},{"次の設定で物語",JS_PROSE,5},
  {"次の設定で対話劇",JS_SCRIPT,5},{"次の設定で脚本",JS_SCRIPT,5},{"次の設定で創作日記",JS_DIARY,5},
  {"次の設定で寓話",JS_FABLE,5},{"次の設定で童話",JS_FABLE,5}
 };
 const char*src=input;while(isspace((unsigned char)*src))src++;
 for(size_t i=0;i<sizeof forms/sizeof*forms;i++){
  if(!pref(src,forms[i].word))continue;
  const char*s=src+strlen(forms[i].word);static const char*const suffix[]={"を書いてください","を作成してください","を書いて","を作って","を執筆して","を生成して",NULL};
  bool found=false;for(size_t j=0;suffix[j];j++)if(pref(s,suffix[j])){s+=strlen(suffix[j]);found=true;break;}
  if(!found)continue;
  if(pref(s,"。"))s+=3;
  while(*s==' '||*s=='\t')s++;
  if(pref(s,"："))s+=3;else if(*s==':')s++;else if(*s!='\r'&&*s!='\n')continue;
  while(isspace((unsigned char)*s))s++;
  p->recognized=true;p->mode=forms[i].mode;p->scenes=forms[i].scenes;p->source=s;
  JtUnits units={0};if(!jt_split(s,true,&units))return false;
  if(units.unbalanced||units.overflow||!units.n||units.n>16)return true;
  bool seen[JS_FIELD_COUNT+5]={0};
  static const char*const labels[]={"題名","主題","主人公","協力者","対立者","舞台","時期","目的","障害","象徴","ジャンル","視点","結末","場面数","展開番号"};
  for(size_t k=0;k<units.n;k++){
   JtUnit u=units.unit[k];const char*z=u.a;size_t w=0;
   for(;z<u.b;z++)if(*z==':'||pref(z,"：")){w=*z==':'?1:3;break;}
   if(!w)return true;
   char*key=clip(u.a,z),*v=clip(z+w,u.b);if(!key||!v){free(key);free(v);return false;}
   size_t l=0;while(l<sizeof labels/sizeof*labels&&strcmp(key,labels[l]))l++;free(key);
   if(l>=sizeof labels/sizeof*labels||seen[l]||!*v||strlen(v)>480||strpbrk(v,"\r\n")){free(v);return true;}
   seen[l]=true;
   if(l<JS_FIELD_COUNT){p->v[l]=v;continue;}
   bool ok=true;
   switch(l-JS_FIELD_COUNT){
    case 0:p->g=js_genre(v);ok=p->g!=NULL;break;
    case 1:if(!strcmp(v,"一人称"))p->voice=JS_FIRST;else if(!strcmp(v,"三人称"))p->voice=JS_THIRD;else ok=false;break;
    case 2:if(!strcmp(v,"解決")||!strcmp(v,"幸福"))p->end=JS_GOOD;else if(!strcmp(v,"余韻")||!strcmp(v,"未解決"))p->end=JS_OPEN;else if(!strcmp(v,"苦い結末"))p->end=JS_BITTER;else ok=false;break;
    case 3:ok=exact_number(v,&p->scenes)&&p->scenes>=3&&p->scenes<=12;break;
    case 4:ok=exact_number(v,&p->variant)&&p->variant<32;break;
   }
   free(v);if(!ok)return true;
  }
  if(!p->v[JS_THEME]&&!p->v[JS_GOAL])return true;
  if(!p->g)p->g=js_genre(p->mode==JS_FABLE?"童話":"日常");
  /* The two first-person formats cannot obey a third-person demand. */
  if((p->mode==JS_DIARY&&p->voice==JS_THIRD)||(p->mode==JS_SCRIPT&&p->voice!=JS_NORMAL))return true;
  p->valid=true;return true;
 }
 return true;
}
bool js_fill(JsPlan*p){
 static const char*const defaults[JS_FIELD_COUNT]={"小さな変化","変化","澪","紬","事情を知る人","ある町","ある日","新しい手がかりを見つける","予定がうまく進まないこと","古いノート"};
 for(size_t i=0;i<JS_FIELD_COUNT;i++)if(!p->v[i]){
  p->v[i]=chat_dup(i==JS_THEME&&p->v[JS_GOAL]?p->v[JS_GOAL]:defaults[i]);if(!p->v[i])return false;
 }
 return true;
}
