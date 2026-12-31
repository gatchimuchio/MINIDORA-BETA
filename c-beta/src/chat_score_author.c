/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* Source-independent practical writing. A plan is an intended operation,
 * not a claim about the world; an unprovided fact is a fillable coordinate.
 * Each artifact has its own meaning-bearing structure, rendered in the
 * language of the request. Source-only, factual and revision tasks stay
 * with their existing owners. */
typedef enum {SA_RESUME,SA_TRAVEL,SA_PLAN,SA_SURVEY,SA_CRITIQUE,SA_QUESTION,SA_COUNT} SaGenre;
typedef enum {SA_EN,SA_FR,SA_ES,SA_PT,SA_IT,SA_RU,SA_HI,SA_ZH,SA_JA,SA_LANGS} SaLocale;
typedef struct {
    const char *actions,*genres[SA_COUNT],*heads[SA_COUNT],*subject,*unknown;
    const char *resume,*travel,*plan,*survey,*critique,*question;
} SaLanguage;
static const SaLanguage languages[SA_LANGS]={
[SA_EN]={
 "write|draft|create|prepare|design|generate|make|develop|give|provide|plan|compose|ask|help",
 {"resume|résumé|curriculum vitae|cv","itinerary|travel plan|trip plan","action plan|project plan|study plan|work plan|implementation plan|checklist","survey|questionnaire","critique|critical review|evaluate the following|critically assess","ask a question|generate a question|write a question|formulate a question"},
 {"Résumé","Travel itinerary","Work plan","Questionnaire","Critical assessment","Question"},
 "Subject","To be completed",
 "Contact details\n[Full name]\n[Address]\n[City and postal code]\n[Telephone]\n[Email]\n[Professional profile]\n\nCareer objective\n[Position sought]\nDescribe what you can contribute to the role and which skills you want to develop.\n\nEducation\n[School or institution]\n[Qualification]\n[Completion date]\n[Relevant subjects]\n\nExperience\n[Organization]\n[Role]\n[Dates]\n[Responsibilities and demonstrated results]\n\nProjects\n[Project name]\n[Your contribution]\n[Outcome]\n\nSkills\n[Technical skills]\n[Communication skills]\n[Languages]\n\nAdditional information\n[Availability]\n[Certifications]\n[References upon request]",
 "Before departure\nConfirm the intended dates and the destination. Set a daily budget and record travel documents and accommodation details.\n\nArrival\nAllow time for transfer and check-in. Reserve the first evening for a short walk and rest.\n\nExploration\nGroup nearby places into manageable visits. Choose one main activity in the morning and another in the afternoon. Leave time for meals and local transportation.\n\nCulture and learning\nChoose a museum, a historic site or a cultural activity that fits your interests. Check opening hours and accessibility before booking.\n\nFlexible day\nKeep a day or part of a day available for weather changes, unexpected delays or personal interests.\n\nReturn\nCheck departure arrangements and allow a buffer for travel to the station or airport. Keep tickets, reservations and emergency contact information accessible.",
 "Purpose\nDefine the concrete result and why it is needed. Document the intended audience or beneficiary.\n\nScope\nIdentify what is included, what is excluded and which assumptions need confirmation.\n\nPreparation\nCollect the information, resources and permissions required. Assign ownership for the work.\n\nExecution\nBreak the work into milestones with measurable deliverables. Start with prerequisites and record changes as they occur.\n\nVerification\nCompare each deliverable with its requirement. Record evidence, exceptions and outstanding work.\n\nCompletion\nReview the results, resolve critical issues and confirm the next action with the person responsible.",
 "Purpose\nExplain the purpose of this questionnaire and how responses will be used. Participation should be voluntary.\n\nQuestions\n1. What is your experience with this subject?\n2. How frequently do you encounter it?\n3. Which aspects are most important to you?\n4. What obstacles have you encountered?\n5. How satisfied are you with the current arrangement?\n6. What improvement would have the greatest value?\n7. What resources or information would help?\n8. Is there anything else you would like to share?\n\nResponse options\nWhere a rating is appropriate use a consistent scale. Include an option for uncertainty or non-applicability.",
 "Claim and scope\nThe quoted assertion is the object of evaluation. Distinguish a descriptive statement from a recommendation or general rule. Determine which circumstances the stated claim actually covers.\n\nSupporting grounds\nA conclusion needs premises that are relevant and independently defensible. Ask what evidence supports the claim and whether it establishes necessity, sufficiency or only an example.\n\nLimitations\nConsider an alternative interpretation and a counterexample in which the stated conditions hold but the conclusion does not. Consider whether a missing condition could explain that result.\n\nConsequences\nEvaluate the practical implications if the claim is adopted. Identify affected parties, avoidable risks and reasonable alternatives.\n\nAssessment\nThe strength of the conclusion depends on its demonstrated premises and scope. A qualified formulation may be more defensible than an unconditional one.",
 "What is happening or being described in the quoted sentence?"
},
[SA_FR]={
 "écrivez|ecrivez|rédigez|redigez|créez|creez|préparez|preparez|concevez|générez|generez|faites|prévoyez|prevoyez|formulez|posez|donnez|écrire|rédiger",
 {"cv|curriculum vitae","itinéraire|itineraire|programme de voyage|voyage","plan d'action|plan de projet|plan d'étude|liste de contrôle","questionnaire|sondage","critique|analyse critique|évaluez la phrase","posez une question|formulez une question|générez une question"},
 {"Curriculum vitae","Itinéraire de voyage","Plan de travail","Questionnaire","Analyse critique","Question"},
 "Sujet","À compléter",
 "Coordonnées\n[Nom complet]\n[Adresse]\n[Ville et code postal]\n[Téléphone]\n[Courriel]\n[Profil professionnel]\n\nObjectif professionnel\n[Poste recherché]\nPrésentez les compétences utiles au poste et les objectifs de votre développement.\n\nFormation\n[Établissement]\n[Diplôme]\n[Date]\n[Matières pertinentes]\n\nExpérience\n[Organisation]\n[Fonction]\n[Période]\n[Responsabilités et résultats]\n\nProjets\n[Projet]\n[Contribution]\n[Résultat]\n\nCompétences\n[Compétences techniques]\n[Communication]\n[Langues]\n\nInformations complémentaires\n[Disponibilité]\n[Certifications]\n[Références]",
 "Préparation\nConfirmez les dates et la destination. Fixez un budget et vérifiez les documents et les réservations.\n\nArrivée\nPrévoyez du temps pour le transfert et l'installation. Gardez la première soirée pour une promenade et du repos.\n\nDécouverte\nRegroupez les visites proches. Choisissez une activité principale le matin et une autre l'après-midi. Prévoyez les repas et les déplacements.\n\nCulture\nChoisissez une exposition, un musée ou une activité culturelle selon vos intérêts. Vérifiez les horaires avant de réserver.\n\nMarge de liberté\nGardez une journée flexible pour la météo, les retards ou les découvertes inattendues.\n\nRetour\nVérifiez le trajet de départ et conservez les billets et les contacts nécessaires.",
 "Objectif\nDéfinissez le résultat attendu et ses bénéficiaires.\n\nPérimètre\nDistinguez les tâches incluses et exclues ainsi que les hypothèses à vérifier.\n\nPréparation\nRassemblez les ressources et les autorisations nécessaires. Attribuez les responsabilités.\n\nExécution\nDivisez le travail en étapes et associez un résultat mesurable à chacune.\n\nVérification\nComparez les résultats aux exigences et conservez les preuves.\n\nClôture\nTraitez les anomalies et confirmez la prochaine action.",
 "Objectif\nExpliquez le but et l'utilisation des réponses. La participation doit rester volontaire.\n\nQuestions\n1. Quelle expérience avez-vous de ce sujet ?\n2. À quelle fréquence le rencontrez-vous ?\n3. Quels aspects vous paraissent essentiels ?\n4. Quelles difficultés avez-vous rencontrées ?\n5. Quel est votre niveau de satisfaction ?\n6. Quelle amélioration serait la plus utile ?\n7. Quelles informations vous aideraient ?\n8. Souhaitez-vous ajouter autre chose ?\n\nRéponses\nProposez une échelle cohérente et une option pour les cas non applicables.",
 "Affirmation et portée\nDistinguez une description d'une recommandation. Précisez les circonstances couvertes par l'affirmation citée.\n\nJustification\nLes prémisses doivent être pertinentes et vérifiables indépendamment. Il faut distinguer un exemple d'une démonstration de nécessité.\n\nLimites\nCherchez une interprétation alternative et un contre-exemple. Une condition manquante peut limiter la portée de la conclusion.\n\nConséquences\nÉvaluez les effets pratiques et les personnes concernées. Examinez les solutions de remplacement.\n\nAppréciation\nLa solidité de la conclusion dépend des prémisses établies et du domaine d'application.",
 "Que se passe-t-il ou que décrit la phrase citée ?"
},
[SA_ES]={
 "escribe|escriba|redacta|redacte|crea|cree|prepara|prepare|diseña|diseñe|genera|genere|haz|haga|planea|planifica|formula|plantea|dame|escribir|redactar|planificar",
 {"currículum|curriculum|hoja de vida|cv","itinerario|plan de viaje|viaje","plan de acción|plan de proyecto|plan de estudio|lista de verificación","encuesta|cuestionario","crítica|critica|análisis crítico|analisis critico","haz una pregunta|formula una pregunta|plantea una pregunta|genera una pregunta"},
 {"Currículum vitae","Itinerario de viaje","Plan de trabajo","Cuestionario","Análisis crítico","Pregunta"},
 "Tema","Por completar",
 "Contacto\n[Nombre completo]\n[Dirección]\n[Ciudad y código postal]\n[Teléfono]\n[Correo electrónico]\n[Perfil profesional]\n\nObjetivo\n[Puesto solicitado]\nExplica qué habilidades aportarás y qué quieres desarrollar.\n\nFormación\n[Institución]\n[Título]\n[Fecha]\n[Asignaturas relevantes]\n\nExperiencia\n[Organización]\n[Cargo]\n[Fechas]\n[Responsabilidades y resultados]\n\nProyectos\n[Proyecto]\n[Contribución]\n[Resultado]\n\nHabilidades\n[Habilidades técnicas]\n[Comunicación]\n[Idiomas]\n\nInformación adicional\n[Disponibilidad]\n[Certificaciones]\n[Referencias]",
 "Preparación\nConfirma las fechas y el destino. Fija un presupuesto y comprueba los documentos y las reservas.\n\nLlegada\nReserva tiempo para el traslado y el alojamiento. Deja la primera tarde para un paseo y descanso.\n\nExploración\nAgrupa las visitas próximas. Elige una actividad por la mañana y otra por la tarde. Prevé comidas y transporte.\n\nCultura\nSelecciona un museo, un lugar histórico o una actividad cultural conforme a tus intereses. Verifica sus horarios.\n\nFlexibilidad\nDeja un día abierto para cambios meteorológicos o nuevas posibilidades.\n\nRegreso\nConfirma el transporte de salida y conserva los billetes y contactos necesarios.",
 "Objetivo\nDefine el resultado esperado y las personas beneficiarias.\n\nAlcance\nDistingue las tareas incluidas, excluidas y las hipótesis pendientes.\n\nPreparación\nReúne los recursos y permisos. Asigna responsables.\n\nEjecución\nDivide el trabajo en etapas con resultados medibles.\n\nVerificación\nCompara los resultados con los requisitos y registra las pruebas.\n\nCierre\nResuelve las incidencias y confirma la siguiente acción.",
 "Propósito\nExplica el uso de las respuestas. La participación debe ser voluntaria.\n\nPreguntas\n1. ¿Qué experiencia tienes con el tema?\n2. ¿Con qué frecuencia lo encuentras?\n3. ¿Qué aspectos son importantes?\n4. ¿Qué dificultades has encontrado?\n5. ¿Cuál es tu grado de satisfacción?\n6. ¿Qué mejora sería más útil?\n7. ¿Qué información te ayudaría?\n8. ¿Quieres añadir algo?\n\nRespuestas\nUtiliza una escala coherente y una opción de no aplicación.",
 "Afirmación y alcance\nDistingue una descripción de una recomendación. Determina las circunstancias que abarca la afirmación citada.\n\nFundamentos\nLas premisas deben ser pertinentes y verificables. Distingue un ejemplo de una demostración de necesidad.\n\nLimitaciones\nConsidera una interpretación alternativa y un contraejemplo. Examina las condiciones que faltan.\n\nConsecuencias\nEvalúa los efectos prácticos, las personas afectadas y las alternativas.\n\nEvaluación\nLa solidez de la conclusión depende de sus premisas demostradas y del alcance definido.",
 "¿Qué sucede o qué se describe en la frase citada?"
},
[SA_PT]={
 "escreva|escreve|redija|redige|crie|cria|prepare|prepara|elabore|elabora|gere|gera|faça|faz|planeje|planeia|formule|escrever|redigir",
 {"currículo|curriculo|curriculum|cv","itinerário|itinerario|roteiro de viagem|viagem","plano de ação|plano de projecto|plano de projeto|plano de estudo|lista de verificação","questionário|questionario|sondagem|inquérito","crítica|critica|análise crítica","faça uma pergunta|formule uma pergunta|gere uma pergunta"},
 {"Currículo","Itinerário de viagem","Plano de trabalho","Questionário","Análise crítica","Pergunta"},
 "Tema","A preencher",
 "Contacto\n[Nome completo]\n[Endereço]\n[Cidade e código postal]\n[Telefone]\n[Email]\n[Perfil profissional]\n\nObjetivo\n[Cargo pretendido]\nIndique as competências relevantes e os objetivos de desenvolvimento.\n\nFormação\n[Instituição]\n[Qualificação]\n[Data]\n[Disciplinas relevantes]\n\nExperiência\n[Organização]\n[Função]\n[Período]\n[Responsabilidades e resultados]\n\nProjetos\n[Projeto]\n[Contribuição]\n[Resultado]\n\nCompetências\n[Competências técnicas]\n[Comunicação]\n[Idiomas]\n\nInformações adicionais\n[Disponibilidade]\n[Certificações]\n[Referências]",
 "Preparação\nConfirme as datas e o destino. Defina um orçamento e verifique os documentos e as reservas.\n\nChegada\nReserve tempo para a deslocação e a instalação. Deixe a primeira noite para descanso.\n\nExploração\nAgrupe as visitas próximas. Escolha uma atividade de manhã e outra à tarde. Planeie refeições e deslocações.\n\nCultura\nEscolha um museu, um local histórico ou uma atividade cultural. Verifique os horários antes de reservar.\n\nFlexibilidade\nDeixe um dia aberto para mudanças de tempo ou novas descobertas.\n\nRegresso\nConfirme o transporte de partida e mantenha os bilhetes e os contactos acessíveis.",
 "Objetivo\nDefina o resultado esperado e os beneficiários.\n\nÂmbito\nIdentifique as tarefas incluídas e excluídas e as hipóteses a verificar.\n\nPreparação\nReúna os recursos e as permissões. Atribua responsabilidades.\n\nExecução\nDivida o trabalho em etapas com resultados mensuráveis.\n\nVerificação\nCompare os resultados com os requisitos e registe as provas.\n\nConclusão\nResolva os problemas e confirme a próxima ação.",
 "Objetivo\nExplique o uso das respostas e assegure a participação voluntária.\n\nPerguntas\n1. Qual é a sua experiência com o tema?\n2. Com que frequência o encontra?\n3. Que aspetos considera importantes?\n4. Que dificuldades encontrou?\n5. Qual é o seu grau de satisfação?\n6. Qual melhoria seria mais útil?\n7. Que informações ajudariam?\n8. Deseja acrescentar algo?\n\nRespostas\nUse uma escala coerente e uma opção não aplicável.",
 "Afirmação e âmbito\nDistinga uma descrição de uma recomendação. Delimite as circunstâncias cobertas pela afirmação citada.\n\nFundamentos\nAs premissas devem ser relevantes e verificáveis. Distinga exemplos de demonstrações de necessidade.\n\nLimitações\nConsidere outra interpretação e um contraexemplo. Identifique condições ausentes.\n\nConsequências\nAvalie os efeitos práticos, as partes afetadas e as alternativas.\n\nAvaliação\nA força da conclusão depende das premissas demonstradas e do âmbito definido.",
 "O que acontece ou o que é descrito na frase citada?"
},
[SA_IT]={
 "scrivi|scriva|redigi|rediga|crea|crei|prepara|prepari|elabora|genera|fai|pianifica|formula|poni|scrivere|redigere",
 {"curriculum|curricolo|cv","itinerario|programma di viaggio|viaggio","piano d'azione|piano di progetto|piano di studio|lista di controllo","sondaggio|questionario","critica|analisi critica","fai una domanda|formula una domanda|genera una domanda|poni una domanda"},
 {"Curriculum","Itinerario di viaggio","Piano di lavoro","Questionario","Analisi critica","Domanda"},
 "Argomento","Da completare",
 "Contatti\n[Nome completo]\n[Indirizzo]\n[Città e CAP]\n[Telefono]\n[Email]\n[Profilo professionale]\n\nObiettivo\n[Posizione desiderata]\nIndica le competenze rilevanti e gli obiettivi di sviluppo.\n\nFormazione\n[Istituto]\n[Titolo]\n[Data]\n[Materie pertinenti]\n\nEsperienza\n[Organizzazione]\n[Ruolo]\n[Periodo]\n[Responsabilità e risultati]\n\nProgetti\n[Progetto]\n[Contributo]\n[Risultato]\n\nCompetenze\n[Competenze tecniche]\n[Comunicazione]\n[Lingue]\n\nAltre informazioni\n[Disponibilità]\n[Certificazioni]\n[Referenze]",
 "Preparazione\nConferma le date e la destinazione. Definisci un budget e verifica documenti e prenotazioni.\n\nArrivo\nPrevedi tempo per il trasferimento e la sistemazione. Lascia la prima serata al riposo.\n\nEsplorazione\nRaggruppa le visite vicine. Scegli un'attività al mattino e una al pomeriggio. Prevedi pasti e trasporti.\n\nCultura\nScegli un museo, un luogo storico o un'attività culturale. Verifica gli orari.\n\nFlessibilità\nLascia una giornata libera per il maltempo o le scoperte inaspettate.\n\nRitorno\nConferma i trasporti di partenza e conserva biglietti e contatti.",
 "Obiettivo\nDefinisci il risultato atteso e i destinatari.\n\nAmbito\nDistingui le attività incluse, escluse e le ipotesi da verificare.\n\nPreparazione\nRaccogli risorse e permessi. Assegna le responsabilità.\n\nEsecuzione\nDividi il lavoro in fasi con risultati misurabili.\n\nVerifica\nConfronta i risultati con i requisiti e conserva le prove.\n\nConclusione\nRisolvi le anomalie e conferma la prossima azione.",
 "Finalità\nSpiega lo scopo e l'uso delle risposte. La partecipazione deve essere volontaria.\n\nDomande\n1. Quale esperienza hai con questo argomento?\n2. Quanto spesso lo incontri?\n3. Quali aspetti sono importanti?\n4. Quali difficoltà hai incontrato?\n5. Qual è il tuo livello di soddisfazione?\n6. Quale miglioramento sarebbe più utile?\n7. Quali informazioni aiuterebbero?\n8. Vuoi aggiungere qualcosa?\n\nRisposte\nUtilizza una scala coerente e un'opzione non applicabile.",
 "Affermazione e ambito\nDistingui una descrizione da una raccomandazione. Delimita le circostanze coperte dall'affermazione citata.\n\nFondamenti\nLe premesse devono essere pertinenti e verificabili. Distingui un esempio da una dimostrazione di necessità.\n\nLimiti\nConsidera interpretazioni alternative e controesempi. Individua le condizioni mancanti.\n\nConseguenze\nValuta gli effetti pratici, le persone coinvolte e le alternative.\n\nValutazione\nLa solidità della conclusione dipende dalle premesse dimostrate e dall'ambito definito.",
 "Che cosa accade o viene descritto nella frase citata?"
},
[SA_RU]={
 "напишите|напиши|составьте|составь|создайте|создай|подготовьте|подготовь|разработайте|разработай|спланируйте|спланируй|сформулируйте|задайте|написать|составить",
 {"резюме|cv","маршрут|план путешествия|путешествие|поездку","план действий|план проекта|учебный план|контрольный список","опрос|анкета|анкету|опросник","критику|критический анализ|критическая оценка","задайте вопрос|сформулируйте вопрос|задай вопрос"},
 {"Резюме","Маршрут путешествия","План работы","Анкета","Критическая оценка","Вопрос"},
 "Тема","Заполнить",
 "Контакты\n[Полное имя]\n[Адрес]\n[Город и индекс]\n[Телефон]\n[Электронная почта]\n[Профессиональный профиль]\n\nЦель\n[Желаемая должность]\nУкажите полезные навыки и цели развития.\n\nОбразование\n[Учебное заведение]\n[Квалификация]\n[Дата]\n[Предметы]\n\nОпыт\n[Организация]\n[Должность]\n[Период]\n[Обязанности и результаты]\n\nПроекты\n[Название проекта]\n[Вклад]\n[Результат]\n\nНавыки\n[Технические навыки]\n[Коммуникация]\n[Языки]\n\nДополнительно\n[Доступность]\n[Сертификаты]\n[Рекомендации]",
 "Подготовка\nУточните даты и место назначения. Определите бюджет и проверьте документы и бронирования.\n\nПрибытие\nОставьте время на дорогу и заселение. Первый вечер посвятите прогулке и отдыху.\n\nЗнакомство с местом\nСгруппируйте ближайшие места. Выберите занятие на утро и другое на день. Учтите питание и транспорт.\n\nКультура\nВыберите музей, историческое место или культурное мероприятие. Проверьте часы работы.\n\nСвободное время\nОставьте резерв на погоду, задержки и новые впечатления.\n\nВозвращение\nУточните транспорт и держите билеты и контакты под рукой.",
 "Цель\nОпределите ожидаемый результат и его получателей.\n\nГраницы\nУточните включённые и исключённые задачи и проверяемые предположения.\n\nПодготовка\nСоберите ресурсы и разрешения. Назначьте ответственных.\n\nВыполнение\nРазделите работу на этапы с измеримыми результатами.\n\nПроверка\nСопоставьте результаты с требованиями и сохраните доказательства.\n\nЗавершение\nУстраните проблемы и подтвердите следующее действие.",
 "Цель\nОбъясните использование ответов. Участие должно быть добровольным.\n\nВопросы\n1. Каков ваш опыт по этой теме?\n2. Как часто вы с ней сталкиваетесь?\n3. Какие стороны наиболее важны?\n4. Какие трудности возникали?\n5. Насколько вы удовлетворены?\n6. Какое улучшение принесло бы пользу?\n7. Какая информация нужна?\n8. Хотите ли вы что-либо добавить?\n\nОтветы\nИспользуйте единую шкалу и вариант неприменимости.",
 "Утверждение и область применения\nОтделите описание от рекомендации. Определите условия приведённого утверждения.\n\nОснования\nПредпосылки должны быть относящимися к делу и проверяемыми. Отличайте пример от доказательства необходимости.\n\nОграничения\nРассмотрите альтернативное толкование и контрпример. Выявите недостающие условия.\n\nПоследствия\nОцените практические эффекты, затронутые стороны и альтернативы.\n\nОценка\nОбоснованность вывода зависит от доказанных предпосылок и области применения.",
 "Что происходит или что описано в приведённом предложении?"
},
[SA_HI]={
 "लिखें|लिखो|लिखिए|बनाएं|बनाइए|तैयार करें|तैयार कीजिए|रचें|योजना|रूपरेखा|पूछें|पूछिए|दीजिए|बनाना|लिखना",
 {"रिज़्यूमे|रिज्यूमे|बायोडाटा|सीवी|जीवनवृत्त","यात्रा कार्यक्रम|यात्रा की योजना|यात्रा|यात्रा मार्ग","कार्य योजना|परियोजना योजना|अध्ययन योजना|चेकलिस्ट","प्रश्नावली|सर्वेक्षण","आलोचना|आलोचनात्मक समीक्षा|समीक्षा","एक प्रश्न पूछें|प्रश्न पूछिए|प्रश्न बनाएं|सवाल पूछें"},
 {"जीवनवृत्त","यात्रा कार्यक्रम","कार्य योजना","प्रश्नावली","आलोचनात्मक समीक्षा","प्रश्न"},
 "विषय","भरना बाकी है",
 "संपर्क\n[पूरा नाम]\n[पता]\n[शहर और पिन कोड]\n[फ़ोन]\n[ईमेल]\n[व्यावसायिक परिचय]\n\nउद्देश्य\n[आवेदित पद]\nप्रासंगिक कौशल और विकास के लक्ष्य लिखें।\n\nशिक्षा\n[संस्थान]\n[योग्यता]\n[तिथि]\n[संबंधित विषय]\n\nअनुभव\n[संगठन]\n[भूमिका]\n[समयावधि]\n[जिम्मेदारियाँ और परिणाम]\n\nपरियोजनाएँ\n[परियोजना]\n[योगदान]\n[परिणाम]\n\nकौशल\n[तकनीकी कौशल]\n[संचार]\n[भाषाएँ]\n\nअन्य जानकारी\n[उपलब्धता]\n[प्रमाणपत्र]\n[संदर्भ]",
 "तैयारी\nतिथियाँ और गंतव्य सुनिश्चित करें। बजट तय करें और दस्तावेज़ तथा आरक्षण जाँचें।\n\nआगमन\nस्थानांतरण और ठहरने के लिए पर्याप्त समय रखें। पहली शाम घूमने और आराम करने के लिए रखें।\n\nस्थल भ्रमण\nआसपास के स्थानों को एक समूह में रखें। सुबह और दोपहर में एक मुख्य गतिविधि चुनें। भोजन और परिवहन का समय रखें।\n\nसंस्कृति\nअपनी रुचि के अनुसार संग्रहालय या सांस्कृतिक गतिविधि चुनें। समय और उपलब्धता की जाँच करें।\n\nलचीला समय\nमौसम, देरी या नई रुचियों के लिए समय बचाएँ।\n\nवापसी\nप्रस्थान की व्यवस्था सुनिश्चित करें और टिकट तथा संपर्क जानकारी पास रखें।",
 "उद्देश्य\nअपेक्षित परिणाम और लाभार्थी निर्धारित करें।\n\nकार्यक्षेत्र\nशामिल और बाहर के कार्यों तथा जाँचने योग्य मान्यताओं को अलग करें।\n\nतैयारी\nसंसाधन और अनुमति जुटाएँ। जिम्मेदारी निर्धारित करें।\n\nकार्यान्वयन\nकार्य को मापने योग्य चरणों में विभाजित करें।\n\nसत्यापन\nपरिणामों की आवश्यकताओं से तुलना करें और प्रमाण रखें।\n\nसमापन\nसमस्याएँ सुलझाएँ और अगला कार्य तय करें।",
 "उद्देश्य\nउत्तर के उपयोग की जानकारी दें। भागीदारी स्वैच्छिक होनी चाहिए।\n\nप्रश्न\n1. इस विषय के साथ आपका अनुभव क्या है?\n2. आप इससे कितनी बार जुड़ते हैं?\n3. कौन से पहलू महत्वपूर्ण हैं?\n4. क्या कठिनाइयाँ आई हैं?\n5. आप कितने संतुष्ट हैं?\n6. कौन सा सुधार अधिक उपयोगी होगा?\n7. कौन सी जानकारी मदद करेगी?\n8. क्या आप कुछ और जोड़ना चाहेंगे?\n\nउत्तर\nसमान मापदंड और लागू न होने का विकल्प दें।",
 "कथन और सीमा\nविवरण और अनुशंसा के बीच अंतर करें। उद्धृत कथन किन परिस्थितियों पर लागू होता है यह तय करें।\n\nआधार\nआधार प्रासंगिक और स्वतंत्र रूप से सत्यापित होने चाहिए। उदाहरण और आवश्यकता के प्रमाण में अंतर करें।\n\nसीमाएँ\nवैकल्पिक व्याख्या और प्रतिउदाहरण पर विचार करें। अनुपस्थित शर्तों को पहचानें।\n\nपरिणाम\nव्यावहारिक प्रभाव, प्रभावित पक्ष और विकल्पों का मूल्यांकन करें।\n\nनिष्कर्ष\nनिष्कर्ष की मजबूती प्रमाणित आधार और उसके कार्यक्षेत्र पर निर्भर है।",
 "उद्धृत वाक्य में क्या हो रहा है या क्या वर्णित है?"
},
[SA_ZH]={
 "写|撰写|制作|设计|制定|准备|生成|编写|安排|规划|创建|提出|给我",
 {"简历|履历|求职简历","行程|旅行计划|旅游计划|旅程|行程安排","行动计划|项目计划|学习计划|工作计划|检查清单","问卷|调查表|调查问卷","批评|批判性分析|评论|评价","提出一个问题|问一个问题|生成一个问题|写一个问题"},
 {"简历","旅行行程","工作计划","调查问卷","批判性分析","问题"},
 "主题","待填写",
 "联系方式\n[姓名]\n[地址]\n[城市和邮编]\n[电话]\n[电子邮件]\n[个人简介]\n\n求职目标\n[目标职位]\n说明与职位相关的技能和发展目标。\n\n教育经历\n[学校]\n[学历或资格]\n[毕业时间]\n[相关课程]\n\n工作经历\n[组织名称]\n[岗位]\n[任职期间]\n[职责与成果]\n\n项目经历\n[项目名称]\n[个人贡献]\n[项目成果]\n\n技能\n[技术技能]\n[沟通技能]\n[语言]\n\n其他信息\n[可入职时间]\n[证书]\n[推荐人]",
 "出发前\n确认出行日期和目的地。确定每日预算并检查证件、交通和住宿预订。\n\n抵达\n为交通和入住保留时间。第一晚安排散步和休息。\n\n探索\n把相邻景点安排在一起。上午和下午各安排一项主要活动。保留用餐和交通时间。\n\n文化体验\n根据兴趣选择博物馆、历史场所或文化活动。预订前确认开放时间和便利条件。\n\n灵活安排\n预留时间应对天气变化、延误和临时发现。\n\n返程\n确认返程交通并保留前往车站或机场的时间。随身保存票据和必要联系人信息。",
 "目标\n确定具体成果以及受益对象。\n\n范围\n区分包含和不包含的任务以及需要验证的假设。\n\n准备\n收集必要信息、资源和权限并确定负责人。\n\n实施\n将任务分成可测量的阶段成果。\n\n验证\n根据要求检查成果并记录证据。\n\n结束\n解决重要问题并确认下一步行动。",
 "目的\n说明收集答案的用途并尊重自愿参与。\n\n问题\n1. 您对这个主题有什么经验？\n2. 您多久接触一次？\n3. 哪些方面最重要？\n4. 您遇到过哪些障碍？\n5. 您对现状有多满意？\n6. 哪种改进最有价值？\n7. 哪些信息能提供帮助？\n8. 您还有其他意见吗？\n\n回答方式\n使用一致的评分尺度并允许选择不适用。",
 "主张与范围\n区分描述性命题和行动建议。明确所引用主张适用的条件。\n\n论证基础\n前提应当相关并能够独立验证。区分举例和必要性证明。\n\n局限\n考虑其他解释和反例。检查是否缺少成立条件。\n\n后果\n评估实际影响、相关人员和可行替代方案。\n\n评价\n结论的可信程度取决于经过验证的前提及其适用范围。",
 "所引用的句子描述了什么情况或正在发生什么事情？"
},
[SA_JA]={
 "書いて|作って|作成|準備|設計|立案|考えて|生成|まとめて|質問して",
 {"履歴書|職務経歴書","旅程|旅行計画|旅行日程","行動計画|作業計画|学習計画|プロジェクト計画|チェックリスト","質問票|アンケート|質問紙","批評|批判的評価|批判的分析","質問を作|質問を考|問いを作|質問して"},
 {"履歴書","旅行日程","作業計画","質問票","批判的評価","質問"},
 "対象","要記入",
 "連絡先\n[氏名]\n[住所]\n[郵便番号]\n[電話番号]\n[メールアドレス]\n[自己紹介]\n\n志望目的\n[応募職種]\n職務に活かせる能力と今後の目標を記載する。\n\n学歴\n[教育機関]\n[資格・学位]\n[年月]\n[関連科目]\n\n職歴\n[組織]\n[担当職務]\n[期間]\n[責務・実績]\n\nプロジェクト\n[名称]\n[担当]\n[成果]\n\n技能\n[技術技能]\n[対人技能]\n[言語]\n\nその他\n[勤務開始可能日]\n[資格]\n[推薦者]",
 "出発前\n日程と目的地を確認する。予算を決めて交通、宿泊、必要書類を確認する。\n\n到着\n移動とチェックインに余裕を持たせる。初日の夜は散策と休息に充てる。\n\n観光\n近接する地点をまとめ、午前と午後に主な活動を一つずつ配置する。食事と交通の時間を確保する。\n\n文化体験\n関心に合う展示、博物館、文化施設を選び、営業時間や予約条件を確認する。\n\n予備時間\n天候や遅延に対応できる余裕を設ける。\n\n帰路\n交通手段と出発時刻を確認する。連絡先と予約情報を保持する。",
 "目的\n目的と期待成果、受益者を明確にする。\n\n範囲\n対象・対象外と確認すべき前提を分離する。\n\n準備\n必要な情報、資源、許可を取得する。責任者を確定する。\n\n実行\n測定可能な成果を伴う工程へ分割する。\n\n検証\n要求と成果を照合して証拠と未完項目を記録する。\n\n完了\n重大な問題を解消し、次の行動を確認する。",
 "目的\n回答の用途を説明する。参加は任意とする。\n\n質問\n1. この対象に関する経験は何ですか？\n2. どの程度の頻度で接しますか？\n3. 重要な点は何ですか？\n4. どのような困難がありましたか？\n5. 現状にどの程度満足していますか？\n6. 最も役立つ改善は何ですか？\n7. どのような情報が必要ですか？\n8. その他の意見はありますか？\n\n回答形式\n共通の尺度と非該当の選択肢を用意する。",
 "主張と適用範囲\n記述と規範的主張を区別する。引用された主張が成立するとされる条件を特定する。\n\n根拠\n前提は関係性があり独立検証可能である必要がある。例示と必要性の証明を区別する。\n\n限界\n別解釈と反例を検討し、不足している条件を特定する。\n\n影響\n主張を採用した場合の影響、関係者、代替方法を検討する。\n\n評価\n結論の強度は確認された前提と適用範囲に従う。",
 "引用された文では、何が描写されていますか？"
}
};
static unsigned sa_fold(unsigned cp){
    if(cp>='A'&&cp<='Z')return cp+32;
    if((cp>=0xc0&&cp<=0xd6)||(cp>=0xd8&&cp<=0xde))return cp+32;
    if(cp>=0x410&&cp<=0x42f)return cp+32;
    if(cp==0x401)return 0x451;
    return cp;
}
static size_t sa_decode(const char*s,unsigned*out){
    const unsigned char*p=(const unsigned char*)s;
    if(!p[0])return 0;
    *out=p[0];
    if((p[0]&0xe0)==0xc0&&p[1]){*out=((p[0]&31u)<<6)|(p[1]&63u);return 2;}
    if((p[0]&0xf0)==0xe0&&p[1]&&p[2]){*out=((p[0]&15u)<<12)|((p[1]&63u)<<6)|(p[2]&63u);return 3;}
    return 1;
}
static bool sa_at(const char *a,const char *b,size_t n){
    for(size_t j=0;j<n;){unsigned x=0,y=0;size_t ax=sa_decode(a+j,&x),by=sa_decode(b+j,&y);
        if(!ax||ax!=by||j+by>n||sa_fold(x)!=sa_fold(y))return false;
        j+=by;
    }
    return true;
}
static bool latin_boundary(unsigned char c){return !isalnum(c)&&c!='_'&&c<128;}
static const char *sa_match(const char *s,const char *terms,size_t *len,bool dense){
    const char *found=NULL;size_t best=0;
    for(const char *a=terms;*a;){
        const char *z=strchr(a,'|');size_t n=z?(size_t)(z-a):strlen(a);
        for(const char *p=s;*p;p++){
            if(!sa_at(p,a,n))continue;
            if(!dense&&(!latin_boundary((unsigned char)p[n])||(p>s&&!latin_boundary((unsigned char)p[-1]))))continue;
            if(!found||p<found||(p==found&&n>best)){found=p;best=n;}
            break;
        }
        if(!z)break;
        a=z+1;
    }
    if(len)*len=best;
    return found;
}
/* Ignore operands in quotation marks while discovering the outer command. */
static char *sa_outer(const char *in){char *s=chat_dup(in);if(!s)return NULL;
    const char *close=NULL;
    static const char *const opens[]={"“","«","「","『","‘","\""};
    static const char *const closes[]={"”","»","」","』","’","\""};
    for(size_t i=0;s[i];){
        if(close&&sa_at(s+i,close,strlen(close))){size_t n=strlen(close);memset(s+i,' ',n);i+=n;close=NULL;continue;}
        if(close){s[i++]=' ';continue;}
        bool opened=false;
        for(size_t j=0;j<sizeof opens/sizeof *opens;j++)if(sa_at(s+i,opens[j],strlen(opens[j]))){size_t n=strlen(opens[j]);memset(s+i,' ',n);i+=n;close=closes[j];opened=true;break;}
        if(!opened)i++;
    }return s;}
