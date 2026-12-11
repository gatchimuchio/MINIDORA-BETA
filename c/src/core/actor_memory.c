#include "actor_memory.h"
#include "effect.h"
#include "journal.h"
#include "../internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char conversation[65], raw_hash[65], fact[65], frame_digest[65];
    size_t turn, source, policy, antecedent, referent_turn;
    MdActorInput input;
    bool active, withdrawn;
    char view[MD_ACTOR_VIEW];
} Entry;

struct MdActorMemory {
    char actor[65], conversation[65], boundary[65], directory[4096], ledger[4096], state[4096];
    MdEffectPort *root;
};

struct MdActorLease {
    MdActorMemory *memory;
    MdJournal *journal;
    char epoch[65], head[65];
    size_t count, policy;
    bool share;
    bool staged, prepared, previous_share;
    size_t previous_policy, replaced, revoked;
    bool previously_revoked;
    char previous_head[65], source_digest[65], origin[450], request[2200];
    Entry entries[MD_MAX_TURNS];
};

static void quoted(MdWriter *w,const char *s) { md_quote_n(w,s,strlen(s)); }
static void property(MdWriter *w,const char *key,const char *value) {
    quoted(w,key);md_write(w,":");quoted(w,value);
}
static void number(MdWriter *w,size_t v) {
    char buf[32];snprintf(buf,sizeof buf,"%zu",v);md_write(w,buf);
}
static const char *string_at(const MdJson *j,const char *key) {
    int i=md_json_get(j,0,key);
    return i>=0 && j->nodes[i].kind==MD_JSON_STRING && strlen(j->nodes[i].text)==j->nodes[i].text_len ?
           j->nodes[i].text : NULL;
}

MdActorMemory *md_actor_memory_open(const char *root,const char *actor,const char *conversation)
{
    if (!root || strlen(root)>=4096 || !actor || !conversation || !md_identifier(actor,strlen(actor)) ||
        !md_identifier(conversation,strlen(conversation))) return NULL;
    MdActorMemory *m=calloc(1,sizeof *m);
    if (!m) return NULL;
    m->root=md_effect_open(root);
    memcpy(m->directory,root,strlen(root)+1);
    const char *id=md_effect_boundary(m->root);
    if (!id || !md_artifact_sha256(id,strlen(id),m->boundary)) goto fail;
    memcpy(m->actor,actor,strlen(actor)+1);memcpy(m->conversation,conversation,strlen(conversation)+1);
    /* Identifiers are restricted to portable ASCII. Hash both namespaces so
       case-insensitive filesystems distinguish e.g. 'A' from 'a'. */
    char actor_hash[65],case_hash[65],pair[132];
    int len=snprintf(pair,sizeof pair,"%s\n%s",actor,conversation);
    if (len<1 || !md_artifact_sha256(pair,(size_t)len,case_hash) ||
        !md_artifact_sha256(actor,strlen(actor),actor_hash)) goto fail;
    int a=snprintf(m->ledger,sizeof m->ledger,"%s/actor-%s.jsonl",root,actor_hash);
    int c=snprintf(m->state,sizeof m->state,"%s/case-%s.jsonl",root,case_hash);
    if (a<1 || (size_t)a>=sizeof m->ledger || c<1 || (size_t)c>=sizeof m->state) goto fail;
    return m;
fail:
    md_actor_memory_close(m);return NULL;
}
const char *md_actor_state_path(const MdActorMemory *m) { return m ? m->state : NULL; }
void md_actor_memory_close(MdActorMemory *m) { if(m){md_effect_close(m->root);free(m);} }

static bool chain(const char *prev,const char *a,const char *b,const char *c,char hash[65]) {
    char bytes[MD_WIRE_CAP];
    int n=snprintf(bytes,sizeof bytes,"%s\n%s\n%s\n%s",prev,a,b,c);
    return n>0 && (size_t)n<sizeof bytes && md_artifact_sha256(bytes,(size_t)n,hash);
}

