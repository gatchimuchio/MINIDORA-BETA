/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_repair.h"
#include "chat_next_discourse.h"
/* Fronted interrogative PPs and stranded interrogative PPs share the
   role. Preserve the preposition exactly. */
static bool eqc_aux(const char*s){return ND_IS(s,"am","is","are","was","were","did","do","does","has","have","had","will","would","can","could","should","must","may","might");}
static bool eqc_prep(const char*s){return ND_IS(s,"to","from","by","with","for","about","of","in","on","at","under","over","through","against","near","into","onto","upon","around");}
bool reading_exp2_query_coordinates(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    (void)i;if(!k||!b||!q||!out||!p||out->n||strlen(q)>512||strlen(b)>65536||er_ref(q))return true;
    *p=false;
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,ND_WORD_LIMIT);
    if(n<4||!eqc_prep(w[0].key)||!ND_IS(w[1].key,"who","whom","what","which"))return true;
    size_t a=2;while(a<n&&!eqc_aux(w[a].key))a++;
    if(a==n||a+2>n||a>6)return true;
    if(ND_IS(w[1].key,"who","whom")&&a!=2)return true;
    if(!strcmp(w[1].key,"which")&&a==2)return true;
    if(a>2&&ND_IS(w[2].key,"year","month","day","time","age","date","hour","period","extent","degree","way","reason"))return true;
    for(size_t j=1;j<n;j++)if(ND_IS(w[j].key,"or","and","else","first","last","except","among","only","both","not"))return true;
    for(const char*z=w[0].s.a;*z;z++)if(*z==','||*z=='"'||*z==':'||*z==';')return true;
    if(eqc_prep(w[n-1].key))return true;
    ChatBuf c={0};bool ok=true;
    if(!strcmp(w[1].key,"whom"))ok=cb_add(&c,"Who ");
    else ok=cb_addn(&c,w[1].s.a,(size_t)(w[a].s.a-w[1].s.a));
    if(ok)ok=cb_addn(&c,w[a].s.a,(size_t)(w[n-1].s.z-w[a].s.a))&&cb_add(&c," ")&&cb_add(&c,w[0].key)&&cb_add(&c,"?");
    Evidence e={0};bool p2=false,conf=false;
    if(ok)ok=reading_registry_raw_status(k,b,c.s,&e,&p2,&conf);
    if(ok&&!conf&&!p2&&reading_raw_proof_valid(b,&e)){
        for(size_t j=0;j<e.n;j++)if(!chat_ascii_word_match(e.e[j].document,w[0].key))conf=true;
        if(!conf){*out=e;e=(Evidence){0};}
    }
    evidence_free(&e);free(c.s);return ok;
}
