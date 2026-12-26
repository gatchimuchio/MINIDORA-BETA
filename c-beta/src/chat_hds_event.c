/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_meaning.h"
#include "chat_next_discourse.h"

/* EventFrame holds canonical vocabulary identities, not necessarily the
 * source-language's literal noun or predicate. The common graph keeps
 * source role coordinates while avoiding unlicensed cross-language facts. */
static const HmRole he_roles[EV_ROLES]={
    HM_SUBJECT,HM_OBJECT,HM_DESTINATION,HM_ORIGIN,HM_PLACE,HM_TIME,HM_INSTRUMENT,HM_CAUSE
};
_Static_assert(sizeof he_roles/sizeof *he_roles==EV_ROLES,"complete EventFrame role map");

static HmTime he_tense(EvTense t){
    switch(t){
        case EV_NONPAST:return HM_PRESENT;
        case EV_PAST:return HM_PAST;
        case EV_FUTURE:return HM_FUTURE;
        default:return HM_TENSE_ANY;
    }
}
static bool same_event(const EventFrame *a,const EventFrame *b){
    if(a->ask!=b->ask||a->tense!=b->tense||a->negative!=b->negative||
       a->english!=b->english||a->modal!=b->modal||a->inverse!=b->inverse||
       !openverb_identity(a->predicate,b->predicate))return false;
    for(size_t r=0;r<EV_ROLES;r++)if(!hm_same(a->role[r],b->role[r]))return false;
    return true;
}
static bool he_plain(const EventFrame *f){
    return f&&f->ask==-2&&f->predicate&&*f->predicate&&f->role[EV_AGENT]&&
           *f->role[EV_AGENT]&&!f->modal;
}
static HmFrame he_view(const EventFrame *f,const char *source){
    HmFrame h={0};h.predicate=f->predicate;h.source=(char*)source;
    h.tense=he_tense(f->tense);h.negative=f->negative;h.japanese=!f->english;
    h.relation=HM_PREDICATE;h.scope=HM_ASSERT;h.parent[0]=h.parent[1]=SIZE_MAX;
    for(size_t r=0;r<EV_ROLES;r++)h.role[he_roles[r]]=f->role[r];
    return h;
}
/* Source proof difference caused by sentence punctuation or whitespace is
 * not independent evidence. A weaker index must never replace the full
 * clause grammar's competing interpretation of the same source bytes. */
