/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_gen_private.h"
/* Adapt a strict sequence of output-only instructions to the existing
 * independent predicate contract. Unknown directives remain in the source
 * and cannot become topic words or an assertion of full compliance. */
static bool exact(const char*s,const char*aliases){return ug_has_alias(s,aliases);}
static bool apply_range(OutRange *r,size_t min,size_t max){
 if(!r->active)*r=(OutRange){min,max,true};
 else{if(min>r->min)r->min=min;if(max<r->max)r->max=max;}
 return r->min<=r->max;
}
static bool count_clause(const char *s,UgControls*c,bool *known){
 const char *p=s;bool scoped=false;
 if(ug_take_alias(&p,"each question must contain|each question should contain|each title must contain|each item must contain|each line must contain|each answer must contain|each must contain"))scoped=true;
 else if(!ug_take_alias(&p,"use|write|include|contain|the total should be|the total must be|keep it to|limit the response to"))return true;
 size_t low=0,high=SIZE_MAX,n=0,bytes=0;
 unsigned mode=0;
 if(ug_take_alias(&p,"at least|no fewer than|no less than"))mode=1;
 else if(ug_take_alias(&p,"at most|no more than|up to"))mode=2;
 else if(ug_take_alias(&p,"fewer than|less than"))mode=3;
 else if(ug_take_alias(&p,"more than"))mode=4;
 else ug_take_alias(&p,"exactly");
 if(!ug_parse_count(p,UG_EN,&n,&bytes))return true;
 p+=bytes;while(*p==' ')p++;
 switch(mode){case 0:low=high=n;break;case 1:low=n;break;case 2:high=n;break;case 3:if(!n)return true;high=n-1;break;case 4:low=n+1;break;default:return true;}
 int unit=-1;
 if(exact(p,"words|word"))unit=OUT_WORDS;
 else if(exact(p,"characters|character"))unit=OUT_CHARACTERS;
 else if(exact(p,"letters|letter"))unit=OUT_LETTERS;
 else if(exact(p,"questions|question|titles|title|items|item|entries|entry|ideas|idea"))unit=OUT_ITEMS;
 else if(exact(p,"lines|line"))unit=OUT_LINES;
 else if(exact(p,"bullet points|bullet point|bullets"))unit=OUT_BULLETS;
 else if(exact(p,"paragraphs|paragraph"))unit=OUT_PARAGRAPHS;
 else if(exact(p,"sentences|sentence"))unit=OUT_SENTENCES;
 if(unit<0)return true;
 *known=true;c->out.handled=true;
 if(scoped){
  if(c->out.rule_count>=OUT_RULE_MAX){c->out.contradictory=true;return true;}
  c->out.rules[c->out.rule_count++]=(OutRule){OS_LINE,OM_UNIT,unit,NULL,{low,high,true}};
  c->line_each=true;
 }else if(!apply_range(&c->out.range[unit],low,high))c->out.contradictory=true;
 return true;
}
static void only_kind(UgControls *c,UgOnly kind){
 if(c->only!=UG_ONLY_NONE&&c->only!=kind)c->out.contradictory=true;
 c->only=kind;
}
static bool control_clause(const char *input,UgControls*c,bool *known){
 *known=false;char *s=ug_clean(input);if(!s)return false;
 if(exact(s,"put each question on its own line|put each item on its own line|put each title on its own line|write each question on a separate line|write each item on a separate line|use one question per line|one question per line|one title per line|one item per line|place each on a separate line|each on a new line|chaque question sur une ligne|una pregunta por línea|uma pergunta por linha|una domanda per riga|по одному вопросу на строку|每行一个问题|一項目ずつ改行して|各質問を別の行に書いて")){c->line_each=true;*known=true;}
 else if(exact(s,"do not number the questions|do not number the items|no numbering|without numbering|do not use numbering|without bullet points|no bullet points or numbering|use plain lines|plain text only|sin numeración|sans numérotation|без нумерации|不要编号|番号を付けないで")){c->plain=true;*known=true;}
 else if(exact(s,"only give the answers|just the answers")){only_kind(c,UG_ONLY_ANSWERS);*known=true;}
 else if(exact(s,"only give the questions|just the questions|uniquement les questions")){only_kind(c,UG_ONLY_QUESTIONS);*known=true;}
 else if(exact(s,"only give the titles|just the titles|solo los títulos|标题即可|タイトルのみ")){only_kind(c,UG_ONLY_TITLES);*known=true;}
 else if(exact(s,"no introduction|no headings|no explanation|do not include an introduction|do not include an explanation|just the list")){*known=true;}
 else if(exact(s,"write in uppercase|use uppercase|use only uppercase letters|all uppercase|en mayúsculas|en majuscules|全部大写|大文字で書いて")){c->out.uppercase=c->out.handled=true;*known=true;}
 else if(exact(s,"write in lowercase|use lowercase|use only lowercase letters|all lowercase|en minúsculas|en minuscules|全部小写|小文字で書いて")){c->out.lowercase=c->out.handled=true;*known=true;}
 else if(exact(s,"use bullet points|make it a bulleted list|use a bulleted list|use bullets|use a bullet list|con viñetas|sous forme de liste à puces|箇条書きで")){c->out.bullets=c->out.handled=true;*known=true;}
 else if(exact(s,"use a numbered list|number each item|number the questions|number the titles|numera las preguntas|numérotez les questions|番号を付けて")){c->out.numbered=c->out.handled=true;*known=true;}
 else if(exact(s,"do not use commas|no commas|without commas|sin comas|sans virgules|逗号を使わないで")){c->out.no_comma=c->out.handled=true;*known=true;}
 else if(!count_clause(s,c,known)){free(s);return false;}
 if(c->out.lowercase&&c->out.uppercase)c->out.contradictory=true;
 if(c->plain&&(c->out.numbered||c->out.bullets))c->out.contradictory=true;
 free(s);return true;
}
bool ug_conditions(const char *input,char **base,UgControls *controls){
 *base=NULL;memset(controls,0,sizeof *controls);
 const char *end=input+strlen(input),*split=NULL,*s=input;
 /* A period-space boundary after the outer request opens a sequence of
  * output commands only when every subsequent complete clause is recognized.
  * Quoted source and quoted topic strings do not introduce directives. */
 bool quote=false;
 for(;s<end;s++){
  if(*s=='"')quote=!quote;
  if(!quote&&*s=='.'&&s+1<end&&isspace((unsigned char)s[1])){split=s;break;}
  if(!quote&&!strncmp(s,"。",3)&&s+3<end){split=s;break;}
 }
 if(!split)return true;
 const char *p=split+(*split=='.'?1:3);
 while(isspace((unsigned char)*p))p++;
 while(*p){
  const char *z=p;
  while(*z&&*z!='.'&&strncmp(z,"。",3))z++;
  char *clause=chat_slice(p,(size_t)(z-p));if(!clause){ug_controls_free(controls);return false;}
  bool known=false,ok=control_clause(clause,controls,&known);free(clause);
  if(!ok||!known){ug_controls_free(controls);return ok;}
  controls->recognized=true;
  p=*z?z+(*z=='.'?1:3):z;
  while(isspace((unsigned char)*p))p++;
 }
 if(controls->recognized){*base=chat_slice(input,(size_t)(split-input));if(!*base){ug_controls_free(controls);return false;}}
 return true;
}
void ug_controls_free(UgControls *p){contract_free(&p->out);memset(p,0,sizeof *p);}
