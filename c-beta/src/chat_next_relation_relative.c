/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_next_relation_private.h"
#include "chat_hds_meaning.h"
#include "chat_exp5_ref_private.h"
bool reading_next_relation_roles(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);

/* Relative-clause gap projection. These views are only derived from an
 * asserted sentence's overt syntactic structure. The original source
 * sentence is retained, and downstream extractors may only supply a
 * contiguous answer from it. No new facts are installed in knowledge. */
typedef struct{
    const Knowledge*k;const char*q,*a,*z;const NrxTokens*t;
    NrxPick*out;size_t projections;HmGraph*graph;
} NrvWork;
static bool nrv_transitive(const char*s){
    return NRX_IS(s,"build","construct","make","create","design","invent","write","author","compose","publish","read","buy","purchase","sell","find","discover","lose","take","carry","catch","borrow","lend","receive","give","send","deliver","use","choose","select","repair","fix","paint","clean","open","close","lock","unlock","destroy","damage","break","visit","meet","hire","employ","teach","help","rescue","save","call","name","see","hear","watch","photograph","draw","collect","accept","reject","own","possess","keep","store","move","transport","wear","hold","lift","eat","drink","prepare","cook","plant","grow","cut","finish","complete","test","inspect","examine","study","measure","record","release","produce","develop","introduce","award","win","play","perform","learn","like","love","hate","admire","recognize","recognise","remember","forget","follow","lead","invite","contact","interview","greet","host","organize","organise","manage","direct","found","establish","sponsor","support","operate","drive","ride");
}
static bool nrv_wh(const char*s){return NRX_IS(s,"what","who","whom","whose","where","when","which","how");}
static bool nrv_nominal(const Knowledge*k,const NrxTokens*t,NrxSpan x){
    if(!nrx_np(t,x))return false;
    for(size_t j=x.a;j<x.z;j++){
        if(j>x.a&&nrx_finite(k,t,j)&&!nrx_det(t->w[j-1].k)&&!t->w[j].name)return false;
    }
    return true;
}
static bool nrv_source_value(const NrvWork*w,const char*v){
    if(!v||!*v||strlen(v)>512)return false;
    size_t n=strlen(v);const char*p=w->a;
    while((p=strstr(p,v))&&p+n<=w->z){
        if((p==w->a||!nrx_word((unsigned char)p[-1]))&&(p+n==w->z||!nrx_word((unsigned char)p[n])))return true;
        p++;
    }
    return false;
}
static bool nrv_query_relevant(const NrvWork*w,const char*view){
    NrxTokens q=nrx_tokenize(w->q,w->q+strlen(w->q)),v=nrx_tokenize(view,view+strlen(view));
    if(q.overflow||v.overflow)return false;
    size_t hits=0;
    for(size_t j=1;j<q.n;j++){
        const char*s=q.w[j].k;
        if(nrv_wh(s)||nrx_aux(s)||nrx_det(s)||nrx_prep(s)||NRX_IS(s,"many","much","old","long","name","kind","type","year","day","time","month"))continue;
        bool found=false;
        for(size_t i=0;i<v.n;i++){
            if(nrx_eq(&v,i,s)){found=true;break;}
            if(!q.w[j].name&&nrx_match(w->k,&v,i,LX_BASE|LX_PART|LX_PAST|LX_THIRD|LX_ING,s)){found=true;break;}
        }
        if(!found)return false;
        hits++;
    }
    return hits>=1;
}
/* The legacy relative parser supplies the licensed gap view. Parse it
   only to recover typed coordinates, then discard its generated prose;
   the actual source sentence is the proof. No downstream surface answer
   engine is invoked in graph observation mode. */
