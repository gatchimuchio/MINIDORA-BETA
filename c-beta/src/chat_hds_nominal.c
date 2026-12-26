/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_meaning.h"

/* ReadIndex and DocGraph describe the same local source. This adapter
 * adds typed owner/property/value coordinates, retaining literal proof,
 * temporal/polarity scope and the independently observed raw frames. */
static bool same(const char*a,const char*b){return a&&b?chat_equal(a,b):a==b;}
static bool begins(const char*s,const char*p){
    if(!s)return false;
    while(*p)if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;
    return true;
}
static const char*after(const char*s,const char*p){
    size_t n=strlen(p);
    if(!begins(s,p)||!isspace((unsigned char)s[n]))return NULL;
    s+=n;while(isspace((unsigned char)*s))s++;return *s?s:NULL;
}
static bool words(const char*s,const char*const*terms){
    if(!s)return false;
    for(size_t j=0;terms[j];j++)if(chat_ascii_word_match(s,terms[j]))return true;
    return false;
}
static bool definite(const char*s){return after(s,"the")!=NULL;}
static bool indefinite(const char*s){return after(s,"a")||after(s,"an");}
static bool simple_operand(const char*s){
    static const char*const bad[]={"or","and","nor","but","if","unless","whether","former","alleged","possibly","probably","maybe","other","another","either","neither","who","which","that","no","not","never",NULL};
    return s&&*s&&strlen(s)<=240&&!strpbrk(s,"\r\n,;:!?[]()\"")&&!words(s,bad);
}
static bool reference(const char*s){
    static const char*const refs[]={"he","she","it","they","him","her","them","we","us","me","you","i","this","that","these","those","somebody","someone","something","anyone","anything","everyone","everything",NULL};
    if(!simple_operand(s))return false;
    for(size_t j=0;refs[j];j++)if(chat_equal(s,refs[j]))return false;
    return !after(s,"his")&&!after(s,"her")&&!after(s,"its")&&!after(s,"their")&&!after(s,"our")&&!after(s,"my")&&!after(s,"your");
}
static bool source_scope(const char*s,bool japanese){
    static const char*const unsafe[]={"if","unless","whether","although","though","until","might","could","would","should","must","may","can","shall","will","possibly","probably","perhaps","reportedly","allegedly","said","says","told","claimed","claims",NULL};
    static const char*const ja_unsafe[]={"もし","なら","場合","かもしれ","だろう","と思","と言っ","と述べ","と報告","べき","予定",NULL};
    if(!s||!*s||strpbrk(s,"?\"")||strstr(s,"“")||strstr(s,"「")||strstr(s,"『"))return false;
    if(!japanese)return !words(s,unsafe);
    for(size_t j=0;ja_unsafe[j];j++)if(strstr(s,ja_unsafe[j]))return false;
    return !strstr(s,"？");
}
static HmTime ht(EvTense t){
    switch(t){
        case EV_NONPAST:return HM_PRESENT;case EV_PAST:return HM_PAST;
        case EV_FUTURE:return HM_FUTURE;default:return HM_TENSE_ANY;
    }
}
/* ReadIndex's earlier source_doc wraps a resolved antecedent in a metadata
 * label. Publish only the two original spans (ordered as they occurred),
 * never the label or a free-standing inferred sentence. */
