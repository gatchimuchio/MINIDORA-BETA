/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_context_private.h"

/* 先行採用回答の根拠・問い・補集合を保持する。
 * 「ほかには？」は話題を新規生成する要求ではない。同一疑問の
 * 明示的な役割・制約を保持し、原資料の独立文に再照合する。 */
typedef struct{
    const char *value,*proof,*question;
    NDWord words[ND_WORD_LIMIT];
    size_t count;
} NDPrior;
static bool ndf_same(const char*a,const char*b){
    NDWord x[ND_WORD_LIMIT],y[ND_WORD_LIMIT];
    size_t n=nd_words(nd_text(a),x,ND_WORD_LIMIT),m=nd_words(nd_text(b),y,ND_WORD_LIMIT);
    size_t j=0,l=0;
    while(j<n&&ND_IS(x[j].key,"a","an","the"))j++;
    while(l<m&&ND_IS(y[l].key,"a","an","the"))l++;
    return nd_words_equal(x+j,n-j,y+l,m-l);
}
static bool ndf_prior(const ReadIndex*idx,const char*body,NDPrior*p){
    memset(p,0,sizeof *p);
    if(!idx||!idx->recent_question||idx->limited||!idx->accepted.complete)return false;
    p->question=idx->recent_question;
    p->count=nd_words(nd_text(p->question),p->words,ND_WORD_LIMIT);
    if(p->count<3||!nd_wh(p->question)||nd_reference(p->question))return false;
    if(!ND_IS(p->words[0].key,"who","whom","what","which","where","when"))return false;
    if(ND_IS(p->words[1].key,"else","other","another","many","much")||
        chat_ascii_word_match(p->question,"only")||chat_ascii_word_match(p->question,"first")||
        chat_ascii_word_match(p->question,"last")||chat_ascii_word_match(p->question,"not"))return false;
    /* Do not treat an unaccepted answer, or an answer from a different
       source, as a discourse coordinate. */
    for(size_t j=0;j<idx->accepted.n;j++){
        const ResultItem*r=idx->accepted.items+j;
        if(r->kind!=RESULT_SOURCE_ANSWER||!r->supplied||!r->value||!*r->value||
           !r->subject||!chat_equal(r->subject,p->question)||!nd_proof_in(body,r->document))continue;
        if(p->value&&!ndf_same(p->value,r->value))return false;
        p->value=r->value;p->proof=r->document;
    }
    if(!p->value||!p->proof||
       (idx->recent_answer&&*idx->recent_answer&&!ndf_same(idx->recent_answer,p->value)))return false;
    return strlen(p->value)<240&&nd_text_contains(nd_text(p->proof),nd_text(p->value));
}
typedef enum {NDF_NONE,NDF_ELSE,NDF_CONFIRM,NDF_COMPLETE} NDFKind;
typedef struct {NDFKind kind;NDSpan value;} NDFRequest;
static NDFRequest ndf_request(const NDPrior*p,const char*q){
    NDFRequest r={0};NDSpan s=nd_question(nd_text(q));NDWord w[ND_WORD_LIMIT];
    size_t n=nd_words(s,w,ND_WORD_LIMIT),a=0;
    if(n<2)return r;
    if(ND_IS(w[0].key,"and","also"))a++;
    if(a>=n)return r;
    if(n-a==2&&ND_IS(w[a+1].key,"else","other")){
        if(!strcmp(w[a].key,p->words[0].key)){r.kind=NDF_ELSE;return r;}
    }
    /* A fully repeated question with an additional "else" marker preserves
       every coordinate. No partial matching of a changed proposition. */
    if(n-a==p->count+1&&!strcmp(w[a].key,p->words[0].key)&&!strcmp(w[a+1].key,"else")&&
       nd_words_equal(w+a+2,n-a-2,p->words+1,p->count-1)){r.kind=NDF_ELSE;return r;}
    /* Confirmation of the already grounded entity: "Was it X?".
       This supplies a previously established identity only when the exact
       answer belongs to a person/thing/location question, never an event
       or a yes/no proposition. */
    if(n-a>=3&&ND_IS(w[a].key,"was","is","were","are")&&ND_IS(w[a+1].key,"it","that","they","he","she")){
        const char*head=p->words[0].key;
        if(!ND_IS(head,"who","whom","which","what","where"))return r;
        /* The surface phrase must be exactly the previously accepted
           literal value; confirmation does not infer negative answers
           from absence or a differing spelling. */
        r.value=(NDSpan){w[a+2].s.a,w[n-1].s.z};r.kind=NDF_CONFIRM;return r;
    }
    /* Complete listing follow-ups without an explicit additional item
       requirement. Restrict to "anyone/anything/anywhere else", matching
       the antecedent question's WH role. */
    if(n-a==2&&!strcmp(w[a+1].key,"else")){
        if((!strcmp(w[a].key,"anyone")&&ND_IS(p->words[0].key,"who","whom"))||
           (!strcmp(w[a].key,"anything")&&ND_IS(p->words[0].key,"what","which"))||
           (!strcmp(w[a].key,"anywhere")&&!strcmp(p->words[0].key,"where")))
            r.kind=NDF_COMPLETE;
    }
    return r;
}
static bool ndf_entity(const char*s){
    if(!s||!*s||strlen(s)>240||strpbrk(s,"?!;\n\r"))return false;
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(nd_text(s),w,ND_WORD_LIMIT);
    if(!n||n>14)return false;
    if(nd_reference(s))return false;
    for(size_t j=0;j<n;j++)if(ND_IS(w[j].key,"and","or","nor","not","never","because","if","unless","maybe","unknown","yes","no"))return false;
    return true;
}
static bool ndf_sentence_risk(NDSpan s){
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(s,w,ND_WORD_LIMIT);
    if(!n||nd_suffix(s,"?"))return true;
    for(size_t j=0;j<n;j++){
        if(ND_IS(w[j].key,"if","unless","might","may","would","could","perhaps","possibly","probably","whether",
            "claim","claims","claimed","plan","plans","planned","hope","hopes","hoped","not","never","without")||
            strstr(w[j].key,"n't"))return true;
    }
    return false;
}

