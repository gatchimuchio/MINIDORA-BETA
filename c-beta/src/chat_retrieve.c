/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
void retrieval_free(RetrievalCorpus *c){kb_close(&c->facts);*c=(RetrievalCorpus){0};}
static bool truncated(const char *s){
    return chat_contains(s,"...")||chat_contains(s,"…")||chat_contains(s,"[...]")||chat_contains(s,"［…］");
}
static bool uncertain(const char *s){
    const char *const marks[]={"?","？"," if ","if ","unless "," may ","might ","probably ","allegedly "," not "," never "," no longer ","もし","なら","かもしれ","とされる","と仮定","ではない"};
    for(size_t i=0;i<sizeof(marks)/sizeof(*marks);i++)if(chat_contains(s,marks[i]))return true;
    return false;
}
/* Match the explicitly named source subject, allowing only intervening
 * balanced name glosses. No arbitrary pronoun or inferred topic binding. */
static const char *named_predicate(const SearchHit *h,const char *sentence,bool *english){
    if(!h->title||!*h->title||strlen(h->title)>256)return NULL;
    size_t n=strlen(h->title);if(strlen(sentence)<=n||strncmp(sentence,h->title,n))return NULL;
    const char *p=sentence+n;
    while(*p==' ')p++;
    if(*p=='('||!strncmp(p,"（",3)){
        unsigned depth=0;
        do{
            if(*p=='('){depth++;p++;}
            else if(!strncmp(p,"（",3)){depth++;p+=3;}
            else if(*p==')'){depth--;p++;}
            else if(!strncmp(p,"）",3)){depth--;p+=3;}
            else p++;
        }while(*p&&depth);
        if(depth)return NULL;
        while(*p==' ')p++;
    }
    if(!strncmp(p,"is ",3)){*english=true;return p+3;}
    if(!strncmp(p,"は",3)){*english=false;p+=3;while(*p==' ')p++;if(!strncmp(p,"、",3))p+=3;return p;}
    return NULL;
}
static bool titled_definition(const Knowledge *k,Knowledge *out,const SearchHit *h,const char *sentence){
    bool en=false;const char *value=named_predicate(h,sentence,&en);
    if(!value||!*value||uncertain(value)||truncated(value))return false;
    if(en&&strncmp(value,"a ",2)&&strncmp(value,"an ",3)&&strncmp(value,"the ",4))return false;
    return kb_add(out,kb_alias(k,"entity",h->title),"定義",value,false,h->url,sentence);
}
static void strip_tail(char *s){
    const char *ends[]={"。",".","である","です"};
    for(size_t pass=0;pass<2;pass++)for(size_t i=0;i<4;i++){
        size_t n=strlen(s),m=strlen(ends[i]);if(n>=m&&!strcmp(s+n-m,ends[i]))s[n-m]=0;
    }
}
static const char *known_property(const Knowledge *k,const char *text){
    for(size_t i=0;i<k->alias_count;i++){
        const Alias *a=&k->aliases[i];
        if(!strncmp(a->kind,"relation",8)&&(chat_equal(a->alias,text)||chat_equal(a->canonical,text)))return a->canonical;
    }
    return NULL;
}
/* Normalize a nominal property assertion, not a transitive inference:
 * "A is the R of B" and "A は B の R" both explicitly assert B.R=A.
 * Recognize vocabulary properties only, reject qualified complements,
 * and preserve the exact originating sentence for the decision module. */
