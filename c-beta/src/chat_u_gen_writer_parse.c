/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_gen_private.h"
typedef struct {
 const char *commands,*article,*quantifier,*topic_link,*suffix;
 const char *genre[UG_GEN_COUNT];
 const char *act[UG_ACT_COUNT];
 const char *recipient,*action;
} LocaleGrammar;
static const LocaleGrammar grammar[UG_LOCALES]={
 [UG_EN]={"write|draft|generate|create|make|design|prepare|compose|develop|provide|give me|give|list|suggest|produce","a|an|the","list of|ideas for|examples of|sample|original|short|brief|practical|creative|catchy|interesting|simple","about|on|for|regarding|related to|concerning|of|to","",
 {[UG_FAQ]="FAQ|FAQs|frequently asked questions",
 [UG_INTERVIEW]="interview questions|job interview questions|questions for an interview",
 [UG_DISCUSSION]="discussion questions|discussion prompts|conversation starters|discussion topics",
 [UG_CHECKLIST]="checklist|checklists|preparation checklist|quality checklist",
 [UG_AGENDA]="meeting agenda|agenda",
 [UG_OUTLINE]="essay outline|report outline|article outline|presentation outline|outline",
 [UG_LESSON]="lesson plan|teaching plan|learning plan|study guide",
 [UG_TITLES]="titles|headlines|title ideas|headline ideas|title suggestions|names",
 [UG_DEBATE]="debate topics|debate questions",
 [UG_BRAINSTORM]="brainstorming ideas|brainstorming prompts|ideas|suggestions",
 [UG_REFLECTION]="reflection questions|reflection prompts|self-reflection questions|journal prompts",
 [UG_WORKSHOP]="workshop plan|training plan|workshop agenda"},
 {[UG_GRATITUDE]="thank-you message|thank-you note|thank you note|thank-you email|message of thanks",
 [UG_APOLOGY]="apology message|apology note|apology email|apology letter",
 [UG_INVITATION]="invitation|invitation message|invitation email",
 [UG_REMINDER]="reminder|reminder message|reminder email",
 [UG_REQUEST]="request message|request email|request letter",
 [UG_CONGRATULATION]="congratulatory message|congratulations message|congratulations note",
 [UG_DECLINATION]="decline message|polite refusal|declining message"},
 "to|for","for|about|regarding|to|that"},
 [UG_FR]={"écris|écrivez|écrire|rédige|rédigez|rédiger|génère|générez|crée|créez|prépare|préparez|donne|donnez|propose|proposez|suggère|suggérez|liste","un|une|des|le|la|les","quelques|courte|courtes|court|courts|exemples de|idées de","au sujet de|sur|pour|concernant|à propos de|de","",
 {[UG_FAQ]="faq|questions fréquentes",
 [UG_INTERVIEW]="questions d'entretien|questions pour un entretien",
 [UG_DISCUSSION]="questions de discussion|sujets de discussion",
 [UG_CHECKLIST]="liste de contrôle|checklist|liste de vérification",
 [UG_AGENDA]="ordre du jour|programme de réunion",
 [UG_OUTLINE]="plan de dissertation|plan d'article|plan de rapport|plan de présentation",
 [UG_LESSON]="plan de cours|plan de leçon|guide d'étude",
 [UG_TITLES]="titres|idées de titres|suggestions de titres|noms",
 [UG_DEBATE]="questions de débat|sujets de débat",
 [UG_BRAINSTORM]="idées|suggestions|pistes de réflexion",
 [UG_REFLECTION]="questions de réflexion|sujets de réflexion",
 [UG_WORKSHOP]="plan d'atelier|programme de formation"},
 {[UG_GRATITUDE]="message de remerciement|note de remerciement",
 [UG_APOLOGY]="message d'excuses|lettre d'excuses",
 [UG_INVITATION]="invitation|message d'invitation",
 [UG_REMINDER]="rappel|message de rappel",
 [UG_REQUEST]="message de demande|lettre de demande",
 [UG_CONGRATULATION]="message de félicitations",
 [UG_DECLINATION]="refus poli|message de refus"},
 "à|pour","pour|concernant|au sujet de|à propos de"},
 [UG_ES]={"escribe|escriba|redacta|redacte|genera|genere|crea|cree|diseña|prepara|dame|proporciona|sugiere|propón|enumera","un|una|unos|unas|el|la|los|las","algunas|algunos|breve|breves|ideas de|ejemplos de","sobre|acerca de|para|en relación con|de","",
 {[UG_FAQ]="preguntas frecuentes|faq",
 [UG_INTERVIEW]="preguntas de entrevista|preguntas para una entrevista",
 [UG_DISCUSSION]="preguntas de discusión|temas de discusión|temas de conversación",
 [UG_CHECKLIST]="lista de verificación|lista de control|checklist",
 [UG_AGENDA]="agenda de reunión|agenda|orden del día",
 [UG_OUTLINE]="esquema de ensayo|esquema de artículo|esquema de informe|esquema de presentación",
 [UG_LESSON]="plan de lección|plan de clase|guía de estudio",
 [UG_TITLES]="títulos|ideas de títulos|titulares|nombres",
 [UG_DEBATE]="preguntas de debate|temas de debate",
 [UG_BRAINSTORM]="ideas|sugerencias",
 [UG_REFLECTION]="preguntas de reflexión|temas de reflexión",
 [UG_WORKSHOP]="plan de taller|programa de capacitación"},
 {[UG_GRATITUDE]="mensaje de agradecimiento|nota de agradecimiento",
 [UG_APOLOGY]="mensaje de disculpa|carta de disculpa",
 [UG_INVITATION]="invitación|mensaje de invitación",
 [UG_REMINDER]="recordatorio|mensaje recordatorio",
 [UG_REQUEST]="mensaje de solicitud|carta de solicitud",
 [UG_CONGRATULATION]="mensaje de felicitación|felicitación",
 [UG_DECLINATION]="rechazo cortés|mensaje de rechazo"},
 "a|para","por|para|sobre"},
 [UG_PT]={"escreva|escreve|redija|redige|gere|gera|crie|cria|prepare|dê|sugira|proponha|liste|forneça","um|uma|uns|umas|o|a|os|as","algumas|alguns|curto|curta|criativo|exemplos de|ideias de","sobre|a respeito de|acerca de|para|de","",
 {[UG_FAQ]="perguntas frequentes|faq",
 [UG_INTERVIEW]="perguntas de entrevista|perguntas para uma entrevista",
 [UG_DISCUSSION]="perguntas para discussão|tópicos de discussão",
 [UG_CHECKLIST]="lista de verificação|lista de controle|checklist",
 [UG_AGENDA]="agenda de reunião|pauta de reunião",
 [UG_OUTLINE]="esboço de ensaio|esboço de artigo|esboço de relatório|esboço de apresentação",
 [UG_LESSON]="plano de aula|guia de estudo",
 [UG_TITLES]="títulos|ideias de títulos|manchetes|nomes",
 [UG_DEBATE]="perguntas de debate|tópicos de debate",
 [UG_BRAINSTORM]="ideias|sugestões",
 [UG_REFLECTION]="perguntas de reflexão|temas de reflexão",
 [UG_WORKSHOP]="plano de oficina|plano de treinamento"},
 {[UG_GRATITUDE]="mensagem de agradecimento|nota de agradecimento",
 [UG_APOLOGY]="mensagem de desculpa|carta de desculpas",
 [UG_INVITATION]="convite|mensagem de convite",
 [UG_REMINDER]="lembrete|mensagem de lembrete",
 [UG_REQUEST]="mensagem de solicitação|carta de solicitação",
 [UG_CONGRATULATION]="mensagem de parabéns|mensagem de felicitações",
 [UG_DECLINATION]="recusa educada|mensagem de recusa"},
 "a|para","por|para|sobre"},
 [UG_IT]={"scrivi|scriva|redigi|genera|crea|prepara|progetta|dammi|fornisci|suggerisci|proponi|elenca","un|una|il|la|dei|delle|gli|le","alcune|alcuni|breve|brevi|esempi di|idee per","a proposito di|riguardo a|su|per|di","",
 {[UG_FAQ]="domande frequenti|faq",
 [UG_INTERVIEW]="domande per un colloquio|domande di intervista",
 [UG_DISCUSSION]="domande di discussione|argomenti di discussione",
 [UG_CHECKLIST]="lista di controllo|lista di verifica|checklist",
 [UG_AGENDA]="ordine del giorno|agenda di riunione",
 [UG_OUTLINE]="schema di saggio|schema di articolo|schema di relazione|schema di presentazione",
 [UG_LESSON]="piano di lezione|guida di studio",
 [UG_TITLES]="titoli|idee per titoli|nomi",
 [UG_DEBATE]="domande per un dibattito|argomenti di dibattito",
 [UG_BRAINSTORM]="idee|suggerimenti",
 [UG_REFLECTION]="domande di riflessione|spunti di riflessione",
 [UG_WORKSHOP]="piano di laboratorio|piano di formazione"},
 {[UG_GRATITUDE]="messaggio di ringraziamento|nota di ringraziamento",
 [UG_APOLOGY]="messaggio di scuse|lettera di scuse",
 [UG_INVITATION]="invito|messaggio di invito",
 [UG_REMINDER]="promemoria|messaggio di promemoria",
 [UG_REQUEST]="messaggio di richiesta|lettera di richiesta",
 [UG_CONGRATULATION]="messaggio di congratulazioni",
 [UG_DECLINATION]="rifiuto cortese|messaggio di rifiuto"},
 "a|per","per|riguardo a|su"},
 [UG_RU]={"напиши|напишите|составь|составьте|создай|создайте|подготовь|подготовьте|предложи|предложите|перечисли|придумай","один|одну","несколько|краткий|краткие|короткие","по теме|на тему|относительно|о|об|для","",
 {[UG_FAQ]="часто задаваемые вопросы|faq",
 [UG_INTERVIEW]="вопросов для собеседования|вопросы для собеседования|вопросов для интервью|вопросы для интервью",
 [UG_DISCUSSION]="вопросов для обсуждения|вопросы для обсуждения|темы для обсуждения|тем для обсуждения",
 [UG_CHECKLIST]="контрольный список|чек-лист",
 [UG_AGENDA]="повестку дня|повестка дня|повестку собрания",
 [UG_OUTLINE]="план эссе|план статьи|план доклада|план презентации",
 [UG_LESSON]="план урока|учебный план|план занятия",
 [UG_TITLES]="заголовков|заголовка|заголовки|названий|названия",
 [UG_DEBATE]="вопросы для дебатов|вопросов для дебатов",
 [UG_BRAINSTORM]="идей|идеи|предложений|предложения",
 [UG_REFLECTION]="вопросов для размышления|вопросы для размышления",
 [UG_WORKSHOP]="план семинара|план тренинга"},
 {[UG_GRATITUDE]="благодарственное сообщение|письмо с благодарностью",
 [UG_APOLOGY]="письмо с извинением|сообщение с извинением",
 [UG_INVITATION]="приглашение",
 [UG_REMINDER]="напоминание",
 [UG_REQUEST]="письмо с просьбой|сообщение с просьбой",
 [UG_CONGRATULATION]="поздравление",
 [UG_DECLINATION]="вежливый отказ"},
 "для|к","за|о|об|по поводу"},
 [UG_HI]={"लिखें|लिखो|बनाएँ|बनाओ|तैयार करें|प्रस्तुत करें|सुझाएँ|दें","एक","संक्षिप्त|सरल|कुछ","के विषय में|के बारे में|के लिए|पर","लिखें|लिखो|बनाएँ|बनाओ|तैयार करें|सुझाएँ|दें",
 {[UG_FAQ]="अक्सर पूछे जाने वाले प्रश्न|सामान्य प्रश्न",
 [UG_INTERVIEW]="साक्षात्कार प्रश्न|इंटरव्यू प्रश्न",
 [UG_DISCUSSION]="चर्चा प्रश्न|चर्चा के प्रश्न|चर्चा के विषय",
 [UG_CHECKLIST]="जाँच सूची|चेकलिस्ट",
 [UG_AGENDA]="बैठक का एजेंडा|बैठक की कार्यसूची",
 [UG_OUTLINE]="निबंध की रूपरेखा|लेख की रूपरेखा|प्रस्तुति की रूपरेखा",
 [UG_LESSON]="पाठ योजना|अध्ययन मार्गदर्शिका",
 [UG_TITLES]="शीर्षक|नाम",
 [UG_DEBATE]="वाद-विवाद के प्रश्न",
 [UG_BRAINSTORM]="विचार|सुझाव",
 [UG_REFLECTION]="चिंतन के प्रश्न|आत्मचिंतन प्रश्न",
 [UG_WORKSHOP]="कार्यशाला योजना|प्रशिक्षण योजना"},
 {0},"के लिए","के बारे में"},
 [UG_ZH]={"请生成|生成|请写|写|创建|制作|准备|列出|提供|提出|建议","一个|一份","简短|实用|创意|有趣","关于|针对|有关|面向|为","",
 {[UG_FAQ]="常见问题|常见问答",
 [UG_INTERVIEW]="面试问题|采访问题",
 [UG_DISCUSSION]="讨论问题|讨论话题|讨论题",
 [UG_CHECKLIST]="检查清单|核对清单",
 [UG_AGENDA]="会议议程|会议安排",
 [UG_OUTLINE]="文章大纲|报告大纲|演讲大纲|论文大纲",
 [UG_LESSON]="教案|课程计划|学习指南",
 [UG_TITLES]="标题|题目|名称",
 [UG_DEBATE]="辩论问题|辩论话题",
 [UG_BRAINSTORM]="创意|建议|点子",
 [UG_REFLECTION]="反思问题|反思题",
 [UG_WORKSHOP]="工作坊计划|培训计划"},
 {0},"给","关于"},
 [UG_JA]={"作成して|作って|書いて|考えて|提案して|生成して|挙げて|列挙して","","短い|簡潔な|実用的な|創造的な","について|に関する|についての|のための|向けの|の","を作成して|を作って|を書いて|を考えて|を提案して|を生成して|を挙げて|を列挙して|を提示して",
 {[UG_FAQ]="よくある質問|FAQ",
 [UG_INTERVIEW]="面接質問|インタビュー質問|面接の質問",
 [UG_DISCUSSION]="討議の質問|議論の質問|討議質問|ディスカッションの質問|議題",
 [UG_CHECKLIST]="確認表|チェックリスト",
 [UG_AGENDA]="会議次第|会議の議題|会議の議事次第",
 [UG_OUTLINE]="記事の構成|論文の構成|発表の構成|レポートの構成",
 [UG_LESSON]="授業計画|学習ガイド",
 [UG_TITLES]="題名|タイトル|見出し",
 [UG_DEBATE]="討論の論点|討論の質問",
 [UG_BRAINSTORM]="着想|アイデア|案|提案",
 [UG_REFLECTION]="振り返りの質問|振り返り質問|自己評価の質問",
 [UG_WORKSHOP]="ワークショップ計画|研修計画"},
 {0},"に","について"}
};
static bool safe_topic(const char *topic){
 size_t n=strlen(topic);if(!n||n>UG_MAX_TOPIC||!chat_utf8(topic)||!ug_silent_punct(topic)||strstr(topic,". "))return false;
 static const char *const stop[]={" must "," should "," do not "," don't "," make sure "," include "," excluding "," without "," with exactly "," in exactly "," in at most "," no more than "," format "," using "," then "," and then "," y luego "," et ensuite "," sans "," ohne ","ただし","条件：","を含む","禁止","不要","不要な","必须","不得"};
 for(size_t i=0;i<sizeof stop/sizeof *stop;i++)if(ug_find(topic,stop[i]))return false;
 return true;
}
static bool bind_topic(UgWriting *p,const char *s,size_t n){
 p->topic=ug_operand(s,n);if(!p->topic)return false;
 size_t bytes=strlen(p->topic);
 while(bytes&&strchr(".!?",p->topic[bytes-1]))p->topic[--bytes]=0;
 if(ug_ends(p->topic,"。"))p->topic[bytes-3]=0;
 p->valid=safe_topic(p->topic);return true;
}
static UgGenre genre_at(const LocaleGrammar *g,const char **s){
 for(int i=1;i<UG_GEN_COUNT;i++)if(g->genre[i]){
  const char *p=*s;if(ug_take_alias(&p,g->genre[i])){*s=p;return (UgGenre)i;}
 }return UG_GEN_NONE;
}
static bool message_binding(const LocaleGrammar *g,const char *s,UgWriting *p){
 UgAct act=UG_NO_ACT;
 for(int i=1;i<UG_ACT_COUNT;i++)if(g->act[i]){
  const char *z=s;if(ug_take_alias(&z,g->act[i])){act=(UgAct)i;s=z;break;}
 }
 if(act==UG_NO_ACT||!ug_take_alias(&s,g->recipient))return true;
 /* Recipient ends at the earliest bounded linkage phrase. User-supplied
  * proposition is retained verbatim, including its tense and modality. */
 const char *cut=NULL;size_t link=0;
 for(const char *a=g->action;*a;){
  const char *z=strchr(a,'|');size_t n=z?(size_t)(z-a):strlen(a);
  ChatBuf key={0};cb_add(&key," ");cb_addn(&key,a,n);cb_add(&key," ");char *k=cb_take(&key);
  if(!k)return false;
  const char *where=ug_find(s,k);free(k);
  if(where&&(!cut||where<cut)){cut=where;link=n+2;}
  if(!z)break;
  a=z+1;
 }
 if(!cut)return true;
 p->recipient=ug_operand(s,(size_t)(cut-s));
 p->action=ug_operand(cut+link,strlen(cut+link));
 if(!p->recipient||!p->action)return false;
 p->genre=UG_MESSAGE;p->act=act;p->recognized=true;
 size_t n=strlen(p->action);while(n&&strchr(".!?",p->action[n-1]))p->action[--n]=0;
 p->valid=safe_topic(p->recipient)&&safe_topic(p->action)&&(!p->explicit_count||p->count==1);
 return true;
}
static bool western_parse(const char *input,UgLocale l,UgWriting *p){
 const LocaleGrammar *g=&grammar[l];const char *s=input;
 if(!ug_take_alias(&s,g->commands))return true;
 size_t bytes=0;
 if(ug_parse_count(s,l,&p->count,&bytes)){
  p->explicit_count=true;s+=bytes;
  while(*s==' '||*s=='\t')s++;
 }else ug_take_alias(&s,g->article);
 for(size_t i=0;i<3;i++){
  /* Prefer a full genre alias over consuming a word as an adjective. */
  const char *temp=s;if(genre_at(g,&temp)!=UG_GEN_NONE)break;
  if(!ug_take_alias(&s,g->quantifier))break;
  if(!p->explicit_count&&ug_parse_count(s,l,&p->count,&bytes)){p->explicit_count=true;s+=bytes;while(*s==' ')s++;}
 }
 p->locale=l;const char *tail=s;UgGenre genre=genre_at(g,&tail);
 if(genre==UG_GEN_NONE)return message_binding(g,s,p);
 if(!ug_take_alias(&tail,g->topic_link)){
  if(*tail!=':')return true;
  tail++;
 }
 p->genre=genre;p->recognized=true;
 return bind_topic(p,tail,strlen(tail));
}
/* Dense languages have different word order and classifier placement. Each
 * adapter maps them to the same genre, requested count and opaque topic. */