/* 対話履歴の再参照。質問の主体と回答の座標を区別し、採用回答の
 * 役割・出現順・原文を一緒に保存する。資料中の出現順に置換しない。 */
typedef enum {NDA_NONE,NDA_PERSON,NDA_THING,NDA_PLACE,NDA_TIME} NDAType;
typedef enum {NDA_FIRST,NDA_SECOND,NDA_THIRD,NDA_LAST,NDA_OTHER,NDA_UNIQUE} NDASelect;
typedef struct {NDAType type;NDASelect select;size_t a,z;bool valid;} NDARef;
typedef struct {const ResultItem *item;NDSpan value;} NDAItem;
static size_t ndfa_lead(const NDWord*w,size_t n){return n&&ND_IS(w[0].key,"and","also")?1:0;}
static NDAType ndfa_type(const char*s){
    if(ND_IS(s,"person","individual","man","woman","character","participant"))return NDA_PERSON;
    if(ND_IS(s,"item","object","thing","artifact"))return NDA_THING;
    if(ND_IS(s,"place","location","city"))return NDA_PLACE;
    if(ND_IS(s,"time","date","day"))return NDA_TIME;
    return NDA_NONE;
}
static bool ndfa_mention(const char*s){return ND_IS(s,"mentioned","discussed","identified","named","answered");}
static NDARef ndfa_reference(const NDWord*w,size_t n){
    NDARef out={0};
    if(!n||(!ec_wh(w[0].key)&&!ec_aux(w[0].key)))return out;
    for(size_t j=1;j+2<n;j++)if(!strcmp(w[j].key,"the")){
        size_t a=j+1;NDASelect select=NDA_UNIQUE;bool marker=false;
        if(ND_IS(w[a].key,"first","second","third","last","other","earlier","previous")){
            if(!strcmp(w[a].key,"first"))select=NDA_FIRST;
            else if(!strcmp(w[a].key,"second"))select=NDA_SECOND;
            else if(!strcmp(w[a].key,"third"))select=NDA_THIRD;
            else if(!strcmp(w[a].key,"last"))select=NDA_LAST;
            else if(!strcmp(w[a].key,"other"))select=NDA_OTHER;
            else select=NDA_UNIQUE;
            a++;
        }
        if(a+1<n&&ND_IS(w[a].key,"previously","earlier")&&ndfa_mention(w[a+1].key)){marker=true;a+=2;}
        if(a>=n)continue;
        NDAType type=ndfa_type(w[a].key);
        /* Generic 'first person' can mean source order rather than
           dialogue order. Require an explicit dialogue mention marker. */
        if(!type)continue;
        size_t z=a+1;
        if(z+1<n&&ND_IS(w[z].key,"you","we")&&ndfa_mention(w[z+1].key)){z+=2;marker=true;}
        else if(z+1<n&&ndfa_mention(w[z].key)&&ND_IS(w[z+1].key,"earlier","before","previously")){z+=2;marker=true;}
        if(!marker)continue;
        if(out.valid)return (NDARef){0};
        out=(NDARef){.type=type,.select=select,.a=j,.z=z,.valid=true};
        j=z-1;
    }
    return out;
}
static bool ndfa_value(const Knowledge*k,const char*b,const ResultItem*r,NDAType type,NDSpan*out){
    if(r->kind!=RESULT_SOURCE_ANSWER||!r->supplied||!r->subject||!r->value||!r->document||
       !*r->value||strlen(r->value)>240||strlen(r->document)>EC_PROOF_LIMIT||!nd_proof_in(b,r->document))return false;
    ECPrior p={.question=r->subject,.answer=r->value,.proof=r->document,.accepted=true};
    NDWord w[EC_LIMIT],answer[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(r->subject)),w,EC_LIMIT),a=ndfa_lead(w,n);
    if(a>=n)return false;
    NDSpan value=nd_question(nd_text(r->value));size_t m=nd_words(value,answer,EC_LIMIT);
    if(!m)return false;
    if(type==NDA_PLACE||type==NDA_TIME){
        if(strcmp(w[a].key,type==NDA_PLACE?"where":"when"))return false;
        /* The place/time may have an explicit preposition already; the
           receiving question owns that syntactic role. Keep its value. */
        if(m>1&&ec_prep(answer[0].key)){value.a=answer[1].s.a;answer[0]=answer[1];m=nd_words(value,answer,EC_LIMIT);}
        if(!m||(!ndf_entity(r->value)&&type!=NDA_TIME))return false;
    }else{
        if(type==NDA_PERSON&&!ND_IS(w[a].key,"who","whom"))return false;
        if(type==NDA_THING&&!ND_IS(w[a].key,"what","which"))return false;
        ECEntity e={0};
        if(!ec_accepted_entity(&p,k,b,&e))return false;
        if(type==NDA_THING&&(e.type==EC_HUMAN||e.type==EC_UNKNOWN))return false;
        if(type==NDA_PERSON&&e.type==EC_INANIMATE)return false;
        value=e.text;
    }
    if(!ec_literal(nd_text(r->document),value))return false;
    *out=value;return true;
}
static bool ndfa_same_span(NDSpan a,NDSpan b){return ec_exact(a,b);}
static bool ndfa_unique(const NDAItem*v,size_t n,NDSpan s){
    for(size_t j=0;j<n;j++)if(ndfa_same_span(v[j].value,s))return false;
    return true;
}
static bool ndfa_join_proofs(const NDAItem*v,size_t n,ChatBuf*proof){
    for(size_t j=0;j<n;j++){
        if(proof->s&&strstr(proof->s,v[j].item->document))continue;
        if(!ec_proof_append(proof,nd_text(v[j].item->document)))return false;
    }
    return true;
}
static bool ndf_archive_reference(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!i||!i->accepted.complete||i->hard_limited||!i->accepted.n||strlen(q)>1024)return true;
    NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT),a=ndfa_lead(w,n);
    if(a>=n)return true;
    NDARef r=ndfa_reference(w+a,n-a);if(!r.valid)return true;r.a+=a;r.z+=a;
    NDAItem items[RESULT_MAX]={0};size_t count=0;
    for(size_t j=0;j<i->accepted.n;j++){
        const ResultItem*x=i->accepted.items+j;NDSpan val={0};
        /* A missing source proof is an incomplete archive observation,
           never permission to make a later answer the first member. */
        if(x->kind==RESULT_SOURCE_ANSWER&&x->supplied&&(!x->document||!nd_proof_in(b,x->document)))return true;
        if(!ndfa_value(k,b,x,r.type,&val))continue;
        if(!ndfa_unique(items,count,val)){
            /* An indefinite object of the same description at another
               occurrence may be a distinct entity; do not collapse it. */
            if(r.type==NDA_THING)for(size_t l=0;l<count;l++){
                if(ndfa_same_span(items[l].value,val)&&!chat_equal(items[l].item->document,x->document))return true;
            }
            continue;
        }
        if(count==RESULT_MAX)return true;
        items[count++]=(NDAItem){x,val};
    }
    if(!count)return true;
    size_t selected=0;
    if(r.select==NDA_SECOND){if(count<2)return true;selected=1;}
    else if(r.select==NDA_THIRD){if(count<3)return true;selected=2;}
    else if(r.select==NDA_LAST||r.select==NDA_OTHER){
        /* Actual recent question must be the selected typed answer —
           archive insertion order does not encode the last repeat. */
        size_t recent=count;
        /* Read the matching latest accepted question even when the same
           entity was already mentioned through another earlier query. */
        for(size_t j=0;j<i->accepted.n;j++){
            const ResultItem*x=i->accepted.items+j;NDSpan value={0};
            if(!chat_equal(x->subject,i->recent_question)||!chat_equal(x->value,i->recent_answer)||
               !ndfa_value(k,b,x,r.type,&value))continue;
            for(size_t l=0;l<count;l++)if(ndfa_same_span(items[l].value,value))recent=l;
        }
        if(recent==count)return true;
        if(r.select==NDA_OTHER){if(count!=2)return true;selected=recent^1u;}else selected=recent;
    }else if(r.select==NDA_UNIQUE&&count!=1)return true;
    /* A qualifier naming a type must be established, not flattened into
       another class. 'City' and 'character' are narrower than place and
       person; only the general type names are accepted here. */
    for(size_t j=r.a;j<r.z;j++)if(ND_IS(w[j].key,"man","woman","city","character","artifact"))return true;
    ChatBuf expanded={0},proof={0};
    bool ok=ndfa_join_proofs(items,count,&proof);
    if(ok&&(proof.n>EC_PROOF_LIMIT||!nd_proof_in(b,proof.s))){free(proof.s);return true;}
    if(ok)ok=cb_addn(&expanded,w[a].s.a,(size_t)(w[r.a].s.a-w[a].s.a))&&
       ec_add_name(&expanded,items[selected].value)&&cb_add(&expanded,w[r.z-1].s.z);
    if(ok)ok=ec_take_read(k,b,expanded.s,nd_text(proof.s),out,p);
    free(expanded.s);free(proof.s);return ok;
}

