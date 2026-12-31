/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include "chat_ja_artifact.h"
bool ja_doc_render(const JaDocPlan*p,char **candidate,char **proof){
 *candidate=NULL;*proof=NULL;
 if(!p->recognized||p->conflict||!p->schema)return true;
 ChatBuf b={0},e={0};bool used[JA_D_FIELDS]={0};
 bool ok=cb_fmt(&b,"%s\n",p->schema->name)&&cb_fmt(&e,"日本語文書構成：種別=%s。入力欄を原文のまま保持し、未指定の座標には未記入欄を設ける。外部観測または承認を主張しない。",p->schema->name);
 if(ok&&p->topic){ok=cb_fmt(&b,"件名：%s\n",p->topic)&&cb_fmt(&e,"対象=%s。",p->topic);}
 if(ok)ok=cb_add(&b,"\n");
 for(size_t i=0;i<p->schema->n&&ok;i++){
    JaDocField f=p->schema->field[i];const char*v=p->values[f];used[f]=true;
    if(!v&&f==JA_D_OBJECT)v=p->topic;
    ok=cb_fmt(&b,"%s\n%s\n\n",ja_doc_field_label(f),v?v:"［未記入］");
 }
 /* No loss of explicitly supplied coordinates outside the base schema. */
 for(size_t i=0;i<JA_D_FIELDS&&ok;i++)if(!used[i]&&p->values[i])
    ok=cb_fmt(&b,"%s\n%s\n\n",ja_doc_field_label((JaDocField)i),p->values[i]);
 if(ok){*candidate=cb_take(&b);*proof=cb_take(&e);ok=*candidate&&*proof;}
 else{free(b.s);free(e.s);}
 if(!ok){free(*candidate);free(*proof);*candidate=*proof=NULL;}
 return ok;
}
bool ja_doc_construct(const char *input,char **candidate,char **proof){
 JaDocPlan p={0};*candidate=NULL;*proof=NULL;
 bool ok=ja_doc_parse(input,&p);
 if(ok)ok=ja_doc_render(&p,candidate,proof);
 ja_doc_free(&p);return ok;
}