static bool source_proof(const HmGraph*g,const char*raw,char**proof,bool*projected){
    *proof=NULL;*projected=false;
    if(!g||!g->body||!raw||!*raw)return true;
    const char*mark="\nAntecedent (same document): ";
    const char*split=strstr(raw,mark);
    if(!split&&strstr(g->body,raw)){*proof=chat_dup(raw);return *proof!=NULL;}
    if(!split||strstr(split+strlen(mark),mark))return true;
    char*current=chat_slice(raw,(size_t)(split-raw));
    if(!current)return false;
    const char*prior=split+strlen(mark);
    const char*a=strstr(g->body,prior),*b=strstr(g->body,current);
    if(!*current||!*prior||!a||!b||a>=b){free(current);return true;}
    ChatBuf buf={0};bool ok=cb_add(&buf,prior)&&cb_add(&buf,"\n")&&cb_add(&buf,current);
    free(current);
    if(ok){*proof=cb_take(&buf);ok=*proof!=NULL;}else free(buf.s);
    if(ok)*projected=true;
    return ok;
}
static bool literal(const char*proof,const char*value){
    return value&&*value&&strstr(proof,value)!=NULL;
}
static bool only_pair_time(const HmFrame*f){
    if(f->multiple_roles&~(1u<<HM_TIME))return false;
    for(size_t j=0;j<HM_ROLES;j++)if(j!=HM_SUBJECT&&j!=HM_OBJECT&&j!=HM_TIME&&f->role[j])return false;
    return true;
}
static bool same_proof(const char*a,const char*b){
    if(!a||!b)return false;
    if(same(a,b))return true;
    /* DocGraph and ReadIndex differ only in boundary punctuation/space. */
    while(isspace((unsigned char)*a))a++;
    while(isspace((unsigned char)*b))b++;
    size_t x=strlen(a),y=strlen(b);
    while(x&&(isspace((unsigned char)a[x-1])||a[x-1]=='.'||a[x-1]=='!'))x--;
    while(y&&(isspace((unsigned char)b[y-1])||b[y-1]=='.'||b[y-1]=='!'))y--;
    return x==y&&!memcmp(a,b,x);
}
static bool unqualified(const HmFrame*f){return f->scope==HM_ASSERT&&!f->speech&&!f->modal&&!f->qualifier&&!f->aspect&&!f->complement;}
static bool narrower_source(const HmGraph*g,const char*proof){
    for(size_t j=0;j<g->n;j++){
        const HmFrame*f=g->v+j;
        if(f->relation==HM_PREDICATE&&same_proof(f->source,proof)&&
           (f->scope!=HM_ASSERT||f->modal||f->qualifier||f->speech||(f->aspect&(HM_PROGRESS|HM_PERFECT))))return true;
    }
    return false;
}
static bool index_property_value(const char*s){
    static const char*const preps[]={"in","on","at","near","by","before","after","with","from","to","under","over","inside","outside","between",NULL};
    if(!s||!*s)return false;
    for(size_t j=0;preps[j];j++)if(after(s,preps[j]))return false;
    return true;
}
static bool nested_nominal(const char*s){
    char*a=NULL,*b=NULL;bool found=s&&hm_nominal_split(s,&a,&b);
    free(a);free(b);return found;
}
static bool property_value(const char*s){
    /* Preserve an explicit conjunction as the single observed value.
       An alternative, condition, or reported proposition remains
       outside this atomic property interpretation. */
    static const char*const unsafe[]={"or","nor","if","unless","whether","although","while","possibly","probably","perhaps","allegedly","reportedly","not","never",NULL};
    return index_property_value(s)&&strlen(s)<=240&&!strpbrk(s,"\r\n;:!?[]()\"")&&!words(s,unsafe)&&!nested_nominal(s);
}
/* A bare HAVE could be a perfect auxiliary. Prefer its independently
 * observed verbal coordinates. On a parser gap permit only an explicit
 * nominal object, never a participial complement or a modal source. */
static bool have_nominal(const Knowledge*k,const char*v){
    const char*p=v;
    if(!p||!*p)return false;
    if(indefinite(p)||definite(p)||isdigit((unsigned char)*p))return true;
    size_t n=0;while(p[n]&&!isspace((unsigned char)p[n]))n++;
    if(!n||n>70)return false;
    char w[72];for(size_t j=0;j<n;j++)w[j]=(char)tolower((unsigned char)p[j]);w[n]=0;
    static const char*const num[]={"one","two","three","four","five","six","seven","eight","nine","ten","many","several","some","his","her","their","my","your","our","its",NULL};
    for(size_t j=0;num[j];j++)if(chat_equal(w,num[j]))return true;
    LexSenses nouns={0};LexVerbs verbs={0};
    if(!lexicon_nominal_senses(k->lexicon,w,LEX_EN,&nouns)||!nouns.n||nouns.limited)return false;
    if(!lexical_verbs(k,w,&verbs)||verbs.limited)return false;
    if(n<strlen(p))for(size_t j=0;j<verbs.count;j++)if(verbs.candidates[j].forms&(LX_PART|LX_ING))return false;
    return true;
}
static bool own_word(const char*s){
    static const char*const v[]={"own","owns","owned",NULL};return words(s,v);
}
static bool have_word(const char*s){
    static const char*const v[]={"have","has","had",NULL};return words(s,v);
}
/* The index forgets which possessive verb was stated. Recover it from
 * the corresponding source proposition when possible. Do not collapse
 * HAVE and OWN in the reverse direction or erase explicit adjuncts. */
