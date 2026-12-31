/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_work.h"
#include <errno.h>
static bool prefix(const char*s,const char*p){return !strncmp(s,p,strlen(p));}
static const struct {const char*label;JwKind k;} forms[]={
 {"次の工程の依存関係から実施順序を計算",JW_SCHEDULE},{"次の工程のクリティカルパスを計算",JW_SCHEDULE},{"次の工程表の最早最遅日程を計算",JW_SCHEDULE},{"次の作業の依存関係と日程を計算",JW_SCHEDULE},
 {"次の要求と実績の適合表を作成",JW_TRACE},{"次の要求と試験結果の追跡表を作成",JW_TRACE},{"次の要求の適合性を監査",JW_TRACE},
 {"次の主張と根拠の関係を整理",JW_ARGUMENT},{"次の議論の支持と反証を構造化",JW_ARGUMENT},{"次の議論の根拠追跡表を作成",JW_ARGUMENT},
 {"次の選択肢を評価条件で比較",JW_COMPARE},{"次の選択肢を重み付き評価",JW_COMPARE},{"次の案を評価基準で採点",JW_COMPARE},
 {"次の資源配分の不足を計算",JW_RESOURCE},{"次の在庫と消費の残量を計算",JW_RESOURCE},{"次の資源の需給を集計",JW_RESOURCE},
 {"次の担当と責任の対応を監査",JW_RESPONSIBILITY},{"次の作業の責任分担表を作成",JW_RESPONSIBILITY},{"次の役割分担の欠落を確認",JW_RESPONSIBILITY},
 {"次の候補の最小被覆を計算",JW_COVER},{"次の要求を満たす最小費用の組合せを計算",JW_COVER},
 {"次のネットワークの最大流量を計算",JW_NETWORK},{"次の流路の最大流を計算",JW_NETWORK},
 {"次の経路の最短距離を計算",JW_PATH},{"次の経路の最小費用を計算",JW_PATH},
 {"次の人員と作業の最大割当を計算",JW_MATCH},{"次の候補の最大マッチングを計算",JW_MATCH},
 {"次の候補を容量内で最適選択",JW_KNAPSACK},{"次のナップサック問題を計算",JW_KNAPSACK},
 {"次の連立一次方程式を求解",JW_LINEAR},{"次の連立一次方程式を解",JW_LINEAR},
 {"次の事象の条件付き確率を計算",JW_PROBABILITY},{"次の仮説の事後確率を計算",JW_PROBABILITY},
 {"次の観測点の線形回帰を計算",JW_REGRESSION},{"次の観測値から回帰直線を計算",JW_REGRESSION},
 {"次の状態遷移を検証",JW_STATE},{"次の状態機械の到達可能性を計算",JW_STATE}
};
static bool push(JwRow*r,const char*a,const char*b){
 if(r->n>=JW_COLS)return false;
 char*s=chat_slice(a,(size_t)(b-a));if(!s)return false;
 char*t=chat_trim(s);free(s);if(!t)return false;
 r->v[r->n++]=t;return true;
}
/* A separator is meaningful only outside quoted or parenthesized text.
   jt_split has already validated matching scopes. */