static bool bootstrap(MdActorLease *l,const char *nonce,bool replay,const char *a,const char *b,
                      const char *c,const char *d) {
    char origin[380],request[96],delta[80];MdWriter w={origin,0,sizeof origin,true};
    md_write(&w,"{\"format\":1,");property(&w,"actor",l->memory->actor);
    md_write(&w,",");property(&w,"root",l->memory->boundary);md_write(&w,"}");
    int n=snprintf(request,sizeof request,"{\"epoch\":\"%s\"}",nonce);
    if (!w.ok || strlen(nonce)>64 || !md_identifier(nonce,strlen(nonce)) ||
        n<1 || (size_t)n>=sizeof request || !chain("",origin,request,"{}",l->head)) return false;
    snprintf(delta,sizeof delta,"\"%s\"",l->head);
    if (replay ? strcmp(a,origin)||strcmp(b,request)||strcmp(c,"{}")||strcmp(d,delta) :
        !md_journal_append(l->journal,origin,request,"{}",delta)) return false;
    memcpy(l->epoch,nonce,strlen(nonce)+1);return true;
}

static bool permitted_chain(const MdActorLease *l,const Entry *e,const char *conversation) {
    for(;;) {
        if(!e->active || e->withdrawn || (e->referent_turn && l->entries[e->referent_turn-1].withdrawn) ||
           (!l->share && strcmp(e->conversation,conversation)))return false;
        if(!e->antecedent)return true;
        const Entry *prior=&l->entries[e->antecedent-1];
        if(prior>=e || (strcmp(prior->conversation,e->conversation) && e->policy!=l->policy))return false;
        e=prior;
    }
}
static bool same_fact(const Entry *e,const MdActorInput *in,const char *object) {
    return !strcmp(e->input.scope,in->scope) && !strcmp(e->input.subject,in->subject) &&
           !strcmp(e->input.object,object);
}
static bool unopposed(const MdActorLease *l,const Entry *e,const char *conversation) {
    for(size_t i=0;i<l->count;++i) {
        const Entry *other=&l->entries[i];
        if(other->input.negative!=e->input.negative && same_fact(other,&e->input,e->input.object) &&
           permitted_chain(l,other,conversation))return false;
    }
    return true;
}
static bool visible(const MdActorLease *l,const Entry *e,const char *conversation) {
    if(!permitted_chain(l,e,conversation))return false;
    /* Directly conflicting observations remain visible to the query so it
       can report the disagreement. No derived fact can rely on a disputed
       link to resolve its subject. */
    while(e->antecedent) {
        e=&l->entries[e->antecedent-1];
        if(!unopposed(l,e,conversation))return false;
    }
    return true;
}
static size_t record_turn(const char *id) {
    static const char prefix[]="judgment-";size_t n=sizeof prefix-1;
    if(!id || strncmp(id,prefix,n) || !id[n] || strlen(id+n)>3 || id[n]=='0' ||
       strspn(id+n,"0123456789")!=strlen(id+n))return 0;
    size_t turn=(size_t)strtoul(id+n,NULL,10);
    return turn<=MD_MAX_TURNS ? turn : 0;
}
/* Recompute each historical transition from its recorded utterance and the
   preceding actor revision. Local turn numbers alone never identify a fact. */
