/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_gen_private.h"
static const char *const words[UG_LOCALES][21]={
 [UG_EN]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty"},
 [UG_FR]={"zéro","un","deux","trois","quatre","cinq","six","sept","huit","neuf","dix","onze","douze","treize","quatorze","quinze","seize","dix-sept","dix-huit","dix-neuf","vingt"},
 [UG_ES]={"cero","uno","dos","tres","cuatro","cinco","seis","siete","ocho","nueve","diez","once","doce","trece","catorce","quince","dieciséis","diecisiete","dieciocho","diecinueve","veinte"},
 [UG_PT]={"zero","um","dois","três","quatro","cinco","seis","sete","oito","nove","dez","onze","doze","treze","catorze","quinze","dezesseis","dezessete","dezoito","dezenove","vinte"},
 [UG_IT]={"zero","uno","due","tre","quattro","cinque","sei","sette","otto","nove","dieci","undici","dodici","tredici","quattordici","quindici","sedici","diciassette","diciotto","diciannove","venti"},
 [UG_RU]={"ноль","один","два","три","четыре","пять","шесть","семь","восемь","девять","десять","одиннадцать","двенадцать","тринадцать","четырнадцать","пятнадцать","шестнадцать","семнадцать","восемнадцать","девятнадцать","двадцать"},
 [UG_HI]={"शून्य","एक","दो","तीन","चार","पाँच","छह","सात","आठ","नौ","दस","ग्यारह","बारह","तेरह","चौदह","पंद्रह","सोलह","सत्रह","अठारह","उन्नीस","बीस"},
 [UG_ZH]={"零","一","二","三","四","五","六","七","八","九","十","十一","十二","十三","十四","十五","十六","十七","十八","十九","二十"},
 [UG_JA]={"零","一","二","三","四","五","六","七","八","九","十","十一","十二","十三","十四","十五","十六","十七","十八","十九","二十"}
};
bool ug_parse_count(const char *s,UgLocale l,size_t *count,size_t *bytes){
 const char *p=s,*end=s+strlen(s);size_t num=0;bool any=false;
 while(p<end){
  const char *next=p;uint32_t c=chat_uc_next(&next,end);unsigned v;
  if(c>='0'&&c<='9')v=c-'0';
  else if(c>=0xff10&&c<=0xff19)v=c-0xff10;
  else if(c>=0x966&&c<=0x96f)v=c-0x966;
  else break;
  if(num>UG_MAX_ITEMS/10u||num*10u+v>UG_MAX_ITEMS)return false;
  num=num*10u+v;p=next;any=true;
 }
 if(any){*count=num;*bytes=(size_t)(p-s);return true;}
 if(l>=UG_LOCALES)return false;
 size_t best=0;for(size_t i=0;i<21;i++){
  const char *w=words[l][i];size_t n=strlen(w);
  if(n<=best||!ug_starts(s,w))continue;
  if(l!=UG_ZH&&l!=UG_JA&&s[n]&&!isspace((unsigned char)s[n])&&!strchr(".,;:!",s[n]))continue;
  best=n;num=i;
 }
 if(!best)return false;
 *count=num;*bytes=best;return true;
}
