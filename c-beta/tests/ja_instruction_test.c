/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include "../src/chat_ja_instruction.h"
static size_t good,total;
static void check(bool yes,const char*q){total++;if(yes)good++;else fprintf(stderr,"Japanese instruction FAIL: %s\n",q);}
int main(void){
 const struct{const char*text;size_t value;} counts[]={{"〇",0},{"零",0},{"一",1},{"九",9},{"十",10},{"十一",11},{"二十",20},{"二十三",23},{"百",100},{"百一",101},{"百二十三",123},{"千",1000},{"千二百三十四",1234},{"万",10000},{"一万二千三百四十五",12345},{"十万",100000},{"一〇五",105},{"２５",25},{"１２３４",1234},{"0",0},{"105",105},{"5６",56}};
 for(size_t i=0;i<sizeof counts/sizeof *counts;i++){
    const char*p=counts[i].text;size_t x=0;check(ja_instruction_count(&p,&x)&&!*p&&x==counts[i].value,counts[i].text);
 }
 const char*bad[]={"十百","二二十","〇十","百百","十万一万","百2","-二","100001","十一万","一万十万"};
 for(size_t i=0;i<sizeof bad/sizeof*bad;i++){const char*p=bad[i];size_t x=0;check(!ja_instruction_count(&p,&x),bad[i]);}
 static const struct{const char*surface;int axis;} units[]={{"文",OUT_SENTENCES},{"段落",OUT_PARAGRAPHS},{"文字",OUT_CHARACTERS},{"行",OUT_LINES},{"箇条書き項目",OUT_BULLETS},{"番号付き項目",OUT_NUMBERED},{"項目",OUT_ITEMS},{"語",OUT_WORDS},{"英字",OUT_LETTERS},{"数字",OUT_DIGITS},{"見出し",OUT_TITLES}};
 static const char*nums[]={"三","３","3"};
 static const struct{const char*suffix;size_t lo,hi;} bounds[]={{"で答えてください",3,3},{"以内にしてください",0,3},{"以上にして",3,SIZE_MAX},{"未満に制限して",0,2}};
 for(size_t u=0;u<sizeof units/sizeof *units;u++)for(size_t n=0;n<3;n++)for(size_t b=0;b<sizeof bounds/sizeof* bounds;b++){
    char q[256];snprintf(q,sizeof q,"回答全体は%s%s%s",nums[n],units[u].surface,bounds[b].suffix);
    OutContract c={0};bool ok=ja_instruction_clause(q,&c)&&c.handled&&!c.contradictory&&c.range[units[u].axis].active&&c.range[units[u].axis].min==bounds[b].lo&&c.range[units[u].axis].max==bounds[b].hi;
    check(ok,q);contract_free(&c);
 }
 static const struct{const char*q;OutScope scope;OutMeasure m;int axis;const char*word;size_t lo,hi;} rules[]={
 {"各段落は三文以内にしてください",OS_PARAGRAPH,OM_UNIT,OUT_SENTENCES,NULL,0,3},
 {"各行は十文字以下にしてください",OS_LINE,OM_UNIT,OUT_CHARACTERS,NULL,0,10},
 {"各項目は二文で書いてください",OS_ITEM,OM_UNIT,OUT_SENTENCES,NULL,2,2},
 {"各文は二十文字以上にして",OS_SENTENCE,OM_UNIT,OUT_CHARACTERS,NULL,20,SIZE_MAX},
 {"各段落の冒頭を「前提」で始めてください",OS_PARAGRAPH,OM_PREFIX,0,"前提",1,1},
 {"各文の末尾を「。」で終えてください",OS_SENTENCE,OM_SUFFIX,0,"。",1,1},
 {"回答には「連絡」を二回含めてください",OS_ALL,OM_TEXT,0,"連絡",2,2},
 {"回答には「秘密」を使わないでください",OS_ALL,OM_TEXT,0,"秘密",0,0},
 {"各行に「項目」を少なくとも一回入れてください",OS_LINE,OM_TEXT,0,"項目",1,SIZE_MAX},
 {"回答には「保留」を最大二回使用して",OS_ALL,OM_TEXT,0,"保留",0,2}
 };
 for(size_t i=0;i<sizeof rules/sizeof *rules;i++){
    OutContract c={0};bool ok=ja_instruction_clause(rules[i].q,&c)&&c.rule_count==1;
    if(ok){OutRule*r=c.rules;ok=r->scope==rules[i].scope&&r->measure==rules[i].m&&r->unit==rules[i].axis&&r->range.min==rules[i].lo&&r->range.max==rules[i].hi&&(!rules[i].word?!r->literal:r->literal&&!strcmp(r->literal,rules[i].word));}
    check(ok,rules[i].q);contract_free(&c);
 }
 const char *ranges[]={"回答全体は三文から五文までにしてください","回答全体は３〜５文で答えてください","回答は3文～5文にして"};
 for(size_t i=0;i<sizeof ranges/sizeof *ranges;i++){OutContract c={0};check(ja_instruction_clause(ranges[i],&c)&&c.range[OUT_SENTENCES].min==3&&c.range[OUT_SENTENCES].max==5,ranges[i]);contract_free(&c);}
 const char*not_controls[]={"見出しは何個ありますか","「三文以内にして」という説明","四文字の名称を教えて","各文の冒頭を「前提」で終えてください","各段落は十文字の作品の意味は何ですか","「管理」を最大使って"};
 for(size_t i=0;i<sizeof not_controls/sizeof*not_controls;i++){OutContract c={0};check(!ja_instruction_clause(not_controls[i],&c)&&!c.handled,not_controls[i]);contract_free(&c);}
 OutContract c={0};const char *q="電気の説明をしてください。回答全体は三文以内にしてください。";
 check(contract_parse(q,&c)&&c.range[OUT_SENTENCES].active&&c.range[OUT_SENTENCES].max==3&&c.request&&strstr(c.request,"電気"),q);contract_free(&c);
 q="回答全体は三文以上にしてください。回答全体は二文以内にしてください。";
 check(contract_controls(q,&c)&&c.contradictory,q);contract_free(&c);
 bool yes=false;char*obs=NULL;
 q="各行は三文字以内にしてください";check(ja_instruction_clause(q,&c)&&contract_verify(&c,"甲乙\n丙丁",&yes,&obs)&&yes,q);free(obs);obs=NULL;yes=true;
 check(contract_verify(&c,"甲乙丙丁\n戊",&yes,&obs)&&!yes,"per-line independent verification");free(obs);contract_free(&c);
 printf("Japanese instruction coordinates %zu/%zu\n",good,total);return good==total?0:1;
}
