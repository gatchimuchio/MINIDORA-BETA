/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_next_discourse.h"

/* 文節の省略補完。接続境界、主語、時制、有限述語、原文座標を
 * 保持し、明示されている並列関係に限って局所的な文の候補を作る。
 * 生成した文は検索キーであり、原資料から独立した新事実ではない。 */
typedef struct {
    NDSpan actor,verb,predicate,object,proof,source;
    unsigned form;
    bool cop,valid;
    char lemma[80];
} NDCLFrame;
typedef struct {
    NDSpan actor,predicate,proof;
    bool inferred,next,gap;
    const char*ref;
} NDCLView;
typedef struct {
    Evidence evidence;
    bool polar,conflict,gap;
} NDCLResult;
typedef struct {
    NDSpan part;
    bool linked,ordered,ellipsis;
} NDCLSegment;
static bool ndcl_det(const char*s){return ND_IS(s,"a","an","the");}
static bool ndcl_aux(const char*s){return ND_IS(s,"is","are","was","were","am","be","been","being","do","does","did","have","has","had","can","will","could","would","must","may","might","should");}
static bool ndcl_be(const char*s){return ND_IS(s,"is","are","was","were","am");}
static bool ndcl_prep(const char*s){return ND_IS(s,"in","on","at","from","to","for","by","with","about","of","inside","outside","into","onto","under","over","near","after","before","during","through","without","around","since","until");}
static bool ndcl_ref(const char*s){return ND_IS(s,"he","she","it","they");}
static bool ndcl_order(const char*s){return ND_IS(s,"then","next","later","afterward","afterwards","subsequently","finally","thereafter");}
static bool ndcl_adverb(const char*s){return ndcl_order(s)||ND_IS(s,"also","too","still","again","quickly","slowly","immediately","suddenly","carefully","quietly","loudly");}
static bool ndcl_risk(const char*s){
    return ND_IS(s,"if","unless","although","whether","might","may","would","could","should","will","can","must","perhaps","possibly","probably","seem","seems","seemed","allegedly","reportedly","claim","claims","claimed","say","says","said","tell","told","think","thought","believe","believed","hope","hoped","plan","planned","want","wanted","not","never","no","neither","nor","or","but","because","while","when","whereas","that")||strstr(s,"n't")!=NULL;
}
static NDSpan ndcl_part(const NDWord*w,size_t a,size_t z){return a<z?(NDSpan){w[a].s.a,w[z-1].s.z}:(NDSpan){0};}
static bool ndcl_equal(NDSpan a,NDSpan b){
    if(!a.a||!b.a)return !a.a&&!b.a;
    NDWord x[ND_WORD_LIMIT],y[ND_WORD_LIMIT];size_t n=nd_words(a,x,ND_WORD_LIMIT),m=nd_words(b,y,ND_WORD_LIMIT),i=0,j=0;
    while(i<n&&ndcl_det(x[i].key))i++;
    while(j<m&&ndcl_det(y[j].key))j++;
    return nd_words_equal(x+i,n-i,y+j,m-j);
}
static bool ndcl_nominal(const Knowledge*k,const NDWord*w,size_t a,size_t z){
    if(a>=z||z-a>10||ndcl_det(w[z-1].key))return false;
    for(size_t i=a;i<z;i++){
        const char*s=w[i].key;
        if(ndcl_aux(s)||ndcl_risk(s)||ndcl_adverb(s)||ndcl_ref(s)||ND_IS(s,"and","who","whom","which","what","why","how","him","her","his","hers","them","their","its","this","these","those","here","there")||(ndcl_prep(s)&&strcmp(s,"of")))return false;
        if(i>a&&ndcl_det(s))return false;
        if(i>a&&!isupper((unsigned char)*w[i].s.a)&&(lexical_verb_known(k,s,LX_THIRD)||lexical_verb_known(k,s,LX_PAST))){
            LexSenses senses={0};if(!k->lexicon||!lexicon_nominal_senses(k->lexicon,s,LEX_EN,&senses)||!senses.n||senses.limited)return false;
        }
    }
    return true;
}
static bool ndcl_finite(const Knowledge*k,const NDWord*w,unsigned*forms,char lemma[80]){
    if(ndcl_be(w->key)){
        *forms=ND_IS(w->key,"was","were")?LX_PAST:LX_THIRD;snprintf(lemma,80,"%s","be");return true;
    }
    if(ndcl_ref(w->key)||ndcl_aux(w->key)||ndcl_det(w->key)||ndcl_prep(w->key)||ndcl_adverb(w->key)||ndcl_risk(w->key))return false;
    if(isupper((unsigned char)*w->s.a))return false;
    LexVerbs v={0};LexVerb x={0};
    if(!lexical_verbs(k,w->key,&v)||v.limited||!lexical_select(&v,LX_PAST|LX_THIRD,NULL,&x)||!x.known)return false;
    *forms=x.forms&(LX_PAST|LX_THIRD);snprintf(lemma,80,"%s",x.lemma);return *forms!=0;
}
static bool ndcl_safe(NDSpan s){
    if(nd_suffix(s,"?"))return false;
    for(const char*p=s.a;p<s.z;p++)if(*p=='"'||*p=='?'||*p==':'||*p=='('||*p==')')return false;
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(s,w,ND_WORD_LIMIT);
    if(!n||n>70)return false;
    for(size_t j=0;j<n;j++)if(ndcl_risk(w[j].key))return false;
    return true;
}
static bool ndcl_frame(const Knowledge*k,NDSpan s,NDCLFrame*out){
    memset(out,0,sizeof*out);
    if(!ndcl_safe(s))return false;
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(s,w,ND_WORD_LIMIT);
    size_t a=0;while(a<n&&ndcl_adverb(w[a].key))a++;
    size_t v=n,ae=0;unsigned form=0;char lemma[80]={0};
    for(size_t j=a+1;j<n;j++){
        unsigned f=0;char l[80];if(!ndcl_finite(k,w+j,&f,l))continue;
        size_t z=j;while(z>a&&ndcl_adverb(w[z-1].key))z--;
        if(!ndcl_nominal(k,w,a,z))continue;
        v=j;ae=z;form=f;snprintf(lemma,sizeof lemma,"%s",l);break;
    }
    if(v==n)return false;
    out->actor=ndcl_part(w,a,ae);out->verb=w[v].s;out->predicate=ndcl_part(w,ae,n);
    out->cop=ndcl_be(w[v].key);out->form=form;snprintf(out->lemma,sizeof out->lemma,"%s",lemma);
    size_t b=v+1;while(b<n&&ndcl_adverb(w[b].key))b++;
    if(b<n){
        size_t z=b;while(z<n&&!ndcl_prep(w[z].key)&&!ndcl_adverb(w[z].key)&&strcmp(w[z].key,"and"))z++;
        if(ndcl_nominal(k,w,b,z))out->object=ndcl_part(w,b,z);
    }
    out->proof=out->source=s;out->valid=true;return true;
}
static bool ndcl_class(const Knowledge*k,NDSpan s,const char*klass){
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(s,w,ND_WORD_LIMIT);
    if(!n||!k->lexicon)return false;
    LexClassResult result=LEX_UNOBSERVED;
    return lexicon_classify(k->lexicon,w[n-1].key,klass,&result,NULL)&&result==LEX_CONFIRMED;
}
static bool ndcl_person(const Knowledge*k,NDSpan s){
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(s,w,ND_WORD_LIMIT);
    if(!n)return false;
    if(ND_IS(w[n-1].key,"man","woman","boy","girl","mother","father","sister","brother","doctor","nurse","student","teacher","mechanic","worker","driver","person","child"))return true;
    if(ndcl_class(k,s,"person"))return true;
    /* A capitalized name is possible person, not a proof of sex. */
    return isupper((unsigned char)*w[0].s.a)&&!ndcl_det(w[0].key);
}
static bool ndcl_inanimate(const Knowledge*k,NDSpan s){
    if(!s.a||ndcl_person(k,s)||ndcl_class(k,s,"animal")||!k->lexicon)return false;
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(s,w,ND_WORD_LIMIT);
    if(!n)return false;
    const char*head=w[n-1].key;
    LexSenses human={0},animal={0};
    if(!lexicon_narrow(k->lexicon,head,"person",&human)||human.n||human.limited||
       !lexicon_narrow(k->lexicon,head,"animal",&animal)||animal.n||animal.limited)return false;
    const char*const types[]={"artifact","object","substance","plant",NULL};
    for(size_t j=0;types[j];j++){LexSenses x={0};if(lexicon_narrow(k->lexicon,head,types[j],&x)&&x.n&&!x.limited)return true;}
    return false;
}
static bool ndcl_plural(NDSpan s){
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(s,w,ND_WORD_LIMIT);
    if(!n)return false;
    return !isupper((unsigned char)*w[n-1].s.a)&&lexical_nominal_plural(w[n-1].key);
}
static NDSpan ndcl_antecedent(const Knowledge*k,const NDCLFrame*prev,const char*ref){
    NDSpan result={0};if(!prev->valid)return result;
    /* An unparsed oblique participant can compete with direct roles. */
    NDWord tail[ND_WORD_LIMIT];size_t tn=nd_words(prev->predicate,tail,ND_WORD_LIMIT);
    for(size_t j=0;j<tn;j++)if(ndcl_prep(tail[j].key)&&strcmp(tail[j].key,"of"))return result;
    /* Only grammatical participants in the prior clause. Existence of
       another plausible human/thing blocks assignment, even if its later
       answer would be unknown. */
    if(ND_IS(ref,"he","she")){
        if(ndcl_person(k,prev->actor)&&!ndcl_plural(prev->actor)){
            NDWord w[ND_WORD_LIMIT];size_t n=nd_words(prev->actor,w,ND_WORD_LIMIT);
            if(n&&((!strcmp(ref,"he")&&ND_IS(w[n-1].key,"woman","girl","mother","sister","wife","daughter"))||
              (!strcmp(ref,"she")&&ND_IS(w[n-1].key,"man","boy","father","brother","husband","son"))))return result;
            if(prev->object.a&&!ndcl_inanimate(k,prev->object))return result;
            result=prev->actor;
        }
    }else if(!strcmp(ref,"it")){
        if(ndcl_inanimate(k,prev->actor)&&!ndcl_plural(prev->actor)&&(!prev->object.a||ndcl_person(k,prev->object)))result=prev->actor;
        if(prev->object.a&&ndcl_inanimate(k,prev->object)&&!ndcl_plural(prev->object)&&ndcl_person(k,prev->actor)){
            if(result.a&&!ndcl_equal(result,prev->object))return(NDSpan){0};
            result=prev->object;
        }
    }else if(!strcmp(ref,"they")){
        if(ndcl_plural(prev->actor)&&(!prev->object.a||!ndcl_plural(prev->object)))result=prev->actor;
        else if(prev->object.a&&ndcl_plural(prev->object)&&!ndcl_plural(prev->actor))result=prev->object;
    }
    return result;
}
static bool ndcl_plural_agree(const NDCLFrame*prev,NDSpan actor){
    return prev->form==LX_PAST&&!prev->cop?true:ndcl_plural(prev->actor)==ndcl_plural(actor);
}
static bool ndcl_proof_accepted(const ReadIndex*i,const char*body,NDSpan previous){
    if(!i||!i->accepted.complete||!i->recent_question||i->hard_limited)return false;
    char*loc=nd_slice(previous);if(!loc)return false;
    bool found=false;
    for(size_t j=0;j<i->accepted.n;j++){
        const ResultItem*r=i->accepted.items+j;
        if(r->kind!=RESULT_SOURCE_ANSWER||!r->supplied||!r->subject||!r->value||!r->document||
           !chat_equal(i->recent_question,r->subject)||!nd_proof_in(body,r->document))continue;
        if(strstr(r->document,loc)||(strstr(loc,r->document)&&nd_text_contains(previous,nd_text(r->value))))found=true;
    }
    free(loc);return found;
}
static bool ndcl_fragment(const char*q){
    NDSpan s=nd_question(nd_text(q));
    return nd_eq(s,"then what")||nd_eq(s,"and then")||nd_eq(s,"what next")||nd_eq(s,"what happened next");
}
static char*ndcl_q(const char*q,const NDCLView*v,const ReadIndex*i,const char*body,NDSpan previous){
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,ND_WORD_LIMIT),a=0;
    if(n<2)return NULL;
    if(ND_IS(w[0].key,"and","then","so"))a++;
    if(a>=n)return NULL;
    size_t ref=SIZE_MAX;
    for(size_t j=a;j<n;j++)if(ndcl_ref(w[j].key)){
        if(ref!=SIZE_MAX)return NULL;
        ref=j;
    }
    if(ref!=SIZE_MAX){
        if(ref==a||!ndcl_aux(w[ref-1].key))return NULL; /* reference must occupy exactly the subject slot */
        bool explicit_ref=v->ref&&!strcmp(v->ref,w[ref].key);
        if(!explicit_ref&&!ndcl_proof_accepted(i,body,previous))return NULL;
        if(!explicit_ref)return NULL; /* prior answer alone does not choose arbitrary actor */
    }
    ChatBuf b={0};const char*start=w[a].s.a;
    if(ref!=SIZE_MAX){
        if(!cb_addn(&b,start,(size_t)(w[ref].s.a-start))||
           !cb_addn(&b,v->actor.a,(size_t)(v->actor.z-v->actor.a))||!cb_add(&b,w[ref].s.z)){free(b.s);return NULL;}
    }else if(!cb_add(&b,start)){free(b.s);return NULL;}
    return cb_take(&b);
}
bool reading_broad_extract(const Knowledge*,const char*,const char*,Evidence*);
static bool ndcl_merge(NDCLResult*out,const Evidence*e,bool polar,NDSpan proof,bool gap){
    if(!e->n)return true;
    for(size_t j=0;j<e->n;j++)if(!chat_equal(e->e[0].value,e->e[j].value))return true;
    char*source=nd_slice(proof);if(!source)return false;
    if(!polar&&!nd_text_contains(proof,nd_text(e->e[0].value))){free(source);return true;}
    bool ok=true;
    if(out->evidence.n){
        if(out->polar!=polar||!ndcl_equal(nd_text(out->evidence.e[0].value),nd_text(e->e[0].value)))out->conflict=true;
    }else{
        const char*value=e->e[0].value;
        if(!polar){
            if(nd_prefix(nd_text(value),"the "))value+=4;
            else if(nd_prefix(nd_text(value),"a "))value+=2;
            else if(nd_prefix(nd_text(value),"an "))value+=3;
        }
        ok=evidence_add(&out->evidence,value,"提示資料の並列・述語共有・先行節照合",source,"reading-next-discourse-clause-v1");
        if(ok){out->polar=polar;out->gap=gap;}
    }
    free(source);return ok;
}
static bool ndcl_query(const Knowledge*k,const char*body,const char*q,const ReadIndex*i,const NDCLFrame*old,const NDCLView*v,NDCLResult*out){
    if(!v->inferred||out->conflict)return true;
    if(ndcl_fragment(q)){
        if(!v->next||!ndcl_proof_accepted(i,body,old->proof)||!ndcl_equal(v->actor,old->actor))return true;
        /* Fragment requests explicitly defer to the immediately following
           linked predicate; no arbitrary later sentence is selected. */
        char*value=nd_slice(v->predicate),*proof=nd_slice(v->proof);
        bool ok=value&&proof;
        if(ok){
            if(out->evidence.n&&!chat_equal(out->evidence.e[0].value,value))out->conflict=true;
            else if(!out->evidence.n)ok=evidence_add(&out->evidence,value,"提示資料の先行採用事象に続く明示接続",proof,"reading-next-discourse-clause-next-v1");
        }
        free(value);free(proof);return ok;
    }
    char*query=ndcl_q(q,v,i,body,old->proof);if(!query)return true;
    if(!nd_wh(query)&&!nd_polar(query)){free(query);return true;}
    ChatBuf b={0};
    bool ok=cb_addn(&b,v->actor.a,(size_t)(v->actor.z-v->actor.a))&&cb_add(&b," ")&&cb_addn(&b,v->predicate.a,(size_t)(v->predicate.z-v->predicate.a))&&cb_add(&b,".");
    Evidence e={0};bool p=false;
    if(ok){
        if(nd_polar(query))ok=reading_broad_polar(k,b.s,query,&e,&p);
        else{ok=reading_semantic_retrieval(k,b.s,query,&e);if(ok&&!e.n)ok=reading_broad_extract(k,b.s,query,&e);}
    }
    if(ok&&e.n)ok=ndcl_merge(out,&e,p,v->proof,v->gap);
    evidence_free(&e);free(b.s);free(query);return ok;
}
static bool ndcl_source(const Knowledge*k,NDCLSegment seg,const NDCLFrame*old,NDCLFrame*current,NDCLView*view,ChatBuf*scratch){
    memset(current,0,sizeof*current);memset(view,0,sizeof*view);
    if(!ndcl_safe(seg.part))return true;
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(seg.part,w,ND_WORD_LIMIT),a=0;
    if(!n)return true;
    while(a<n&&(ndcl_order(w[a].key)||!strcmp(w[a].key,"and")))a++;
    if(a>=n)return true;
    bool ordered=seg.ordered||(a>0&&ndcl_order(w[a-1].key));
    NDSpan s=ndcl_part(w,a,n);
    if(ndcl_frame(k,s,current)){
        if(old->valid&&ordered) {
            view->actor=current->actor;view->predicate=current->predicate;
            view->proof=(NDSpan){old->proof.a,seg.part.z};view->inferred=true;view->next=true;
            /* Only enable the direct explicit subsequent action for a
               fragment; explicit queries have their existing direct path. */
        }
        return true;
    }
    if(!old->valid)return true;
    NDSpan actor={0},pred={0};const char*ref=NULL;unsigned form=0;char lemma[80]={0};
    if(ndcl_ref(w[a].key)&&a+1<n){
        actor=ndcl_antecedent(k,old,w[a].key);
        if(!actor.a)return true;
        ref=ND_IS(w[a].key,"he")?"he":ND_IS(w[a].key,"she")?"she":ND_IS(w[a].key,"they")?"they":"it";
        if(!ndcl_finite(k,w+a+1,&form,lemma))return true;
        if(ndcl_be(w[a+1].key)&&a+2>=n)return true;
        pred=ndcl_part(w,a+1,n);
    }else if((seg.linked||ordered)&&ndcl_finite(k,w+a,&form,lemma)){
        /* Explicit coordination licenses the omitted subject. Tense
           must agree, and bare fragment without connector does not. */
        if(form!=old->form)return true;
        actor=old->actor;pred=ndcl_part(w,a,n);
    }else if(seg.linked||ordered||seg.ellipsis){
        /* VP ellipsis "Neri did too" reuses the entire preceding VP.
           Gapping "Neri the door" instead reuses only the finite verb.
           Exactly one nominal split must exist. */
        size_t cut=SIZE_MAX;
        for(size_t j=a+1;j<n;j++){
            if(!ndcl_nominal(k,w,a,j))continue;
            if(ND_IS(w[j].key,"did","does","do")&&j+2==n&&ND_IS(w[j+1].key,"too","also")){
                unsigned t=!strcmp(w[j].key,"did")?LX_PAST:LX_THIRD;
                if(t!=old->form||old->cop||!ndcl_plural_agree(old,ndcl_part(w,a,j)))return true;
                actor=ndcl_part(w,a,j);pred=old->predicate;form=old->form;snprintf(lemma,sizeof lemma,"%s",old->lemma);break;
            }
            if(!old->object.a||!ndcl_nominal(k,w,j,n)||!ndcl_plural_agree(old,ndcl_part(w,a,j)))continue;
            /* Require an explicit conjunction/semicolon and clear NP
               boundary, such as a proper name followed by a determiner. */
            if(!seg.linked||(!ndcl_det(w[j].key)&&!(isupper((unsigned char)*w[j].s.a)&&j==a+1)))continue;
            if(cut!=SIZE_MAX)return true;
            cut=j;
        }
        if(!actor.a&&cut!=SIZE_MAX){
            actor=ndcl_part(w,a,cut);
            NDSpan object=ndcl_part(w,cut,n);
            if(!cb_addn(scratch,old->verb.a,(size_t)(old->verb.z-old->verb.a))||!cb_add(scratch," ")||!cb_addn(scratch,object.a,(size_t)(object.z-object.a)))return false;
            pred=nd_text(scratch->s);view->gap=true;form=old->form;snprintf(lemma,sizeof lemma,"%s",old->lemma);
        }
    }
    if(!actor.a||!pred.a)return true;
    view->actor=actor;view->predicate=pred;view->proof=(NDSpan){old->proof.a,seg.part.z};view->ref=ref;view->inferred=true;view->next=ordered;
    /* Only original finite clauses carry into a second independent
       transformation. An inferred/rewritten clause does not become a new
       source observation or secondary antecedent. */
    return true;
}
static size_t ndcl_split(NDSpan s,NDCLSegment*out,size_t cap){
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(s,w,ND_WORD_LIMIT);
    if(!n||!ndcl_safe(s))return 0;
    size_t start=0,count=0;bool link=false,ordered=false;
    if(ndcl_order(w[0].key)){ordered=true;start=1;}
    else if(!strcmp(w[0].key,"and")){link=true;start=1;}
    if(start>=n)return 0;
    for(size_t j=start+1;j<n;j++){
        bool sep=false,temporal=false;
        if(!strcmp(w[j].key,"and"))sep=true;
        else if(ndcl_order(w[j].key)){
            for(const char*p=w[j-1].s.z;p<w[j].s.a;p++)if(*p==','||*p==';')sep=true;
            temporal=sep;
        }
        bool semi=false;for(const char*p=w[j-1].s.z;p<w[j].s.a;p++)if(*p==';')semi=true;
        if(semi&&!sep){sep=true;temporal=false;}
        if(!sep)continue;
        if(j==start||count==cap)return 0;
        out[count++]=(NDCLSegment){ndcl_part(w,start,j),link,ordered,true};
        start=semi&&!ND_IS(w[j].key,"and")&&!ndcl_order(w[j].key)?j:j+1;
        link=true;ordered=temporal;
        if(start<n&&ndcl_order(w[start].key)){ordered=true;start++;}
        if(start>=n)return 0;
        j=start;
    }
    if(count==cap)return 0;
    out[count++]=(NDCLSegment){ndcl_part(w,start,n),link,ordered,true};return count;
}
bool reading_next_discourse_clause(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    if(!k||!body||!q||!out||!polar||out->n)return true;
    *polar=false;
    if(strlen(body)>CHAT_DOCUMENT_MAX||strlen(q)>CHAT_QUERY_MAX)return true;
    NDCLResult r={0};NDCLFrame prev={0};const char*p=body,*end=body+strlen(body),*last=NULL;NDSpan s;
    bool ok=true;size_t units=0;
    while(nd_next_sentence(&p,end,&s)&&!r.conflict){
        if(++units>ND_UNIT_LIMIT){r.conflict=true;break;}
        bool boundary=false;
        if(last){const char*t=last;while(t<s.a){if(*t=='\n'){t++;while(t<s.a&&(*t==' '||*t=='\t'||*t=='\r'))t++;if(t<s.a&&*t=='\n'){boundary=true;break;}}else t++;}}
        if(boundary)prev=(NDCLFrame){0};
        last=s.z;
        NDCLSegment parts[12]={0};size_t n=ndcl_split(s,parts,12);
        if(!n){prev=(NDCLFrame){0};continue;}
        /* If a conjunction only joins noun objects, no finite clause
           was supplied by that split; retain the original sentence as
           the candidate antecedent rather than manufacturing a gapping. */
        for(size_t j=0;j<n&&ok&&!r.conflict;j++){
            NDCLFrame current={0};NDCLView view={0};ChatBuf scratch={0};
            ok=ndcl_source(k,parts[j],&prev,&current,&view,&scratch);
            if(ok&&view.inferred&&(ndcl_fragment(q)||!current.valid))ok=ndcl_query(k,body,q,i,&prev,&view,&r);
            free(scratch.s);
            if(current.valid){
                prev=current;
            }else{
                /* Do not recursively propagate inferred facts, or use a
                   previously unrelated subject across an unresolved unit. */
                prev=(NDCLFrame){0};
            }
        }
        if(!ok)break;
    }
    if(ok&&r.evidence.n&&!r.conflict&&!ndcl_fragment(q)&&!nd_reference(q)){
        Evidence direct={0};bool p2=false;
        if(nd_polar(q))ok=reading_broad_polar(k,body,q,&direct,&p2);
        else ok=reading_semantic_retrieval(k,body,q,&direct);
        if(ok&&direct.n)for(size_t j=0;j<direct.n;j++){
            if(p2==r.polar&&ndcl_equal(nd_text(direct.e[j].value),nd_text(r.evidence.e[0].value)))continue;
            /* Gapping explicitly moves the repeated verb onto a new
               actor. A token-window candidate attributing that same
               coordinated original span to the old actor is not an
               independent source proposition. Separate proofs still
               conflict normally. */
            if(r.gap&&direct.e[j].document&&strstr(r.evidence.e[0].document,direct.e[j].document))continue;
            r.conflict=true;
        }
        evidence_free(&direct);
    }
    if(ok&&!r.conflict&&r.evidence.n){*out=r.evidence;*polar=r.polar;return true;}
    evidence_free(&r.evidence);return ok;
}