static bool chinese_parse(const char *input,UgWriting *p){
 const LocaleGrammar *g=&grammar[UG_ZH];const char *s=input;
 if(!ug_take_alias(&s,g->commands))return true;
 size_t bytes=0;if(ug_parse_count(s,UG_ZH,&p->count,&bytes)){
  p->explicit_count=true;s+=bytes;ug_take_alias(&s,"个|条|项|份|道|种");
 }else ug_take_alias(&s,g->article);
 const char *probe=s;if(genre_at(g,&probe)==UG_GEN_NONE)ug_take_alias(&s,g->quantifier);
 p->locale=UG_ZH;
 if(ug_take_alias(&s,g->topic_link)){
  for(const char *at=s;*at;at++)if(!strncmp(at,"的",3)){
   const char *tail=at+3;UgGenre genre=genre_at(g,&tail);
   if(genre!=UG_GEN_NONE&&(!*tail||!strcmp(tail,"。"))){p->recognized=true;p->genre=genre;return bind_topic(p,s,(size_t)(at-s));}
  }
 }
 const char *tail=s;UgGenre genre=genre_at(g,&tail);
 if(genre!=UG_GEN_NONE&&ug_take_alias(&tail,"：|:|关于|面向")){p->recognized=true;p->genre=genre;return bind_topic(p,tail,strlen(tail));}
 return true;
}
static bool suffix_parse(const char *input,UgLocale l,UgWriting *p){
 const LocaleGrammar *g=&grammar[l];const char *end=input+strlen(input);
 size_t cut=0;
 for(const char *a=g->suffix;*a;){const char *z=strchr(a,'|');size_t n=z?(size_t)(z-a):strlen(a);
  char *tail=chat_slice(a,n);if(!tail)return false;
  if(n>cut&&ug_ends(input,tail))cut=n;
  free(tail);if(!z)break;a=z+1;
 }
 if(!cut)return true;
 char *head=chat_slice(input,(size_t)(end-input)-cut);if(!head)return false;
 char *trim=chat_trim(head);free(head);if(!trim)return false;
 p->locale=l;bool ok=true;
 for(const char *a=trim;*a&&!p->recognized;a++){
  if(((unsigned char)*a&0xc0)==0x80)continue;
  const char *tail=a;if(!ug_take_alias(&tail,g->topic_link))continue;
  size_t n=0,b=0;bool count=ug_parse_count(tail,l,&n,&b);if(count){
   tail+=b;while(*tail==' ')tail++;
   ug_take_alias(&tail,"個の|件の|つの|個|件|つ");
  }
  UgGenre genre=genre_at(g,&tail);
  if(genre==UG_GEN_NONE||*tail)continue;
  p->recognized=true;p->explicit_count=count;p->count=n;p->genre=genre;
  ok=bind_topic(p,trim,(size_t)(a-trim));
 }
 free(trim);return ok;
}
bool ug_writing_parse(const char *input,UgWriting *p){
 memset(p,0,sizeof *p);
 char *trim=chat_trim(input);if(!trim)return false;
 const char *s=trim;ug_take_alias(&s,"please|s'il vous plaît|por favor|пожалуйста|कृपया");
 bool ok=true;
 for(int l=UG_EN;ok&&l<=UG_HI&&!p->recognized;l++){
  p->count=0;p->explicit_count=false;p->locale=(UgLocale)l;
  ok=western_parse(s,(UgLocale)l,p);
 }
 if(ok&&!p->recognized){p->count=0;p->explicit_count=false;ok=chinese_parse(s,p);}
 if(ok&&!p->recognized){p->count=0;p->explicit_count=false;ok=suffix_parse(s,UG_HI,p);}
 if(ok&&!p->recognized){p->count=0;p->explicit_count=false;ok=suffix_parse(s,UG_JA,p);}
 if(p->recognized&&p->explicit_count&&(p->count==0||p->count>24))p->valid=false;
 free(trim);return ok;
}
void ug_writing_free(UgWriting *p){free(p->topic);free(p->recipient);free(p->action);memset(p,0,sizeof *p);}