static bool nrv_graph_view(NrvWork*w,const char*view){
    DocGraph*d=NULL;HmGraph local={.body=view};
    bool ok=doc_graph_build(w->k,view,&d)&&hm_observe_docgraph(d,&local);doc_graph_free(d);
    char*proof=chat_slice(w->a,(size_t)(w->z-w->a));if(!proof)ok=false;
    for(size_t j=0;j<local.n&&ok;j++){
        HmFrame f=local.v[j];
        if(f.scope!=HM_ASSERT||f.speech||f.negative||f.modal||f.qualifier||f.derived||!f.role[HM_SUBJECT])continue;
        bool grounded=true;
        for(size_t r=0;r<HM_ROLES;r++)if(f.role[r]&&!nrv_source_value(w,f.role[r])){grounded=false;break;}
        if(!grounded)continue;
        f.source=proof;f.source_positioned=true;f.source_offset=(size_t)(w->a-w->graph->body);f.projection=true;
        ok=hm_graph_add(w->graph,&f);
    }
    free(proof);hm_graph_free(&local);return ok;
}
static void nrv_view(NrvWork*w,ChatBuf*b){
    if(!b->s||b->failed||w->out->failed||w->out->conflict||w->projections>=32){free(b->s);return;}
    if(!cb_add(b,".")){free(b->s);w->out->failed=true;return;}
    w->projections++;
    if(w->graph){if(!nrv_graph_view(w,b->s))w->out->failed=true;free(b->s);return;}
    if(!nrv_query_relevant(w,b->s)){free(b->s);return;}
    Evidence e={0};bool p=false;
    bool ok=reading_next_relation_roles(w->k,b->s,NULL,w->q,&e,&p);
    if(ok&&!e.n)ok=reading_broad_extract(w->k,b->s,w->q,&e);
    if(!ok)w->out->failed=true;
    if(ok&&!p)for(size_t i=0;i<e.n;i++){
        if(nrv_source_value(w,e.e[i].value))nrx_accept_value(w->out,e.e[i].value,w->a,w->z);
    }
    evidence_free(&e);free(b->s);
}
static bool nrv_space(ChatBuf*b){return cb_add(b," ");}
static bool nrv_part(ChatBuf*b,NrvWork*w,size_t a,size_t z){return nrx_append(b,w->t,(NrxSpan){a,z});}
static size_t nrv_outer_start(const NrvWork*w,size_t rel,size_t first){
    const NrxTokens*t=w->t;
    /* Restriction to a top-level relative clause: the first comma after
       its predicate or a subsequent unambiguous predicate closes it. */
    for(size_t j=first+1;j<t->n;j++){
        if(nrx_gap(t,j,",")){
            if(nrx_finite(w->k,t,j)||nrx_cop(t->w[j].k))return j;
            return t->n;
        }
        if(nrx_prep(t->w[j-1].k)||nrx_det(t->w[j-1].k)||nrx_conj(t->w[j-1].k)||nrx_aux(t->w[j-1].k))continue;
        if(nrx_conj(t->w[j].k))return t->n;
        if(nrx_cop(t->w[j].k)||(!t->w[j].name&&lexical_verb_known(w->k,t->w[j].k,LX_PAST)))return j;
        /* Present main verb following a proper name or a complete noun
           phrase also closes the clause; don't split a bare plural noun. */
        if(!t->w[j].name&&lexical_verb_known(w->k,t->w[j].k,LX_THIRD)&&
           (t->w[j-1].name||(j>rel+3&&nrx_det(t->w[j-2].k))||(j==first+1&&j+1<t->n&&nrx_prep(t->w[j+1].k))))return j;
    }
    return t->n;
}
static size_t nrv_subject_verb(const NrvWork*w,size_t a,size_t z){
    for(size_t j=a+1;j<z&&j-a<=12;j++){
        if(nrx_conj(w->t->w[j].k)||nrx_prep(w->t->w[j].k))return z;
        if(nrx_finite(w->k,w->t,j)&&!nrx_det(w->t->w[j-1].k)&&nrv_nominal(w->k,w->t,(NrxSpan){a,j}))return j;
    }
    return z;
}
static void nrv_relative(NrvWork*w,size_t rel,size_t ant_end,const char*prep){
    const NrxTokens*t=w->t;
    if(ant_end==0||rel+1>=t->n)return;
    size_t ant=0;
    const size_t main=nrv_subject_verb(w,0,ant_end);
    if(main<ant_end){
        /* Embedded object relative needs a simple matrix object noun phrase. */
        ant=main+1;
        if(nrx_aux(t->w[main].k))return;
    }
    if(!nrv_nominal(w->k,t,(NrxSpan){ant,ant_end}))return;
    size_t a=rel+1,verb=a;bool subject=!prep&&nrx_finite(w->k,t,a);
    if(!subject){
        verb=nrv_subject_verb(w,a,t->n);
        if(verb==t->n)return;
    }
    size_t end=ant==0?nrv_outer_start(w,rel,verb):t->n;
    if(end<=verb)return;
    /* Subject gap: "the mechanic who repaired the engine". */
    if(subject){
        ChatBuf b={0};if(nrv_part(&b,w,ant,ant_end)&&nrv_space(&b)&&nrv_part(&b,w,a,end))nrv_view(w,&b);else free(b.s);
    }else{
        size_t lexical=verb;
        if(nrx_aux(t->w[verb].k)){
            lexical++;if(lexical>=end)return;
        }
        char base[80]={0};
        if(!prep&&(!nrx_lemma(w->k,t,lexical,LX_PAST|LX_THIRD|LX_PART|LX_ING|LX_BASE,base)||!nrv_transitive(base)))return;
        /* For the object gap, an overt object would leave no licensed
           missing theme. A final preposition is accepted only as the
           stranded gap's own preposition. */
        size_t cursor=lexical+1;bool stranded=false;
        if(!prep&&cursor<end){
            if(!nrx_prep(t->w[cursor].k))return;
            if(cursor+1==end){stranded=true;prep=t->w[cursor].k;}
            else {
                /* Place the omitted object before an intact adjunct. */
                if(!NRX_IS(t->w[cursor].k,"in","at","on","during","after","before","with","from"))return;
            }
        }
        ChatBuf b={0};
        if(prep&&!stranded){
            if(nrv_part(&b,w,a,end)&&nrv_space(&b)&&cb_add(&b,prep)&&nrv_space(&b)&&nrv_part(&b,w,ant,ant_end))nrv_view(w,&b);else free(b.s);
        }else if(stranded){
            if(nrv_part(&b,w,a,end)&&nrv_space(&b)&&nrv_part(&b,w,ant,ant_end))nrv_view(w,&b);else free(b.s);
        }else{
            bool ok=nrv_part(&b,w,a,lexical+1)&&nrv_space(&b)&&nrv_part(&b,w,ant,ant_end);
            if(ok&&cursor<end)ok=nrv_space(&b)&&nrv_part(&b,w,cursor,end);
            if(ok)nrv_view(w,&b);else free(b.s);
        }
    }
    /* Removing an embedded restrictive modifier is safe only as a
       reference-preserving source view, not as an assertion about all
       members of its noun category. */
    if(!w->graph&&ant==0&&end<t->n){
        ChatBuf b={0};if(nrv_part(&b,w,0,ant_end)&&nrv_space(&b)&&nrv_part(&b,w,end,t->n))nrv_view(w,&b);else free(b.s);
    }
}
static void nrv_possessive(NrvWork*w,size_t rel){
    const NrxTokens*t=w->t;
    if(!rel||rel+3>=t->n||!nrv_nominal(w->k,t,(NrxSpan){0,rel}))return;
    size_t v=nrv_subject_verb(w,rel+1,t->n);
    if(v>=t->n)return;
    size_t end=nrv_outer_start(w,rel,v);
    if(end<=v)return;
    /* English genitive preserves owner and possessed object. */
    ChatBuf b={0};
    if(nrv_part(&b,w,0,rel)&&cb_add(&b,"'s ")&&nrv_part(&b,w,rel+1,end))nrv_view(w,&b);else free(b.s);
    if(end<t->n){
        ChatBuf m={0};if(nrv_part(&m,w,0,rel)&&nrv_space(&m)&&nrv_part(&m,w,end,t->n))nrv_view(w,&m);else free(m.s);
    }
}
static void nrv_apposition(NrvWork*w){
    const NrxTokens*t=w->t;
    for(size_t j=1;j<t->n&&j<=12;j++){
        if(!nrx_gap(t,j,",("))continue;
        if(!nrv_nominal(w->k,t,(NrxSpan){0,j}))return;
        size_t end=j+1;
        while(end<t->n&&!nrx_gap(t,end,",)"))end++;
        if(end>=t->n||!nrx_finite(w->k,t,end)||!nrv_nominal(w->k,t,(NrxSpan){j,end}))return;
        NrxSpan named={0,j};NrxSpan desc={j,end};
        /* Only unambiguous proper-name / descriptive-NP apposition, not
           two comma-separated list elements. */
        if(!t->w[named.a].name||nrx_det(t->w[named.a].k)||!nrx_det(t->w[desc.a].k))return;
        ChatBuf b={0};if(nrv_part(&b,w,0,j)&&nrv_space(&b)&&nrv_part(&b,w,end,t->n))nrv_view(w,&b);else free(b.s);
        if(w->graph)return;
        ChatBuf c={0};if(nrv_part(&c,w,j,end)&&nrv_space(&c)&&nrv_part(&c,w,end,t->n))nrv_view(w,&c);else free(c.s);
        return;
    }
}
bool reading_next_relation_relative(const Knowledge*k,const char*body,const ReadIndex*idx,const char*q,Evidence*out,bool*polar){
    (void)idx;*polar=false;if(!k||!body||!q||out->n||strlen(body)>CHAT_DOCUMENT_MAX)return true;
    NrxTokens query=nrx_tokenize(q,q+strlen(q));
    if(query.n<3||query.overflow||nrx_risky(&query)||!nrv_wh(query.w[0].k))return true;
    const char*p=body,*a,*z;NrxPick pick={0};
    while(!pick.failed&&!pick.conflict&&nrx_sentence(&p,&a,&z)){
        NrxTokens t=nrx_tokenize(a,z);
        if(t.n<5||t.overflow||nrx_risky(&t))continue;
        NrvWork w={.k=k,.q=q,.a=a,.z=z,.t=&t,.out=&pick};
        nrv_apposition(&w);
        for(size_t rel=1;rel<t.n&&rel<=24;rel++){
            if(NRX_IS(t.w[rel].k,"who","which","that","whom")){
                const char*prep=rel>1&&nrx_prep(t.w[rel-1].k)?t.w[rel-1].k:NULL;
                nrv_relative(&w,rel,rel-(prep?1:0),prep);
            }else if(nrx_eq(&t,rel,"whose"))nrv_possessive(&w,rel);
        }
    }
    return nrx_finish(&pick,out,"reading-relative-gap-v1");
}