static bool sa_script(const char*s,unsigned min,unsigned max){
    const unsigned char*p=(const unsigned char*)s;
    while(*p){unsigned cp=*p,n=1;
        if((*p&0xe0)==0xc0&&p[1]){cp=((*p&31u)<<6)|(p[1]&63u);n=2;}
        else if((*p&0xf0)==0xe0&&p[1]&&p[2]){cp=((*p&15u)<<12)|((p[1]&63u)<<6)|(p[2]&63u);n=3;}
        if(cp>=min&&cp<=max)return true;
        p+=n;
    }return false;}
static size_t sa_lang(const char*outer,SaGenre*genre,const char**hit,size_t *width){
    size_t loc=SIZE_MAX,best=0;*hit=NULL;*width=0;
    for(size_t i=0;i<SA_LANGS;i++){
        bool dense=i==SA_RU||i==SA_HI||i==SA_ZH||i==SA_JA;
        if(i==SA_RU&&!sa_script(outer,0x400,0x52f))continue;
        if(i==SA_HI&&!sa_script(outer,0x900,0x97f))continue;
        if(i==SA_ZH&&(!sa_script(outer,0x4e00,0x9fff)||sa_script(outer,0x3040,0x30ff)))continue;
        if(i==SA_JA&&!sa_script(outer,0x3040,0x30ff))continue;
        size_t action=0;const char *verb=sa_match(outer,languages[i].actions,&action,dense);
        if(!verb)continue;
        for(size_t j=0;j<SA_COUNT;j++){
            size_t n=0;const char *p=sa_match(outer,languages[i].genres[j],&n,dense);
            if(!p)continue;
            if(j==SA_TRAVEL&&i!=SA_EN&&i!=SA_ZH&&i!=SA_JA&&i!=SA_HI&&n<6)continue;
            /* Longer explicit genre matches dominate generic 'travel'. */
            size_t score=n+action+8u*(p>=verb);
            if(j==SA_QUESTION)score+=32;
            if(score>best){best=score;loc=i;*genre=(SaGenre)j;*hit=p;*width=n;}
        }
    }return loc;
}
static char *sa_quote(const char *in){
    static const char *const a[]={"\"","“","«","「","『","‘"};
    static const char *const b[]={"\"","”","»","」","』","’"};
    const char *start=NULL,*stop=NULL;
    for(size_t i=0;i<sizeof a/sizeof *a;i++){const char*p=strstr(in,a[i]);if(!p)continue;const char*x=p+strlen(a[i]),*z=strstr(x,b[i]);if(z&&z>x&&(!start||x<start)){start=x;stop=z;}}
    if(!start||!stop||stop-start>4096)return NULL;
    return chat_slice(start,(size_t)(stop-start));
}
/* Preposed purpose/topic is licensed by an explicit relation at the
 * command boundary and a delimiter before the artifact. Preserve the
 * original spelling; never derive a subject from a control or quotation. */
