/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_table.h"
static bool prefix(JqSpan*s,const char*x){if(!jq_starts(*s,x))return false;s->a+=strlen(x);*s=jq_trim(*s);return true;}
static bool quoted_name(JqSpan*s,JqSpan*out){
    if(!prefix(s,"表「"))return false;
    const char*p=jq_find(*s,"」");if(!p||p==s->a)return false;
    *out=jq_trim((JqSpan){s->a,p});s->a=p+strlen("」");return jq_len(*out)<JTB_NAME;
}
bool jtb_query(const char*q,JtbQuery*out){
    memset(out,0,sizeof *out);if(!q||strlen(q)>CHAT_QUERY_MAX||!chat_utf8(q))return false;
    JqSpan s=jq_question(q);
    if(jq_starts(s,"表「")){
        if(!quoted_name(&s,&out->a))return false;
        out->named=true;
        if(prefix(&s,"と")){
            if(!quoted_name(&s,&out->b)||jq_eq(out->a,out->b)||!prefix(&s,"を"))return false;
            const char*sep=jq_find(s,"で");if(!sep||sep==s.a)return false;
            out->key=jq_trim((JqSpan){s.a,sep});s.a=sep+3;
            if(prefix(&s,"内部結合した表"))out->join=2;
            else if(prefix(&s,"左結合した表"))out->join=3;
            else if(prefix(&s,"結合した表"))out->join=1;
            else return false;
        }
        if(!prefix(&s,"の")&&!prefix(&s,"で"))return false;
    }else{
        static const char*const p[]={"この表の","この表で","記録表の","記録表で","CSVの","CSVで","TSVの","TSVで","Markdown表の","Markdown表で","表の","表で",NULL};
        bool found=false;for(size_t i=0;p[i];i++)if(prefix(&s,p[i])){found=true;break;}
        if(!found)return false;
    }
    /* The right-hand side asks for a result, not data. Preserve meaningful
       units there via the operation grammar rather than treating them as cells. */
    out->op=s;return jq_len(s)>0;
}
bool reading_ja_table_scope(const char*q){
    /* Reserve the explicit table namespace even when the operation is malformed. */
    if(!q||strlen(q)>CHAT_QUERY_MAX||!chat_utf8(q))return false;
    JqSpan s=jq_question(q);static const char*const p[]={"表「","この表の","この表で","記録表の","記録表で","CSVの","CSVで","TSVの","TSVで","Markdown表の","Markdown表で","表の","表で",NULL};
    for(size_t i=0;p[i];i++)if(jq_starts(s,p[i]))return true;
    return false;
}
bool reading_ja_table_source_scope(const char*b,const char*q){
    if(!jq_safe(b,q))return false;
    /* An implicit table operation is owned only for a table-structured source
       AND a uniquely resolvable explicit column/operator query. */
    JtbData d;if(!jtb_parse(b,&d))return false;
    bool owns=false;if(d.n==1){
        JqSpan s=jq_question(q),a;
        static const char*const ops[]={"の合計","の平均","の中央値","の最大値","の最小値","の欠損数","の重複数","の種類数","の値一覧",NULL};
        for(size_t i=0;ops[i];i++){const char*p=jq_find(s,ops[i]);if(!p)continue;a=(JqSpan){s.a,p};JqSpan tail={p+strlen(ops[i]),s.z};if((!jq_len(tail)||jq_starts(tail,"は"))&&jtb_col(d.t,a)>=0){owns=true;break;}}
    }
    jtb_free_data(&d);return owns;
}