static bool transition(MdActorLease *l,const char *conversation,size_t turn,const char *raw,size_t bytes,
                       const MdActorInput *input,bool replay,const char *a,const char *b,
                       const char *c,const char *d) {
    if (l->staged || !turn || turn>MD_MAX_TURNS || l->count+1>=MD_MAX_TURNS || bytes>1024 ||
        !md_identifier(conversation,strlen(conversation))) return false;
    l->previous_share=l->share;l->previous_policy=l->policy;l->replaced=0;l->revoked=0;
    memcpy(l->previous_head,l->head,sizeof l->head);
    size_t revision=l->count+1;
    Entry *e=&l->entries[l->count];e->input=*input;e->turn=turn;
    if (!md_artifact_sha256(raw,bytes,e->raw_hash)) return false;
    memcpy(e->conversation,conversation,strlen(conversation)+1);
    Entry *prior=NULL,*source=NULL,*replace=NULL;size_t positive=0,negative=0;
    for(size_t i=0;i<l->count;++i) {
        Entry *old=&l->entries[i];
        if (!strcmp(old->conversation,conversation)) {
            if(old->turn>=turn) return false;
            if(old->turn+1==turn) prior=old;
        }
    }
    MdActorOperation op=input->operation;
    const char *outcome="ACTOR_MEMORY_POLICY";
    bool accepted=true;
    if (input->pronoun) {
        Entry *ground=prior && prior->source ? &l->entries[prior->source-1] : NULL;
        if (!ground || prior->withdrawn || !visible(l,ground,conversation) || !unopposed(l,ground,conversation) ||
            strcmp(ground->input.scope,input->scope) ||
            (strcmp(ground->conversation,conversation) && prior->policy!=l->policy) ||
            (prior->input.operation!=MD_ACTOR_QUERY && !prior->input.pronoun)) {
            accepted=false;outcome="ACTOR_MEMORY_MISSING_ANTECEDENT";
        } else {
            memcpy(e->input.subject,ground->input.subject,strlen(ground->input.subject)+1);
            e->antecedent=prior->source;
            e->referent_turn=(size_t)(prior-l->entries)+1;
        }
    }
    if(op==MD_ACTOR_WITHDRAW) {
        size_t target=record_turn(input->before);
        for(size_t i=0;i<l->count;++i)if(l->entries[i].turn==target && !strcmp(l->entries[i].conversation,conversation)) {
            l->revoked=i+1;l->previously_revoked=l->entries[i].withdrawn;l->entries[i].withdrawn=true;break;
        }
        if(!l->revoked)return false;
        outcome="ACTOR_MEMORY_WITHDRAWN";
    } else if(op==MD_ACTOR_ENABLE || op==MD_ACTOR_DISABLE) {
        bool next=op==MD_ACTOR_ENABLE;
        if(l->share!=next){ l->share=next;l->policy=revision; }
    } else if (accepted && (op==MD_ACTOR_QUERY || op==MD_ACTOR_CORRECT)) {
        for(size_t i=0;i<l->count;++i) {
            Entry *old=&l->entries[i];
            if(!visible(l,old,conversation) || !same_fact(old,&e->input,op==MD_ACTOR_QUERY ? input->object : input->before)) continue;
            if (old->input.negative) ++negative; else ++positive;
            /* Prefer a local witness; it remains usable after sharing is disabled. */
            if(!source || !strcmp(old->conversation,conversation)) source=old;
        }
        if(!source || (positive && negative) || (op==MD_ACTOR_CORRECT && (negative || positive!=1))) {
            outcome=source ? "ACTOR_MEMORY_CONFLICT" : "ACTOR_MEMORY_MISSING_PREMISE";
            accepted=false;source=NULL;
        } else if(op==MD_ACTOR_QUERY) {
            e->source=(size_t)(source-l->entries)+1u;
            outcome=source->input.negative==input->negative ? "ACTOR_MEMORY_SUPPORTED" : "ACTOR_MEMORY_REFUTED";
        } else replace=source;
    }
    if(accepted && (op==MD_ACTOR_ASSERT || op==MD_ACTOR_CORRECT)) {
        char name[256];int n=snprintf(name,sizeof name,"%s\n%zu\n%s\n%s",l->head,revision,conversation,e->raw_hash);
        if(n<=0 || (size_t)n>=sizeof name || !md_artifact_sha256(name,(size_t)n,e->fact)) return false;
        e->source=revision;e->active=true;source=e;
        if(replace){replace->active=false;l->replaced=(size_t)(replace-l->entries)+1;}
        outcome=replace ? "ACTOR_MEMORY_CORRECTED" : "ACTOR_MEMORY_ASSERTED";
    }
    e->policy=l->policy;
    char origin[450],request[2200],hash[65];
    MdWriter w={origin,0,sizeof origin,true};
    md_write(&w,"{");property(&w,"actor",l->memory->actor);md_write(&w,",");property(&w,"case",conversation);
    md_write(&w,",\"turn\":");number(&w,turn);md_write(&w,",\"revision\":");number(&w,revision);
    md_write(&w,",");property(&w,"epoch",l->epoch);md_write(&w,"}");
    MdWriter q={request,0,sizeof request,true};md_write(&q,"{\"text\":");md_quote_n(&q,raw,bytes);
    if(input->input_revision>=85u) {md_write(&q,",\"input_revision\":");number(&q,input->input_revision);}
    md_write(&q,"}");
    MdWriter v={e->view,0,sizeof e->view,true};
    md_write(&v,"{\"種別\":\"主体記憶\",");property(&v,"判定",outcome);md_write(&v,",\"採用\":");
    md_write(&v,accepted?"true":"false");md_write(&v,",\"共有\":");md_write(&v,l->share?"true":"false");
    md_write(&v,",");property(&v,"主体",l->memory->actor);md_write(&v,",");property(&v,"会話",conversation);
    md_write(&v,",");property(&v,"保管境界",l->memory->boundary);md_write(&v,",");property(&v,"台帳",l->epoch);
    md_write(&v,",\"版\":");number(&v,revision);md_write(&v,",\"許可版\":");number(&v,l->policy);
    if (input->scope[0]) {
        md_write(&v,",");property(&v,"範囲",input->scope);md_write(&v,",");property(&v,"主語",e->input.subject);
        md_write(&v,",");property(&v,"対象",e->input.object);
        md_write(&v,",\"否定\":");md_write(&v,input->negative ? "true" : "false");
        if(e->antecedent){md_write(&v,",");property(&v,"参照前提",l->entries[e->antecedent-1].fact);}
    }
    if(source) {
        md_write(&v,",");property(&v,"根拠",source->fact);md_write(&v,",");property(&v,"根拠会話",source->conversation);
        md_write(&v,",\"根拠版\":");number(&v,e->source);md_write(&v,",\"根拠手番\":");number(&v,source->turn);
    }
    if(replace) {md_write(&v,",");property(&v,"旧根拠",replace->fact);}
    if(op==MD_ACTOR_WITHDRAW){md_write(&v,",");property(&v,"取消記録",input->before);}
    md_write(&v,"}");
    if(!w.ok || !q.ok || !v.ok || !chain(l->head,origin,request,e->view,hash))return false;
    if(replay) {
        MdJson j;if(!md_json_parse(&j,d,strlen(d)))return false;
        const char *head=string_at(&j,"proposal"),*digest=string_at(&j,"caseFrame");
        char expected[170];
        if(!head || strcmp(head,hash) || !digest || strlen(digest)!=64 ||
           strspn(digest,"0123456789abcdef")!=64)return false;
        snprintf(expected,sizeof expected,"{\"proposal\":\"%s\",\"caseFrame\":\"%s\"}",hash,digest);
        if(strcmp(origin,a)||strcmp(request,b)||strcmp(e->view,c)||strcmp(expected,d))return false;
        memcpy(l->source_digest,digest,65);l->prepared=true;
    }
    memcpy(l->origin,origin,w.len+1);memcpy(l->request,request,q.len+1);
    memcpy(l->head,hash,65);++l->count;l->staged=true;return true;
}