static bool titled_relation(const Knowledge *k,Knowledge *out,const SearchHit *h,const char *sentence){
    bool en=false;const char *v=named_predicate(h,sentence,&en);if(!v||!*v)return false;
    char *subject=NULL,*properties=NULL;
    if(en){
        if(strncmp(v,"the ",4))return false;
        v+=4;const char *of=strstr(v," of ");if(!of)return false;
        properties=chat_slice(v,(size_t)(of-v));subject=chat_trim(of+4);
    }else{
        const char *of=strstr(v,"の");if(!of)return false;
        /* Use final possessive separator; the complete left side is the subject. */
        for(const char *next=strstr(of+3,"の");next;next=strstr(next+3,"の"))of=next;
        subject=chat_slice(v,(size_t)(of-v));properties=chat_trim(of+3);
    }
    bool parsed=false;
    if(!subject||!properties)goto end;
    strip_tail(subject);strip_tail(properties);
    if(!*subject||!*properties||strlen(subject)>256||strpbrk(subject,",;:!?()")||chat_contains(subject,"、")||chat_contains(subject,"（")||chat_contains(subject," which ")||chat_contains(subject," and ")||chat_contains(subject," or "))goto end;
    /* A conjunction of properties shares the explicit complement.
       Unknown conjuncts are not converted to a property. */
    for(char *p=properties;p&&*p;){
        char *next=en?strstr(p," and "):NULL;if(next){*next=0;next+=5;}
        char *r=chat_trim(p);const char *canonical=r?known_property(k,r):NULL;
        if(canonical&&kb_add(out,kb_alias(k,"entity",subject),canonical,kb_alias(k,"entity",h->title),false,h->url,sentence))parsed=true;
        free(r);p=next;
    }
end:
    free(subject);free(properties);return parsed;
}
bool retrieval_corpus(const Knowledge *k,const SearchResults *hits,RetrievalCorpus *out){
    *out=(RetrievalCorpus){0};
    for(size_t i=0;i<hits->count;i++){
        const SearchHit *h=&hits->hits[i];if(!h->snippet||!h->url||!*h->url)continue;
        out->documents++;
        char *sentences[64]={0};size_t n=lang_sentences(h->snippet,sentences,64);
        if(!n){out->unparsed++;continue;}
        for(size_t j=0;j<n;j++){
            Knowledge temporary={0};
            /* Search excerpts with omissions are incomplete observations,
               not full affirmative propositions. */
            bool parsed=false;
            if(!truncated(sentences[j])&&!uncertain(sentences[j])){
                /* Search feeds sometimes prefix the exact page title to
                   the excerpt. That metadata is not a proposition subject. */
                const char *clause=sentences[j];size_t title_len=h->title?strlen(h->title):0;
                if(title_len&&strlen(clause)>title_len&&!strncmp(clause,h->title,title_len)&&clause[title_len]==':'){
                    clause+=title_len+1;while(isspace((unsigned char)*clause))clause++;
                }
                parsed=passage_nominal_facts(k,&temporary,clause,sentences[j]);
                if(!parsed)parsed=passage_fact(k,&temporary,clause);
                bool definition=titled_definition(k,&temporary,h,clause);
                if(!parsed)parsed=titled_relation(k,&temporary,h,clause);
                parsed=definition||parsed;
            }
            if(parsed){
                for(size_t f=0;f<temporary.count;f++){
                    const Fact *x=&temporary.facts[f];
                    if(!kb_add(&out->facts,x->subject,x->relation,x->value,false,h->url,sentences[j])){
                        kb_close(&temporary);for(size_t z=j;z<n;z++)free(sentences[z]);retrieval_free(out);return false;
                    }
                    out->statements++;
                }
            }else out->unparsed++;
            kb_close(&temporary);free(sentences[j]);
        }
    }
    return true;
}
bool retrieval_claims(const RetrievalCorpus *c,const SemFrame *f,Evidence *e){
    if(f->op==SEM_REVERSE)return true; /* cannot establish unrestricted reverse completeness */
    for(size_t i=0;i<c->facts.count;i++){
        const Fact *x=&c->facts.facts[i];
        if(chat_equal(x->subject,f->subject)&&chat_equal(x->relation,kb_relation_key(f->relation))){
            if(e->n==CHAT_EVIDENCE_MAX){evidence_free(e);return true;} /* refuse partial competing set */
            if(!evidence_add(e,x->value,x->origin,x->document,"retrieved-explicit-relation-v1"))return false;
        }
    }return true;
}
/* Parse each source in its own strict graph. Never concatenate snippets:
 * identity and reference resolution may use only the originating source.
 * Explicitly truncated material is relevant context, not direct evidence.
 * Competing source values stay separate for the HDS decision boundary. */