/* Query-independent relative observations; source scope is shared with
   the R5 source grammar and quote paths never become independent facts. */
bool hm_observe_relative_views(const Knowledge*k,const char*body,HmGraph*g){
    if(!k||!body||!g||!g->body||strcmp(body,g->body))return false;
    body=g->body;const char*p=body,*end=body+strlen(body);NDSpan s;
    if(!chat_ascii_word_match(body,"who")&&!chat_ascii_word_match(body,"whom")&&!chat_ascii_word_match(body,"which")&&
       !chat_ascii_word_match(body,"that")&&!chat_ascii_word_match(body,"whose")&&!strchr(body,','))return true;
    /* Nested quote punctuation is not a sentence boundary for relative
       observation. The dedicated report/quotation provider owns it. */
    const char*q=body,*qa=NULL,*qz=NULL;
    while(nd_next_sentence(&p,end,&s)){
        while(!qa||qz<=s.a){
            qa=qz=NULL;
            while(q<end){
                const char*close=NULL;size_t width=0;
                if(*q=='"'){close="\"";width=1;}
                else if(end-q>=3&&!strncmp(q,"“",3)){close="”";width=3;}
                else if(end-q>=3&&!strncmp(q,"‘",3)){close="’";width=3;}
                else if(end-q>=3&&!strncmp(q,"「",3)){close="」";width=3;}
                if(!width){q++;continue;}
                qa=q;const char*z=strstr(q+width,close);qz=z?z+strlen(close):end;q=qz;break;
            }
            if(!qa)break;
        }
        if((qa&&qa<s.z&&s.a<qz)||!r5_assertive(s)||!nrx_span_valid(s.a,s.z))continue;
        NrxTokens t=nrx_tokenize(s.a,s.z);if(t.n<5||t.overflow||nrx_risky(&t))continue;
        NrxPick status={0};NrvWork w={.k=k,.a=s.a,.z=s.z,.t=&t,.out=&status,.graph=g};
        nrv_apposition(&w);
        for(size_t rel=1;rel<t.n&&rel<=24&&!status.failed;rel++){
            if(NRX_IS(t.w[rel].k,"who","which","that","whom")){
                const char*prep=rel>1&&nrx_prep(t.w[rel-1].k)?t.w[rel-1].k:NULL;
                nrv_relative(&w,rel,rel-(prep?1:0),prep);
            }else if(nrx_eq(&t,rel,"whose"))nrv_possessive(&w,rel);
        }
        if(status.failed)return false;
    }
    return true;
}
