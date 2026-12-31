/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_work.h"
bool ja_work_construct(const char*q,JwAnswer*a){
 *a=(JwAnswer){0};JwInput p={0};
 if(!jw_parse(q,&p)){jw_free(&p);return false;}
 a->recognized=p.recognized;if(!p.valid){jw_free(&p);return true;}
 ChatBuf b={0},proof={0};bool complete=false,ok=true;
 switch(p.kind){
  case JW_SCHEDULE:ok=jw_schedule(&p,&b,&complete);break;
  case JW_TRACE:ok=jw_trace(&p,&b,&complete);break;
  case JW_ARGUMENT:ok=jw_argument(&p,&b,&complete);break;
  case JW_COMPARE:ok=jw_compare(&p,&b,&complete);break;
  case JW_RESOURCE:ok=jw_resource(&p,&b,&complete);break;
  case JW_RESPONSIBILITY:ok=jw_responsibility(&p,&b,&complete);break;
  case JW_COVER:ok=jw_cover(&p,&b,&complete);break;
  case JW_NETWORK:ok=jw_network(&p,&b,&complete);break;
  case JW_STATE:ok=jw_state(&p,&b,&complete);break;
  case JW_PATH:ok=jw_path(&p,&b,&complete);break;
  case JW_MATCH:ok=jw_match(&p,&b,&complete);break;
  case JW_KNAPSACK:ok=jw_knapsack(&p,&b,&complete);break;
  case JW_LINEAR:ok=jw_linear(&p,&b,&complete);break;
  case JW_PROBABILITY:ok=jw_probability(&p,&b,&complete);break;
  case JW_REGRESSION:ok=jw_regression(&p,&b,&complete);break;
  default:break;
 }
 if(ok&&complete){
  ok=cb_fmt(&proof,"日本語記録演算=%d / 閉じた登録範囲、明示値のみ。\n",(int)p.kind)&&jw_prove(&proof,&p);
  if(ok){a->text=cb_take(&b);a->proof=cb_take(&proof);ok=a->text&&a->proof;a->complete=ok;}
 }
 free(b.s);free(proof.s);jw_free(&p);
 if(!ok)ja_work_free(a);
 return ok;
}
void ja_work_free(JwAnswer*a){free(a->text);free(a->proof);*a=(JwAnswer){0};}
