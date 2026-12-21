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
/* Article title is an explicit document topic, but not a license to
 * resolve arbitrary pronouns. Extract only a directly named subject and
 * copular definition; parenthetical name glosses may intervene. */
static bool titled_definition(const Knowledge *k,Knowledge *out,const SearchHit *h,const char *sentence){
    if(!h->title||!*h->title||strlen(h->title)>256)return false;
    size_t n=strlen(h->title);if(strlen(sentence)<=n||strncmp(sentence,h->title,n))return false;
    const char *p=sentence+n,*value=NULL;
    while(*p==' ')p++;
    if(*p=='('){
        unsigned depth=0;do{if(*p=='(')depth++;else if(*p==')')depth--;p++;}while(*p&&depth);
        if(depth)return false;
        while(*p==' ')p++;
    }
    if(!strncmp(p,"is ",3))value=p+3;
    else if(!strncmp(p,"was ",4))return false; /* do not convert historical states to present */
    else if(!strncmp(p,"は",3))value=p+3;
    if(!value||!*value||uncertain(value)||truncated(value))return false;
    if(chat_is_english(value)&&strncmp(value,"a ",2)&&strncmp(value,"an ",3)&&strncmp(value,"the ",4))return false;
    return kb_add(out,kb_alias(k,"entity",h->title),"definition",value,false,h->url,sentence);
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
            if(!truncated(sentences[j])&&!uncertain(sentences[j])&&(passage_fact(k,&temporary,sentences[j])||titled_definition(k,&temporary,h,sentences[j]))){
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
        if(chat_equal(x->subject,f->subject)&&chat_equal(x->relation,f->relation)){
            if(e->n==CHAT_EVIDENCE_MAX){evidence_free(e);return true;} /* refuse partial competing set */
            if(!evidence_add(e,x->value,x->origin,x->document,"retrieved-explicit-relation-v1"))return false;
        }
    }return true;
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