static bool same_source(const char *a,const char *b){
    if(!a||!b)return false;
    NDSpan x=nd_question(nd_text(a)),y=nd_question(nd_text(b));
    /* nd_question trims English sentence punctuation; Japanese evidence
       may additionally retain its final full stop. */
    if(nd_suffix(x,"。"))x.z-=strlen("。");
    if(nd_suffix(y,"。"))y.z-=strlen("。");
    x=nd_trim(x);y=nd_trim(y);
    return x.z-x.a==y.z-y.a&&!memcmp(x.a,y.a,(size_t)(x.z-x.a));
}
static bool same_slots(const Knowledge *k,const HmFrame *a,const HmFrame *b){
    if(a->japanese!=b->japanese||a->negative!=b->negative||a->tense!=b->tense||
       a->scope!=b->scope||a->relation!=b->relation||a->aspect!=b->aspect||
       !hm_predicate_same(k,a->predicate,b->predicate))return false;
    for(size_t r=0;r<HM_ROLES;r++)if(!hm_same(a->role[r],b->role[r]))return false;
    return true;
}
static bool add_frame(const Knowledge *k,HmGraph *g,const HmFrame *f,size_t *at){
    *at=SIZE_MAX;
    for(size_t j=0;j<g->n;j++){
        const HmFrame *x=g->v+j;
        if(x->derived||x->projection||!same_source(x->source,f->source))continue;
        if(same_slots(k,x,f)){*at=j;return true;}
        /* Same literal passage and predicate/actor, but a different
           grammatical scope, aspect, polarity or role accounting. The
           alternate index cannot resolve that local parse ambiguity. */
        if(x->japanese==f->japanese&&x->relation==HM_PREDICATE&&
           hm_predicate_same(k,x->predicate,f->predicate)&&x->role[HM_SUBJECT]&&
           hm_same(x->role[HM_SUBJECT],f->role[HM_SUBJECT]))return true;
    }
    size_t n=g->n;bool ok=hm_graph_add(g,f);
    if(ok&&g->n>n)*at=n;
    return ok;
}
static bool ja_observation(const Knowledge *k,const EventFrame *f,const char *clause,
                           const char *source,HmScope scope,HmGraph *g,size_t *at){
    *at=SIZE_MAX;
    if(f->english||!he_plain(f)||!clause||!source||
       !hm_source_valid(g->body,source)||!hm_source_valid(source,clause))return true;
    EventFrame strict={0};
    if(!event_parse_strict_ja(k,clause,&strict))return true;
    bool valid=same_event(f,&strict);bool ok=true;
    if(valid){
        HmFrame view=he_view(&strict,source);view.scope=scope;
        ok=add_frame(k,g,&view,at);
        /* The old Japanese receive/give normalization explicitly proves
           all three transfer coordinates. Keep the original DESTINATION
           frame for request compatibility and publish a typed recipient
           relation as a separate, proof-linked view. */
        if(ok&&*at!=SIZE_MAX&&scope==HM_ASSERT&&!view.negative&&
           chat_equal(view.predicate,"渡す")&&view.role[HM_OBJECT]&&view.role[HM_DESTINATION]){
            HmFrame t=view;t.relation=HM_TRANSFER;t.projection=true;
            t.role[HM_RECIPIENT]=t.role[HM_DESTINATION];t.role[HM_DESTINATION]=NULL;
            ok=hm_graph_derive(g,&t,*at,SIZE_MAX);
        }
    }
    event_frame_free(&strict);return ok;
}
/* English parser's entity canonicalization is reversed only when a unique
 * literal source span has the same dictionary identity. This retains the
 * actual surface language (e.g. "book" rather than "本"). */
