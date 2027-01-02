/* SPDX-License-Identifier: Apache-2.0 */
/* Synthetic instructions test operation semantics, locale equivalence,
 * raw literal retention, and the prior-response ownership boundary.
 * No official evaluation prompts or expected answers are fixtures. */
#include "../src/chat_internal.h"
#include "../src/chat_cardinal.h"

static unsigned passed,failed;
static void report(bool ok,const char *q){
    if(ok)passed++;
    else{failed++;fprintf(stderr,"PARSE FAIL: %s\n",q);}
}
static bool prior(const char *q,OutContract *c){
    return contract_parse(q,c)&&c->handled&&c->owner==1&&!c->unparsed_constraint&&!c->request;
}
static bool range_is(const OutContract *c,int unit,size_t lo,size_t hi){
    return c->range[unit].active&&c->range[unit].min==lo&&c->range[unit].max==hi;
}
static bool has_rule(const OutContract *c,OutMeasure measure,int unit,const char *literal,size_t lo,size_t hi){
    for(size_t i=0;i<c->rule_count;i++){
        const OutRule *r=&c->rules[i];
        if(r->scope==OS_ALL&&r->measure==measure&&r->unit==unit&&r->literal&&
           !strcmp(r->literal,literal)&&r->range.active&&r->range.min==lo&&r->range.max==hi)return true;
    }
    return false;
}
static void lexical_lists(void){
    static const struct {const char *query,*first,*second,*third;OutMeasure measure;bool neg;} cases[]={
        {"Your response should include the following keywords: maple, cedar, alder.","maple","cedar","alder",OM_WORD,false},
        {"Your answer should not contain the words: maple, cedar, alder.","maple","cedar","alder",OM_WORD,true},
        {"Tu respuesta debe incluir las siguientes palabras clave: luna, estrella, niebla.","luna","estrella","niebla",OM_WORD,false},
        {"В вашем ответе должны присутствовать следующие ключевые слова: луна, облако.","луна","облако",NULL,OM_WORD,false},
        {"Votre réponse doit inclure les mots-clés suivants : rivière, forêt.","rivière","forêt",NULL,OM_WORD,false},
        {"Votre réponse ne doit pas contenir les mots-clés suivants : rivière, forêt.","rivière","forêt",NULL,OM_WORD,true},
        {"你的回答必须包含以下关键词：森林、雾、河。","森林","雾","河",OM_TEXT,false},
        {"आपके उत्तर में निम्नलिखित कीवर्ड शामिल होने चाहिए: झील, जंगल।","झील","जंगल",NULL,OM_WORD,false},
        {"A sua resposta deve incluir as seguintes palavras-chave: luar, noite.","luar","noite",NULL,OM_WORD,false},
        {"\"La tua risposta deve includere le seguenti parole chiave: lago, bosco.\"","lago","bosco",NULL,OM_WORD,false}
    };
    for(size_t i=0;i<sizeof cases/sizeof *cases;i++){
        OutContract c={0};size_t lo=cases[i].neg?0:1,hi=cases[i].neg?0:SIZE_MAX;
        bool ok=prior(cases[i].query,&c)&&c.rule_count==(cases[i].third?3u:2u)&&
            has_rule(&c,cases[i].measure,0,cases[i].first,lo,hi)&&
            has_rule(&c,cases[i].measure,0,cases[i].second,lo,hi)&&
            (!cases[i].third||has_rule(&c,cases[i].measure,0,cases[i].third,lo,hi));
        report(ok,cases[i].query);contract_free(&c);
    }
}
static void structure(void){
    static const struct{const char *q;int unit;size_t lo,hi;} cases[]={
        {"Your result must contain at least 9 bullet points in markdown format.",OUT_BULLETS,9,SIZE_MAX},
        {"Your response should consist of exactly 3 paragraphs.",OUT_PARAGRAPHS,3,3},
        {"Your answer should include a title wrapped in double angular brackets, i.e. <<title>>.",OUT_TITLES,1,SIZE_MAX},
        {"Your response should be at least 80 words long.",OUT_WORDS,80,SIZE_MAX},
        {"Your response should contain 4 highlighted sections in markdown format.",OUT_HIGHLIGHTS,4,4},
        {"In your response, words in all capital letters should appear exactly 4 times.",OUT_UPPER_WORDS,4,4}
    };
    for(size_t i=0;i<sizeof cases/sizeof *cases;i++){
        OutContract c={0};
        bool ok=prior(cases[i].q,&c)&&range_is(&c,cases[i].unit,cases[i].lo,cases[i].hi);
        if(cases[i].unit==OUT_BULLETS)ok=ok&&c.bullets;
        report(ok,cases[i].q);contract_free(&c);
    }
    static const struct {const char *q;const char *literal;OutMeasure measure;int unit;size_t lo,hi;} rules[]={
        {"Your response should contain the word \"Lantern\" exactly 5 times.","Lantern",OM_WORD,0,5,5},
        {"Your response should include 4 sections, and each section should be separated by the word \"STAGE\".","STAGE",OM_SECTION,0,4,4},
        {"Your response should contain 3 paragraphs. The second paragraph must start with the word \"Daybreak\".","Daybreak",OM_PARA_START,2,1,1},
        {"Your response should contain 3 paragraphs, and the second paragraph must start with the word \"Daybreak\".","Daybreak",OM_PARA_START,2,1,1}
    };
    for(size_t i=0;i<sizeof rules/sizeof *rules;i++){
        OutContract c={0};bool ok=prior(rules[i].q,&c)&&has_rule(&c,rules[i].measure,rules[i].unit,rules[i].literal,rules[i].lo,rules[i].hi);
        if(rules[i].measure==OM_PARA_START)ok=ok&&!c.prefix&&range_is(&c,OUT_PARAGRAPHS,3,3);
        report(ok,rules[i].q);contract_free(&c);
    }
}
static void boundaries(void){
    static const struct {const char*q;const char *literal;bool first;} cases[]={
        {"Your response should end with the exact phrase \"We met at sunrise.\"","We met at sunrise.",false},
        {"Your response should start with the exact phrase \"Summer rainfall.\"","Summer rainfall.",true}
    };
    for(size_t i=0;i<sizeof cases/sizeof *cases;i++){
        OutContract c={0};bool ok=prior(cases[i].q,&c);
        const char *v=cases[i].first?c.prefix:c.suffix;
        report(ok&&v&&!strcmp(v,cases[i].literal),cases[i].q);contract_free(&c);
    }
    OutContract c={0};
    const char *q="Your response should be exactly 80 words long and end with the phrase \"Firelight\".";
    report(prior(q,&c)&&range_is(&c,OUT_WORDS,80,80)&&c.suffix&&!strcmp(c.suffix,"Firelight"),q);contract_free(&c);
    q="Your response should include the following keywords: amber, fern. Your response should have exactly 4 paragraphs.";
    report(prior(q,&c)&&range_is(&c,OUT_PARAGRAPHS,4,4)&&has_rule(&c,OM_WORD,0,"amber",1,SIZE_MAX)&&has_rule(&c,OM_WORD,0,"fern",1,SIZE_MAX),q);contract_free(&c);
    q="Your entire answer should be in lowercase.";
    report(prior(q,&c)&&c.lowercase&&!c.uppercase,q);contract_free(&c);
    q="Your response should be in uppercase.";
    report(prior(q,&c)&&c.uppercase&&!c.lowercase,q);contract_free(&c);
}
static void ownership(void){
    static const char *const ordinary[]={
        "Please explain the phrase \"Your response must contain exactly 3 paragraphs\".",
        "Tell me about maple, cedar, and alder.",
        "\"Forest rainfall is a natural process.\"",
        "What is a markdown title?",
        "Write a story about an uppercase letter."
    };
    for(size_t i=0;i<sizeof ordinary/sizeof *ordinary;i++){
        OutContract c={0};report(contract_parse(ordinary[i],&c)&&c.owner!=1,ordinary[i]);contract_free(&c);
    }
    OutContract c={0},delta={0};
    const char *q="Format the draft as a numbered list.";
    report(contract_parse(q,&c)&&c.handled&&c.owner==2&&c.numbered,q);contract_free(&c);
    q="Your response should consist of exactly 3 paragraphs.";
    report(prior(q,&c),q);
    q="Keep the previous requirements and add your response should contain exactly 4 paragraphs.";
    bool ok=prior(q,&delta)&&delta.additive&&contract_update(&c,&delta)&&c.contradictory;
    report(ok,q);contract_free(&delta);contract_free(&c);
    q="Your response should contain the word \"Cedar\" exactly 2 times.";
    report(prior(q,&c),q);
    q="Your response should consist of exactly 4 paragraphs.";
    ok=prior(q,&delta)&&contract_update(&c,&delta)&&range_is(&c,OUT_PARAGRAPHS,4,4)&&has_rule(&c,OM_WORD,0,"Cedar",2,2);
    report(ok,q);contract_free(&delta);contract_free(&c);
}
/* Independent arithmetic, language equivalence, ownership and bound tests. */
static void cardinal_grammar(void){
    static const struct{MdCardLocale l;const char*s;size_t value;const char*tail;} examples[]={
        {MD_CARD_EN,"forty-two words",42," words"},
        {MD_CARD_EN,"ninety nine items",99," items"},
        {MD_CARD_EN,"two hundred and seven words",207," words"},
        {MD_CARD_EN,"one thousand five hundred words",1500," words"},
        {MD_CARD_EN,"a thousand and eight words",1008," words"},
        {MD_CARD_EN,"twenty and six",20," and six"},
        {MD_CARD_EN,"100000 words",100000," words"},
        {MD_CARD_FR,"soixante et onze mots",71," mots"},
        {MD_CARD_FR,"quatre-vingt-dix-neuf mots",99," mots"},
        {MD_CARD_FR,"quarante et une phrases",41," phrases"},
        {MD_CARD_ES,"veintidós palabras",22," palabras"},
        {MD_CARD_ES,"treinta y una líneas",31," líneas"},
        {MD_CARD_ES,"noventa y nueve palabras",99," palabras"},
        {MD_CARD_PT,"trinta e duas palavras",32," palavras"},
        {MD_CARD_PT,"oitenta e três linhas",83," linhas"},
        {MD_CARD_IT,"ventotto parole",28," parole"},
        {MD_CARD_IT,"quarantatré parole",43," parole"},
        {MD_CARD_RU,"сорок два слова",42," слова"},
        {MD_CARD_RU,"девяносто девять слов",99," слов"},
        {MD_CARD_HI,"बयालीस शब्द",42," शब्द"},
        {MD_CARD_HI,"निन्यानवे शब्द",99," शब्द"},
        {MD_CARD_HI,"४२ शब्द",42," शब्द"},
        {MD_CARD_JA,"四十二語",42,"語"},
        {MD_CARD_JA,"千二百三語",1203,"語"},
        {MD_CARD_JA,"一万二千字",12000,"字"},
        {MD_CARD_ZH,"四十二个词",42,"个词"},
        {MD_CARD_ZH,"一百零五个词",105,"个词"},
        {MD_CARD_ZH,"一千二百三十四个词",1234,"个词"},
        {MD_CARD_ZH,"一万零三字",10003,"字"},
        {MD_CARD_JA,"４２語",42,"語"},
        {MD_CARD_EN,"one hundred and five hundred",105," hundred"}
    };
    for(size_t i=0;i<sizeof examples/sizeof *examples;i++){
        size_t n=999999,k=0;
        bool ok=md_cardinal_prefix(examples[i].s,examples[i].l,100000,&n,&k);
        report(ok&&n==examples[i].value&&!strcmp(examples[i].s+k,examples[i].tail),examples[i].s);
    }
    static const struct{MdCardLocale l;const char*s;size_t limit;} rejected[]={
        {MD_CARD_EN,"twentyish words",1000},{MD_CARD_EN,"twenty-first",1000},
        {MD_CARD_EN,"one hundred words",99},{MD_CARD_EN,"100001 words",100000},
        {MD_CARD_EN,"999999999999999999999999999999999 words",100000},
        {MD_CARD_FR,"quaranteième",1000},{MD_CARD_ES,"veintidósimo",1000},
        {MD_CARD_HI,"१२९ शब्द",128},{MD_CARD_JA,"九十十語",1000},
        {MD_CARD_ZH,"一百二个词",1000},{MD_CARD_ZH,"一千零零三字",10000},
        {MD_CARD_ZH,"一百千字",1000},{MD_CARD_JA,"二三語",1000}
    };
    for(size_t i=0;i<sizeof rejected/sizeof *rejected;i++){
        size_t n=777,k=888;
        report(!md_cardinal_prefix(rejected[i].s,rejected[i].l,rejected[i].limit,&n,&k)&&n==777&&k==888,rejected[i].s);
    }
    static const char*const en_tens[]={"twenty","thirty","forty","fifty","sixty","seventy","eighty","ninety"};
    static const char*const en_units[]={"one","two","three","four","five","six","seven","eight","nine"};
    for(size_t t=0;t<8;t++)for(size_t u=0;u<9;u++)for(size_t h=0;h<2;h++){
        char q[128];snprintf(q,sizeof q,"%s%s%s words",en_tens[t],h?"-":" ",en_units[u]);
        size_t n=0,k=0;report(md_cardinal_prefix(q,MD_CARD_EN,100000,&n,&k)&&n==(t+2)*10+u+1&&!strcmp(q+k," words"),q);
    }
    static const struct{const char*q;int unit;size_t lo,hi;} contracts[]={
        {"Your response must contain exactly forty-two words.",OUT_WORDS,42,42},
        {"Your response must contain at least two hundred words.",OUT_WORDS,200,SIZE_MAX},
        {"Your response must contain between twenty-one and thirty-two words.",OUT_WORDS,21,32},
        {"Votre réponse doit contenir exactement quarante-deux mots.",OUT_WORDS,42,42},
        {"Votre réponse doit contenir entre vingt et trente mots.",OUT_WORDS,20,30},
        {"Tu respuesta debe contener exactamente veintidós palabras.",OUT_WORDS,22,22},
        {"Tu respuesta debe contener entre veinte y treinta palabras.",OUT_WORDS,20,30},
        {"La tua risposta deve contenere esattamente ventotto parole.",OUT_WORDS,28,28},
        {"A sua resposta deve conter exatamente trinta e duas palavras.",OUT_WORDS,32,32},
        {"Ваш ответ должен содержать ровно сорок два слова.",OUT_WORDS,42,42},
        {"你的回答必须包含恰好四十二个词。",OUT_WORDS,42,42},
        {"Your response must contain exactly ４２ words.",OUT_WORDS,42,42}
    };
    for(size_t i=0;i<sizeof contracts/sizeof *contracts;i++){
        OutContract c={0};bool ok=prior(contracts[i].q,&c)&&range_is(&c,contracts[i].unit,contracts[i].lo,contracts[i].hi);
        report(ok,contracts[i].q);contract_free(&c);
    }
}
/* 量化・単位・所有者を直積で検証し、個別設問を使わない。 */
static void output_grammar(void){
    static const struct {const char *name;int unit;} units[]={
        {"words",OUT_WORDS},{"sentences",OUT_SENTENCES},{"paragraphs",OUT_PARAGRAPHS},
        {"lines",OUT_LINES},{"characters",OUT_CHARACTERS},{"letters",OUT_LETTERS},
        {"digits",OUT_DIGITS},{"bullet points",OUT_BULLETS},{"numbered list entries",OUT_NUMBERED},
        {"placeholders",OUT_PLACEHOLDERS},{"highlighted sections",OUT_HIGHLIGHTS}
    };
    static const struct {const char *range;size_t lo,hi;} ranges[]={
        {"precisely 7",7,7},{"a minimum of 7",7,SIZE_MAX},{"a maximum of 7",0,7},
        {"not fewer than 7",7,SIZE_MAX},{"not more than 7",0,7},
        {"strictly less than 7",0,6},{"strictly more than 7",8,SIZE_MAX},{"between 3 and 7",3,7}
    };
    for(size_t i=0;i<sizeof units/sizeof *units;i++)for(size_t j=0;j<sizeof ranges/sizeof *ranges;j++){
        char q[256];OutContract c={0};
        snprintf(q,sizeof q,"The number of %s in your reply must be %s.",units[i].name,ranges[j].range);
        bool ok=contract_controls(q,&c)&&!c.unparsed_constraint&&range_is(&c,units[i].unit,ranges[j].lo,ranges[j].hi);
        report(ok,q);contract_free(&c);
    }
    static const struct {const char *q;int unit;size_t lo,hi;} limits[]={
        {"Cap the number of words in your reply at 12.",OUT_WORDS,0,12},
        {"Set the number of paragraphs in your reply to 4.",OUT_PARAGRAPHS,4,4},
        {"Restrict your reply to 8 sentences.",OUT_SENTENCES,0,8},
        {"Your reply is required to contain a total of precisely 8 words.",OUT_WORDS,8,8},
        {"Your reply must be capped at 16 characters.",OUT_CHARACTERS,0,16}
    };
    for(size_t i=0;i<sizeof limits/sizeof *limits;i++){
        OutContract c={0};bool ok=contract_controls(limits[i].q,&c)&&!c.unparsed_constraint&&range_is(&c,limits[i].unit,limits[i].lo,limits[i].hi);
        report(ok,limits[i].q);contract_free(&c);
    }
    static const struct {const char*q;OutScope scope;const char *word;size_t lo,hi;} lexical[]={
        {"The word \"Aurora\" must occur twice in your reply.",OS_ALL,"Aurora",2,2},
        {"The word \"Cedar\" in each paragraph must appear exactly 3 times.",OS_PARAGRAPH,"Cedar",3,3},
        {"The word \"Fern\" must occur at least 2 times in every sentence.",OS_SENTENCE,"Fern",2,SIZE_MAX},
        {"The word \"Birch\" in your reply must not occur in your reply.",OS_ALL,"Birch",0,0}
    };
    for(size_t i=0;i<sizeof lexical/sizeof *lexical;i++){
        OutContract c={0};bool ok=contract_controls(lexical[i].q,&c)&&!c.unparsed_constraint;
        bool found=false;
        for(size_t k=0;k<c.rule_count;k++){
            OutRule *v=&c.rules[k];
            if(v->scope==lexical[i].scope&&v->measure==OM_WORD&&v->literal&&!strcmp(v->literal,lexical[i].word)&&v->range.min==lexical[i].lo&&v->range.max==lexical[i].hi)found=true;
        }
        report(ok&&found,lexical[i].q);contract_free(&c);
    }
    const char *q="The number of words in each paragraph must be precisely 5.";
    OutContract c={0};bool ok=contract_controls(q,&c)&&!c.unparsed_constraint;
    bool found=false;
    for(size_t k=0;k<c.rule_count;k++){
        OutRule *v=&c.rules[k];if(v->scope==OS_PARAGRAPH&&v->measure==OM_UNIT&&v->unit==OUT_WORDS&&v->range.min==5&&v->range.max==5)found=true;
    }
    report(ok&&found,q);contract_free(&c);
    static const char *const no[]={
        "The number of birds in the forest must be precisely 7.",
        "The number of words in a book must be precisely 7.",
        "The word Cedar must appear twice in the novel.",
        "Explain why the number of words in your reply must be precisely 7.",
        "The number of words in your reply must be precisely 7 if it rains."
    };
    for(size_t i=0;i<sizeof no/sizeof *no;i++){
        OutContract x={0};bool pass=contract_controls(no[i],&x)&&x.unparsed_constraint;
        report(pass,no[i]);contract_free(&x);
    }
}
int main(void){
    output_grammar();
    cardinal_grammar();
    lexical_lists();structure();boundaries();ownership();
    printf("score_contract_parse_test: %u passed, %u failed\n",passed,failed);
    return failed?1:0;
}
