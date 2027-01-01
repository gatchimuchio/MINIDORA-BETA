/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_gen_private.h"
/* FAQ answers must be grounded rather than manufactured. Prefer a direct
 * registered property with a unique value in the requested language.
 * No cross-language guessing about an unregistered meaning. */
static const struct {const char *key,*english,*japanese;} axes[]={
 {"定義","What is %s?","%sとは何ですか？"},
 {"分類","What category does %s belong to?","%sの分類は何ですか？"},
 {"用途","What is %s used for?","%sの用途は何ですか？"},
 {"原理","What principle underlies %s?","%sの原理は何ですか？"},
 {"構成","What are the components of %s?","%sの構成は何ですか？"},
 {"特徴","What characterizes %s?","%sの特徴は何ですか？"},
 {"機能","What does %s do?","%sの機能は何ですか？"},
 {"単位","What unit is used for %s?","%sの単位は何ですか？"},
 {"式","What expression describes %s?","%sの式は何ですか？"},
 {"具体例","What is an example of %s?","%sの具体例は何ですか？"},
 {"条件","What are the conditions for %s?","%sの条件は何ですか？"},
 {"制約","What constraints apply to %s?","%sの制約は何ですか？"},
 {"入力","What is the input to %s?","%sの入力は何ですか？"},
 {"出力","What is the output of %s?","%sの出力は何ですか？"}
};
static const char *unique_value(const Knowledge *k,const char *subject,const char *axis,bool english){
 const char *v=NULL;for(size_t j=0;j<k->count;j++){
  const Fact *f=&k->facts[j];if(!chat_equal(f->subject,subject))continue;
  bool compatible=english?kb_english_relation(axis,f->relation):chat_equal(axis,f->relation);
  if(!compatible)continue;
  if(v&&strcmp(v,f->value))return NULL;
  v=f->value;
 }
 return v;
}
bool ug_fact_role(const Knowledge *k,const UgWriting *p,size_t i,ChatBuf *b,bool *found){
 *found=false;
 if(!k||p->genre!=UG_FAQ||(p->locale!=UG_EN&&p->locale!=UG_JA))return true;
 const char *s=kb_alias(k,"entity",p->topic);size_t count=0;
 for(size_t j=0;j<sizeof axes/sizeof *axes;j++){
  const char *v=unique_value(k,s,axes[j].key,p->locale==UG_EN);
  if(!v)continue;
  if(count++!=i)continue;
  *found=true;
  return cb_fmt(b,p->locale==UG_EN?axes[j].english:axes[j].japanese,p->topic)&&cb_add(b,p->locale==UG_EN?"\nAnswer: ":"\n回答：")&&cb_add(b,v);
 }
 return true;
}
