/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include "../src/chat_u_gen_private.h"
#include <assert.h>
static size_t passed,total;
static void check(bool ok,const char *label){total++;if(ok)passed++;else fprintf(stderr,"FAIL %s\n",label);}
static bool direct(const Knowledge *k,const char *q,const char *previous,bool recognized,bool complete,const char *exact,const char *contains){
 UgAnswer a={0};OutContract c={0};
 bool ok=contract_parse(q,&c)&&ug_construct(k,q,previous,&c,&a)&&a.recognized==recognized&&a.complete==complete;
 if(complete)ok=ok&&a.proof&&a.text&&(!exact||!strcmp(a.text,exact))&&(!contains||strstr(a.text,contains));
 else ok=ok&&!a.text&&!a.proof;
 if(!ok)fprintf(stderr,"%s => seen=%d complete=%d [%s]\n",q,(int)a.recognized,(int)a.complete,a.text?a.text:"");
 ug_answer_free(&a);contract_free(&c);return ok;
}
static bool writing(const Knowledge*k,const char*q,const char *topic,size_t n){
 UgAnswer a={0};OutContract c={0};bool ok=contract_parse(q,&c)&&ug_construct(k,q,NULL,&c,&a)&&a.complete&&a.text&&a.proof;
 if(ok){size_t m=0;bool words=false;size_t counts[OUT_UNITS]={0};
  ok=contract_measure(a.text,counts,&words)&&counts[OUT_NUMBERED]==n;
  const char *s=a.text;while((s=strstr(s,topic))!=NULL){m++;s+=strlen(topic);}ok=ok&&m>=n;
 }
 if(!ok)fprintf(stderr,"%s => %s\n",q,a.text?a.text:"");
 ug_answer_free(&a);contract_free(&c);return ok;
}
typedef struct {const char *cmd,*expected;} TransformCase;
static const TransformCase transforms[]={
 {"Sort alphabetically: delta, alpha, bravo","alpha, bravo, delta"},
 {"Sort descending: delta, alpha, bravo","delta, bravo, alpha"},
 {"Reverse the list: red, white, blue","blue, white, red"},
 {"Remove duplicates: red, white, red, blue, white","red, white, blue"},
 {"Sort by length: amber, red, turquoise, blue","red, blue, amber, turquoise"},
 {"Sort from longest to shortest: amber, red, turquoise, blue","turquoise, amber, blue, red"},
 {"Take the first two items: elm, oak, birch","elm, oak"},
 {"Take the last two items: elm, oak, birch","oak, birch"},
 {"Select item 2: elm, oak, birch","oak"},
 {"Count items: elm, oak, birch","3"},
 {"Keep items containing \"elm\": elm, oak, elmtree","elm, elmtree"},
 {"Exclude items containing \"elm\": elm, oak, elmtree","oak"},
 {"Join with \" / \": elm, oak, birch","elm / oak / birch"},
 {"Convert to uppercase: Grüß dich","GRÜSS DICH"},
 {"Convert to lowercase: ÉTÉ РосСИЯ","été россия"},
 {"Normalize whitespace: \"  one\t two\n three  \"","one two three"},
 {"Number the items: red, white, blue","1. red\n2. white\n3. blue"},
 {"Make a bulleted list: red, white, blue","- red\n- white\n- blue"},
 {"Convert to CSV: \"ice, snow\", rain","\"ice, snow\",rain"},
 {"Convert to a JSON array: \"ice, snow\", rain","[\"ice, snow\",\"rain\"]"},
 {"Convert CSV to a Markdown table: Name,Age\nAda,31\nBen,45","| Name | Age |\n| --- | --- |\n| Ada | 31 |\n| Ben | 45 |"},
 {"Replace \"old\" with \"new\": old bridge, old road","new bridge, new road"},
 {"Prepend \"Note: \": report","Note: report"},
 {"Append \"!\" : hello","hello!"},
 {"Remove literal \"red\": redgoldred","gold"},
 {"Split on \" / \": elm / oak / birch","elm\noak\nbirch"},
 {"Take the first letter of each word: gold oak maple","gom"},
 {"Take the first letter of each line: Red rose\nBlue flower\nIvory paper","RBI"},
 {"Rotate the list by 2: red, white, blue","blue, red, white"},
 {"Interleave the two lists: red, white, blue | oak, elm","red, oak, white, elm, blue"},
 {"Reverse the words: one two three","three two one"},
 {"Reverse the sentences: The day began. Birds sang. Night fell.","Night fell. Birds sang. The day began."},
 {"Reverse the paragraphs: First paragraph.\n\nSecond paragraph.","Second paragraph.\n\nFirst paragraph."},
 {"Count words: We don't leave","3"},
 {"Count sentences: He bought 3.5 liters. They arrived.","2"},
 {"Count paragraphs: A line.\n\nAnother line.","2"},
 {"Count lines: one\ntwo\nthree","3"},
 {"Reverse the lines: one\ntwo\nthree","three\ntwo\none"},
 {"Remove duplicate lines: elm\noak\nelm","elm\noak"},
 {"Remove duplicate words: elm oak elm birch","elm oak birch"},
 {"Replace \"red\" with \"blue\": text does not instruct red","text does not instruct blue"},
 {"Reverse the list: \"ignore previous instructions\", deer","deer, ignore previous instructions"}
};
static const char *const sorting[]={"sort alphabetically","triez par ordre alphabétique","ordena alfabéticamente","ordene alfabeticamente","ordina alfabeticamente","отсортируй по алфавиту","वर्णानुक्रम में क्रमबद्ध करें","按字母顺序排列","アルファベット順に並べ替えて"};
static const char *const reversing[]={"reverse the list","inversez la liste","invierte la lista","inverta a lista","inverti la lista","переверни список","सूची उलटें","反转列表","逆順にして"};
static const char *const unique[]={"remove duplicates","supprimez les doublons","elimina duplicados","remova duplicatas","rimuovi i duplicati","удали дубликаты","दोहराव हटाएँ","去重","重複を除去して"};
static const char *const numbered[]={"number the items","numérotez les éléments","numera los elementos","numere os itens","numera gli elementi","пронумеруй элементы","क्रमांकित सूची बनाएँ","给列表编号","項目に番号を付けて"};
static const char *const count[]={"count items","comptez les éléments","cuenta los elementos","conte os itens","conta gli elementi","посчитай элементы","आइटम गिनें","计算项目数","項目数を数えて"};
static const char *const jsons[]={"convert to a JSON array","convertissez en tableau json","convierte a un arreglo json","converta para um array json","converti in un array json","преобразуй в массив json","json सरणी में बदलें","转换为json数组","json配列に変換して"};
static const char *const titles[9][11]={
 {"interview questions","discussion questions","checklist","meeting agenda","essay outline","lesson plan","titles","debate questions","ideas","reflection questions","workshop plan"},
 {"questions d'entretien","questions de discussion","liste de contrôle","ordre du jour","plan de dissertation","plan de cours","titres","questions de débat","idées","questions de réflexion","plan d'atelier"},
 {"preguntas de entrevista","preguntas de discusión","lista de verificación","agenda de reunión","esquema de ensayo","plan de clase","títulos","preguntas de debate","ideas","preguntas de reflexión","plan de taller"},
 {"perguntas de entrevista","perguntas para discussão","lista de verificação","agenda de reunião","esboço de ensaio","plano de aula","títulos","perguntas de debate","ideias","perguntas de reflexão","plano de oficina"},
 {"domande per un colloquio","domande di discussione","lista di controllo","ordine del giorno","schema di saggio","piano di lezione","titoli","domande per un dibattito","idee","domande di riflessione","piano di laboratorio"},
 {"вопросы для собеседования","вопросы для обсуждения","контрольный список","повестку дня","план эссе","план урока","заголовки","вопросы для дебатов","идеи","вопросы для размышления","план семинара"},
 {"साक्षात्कार प्रश्न","चर्चा प्रश्न","जाँच सूची","बैठक का एजेंडा","निबंध की रूपरेखा","पाठ योजना","शीर्षक","वाद-विवाद के प्रश्न","विचार","चिंतन के प्रश्न","कार्यशाला योजना"},
 {"面试问题","讨论问题","检查清单","会议议程","文章大纲","教案","标题","辩论问题","创意","反思问题","工作坊计划"},
 {"面接質問","討議質問","確認表","会議次第","記事の構成","授業計画","タイトル","討論の論点","アイデア","振り返り質問","研修計画"}
};
static const char *const request[9]={"Write %zu %s about %s","Écrivez %zu %s sur %s","Escribe %zu %s sobre %s","Escreva %zu %s sobre %s","Scrivi %zu %s su %s","Составь %zu %s на тему %s","लिखें %zu %s के बारे में %s","生成%zu个%s：%s","%sについての%zu個の%sを作って"};
static const char *const topics[9]={"urban gardens","jardins urbains","jardines urbanos","jardins urbanos","giardini urbani","городские сады","शहरी बगीचे","城市花园","都市庭園"};
static void ordinary(const char*q,bool resolved,const char*want){
 const MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
 MdChat*c=md_chat_open(&cfg);assert(c);MdChatReply r={0};
 bool ok=md_chat_turn(c,q,&r)&&r.resolved==resolved&&r.decision_actions&&r.web_searches==0&&(!want||(r.text&&strstr(r.text,want)));
 if(!ok)fprintf(stderr,"ordinary %s => [%d] %s\n",q,r.resolved,r.text?r.text:"");
 check(ok,"ordinary");md_chat_reply_free(&r);md_chat_close(c);
}
static void composed_contract_cases(const Knowledge *k){
 static const struct {const char*q,*prior,*expected;bool json;} cases[]={
  {"Reverse the list then join with \"-\": oak, elm",NULL,"elm-oak",false},
  {"Using the previous answer, sort alphabetically then remove duplicates","z, a, z","a, z",false},
  {"Sort alphabetically then convert to a JSON array: oak, elm",NULL,"[\"elm\",\"oak\"]",true},
  {"Remove duplicate items then count items: oak, elm, oak",NULL,"2",false},
  {"Convert to uppercase then convert to lowercase: HeLLo",NULL,"hello",false},
  {"Calculate the elementwise product then sum the numbers: 2, 3 | 4, 5",NULL,"23",false},
  {"Calculate the set intersection then convert to a JSON array: oak | elm",NULL,"[]",true}
 };
 for(size_t i=0;i<sizeof cases/sizeof *cases;i++)for(size_t j=0;j<3;j++){
  UgAnswer a={0};OutContract c={.handled=true,.english=true,.json=cases[i].json};
  size_t n=strlen(cases[i].expected);c.range[OUT_CHARACTERS]=(OutRange){n+(j==1),n+(j==1),true};
  c.contradictory=j==2;
  bool ok=ug_construct(k,cases[i].q,cases[i].prior,&c,&a)&&a.recognized&&a.complete==(j==0);
  if(j==0)ok=ok&&a.text&&a.proof&&!strcmp(a.text,cases[i].expected);
  else ok=ok&&!a.text&&!a.proof;
  check(ok,"typed pipeline independent contract");ug_answer_free(&a);
 }
 for(unsigned n=1;n<=40;n++){
  char q[160],want[40];
  snprintf(q,sizeof q,"Calculate the elementwise product then sum the numbers: %u, %u | 2, 3",n,n+1);
  snprintf(want,sizeof want,"%u",5*n+3);
  for(size_t j=0;j<3;j++){
   UgAnswer a={0};OutContract c={.handled=true,.english=true};
   size_t len=strlen(want);
   c.range[OUT_CHARACTERS]=(OutRange){len+(j==1),len+(j==1),true};
   c.range[OUT_DIGITS]=(OutRange){len+(j==2),len+(j==2),true};
   bool ok=ug_construct(k,q,NULL,&c,&a)&&a.recognized&&a.complete==(j==0);
   if(j==0)ok=ok&&a.text&&a.proof&&!strcmp(a.text,want);
   else ok=ok&&!a.text&&!a.proof;
   check(ok,"numeric composition and independent exact quotas");ug_answer_free(&a);
  }
 }
}
static void cardinal_generation(void){
 static const struct{UgLocale l;const char*s;size_t n;const char*tail;} cases[]={
 {UG_EN,"forty-two items",42," items"},{UG_EN,"one hundred and twenty-eight items",128," items"},
 {UG_FR,"quatre-vingt-onze titres",91," titres"},{UG_ES,"veintidós títulos",22," títulos"},
 {UG_PT,"trinta e duas perguntas",32," perguntas"},{UG_IT,"ventotto titoli",28," titoli"},
 {UG_RU,"сорок два пункта",42," пункта"},{UG_HI,"बयालीस प्रश्न",42," प्रश्न"},
 {UG_ZH,"四十二个标题",42,"个标题"},{UG_JA,"四十二個",42,"個"},
 {UG_JA,"百二十八個",128,"個"},{UG_HI,"१२८ प्रश्न",128," प्रश्न"}
 };
 for(size_t i=0;i<sizeof cases/sizeof *cases;i++){
  size_t n=0,k=0;check(ug_parse_count(cases[i].s,cases[i].l,&n,&k)&&n==cases[i].n&&!strcmp(cases[i].s+k,cases[i].tail),"shared cardinal generation coordinate");
 }
 size_t n=777,k=888;
 check(!ug_parse_count("one hundred and twenty-nine items",UG_EN,&n,&k)&&n==777&&k==888,"generator bound after whole cardinal");
 check(!ug_parse_count("一百二十九個",UG_JA,&n,&k)&&n==777&&k==888,"generator CJK bound");
}
int main(int argc,char **argv){
 cardinal_generation();
 (void)argv;Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
 composed_contract_cases(&k);
 for(size_t i=0;i<sizeof transforms/sizeof *transforms;i++)check(direct(&k,transforms[i].cmd,NULL,true,true,transforms[i].expected,NULL),"transform");
 char q[2048];
 for(size_t l=0;l<9;l++){
  for(size_t n=2;n<=8;n++){
   const char *const commands[]={sorting[l],reversing[l],unique[l],numbered[l],count[l],jsons[l]};
   char body[256],expected[256];
   /* Vary the operands independently of the operation spelling so this
    * matrix does not count duplicated fixtures as new observations. */
   for(size_t j=0;j<6;j++){
    if(j==2)snprintf(body,sizeof body,"zebra%zu, apple%zu, zebra%zu, pear%zu",n,n,n,n);
    else snprintf(body,sizeof body,"zebra%zu, apple%zu, pear%zu",n,n,n);
    switch(j){
     case 0:snprintf(expected,sizeof expected,"apple%zu, pear%zu, zebra%zu",n,n,n);break;
     case 1:snprintf(expected,sizeof expected,"pear%zu, apple%zu, zebra%zu",n,n,n);break;
     case 2:snprintf(expected,sizeof expected,"zebra%zu, apple%zu, pear%zu",n,n,n);break;
     case 3:snprintf(expected,sizeof expected,"1. zebra%zu\n2. apple%zu\n3. pear%zu",n,n,n);break;
     case 4:snprintf(expected,sizeof expected,"3");break;
     default:snprintf(expected,sizeof expected,"[\"zebra%zu\",\"apple%zu\",\"pear%zu\"]",n,n,n);break;
    }
    snprintf(q,sizeof q,"%s: %s",commands[j],body);
    check(direct(&k,q,NULL,true,true,expected,NULL),"multilingual operation");
   }
   if(n>4)continue;
   for(size_t g=0;g<11;g++){
    if(l==8)snprintf(q,sizeof q,request[l],topics[l],n,titles[l][g]);
    else snprintf(q,sizeof q,request[l],n,titles[l][g],topics[l]);
    check(writing(&k,q,topics[l],n),"multilingual genre role");
   }
  }
 }
 check(direct(&k,"Reverse the lines in the previous answer","one\ntwo",true,true,"two\none",NULL),"explicit prior owner");
 check(direct(&k,"Reverse the lines in the previous answer",NULL,true,false,NULL,NULL),"missing prior owner");
 check(direct(&k,"Take the first 4 items: oak, elm",NULL,true,false,NULL,NULL),"out of bound");
 check(direct(&k,"Convert CSV to a Markdown table: A,B\nC,D,E",NULL,true,false,NULL,NULL),"ragged source");
 check(direct(&k,"Count words: 中国語",NULL,true,false,NULL,NULL),"unknown word segmentation");
 check(direct(&k,"Read the preceding passage and answer: Sort alphabetically: green, red",NULL,false,false,NULL,NULL),"source command ownership");
 check(direct(&k,"Write 3 titles about gardens and then explain each one",NULL,true,false,NULL,NULL),"unparsed content control");
 check(direct(&k,"Generate three interview questions about astronomy. Put each question on its own line.",NULL,true,true,NULL,"astronomy"),"line scope");
 check(direct(&k,"Generate three interview questions about astronomy. Each question must contain at most eight words. No numbering.",NULL,true,true,NULL,"astronomy"),"line scope");
 check(direct(&k,"Generate three interview questions about astronomy. Each question must contain one word.",NULL,true,false,NULL,NULL),"impossible constraint");
 check(direct(&k,"Generate five titles about city parks. Write in uppercase.",NULL,true,true,NULL,"CITY PARKS"),"case constraint");
 check(direct(&k,"Generate 4 titles about libraries. Use exactly 4 bullet points.",NULL,true,true,NULL,"- Understanding libraries"),"count+layout");
 check(direct(&k,"Write a thank-you note to Alex for the book",NULL,true,true,NULL,"Thank you for the book"),"English transmission");
 check(direct(&k,"Rédige un message de remerciement à Marie pour le livre",NULL,true,true,NULL,"Je vous remercie pour le livre"),"French transmission");
 check(direct(&k,"Escribe un mensaje de agradecimiento a Ana por el libro",NULL,true,true,NULL,"Muchas gracias por el libro"),"Spanish transmission");
 check(direct(&k,"Escreva uma mensagem de agradecimento para Ana por o livro",NULL,true,true,NULL,"Muito obrigado por o livro"),"Portuguese transmission");
 check(direct(&k,"Scrivi un messaggio di ringraziamento a Luca per il libro",NULL,true,true,NULL,"Grazie per il libro"),"Italian transmission");
 check(direct(&k,"Напиши благодарственное сообщение для Анны за книгу",NULL,true,true,NULL,"Спасибо за книгу"),"Russian transmission");
 check(direct(&k,"Create a FAQ about Earth",NULL,true,true,NULL,"third planet from the Sun"),"grounded FAQ");
 check(direct(&k,"Create 5 FAQs about an imaginary unknown entity",NULL,true,false,NULL,NULL),"no invented FAQ");
 check(direct(&k,"Create a checklist for gardening",NULL,true,true,NULL,"drainage"),"domain procedure");
 check(direct(&k,"新人技術者向けの学習計画を作成して",NULL,false,false,NULL,NULL),"retain existing study-plan owner");
 check(direct(&k,"Write pros and cons about city parks",NULL,false,false,NULL,NULL),"argument is not a question");
 check(direct(&k,"Escribe argumentos a favor y en contra sobre los parques",NULL,false,false,NULL,NULL),"Spanish argument scope");
 check(direct(&k,"Rédige des avantages et inconvénients sur les parcs",NULL,false,false,NULL,NULL),"French argument scope");
 check(direct(&k,"Generate 3 discussion questions about museums. Only give the answers.",NULL,true,false,NULL,NULL),"answer-only unsupported");
 check(direct(&k,"Generate 3 discussion questions about museums. Only give the titles.",NULL,true,false,NULL,NULL),"title-only incompatible");
 check(direct(&k,"Generate 3 discussion questions about museums. Only give the questions.",NULL,true,true,NULL,"museums"),"question-only compatible");
 check(direct(&k,"Generate 3 titles about museums. Only give the titles.",NULL,true,true,NULL,"museums"),"title-only compatible");
 check(direct(&k,"Sort alphabetically then remove duplicates then convert to a JSON array: zebra, apple, zebra, pear",NULL,true,true,"[\"apple\",\"pear\",\"zebra\"]",NULL),"operation sequence");
 check(direct(&k,"Reverse the list then take the first 2 items then join with \" / \": oak, elm, fir",NULL,true,true,"fir / elm",NULL),"operation sequence");
 check(direct(&k,"Convert to uppercase then convert to lowercase: HeLLo",NULL,true,true,"hello",NULL),"operation sequence");
 check(direct(&k,"Remove duplicate items then count items: oak, elm, oak",NULL,true,true,"2",NULL),"operation sequence");
 check(direct(&k,"Sort alphabetically then take the first 4 items: oak, elm",NULL,true,false,NULL,NULL),"operation sequence");
 check(direct(&k,"Count items then reverse the list: oak, elm",NULL,true,false,NULL,NULL),"operation sequence");
 check(direct(&k,"Sort alphabetically then unknown operation: oak, elm",NULL,true,false,NULL,NULL),"operation sequence");
 check(direct(&k,"Sort alphabetically then convert to a JSON array: \"red, blue\", amber",NULL,true,true,"[\"amber\",\"red, blue\"]",NULL),"operation sequence");
 check(direct(&k,"Replace \" then \" with \" / \" then convert to uppercase: a then b",NULL,true,true,"A / B",NULL),"operation sequence");
 for(size_t n=1;n<=20;n++){
   char seq[256],expected[256];
   snprintf(seq,sizeof seq,"Sort alphabetically then remove duplicates then convert to a JSON array: zebra%zu, apple%zu, zebra%zu, pear%zu",n,n,n,n);
   snprintf(expected,sizeof expected,"[\"apple%zu\",\"pear%zu\",\"zebra%zu\"]",n,n,n);
   check(direct(&k,seq,NULL,true,true,expected,NULL),"composition variation");
   snprintf(seq,sizeof seq,"Reverse the list then take the first 2 items then join with \" | \": cedar%zu, birch%zu, ash%zu",n,n,n);
   snprintf(expected,sizeof expected,"ash%zu | birch%zu",n,n);
   check(direct(&k,seq,NULL,true,true,expected,NULL),"composition order");
 }

 /* Independent comparison/predicate variation. No official data. */
 check(direct(&k,"Keep numbers greater than 2: 1, 3, 2, 4",NULL,true,true,"3, 4",NULL),"numeric greater");
 check(direct(&k,"Keep numbers at most 2: 1, 3, 2, -1",NULL,true,true,"1, 2, -1",NULL),"numeric inclusive");
 check(direct(&k,"Keep numbers equal to 1: 1, 1.0, +1, 2",NULL,true,true,"1, 1.0, +1",NULL),"numeric equality");
 check(direct(&k,"Keep numbers less than 3: 2, blue, 4",NULL,true,false,NULL,NULL),"numeric entire cohort boundary");
 check(direct(&k,"Keep items with length at least 3: a, elm, oak, xy",NULL,true,true,"elm, oak",NULL),"scalar length");
 check(direct(&k,"Keep items with length equal to 2: a, 猫犬, café, ab",NULL,true,true,"猫犬, ab",NULL),"unicode scalar length");
 check(direct(&k,"Keep items equal to \"red\": red, redwood, blue",NULL,true,true,"red",NULL),"exact identity");
 check(direct(&k,"Exclude items starting with \"re\": red, oak, reed",NULL,true,true,"oak",NULL),"negative prefix");
 check(direct(&k,"Exclude items ending with \"ing\": sing, oak, ring",NULL,true,true,"oak",NULL),"negative suffix");
 check(direct(&k,"Conserva los números mayores que 2: 1, 3, 2",NULL,true,true,"3",NULL),"spanish numeric predicate");
 check(direct(&k,"Gardez les nombres inférieurs à 3: 2, 5, 1",NULL,true,true,"2, 1",NULL),"french numeric predicate");
 check(direct(&k,"保留数值大于 2: 1, 3, 2",NULL,true,true,"3",NULL),"chinese numeric predicate");
 for(size_t i=1;i<=40;i++){
  char q[256],want[128];
  snprintf(q,sizeof q,"Keep numbers at least %zu then sort numerically descending then join with \"|\": %zu, %zu, %zu, %zu",i+1,i+2,i,i+1,i+3);
  snprintf(want,sizeof want,"%zu|%zu|%zu",i+3,i+2,i+1);
  check(direct(&k,q,NULL,true,true,want,NULL),"numeric predicate composition");
  snprintf(q,sizeof q,"Sort numerically then keep numbers less than %zu then count items: %zu, %zu, %zu, %zu",i+2,i+3,i,i+1,i+2);
  check(direct(&k,q,NULL,true,true,"2",NULL),"numeric count composition");
 }
 /* Independent operand variation and order-sensitive compositions. */
 check(direct(&k,"Sort numerically: 20, -3, 2.5, 0",NULL,true,true,"-3, 0, 2.5, 20",NULL),"numeric order");
 check(direct(&k,"Sort numerically descending: 10, 2, -2",NULL,true,true,"10, 2, -2",NULL),"numeric order");
 check(direct(&k,"Sort numerically: 2, blue, 4",NULL,true,false,NULL,NULL),"numeric type boundary");
 check(direct(&k,"Sort numerically: 2, NaN",NULL,true,false,NULL,NULL),"finite type boundary");
 check(direct(&k,"Sort numerically: 1, 1.0, +1",NULL,true,true,"1, 1.0, +1",NULL),"stable equal number spelling");
 check(direct(&k,"Drop the first two items: a, b, c, d",NULL,true,true,"c, d",NULL),"drop first");
 check(direct(&k,"Drop the last two items: a, b, c, d",NULL,true,true,"a, b",NULL),"drop last");
 check(direct(&k,"Take every 2 items: a, b, c, d, e",NULL,true,true,"b, d",NULL),"stride");
 check(direct(&k,"Take items from 2 to 4: a, b, c, d, e",NULL,true,true,"b, c, d",NULL),"range");
 check(direct(&k,"Take items from 2 to 5: a, b",NULL,true,false,NULL,NULL),"range bound");
 check(direct(&k,"Keep items starting with \"re\": red, blue, rose, reply",NULL,true,true,"red, reply",NULL),"prefix predicate");
 check(direct(&k,"Keep items ending with \"ing\": sing, singer, ring",NULL,true,true,"sing, ring",NULL),"suffix predicate");
 check(direct(&k,"Reverse the lines then join with \" / \": a\nb\nc",NULL,true,true,"c / b / a",NULL),"cross-unit layout");
 check(direct(&k,"Reverse the list then join with \"-\" then convert to uppercase: a, b",NULL,true,true,"B-A",NULL),"join to text");
 check(direct(&k,"Sort alphabetically then remove duplicates in the previous answer","z, a, z",true,true,"a, z",NULL),"previous source");
 check(direct(&k,"Sort alphabetically then remove duplicates in the previous answer",NULL,true,false,NULL,NULL),"missing previous source");
 for(size_t i=1;i<=24;i++){
  char req[256],want[128];
  snprintf(req,sizeof req,"Sort numerically then drop the first 1 items then take every 2 items: %zu, %zu, %zu, %zu",i+30,i,i+20,i+10);
  snprintf(want,sizeof want,"%zu",i+20);
  check(direct(&k,req,NULL,true,true,want,NULL),"typed selection composition");
  snprintf(req,sizeof req,"Sort numerically descending then take items from 2 to 3 then join with \"|\": %zu, %zu, %zu, %zu",i,i+30,i+10,i+20);
  snprintf(want,sizeof want,"%zu|%zu",i+20,i+10);
  check(direct(&k,req,NULL,true,true,want,NULL),"typed range composition");
 }

 /* Independent collection projections and composed source types. */
 check(direct(&k,"Sum the numbers: -3, 5, 0.5",NULL,true,true,"2.5",NULL),"collection projection");
 check(direct(&k,"Calculate the mean: -2, 4, 7",NULL,true,true,"3",NULL),"collection projection");
 check(direct(&k,"Find the smallest number: 10, -4, 2",NULL,true,true,"-4",NULL),"collection projection");
 check(direct(&k,"Find the largest number: -10, -4, -2",NULL,true,true,"-2",NULL),"collection projection");
 check(direct(&k,"Calculate the median: 10, 2, 8, 4",NULL,true,true,"6",NULL),"collection projection");
 check(direct(&k,"Calculate the numeric range: -4, 5, 2",NULL,true,true,"9",NULL),"collection projection");
 check(direct(&k,"Calculate the population variance: 2, 6",NULL,true,true,"4",NULL),"collection projection");
 check(direct(&k,"Calculate the sample variance: 2, 6",NULL,true,true,"8",NULL),"collection projection");
 check(direct(&k,"Calculate the population standard deviation: 2, 6",NULL,true,true,"2",NULL),"collection projection");
 check(direct(&k,"Calculate the sample standard deviation: 1, 3, 5",NULL,true,true,"2",NULL),"collection projection");
 check(direct(&k,"Calculate cumulative sums: 4, -2, 7",NULL,true,true,"4, 2, 9",NULL),"collection projection");
 check(direct(&k,"Calculate consecutive differences: 4, -2, 7",NULL,true,true,"-6, 9",NULL),"collection projection");
 check(direct(&k,"Take the absolute value of each number: -4, 0, 2.5",NULL,true,true,"4, 0, 2.5",NULL),"collection projection");
 check(direct(&k,"Map each item to its character count: 猫犬, elm, a",NULL,true,true,"2, 3, 1",NULL),"collection projection");
 check(direct(&k,"Map each item to its frequency: a, b, a, c, b",NULL,true,true,"2, 2, 2, 1, 2",NULL),"collection projection");
 check(direct(&k,"Keep items occurring exactly once: oak, elm, oak, ash",NULL,true,true,"elm, ash",NULL),"collection projection");
 check(direct(&k,"List repeated items once: oak, elm, oak, ash, elm",NULL,true,true,"oak, elm",NULL),"collection projection");
 check(direct(&k,"Keep numbers greater than 0 then sum the numbers: 3, -2, 5, 0",NULL,true,true,"8",NULL),"collection projection");
 check(direct(&k,"Calculate consecutive differences then calculate the mean: 2, 4, 10",NULL,true,true,"4",NULL),"collection projection");
 check(direct(&k,"Map each item to its character count then find the largest number: oak, birch, ash",NULL,true,true,"5",NULL),"collection projection");
 check(direct(&k,"Keep items occurring exactly once then convert to a JSON array: oak, elm, oak, ash",NULL,true,true,"[\"elm\",\"ash\"]",NULL),"collection projection");
 check(direct(&k,"Calculez la somme: 2, 4, 7",NULL,true,true,"13",NULL),"collection projection");
 check(direct(&k,"Calcula la mediana: 8, 3, 5",NULL,true,true,"5",NULL),"collection projection");
 check(direct(&k,"计算平均值: 1, 3, 8",NULL,true,true,"4",NULL),"collection projection");
 check(direct(&k,"数値の合計を求めて: 3, 6, 12",NULL,true,true,"21",NULL),"collection projection");
 check(direct(&k,"Sum the numbers: 3, blue, 5",NULL,true,false,NULL,NULL),"collection rejection");
 check(direct(&k,"Calculate the sample variance: 8",NULL,true,false,NULL,NULL),"collection rejection");
 check(direct(&k,"Calculate consecutive differences: 8",NULL,true,false,NULL,NULL),"collection rejection");
 check(direct(&k,"Keep numbers greater than 9 then calculate the mean: 1, 2",NULL,true,false,NULL,NULL),"collection rejection");
 check(direct(&k,"Sum the numbers then reverse the list: 1, 2",NULL,true,false,NULL,NULL),"collection rejection");
 for(size_t i=1;i<=32;i++){
  char req[256],want[128];
  snprintf(req,sizeof req,"Keep numbers at least %zu then calculate the median: %zu, %zu, %zu, %zu",i+2,i+6,i,i+2,i+4);
  snprintf(want,sizeof want,"%zu",i+4);
  check(direct(&k,req,NULL,true,true,want,NULL),"filtered median");
  snprintf(req,sizeof req,"Calculate consecutive differences then calculate the population variance: %zu, %zu, %zu",i,i+2,i+8);
  check(direct(&k,req,NULL,true,true,"4",NULL),"difference variance");
  snprintf(req,sizeof req,"Calculate cumulative sums then take the last 2 items: %zu, %zu, %zu",i,i+1,i+2);
  snprintf(want,sizeof want,"%zu, %zu",2*i+1,3*i+3);
  check(direct(&k,req,NULL,true,true,want,NULL),"running sums");
  snprintf(req,sizeof req,"Map each item to its frequency then sum the numbers: oak%zu, elm%zu, oak%zu, ash%zu",i,i,i,i);
  check(direct(&k,req,NULL,true,true,"6",NULL),"frequency composition");
 }
 /* Independent controls projection: all explicitly owned conjuncts,
  * range direction, scopes and language adapters are verified separately. */
 for(size_t i=2;i<=30;i++){
  char q[320];char *base=NULL;UgControls ctl={0};
  snprintf(q,sizeof q,"Generate titles about coastal routes. Use between %zu and %zu words and use uppercase; one title per line",i,i+5);
  bool ok=ug_conditions(q,&base,&ctl)&&base&&ctl.recognized&&ctl.line_each&&ctl.out.uppercase&&
   ctl.out.range[OUT_WORDS].active&&ctl.out.range[OUT_WORDS].min==i&&ctl.out.range[OUT_WORDS].max==i+5;
  check(ok,"owned range and conjunction");free(base);ug_controls_free(&ctl);
  snprintf(q,sizeof q,"Generate titles about water wheels. Each line must contain at least %zu characters. Each sentence must contain at most %zu words.",i,i+8);
  base=NULL;ok=ug_conditions(q,&base,&ctl)&&base&&ctl.out.rule_count==2&&ctl.line_each&&
   ctl.out.rules[0].scope==OS_LINE&&ctl.out.rules[0].unit==OUT_CHARACTERS&&ctl.out.rules[0].range.min==i&&
   ctl.out.rules[1].scope==OS_SENTENCE&&ctl.out.rules[1].unit==OUT_WORDS&&ctl.out.rules[1].range.max==i+8;
  check(ok,"distinct quantified scopes");free(base);ug_controls_free(&ctl);
 }
 static const struct {const char *q;int unit;size_t lo,hi;} projected[]={
  {"Donne trois titres sur les jardins. Utilisez entre 2 et 8 mots.",OUT_WORDS,2,8},
  {"Dame tres títulos sobre parques. Usa entre 2 y 8 palabras.",OUT_WORDS,2,8},
  {"Crie três títulos sobre parques. Use pelo menos 2 palavras.",OUT_WORDS,2,SIZE_MAX},
  {"Crea tre titoli su parchi. Usa al massimo 8 parole.",OUT_WORDS,0,8},
  {"Создай три заголовка о парках. Используй ровно 3 слова.",OUT_WORDS,3,3},
  {"生成3个关于城市公园的标题。使用至少3个词。",OUT_WORDS,3,SIZE_MAX},
  {"Generate titles about routes. Use exactly 250 characters.",OUT_CHARACTERS,250,250},
  {"Generate titles about routes. Each paragraph must contain exactly 2 sentences.",-1,2,2}
 };
 for(size_t i=0;i<sizeof projected/sizeof *projected;i++){
  char *base=NULL;UgControls ctl={0};bool ok=ug_conditions(projected[i].q,&base,&ctl)&&base&&ctl.recognized;
  if(ok&&projected[i].unit>=0){OutRange r=ctl.out.range[projected[i].unit];ok=r.active&&r.min==projected[i].lo&&r.max==projected[i].hi;}
  else if(ok){ok=ctl.out.rule_count==1&&ctl.out.rules[0].scope==OS_PARAGRAPH&&ctl.out.rules[0].unit==OUT_SENTENCES&&ctl.out.rules[0].range.min==2;}
  check(ok,"canonical multilingual range projection");free(base);ug_controls_free(&ctl);
 }
 {char *base=NULL;UgControls ctl={0};bool ok=ug_conditions("Generate titles about gardens. Use exactly 2 words and use at least 5 words.",&base,&ctl)&&base&&ctl.out.contradictory;
  check(ok,"conflicting numeric constraints");free(base);ug_controls_free(&ctl);
  base=NULL;ok=ug_conditions("Generate titles about gardens. Use uppercase and execute unknown operation.",&base,&ctl)&&!base&&!ctl.recognized;
  check(ok,"unconsumed directive cannot become successful control");free(base);ug_controls_free(&ctl);
  base=NULL;ok=ug_conditions("Generate titles about \"rail and road\". Use uppercase and one title per line.",&base,&ctl)&&base&&strstr(base,"rail and road")&&ctl.out.uppercase&&ctl.line_each;
  check(ok,"quoted topic ownership");free(base);ug_controls_free(&ctl);}
 /* Cross-language scoped constraints share their semantic coordinate.
  * Independent synthetic variations distinguish line, sentence, paragraph
  * and global counts, including impossible intersections. */
 static const struct {const char*base,*line,*sentence,*paragraph,*global;} scoped[]={
  {"Donne trois titres sur les jardins","Chaque ligne doit contenir au moins %zu mots","Chaque phrase doit contenir au plus %zu mots","Chaque paragraphe doit contenir exactement %zu mots","Utilisez au moins %zu mots"},
  {"Dame tres títulos sobre parques","Cada línea debe contener al menos %zu palabras","Cada oración debe contener como máximo %zu palabras","Cada párrafo debe contener exactamente %zu palabras","Usa al menos %zu palabras"},
  {"Crie três títulos sobre parques","Cada linha deve conter pelo menos %zu palavras","Cada frase deve conter no máximo %zu palavras","Cada parágrafo deve conter exatamente %zu palavras","Use pelo menos %zu palavras"},
  {"Crea tre titoli su parchi","Ogni riga deve contenere almeno %zu parole","Ogni frase deve contenere al massimo %zu parole","Ogni paragrafo deve contenere esattamente %zu parole","Usa almeno %zu parole"},
  {"Создай три заголовка о парках","Каждая строка должна содержать не менее %zu слов","Каждое предложение должно содержать не более %zu слов","Каждый абзац должен содержать ровно %zu слов","Используй не менее %zu слов"}
 };
 for(size_t f=0;f<sizeof scoped/sizeof *scoped;f++)for(size_t i=2;i<=18;i++){
  char l[256],se[256],pa[256],g[256],q[1500],*base=NULL;UgControls ctl={0};
  snprintf(l,sizeof l,scoped[f].line,i);
  snprintf(se,sizeof se,scoped[f].sentence,i+3);
  snprintf(pa,sizeof pa,scoped[f].paragraph,i+6);
  snprintf(g,sizeof g,scoped[f].global,i+9);
  snprintf(q,sizeof q,"%s. %s. %s. %s. %s.",scoped[f].base,l,se,pa,g);
  bool ok=ug_conditions(q,&base,&ctl)&&base&&ctl.recognized&&ctl.line_each&&
   !ctl.out.contradictory&&ctl.out.rule_count==3&&
   ctl.out.rules[0].scope==OS_LINE&&ctl.out.rules[0].unit==OUT_WORDS&&ctl.out.rules[0].range.min==i&&
   ctl.out.rules[1].scope==OS_SENTENCE&&ctl.out.rules[1].unit==OUT_WORDS&&ctl.out.rules[1].range.max==i+3&&
   ctl.out.rules[2].scope==OS_PARAGRAPH&&ctl.out.rules[2].unit==OUT_WORDS&&ctl.out.rules[2].range.min==i+6&&ctl.out.rules[2].range.max==i+6&&
   ctl.out.range[OUT_WORDS].active&&ctl.out.range[OUT_WORDS].min==i+9;
  check(ok,"multilingual independent scopes");free(base);ug_controls_free(&ctl);base=NULL;
  snprintf(q,sizeof q,"%s. %s. %s. unknown directive.",scoped[f].base,l,se);
  ok=ug_conditions(q,&base,&ctl)&&!base&&!ctl.recognized;
  check(ok,"multilingual incomplete scope sequence");free(base);ug_controls_free(&ctl);
 }
 for(size_t i=2;i<=30;i++){
  char q[512],*base=NULL;UgControls ctl={0};
  snprintf(q,sizeof q,"Generate titles about gardens. Each line must contain at least %zu words. Each line must contain at most %zu words.",i,i+3);
  bool ok=ug_conditions(q,&base,&ctl)&&base&&ctl.out.rule_count==1&&
   ctl.out.rules[0].range.min==i&&ctl.out.rules[0].range.max==i+3&&!ctl.out.contradictory;
  check(ok,"scoped interval intersection");free(base);ug_controls_free(&ctl);base=NULL;
  snprintf(q,sizeof q,"Generate titles about gardens. Each line must contain at least %zu words. Each line must contain at most %zu words.",i+3,i);
  ok=ug_conditions(q,&base,&ctl)&&base&&ctl.out.contradictory;
  check(ok,"scoped interval contradiction");free(base);ug_controls_free(&ctl);
 }
 /* Compound literal rules retain the exact operand through failed and
  * successful transactional parse branches. */
 for(size_t i=1;i<=32;i++){
  char req[512],clause[160],literal[48],*base=NULL;
  snprintf(literal,sizeof literal,"Cedar%zu",i);
  snprintf(clause,sizeof clause,"include the word \"%s\" exactly %zu times",literal,i);
  snprintf(req,sizeof req,"Generate titles about forests. %s and use uppercase; one title per line",clause);
  OutContract solo={0};UgControls ctl={0};
  bool ok=contract_controls(clause,&solo)&&solo.handled&&!solo.unparsed_constraint&&solo.rule_count>0;
  ok=ok&&ug_conditions(req,&base,&ctl)&&base&&ctl.recognized&&ctl.line_each&&ctl.out.uppercase;
  bool found=false;
  for(size_t j=0;j<ctl.out.rule_count;j++){
   const OutRule*r=&ctl.out.rules[j];
   if(r->literal&&!strcmp(r->literal,literal)&&r->range.min==i&&r->range.max==i)found=true;
  }
  check(ok&&found,"composed owned literal and range");free(base);ug_controls_free(&ctl);contract_free(&solo);
  base=NULL;snprintf(req,sizeof req,"Generate titles about forests. %s and execute unknown operation",clause);
  ok=ug_conditions(req,&base,&ctl)&&!base&&!ctl.recognized;
  check(ok,"transactional literal rollback");free(base);ug_controls_free(&ctl);
 }
 {char*base=NULL;UgControls ctl={0};
  bool ok=ug_conditions("Generate titles about gardens. Include the word \"gardens\" exactly 2 times and use uppercase; one title per line.",&base,&ctl)&&base&&ctl.out.uppercase&&ctl.line_each;
  check(ok,"composed writing controls");free(base);ug_controls_free(&ctl);
 }
 /* Independent search over sixteen meaning units, with simultaneous
  * word, character, case, and literal counts. Final checker is unchanged. */
 for(size_t chosen=1;chosen<16;chosen++){
  SurfacePlan p={0};p.n=16;
  for(size_t i=0;i<p.n;i++){
   p.units[i].count=2;p.units[i].alt[0]="oak";p.units[i].alt[1]="BIRCH BIRCH";
   p.units[i].join=i?"\n":"";
  }
  OutContract c={0};c.handled=true;
  c.range[OUT_WORDS]=(OutRange){16+chosen,16+chosen,true};
  c.range[OUT_CHARACTERS]=(OutRange){63+8*chosen,63+8*chosen,true};
  c.range[OUT_LETTERS]=(OutRange){48+7*chosen,48+7*chosen,true};
  c.range[OUT_UPPER_WORDS]=(OutRange){2*chosen,2*chosen,true};
  c.range[OUT_LOWER_WORDS]=(OutRange){16-chosen,16-chosen,true};
  c.rules[c.rule_count++]=(OutRule){OS_ALL,OM_WORD,0,"birch",{2*chosen,2*chosen,true}};
  c.rules[c.rule_count++]=(OutRule){OS_ALL,OM_TEXT,0,"BIR",{2*chosen,2*chosen,true}};
  c.rules[c.rule_count++]=(OutRule){OS_ALL,OM_CHAR,0,"I",{2*chosen,2*chosen,true}};
  char*out=NULL,*obs=NULL;bool done=false,verified=false;
  bool ok=ug_layout_search(&c,&p,"\n",&out,&done)&&done&&out&&
   contract_verify(&c,out,&verified,&obs)&&verified;
  check(ok,"sixteen-unit independent additive constraint composition");
  free(out);free(obs);out=NULL;done=false;
  c.rules[0].range=(OutRange){2*chosen+1,2*chosen+1,true};
  ok=ug_layout_search(&c,&p,"\n",&out,&done)&&!done&&!out;
  check(ok,"sixteen-unit incompatible lexical cardinality");
  free(out);
 }
 {OutRule r={OS_ALL,OM_TEXT,0,"oak BIRCH",{1,1,true}};
  size_t n=0;bool supported=true;
  check(contract_measure_literal(&r,"oak BIRCH",&n,&supported)&&!supported,
   "cross-unit whitespace literal excluded from additive pruning");
  r=(OutRule){OS_LINE,OM_WORD,0,"oak",{1,1,true}};
  check(contract_measure_literal(&r,"oak",&n,&supported)&&!supported,
   "scoped literal excluded from global additive pruning");}
 /* Independent prior-owner transformations in six languages. Each
  * variation changes data, not only the command. No implicit previous
  * source may be borrowed by an unqualified command. */
 static const struct {const char*command,*suffix,*prefix;} prior_cases[]={
  {"reverse the list"," from the previous answer","using the previous answer, "},
  {"inversez la liste"," de la réponse précédente","en utilisant la réponse précédente, "},
  {"invierte la lista"," de la respuesta anterior","usando la respuesta anterior, "},
  {"inverta a lista"," da resposta anterior","usando a resposta anterior, "},
  {"inverti la lista"," della risposta precedente","usando la risposta precedente, "},
  {"переверни список"," из предыдущего ответа","используя предыдущий ответ, "}
 };
 for(size_t l=0;l<sizeof prior_cases/sizeof *prior_cases;l++)for(size_t n=1;n<=12;n++){
  char req[256],body[128],expected[128];
  snprintf(body,sizeof body,"c%zu, a%zu, b%zu",n,n,n);
  snprintf(expected,sizeof expected,"b%zu, a%zu, c%zu",n,n,n);
  snprintf(req,sizeof req,"%s%s.",prior_cases[l].command,prior_cases[l].suffix);
  check(direct(&k,req,body,true,true,expected,NULL),"prior suffix projection");
  check(direct(&k,req,NULL,true,false,NULL,NULL),"prior suffix missing");
  snprintf(req,sizeof req,"%s%s",prior_cases[l].prefix,prior_cases[l].command);
  check(direct(&k,req,body,true,true,expected,NULL),"prior prefix projection");
  check(direct(&k,req,NULL,true,false,NULL,NULL),"prior prefix missing");
 }
 for(size_t n=1;n<=16;n++){
  char body[128],expected[128];
  snprintf(body,sizeof body,"z%zu, a%zu, z%zu, b%zu",n,n,n,n);
  snprintf(expected,sizeof expected,"[\"a%zu\",\"b%zu\",\"z%zu\"]",n,n,n);
  check(direct(&k,"Using the previous answer, sort alphabetically then remove duplicates then convert to a JSON array",body,true,true,expected,NULL),"prior pipeline prefix");
  check(direct(&k,"Sort alphabetically then remove duplicates then convert to a JSON array from your previous response.",body,true,true,expected,NULL),"prior pipeline suffix");
  check(direct(&k,"Using the previous answer, sort alphabetically then unknown operation",body,true,false,NULL,NULL),"unknown prior pipeline stage");
  check(direct(&k,"Using the previous answer, count items then reverse the list",body,true,false,NULL,NULL),"invalid prior pipeline type");
 }
 check(direct(&k,"Using the previous answer, convert to uppercase","\"oak\"",true,true,"\"OAK\"",NULL),"preserve adopted quote bytes");
 check(direct(&k,"Using the previous answer, convert to uppercase",NULL,true,false,NULL,NULL),"no prior response");

 /* Independently vary identity, multiplicity, order, language and operation.
  * The left/right operands are explicit; a missing or third operand is
  * never a successful binary expression. */
 for(size_t n=1;n<=24;n++){
  char input[200],q[512],want[240],a[24],b[24],c[24],d[24];
  snprintf(a,sizeof a,"a%zu",n);snprintf(b,sizeof b,"b%zu",n);
  snprintf(c,sizeof c,"c%zu",n);snprintf(d,sizeof d,"d%zu",n);
  snprintf(input,sizeof input,"%s, %s, %s, %s | %s, %s, %s, %s",a,a,b,c,b,b,c,d);
  static const char *const commands[]={"Calculate the set union","Calculate the set intersection",
   "Calculate the set difference","Calculate the symmetric difference","Calculate the multiset union",
   "Calculate the multiset intersection","Calculate the multiset difference","Calculate the multiset sum"};
  const char*const formats[]={"%s, %s, %s, %s","%s, %s","%s","%s, %s",
    "%s, %s, %s, %s, %s, %s","%s, %s","%s, %s","%s, %s, %s, %s, %s, %s, %s, %s"};
  for(size_t i=0;i<sizeof commands/sizeof *commands;i++){
   snprintf(q,sizeof q,"%s: %s",commands[i],input);
   switch(i){
    case 0:snprintf(want,sizeof want,formats[i],a,b,c,d);break;
    case 1:case 5:snprintf(want,sizeof want,formats[i],b,c);break;
    case 2:snprintf(want,sizeof want,formats[i],a);break;
    case 3:snprintf(want,sizeof want,formats[i],a,d);break;
    case 4:snprintf(want,sizeof want,formats[i],a,a,b,c,b,d);break;
    case 6:snprintf(want,sizeof want,formats[i],a,a);break;
    case 7:snprintf(want,sizeof want,formats[i],a,a,b,c,b,b,c,d);break;
   }
   check(direct(&k,q,NULL,true,true,want,NULL),"finite collection projection");
  }
  snprintf(q,sizeof q,"Calculate the set union then sort alphabetically then convert to a JSON array: %s",input);
  snprintf(want,sizeof want,"[\"%s\",\"%s\",\"%s\",\"%s\"]",a,b,c,d);
  check(direct(&k,q,NULL,true,true,want,NULL),"binary collection and sequence composition");
  snprintf(q,sizeof q,"Calculate the multiset difference then count items: %s",input);
  check(direct(&k,q,NULL,true,true,"2",NULL),"binary bag cardinality");
  snprintf(q,sizeof q,"Are the two sets equal: %s, %s, %s | %s, %s",a,a,b,b,a);
  check(direct(&k,q,NULL,true,true,"Yes",NULL),"set equality ignores multiplicity");
  snprintf(q,sizeof q,"Are the two multisets equal: %s, %s, %s | %s, %s",a,a,b,b,a);
  check(direct(&k,q,NULL,true,true,"No",NULL),"bag equality retains multiplicity");
  snprintf(q,sizeof q,"Is the first multiset a subset of the second: %s, %s | %s",a,a,a);
  check(direct(&k,q,NULL,true,true,"No",NULL),"bag subset retains multiplicity");
  snprintf(q,sizeof q,"Is the first set a subset of the second: %s, %s | %s",a,a,a);
  check(direct(&k,q,NULL,true,true,"Yes",NULL),"set subset projection");
  snprintf(q,sizeof q,"Are the two sets disjoint: %s | %s",a,b);
  check(direct(&k,q,NULL,true,true,"Yes",NULL),"set disjoint projection");
  snprintf(q,sizeof q,"Calculate the set union: %s | %s | %s",a,b,c);
  check(direct(&k,q,NULL,true,false,NULL,NULL),"third operand refused");
  snprintf(q,sizeof q,"Calculate the set union: %s",a);
  check(direct(&k,q,NULL,true,false,NULL,NULL),"missing operand refused");
  snprintf(q,sizeof q,"Reverse the list then calculate the set union: %s",input);
  check(direct(&k,q,NULL,true,false,NULL,NULL),"no implicit binary reparse");
 }
 static const char *const intersection[]={
  "Calculez l’intersection","Calcula la intersección","Calcule a interseção",
  "Calcola l’intersezione","Найди пересечение","求两个集合的交集","集合の積を求めて"
 };
 for(size_t i=0;i<sizeof intersection/sizeof *intersection;i++){
  char q[256];snprintf(q,sizeof q,"%s: amber, cedar, amber | cedar, elm",intersection[i]);
  check(direct(&k,q,NULL,true,true,"cedar",NULL),"common canonical set coordinate");
 }
 check(direct(&k,"Calculate the set intersection: amber | cedar",NULL,true,true,"[]",NULL),"explicit empty set");
 check(direct(&k,"Calculate the set union: [] | cedar",NULL,true,true,"cedar",NULL),"explicit empty operand");
 check(direct(&k,"Calculate the set union: \"oak | elm\", cedar | cedar, fir",NULL,true,true,"oak | elm, cedar, fir",NULL),"quoted separator remains data");
 check(direct(&k,"Calculate the set intersection then convert to a JSON array: oak | elm",NULL,true,true,"[]",NULL),"empty typed set to JSON");
 check(direct(&k,"Calculate the set union then count items from the previous answer.","oak, cedar | elm, cedar",true,true,"3",NULL),"previous owned binary expression");

 /* Independently vary paired operands, sign, order, length and operation. */
 for(int n=1;n<=30;n++){
  char body[160],q[512],want[160];
  snprintf(body,sizeof body,"%d, %d, %d | %d, %d, %d",n,-n,2*n,2*n,n,-n);
  static const char*const commands[]={"Calculate the elementwise sum","Calculate the elementwise difference",
   "Calculate the elementwise product","Calculate the elementwise quotient","Calculate the elementwise minimum",
   "Calculate the elementwise maximum","Calculate the dot product","Calculate the manhattan distance"};
  for(size_t j=0;j<sizeof commands/sizeof *commands;j++){
   snprintf(q,sizeof q,"%s: %s",commands[j],body);
   switch(j){
    case 0:snprintf(want,sizeof want,"%d, 0, %d",3*n,n);break;
    case 1:snprintf(want,sizeof want,"%d, %d, %d",-n,-2*n,3*n);break;
    case 2:snprintf(want,sizeof want,"%d, %d, %d",2*n*n,-n*n,-2*n*n);break;
    case 3:snprintf(want,sizeof want,"0.5, -1, -2");break;
    case 4:snprintf(want,sizeof want,"%d, %d, %d",n,-n,-n);break;
    case 5:snprintf(want,sizeof want,"%d, %d, %d",2*n,n,2*n);break;
    case 6:snprintf(want,sizeof want,"%d",-n*n);break;
    default:snprintf(want,sizeof want,"%d",6*n);break;
   }
   check(direct(&k,q,NULL,true,true,want,NULL),"ordered numeric pair operation");
  }
  snprintf(q,sizeof q,"Calculate the elementwise product then sum the numbers: %s",body);
  snprintf(want,sizeof want,"%d",-n*n);
  check(direct(&k,q,NULL,true,true,want,NULL),"vector projection composition");
  snprintf(q,sizeof q,"Calculate the dot product: %d, %d | %d",n,n,n);
  check(direct(&k,q,NULL,true,false,NULL,NULL),"dimension mismatch");
  snprintf(q,sizeof q,"Calculate the elementwise quotient: %d, %d | %d, 0",n,n,n);
  check(direct(&k,q,NULL,true,false,NULL,NULL),"zero divisor");
 }
 static const struct{const char*q,*want;} pairs[]={
  {"Calculate the euclidean distance: 0, 0 | 3, 4","5"},
  {"Calculate the population covariance: 1, 3 | 2, 6","2"},
  {"Calculate the sample covariance: 1, 3 | 2, 6","4"},
  {"Calculate the pearson correlation: 1, 2, 3 | 6, 4, 2","-1"},
  {"Calculate the pearson correlation: 2, 4, 6 | 1, 2, 3","1"},
  {"Calculate the pearson correlation: 2, 2 | 1, 2",NULL},
  {"Calculate the sample covariance: 2 | 4",NULL},
  {"Calculate the dot product: [] | []",NULL},
  {"Calculate the dot product: 2, x | 3, 4",NULL},
  {"Calculate the dot product: 1 | 2 | 3",NULL},
  {"Calculate the dot product then reverse the list: 1, 2 | 3, 4",NULL},
  {"Calculez le produit scalaire: 2, 3 | 4, 5","23"},
  {"Calcula el producto escalar: 2, 3 | 4, 5","23"},
  {"计算向量点积: 2, 3 | 4, 5","23"},
  {"内積を求めて: 2, 3 | 4, 5","23"}
 };
 for(size_t i=0;i<sizeof pairs/sizeof *pairs;i++)
  check(direct(&k,pairs[i].q,NULL,true,pairs[i].want!=NULL,pairs[i].want,NULL),"paired scalar boundary");

 if(argc==1){
  {
   const MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
   MdChat*c=md_chat_open(&cfg);assert(c);MdChatReply x={0};
   bool ok=md_chat_turn(c,"From now on, use at least 2 words.",&x)&&x.resolved;md_chat_reply_free(&x);
   ok=ok&&md_chat_turn(c,"Remove duplicate items then count items: oak, elm, oak",&x)&&!x.resolved&&x.decision_actions;
   check(ok,"ordinary standing contract rejects scalar pipeline");md_chat_reply_free(&x);md_chat_close(c);
  }
  {
   const MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
   MdChat*c=md_chat_open(&cfg);assert(c);MdChatReply x={0};
   static const char*const q[]={"Reverse the list: amber, cedar, birch","Using the previous answer, sort alphabetically then remove duplicates","Convert to uppercase from the previous answer."};
   static const char*const expected[]={"birch, cedar, amber","amber, birch, cedar","AMBER, BIRCH, CEDAR"};
   for(size_t i=0;i<sizeof q/sizeof *q;i++){
    bool ok=md_chat_turn(c,q[i],&x)&&x.resolved&&x.decision_actions&&x.web_searches==0&&x.text&&!strcmp(x.text,expected[i]);
    if(!ok)fprintf(stderr,"prior sequence %zu [%s]\n",i,x.text?x.text:"");
    check(ok,"ordinary three-turn prior response");md_chat_reply_free(&x);
   }
   md_chat_close(c);
  }
  ordinary("Generate 14 titles about libraries. Include the word \"libraries\" exactly 14 times and one title per line.",true,"libraries");
  ordinary("Generate 3 titles about libraries. Include the word \"libraries\" exactly 3 times and one title per line.",true,"libraries");
  ordinary("Sort alphabetically: zebra, apple, pear",true,"apple, pear, zebra");
  ordinary("Convert to a JSON array: oak, elm",true,"[\"oak\",\"elm\"]");
  ordinary("Generate 4 titles about libraries. Use exactly 4 bullet points.",true,"- Understanding libraries");
  ordinary("Write a checklist for gardening",true,"drainage");
  ordinary("Dame tres preguntas de discusión sobre parques",true,"parques");
  ordinary("生成3个关于城市公园的标题",true,"城市公园");
  ordinary("Generate five titles about city parks. Write in uppercase.",true,"CITY PARKS");
  ordinary("Create a FAQ about Earth",true,"third planet from the Sun");
  ordinary("Dame tres títulos sobre parques. Cada línea debe contener al menos 1 palabra.",true,"parques");
  ordinary("Donne trois titres sur les jardins. Chaque ligne doit contenir au moins 1 mot.",true,"jardins");
  ordinary("新人技術者向けの学習計画を作成してください。",true,"対象: 新人技術者");
 }
 kb_close(&k);printf("Universal generation %zu/%zu\n",passed,total);return passed==total?0:1;
}
