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
/* A numeric output constraint owns a scope, a measurement and a closed
 * interval. Language adapters project into that one canonical relation. */
typedef struct {
 UgLocale locale;const char *command,*minimum,*maximum,*less,*more,*exactly,*between,*and_word;
 const char *units[OUT_UNITS];
} CountGrammar;
static const CountGrammar count_grammar[]={
 {UG_EN,"use|write|include|contain|the total should be|the total must be|keep it to|limit the response to",
 "at least|no fewer than|no less than","at most|no more than|up to","fewer than|less than","more than","exactly","between","and",
 {[OUT_WORDS]="words|word",[OUT_CHARACTERS]="characters|character",[OUT_LETTERS]="letters|letter",
 [OUT_ITEMS]="questions|question|titles|title|items|item|entries|entry|ideas|idea",
 [OUT_LINES]="lines|line",[OUT_BULLETS]="bullet points|bullet point|bullets",[OUT_PARAGRAPHS]="paragraphs|paragraph",
 [OUT_SENTENCES]="sentences|sentence",[OUT_NUMBERED]="numbered items|numbered entries",[OUT_DIGITS]="digits|digit",
 [OUT_HIGHLIGHTS]="highlighted sections|highlighted section",[OUT_PLACEHOLDERS]="placeholders|placeholder"}},
 {UG_FR,"utilisez|utilise|écrivez|écris|incluez|inclus","au moins","au plus","moins de","plus de","exactement","entre","et",
 {[OUT_WORDS]="mots|mot",[OUT_CHARACTERS]="caractères|caractère",[OUT_LETTERS]="lettres|lettre",[OUT_LINES]="lignes|ligne",
 [OUT_ITEMS]="éléments|élément|questions|question|titres|titre",[OUT_PARAGRAPHS]="paragraphes|paragraphe",
 [OUT_SENTENCES]="phrases|phrase",[OUT_BULLETS]="puces|puce"}},
 {UG_ES,"usa|use|escribe|escriba|incluye|incluya","al menos|como mínimo","como máximo|a lo sumo","menos de","más de","exactamente","entre","y",
 {[OUT_WORDS]="palabras|palabra",[OUT_CHARACTERS]="caracteres|carácter",[OUT_LETTERS]="letras|letra",[OUT_LINES]="líneas|línea",
 [OUT_ITEMS]="elementos|elemento|preguntas|pregunta|títulos|título",[OUT_PARAGRAPHS]="párrafos|párrafo",
 [OUT_SENTENCES]="oraciones|oración|frases|frase",[OUT_BULLETS]="viñetas|viñeta"}},
 {UG_PT,"use|utilize|escreva|inclua","pelo menos|no mínimo","no máximo","menos de","mais de","exatamente","entre","e",
 {[OUT_WORDS]="palavras|palavra",[OUT_CHARACTERS]="caracteres|caractere",[OUT_LETTERS]="letras|letra",[OUT_LINES]="linhas|linha",
 [OUT_ITEMS]="itens|item|perguntas|pergunta|títulos|título",[OUT_PARAGRAPHS]="parágrafos|parágrafo",
 [OUT_SENTENCES]="frases|frase",[OUT_BULLETS]="marcadores|marcador"}},
 {UG_IT,"usa|utilizza|scrivi|includi","almeno","al massimo","meno di","più di","esattamente","tra","e",
 {[OUT_WORDS]="parole|parola",[OUT_CHARACTERS]="caratteri|carattere",[OUT_LETTERS]="lettere|lettera",[OUT_LINES]="righe|riga",
 [OUT_ITEMS]="elementi|elemento|domande|domanda|titoli|titolo",[OUT_PARAGRAPHS]="paragrafi|paragrafo",
 [OUT_SENTENCES]="frasi|frase",[OUT_BULLETS]="punti elenco"}},
 {UG_RU,"используй|используйте|напиши|напишите|включи|включите","не менее|как минимум","не более|максимум","меньше","больше","ровно","от","до",
 {[OUT_WORDS]="слов|слова|слово",[OUT_CHARACTERS]="символов|символа|символ",[OUT_LETTERS]="букв|буквы|буква",
 [OUT_LINES]="строк|строки|строка",[OUT_ITEMS]="элементов|элемента|вопросов|вопроса|заголовков",
 [OUT_PARAGRAPHS]="абзацев|абзаца|абзац",[OUT_SENTENCES]="предложений|предложения|предложение"}},
 {UG_ZH,"使用|写出|写|包含","至少","至多|最多","少于","多于","恰好|正好","介于","和",
 {[OUT_WORDS]="个词|个单词",[OUT_CHARACTERS]="个字符|字",[OUT_LINES]="行",[OUT_ITEMS]="项|个问题|个标题",
 [OUT_PARAGRAPHS]="段|个段落",[OUT_SENTENCES]="句|个句子"}}
};
/* Output size, unlike collection cardinality, is not limited to 128.
 * Reject overflow rather than silently clipping an explicit requirement. */