static bool finalize(MdActorLease *l,bool committed,const char *stored) {
    if(!l->staged || !l->prepared)return false;
    char receipt[300];
    snprintf(receipt,sizeof receipt,"{\"版\":1,\"種別\":\"作用結果\",\"proposal\":\"%s\",\"caseFrame\":\"%s\",\"committed\":%s}",
             l->head,l->source_digest,committed?"true":"false");
    if(stored ? strcmp(stored,receipt)!=0 : !md_journal_append_receipt(l->journal,receipt))return false;
    if(committed)memcpy(l->entries[l->count-1].frame_digest,l->source_digest,65);
    else {
        if(l->replaced)l->entries[l->replaced-1].active=true;
        if(l->revoked)l->entries[l->revoked-1].withdrawn=l->previously_revoked;
        memset(&l->entries[--l->count],0,sizeof(Entry));
        l->share=l->previous_share;l->policy=l->previous_policy;memcpy(l->head,l->previous_head,65);
    }
    l->staged=false;l->prepared=false;return true;
}

static bool read_entry(void *context,const char *a,const char *b,const char *c,const char *d,
                       size_t delta_bytes,const MdJournalBlob *blob) {
    (void)delta_bytes;
    if (blob) return false;
    MdActorLease *l=context;
    MdJson j,k;
    if(!a && !b && c && !d) {
        if(!md_json_parse(&j,c,strlen(c)))return false;
        int finish=md_json_get(&j,0,"committed");
        return finish>=0 && (j.nodes[finish].kind==MD_JSON_TRUE || j.nodes[finish].kind==MD_JSON_FALSE) &&
               finalize(l,j.nodes[finish].kind==MD_JSON_TRUE,c);
    }
    if(!a || !b || !c || !d || !md_json_parse(&j,a,strlen(a)) || !md_json_parse(&k,b,strlen(b))) return false;
    if(!l->epoch[0]) {
        const char *epoch=string_at(&k,"epoch");
        return epoch && bootstrap(l,epoch,true,a,b,c,d);
    }
    const char *conversation=string_at(&j,"case"),*raw=string_at(&k,"text");
    int ti=md_json_get(&j,0,"turn");MdActorInput in;
    if(!conversation || !raw || ti<0 || j.nodes[ti].kind!=MD_JSON_NUMBER)return false;
    if(!strncmp(raw,"withdraw:",9) && record_turn(raw+9)) {
        in=(MdActorInput){.operation=MD_ACTOR_WITHDRAW,.input_revision=84u};
        memcpy(in.before,raw+9,strlen(raw+9)+1);
    } else {
        unsigned input_revision=84u;
        int version=md_json_get(&k,0,"input_revision");
        if(version>=0) {
            char *end=NULL;
            unsigned long parsed;
            if(k.nodes[version].kind!=MD_JSON_NUMBER || !k.nodes[version].text_len ||
               k.nodes[version].text_len>8u) return false;
            parsed=strtoul(k.nodes[version].text,&end,10);
            if(!end || *end || parsed<84u || parsed>10000u) return false;
            input_revision=(unsigned)parsed;
        }
        if(!md_surface_actor_input_versioned(raw,strlen(raw),input_revision,&in))return false;
    }
    return transition(l,conversation,(size_t)strtoul(j.nodes[ti].text,NULL,10),raw,strlen(raw),&in,true,a,b,c,d);
}

