/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_discourse_private.h"

bool jd_build_graph(JdGraph*g,const char*body){
    g->body=body;g->previous=JD_NONE;
    if(!body||strlen(body)>CHAT_DOCUMENT_MAX||!chat_utf8(body)){g->limited=true;return true;}
    JaReadScanner sc={body,0,false};JaReadSpan sentence;
    while(!g->limited&&jr_next_clause(&sc,&sentence)){
        bool handled=false;
        if(!jd_extract_quote(g,sentence,sentence,&handled))return false;
        if(handled){g->previous=JD_NONE;continue;}
        if(!jd_extract_rule(g,sentence,sentence,&handled))return false;
        if(handled){g->previous=JD_NONE;continue;}
        /* 文頭接続を優先する。「そのために...」を単独命題に
           削り替えない。直前の同一資料の所有座標を保持。 */
        if(!jd_follow_clause(g,sentence,sentence,&handled))return false;
        if(handled)continue;
        g->previous=JD_NONE;
        if(!jd_extract_compound(g,sentence,sentence,&handled))return false;
        if(handled)continue;
        size_t j=jd_parse_add(g,sentence,(JaReadSpan){0},NULL,true,false,false,sentence);
        if(j!=JD_NONE)g->previous=j;

    }
    if(sc.incomplete)g->limited=true;
    if(g->limited)return true;
    return jd_close_rules(g);
}

bool jd_query_fact(const JdGraph*g,const JaReadFrame*q,JdAnswer*a){
    if(!a->recognized)for(size_t j=0;j<g->n;j++){
        const JdAtom*x=g->atoms+j;
        if((x->dependent||x->nonactual||x->derived)&&jd_match(q,&x->f,false)){a->recognized=true;break;}
    }
    if(!a->recognized)return true;
    for(size_t j=0;j<g->n;j++){
        const JdAtom*x=g->atoms+j;const JaReadFrame*f=&x->f;
        if(!jd_match(q,f,false))continue;
        if(x->conflict){a->contrary=true;a->have=false;return true;}
        if(!x->direct&&!x->derived)continue;
        if(f->negative&&jd_extra(q,f))continue;
        if(q->ask==JR_POLAR)jd_answer_offer(a,jr_cspan(q->negative==f->negative?"一致":"反証"),true,&x->proof);
        else if(q->ask>=0&&q->ask<JR_ROLE_COUNT&&q->negative==f->negative)
            jd_answer_offer(a,f->role[q->ask],false,&x->proof);
    }
    return true;
}

bool reading_ja_discourse_scope(const Knowledge*k,const char*q){
    if(!k||!q||!*q||!jd_japanese(jr_cspan(q)))return false;
    JaReadSpan question=jr_trim(jr_cspan(q));
    if(jd_reference_scope(question))return true;
    /* 数量・集合・一般属性の質問にはこの境界を適用しない。 */
    static const char*const signals[]={"なぜ","何故","どうして","理由","原因","目的","何のため","後","前","条件","場合","なら","と言","と述べ","と話","報告","説明","回答","と書","と考","と思","「","『"};
    bool seen=false;
    for(size_t j=0;j<sizeof signals/sizeof*signals;j++)if(jr_contains(question,signals[j])){seen=true;break;}
    if(!seen)return false;
    JdGraph*g=calloc(1,sizeof*g);if(!g)return false;
    g->k=k;JdAnswer a={0};
    bool ok=jd_query_quote(g,question,&a);
    if(ok&&!a.recognized)ok=jd_query_condition(g,question,&a);
    if(ok&&!a.recognized)ok=jd_query_relation(g,question,&a);
    bool scope=ok&&a.recognized;free(g);return scope;
}
bool reading_ja_discourse_status(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar,bool*recognized,bool*contrary){
    *polar=false;*recognized=false;*contrary=false;
    if(!k||!body||!*body||!q||!*q||out->n||!jd_japanese(jr_cspan(q)))return true;
    if(i&&i->hard_limited)return true;
    /* 単文だけの資料は既存の単一座標作用へ任せる。照応だけは
       直前に採用した質問を原文に再照合するため同じ形態器を使う。 */
    const char*const trigger[]={"ので","ため","結果","てから","でから","後","前","そして","さらに","次に","続いて","その結果","その後","それから","しかし","けれど","、かつ","、また","なら","場合","もし","仮に","すれば","したら","であれば","でなければ","が、","「","『","\"","“","と言","と述べ","と話","と発言","と報告","と説明","と回答","と答え","と伝え","と告げ","と考","と思","と書","同人","その人","その担当者","同じ主体","同じ対象","同じ装置","同装置"};
    bool relevant=reading_ja_discourse_scope(k,q)||(i&&i->recent_question&&i->recent_answer);
    for(size_t j=0;j<sizeof trigger/sizeof *trigger;j++)if(strstr(body,trigger[j])){relevant=true;break;}
    if(!relevant)return true;
    JdGraph*g=calloc(1,sizeof*g);if(!g)return false;
    g->k=k;bool ok=jd_build_graph(g,body);
    if(ok&&!g->limited){
        JdAnswer a={0};
        JaReadSpan question=jr_trim(jr_cspan(q));
        ok=jd_query_quote(g,question,&a);
        if(ok&&!a.recognized)ok=jd_query_condition(g,question,&a);
        if(ok&&!a.recognized)ok=jd_query_relation(g,question,&a);
        if(ok&&!a.recognized)ok=jd_query_reference(g,i,q,&a);
        if(ok&&!a.recognized){
            JaReadFrame f={0};if(jd_parse_frame(k,question,true,&f))ok=jd_query_fact(g,&f,&a);
        }
        if(ok)ok=jd_answer_emit(&a,out,polar,recognized,contrary);
    }
    jd_graph_free(g);return ok;
}