static bool output_count(const char **at,UgLocale locale,size_t *n){
 const char *p=*at,*end=p+strlen(p),*q=p;size_t v=0;
 while(q<end){
  const char *next=q;uint32_t c=chat_uc_next(&next,end);unsigned digit;
  if(c>='0'&&c<='9')digit=c-'0';
  else if(c>=0xff10&&c<=0xff19)digit=c-0xff10;
  else if(c>=0x966&&c<=0x96f)digit=c-0x966;
  else break;
  if(v>(UG_MAX_OUTPUT-digit)/10u)return false;
  v=v*10u+digit;q=next;
 }
 if(q==p){size_t used=0;if(!ug_parse_count(p,locale,&v,&used))return false;q=p+used;}
 while(*q==' '||*q=='\t')q++;
 *at=q;*n=v;return true;
}
static bool count_clause(const char *s,UgControls*c,bool *known){
 /* Scope is independent of language and unit. Each locale maps its
    explicit quantified subject to the same canonical output scope.
    Do not treat a per-line condition as a global count. */
 static const char*const scopes[UG_LOCALES][3]={
  [UG_EN]={
   "each question must contain|each question should contain|each title must contain|each item must contain|each line must contain|each answer must contain|each must contain|each line should contain|each item should contain|every line must contain|every line should contain|each line must have|each title must have",
   "each sentence must contain|each sentence should contain|every sentence must contain|each sentence must have",
   "each paragraph must contain|each paragraph should contain|every paragraph must contain|each paragraph must have"},
  [UG_FR]={
   "chaque ligne doit contenir|chaque titre doit contenir|chaque question doit contenir|chaque élément doit contenir|chaque ligne doit avoir",
   "chaque phrase doit contenir|chaque phrase doit avoir",
   "chaque paragraphe doit contenir|chaque paragraphe doit avoir"},
  [UG_ES]={
   "cada línea debe contener|cada título debe contener|cada pregunta debe contener|cada elemento debe contener|cada línea debe tener",
   "cada oración debe contener|cada frase debe contener|cada oración debe tener",
   "cada párrafo debe contener|cada párrafo debe tener"},
  [UG_PT]={
   "cada linha deve conter|cada título deve conter|cada pergunta deve conter|cada item deve conter|cada linha deve ter",
   "cada frase deve conter|cada frase deve ter",
   "cada parágrafo deve conter|cada parágrafo deve ter"},
  [UG_IT]={
   "ogni riga deve contenere|ogni titolo deve contenere|ogni domanda deve contenere|ogni elemento deve contenere|ogni riga deve avere",
   "ogni frase deve contenere|ogni frase deve avere",
   "ogni paragrafo deve contenere|ogni paragrafo deve avere"},
  [UG_RU]={
   "каждая строка должна содержать|каждый заголовок должен содержать|каждый вопрос должен содержать|каждый элемент должен содержать",
   "каждое предложение должно содержать",
   "каждый абзац должен содержать"},
  [UG_ZH]={
   "每行必须包含|每个标题必须包含|每个问题必须包含|每行应包含",
   "每句话必须包含|每句必须包含|每句应包含",
   "每段必须包含|每个段落必须包含|每段应包含"}
 };
 static const OutScope scope_type[]={OS_LINE,OS_SENTENCE,OS_PARAGRAPH};
 for(size_t i=0;i<sizeof count_grammar/sizeof *count_grammar;i++){
  const CountGrammar*g=&count_grammar[i];const char*p=s;OutScope scope=OS_ALL;
  for(size_t j=0;j<sizeof scope_type/sizeof *scope_type;j++){
   const char*alias=scopes[g->locale][j];
   if(alias&&ug_take_alias(&p,alias)){scope=scope_type[j];break;}
  }
  if(scope==OS_ALL&&!ug_take_alias(&p,g->command))continue;
  size_t low=0,high=SIZE_MAX,n=0;unsigned mode=0;
  if(ug_take_alias(&p,g->minimum))mode=1;
  else if(ug_take_alias(&p,g->maximum))mode=2;
  else if(ug_take_alias(&p,g->less))mode=3;
  else if(ug_take_alias(&p,g->more))mode=4;
  else if(ug_take_alias(&p,g->between))mode=5;
  else ug_take_alias(&p,g->exactly);
  if(!output_count(&p,g->locale,&n))continue;
  switch(mode){
   case 0:low=high=n;break;case 1:low=n;break;case 2:high=n;break;
   case 3:if(!n){low=1;high=0;}else high=n-1;break;
   case 4:low=n+1;break;
   case 5:low=n;if(!ug_take_alias(&p,g->and_word)||!output_count(&p,g->locale,&high))continue;break;
   default:continue;
  }
  int unit=-1;for(int j=0;j<OUT_UNITS;j++)if(g->units[j]&&exact(p,g->units[j])){unit=j;break;}
  if(unit<0)continue;
  *known=true;c->out.handled=true;
  if(low>high){c->out.contradictory=true;return true;}
  if(scope!=OS_ALL){
   bool combined=false;
   for(size_t k=0;k<c->out.rule_count;k++){
    OutRule*r=&c->out.rules[k];
    if(r->scope!=scope||r->measure!=OM_UNIT||r->unit!=unit||r->literal)continue;
    if(!apply_range(&r->range,low,high))c->out.contradictory=true;
    combined=true;break;
   }
   if(!combined){
    if(c->out.rule_count>=OUT_RULE_MAX){c->out.contradictory=true;return true;}
    c->out.rules[c->out.rule_count++]=(OutRule){scope,OM_UNIT,unit,NULL,{low,high,true}};
   }
   if(scope==OS_LINE)c->line_each=true;
  }else if(!apply_range(&c->out.range[unit],low,high))c->out.contradictory=true;
  return true;
 }
 return true;
}
static void only_kind(UgControls *c,UgOnly kind){
 if(c->only!=UG_ONLY_NONE&&c->only!=kind)c->out.contradictory=true;
 c->only=kind;
}
/* Reuse the established complete predicate grammar for literal and scoped
 * directives. The outer writing request is already bound; no prior answer,
 * draft, external action or unknown suffix can be adopted here. */