MdActorLease *md_actor_lease(MdActorMemory *m) {
    if(!m)return NULL;
    MdActorLease *l=calloc(1,sizeof *l);
    if(!l)return NULL;
    l->share=true;l->memory=m;
    MdEffectPort *current=md_effect_open(m->directory);
    bool same=current && !strcmp(md_effect_boundary(m->root),md_effect_boundary(current));
    md_effect_close(current);if(!same)goto fail;
    bool collision=false;
    l->journal=md_journal_open_request(m->ledger,false,&collision);
    if(!l->journal || !md_journal_replay(l->journal,read_entry,l)) goto fail;
    if(!l->epoch[0]) {
        char nonce[65];
        if(!md_effect_id(nonce) || !bootstrap(l,nonce,false,NULL,NULL,NULL,NULL)) goto fail;
    }
    if(l->staged){
        const Entry *last=&l->entries[l->count-1];
        MdActorMemory *source=md_actor_memory_open(m->directory,m->actor,last->conversation);
        if(!source)goto fail;
        const char *digests[MD_MAX_TURNS]={NULL};digests[last->turn-1]=l->source_digest;
        int result=md_journal_probe_frames(source->state,digests,last->turn);
        md_actor_memory_close(source);
        if(result<0 || !finalize(l,result==1,NULL))goto fail;
    }
    /* A user may restore just one case or move a set of files. The ledger
       alone cannot vouch for a source whose original four records vanished. */
    bool inspected[MD_MAX_TURNS]={false};
    for(size_t i=0;i<l->count;++i) {
        if(inspected[i])continue;
        const Entry *e=&l->entries[i];
        MdActorMemory *source=md_actor_memory_open(m->directory,m->actor,e->conversation);
        if(!source)goto fail;
        const char *digests[MD_MAX_TURNS]={NULL};size_t last=0;
        for(size_t k=i;k<l->count;++k) if(!strcmp(e->conversation,l->entries[k].conversation)) {
            inspected[k]=true;last=l->entries[k].turn;digests[last-1]=l->entries[k].frame_digest;
        }
        int result=md_journal_probe_frames(source->state,digests,last);
        md_actor_memory_close(source);
        if(result!=1)goto fail;
    }
    return l;
fail: md_actor_release(l);return NULL;
}
void md_actor_release(MdActorLease *l) { if(l){md_journal_close(l->journal);free(l);} }
bool md_actor_turn_available(const MdActorLease *l,size_t turn) {
    if(!l)return false;
    for(size_t i=0;i<l->count;++i)if(l->entries[i].turn==turn && l->entries[i].input.operation!=MD_ACTOR_WITHDRAW &&
        !strcmp(l->entries[i].conversation,l->memory->conversation))return false;
    return true;
}
bool md_actor_exchange(MdActorLease *l,size_t turn,const char *raw,size_t n,const MdActorInput *input,
                       bool replay,char view[MD_ACTOR_VIEW]) {
    if(!l || !input || input->operation==MD_ACTOR_NONE)return false;
    char hash[65];if(!md_artifact_sha256(raw,n,hash))return false;
    for(size_t i=0;i<l->count;++i) {
        const Entry *e=&l->entries[i];
        if(e->turn!=turn || strcmp(e->conversation,l->memory->conversation))continue;
        if(strcmp(e->raw_hash,hash))return false;
        memcpy(view,e->view,strlen(e->view)+1);return true;
    }
    if(replay || !transition(l,l->memory->conversation,turn,raw,n,input,false,NULL,NULL,NULL,NULL))return false;
    memcpy(view,l->entries[l->count-1].view,strlen(l->entries[l->count-1].view)+1);return true;
}
bool md_actor_prepare(MdActorLease *l,const char *a,const char *b,const char *c,const char *d) {
    if(!l || !l->staged || l->prepared || !md_journal_frame_digest(a,b,c,d,l->source_digest))return false;
    char delta[170];
    snprintf(delta,sizeof delta,"{\"proposal\":\"%s\",\"caseFrame\":\"%s\"}",l->head,l->source_digest);
    l->prepared=md_journal_append(l->journal,l->origin,l->request,l->entries[l->count-1].view,delta);
    return l->prepared;
}
bool md_actor_publish(MdActorLease *l) {return l && finalize(l,true,NULL);}
bool md_actor_withdraw(MdActorLease *l,size_t turn,const char *record,bool replay,bool *changed) {
    *changed=false;
    size_t target=record_turn(record);
    for(size_t i=0;i<l->count;++i)if(target && l->entries[i].turn==target &&
        !strcmp(l->entries[i].conversation,l->memory->conversation)) {
        MdActorInput input={.operation=MD_ACTOR_WITHDRAW};char raw[80],view[MD_ACTOR_VIEW];
        memcpy(input.before,record,strlen(record)+1);
        int n=snprintf(raw,sizeof raw,"withdraw:%s",record);
        *changed=true;
        return n>0 && (size_t)n<sizeof raw && md_actor_exchange(l,turn,raw,(size_t)n,&input,replay,view);
    }
    return true;
}
bool md_actor_guard(const MdActorLease *l,const char *view) {
    if(!l || !view)return false;
    for(size_t i=0;i<l->count;++i) {
        const Entry *e=&l->entries[i];
        if(strcmp(e->view,view) || strcmp(e->conversation,l->memory->conversation))continue;
        if(e->withdrawn)return false;
        if(!e->source)return (e->input.operation==MD_ACTOR_INSPECT || e->input.operation==MD_ACTOR_ENABLE ||
                              e->input.operation==MD_ACTOR_DISABLE) && e->policy==l->policy;
        const Entry *source=&l->entries[e->source-1];
        if(!visible(l,source,e->conversation) || (strcmp(source->conversation,e->conversation) && e->policy!=l->policy))
            return false;
        return unopposed(l,source,e->conversation);
    }
    return false;
}
