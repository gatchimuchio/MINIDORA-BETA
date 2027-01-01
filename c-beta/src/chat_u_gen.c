/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_gen_private.h"
void ug_answer_free(UgAnswer *a){free(a->text);free(a->proof);memset(a,0,sizeof *a);}
/* 操作列と独立出力条件を照合する。条件不適合は原文の変更を許可しない。 */
bool ug_transform_contract(UgOperation terminal,const OutContract *format,UgAnswer *out){
 if(!out->complete)return true;
 if(!out->text)return false;
 if(!format||!format->handled)return true;
 OutContract f=*format;
 if(terminal==UG_JSON)f.json=false;
 /* The complete typed operation grammar owns its operands. Preserve
    all independently parsed predicates; do not reparse source data. */
 f.unparsed_constraint=false;
 char *obs=NULL;bool pass=false;
 bool ok=contract_verify(&f,out->text,&pass,&obs);free(obs);
 if(!ok||!pass){
  free(out->text);out->text=NULL;free(out->proof);out->proof=NULL;out->complete=false;
 }
 return ok;
}
static bool proof_transform(const UgTransform *p,UgAnswer *out){
 ChatBuf b={0};
 bool ok=cb_fmt(&b,"操作=%s;作用単位=%s;原文範囲=%s;原文バイト数=%zu;言語入口=%u;追加知識なし;外部作用なし",
   ug_operation_key(p->op),ug_unit_key(p->unit),p->previous?"直前応答":"明示入力",strlen(p->source),(unsigned)p->locale);
 if(ok&&p->n)ok=cb_fmt(&b,";要求数量=%zu",p->n);
 if(ok&&p->term)ok=cb_fmt(&b,";明示文字列バイト数=%zu",strlen(p->term));
 if(ok&&p->op==UG_SORT)ok=cb_add(&b,";整列基準=Unicode正準case-foldスカラー列");
 if(ok&&p->limit)ok=cb_fmt(&b,";終端位置=%zu",p->limit);
 if(ok&&p->op==UG_SORT_NUMERIC)ok=cb_add(&b,";整列基準=有限十進数;元表記保持");
 if(ok&&p->op==UG_SORT_LENGTH)ok=cb_add(&b,";整列基準=Unicodeスカラー数");
 if(ok&&p->op==UG_NUM_FILTER)ok=cb_fmt(&b,";数値条件=%s:%s",ug_comparison_key(p->comparison),p->term);
 if(ok&&p->op==UG_LENGTH_FILTER)ok=cb_fmt(&b,";文字数条件=%s:%zu;基準=Unicodeスカラー数",ug_comparison_key(p->comparison),p->n);
 if(!ok){free(b.s);return false;}
 out->proof=cb_take(&b);return out->proof!=NULL;
}
static bool proof_writing(const UgWriting *p,UgAnswer *out){
 ChatBuf b={0};bool ok=cb_fmt(&b,"文書種別=%s;言語入口=%u;未実行の文書候補;正準意味役割の順序保持;実測・許可・外部作用の生成なし",
 ug_genre_key(p->genre),(unsigned)p->locale);
 if(ok&&p->act)ok=cb_fmt(&b,";伝達作用=%s",ug_act_key(p->act));
 if(ok&&p->topic)ok=cb_fmt(&b,";明示対象=%s",p->topic);
 if(ok&&p->recipient)ok=cb_fmt(&b,";宛先=%s;明示内容=%s",p->recipient,p->action);
 if(ok&&p->explicit_count)ok=cb_fmt(&b,";要求個数=%zu",p->count);
 if(!ok){free(b.s);return false;}
 out->proof=cb_take(&b);return out->proof!=NULL;
}
bool ug_construct(const Knowledge *k,const char *original,const char *previous,const OutContract *format,UgAnswer *out){
 memset(out,0,sizeof *out);
 if(!original||strlen(original)>UG_MAX_OUTPUT)return true;
 UgTransform t={0};bool ok=ug_transform_parse(original,previous,&t);
 if(ok&&t.recognized){
  out->recognized=true;out->exclusive=t.previous;ok=ug_transform_render(&t,&out->text,&out->complete);
  if(ok&&out->complete){
   ok=ug_transform_contract(t.op,format,out);
   if(ok&&out->complete)ok=proof_transform(&t,out);
  }
  ug_transform_free(&t);return ok;
 }
 ug_transform_free(&t);
 if(!ok)return false;
 if(!ug_pipeline(original,previous,format,out))return false;
 if(out->recognized)return true;
 if(format&&format->owner)return true;
 UgControls controls={0};char *base=NULL;
 if(!ug_conditions(original,&base,&controls))return false;
 bool controls_complete=controls.recognized&&base;
 const char *request=controls_complete?base:format&&format->handled&&format->request&&!format->unparsed_constraint?format->request:original;
 UgWriting w={0};ok=ug_writing_parse(request,&w);
 if(ok&&!w.recognized&&request!=original){ug_writing_free(&w);ok=ug_writing_parse(original,&w);}
 OutContract merged={0};
 if(ok&&w.recognized){
  out->recognized=true;
  if(format)ok=contract_clone(format,&merged);
  if(ok&&controls_complete){
   merged.unparsed_constraint=false;ok=contract_intersect(&merged,&controls.out);
  }
  if(ok)ok=ug_writing_generate(k,&w,&merged,&controls,&out->text,&out->complete);
  if(ok&&out->complete)ok=proof_writing(&w,out);
 }
 contract_free(&merged);ug_writing_free(&w);free(base);ug_controls_free(&controls);return ok;
}