static bool shared_clause(const char*s,UgControls*c,bool*known){
 OutContract parsed={0};
 if(!contract_controls(s,&parsed))return false;
 bool predicate=parsed.rule_count||parsed.prefix||parsed.suffix||parsed.json||parsed.quoted||
  parsed.no_comma||parsed.bullets||parsed.numbered||parsed.uppercase||parsed.lowercase;
 for(size_t j=0;j<OUT_UNITS;j++)predicate|=parsed.range[j].active;
 if(!parsed.handled||parsed.unparsed_constraint||parsed.owner||parsed.request||parsed.additive||
    parsed.reset||parsed.deictic||!predicate){contract_free(&parsed);return true;}
 for(size_t j=0;j<parsed.rule_count;j++)if(parsed.rules[j].scope==OS_LINE)c->line_each=true;
 bool ok=contract_intersect(&c->out,&parsed);contract_free(&parsed);
 if(ok)*known=true;
 return ok;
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
 if(!*known&&!shared_clause(s,c,known)){free(s);return false;}
 if(c->out.lowercase&&c->out.uppercase)c->out.contradictory=true;
 if(c->plain&&(c->out.numbered||c->out.bullets))c->out.contradictory=true;
 free(s);return true;
}
/* Delimit only unquoted directives. A conjunction may itself be part of
 * a complete interval expression or an opaque topic: try a complete clause
 * before considering any split. All suffix clauses must be consumed. */
