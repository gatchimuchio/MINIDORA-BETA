/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_table.h"
bool reading_ja_table_coordinates(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)k;(void)i;*polar=false;if(out->n||!jq_safe(body,q))return true;
    JtbQuery x;if(!jtb_query(q,&x)){
        if(!reading_ja_table_source_scope(body,q))return true;
        memset(&x,0,sizeof x);x.op=jq_question(q);
    }
    JtbData d;if(!jtb_parse(body,&d))return true;
    JtbTable joined={0};int a=jtb_table(&d,x.a);bool ok=true;
    if(a>=0){
        const JtbTable*t=d.t+a;
        if(x.join){int b=jtb_table(&d,x.b);if(b<0||!jtb_join(t,d.t+b,x.key,x.join,&joined))goto done;t=&joined;}
        ChatBuf result={0};if(jtb_operate(t,x.op,&result))ok=jq_evidence(out,result.s,t->raw,"ja_table","ja-table-v1",polar,false);
        free(result.s);
    }
done: jtb_free_table(&joined);jtb_free_data(&d);return ok;
}