/* A requested complement cardinality makes a set result, not a choice
 * among independently proved additional members. Only an explicit
 * finite count licenses more than the existing unique 'else' result. */
static size_t ndf_requested_count(const NDPrior*prior,const char*q){
    NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT),a=ndfa_lead(w,n);
    if(a+5!=n||!ND_IS(w[a+1].key,"are","were")||strcmp(w[a+2].key,"the")||strcmp(w[a+3].key,"other"))return 0;
    const char *head=prior->words[0].key;
    if(strcmp(w[a].key,head)&&!(ND_IS(head,"what","which")&&ND_IS(w[a].key,"what","which")))return 0;
    static const char*const numbers[]={"two","three","four","five","six","seven","eight"};
    if(strlen(w[a+4].key)==1&&w[a+4].key[0]>='2'&&w[a+4].key[0]<='8')return (size_t)(w[a+4].key[0]-'0');
    for(size_t j=0;j<sizeof numbers/sizeof *numbers;j++)if(!strcmp(w[a+4].key,numbers[j]))return j+2;
    return 0;
}
static bool ndf_complement(const Knowledge*k,const char*body,const NDPrior*prior,size_t expected,Evidence*out){
    const char*cur=body,*end=body+strlen(body);NDSpan s;
    char*values[8]={0};char*proofs[8]={0};size_t n=0,units=0;bool complete=true,ok=true;
    while(ok&&complete&&nd_next_sentence(&cur,end,&s)){
        if(++units>ND_UNIT_LIMIT){complete=false;break;}
        if((size_t)(s.z-s.a)>4096||ndf_sentence_risk(s))continue;
        char*line=nd_slice(s);if(!line){ok=false;break;}
        Evidence e={0};
        ok=reading_semantic_retrieval(k,line,prior->question,&e);
        if(ok&&e.n==1&&e.e[0].value&&ndf_entity(e.e[0].value)&&nd_proof_in(line,e.e[0].document)&&
           nd_text_contains(s,nd_text(e.e[0].value))&&!ndf_same(prior->value,e.e[0].value)){
            bool same=false;for(size_t j=0;j<n;j++)if(ndf_same(values[j],e.e[0].value))same=true;
            if(!same){
                if(n==expected||n==8)complete=false;
                else{values[n]=chat_dup(e.e[0].value);proofs[n]=chat_dup(e.e[0].document);ok=values[n]&&proofs[n];n++;}
            }else if(ND_IS(prior->words[0].key,"what","which")){
                /* Even if a renderer omitted the indefinite article,
                   separate descriptions need not identify one object. */
                for(size_t j=0;j<n;j++)if(ndf_same(values[j],e.e[0].value)&&
                    !chat_equal(proofs[j],e.e[0].document))complete=false;
            }
        }else if(ok&&e.n>1)complete=false;
        evidence_free(&e);free(line);
    }
    if(ok&&complete&&n==expected){
        ChatBuf answer={0},proof={0};ok=cb_add(&proof,prior->proof);
        for(size_t j=0;j<n&&ok;j++){
            if(j)ok=cb_add(&answer,j+1==n?" and ":", ");
            if(ok)ok=cb_add(&answer,values[j]);
            if(ok&&!strstr(proof.s,proofs[j]))ok=cb_add(&proof,"\n")&&cb_add(&proof,proofs[j]);
        }
        if(ok&&proof.n<=EC_PROOF_LIMIT&&nd_proof_in(body,proof.s))
            ok=evidence_add(out,answer.s,"採用値を除く明示個数の集合",proof.s,"reading-next-discourse-complement-v1");
        free(answer.s);free(proof.s);
    }
    for(size_t j=0;j<n;j++){free(values[j]);free(proofs[j]);}return ok;
}
bool reading_next_discourse_followup(const Knowledge*k,const char*body,const ReadIndex*idx,const char*q,Evidence*out,bool*polar){
    if(!k||!body||!q||!out||!polar||out->n)return true;
    *polar=false;
    if(!ndf_archive_reference(k,body,idx,q,out,polar))return false;
    if(out->n)return true;
    NDPrior prior;
    if(!ndf_prior(idx,body,&prior)||!ndf_entity(prior.value))return true;
    size_t requested=ndf_requested_count(&prior,q);
    if(requested)return ndf_complement(k,body,&prior,requested,out);
    NDFRequest r=ndf_request(&prior,q);
    if(r.kind==NDF_NONE)return true;
    if(r.kind==NDF_CONFIRM){
        char*name=nd_slice(r.value);if(!name)return false;
        bool match=ndf_same(name,prior.value);free(name);
        /* Tense of confirmation is not generally equivalent to the tense
           of the underlying action, so require a matching copular query. */
        if(!match)return true;
        if(prior.count<3||!ND_IS(prior.words[1].key,"was","were","is","are"))return true;
        NDWord w[ND_WORD_LIMIT];size_t n=nd_words(nd_text(q),w,ND_WORD_LIMIT),a=n&&ND_IS(w[0].key,"and","also")?1:0;
        if(a>=n||strcmp(w[a].key,prior.words[1].key))return true;
        *polar=true;
        return evidence_add(out,"一致","提示資料の先行採用回答との明示同一性",prior.proof,"reading-next-discourse-identification-v1");
    }
    if(strlen(body)>CHAT_DOCUMENT_MAX)return true;
    const char*p=body,*end=body+strlen(body);NDSpan s;
    char*value=NULL;char*proof=NULL;bool conflict=false,ok=true;
    size_t count=0;
    while(nd_next_sentence(&p,end,&s)){
        if(++count>ND_UNIT_LIMIT){conflict=true;break;}
        if((size_t)(s.z-s.a)>4096||ndf_sentence_risk(s))continue;
        char*line=nd_slice(s);if(!line){ok=false;break;}
        Evidence e={0};
        ok=reading_semantic_retrieval(k,line,prior.question,&e);
        if(ok&&e.n==1&&e.e[0].value&&ndf_entity(e.e[0].value)&&
           nd_proof_in(line,e.e[0].document)&&nd_text_contains(s,nd_text(e.e[0].value))&&
           !ndf_same(prior.value,e.e[0].value)){
            /* Do not silently select among multiple distinct alternatives.
               A non-exhaustive "else" answer is emitted only if all observed
               additional occurrences agree. */
            if(value&&!ndf_same(value,e.e[0].value))conflict=true;
            else if(!value){value=chat_dup(e.e[0].value);proof=chat_dup(e.e[0].document);ok=value&&proof;}
        }
        evidence_free(&e);free(line);
        if(!ok||conflict)break;
    }
    if(ok&&!conflict&&value){
        ChatBuf b={0};
        ok=cb_add(&b,prior.proof)&&cb_add(&b,"\n")&&cb_add(&b,proof);
        if(ok)ok=evidence_add(out,value,"提示資料の同一問いの追加・非重複座標",b.s,"reading-next-discourse-else-v1");
        free(b.s);
    }
    free(value);free(proof);return ok;
}
