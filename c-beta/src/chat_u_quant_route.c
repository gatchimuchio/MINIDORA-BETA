/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_quant.h"

/* Independent source observation and deterministic relation operation.
   Adoption, conflict handling and conversation state belong to HDS. */
bool reading_u_quant_status(const Knowledge*k,const char*body,const ReadIndex*index,const char*question,Evidence*out,bool*polar,bool*recognized,bool*conflict){
 (void)k;*polar=*recognized=*conflict=false;
 if(!body||!question||(index&&index->hard_limited))return true;
 UqQuery q={0};if(!uq_parse(question,&q))return true;
 UqTable*t=calloc(1,sizeof *t);if(!t)return false;
 bool ok=uq_collect(body,t);
 UqSelection s={0};if(ok)ok=uq_select(t,&q,&s);
 if(ok&&!t->limited&&uq_incomplete(body,t,&q)){*recognized=true;free(t);return true;}
 if(!ok||!s.n||t->limited){free(t);return ok;}
 if(s.conflict){*recognized=*conflict=true;free(t);return true;}
 char value[512]={0};
 bool complete=uq_reduce(&q,&s,value,conflict)||uq_order(&q,&s,value,conflict)||uq_threshold(&q,&s,value);
 if(*conflict){*recognized=true;free(t);return true;}
 if(!complete||!*value){
    /* A known set with an unsupported/undefined arithmetic result
       must not fall through to a literal operand in the ordinary route. */
    if(s.n>=2||q.n==s.n)*recognized=true;
    free(t);return true;
 }
 const char*a=s.rows[0]->a,*z=s.rows[0]->z;
 for(size_t i=1;i<s.n;i++){if(s.rows[i]->a<a)a=s.rows[i]->a;if(s.rows[i]->z>z)z=s.rows[i]->z;}
 if(z<=a||z-a>CHAT_DOCUMENT_MAX){free(t);return true;}
 char*proof=chat_slice(a,(size_t)(z-a));
 if(!proof){free(t);return false;}
 ok=evidence_add(out,value,"提示資料（数量関係の演算）",proof,"u-quant-relation-v1");
 free(proof);free(t);
 if(ok){*recognized=true;*polar=q.polar;}
 return ok;
}