static const char *sa_control_at(const char*,const char*,const char*,size_t);
static char *sa_preposed_subject(const char*input,const char*outer,const char*hit,SaLocale loc){
    static const char*const prefixes[SA_LANGS]={
        [SA_EN]="for |about |regarding |concerning |on the topic of ",
        [SA_FR]="pour |au sujet de |à propos de ",
        [SA_ES]="para |sobre |acerca de ",
        [SA_PT]="para |sobre |a respeito de ",
        [SA_IT]="per |riguardo a |a proposito di ",
        [SA_RU]="для |о |на тему "
    };
    if(loc>=SA_LANGS||!prefixes[loc])return NULL;
    const char*begin=outer;
    while(isspace((unsigned char)*begin)&&isspace((unsigned char)input[begin-outer]))begin++;
    const char*terms=prefixes[loc];
    for(const char*a=terms;*a;){
        const char*z=strchr(a,'|');size_t n=z?(size_t)(z-a):strlen(a);
        const char*start=sa_control_at(begin,input+(begin-outer),a,n);
        if(start&&start<hit){
            const char*end=NULL;
            /* Use the first outer delimiter, never a later comma in an
               instruction. Quoted operands have already been masked. */
            for(const char*x=start;x<hit;x++){
                if(*x==','||*x==':'||*x==';'||*x=='\n'){end=x;break;}
            }
            if(end&&end<hit&&end>start&&(size_t)(end-start)<=240){
                const char*verb=sa_match(end+1,languages[loc].actions,NULL,loc==SA_RU);
                if(verb&&verb<hit){
                    char*v=chat_slice(input+(start-outer),(size_t)(end-start));
                    char*t=v?chat_trim(v):NULL;free(v);return t;
                }
            }
        }
        if(!z)break;
        a=z+1;
    }
    return NULL;
}
/* Compare a control phrase at its outer command coordinate. Whitespace
 * is a separator, not a fixed byte; a terminal lexical boundary still
 * prevents e.g. "titleholder" from becoming a title directive. */