static const char *next_separator(const char *begin,const char *p,size_t *width){
 static const char *const opens[]={"\"","'","“","‘","«","「","『","\x60"};
 static const char *const closes[]={"\"","'","”","’","»","」","』","\x60"};
 static const char *const separators[]={" and then "," and "," et "," y "," e "," и "," puis "," luego ",";","；","\n","。","、そして","，然后","，并且"};
 const char *close=NULL;
 for(;*p;){
  if(close){size_t n=strlen(close);if(!strncmp(p,close,n)){p+=n;close=NULL;}else p++;continue;}
  bool opening=false;
  for(size_t i=0;i<sizeof opens/sizeof *opens;i++){
   size_t n=strlen(opens[i]);
   if(!strncmp(p,opens[i],n)&&!(i==1&&p>begin&&isalnum((unsigned char)p[-1]))){
    close=closes[i];p+=n;opening=true;break;
   }
  }
  if(opening)continue;
  if(*p=='.'&&isspace((unsigned char)p[1])){*width=1;return p;}
  for(size_t i=0;i<sizeof separators/sizeof *separators;i++){
   size_t n=strlen(separators[i]);if(!strncmp(p,separators[i],n)){*width=n;return p;}
  }
  p++;
 }
 return NULL;
}
static bool parse_piece(const char *p,size_t n,UgControls *c,bool *known){
 char *s=chat_slice(p,n);if(!s)return false;
 bool ok=control_clause(s,c,known);free(s);return ok;
}
static bool copy_controls(const UgControls*c,UgControls*out){
 *out=*c;out->out=(OutContract){0};
 return contract_clone(&c->out,&out->out);
}
static void adopt_controls(UgControls*c,UgControls*trial){
 ug_controls_free(c);*c=*trial;*trial=(UgControls){0};
}
static bool control_sequence(const char *p,UgControls *c,bool *known,unsigned depth,size_t *budget){
 *known=false;while(isspace((unsigned char)*p))p++;
 if(!*p||depth>=24||!*budget)return true;
 --*budget;
 /* Lexical rules have owned allocations. Each alternative owns a deep
  * snapshot, so a failed conjunction never leaks or mutates another route. */
 UgControls trial={0};bool one=false;
 if(!copy_controls(c,&trial))return false;
 if(!parse_piece(p,strlen(p),&trial,&one)){ug_controls_free(&trial);return false;}
 if(one){adopt_controls(c,&trial);*known=true;return true;}
 ug_controls_free(&trial);
 size_t w=0;const char *a=p;
 while(*a&&*budget){
  const char *z=next_separator(p,a,&w);if(!z)break;
  --*budget;one=false;
  if(!copy_controls(c,&trial))return false;
  if(!parse_piece(p,(size_t)(z-p),&trial,&one)){ug_controls_free(&trial);return false;}
  if(one){
   bool rest=false;
   if(!control_sequence(z+w,&trial,&rest,depth+1,budget)){ug_controls_free(&trial);return false;}
   if(rest){adopt_controls(c,&trial);*known=true;return true;}
  }
  ug_controls_free(&trial);a=z+w;
 }
 return true;
}
bool ug_conditions(const char *input,char **base,UgControls *controls){
 *base=NULL;memset(controls,0,sizeof *controls);
 size_t width=0,budget=192;const char *a=input;
 while(*a&&budget){
  const char *z=next_separator(input,a,&width);if(!z)break;
  --budget;
  char *head=chat_slice(input,(size_t)(z-input));if(!head)return false;
  UgWriting w={0};bool ok=ug_writing_parse(head,&w),owned=w.recognized&&w.valid;ug_writing_free(&w);
  if(!ok){free(head);return false;}
  if(owned){
   UgControls candidate={0};bool known=false;
   ok=control_sequence(z+width,&candidate,&known,0,&budget);
   if(!ok){free(head);ug_controls_free(&candidate);return false;}
   if(known){candidate.recognized=true;*controls=candidate;*base=head;return true;}
   ug_controls_free(&candidate);
  }
  free(head);a=z+width;
 }
 return true;
}
void ug_controls_free(UgControls *p){contract_free(&p->out);memset(p,0,sizeof *p);}