typedef struct {size_t a,z;} HeRange;
static bool alias_span(const Knowledge *k,const NDWord *words,size_t a,size_t z,const char *value){
    if(a>=z||!value)return false;
    NDSpan s={words[a].s.a,words[z-1].s.z};char *raw=nd_slice(s);if(!raw)return false;
    bool same=hm_same(raw,value)||hm_same(kb_alias(k,"entity",raw),value);
    free(raw);return same;
}
static bool article(const char *w){return ND_IS(w,"a","an","the");}
static unsigned finite_form(EvTense t,bool aux){
    if(aux)return LX_BASE;
    return t==EV_PAST?LX_PAST:t==EV_NONPAST?LX_BASE|LX_THIRD:LX_BASE|LX_THIRD|LX_PAST;
}
static bool exact_verb(const Knowledge *k,const NDWord *w,const VerbMatch *m,const EventFrame *f,
                       char *lemma,size_t cap,bool aux){
    const char *canonical=m->predicate;
    if(f->inverse){
        if(!chat_equal(canonical,"受け取る")||!chat_equal(f->predicate,"渡す"))return false;
    }else if(!openverb_identity(canonical,f->predicate))return false;
    const char *label=kb_label(k,"verb",canonical,true);
    if(!label||!chat_is_english(label)||strlen(label)>=cap||!strcmp(label,canonical))return false;
    LexVerbs verbs={0};LexVerb v={0};
    if(!lexical_verbs(k,w->key,&verbs)||verbs.limited||
       !lexical_select(&verbs,finite_form(f->tense,aux),label,&v)||!v.known)return false;
    unsigned all_forms=0;
    for(size_t j=0;j<verbs.count;j++)if(!strcmp(verbs.candidates[j].lemma,v.lemma))all_forms|=verbs.candidates[j].forms;
    if(!aux&&(all_forms&LX_PAST)&&(all_forms&(LX_BASE|LX_THIRD)))return false;
    memcpy(lemma,v.lemma,strlen(v.lemma)+1);return true;
}
static bool source_words(const NDWord *w,size_t n){
    for(size_t j=0;j<n;j++){
        if(!strcmp(w[j].key,"because")&&(j+1==n||strcmp(w[j+1].key,"of")))return false;
        if(ND_IS(w[j].key,"if","unless","whether","although","while","reported","reportedly",
              "probably","possibly","allegedly","might","may","could","would","should","claimed",
              "said","says","told","thinks","believes","and","or","but"))return false;
    }
    return true;
}
static bool overlap_occupied(const bool *occupied,size_t a,size_t z){
    for(size_t j=a;j<z;j++)if(occupied[j])return true;
    return false;
}
static bool role_prep(int role,const NDWord *w,size_t a,size_t *start,bool transfer){
    *start=a;
    if(role==EV_AGENT||role==EV_THEME){
        if(a>0&&ND_IS(w[a-1].key,"in","on","at","to","from","for","with","by"))return false;
        return true;
    }
    if(role==EV_TIME){
        if(a>0&&ND_IS(w[a-1].key,"on","at","in")){*start=a-1;return true;}
        return ND_IS(w[a].key,"yesterday","today","tomorrow","last","next","this");
    }
    if(!a)return false;
    const char *p=w[a-1].key;
    if(role==EV_LOC&&!ND_IS(p,"in","at"))return false;
    if(role==EV_DEST&&strcmp(p,"to"))return false;
    if(role==EV_SOURCE&&strcmp(p,"from"))return false;
    if(role==EV_TOOL&&strcmp(p,"with"))return false;
    if(role==EV_REASON){
        if(a<2||strcmp(p,"of")||strcmp(w[a-2].key,"because"))return false;
        *start=a-2;return true;
    }
    if(!(transfer&&role==EV_DEST))*start=a-1;
    return true;
}
static bool temporal_literal(const char *s){
    NDWord w[32];size_t n=s?nd_words(nd_text(s),w,32):0;if(!n)return false;
    size_t j=ND_IS(w[0].key,"at","on","in","the")?1:0;
    if(j>=n)return false;
    const char *a=w[j].key;
    if(ND_IS(a,"monday","tuesday","wednesday","thursday","friday","saturday","sunday",
      "january","february","march","april","may","june","july","august","september","october","november","december",
      "yesterday","today","tomorrow","noon","midnight","morning","afternoon","evening","night",
      "last","next","this","now"))return true;
    if(isdigit((unsigned char)a[0])){
        size_t width=strlen(a);
        if(width==4){for(size_t m=0;m<width;m++)if(!isdigit((unsigned char)a[m]))return false;return true;}
        if(j+1<n&&ND_IS(w[j+1].key,"am","pm","oclock","o'clock"))return true;
    }
    return false;
}
static bool literal_role(const Knowledge *k,const NDWord *w,size_t n,size_t verb,
                         int role,const char *value,bool transfer,bool *occupied,char **out){
    *out=NULL;HeRange found={SIZE_MAX,0};
    size_t a=role==EV_AGENT?0:verb+1,z=role==EV_AGENT?verb:n;
    for(size_t j=a;j<z;j++){
        if(occupied[j]||article(w[j].key))continue;
        for(size_t end=j+1;end<=z&&end-j<=18;end++){
            if(overlap_occupied(occupied,j,end))break;
            if(!alias_span(k,w,j,end,value))continue;
            size_t begin=j;
            if(begin>a&&article(w[begin-1].key))begin--;
            size_t start=begin;
            if(!role_prep(role,w,begin,&start,transfer))continue;
            size_t consumed=start;
            if(transfer&&role==EV_DEST)consumed=begin-1; /* "to" names recipient */
            if(overlap_occupied(occupied,consumed,end))continue;
            if(found.a!=SIZE_MAX&&(found.a!=start||found.z!=end))return true;
            found=(HeRange){start,end};
        }
    }
    if(found.a==SIZE_MAX)return true;
    size_t used=found.a;
    if(transfer&&role==EV_DEST)used--;
    for(size_t j=used;j<found.z;j++)occupied[j]=true;
    *out=nd_slice((NDSpan){w[found.a].s.a,w[found.z-1].s.z});return *out!=NULL;
}
static bool he_english(const Knowledge *k,const EventFrame *f,HmGraph *g,size_t *at){
    *at=SIZE_MAX;
    if(!he_plain(f)||!f->english||!f->document||!hm_source_valid(g->body,f->document)||
       strpbrk(f->document,"\r\n,;:?!\"()[]"))return true;
    EventFrame roundtrip={0};
    if(!event_parse(k,f->document,&roundtrip))return true;
    bool same=same_event(f,&roundtrip);event_frame_free(&roundtrip);
    if(!same)return true;
    NDSpan raw=nd_question(nd_text(f->document));NDWord w[96];size_t n=nd_words(raw,w,96);
    if(!n||!source_words(w,n))return true;
    VerbMatch m={0};if(!morph_verb_en(k,f->document,&m))return true;
    size_t verb=SIZE_MAX;
    for(size_t j=0;j<n;j++)
        if(w[j].s.a==f->document+m.offset&&w[j].s.z==f->document+m.offset+m.bytes){verb=j;break;}
    if(verb==SIZE_MAX||!verb)return true;
    bool aux=verb>0&&ND_IS(w[verb-1].key,"not","will","did","does","do");
    char lemma[80];if(!exact_verb(k,w+verb,&m,f,lemma,sizeof lemma,aux))return true;
    bool transfer=chat_equal(lemma,"give")||chat_equal(lemma,"lend")||chat_equal(lemma,"sell");
    HmFrame h=he_view(f,f->document);h.predicate=NULL;
    for(size_t j=0;j<HM_ROLES;j++)h.role[j]=NULL;
    h.action=NULL;
    bool occupied[96]={0};occupied[verb]=true;
    const char *roles[EV_ROLES];for(size_t j=0;j<EV_ROLES;j++)roles[j]=f->role[j];
    if(f->inverse){roles[EV_AGENT]=f->role[EV_DEST];roles[EV_SOURCE]=f->role[EV_AGENT];roles[EV_DEST]=NULL;}
    bool ok=true,valid=true;
    for(size_t j=0;j<EV_ROLES&&ok&&valid;j++){
        if(!roles[j])continue;
        HmRole r=he_roles[j];if(transfer&&j==EV_DEST)r=HM_RECIPIENT;
        if(h.role[r]){valid=false;break;}
        ok=literal_role(k,w,n,verb,(int)j,roles[j],transfer,occupied,&h.role[r]);
        if(!h.role[r])valid=false;
        if(h.role[r]&&r==HM_TIME&&!temporal_literal(h.role[r]))valid=false;
        if(h.role[r]&&r==HM_PLACE&&temporal_literal(h.role[r])){
            if(h.role[HM_TIME])valid=false;
            else{h.role[HM_TIME]=h.role[r];h.role[r]=NULL;}
        }
    }
    size_t action=verb;
    /* Fully account for the finite auxiliaries rather than folding them into
       an actor NP. No adverb, complement or coordination is discarded. */
    for(size_t j=0;j<n&&valid;j++){
        if(occupied[j])continue;
        if(j<verb&&ND_IS(w[j].key,"did","does","do","will","not")){
            if(j+3<verb){valid=false;break;}
            if(j<action)action=j;
            continue;
        }
        valid=false;
    }
    if(ok&&valid&&h.role[HM_SUBJECT]){
        h.predicate=chat_dup(lemma);
        h.action=nd_slice((NDSpan){w[action].s.a,w[n-1].s.z});
        ok=h.predicate&&h.action&&add_frame(k,g,&h,at);
    }
    /* Borrowed proof, all other strings allocated above. */
    h.source=NULL;hm_frame_free(&h);return ok;
}
static bool edge_connector(const JaEdge *e,const char *a,const char *b){
    /* Check the observed connector between both literal endpoints, not a
       nearby occurrence of "before"/"because" elsewhere in the document. */
    const char *x=strstr(e->source,a),*y=strstr(e->source,b);
    if(!x||!y||x==y)return false;
    bool reverse=x>y;
    const char *left=reverse?y:x,*right=reverse?x:y;
    const char *end=left+strlen(reverse?b:a);
    if(end>right)return false;
    NDSpan between=nd_trim((NDSpan){end,right});
    if(e->kind==JA_EDGE_CAUSE)
        return !reverse&&(nd_eq(between,"ので、")||nd_eq(between,"ので")||nd_eq(between,"ため、"));
    if(e->kind!=JA_EDGE_BEFORE)return false;
    if(reverse)return nd_eq(between,"前に、")||nd_eq(between,"前に");
    return nd_eq(between,"後に、")||nd_eq(between,"後、")||nd_eq(between,"後で、")||
           nd_eq(between,"後に")||nd_eq(between,"後で");
}
static bool observe_edge(const Knowledge *k,const JaEdge *e,HmGraph *g){
    if(!e->source||!hm_source_valid(g->body,e->source)||!e->from.document||!e->to.document||
       !he_plain(&e->from)||!he_plain(&e->to)||e->from.english||e->to.english||
       !edge_connector(e,e->from.document,e->to.document))return true;
    /* Assertion flags are independently checked against the known temporal
       connective semantics. A later/conditional event stays nonasserted. */
    bool reverse=strstr(e->source,e->from.document)>strstr(e->source,e->to.document);
    bool fa=reverse||e->kind==JA_EDGE_CAUSE||e->from.tense==EV_PAST;
    bool ta=!reverse||e->to.tense==EV_PAST;
    if(e->from_asserted!=fa||e->to_asserted!=ta)return true;
    size_t a=SIZE_MAX,b=SIZE_MAX;
    bool ok=ja_observation(k,&e->from,e->from.document,e->source,fa?HM_ASSERT:HM_CONDITION,g,&a)&&
            ja_observation(k,&e->to,e->to.document,e->source,ta?HM_ASSERT:HM_CONDITION,g,&b);
    if(!ok||a==SIZE_MAX||b==SIZE_MAX||a==b)return ok;
    HmFrame edge={0};
    edge.predicate=e->kind==JA_EDGE_CAUSE?"cause":"before";
    edge.relation=e->kind==JA_EDGE_CAUSE?HM_CAUSAL:HM_BEFORE;
    edge.role[HM_SUBJECT]=e->from.document;edge.role[HM_OBJECT]=e->to.document;
    edge.scope=fa&&ta?HM_ASSERT:HM_CONDITION;edge.japanese=true;edge.projection=true;
    edge.tense=e->from.tense==e->to.tense?he_tense(e->from.tense):HM_TENSE_ANY;
    edge.source=e->source;
    return hm_graph_derive(g,&edge,a,b);
}
bool hm_observe_events(const Knowledge *k,const EventGraph *events,const ReadIndex *index,HmGraph *g){
    if(!k||!g||!g->body)return false;
    if(index&&index->hard_limited)g->limited=true;
    bool ok=true;
    if(events){
        if(events->count>EVENT_CAP){g->limited=true;return true;}
        for(size_t j=0;j<events->count&&ok;j++){
            const EventFrame *f=events->frames+j;size_t at=SIZE_MAX;
            if(!he_plain(f)||!f->document||!hm_source_valid(g->body,f->document))continue;
            if(f->english)ok=he_english(k,f,g,&at);
            else ok=ja_observation(k,f,f->document,f->document,HM_ASSERT,g,&at);
        }
    }
    if(index&&ok){
        if(index->ja_count>JA_EDGE_CAP||(!index->ja_edges&&index->ja_count)){g->limited=true;return true;}
        for(size_t j=0;j<index->ja_count&&ok;j++)ok=observe_edge(k,index->ja_edges+j,g);
    }
    return ok;
}