static const char*index_have(const Knowledge*k,const HmGraph*g,const ReadObservation*o,const char*proof,HmTime t){
    bool seen=false,other=false;const char*predicate=NULL;
    for(size_t j=0;j<g->n;j++){
        const HmFrame*f=g->v+j;
        if(f->relation!=HM_PREDICATE||!same_proof(f->source,proof))continue;
        seen=true;
        if(!unqualified(f)||!only_pair_time(f)||f->role[HM_TIME]||f->negative!=o->negative||f->tense!=t||
           !same(f->role[HM_SUBJECT],o->subject)||!same(f->role[HM_OBJECT],o->value))continue;
        if(!chat_equal(f->predicate,"have")&&!chat_equal(f->predicate,"own"))continue;
        if(predicate&&!same(predicate,f->predicate))other=true;
        predicate=f->predicate;
    }
    if(other)return NULL;
    if(predicate)return predicate;
    if(seen||!have_nominal(k,o->value))return NULL;
    bool own=own_word(proof),have=have_word(proof);
    return own&&!have?"own":have&&!own?"have":NULL;
}
bool hm_observe_index(const Knowledge*k,const ReadIndex*index,HmGraph*g){
    if(!k||!index||!g||!g->body)return false;
    g->limited|=index->hard_limited;
    size_t count=index->count;if(count>READ_OBSERVATIONS){g->limited=true;return true;}
    if(count&&!index->items)return false;
    for(size_t j=0;j<count;j++){
        const ReadObservation*o=index->items+j;
        if(o->kind!=RD_PROPERTY&&o->kind!=RD_HAVE&&o->kind!=RD_CLASS)continue;
        if(!o->source||!o->subject||!o->value||!reference(o->subject)||!*o->value)continue;
        char*proof=NULL;bool projected=false;
        if(!source_proof(g,o->source,&proof,&projected))return false;
        if(!proof)continue;
        bool ja=!chat_is_english(proof);
        if(!source_scope(proof,ja)||narrower_source(g,proof)||!literal(proof,o->subject)||!literal(proof,o->value)){free(proof);continue;}
        HmFrame f={0};f.tense=ht(o->tense);f.scope=HM_ASSERT;f.negative=o->negative;f.japanese=ja;
        f.source=proof;f.role[HM_SUBJECT]=o->subject;f.role[HM_OBJECT]=o->value;
        f.projection=projected;f.parent[0]=f.parent[1]=SIZE_MAX;
        bool eligible=true;
        if(o->kind==RD_CLASS){
            f.relation=HM_CLASS;f.predicate="be";
            eligible=!ja&&indefinite(o->value)&&simple_operand(o->value);
        }else if(o->kind==RD_HAVE){
            f.relation=HM_PREDICATE;
            f.predicate=!ja?(char*)index_have(k,g,o,proof,f.tense):NULL;
            eligible=f.predicate!=NULL;
        }else{
            f.relation=HM_PROPERTY;
            f.predicate=o->relation?(char*)kb_alias(k,"relation",o->relation):NULL;
            /* ReadIndex may have split a nested genitive at the wrong
               boundary. Leave such a source with its raw proposition. */
            eligible=f.predicate&&*f.predicate&&simple_operand(o->relation)&&
                !indefinite(o->subject)&&!nested_nominal(o->subject)&&property_value(o->value);
        }
        bool ok=!eligible||hm_graph_add(g,&f);free(proof);
        if(!ok)return false;
    }
    return true;
}