bool retrieval_graph_claims(const Knowledge *k,const SearchResults *hits,const char *question,Evidence *e,RetrievedGraph *state){
    *state=(RetrievedGraph){0};
    for(size_t i=0;i<hits->count;i++){
        const SearchHit *h=&hits->hits[i];
        if(!h->url||!*h->url||!h->snippet||!*h->snippet||truncated(h->snippet))continue;
        DocGraph *g=NULL;DocAnswer r={0};Evidence local={0};
        bool ok=doc_graph_build_observed(k,h->snippet,&g);
        if(ok&&doc_graph_source_limited(g)){doc_graph_free(g);continue;}
        if(ok)ok=doc_graph_discourse_query(k,g,question,&local,&r);
        if(ok&&!r.handled&&!r.conflict&&!local.n){
            free(r.focus);r=(DocAnswer){0};
            ok=doc_graph_query(k,g,question,&local,&r);
        }
        if(ok&&r.conflict)state->conflict=true;
        if(ok&&r.identity_blocked)state->ambiguous=true;
        if(ok&&r.blocked)state->qualified=true;
        if(ok&&local.n&&!r.conflict&&!r.blocked){
            if(state->sources&&state->polar!=r.polar)state->ambiguous=true;
            state->polar=r.polar;state->sources++;
            for(size_t j=0;j<local.n&&ok;j++){
                if(e->n==CHAT_EVIDENCE_MAX){state->limited=true;break;}
                const MdDecisionEvidence *v=&local.e[j];
                ok=evidence_add(e,v->value,h->url,v->document,"retrieved-clause-v1");
            }
        }
        evidence_free(&local);free(r.focus);doc_graph_free(g);
        if(!ok){evidence_free(e);return false;}
    }
    if(state->limited)evidence_free(e);
    return true;
}
static size_t lexical_overlap(const char *sentence,const char *q){
    size_t score=0;
    /* Latin words and UTF-8 adjacent codepoint pairs, independent of the
       fixed vocabulary. The score selects an excerpt, never establishes
       factual truth or semantic equivalence. */
    for(size_t i=0;q[i];){
        const unsigned char ch=(unsigned char)q[i];size_t len=0;
        if(ch<128&&isalnum(ch)){while(q[i+len]&&(unsigned char)q[i+len]<128&&isalnum((unsigned char)q[i+len]))len++;}
        else if(ch>=0xc2){len=ch<0xe0?2:ch<0xf0?3:4;unsigned char next=(unsigned char)q[i+len];if(next>=0xc2)len+=next<0xe0?2:next<0xf0?3:4;}
        else{i++;continue;}
        if(len>=3){char *token=chat_slice(q+i,len);if(!token)return score;if(chat_contains(sentence,token))score++;free(token);}
        i+=len;
    }return score;
}
bool retrieval_excerpt(const Knowledge *k,const SearchHit *h,const char *query,Evidence *e){
    if(!h->snippet||!*h->snippet||!h->url||!*h->url)return true;
    char *parts[64]={0};size_t n=lang_sentences(h->snippet,parts,64);
    if(!n)return evidence_add(e,h->snippet,h->url,h->snippet,"retrieved-excerpt-v2");
    char *entities[8]={0};size_t en=kb_entities(k,query,entities,8);
    size_t best=0,max=0;
    for(size_t i=0;i<n;i++){
        size_t score=lexical_overlap(parts[i],query);
        for(size_t j=0;j<en;j++){
            const char *a=kb_label(k,"entity",entities[j],chat_is_english(query));
            if(chat_contains(parts[i],a)||chat_contains(parts[i],entities[j]))score+=4;
        }
        if(i==0||score>max){best=i;max=score;}
    }
    ChatBuf b={0};cb_fmt(&b,"%s%s%s",h->title?h->title:"",h->title&&*h->title?": ":"",parts[best]);
    char *v=cb_take(&b);bool ok=v&&*v&&evidence_add(e,v,h->url,h->snippet,"retrieved-ranked-excerpt-v2");
    free(v);for(size_t i=0;i<n;i++)free(parts[i]);for(size_t i=0;i<en;i++)free(entities[i]);return ok;
}