static const char *sa_control_at(const char*p,const char*raw,const char*a,size_t n){
    size_t j=0;
    while(j<n){
        if(a[j]==' '){
            /* Masked quotations contain synthetic spaces. Only real
             * separators in the original request may join command words. */
            if(!isspace((unsigned char)*p)||!isspace((unsigned char)*raw))return NULL;
            while(isspace((unsigned char)*p)&&isspace((unsigned char)*raw)){p++;raw++;}
            while(j<n&&a[j]==' ')j++;
        }else{
            unsigned x=0,y=0;size_t ax=sa_decode(p,&x),by=sa_decode(a+j,&y);
            if(!ax||ax!=by||j+by>n||sa_fold(x)!=sa_fold(y))return NULL;
            p+=ax;raw+=ax;j+=by;
        }
    }
    return p;
}
static bool sa_topic_control(const char*p,const char*raw,SaLocale loc){
    static const char*const controls[SA_LANGS]={
        [SA_EN]=" in exactly | using exactly | with exactly | and include | and use | and do not | with a title | with a heading | without using | in bullet points | in numbered steps | in a table | in markdown | in json | with bullet points | with numbered steps | with a numbered list | in a numbered list | as a table | as a numbered list | as bullet points | in plain text | with headings | without a title | in a bulleted list | as a bulleted list | without headings | in a single paragraph | with subheadings ",
        [SA_FR]=" en exactement | avec exactement | et incluez | et utilisez | avec un titre | sans utiliser | sous forme de tableau | avec des puces | en markdown | en json | sous forme de liste | en texte brut | sans titre | en un seul paragraphe | avec des sous-titres ",
        [SA_ES]=" en exactamente | con exactamente | e incluye | y utiliza | con un título | sin usar | en una tabla | con viñetas | en markdown | en json | como lista | en texto plano | sin título | en un solo párrafo | con subtítulos ",
        [SA_PT]=" em exatamente | com exatamente | e inclua | e utilize | com um título | sem usar | em uma tabela | com marcadores | em markdown | em json | como lista | em texto simples | sem título | num único parágrafo | com subtítulos ",
        [SA_IT]=" in esattamente | con esattamente | e includi | e usa | con un titolo | senza usare | in una tabella | con punti elenco | in markdown | in json | come elenco | in testo semplice | senza titolo | in un solo paragrafo | con sottotitoli ",
        [SA_RU]=" ровно | и включите | и используйте | с заголовком | без использования | в виде таблицы | в формате json | в виде списка | без заголовка | в одном абзаце | с подзаголовками ",
        [SA_HI]=" शीर्षक के साथ | शब्दों का उपयोग न करें ",
        [SA_ZH]="并使用|并包含|且不要|用表格|使用标题",
        [SA_JA]="を含めて|箇条書きで|表形式で|見出しを付けて"
    };
    if(loc>=SA_LANGS||!controls[loc])return false;
    for(const char*a=controls[loc];*a;){
        const char*z=strchr(a,'|');size_t n=z?(size_t)(z-a):strlen(a);
        /* A lexical control can end at punctuation, whitespace or end of
           input. Do not consume a suffix of an ordinary topic word. */
        bool bounded=n&&a[n-1]==' ';
        size_t width=bounded?n-1:n;
        const char*end=width?sa_control_at(p,raw,a,width):NULL;
        if(end){
            unsigned char next=(unsigned char)*end;
            if(!bounded||!next||isspace(next)||strchr(".,;:!?)]}",next)||
               !strncmp(end,"。",3)||!strncmp(end,"，",3)||
               !strncmp(end,"；",3)||!strncmp(end,"।",3))return true;
        }
        if(!z)break;
        a=z+1;
    }
    return false;
}
static char *sa_subject(const char *input,const char *outer,const char *hit,size_t n,SaLocale loc){
    const char *p=hit+n;
    /* A format-only complement does not supply a subject. An explicit
       preposed subject remains available even with a trailing control. */
    if(sa_topic_control(p,input+(p-outer),loc))return sa_preposed_subject(input,outer,hit,loc);
    while(isspace((unsigned char)*p)&&isspace((unsigned char)input[p-outer]))p++;
    static const char*const prep[]={
        " on the topic of "," regarding "," concerning "," au sujet de "," à propos de "," acerca de "," a respeito de "," a proposito di "," на тему "," for "," about "," to "," of "," on "," in "," pour "," sur "," de "," à "," para "," sobre "," a "," em "," per "," su "," di "," для "," о "," в "," по "," के लिए "," के बारे में "," की ","关于","为","给","について","向け","のため"};
    const char *raw=input+(p-outer);size_t m=0;
    /* Explicit complement only; never treat a following control as a topic. */
    for(size_t i=0;i<sizeof prep/sizeof *prep;i++){
        const char *a=prep[i];while(*a==' ')a++;
        size_t l=strlen(a);
        const char*start=outer+(raw-input);
        const char*end=sa_control_at(start,raw,a,l);
        if(end){m=(size_t)(end-start);raw+=m;break;}
    }
    if(!m&&loc==SA_ZH){
        /* Subject precedes the artifact: 关于 X 的 [genre], or
           为 X [creation verb] [genre]. The operation is not part
           of the subject. Match on the outer command, copy raw text. */
        const char*start=NULL,*end=NULL;
        const char*j=strstr(outer,"关于");
        if(j&&j<hit&&hit-j<240){
            const char*x=j+strlen("关于");
            size_t particle=strlen("的");
            if((size_t)(hit-x)>particle&&!strncmp(hit-particle,"的",particle)){
                start=x;end=hit-particle;
            }
        }
        if(!start){
            j=strstr(outer,"为");
            if(j&&j<hit&&hit-j<240){
                start=j+strlen("为");end=hit;
                const char*verb=sa_match(start,languages[SA_ZH].actions,NULL,true);
                if(verb&&verb<hit)end=verb;
                size_t particle=strlen("的");
                if((size_t)(end-start)>particle&&!strncmp(end-particle,"的",particle))end-=particle;
            }
        }
        if(start&&end>start&&(size_t)(end-start)<=240){
            char*v=chat_slice(input+(start-outer),(size_t)(end-start));
            char*t=v?chat_trim(v):NULL;free(v);return t;
        }
    }
    /* Japanese and Hindi commonly place the subject before the genre.
       Only an explicit adjacent relation marker licenses the left span.
       Locate it in the masked command, then copy the original bytes. */
    if(!m&&(loc==SA_JA||loc==SA_HI)){
        static const char*const ja[]={"のための","についての","向けの","に関する","用の"};
        static const char*const hi[]={" के लिए "," के बारे में "," हेतु "};
        const char*const*markers=loc==SA_JA?ja:hi;
        size_t count=loc==SA_JA?sizeof ja/sizeof *ja:sizeof hi/sizeof *hi;
        for(size_t k=0;k<count;k++){
            size_t l=strlen(markers[k]);if((size_t)(hit-outer)<l)continue;
            const char*end=hit-l;
            if(strncmp(end,markers[k],l))continue;
            const char*start=outer;
            for(const char*x=outer;x<end;x++){
                if(*x=='\n'||*x=='\r'||*x==':'||*x==';'||*x==','||*x=='.'||*x=='!'||*x=='?')start=x+1;
                else if(end-x>=3&&(!strncmp(x,"。",3)||!strncmp(x,"、",3)||!strncmp(x,"：",3)||!strncmp(x,"।",3))){start=x+3;x+=2;}
            }
            while(start<end&&isspace((unsigned char)*start))start++;
            if(start==end||(size_t)(end-start)>240)continue;
            char*v=chat_slice(input+(start-outer),(size_t)(end-start));
            char*trim=v?chat_trim(v):NULL;free(v);return trim;
        }
    }
    if(!m)return sa_preposed_subject(input,outer,hit,loc);
    /* Delimit on the masked command, not the original operand. A comma,
       colon or apparent formatting directive within a quoted topic is
       part of that topic; preserve its original UTF-8 bytes. */
    const char*z=raw;
    const char*scope=outer+(raw-input);
    while(*scope&&*scope!='\n'&&*scope!='.'&&*scope!='!'&&*scope!='?'&&*scope!=','&&*scope!=';'&&*scope!=':'&&(size_t)(z-raw)<240){
        if(sa_topic_control(scope,z,loc)||!strncmp(scope,"。",3)||!strncmp(scope,"，",3)||!strncmp(scope,"；",3)||!strncmp(scope,"।",3))break;
        z++;scope++;
    }
    if(z==raw)return NULL;
    char*v=chat_slice(raw,(size_t)(z-raw));char*t=v?chat_trim(v):NULL;free(v);return t;
}
bool score_author_construct(const char *input,char **candidate,char **proof){
    *candidate=NULL;*proof=NULL;if(!input||!*input||strlen(input)>CHAT_TEXT_MAX)return true;
    char *outer=sa_outer(input);if(!outer)return false;
    SaGenre genre=SA_COUNT;const char *hit=NULL;size_t width=0,loc=sa_lang(outer,&genre,&hit,&width);
    /* Exclude requests to summarize, translate or edit another document;
       this provider has no authority over its factual content. */
    static const char *const excluded[]={"summarize","translate","proofread","rewrite","according to","résumez","traduisez","resuma","traduce","riassumi","traduci","переведите","перескажите","अनुवाद","सारांश","总结","翻译","要約","翻訳"};
    for(size_t i=0;i<sizeof excluded/sizeof *excluded;i++)
        if(sa_match(outer,excluded[i],NULL,true)){free(outer);return true;}
    if(loc==SIZE_MAX||!hit){free(outer);return true;}
    const SaLanguage*l=languages+loc;char *quote=sa_quote(input);
    if((genre==SA_CRITIQUE||genre==SA_QUESTION)&&!quote){free(outer);return true;}
    char *topic=(genre==SA_CRITIQUE||genre==SA_QUESTION)?NULL:sa_subject(input,outer,hit,width,(SaLocale)loc);free(outer);
    ChatBuf b={0},p={0};
    const char *content=genre==SA_RESUME?l->resume:genre==SA_TRAVEL?l->travel:genre==SA_PLAN?l->plan:genre==SA_SURVEY?l->survey:genre==SA_CRITIQUE?l->critique:l->question;
    /* In a question-generation operation the question alone is the requested output. */
    bool ok=genre==SA_QUESTION?cb_add(&b,content):cb_add(&b,l->heads[genre])&&cb_add(&b,"\n\n");
    if(ok&&genre!=SA_QUESTION&&topic&&*topic)ok=cb_fmt(&b,"%s: %s\n\n",l->subject,topic);
    if(ok&&genre==SA_CRITIQUE)ok=cb_fmt(&b,"\"%s\"\n\n",quote);
    if(ok&&genre!=SA_QUESTION)ok=cb_add(&b,content);
    if(ok)ok=cb_fmt(&p,"genre=%u; language=%zu; explicitly requested practical artifact; unspecified factual coordinates remain placeholders; no external observation asserted",(unsigned)genre,loc);
    if(ok&&topic&&*topic)ok=cb_fmt(&p,"; subject=%s",topic);
    if(ok&&quote)ok=cb_fmt(&p,"; source=%s",quote);
    free(topic);free(quote);
    if(ok){*candidate=cb_take(&b);*proof=cb_take(&p);ok=*candidate&&*proof;}
    if(!ok){free(b.s);free(p.s);free(*candidate);free(*proof);*candidate=*proof=NULL;}
    return ok;
}