/* Whole property label is the existing vocabulary relation key, not a
 * guess from its final noun. All original scope coordinates survive. */
static bool nominal_atomic(const HmFrame*f){
    return f&&f->predicate&&!f->speech&&!f->japanese&&!f->aspect&&!f->complement&&only_pair_time(f);
}
static bool relation_owner(const char*s){return reference(s)&&!indefinite(s);}
static bool property_view(const Knowledge*k,const HmFrame*f,const char*desc,const char*value,HmFrame*out){
    *out=(HmFrame){0};
    char*owner=NULL,*property=NULL;
    if(!desc||!hm_nominal_split(desc,&owner,&property))return true;
    if(!relation_owner(owner)||!simple_operand(property)||(value&&!property_value(value))){
        free(owner);free(property);return true;
    }
    /* A second independently structured nominal operand must not be
       silently collapsed into an atomic property value. */
    HmFrame v=*f;
    v.predicate=(char*)kb_alias(k,"relation",property);v.relation=HM_PROPERTY;
    v.role[HM_SUBJECT]=owner;v.role[HM_OBJECT]=(char*)value;
    v.action=v.alias=v.relative_head=v.relative_full=NULL;
    v.dative=false;v.projection=true;
    bool ok=hm_frame_clone(out,&v);
    free(owner);free(property);return ok;
}
static bool ownership(const Knowledge*k,const HmFrame*f,HmFrame*out,bool to_property){
    *out=(HmFrame){0};
    if(!nominal_atomic(f))return true;
    const char*owner_key=kb_alias(k,"relation","owner");
    if(to_property){
        if(f->relation!=HM_PREDICATE||!chat_equal(f->predicate,"own"))return true;
    }else if(f->relation!=HM_PROPERTY||!chat_equal(f->predicate,owner_key))return true;
    if(f->negative)return true; /* not THE owner need not deny co-ownership */
    const char*a=f->role[HM_SUBJECT],*b=f->role[HM_OBJECT];
    if((a&&!relation_owner(a))||(b&&!relation_owner(b))||(!a&&!b))return true;
    HmFrame v=*f;
    v.predicate=(char*)(to_property?owner_key:"own");
    v.relation=to_property?HM_PROPERTY:HM_PREDICATE;
    v.role[HM_SUBJECT]=(char*)b;v.role[HM_OBJECT]=(char*)a;
    v.action=v.alias=v.relative_head=v.relative_full=NULL;
    v.projection=true;v.dative=false;
    return hm_frame_clone(out,&v);
}
bool hm_expand_nominals(const Knowledge*k,HmGraph*g){
    if(!k||!g||!g->body)return false;
    size_t n=g->n;
    for(size_t j=0;j<n;j++){
        /* hm_graph_derive can reallocate g->v. Keep no borrowed pointer
           across the insertion calls. */
        const HmFrame*f=&g->v[j];HmFrame normal={0};
        bool copula=nominal_atomic(f)&&f->relation==HM_PREDICATE&&chat_equal(f->predicate,"be")&&
            f->role[HM_SUBJECT]&&f->role[HM_OBJECT];
        if(copula){
            const char*a=f->role[HM_SUBJECT],*b=f->role[HM_OBJECT];
            if(!property_view(k,f,a,b,&normal))return false;
            if(!normal.predicate&&!property_view(k,f,b,a,&normal))return false;
            if(normal.predicate){
                if(!hm_graph_derive(g,&normal,j,SIZE_MAX)){hm_frame_free(&normal);return false;}
                hm_frame_free(&normal);
            }
        }
        f=g->v+j;
        if(f->relation==HM_PREDICATE&&unqualified(f)&&!f->negative&&!f->japanese&&f->alias&&
           f->role[HM_SUBJECT]&&f->tense!=HM_TENSE_ANY&&f->tense!=HM_FUTURE){
            /* Apposition is distinct from the matrix action. Hold only its
               name and description, not object/instrument/etc. roles. */
            HmFrame v=*f;for(size_t r=0;r<HM_ROLES;r++)v.role[r]=NULL;
            v.multiple_roles=0;v.complement=0;v.action=NULL;
            if(!property_view(k,&v,f->alias,f->role[HM_SUBJECT],&normal))return false;
            if(normal.predicate){
                if(!hm_graph_derive(g,&normal,j,SIZE_MAX)){hm_frame_free(&normal);return false;}
                hm_frame_free(&normal);
            }
        }
        f=g->v+j;
        if(!ownership(k,f,&normal,true))return false;
        if(normal.predicate){
            if(!hm_graph_derive(g,&normal,j,SIZE_MAX)){hm_frame_free(&normal);return false;}
            hm_frame_free(&normal);
        }
    }
    /* Newly observed property coordinates in turn license an explicit
       ownership verb; their source traces the original property. */
    n=g->n;
    for(size_t j=0;j<n;j++){
        HmFrame v={0};
        const HmFrame*f=g->v+j;
        if(f->derived&&f->parent[0]<j&&chat_equal(g->v[f->parent[0]].predicate,"own"))continue;
        if(!ownership(k,g->v+j,&v,false))return false;
        if(v.predicate){
            if(!hm_graph_derive(g,&v,j,SIZE_MAX)){hm_frame_free(&v);return false;}
            hm_frame_free(&v);
        }
    }
    return true;
}
bool hm_nominal_requests(const Knowledge*k,HmRequests*r){
    if(!k||!r)return false;
    size_t n=r->n;
    for(size_t j=0;j<n&&!r->limited;j++){
        const HmRequest*q=r->v+j;const HmFrame*f=&q->frame;HmFrame v={0};
        if(q->edge_query||q->open||q->count||q->measure||q->containment||!nominal_atomic(f))continue;
        if(f->relation==HM_PREDICATE&&chat_equal(f->predicate,"be")){
            const char*a=f->role[HM_SUBJECT],*b=f->role[HM_OBJECT];
            if(q->polar?(!a||!b):(q->ask!=HM_SUBJECT&&q->ask!=HM_OBJECT))continue;
            /* Preserve a real wh gap; do not turn a constrained role into
               a new variable. Only the known description is decomposed. */
            if(!q->polar&&((q->ask==HM_SUBJECT&&a)||(q->ask==HM_OBJECT&&b)))continue;
            if(a&&!property_view(k,f,a,b,&v))return false;
            if(!v.predicate&&b&&!property_view(k,f,b,a,&v))return false;
            if(v.predicate){
                HmRequest copy=*q;copy.frame=v;
                copy.ask=q->polar?-1:HM_OBJECT;
                bool ok=hm_request_add(r,&copy);hm_frame_free(&v);if(!ok)return false;
            }
        }else if((q->polar||q->ask==HM_SUBJECT||q->ask==HM_OBJECT)&&
                 f->relation==HM_PREDICATE&&chat_equal(f->predicate,"own")){
            if(!ownership(k,f,&v,true))return false;
            if(v.predicate){
                HmRequest copy=*q;copy.frame=v;
                copy.ask=q->polar?-1:(q->ask==HM_SUBJECT?HM_OBJECT:HM_SUBJECT);
                bool ok=hm_request_add(r,&copy);hm_frame_free(&v);if(!ok)return false;
            }
        }else if((q->polar||q->ask==HM_SUBJECT||q->ask==HM_OBJECT)&&f->relation==HM_PROPERTY){
            if(!ownership(k,f,&v,false))return false;
            if(v.predicate){
                HmRequest copy=*q;copy.frame=v;
                copy.ask=q->polar?-1:(q->ask==HM_SUBJECT?HM_OBJECT:HM_SUBJECT);
                bool ok=hm_request_add(r,&copy);hm_frame_free(&v);if(!ok)return false;
            }
        }
    }
    return true;
}
