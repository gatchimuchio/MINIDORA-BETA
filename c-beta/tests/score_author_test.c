/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <stdio.h>
bool score_author_construct(const char*,char**,char**);
typedef struct {const char *input,*expect;} Case;
static const Case c[]={
 {"Write a resume for an apprentice mechanic.","[Full name]"},
 {"Rédigez un CV pour un technicien.","[Nom complet]"},
 {"Escribe un currículum para una estudiante.","[Nombre completo]"},
 {"Escreva um currículo para um operador.","[Nome completo]"},
 {"Scrivi un curriculum per un apprendista.","[Nome completo]"},
 {"составьте резюме для стажёра.","[Полное имя]"},
 {"एक रिज्यूमे लिखें।","[पूरा नाम]"},
 {"为初级工程师写一份简历。","[姓名]"},
 {"初任者向けの履歴書を作成してください。","[氏名]"},
 {"Create an itinerary for a mountain trip.","Before departure"},
 {"Rédigez un itinéraire pour un séjour.","Préparation"},
 {"Escribe un itinerario para una visita.","Preparación"},
 {"Escreva um itinerário para uma visita.","Preparação"},
 {"Scrivi un itinerario per una vacanza.","Preparazione"},
 {"составьте маршрут для поездки.","Подготовка"},
 {"यात्रा कार्यक्रम तैयार करें।","तैयारी"},
 {"制定一份旅行计划。","出发前"},
 {"旅行計画を作成してください。","出発前"},
 {"Draft a study plan for a new skill.","Verification"},
 {"Rédigez un plan d'étude pour les adultes.","Vérification"},
 {"Escribe un plan de acción para un proyecto.","Verificación"},
 {"Escreva um plano de projeto para uma equipa.","Verificação"},
 {"Scrivi un piano di studio per principianti.","Verifica"},
 {"составьте план действий для команды.","Проверка"},
 {"अध्ययन योजना बनाएं।","सत्यापन"},
 {"制定一个学习计划。","验证"},
 {"行動計画を作成してください。","検証"},
 {"Create a questionnaire about a workshop.","What obstacles have you encountered?"},
 {"Créez un questionnaire sur un atelier.","Quelles difficultés"},
 {"Crea un cuestionario sobre un taller.","Qué dificultades"},
 {"Crie um questionário sobre um curso.","dificuldades"},
 {"Crea un questionario per un corso.","difficoltà"},
 {"создайте анкету для семинара.","трудности"},
 {"प्रश्नावली बनाएं।","कठिनाइयाँ"},
 {"创建一个调查问卷。","障碍"},
 {"アンケートを作成してください。","困難"},
 {"新人技術者向けの学習計画を作成してください。","対象: 新人技術者"},
 {"設備点検に関するアンケートを作成してください。","対象: 設備点検"},
 {"京都旅行のための旅行日程を作成してください。","対象: 京都旅行"},
 {"नए कर्मचारियों के लिए अध्ययन योजना बनाएं।","विषय: नए कर्मचारियों\n"},
 {"为新员工制定学习计划。","主题: 新员工\n"},
 {"制定关于设备维护的学习计划。","主题: 设备维护\n"},
 {"Write a critique of the sentence \"All delays are unnecessary\".","All delays are unnecessary"},
 {"Escribe una crítica de la frase \"Todo es seguro\".","Todo es seguro"},
 {"Generate a question from the sentence \"The cat rested.\"","What is happening"},
 {"写一个问题，句子是“猫睡觉了”。","引用"},
 {"What is a resume?",NULL},
 {"Summarize the resume document.",NULL},
 {"Translate this travel plan.",NULL},
 {"Write a critique without a reference.",NULL},
 {"Tell me what \"write a resume\" means.",NULL},
 {"For apprentice mechanics, write a study plan.","Subject: apprentice mechanics\n"},
 {"About pump maintenance, create a questionnaire.","Subject: pump maintenance\n"},
 {"Pour les techniciens, rédigez un plan d'étude.","Sujet: les techniciens\n"},
 {"Para operarios, escribe un plan de acción.","Tema: operarios\n"},
 {"Write a study plan for apprentices using exactly five sentences.","Subject: apprentices\n"},
 {"Tell me what ‘write a resume’ means.",NULL},
 {"Write a study plan for apprentices with a title.","Subject: apprentices\n"},
 {"Create a questionnaire about \"pumps, valves\" in a table.","Subject: \"pumps, valves\"\n"},
 {"Write a study plan for \"safety: use exactly five steps\".","Subject: \"safety: use exactly five steps\"\n"},
 {"Rédigez un plan d'étude pour les techniciens avec un titre.","Sujet: les techniciens\n"},
 {"Escribe un plan de acción para operarios con un título.","Tema: operarios\n"},
 {"Escreva um plano de projeto para uma equipa com um título.","Tema: uma equipa\n"},
 {"Scrivi un piano di studio per principianti con un titolo.","Argomento: principianti\n"},
 {"Write a study plan for apprentices with a title","Subject: apprentices\n"},
 {"Write a study plan for apprentices with a title!","Subject: apprentices\n"},
 {"Write a study plan for apprentices with a title; keep it concise.","Subject: apprentices\n"},
 {"Write a study plan for apprentices with a titleholder.","Subject: apprentices with a titleholder\n"},
 {"Create a questionnaire about \"pumps in a table\" with a heading.","Subject: \"pumps in a table\"\n"},
 {"For apprentices, write a study plan in a table.","Subject: apprentices\n"},
 {"Rédigez un plan d'étude pour les techniciens avec un titre!","Sujet: les techniciens\n"},
 {"Escribe un plan de acción para operarios con un título","Tema: operarios\n"},
 {"Write a study plan regarding welding with a numbered list.","Subject: welding\n"},
 {"Write a study plan for apprentices with   a title.","Subject: apprentices\n"},
 {"Create a questionnaire about turbines in JSON.","Subject: turbines\n"},
 {"Concerning pumps: create a questionnaire.","Subject: pumps\n"},
 {"On the topic of bearings; write a study plan.","Subject: bearings\n"},
 {"Rédigez un plan d'étude au sujet de la maintenance avec des puces.","Sujet: la maintenance\n"},
 {"Escribe un plan de acción acerca de la seguridad con viñetas.","Tema: la seguridad\n"},
 {"Escreva um plano de projeto a respeito de bombas em JSON.","Tema: bombas\n"},
 {"Scrivi un piano di studio a proposito di pompe con punti elenco.","Argomento: pompe\n"},
 {"Create a questionnaire about \"pumps in JSON\" in markdown.","Subject: \"pumps in JSON\"\n"},
 {"Create a questionnaire about \"wind, solar\" with headings.","Subject: \"wind, solar\"\n"},
 {"Write a study plan for \"materials in plain text\" in plain text.","Subject: \"materials in plain text\"\n"},
 {"Write a study plan for   apprentices as a numbered list.","Subject: apprentices\n"},
 {"Write a study plan on  the  topic of lubrication as a table.","Subject: lubrication\n"},
 {"Rédigez un plan d'étude au  sujet de la soudure sous forme de liste.","Sujet: la soudure\n"},
 {"Escribe un plan de acción acerca de \"carga, descarga\" como lista.","Tema: \"carga, descarga\"\n"},
 {"Escreva um plano de projeto para motores em texto simples.","Tema: motores\n"},
 {"Scrivi un piano di studio per pompe come elenco.","Argomento: pompe\n"},
 {"Create a questionnaire about \"valves\" in JSON.","Subject: \"valves\"\n"},
 {"Write a study plan for apprentices without a titleholder.","Subject: apprentices without a titleholder\n"},
 {"About   pumps, create a questionnaire in plain text.","Subject: pumps\n"},
 {"On  the  topic of welding, write a study plan in a table.","Subject: welding\n"},
 {"For   apprentices, write a study plan with a title.","Subject: apprentices\n"},
 {"Write a study plan for apprentices in a single paragraph.","Subject: apprentices\n"},
 {"Create a questionnaire about pumps as a bulleted list.","Subject: pumps\n"},
 {"Rédigez un plan d'étude pour les techniciens sans titre.","Sujet: les techniciens\n"},
 {"Escribe un plan de acción para operarios sin título.","Tema: operarios\n"},
 {"Scrivi un piano di studio per pompe senza titolo.","Argomento: pompe\n"},
 {"Write a study plan for apprentices without headingsmiths.","Subject: apprentices without headingsmiths\n"},
};
int main(void){size_t pass=0;
 for(size_t i=0;i<sizeof c/sizeof *c;i++){
   char *text=NULL,*proof=NULL;bool ok=score_author_construct(c[i].input,&text,&proof);
   bool match=ok&&(c[i].expect?(text&&proof&&strstr(text,c[i].expect)):!text);
   if(!match)fprintf(stderr,"case %zu prompt=%s out=%s\n",i,c[i].input,text?text:"(null)");else pass++;
   free(text);free(proof);
 }
 printf("Multilingual practical author %zu/%zu\n",pass,sizeof c/sizeof *c);
 size_t runtime=0;static const Case ordinary[]={
   {"Write a resume for an apprentice mechanic.","[Full name]"},
   {"Create an itinerary for a mountain trip.","Before departure"},
   {"Rédigez un CV pour un technicien.","[Nom complet]"},
   {"Write a study plan for a new skill.","Verification"},
   {"新人技術者向けの学習計画を作成してください。","対象: 新人技術者"},
   {"Create a questionnaire about a workshop.","What obstacles"},
   {"For apprentice mechanics, write a study plan.","Subject: apprentice mechanics"},
   {"Generate a question from the sentence \"The animal slept.\"","What is happening"},
   {"Write a study plan for apprentices with a title.","Subject: apprentices"},
   {"Write a study plan regarding welding with a numbered list.","Subject: welding"},
   {"Create a questionnaire about \"valves, pumps\" in a table.","Subject: \"valves, pumps\""},
   {"For   apprentices, write a study plan with a title.","Subject: apprentices"},
 };
 for(size_t i=0;i<sizeof ordinary/sizeof *ordinary;i++){
   MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
   MdChat*m=md_chat_open(&cfg);MdChatReply r={0};
   bool good=m&&md_chat_turn(m,ordinary[i].input,&r)&&r.resolved&&r.text&&strstr(r.text,ordinary[i].expect);
   if(!good)fprintf(stderr,"ordinary %zu: %s\n",i,r.text?r.text:"(null)");else runtime++;
   md_chat_reply_free(&r);if(m)md_chat_close(m);
 }
 printf("Practical author ordinary entry %zu/%zu\n",runtime,sizeof ordinary/sizeof *ordinary);
 MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
 MdChat*m=md_chat_open(&cfg);MdChatReply a={0},b={0};
 bool retained=m&&md_chat_turn(m,"Write a resume for an apprentice mechanic. Use exactly one word.",&a)&&!a.resolved&&m->retry_form.base&&strstr(m->retry_form.base,"[Full name]")&&
     md_chat_turn(m,"Your response should contain a title wrapped in double angular brackets.",&b)&&!b.resolved&&m->retry_form.base&&strstr(m->retry_form.base,"[Full name]");
 if(!retained)fprintf(stderr,"retry: %s / %s\n",a.text?a.text:"null",b.text?b.text:"null");
 printf("Practical draft retention %d/1\n",(int)retained);
 md_chat_reply_free(&a);md_chat_reply_free(&b);if(m)md_chat_close(m);
 return pass==sizeof c/sizeof *c&&runtime==sizeof ordinary/sizeof *ordinary&&retained?0:1;
}