static bool split(JwRow*r,JtUnit u){
 const char*a=u.a,*p=a;unsigned depth=0;bool quote=false;
 const char*const opens[]={"「","『","（","【","〈","《","［","〔","“","(","[","{",NULL};
 const char*const closes[]={"」","』","）","】","〉","》","］","〕","”",")","]","}",NULL};
 while(p<u.b){
  bool matched=false;
  if(*p=='"'&&(p==u.a||p[-1]!='\\')){quote=!quote;p++;continue;}
  if(!quote){
   for(size_t i=0;opens[i];i++)if((size_t)(u.b-p)>=strlen(opens[i])&&prefix(p,opens[i])){depth++;p+=strlen(opens[i]);matched=true;break;}
   if(matched)continue;
   for(size_t i=0;closes[i];i++)if((size_t)(u.b-p)>=strlen(closes[i])&&prefix(p,closes[i])){depth--;p+=strlen(closes[i]);matched=true;break;}
   if(matched)continue;
   size_t w=*p=='|'||*p=='\t'||*p==';'?1:(prefix(p,"｜")||prefix(p,"；")?3:0);
   if(!depth&&w){
    if(!push(r,a,p))return false;
    p+=w;a=p;continue;
   }
  }
  p++;
 }
 return push(r,a,p);
}
bool jw_parse(const char*q,JwInput*p){
 *p=(JwInput){0};if(!q||strlen(q)>CHAT_DOCUMENT_MAX)return true;
 while(isspace((unsigned char)*q))q++;
 for(size_t i=0;i<sizeof forms/sizeof*forms;i++){
  if(!prefix(q,forms[i].label))continue;
  const char*s=q+strlen(forms[i].label);
  static const char*const ends[]={"してください","して下さい","してくれ","して","せよ","すること","いてください","いて",NULL};
  bool found=false;
  for(size_t j=0;ends[j];j++)if(prefix(s,ends[j])){s+=strlen(ends[j]);found=true;break;}
  if(!found)continue;
  while(*s==' '||*s=='\t')s++;
  if(prefix(s,"。"))s+=3;
  if(prefix(s,"："))s+=3;else if(*s==':')s++;else if(*s!='\n'&&*s!='\r')continue;
  while(isspace((unsigned char)*s))s++;
  p->kind=forms[i].k;p->source=s;p->recognized=true;
  JtUnits u={0};if(!jt_split(s,true,&u))return false;
  if(u.unbalanced||u.overflow||!u.n||u.n>JW_MAX)return true;
  for(size_t j=0;j<u.n;j++){
   JwRow*r=&p->row[p->n++];r->line=u.unit[j].line;r->source=u.unit[j];
   if(!split(r,u.unit[j]))return true;
   if(r->n<2)return true;
  }
  p->valid=true;return true;
 }
 return true;
}
void jw_free(JwInput*p){for(size_t i=0;i<p->n;i++)for(size_t j=0;j<p->row[i].n;j++)free(p->row[i].v[j]);*p=(JwInput){0};}
bool jw_is(const JwRow*r,const char*s){return r->n&&!strcmp(r->v[0],s);}
bool jw_number(const char*s,long double*x){
 if(!s||!*s)return false;
 size_t i=0;if(s[i]=='-'||s[i]=='+')i++;
 bool digit=false;for(;isdigit((unsigned char)s[i]);i++)digit=true;
 if(s[i]=='.'){i++;for(;isdigit((unsigned char)s[i]);i++)digit=true;}
 if(!digit||s[i])return false;
 errno=0;char*end;long double v=strtold(s,&end);
 if(errno||*end||!isfinite(v)||fabsl(v)>1e15L)return false;
 *x=v;return true;
}
bool jw_nonneg(const char*s,long double*x){return jw_number(s,x)&&*x>=0;}
size_t jw_id(char*const*v,size_t n,const char*s){for(size_t i=0;i<n;i++)if(!strcmp(v[i],s))return i;return n;}
bool jw_id_valid(const char*s){
 return s&&*s&&strlen(s)<=192&&strcmp(s,"-")&&strcmp(s,"なし")&&!strstr(s,"→")&&!strchr(s,',')&&!strstr(s,"、");
}
bool jw_prove(ChatBuf*b,const JwInput*p){
 for(size_t i=0;i<p->n;i++){const JwRow*r=&p->row[i];
  if(!cb_fmt(b,"原文行=%zu / 位置=%zu–%zu / ",r->line,(size_t)(r->source.a-p->source),(size_t)(r->source.b-p->source))||
     !cb_addn(b,r->source.a,(size_t)(r->source.b-r->source.a))||!cb_add(b,"\n"))return false;
 }
 return true;
}
