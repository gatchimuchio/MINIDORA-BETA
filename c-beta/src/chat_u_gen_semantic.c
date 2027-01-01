/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_gen_private.h"
const char *ug_operation_key(UgOperation op){
 static const char *const keys[]={"未指定","整列","逆順","重複除去","長さ整列","先頭取得","末尾取得","位置取得","個数","除外","包含選択","連結","大文字変換","小文字変換","空白除去","番号付与","箇条書き","CSV構成","JSON配列構成","Markdown表構成","文字列置換","前置","後置","文字列削除","分割","頭文字列","循環移動","交互配置","数値整列","先頭除去","末尾除去","周期抽出","区間抽出","前方一致","後方一致","数値条件選択","文字数条件選択","完全一致","完全不一致","前方不一致","後方不一致","総和","算術平均","最小値","最大値","中央値","範囲","母分散","標本分散","母標準偏差","標本標準偏差","項目長写像","累積和","隣接差分","絶対値写像","出現頻度写像","一度だけ出現","反復項目集合","集合和","集合積","集合差","対称差","多重集合和","多重集合積","多重集合差","多重集合加算","部分集合","集合等価","集合排他","多重集合包含","多重集合等価","対応加算","対応減算","対応乗算","対応除算","対応最小値","対応最大値","内積","マンハッタン距離","ユークリッド距離","母共分散","標本共分散","ピアソン相関"};
 return (size_t)op<sizeof keys/sizeof keys[0]?keys[op]:keys[0];
}
const char *ug_comparison_key(UgComparison op){
 static const char *const keys[]={"等しい","等しくない","未満","以下","超過","以上"};
 return (size_t)op<sizeof keys/sizeof *keys?keys[op]:"未指定";
}
const char *ug_unit_key(UgUnit unit){
 static const char *const keys[]={"項目","文","行","語","段落"};
 return (size_t)unit<sizeof keys/sizeof keys[0]?keys[unit]:keys[0];
}
const char *ug_genre_key(UgGenre g){
 static const char *const keys[]={"未指定","よくある質問","面談質問","討議質問","確認表","会議工程","論述構成","授業計画","題号案","論争の争点","着想案","振り返り","実習計画","伝達文"};
 return (size_t)g<sizeof keys/sizeof keys[0]?keys[g]:keys[0];
}
const char *ug_act_key(UgAct act){
 static const char *const keys[]={"未指定","感謝","謝罪","招待","注意喚起","依頼","祝意","辞退"};
 return (size_t)act<sizeof keys/sizeof keys[0]?keys[act]:keys[0];
}
static bool match_n(const char *a,size_t n,const char *b){
 if(strlen(b)==n&&memcmp(a,b,n)==0)return true;
 char *x=chat_uc_map(a,n,UC_TO_FOLD),*y=chat_uc_map(b,strlen(b),UC_TO_FOLD);
 bool ok=x&&y&&!strcmp(x,y);free(x);free(y);return ok;
}
bool ug_case_equal(const char *a,const char *b){return match_n(a,strlen(a),b);}
bool ug_starts(const char *a,const char *b){size_t n=strlen(b);return strlen(a)>=n&&match_n(a,n,b);}
bool ug_ends(const char *a,const char *b){size_t n=strlen(a),z=strlen(b);return n>=z&&match_n(a+n-z,z,b);}
const char *ug_find(const char *a,const char *b){
 if(!*b)return a;
 size_t left=strlen(a),n=strlen(b);for(const char *p=a;left>=n;p++,left--){
  if(((unsigned char)*p&0xc0u)==0x80u)continue;
  if(match_n(p,n,b))return p;
 }return NULL;
}
char *ug_clean(const char *s){
 char *r=chat_trim(s);if(!r)return NULL;
 size_t n=strlen(r);while(n&&strchr(".!?。",r[n-1])&&(unsigned char)r[n-1]<128)r[--n]=0;
 if(ug_ends(r,"。"))r[n-3]=0;
 return r;
}
bool ug_silent_punct(const char *s){return !strpbrk(s,"\r\n;:!?")&&!strstr(s,"：")&&!strstr(s,"。");}
bool ug_take_alias(const char **s,const char *aliases){
 const char *p=*s;size_t best=0;
 for(const char *a=aliases;*a;){const char *z=strchr(a,'|');size_t n=z?(size_t)(z-a):strlen(a);
  if(n>best&&strlen(p)>=n){char *term=chat_slice(a,n);if(!term)return false;
   bool yes=ug_starts(p,term);free(term);
   if(yes){unsigned char last=(unsigned char)a[n-1],next=(unsigned char)p[n];if(!(last<128&&isalnum(last)&&((next<128&&isalnum(next))||next=='_')))best=n;}}
  if(!z)break;
  a=z+1;
 }
 if(!best)return false;
 p+=best;while(*p==' '||*p=='\t')p++;*s=p;return true;
}
bool ug_has_alias(const char *s,const char *aliases){
 for(const char *a=aliases;*a;){const char*z=strchr(a,'|');size_t n=z?(size_t)(z-a):strlen(a);
  if(ug_case_equal(s,a)&&!z)return true;
  if(strlen(s)==n){char *v=chat_slice(a,n);if(!v)return false;bool yes=ug_case_equal(s,v);free(v);if(yes)return true;}
  if(!z)break;
  a=z+1;
 }return false;
}
char *ug_operand(const char *s,size_t n){
 char *a=chat_slice(s,n);if(!a)return NULL;
 char *v=chat_trim(a);free(a);if(!v)return NULL;
 static const char *const op[]={ "\"","'","“","‘","«","「","『","\x60" };
 static const char *const cl[]={ "\"","'","”","’","»","」","』","\x60" };
 for(size_t i=0;i<sizeof op/sizeof op[0];i++){
  size_t a_len=strlen(op[i]),b_len=strlen(cl[i]),len=strlen(v);
  if(len>=a_len+b_len&&ug_starts(v,op[i])&&ug_ends(v,cl[i])){
   const char *first=strstr(v+a_len,cl[i]);
   if(first!=v+len-b_len)continue; /* multiple quoted operands, not one literal */
   char *t=chat_slice(v+a_len,len-a_len-b_len);free(v);return t;
  }
 }
 return v;
}
const char *ug_colon(const char *s,size_t *width){
 const char *close=NULL;
 static const char *const op[]={"\"","“","«","「","『","\x60"};
 static const char *const cl[]={"\"","”","»","」","』","\x60"};
 for(const char*p=s;*p;){
  if(close){if(!strncmp(p,close,strlen(close))){p+=strlen(close);close=NULL;}else p++;continue;}
  bool opening=false;
  for(size_t i=0;i<sizeof op/sizeof *op;i++)if(!strncmp(p,op[i],strlen(op[i]))){close=cl[i];p+=strlen(op[i]);opening=true;break;}
  if(opening)continue;
  if(*p==':'){*width=1;return p;}
  if(!strncmp(p,"：",3)){*width=3;return p;}
  p++;
 }
 return NULL;
}
