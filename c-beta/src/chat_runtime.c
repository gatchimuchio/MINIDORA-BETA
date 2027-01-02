/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include "chat_ja_artifact.h"
#include "chat_ja_knowledge.h"
#include "chat_ja_transform.h"
#include "chat_ja_formula.h"
#include "chat_ja_work.h"
#include "chat_ja_story.h"
#include "chat_ja_table.h"
#include "chat_ja_grammar.h"
#include "chat_u_quant.h"
#include "chat_u_event.h"
#include "chat_u_discourse.h"
#include "chat_u_gen.h"
bool reading_ja_morphx_status(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool*,bool*);
bool reading_ja_morphx_scope(const Knowledge*,const char*);
#include "chat_ja_graph.h"
#include "chat_ja_discourse_private.h"
#include "chat_exp_repair.h"
#include "chat_hds_meaning.h"
#include "chat_hds_valency.h"
typedef struct {MdDecisionQuery qs[8];Evidence evidence[8];char *relations[8],*subjects[8];size_t n;} Work;
static void work_free(Work *w){for(size_t i=0;i<w->n;i++){evidence_free(&w->evidence[i]);free(w->relations[i]);free(w->subjects[i]);}}
static Evidence *coordinate(Work *w,const char *s,const char *r){
    r=kb_relation_key(r);
    if(w->n==8||!s||!*s||!r||!*r)return NULL;
    size_t i=w->n++;
    w->subjects[i]=chat_dup(s);w->relations[i]=chat_dup(r);
    if(!w->subjects[i]||!w->relations[i])return NULL;
    w->qs[i]=(MdDecisionQuery){w->subjects[i],w->relations[i],"対話","現在",w->evidence[i].e,0};
    return &w->evidence[i];
}
static bool fact_mode(Work *w,const Knowledge *k,const char *s,const char *r,bool english,bool lexical){
    Evidence *e=coordinate(w,s,r);if(!e)return false;
    if(english&&!kb_collect_english(k,s,r,e))return false;
    if(!e->n&&!kb_collect(k,s,r,e))return false;
    if(!e->n&&!strcmp(r,"定義")&&!kb_collect(k,s,"記憶",e))return false;
    if(!e->n&&lexical&&k->lexicon){
        char *value=NULL;bool ok=true;
        if(!strcmp(r,"定義"))ok=lexicon_definition(k->lexicon,s,english,&value);
        else if(!strcmp(r,"分類"))ok=lexicon_categories(k->lexicon,s,english,&value);
        if(ok&&value)ok=evidence_add(e,value,"WordNet 3.0 / Japanese WordNet (lexical observation)",value,"lexicon-v1");
        free(value);return ok;
    }
    return true;
}
static bool fact(Work *w,const Knowledge *k,const char *s,const char *r,bool english){return fact_mode(w,k,s,r,english,true);}
static const char *tr(bool en,const char *ja,const char *english){return en?english:ja;}
static bool render(ChatBuf *b,const Knowledge *k,const Work *w,const MdDecisionResult *d,bool en,bool labeled){
    for(size_t i=0;i<d->count;i++){
        const MdDecisionItem *it=&d->items[i];
        if(i)cb_add(b,"\n");
        if(labeled)cb_fmt(b,"%s / %s: ",kb_label(k,"entity",w->subjects[i],en),kb_label(k,"relation",w->relations[i],en));
        if(it->kind==MD_DECISION_UNKNOWN)cb_add(b,tr(en,"確認できる根拠がありません。","I don't have sufficient evidence."));
        else{
            if(it->kind==MD_DECISION_CONFLICT)cb_add(b,tr(en,"根拠が競合しています。確定しません。候補: ","Conflicting evidence; unresolved. Candidates: "));
            for(size_t j=0;j<it->value_count;j++){if(j)cb_add(b," / ");cb_add(b,!strcmp(w->relations[i],"分類")?kb_label(k,"entity",it->values[j],en):it->values[j]);}
            if(it->origin_count){cb_add(b,tr(en,"\n根拠: ","\nEvidence: "));for(size_t j=0;j<it->origin_count;j++){if(j)cb_add(b,"; ");cb_add(b,it->origins[j]);}}
        }
    }return !b->failed;
}
static bool decide(MdChat *c,Work *w,MdDecisionResult *d){
    for(size_t i=0;i<w->n;i++)w->qs[i].evidence_count=w->evidence[i].n;
    return w->n&&md_decide(&c->decision,w->qs,w->n,d)==MD_OK;
}
/* Record the actual adopted values for subsequent composition, separate
   from formatting and from persistent knowledge. Internal decisions about
   document hashes and control flow never enter this result set. */
static bool capture_results(MdChat *c,const Work *w,const MdDecisionResult *d,ResultKind kind,bool en,bool supplied){
    if(!d->closed||d->count!=w->n)return true;
    c->pending_result.complete=true;
    for(size_t i=0;i<d->count;i++){
        const MdDecisionItem *it=&d->items[i];
        if(it->kind!=MD_DECISION_CONFIRMED||it->value_count!=1){c->pending_result.complete=false;return true;}
        ChatBuf origins={0};for(size_t j=0;j<it->origin_count;j++){if(j)cb_add(&origins,"; ");cb_add(&origins,it->origins[j]);}
        char *o=cb_take(&origins);
        bool ok=o&&result_add(&c->pending_result,kind,kb_label(&c->knowledge,"entity",w->subjects[i],en),kb_label(&c->knowledge,"relation",w->relations[i],en),it->values[0],o,supplied);
        free(o);if(!ok)return false;
    }
    return true;
}
/* A large artifact is owned by the document module. Submit a compact
 * content-addressed decision coordinate, not a truncated document.
 * This binds the local candidate, request and source; it does not attest
 * factual truth of source assertions. */
static bool document_evidence(Evidence *e,const char *input,const char *source,const char *candidate,char ticket[65]){
    if(!candidate||!*candidate||strlen(candidate)>CHAT_DOCUMENT_MAX)return true;
    if(!source)source=input;
    char req[65],src[65],proof[384];
    if(!chat_utf8(candidate)||md_sha256((const unsigned char*)input,strlen(input),req)!=MD_OK||
        md_sha256((const unsigned char*)source,strlen(source),src)!=MD_OK||
        md_sha256((const unsigned char*)candidate,strlen(candidate),ticket)!=MD_OK)return false;
    snprintf(proof,sizeof(proof),"request-sha256=%s; source-sha256=%s; source-bytes=%zu; candidate-sha256=%s; candidate-bytes=%zu",req,src,strlen(source),ticket,strlen(candidate));
    return evidence_add(e,ticket,"利用者指示に基づく文書候補",proof,"document-artifact-v1");
}
static bool document_selected(const MdDecisionResult *d,const char *ticket){
    return *ticket&&d->closed&&d->count==1&&d->items[0].value_count==1&&!strcmp(d->items[0].values[0],ticket);
}
/* Only the current factual coordinate leaves the runtime. Never append
 * conversation history, memory values, retrieved text or source instructions. */
static bool current_request(const char *s){
    const char *words[]={"最新","現在","今日","今の","直近","latest","current president","current prime minister","current price","currently","as of","today","recent","right now"};
    for(size_t i=0;i<sizeof(words)/sizeof(*words);i++)if(chat_contains(s,words[i]))return true;
    return false;
}
static bool public_question(const char *s){
    if(!s||strlen(s)>CHAT_QUERY_MAX||strpbrk(s,"\r\n@\"")||chat_contains(s,"「")||chat_contains(s,"『"))return false;
    const char *private_words[]={"私の","私は","私が","自分の","自分は","僕の","僕は","僕が","俺の","俺は","あなたの","弊社","社内","秘密","住所","会話では","会話で","さっき","先ほど","パスワード","個人情報","i","me","we","my","mine","our","your","password","private","confidential","secret","api key","access token"};
    for(size_t i=0;i<sizeof(private_words)/sizeof(*private_words);i++)if(chat_ascii_word_match(s,private_words[i]))return false;
    const char *ask[]={"?","？","とは","教えて","説明","解説","比較","違い","何","なぜ","どこ","いつ","誰","how","why","what","who","where","when","which","explain","describe","compare","define","tell me"};
    for(size_t i=0;i<sizeof(ask)/sizeof(*ask);i++)if(chat_contains(s,ask[i]))return true;
    return current_request(s);
}
static bool independent_question(const char *s);
static bool scope_matches(const Knowledge *k,const char *input,const char *role){
    return role&&*role&&(chat_ascii_word_match(input,role)||chat_ascii_word_match(input,kb_label(k,"entity",role,true))||chat_ascii_word_match(input,kb_label(k,"entity",role,false)));
}
/* Only an independently stated current question is eligible for the
 * new automatic source path. Local participant/record matches remain
 * private even when their requested role is not yet known. */
static bool public_event_scope(const MdChat *c,const char *input){
    if(!c->web_enabled||!public_question(input)||!independent_question(input)||sessionfact_private(&c->knowledge,&c->meaning,input,false))return false;
    const char *const references[]={"he","she","him","her","hers","his","them","you","us","yourself","ourselves","here","there","earlier","previous","session","conversation","statement","supplied","reference","draft"};
    for(size_t i=0;i<sizeof(references)/sizeof(*references);i++)if(chat_ascii_word_match(input,references[i]))return false;
    const char *const ja_refs[]={"先ほど","さっき","前回","直前","会話内","提示資料","参照資料","この資料","下書き","先の記述","彼女","彼が","彼は"};
    for(size_t i=0;i<sizeof(ja_refs)/sizeof(*ja_refs);i++)if(chat_contains(input,ja_refs[i]))return false;
    for(size_t i=0;i<c->knowledge.count;i++)if(c->knowledge.facts[i].user&&scope_matches(&c->knowledge,input,c->knowledge.facts[i].subject))return false;
    for(size_t i=0;i<c->events.count;i++)for(size_t j=0;j<EV_ROLES;j++)if(scope_matches(&c->knowledge,input,c->events.frames[i].role[j]))return false;
    /* Japanese names need not contain capitalized Latin words. Test
       parsed nominal coordinates against local meaning records before
       any public automatic search. The full history remains local. */
    if(!chat_is_english(input)){
        EventFrame local={0};
        if(event_parse_strict_ja(&c->knowledge,input,&local)){
            bool overlap=false;
            for(size_t j=0;j<EV_ROLES&&!overlap;j++)if(local.role[j]){
                for(size_t i=0;i<c->meaning.count&&!overlap;i++){
                    const MeaningRecord *m=&c->meaning.records[i];
                    if(m->source&&scope_matches(&c->knowledge,m->source,local.role[j]))overlap=true;
                }
            }
            event_frame_free(&local);if(overlap)return false;
        }
    }
    /* A named participant in a locally asserted proposition remains
       local, even if the older event grammar did not capture it. */
    for(const char *a=input;*a;){
        if(!isalpha((unsigned char)*a)){a++;continue;}
        const char *z=a;while(isalnum((unsigned char)*z)||*z=='-'||*z=='_')z++;
        if(a!=input&&isupper((unsigned char)*a)&&z-a>=2&&z-a<128){
            char word[128];memcpy(word,a,(size_t)(z-a));word[z-a]=0;
            for(size_t i=0;i<c->meaning.count;i++){
                const MeaningRecord *r=&c->meaning.records[i];
                if(r->source&&chat_ascii_word_match(r->source,word))return false;
            }
        }
        a=z;
    }
    return true;
}
static bool private_coordinate(const MdChat *c,const char *subject,const char *relation){
    if(sessionfact_private(&c->knowledge,&c->meaning,subject,true))return true;
    if(!subject||!*subject||!relation||chat_equal(relation,"記憶")||chat_equal(subject,"私")||chat_equal(subject,"自分")||chat_equal(subject,"利用者要求")||chat_contains(subject,"逆引き"))return true;
    for(size_t i=0;i<c->knowledge.count;i++)if(c->knowledge.facts[i].user&&chat_equal(c->knowledge.facts[i].subject,subject))return true;
    return false;
}
static bool fetch_one(MdChat *c,const char *query,MdWebProvider provider,SearchResults *r){
    if(c->web_searches>=4){snprintf(r->error,sizeof(r->error),"per-turn network limit reached");return false;}
    c->web_searches++;
    if(c->search_endpoint)c->web_configured++;else if(provider==MD_WEB_GENERAL)c->web_general++;else c->web_wikipedia++;
    bool ok=web_search(query,c->search_endpoint,provider,r);
    if(ok)c->web_sources+=r->count;else c->web_failures++;
    return ok;
}
static bool fetch_search(MdChat *c,const char *query,bool prefer_general,SearchResults *r){
    if(c->search_endpoint||c->web_provider!=MD_WEB_AUTO)return fetch_one(c,query,c->web_provider,r);
    MdWebProvider first=prefer_general?MD_WEB_GENERAL:MD_WEB_WIKIPEDIA;
    bool ok=fetch_one(c,query,first,r);
    if((ok&&r->count)||c->web_searches>=4)return ok;
    search_results_free(r);
    return fetch_one(c,query,first==MD_WEB_GENERAL?MD_WEB_WIKIPEDIA:MD_WEB_GENERAL,r);
}
/* Missing public factual coordinates are enriched independently. An excerpt
 * is a separate decision coordinate, never an invented answer to the query.
 * Local evidence and retrieved claims are not silently conflated. */
/* Registered knowledge must not disable WebRun for externally
   changeable public coordinates. This is a relation policy, not a
   special case for an entity or a verification fixture. */
static bool online_relation(const char *r){
    const char*const keys[]={"首都","首都・英語表現","人口","通貨","政府首脳","国家元首","大統領","首相","行政区分","現職","価格","公定金利"};
    for(size_t i=0;i<sizeof keys/sizeof *keys;i++)if(chat_equal(r,keys[i]))return true;
    return false;
}
static bool online_registry(const Evidence*e){
    /* Previously established edited local coordinates retain the
       offline/connected lookup contract. Broad imported/expanded
       registry observations are not an independent online verification. */
    if(!e->n)return false;
    for(size_t j=0;j<e->n;j++)if(!chat_equal(e->e[j].origin,"内蔵一般知識（編集版）"))return true;
    return false;
}
static bool retrieve_missing(MdChat *c,Work *w,const char *input,bool en,ChatBuf *supp,size_t *actions,bool *fresh_unresolved){
    if(!c->web_enabled||!public_question(input)||sessionfact_private(&c->knowledge,&c->meaning,input,false))return true;
    bool fresh=current_request(input);
    for(size_t i=0;i<w->n;i++){
        bool verify=web_available()&&online_relation(w->relations[i])&&online_registry(&w->evidence[i])&&independent_question(input);
        if(private_coordinate(c,w->subjects[i],w->relations[i])||(!fresh&&!verify&&w->evidence[i].n))continue;
        if(fresh){evidence_free(&w->evidence[i]);*fresh_unresolved=true;}
        if(c->web_searches>=4)continue; /* bounded network operations per turn */
        Evidence retained={0};
        if(verify&&!fresh){retained=w->evidence[i];w->evidence[i]=(Evidence){0};}
        const char *subject=kb_label(&c->knowledge,"entity",w->subjects[i],en);
        const char *relation=kb_label(&c->knowledge,"relation",w->relations[i],en);
        ChatBuf q={0};cb_add(&q,subject);
        if(!chat_equal(w->relations[i],"定義"))cb_fmt(&q," %s",relation);
        if(fresh)cb_add(&q,en?" latest":" 最新");
        char *query=cb_take(&q);if(!query){evidence_free(&retained);return false;}
        if(strlen(query)>CHAT_QUERY_MAX){free(query);if(retained.n){w->evidence[i]=retained;}continue;}
        size_t general_before=c->web_general,failures_before=c->web_failures;
        SearchResults hits={0};bool fetched=fetch_search(c,query,fresh,&hits),ok=true;
        if(!fetched)cb_fmt(supp,"\n%s %s\n",tr(en,"ネット検索失敗:","Network search failed:"),hits.error);
        else if(!hits.count)cb_add(supp,tr(en,"\nネット検索で資料が見つかりませんでした。\n","\nNo online sources found.\n"));
        else{
            RetrievalCorpus corpus={0};SemFrame frame={SEM_LOOKUP,w->subjects[i],w->relations[i],NULL,false};
            ok=retrieval_corpus(&c->knowledge,&hits,&corpus)&&retrieval_claims(&corpus,&frame,&w->evidence[i]);
            retrieval_free(&corpus);
            /* An encyclopedia result is not sufficient merely because it is
             * nonempty. Enrich from the general index if the explicit
             * coordinate is still missing, without discarding the first
             * provider's observed source on failure. */
            if(ok&&!w->evidence[i].n&&!c->search_endpoint&&c->web_provider==MD_WEB_AUTO&&c->web_general==general_before&&c->web_searches<4){
                SearchResults general={0};
                if(fetch_one(c,query,MD_WEB_GENERAL,&general)&&general.count){
                    RetrievalCorpus more={0};
                    ok=retrieval_corpus(&c->knowledge,&general,&more)&&retrieval_claims(&more,&frame,&w->evidence[i]);
                    retrieval_free(&more);
                    if(ok){search_results_free(&hits);hits=general;general=(SearchResults){0};}
                }
                search_results_free(&general);
            }
            if(ok&&w->evidence[i].n)cb_add(supp,tr(en,"\n取得資料の明示関係を判断に使用しました（資料の主張であり、独立した真偽確認ではありません）。\n","\nThe decision uses explicit relations from online sources (source claims, not independent verification).\n"));
            else if(ok){
                Work excerpts={0};MdDecisionResult d={0};
                for(size_t j=0;j<hits.count&&ok;j++){
                    char key[40];snprintf(key,sizeof(key),"検索資料%zu",j+1);
                    Evidence *e=coordinate(&excerpts,key,"関連抜粋");
                    ok=e&&retrieval_excerpt(&c->knowledge,&hits.hits[j],query,e);
                }
                if(ok)ok=decide(c,&excerpts,&d);
                if(ok){*actions+=d.actions;cb_add(supp,tr(en,"\nネットで取得した関連資料（要求関係の直接確認には未到達）:\n","\nOnline source excerpts (requested relation not directly established):\n"));ok=render(supp,&c->knowledge,&excerpts,&d,en,true);cb_add(supp,"\n");}
                work_free(&excerpts);md_decision_result_free(&d);
            }
        }
        if(fetched&&c->web_failures>failures_before)cb_add(supp,tr(en,"\n一部の検索先は利用できませんでした。取得できた資料のみを使用しています。\n","\nA search provider was unavailable; only retrieved sources are used.\n"));
        if(ok&&!w->evidence[i].n&&retained.n){
            w->evidence[i]=retained;retained=(Evidence){0};
            cb_add(supp,tr(en,"\n取得資料での直接確認に至らず、登録知識に基づく回答です。最新の事実としては未確認です。\n",
                            "\nThe online sources did not directly establish the relation. The answer uses registered knowledge; its current validity is unverified.\n"));
        }
        evidence_free(&retained);
        free(query);search_results_free(&hits);if(!ok||supp->failed)return false;
    }
    return true;
}
static bool search_work(MdChat *c,Work *w,const char *text,bool en,ChatBuf *notice){
    if(c->web_enabled){
        SearchResults results={0};
        size_t failures_before=c->web_failures;
        if(fetch_search(c,text,true,&results)){
            if(c->web_failures>failures_before)cb_add(notice,tr(en,"一般検索先が利用できないため代替資料を使用します。\n","One search provider was unavailable; using fallback sources.\n"));
            RetrievalCorpus corpus={0};SemPlan plan={0};SemFocus empty={0};
            bool ok=retrieval_corpus(&c->knowledge,&results,&corpus)&&sem_parse(&c->knowledge,text,&empty,&plan);
            bool matched=false;
            if(ok&&plan.handled&&!plan.ambiguous){
                for(size_t i=0;i<plan.count&&ok;i++){
                    const SemFrame *f=&plan.frames[i];if(f->op==SEM_REVERSE)continue;
                    bool duplicate=false;for(size_t j=0;j<w->n;j++)if(chat_equal(w->subjects[j],f->subject)&&chat_equal(w->relations[j],f->relation))duplicate=true;
                    if(duplicate)continue;
                    Evidence *e=coordinate(w,f->subject,f->relation);
                    ok=e&&retrieval_claims(&corpus,f,e);
                    if(ok&&e->n)matched=true;
                }
            }
            sem_plan_free(&plan);retrieval_free(&corpus);
            if(ok&&!matched){
                work_free(w);*w=(Work){0};
                for(size_t i=0;i<results.count&&ok;i++){
                    char key[40];snprintf(key,sizeof(key),"検索資料%zu",i+1);Evidence *e=coordinate(w,key,"関連抜粋");
                    ok=e&&retrieval_excerpt(&c->knowledge,&results.hits[i],text,e);
                }
            }
            search_results_free(&results);
            if(!ok)return false;
            if(w->n){
                cb_add(notice,matched?tr(en,"検索で取得した明示関係（資料の主張・外部真偽は未確定）:\n","Explicit relations extracted from sources (source claims; truth not independently verified):\n"):tr(en,"検索資料の関連抜粋（要求された関係は直接確認できません）:\n","Relevant excerpts (the requested relation was not directly established):\n"));
                return true;
            }
        }else{cb_fmt(notice,"%s %s\n",tr(en,"ネット検索失敗:","Network search failed:"),results.error);}
        search_results_free(&results);
    }else cb_add(notice,tr(en,"ネット検索は無効です。\n","Web search is disabled.\n"));
    Evidence *e=coordinate(w,"内蔵検索","関連資料");
    return e&&kb_related(&c->knowledge,text,e);
}
MdChat *md_chat_open(const MdChatConfig *config){
    if(!config||!config->knowledge_path||!config->vocabulary_path||!web_endpoint_valid(config->search_endpoint)||config->web_provider>MD_WEB_GENERAL||config->web_provider<MD_WEB_AUTO)return NULL;
    MdChat *c=calloc(1,sizeof(*c));if(!c)return NULL;
    c->web_enabled=config->web_enabled;c->web_provider=config->web_provider;c->search_endpoint=chat_dup(config->search_endpoint);
    if((config->search_endpoint&&!c->search_endpoint)||!kb_open(&c->knowledge,config->knowledge_path,config->vocabulary_path,config->memory_path)){md_chat_close(c);return NULL;}
    return c;
}
void md_chat_close(MdChat *c){
    if(!c)return;
    if(c->legacy_reading){reference_state_free(c->legacy_reading);free(c->legacy_reading);}
    md_decision_session_free(&c->legacy_reading_decision);
    kb_close(&c->knowledge);md_decision_session_free(&c->decision);sem_focus_free(&c->focus);logic_free(&c->premise_context);relation_free(&c->relation_context);event_graph_free(&c->events);conv_context_free(&c->conversation);meaning_graph_free(&c->meaning);reference_store_free(&c->references);reference_free(&c->reading);event_graph_free(&c->reading_events);reading_index_free(&c->reading_index);result_free(&c->result);result_free(&c->pending_result);result_free(&c->answer_form_result);form_snapshot_free(&c->answer_form);form_snapshot_free(&c->status_form);form_snapshot_free(&c->retry_form);result_free(&c->retry_result);form_snapshot_free(&c->pending_form);writer_state_free(c->answer_writer);writer_state_free(c->pending_writer);writeplan_free(&c->retry_write_plan);contract_free(&c->retry_write_contract);contract_free(&c->session_format);contract_free(&c->session_temporary);free(c->session_format_source);free(c->session_temporary_source);task_archive_free(&c->tasks);named_drafts_free(&c->documents);content_material_free(c->document_material);content_material_free(c->pending_material);
    free(c->search_endpoint);free(c->last_topic);free(c->last_relation);free(c->last_input);free(c->last_answer);free(c->last_document);
    for(size_t i=0;i<c->turn_count;i++){free(c->history[i].input);free(c->history[i].answer);}free(c);
}
void md_chat_reply_free(MdChatReply *r){if(r){free(r->text);*r=(MdChatReply){0};}}
static bool compare_work(MdChat *c,Work *w,const ChatQuery *q){
    if(!q->subject||!q->other||chat_equal(q->subject,q->other))return coordinate(w,"比較対象","指定")!=NULL;
    if(!fact(w,&c->knowledge,q->subject,"定義",q->english)||!fact(w,&c->knowledge,q->other,"定義",q->english))return false;
    /* Only supply a lexical comparison when at least one definition is
       actually dictionary-derived; existing factual comparisons retain
       their established evidence coordinates. */
    bool lexical=false;
    for(size_t i=0;i<w->n;i++)for(size_t j=0;j<w->evidence[i].n;j++)
        if(chat_contains(w->evidence[i].e[j].origin,"lexical observation"))lexical=true;

    char *a[64]={0},*b[64]={0};kb_properties(&c->knowledge,q->subject,a,64);kb_properties(&c->knowledge,q->other,b,64);
    bool ok=true;
    for(size_t i=0;i<64&&a[i]&&w->n<8&&ok;i++){
        const char *r=a[i];if(!strcmp(r,"定義")||kb_english_surface(r)||!strcmp(r,"記憶"))continue;
        for(size_t j=0;j<64&&b[j];j++)if(!strcmp(r,b[j])){ok=fact(w,&c->knowledge,q->subject,r,q->english)&&fact(w,&c->knowledge,q->other,r,q->english);break;}
    }
    for(size_t i=0;i<64;i++){free(a[i]);free(b[i]);}
    if(ok&&lexical&&w->n<8){char *value=NULL;if(!lexicon_compare(c->knowledge.lexicon,q->subject,q->other,q->english,&value))return false;
        if(value){Evidence *e=coordinate(w,"比較対象","共通語義分類");bool ok=e&&evidence_add(e,value,"WordNet 3.0 / Japanese WordNet",value,"lexicon-v1");free(value);if(!ok)return false;}}
    return ok;
}
static bool remember_turn(const ChatQuery *q,const char *input,Work *w){
    Evidence *e=coordinate(w,"利用者指示","記憶操作");if(!e)return false;
    if(!q->subject||!*q->subject||(q->intent==CHAT_REMEMBER&&!q->value))return true;
    return evidence_add(e,q->intent==CHAT_REMEMBER?"記憶":"削除","利用者の明示指示",input,"dialogue-v1");
}
static void history_add(MdChat *c,const char *input,const char *answer){
    if(c->legacy_reading_preview)return;
    chat_text(&c->last_input,input);chat_text(&c->last_answer,answer);
    if(c->turn_count==32){free(c->history[0].input);free(c->history[0].answer);memmove(c->history,c->history+1,31*sizeof(Turn));c->turn_count--;}
    c->history[c->turn_count++]=(Turn){chat_dup(input),chat_dup(answer)};
}
/* Render the one adopted role coordinate and retain the specific source
 * proof instead of promoting a bare answer into a standalone world fact. */
static bool retrieved_graph_reply(MdChat *c,const char *question,const char *input,const SearchResults *hits,bool fetched,Evidence *claims,const RetrievedGraph *state,MdChatReply *reply,bool record){
    Work w={0};MdDecisionResult d={0};ChatBuf b={0};bool en=chat_is_english(question);
    Evidence *e=coordinate(&w,question,"資料回答");bool ok=e!=NULL;
    if(ok){*e=*claims;*claims=(Evidence){0};}
    bool restricted=state->conflict||state->ambiguous||state->limited;
    if(ok&&restricted)ok=coordinate(&w,question,"資料整合性")!=NULL;
    if(ok)ok=decide(c,&w,&d);
    if(ok){
        const MdDecisionItem *it=&d.items[0];
        bool confirmed=!restricted&&fetched&&d.closed&&it->kind==MD_DECISION_CONFIRMED&&it->value_count==1;
        reply->resolved=confirmed;reply->decision_actions=d.actions;
        if(!fetched)ok=cb_fmt(&b,tr(en,"ネット検索に失敗しました: %s","Network search failed: %s"),hits->error);
        else if(confirmed){
            const char *answer=it->values[0],*shown=state->polar?(chat_equal(answer,"一致")?tr(en,"はい。一致します。","Yes. The statement is supported."):tr(en,"いいえ。反証されています。","No. The statement is contradicted.")):answer;
            ok=cb_fmt(&b,tr(en,"取得資料の記述によると：%s","According to the retrieved material: %s"),shown);
            c->pending_result.complete=true;
            for(size_t i=0;i<e->n&&ok;i++)if(chat_equal(e->e[i].value,answer)){
                const MdDecisionEvidence *x=&e->e[i];
                ok=cb_fmt(&b,tr(en,"\n根拠: %s\n出典: %s","\nEvidence: %s\nSource: %s"),x->document,x->origin)&&
                    result_add_source_answer(&c->pending_result,question,shown,x->origin,x->document);
            }
            if(ok)ok=cb_add(&b,tr(en,"\n資料の主張に基づく回答であり、外部の真偽を独立に確認したものではありません。","\nThis is a source-based answer, not independent verification of the claims."));
        }else{
            if(state->conflict||it->kind==MD_DECISION_CONFLICT)ok=cb_add(&b,tr(en,"取得資料が競合しています。確定しません。","Conflicting retrieved statements; I cannot settle the answer."));
            else if(state->ambiguous||state->limited)ok=cb_add(&b,tr(en,"資料内の対象・根拠を一意または完全に確定できません。","The retrieved participants or evidence cannot be established unambiguously and completely."));
            else if(state->qualified)ok=cb_add(&b,tr(en,"資料に条件付きの記述はありますが、要求された関係は確定できません。","The sources contain qualified statements, but do not establish the requested relation."));
            else ok=cb_add(&b,tr(en,"取得資料は質問された関係を直接確定していません。","The retrieved sources do not establish the requested relation."));
            for(size_t i=0;i<e->n&&ok;i++)ok=cb_fmt(&b,tr(en,"\n候補: %s\n根拠: %s\n出典: %s","\nCandidate: %s\nEvidence: %s\nSource: %s"),e->e[i].value,e->e[i].document,e->e[i].origin);
            if(!e->n)for(size_t i=0;i<hits->count&&ok;i++)if(hits->hits[i].url)ok=cb_fmt(&b,tr(en,"\n関連資料: %s","\nRelated source: %s"),hits->hits[i].url);
        }
        if(ok&&c->web_failures&&fetched)ok=cb_add(&b,tr(en,"\n一部の検索先は利用できませんでした。","\nOne search provider was unavailable."));
        if(ok){reply->text=cb_take(&b);ok=reply->text!=NULL;if(ok&&record)history_add(c,input,reply->text);}
    }
    free(b.s);work_free(&w);md_decision_result_free(&d);
    if(!ok)md_chat_reply_free(reply);
    return ok;
}
static bool public_clause_turn(MdChat *c,const char *question,const char *input,MdChatReply *reply,bool record){
    SearchResults hits={0};Evidence e={0};RetrievedGraph state={0};size_t wiki_before=c->web_wikipedia;
    bool fetched=fetch_search(c,question,true,&hits),ok=true;
    if(fetched)ok=retrieval_graph_claims(&c->knowledge,&hits,question,&e,&state);
    /* The alternate provider is used only when no direct or competing
       observation was found. A conflicting result cannot be replaced. */
    if(ok&&fetched&&!e.n&&!state.conflict&&!state.ambiguous&&!state.limited&&!c->search_endpoint&&c->web_provider==MD_WEB_AUTO&&c->web_wikipedia==wiki_before&&c->web_searches<4){
        SearchResults other={0};Evidence alt={0};RetrievedGraph alternate={0};
        if(fetch_one(c,question,MD_WEB_WIKIPEDIA,&other)&&other.count){
            ok=retrieval_graph_claims(&c->knowledge,&other,question,&alt,&alternate);
            if(ok&&(alt.n||alternate.conflict||alternate.ambiguous||alternate.qualified||alternate.limited)){
                evidence_free(&e);e=alt;alt=(Evidence){0};state=alternate;
                search_results_free(&hits);hits=other;other=(SearchResults){0};
            }
        }
        evidence_free(&alt);search_results_free(&other);
    }
    if(ok)ok=retrieved_graph_reply(c,question,input,&hits,fetched,&e,&state,reply,record);
    evidence_free(&e);search_results_free(&hits);return ok;
}
/* Public explanatory requests with no typed local explanation obtain a
   source-grounded response. The current question alone is sent to the
   configured host transport. Conversation history never leaves this route. */
static bool grounded_observe(MdChat *c,const GroundQuestion *q,const char *input,SearchResults *hits,GroundAnswer *answer,bool *fetched){
    *fetched=fetch_search(c,input,true,hits);bool ok=true;
    if(*fetched)ok=ground_collect(&c->knowledge,q,hits,answer);
    if(ok&&*fetched&&!answer->count&&!c->search_endpoint&&c->web_provider==MD_WEB_AUTO&&c->web_wikipedia==0&&c->web_searches<4){
        SearchResults more={0};if(fetch_one(c,q->target,MD_WEB_WIKIPEDIA,&more)&&more.count){
            GroundAnswer alt={0};ok=ground_collect(&c->knowledge,q,&more,&alt);
            if(ok&&alt.count){ground_answer_free(answer);*answer=alt;alt=(GroundAnswer){0};search_results_free(hits);*hits=more;more=(SearchResults){0};}
            ground_answer_free(&alt);
        }search_results_free(&more);
    }
    return ok;
}
static bool grounded_turn(MdChat *c,const GroundQuestion *q,const char *input,MdChatReply *reply,bool record){
    Work w={0};MdDecisionResult d={0};ChatBuf b={0};SearchResults hits={0};GroundAnswer answer={0};
    bool fetched=false,ok=grounded_observe(c,q,input,&hits,&answer,&fetched);
    /* When the existing explanatory provider cannot bind a relation,
       use the same fully accounted source graph as document reading. */
    if(ok&&fetched&&!answer.count){
        Evidence graph={0};RetrievedGraph state={0};
        ok=retrieval_graph_claims(&c->knowledge,&hits,input,&graph,&state);
        if(ok&&(graph.n||state.conflict||state.ambiguous||state.qualified||state.limited)){
            ok=retrieved_graph_reply(c,input,input,&hits,true,&graph,&state,reply,record);
            evidence_free(&graph);ground_answer_free(&answer);search_results_free(&hits);return ok;
        }
        evidence_free(&graph);
    }
    if(ok&&answer.count){
        for(size_t i=0;i<answer.count&&ok;i++){
            char name[48];snprintf(name,sizeof(name),"説明資料%zu",i+1);Evidence *e=coordinate(&w,name,"資料内の明示関係");
            ok=e&&evidence_add(e,answer.items[i].text,answer.items[i].origin,answer.items[i].document,"grounded-response-v1");
        }
    }else if(ok&&fetched&&hits.count){
        for(size_t i=0;i<hits.count&&ok;i++){
            char name[48];snprintf(name,sizeof(name),"関連資料%zu",i+1);Evidence *e=coordinate(&w,name,"関連記述");
            ok=e&&retrieval_excerpt(&c->knowledge,&hits.hits[i],input,e);
        }
    }else if(ok)ok=coordinate(&w,"説明要求","根拠の取得")!=NULL;
    if(ok)ok=decide(c,&w,&d);
    if(ok){
        reply->decision_actions=d.actions;reply->resolved=d.closed&&answer.complete;
        if(!fetched)cb_fmt(&b,tr(q->english,"ネット検索に失敗しました: %s","Network search failed: %s"),hits.error);
        else if(!answer.count)cb_add(&b,tr(q->english,"要求された理由・手段の明示関係は取得資料から確定できません。","The retrieved sources do not establish the requested reason or method."));
        if(fetched&&hits.count){
            for(size_t i=0;i<d.count;i++)if(d.items[i].kind==MD_DECISION_CONFIRMED&&d.items[i].value_count==1){
                if(b.n)cb_add(&b,"\n\n");
                cb_add(&b,d.items[i].values[0]);
                if(d.items[i].origin_count){cb_add(&b,tr(q->english,"\n出典: ","\nSource: "));cb_add(&b,d.items[i].origins[0]);}
            }
        }
        if(reply->resolved&&answer.count&&!c->web_failures)ok=capture_results(c,&w,&d,RESULT_SOURCE,q->english,true);
        if(answer.count)cb_add(&b,tr(q->english,"\n\n以上は取得資料の明示記述に基づく説明です。外部の真偽を独立に確認したものではありません。","\n\nThis explanation is grounded in the retrieved statements; the underlying claims have not been independently verified."));
        if(c->web_failures&&fetched)cb_add(&b,tr(q->english,"\n一部の検索先は利用できませんでした。","\nOne search provider was unavailable."));
        reply->text=cb_take(&b);ok=ok&&reply->text!=NULL;
        if(ok&&record)history_add(c,input,reply->text);
    }else free(b.s);
    if(!ok)md_chat_reply_free(reply);
    ground_answer_free(&answer);search_results_free(&hits);work_free(&w);md_decision_result_free(&d);return ok;
}
/* Each semantic frame has its own coordinate. Repeated coordinates share
 * the same decision result, rather than creating contradictory requests. */
static bool semantic_turn(MdChat *c,SemPlan *plan,const char *input,MdChatReply *reply,const PassageTask *passage,bool record){
    Work w={0};MdDecisionResult d={0};ChatBuf b={0};size_t map[SEM_MAX]={0};bool ok=true,fresh_unresolved=false;size_t web_actions=0;ChatBuf supp={0};
    const Knowledge *source=passage?&passage->facts:&c->knowledge;
    if(passage&&passage->session)cb_add(&b,plan->english?"According to your statements in this conversation:\n":"会話で提示された記述に基づくと、\n");
    else if(passage)cb_fmt(&b,plan->english?"Read from supplied text only (%zu explicit relations, %zu unparsed sentences):\n":"提示資料の明示関係に限定（抽出%zu件・未解析%zu文）:\n",passage->parsed,passage->skipped);
    for(size_t i=0;i<plan->count&&ok;i++){
        const SemFrame *f=&plan->frames[i];size_t j;
        if(f->op==SEM_REVERSE){
            /* Inverse relations carry their value and category in the
               coordinate identity, not just a generic retrieval ID. */
            char key[40];snprintf(key,sizeof(key),"逆引き%zu",i+1);
            map[i]=w.n;Evidence *e=coordinate(&w,key,"条件一致");ok=e&&sem_reverse(source,f,plan->english,e);
            continue;
        }
        for(j=0;j<w.n;j++)if(chat_equal(w.subjects[j],f->subject)&&chat_equal(w.relations[j],f->relation))break;
        map[i]=j;if(j==w.n)ok=fact(&w,source,f->subject,f->relation,plan->english);
    }
    if(ok&&!w.n)ok=coordinate(&w,"利用者要求","意味座標の確定")!=NULL;
    if(ok&&!passage&&!plan->ambiguous&&!plan->contextual)ok=retrieve_missing(c,&w,input,plan->english,&supp,&web_actions,&fresh_unresolved);
    if(ok)ok=decide(c,&w,&d);
    if(ok){
        reply->resolved=d.closed&&!plan->ambiguous&&!fresh_unresolved&&(!passage||!passage->skipped);reply->decision_actions=d.actions+web_actions;
        ok=sem_render(&b,&c->knowledge,plan,&d,map);
        bool direct=reply->resolved&&!supp.n;
        for(size_t i=0;i<plan->count;i++)if(plan->frames[i].op!=SEM_LOOKUP)direct=false;
        if(ok&&direct)ok=capture_results(c,&w,&d,RESULT_FACT,plan->english,passage!=NULL);
        if(supp.s)ok=ok&&cb_add(&b,supp.s);
        if(passage&&passage->skipped)cb_add(&b,plan->english?"\nSome source sentences remain unparsed; full resolution is withheld.":"\n未解析の記述があるため、資料全体としての確定は保留します。");
    }
    if(ok){reply->text=cb_take(&b);ok=reply->text!=NULL;}else free(b.s);
    if(ok){
        const char *focus[SEM_MAX]={0};size_t n=0;const char *rel=NULL;bool homogeneous=true;
        for(size_t i=0;i<plan->count;i++)if(plan->frames[i].op!=SEM_REVERSE){
            const SemFrame *f=&plan->frames[i];focus[n++]=f->subject;
            if(!rel)rel=f->relation;else if(!chat_equal(rel,f->relation))homogeneous=false;
        }
        if(n&&!plan->ambiguous&&(!passage||passage->session)){if(plan->contextual)sem_focus_select(&c->focus,focus,n,homogeneous?rel:NULL);else sem_focus_set(&c->focus,focus,n,homogeneous?rel:NULL);chat_text(&c->last_topic,focus[0]);chat_text(&c->last_relation,homogeneous?rel:"定義");}
        if(record)history_add(c,input,reply->text);
    }else md_chat_reply_free(reply);
    free(supp.s);work_free(&w);md_decision_result_free(&d);return ok;
}
static bool logic_turn(MdChat *c,LogicTask *task,const char *input,MdChatReply *reply,bool record){
    Work w={0};MdDecisionResult d={0};ChatBuf b={0};Evidence *e=coordinate(&w,"提示前提","命題の導出");
    bool ok=e&&logic_evidence(task,e)&&decide(c,&w,&d);
    if(ok){reply->resolved=d.closed&&task->valid;reply->decision_actions=d.actions;ok=logic_render(&b,task,e,&d.items[0]);}
    if(ok){reply->text=cb_take(&b);ok=reply->text!=NULL;}else free(b.s);
    if(ok){if(record)history_add(c,input,reply->text);}else md_chat_reply_free(reply);
    work_free(&w);md_decision_result_free(&d);return ok;
}
static bool relation_turn(MdChat *c,RelTask *t,const char *input,MdChatReply *reply,bool record){
    Work w={0};MdDecisionResult d={0};ChatBuf b={0};Evidence *e=coordinate(&w,"提示前提","関係条件の導出");
    bool ok=e&&relation_evidence(t,e)&&decide(c,&w,&d);
    if(ok){reply->resolved=d.closed&&t->valid&&!t->exhausted&&!t->answer_conflict;reply->decision_actions=d.actions;ok=relation_render(&b,&c->knowledge,t,e,&d.items[0]);}
    if(ok){reply->text=cb_take(&b);ok=reply->text!=NULL;}else free(b.s);
    if(ok){if(record)history_add(c,input,reply->text);}else md_chat_reply_free(reply);
    work_free(&w);md_decision_result_free(&d);return ok;
}
static bool event_turn(MdChat *c,EventPlan *plan,const char *input,MdChatReply *reply,bool record){
    ChatBuf b={0};bool ok=true,resolved=!plan->ambiguous,has_question=false;size_t actions=0;
    for(size_t i=0;i<plan->count;i++)if(plan->frames[i].ask!=-2)has_question=true;
    for(size_t i=0;i<plan->count&&ok;i++){
        EventFrame *f=&plan->frames[i];Work w={0};MdDecisionResult d={0};
        Evidence *e=coordinate(&w,"会話事象",f->ask==-2?"発話内容の登録":"条件に一致する意味役割");
        ok=e&&event_query(&c->knowledge,&c->events,f,e)&&decide(c,&w,&d);
        if(ok){
            resolved&=d.closed;actions+=d.actions;
            if(f->ask==-2&&d.closed&&d.items[0].kind==MD_DECISION_CONFIRMED)ok=event_store(&c->events,f);
            if(f->ask!=-2&&d.closed)event_focus_query(&c->events,f);
            if(ok&&(!has_question||f->ask!=-2)){
                if(b.n)cb_add(&b,"\n");
                ok=event_reply(&b,&c->knowledge,f,&d.items[0],e);
            }
        }
        work_free(&w);md_decision_result_free(&d);
    }
    if(ok&&plan->ambiguous)cb_add(&b,"\n一部の文を事象として構成できないため、全体の確定は保留します。");
    if(ok){reply->text=cb_take(&b);ok=reply->text!=NULL;reply->resolved=resolved;reply->decision_actions=actions;}else free(b.s);
    if(ok){if(record)history_add(c,input,reply->text);}else md_chat_reply_free(reply);
    return ok;
}
static bool explain_turn(MdChat *c,ExplainPlan *p,const char *input,MdChatReply *reply,bool record){
    Work w={0};MdDecisionResult d={0};ChatBuf b={0};bool ok=true;
    for(size_t i=0;i<p->count&&ok;i++)ok=fact(&w,&c->knowledge,p->subject[i],p->relation[i],p->english);
    ChatBuf supp={0};size_t web_actions=0;bool fresh_unresolved=false,explicit_subjects=true;
    for(size_t i=0;i<p->count;i++)if(!chat_contains(input,kb_label(&c->knowledge,"entity",p->subject[i],p->english)))explicit_subjects=false;
    if(ok&&explicit_subjects)ok=retrieve_missing(c,&w,input,p->english,&supp,&web_actions,&fresh_unresolved);
    if(ok)ok=decide(c,&w,&d);
    if(ok){reply->resolved=d.closed&&!fresh_unresolved;reply->decision_actions=d.actions+web_actions;ok=explain_render(&b,&c->knowledge,p,&d);if(supp.s)ok=ok&&cb_add(&b,supp.s);
        if(ok&&reply->resolved&&!supp.n)ok=capture_results(c,&w,&d,RESULT_FACT,p->english,false);}

    free(supp.s);
    if(ok){reply->text=cb_take(&b);ok=reply->text!=NULL;}else free(b.s);
    if(ok){const char *subjects[8]={0};size_t n=0;for(size_t i=0;i<p->count;i++){bool seen=false;for(size_t j=0;j<n;j++)if(chat_equal(subjects[j],p->subject[i]))seen=true;if(!seen)subjects[n++]=p->subject[i];}
        if(n){sem_focus_set(&c->focus,subjects,n,"定義");chat_text(&c->last_topic,subjects[0]);chat_text(&c->last_relation,"定義");}
        if(record)history_add(c,input,reply->text);
    }else md_chat_reply_free(reply);
    work_free(&w);md_decision_result_free(&d);return ok;
}
static bool request_turn(MdChat *c,RequestPlan *p,const char *input,MdChatReply *reply,bool record){
    if(p->kind==R_EXPOSITION&&!p->missing&&!p->unsupported_constraint&&p->layout!=R_TABLE){
        /* Produce a content plan from the user-selected topic, separately
           from format, so request instructions are not treated as facts. */
        ChatBuf b={0};cb_fmt(&b,p->english?"explain %s in detail":"%sを詳しく説明して",kb_label(&c->knowledge,"entity",p->topic,p->english));
        if(p->brief)cb_add(&b,p->english?" briefly":" 簡潔に");
        if(p->layout==R_BULLETS)cb_add(&b,p->english?" bullet":" 箇条書き");
        char *prompt=cb_take(&b);if(!prompt)return false;
        ExplainPlan ep={0};SemFocus empty={0};bool ok=explain_plan(&c->knowledge,&empty,prompt,&ep);free(prompt);
        if(!ok)return false;
        if(ep.handled){ok=explain_turn(c,&ep,input,reply,record);explain_free(&ep);return ok;}
        explain_free(&ep);
    }
    /* Unknown public topics can be composed from host-retrieved sources.
       Only the literal requested topic is sent, never session records. */
    if(c->web_enabled&&!sessionfact_private(&c->knowledge,&c->meaning,input,false)&&p->kind==R_EXPOSITION&&p->topic&&*p->topic&&p->missing&&!p->unsupported_constraint&&p->layout==R_PARAGRAPHS&&ground_public_scope(input)){
        ChatBuf query={0};cb_fmt(&query,p->english?"Explain %s":"%sについて説明して",p->topic);
        char *s=cb_take(&query);if(!s)return false;
        GroundQuestion g={0};bool ok=ground_question(s,&g);
        if(ok&&g.kind==GROUND_EXPLAIN){
            ok=grounded_turn(c,&g,s,reply,false);
            if(ok&&record)history_add(c,input,reply->text);
            ground_question_free(&g);free(s);return ok;
        }
        ground_question_free(&g);free(s);if(!ok)return false;
    }
    Work w={0};MdDecisionResult d={0};ChatBuf b={0};Evidence *e=coordinate(&w,"利用者要求","文書生成");
    char *candidate=NULL,ticket[65]={0};
    bool ok=e&&request_document(p,&candidate)&&document_evidence(e,input,p->source,candidate,ticket)&&decide(c,&w,&d);
    if(ok){
        reply->resolved=document_selected(&d,ticket);reply->decision_actions=d.actions;
        if(reply->resolved)cb_add(&b,candidate);
        else if(p->unsupported_constraint)cb_add(&b,p->english?"I cannot yet fulfill all of the requested output constraints.":"指定された出力条件をすべて満たす生成にはまだ対応していません。");
        else if(p->missing)cb_add(&b,p->english?"Please provide the source text or specific topic.":"処理対象となる文章または具体的な主題を提示してください。");
        else cb_add(&b,p->english?"I cannot yet generate that document from the available content.":"利用できる内容から要求された文書を生成できません。");
        reply->text=cb_take(&b);ok=reply->text!=NULL;
        if(ok&&record)history_add(c,input,reply->text);
    }else free(b.s);
    if(!ok)md_chat_reply_free(reply);
    free(candidate);work_free(&w);md_decision_result_free(&d);return ok;
}
/* All graph-derived response candidates are separately submitted to the
   repackaged decision actor. The graph has no independent authority to
   accept a result or register a claim as external truth. */
static bool meaning_render(MdChat *c,const MeaningAnswer *a,const char *input,ChatBuf *b,size_t *actions,bool *resolved){
    Work w={0};MdDecisionResult d={0};bool ok=true;
    if(!a->count)ok=coordinate(&w,"会話参照","意味関係の特定")!=NULL;
    for(size_t i=0;i<a->count&&ok;i++){
        char id[48];snprintf(id,sizeof(id),"会話意味構成%zu",i+1);
        Evidence *e=coordinate(&w,id,"会話内根拠からの応答");
        ok=e&&evidence_add(e,a->items[i].text,"利用者が会話中に提示した関係",a->items[i].document,"meaning-graph-v1");
    }
    if(ok)ok=decide(c,&w,&d);
    if(ok){
        *actions+=d.actions;*resolved=d.closed&&a->complete;
        if(!d.closed){
            ok=cb_add(b,a->english?(a->missing_en?a->missing_en:"The conversation does not establish that inference."):(a->missing_ja?a->missing_ja:"会話の内容だけでは、その推論を確定できません。"));
        }else for(size_t i=0;i<d.count&&ok;i++){
            if(i)ok=cb_add(b,"\n\n");
            if(ok&&d.items[i].kind==MD_DECISION_CONFIRMED&&d.items[i].value_count==1){
                ok=cb_add(b,d.items[i].values[0]);
                if(ok&&*resolved)ok=result_add(&c->pending_result,RESULT_ANALYSIS,"conversation","premise-bound analysis",d.items[i].values[0],a->items[i].document,true);
            }
            else{*resolved=false;ok=cb_add(b,a->english?"That relation is unresolved.":"その関係は未確定です。");}
        }
    }
    if(ok&&*resolved&&c->pending_result.n)c->pending_result.complete=true;
    (void)input;work_free(&w);md_decision_result_free(&d);return ok;
}
static bool meaning_turn(MdChat *c,MeaningAnswer *a,const char *input,MdChatReply *reply,bool record){
    ChatBuf b={0};bool ok=meaning_render(c,a,input,&b,&reply->decision_actions,&reply->resolved);
    if(ok){reply->text=cb_take(&b);ok=reply->text!=NULL;}
    else free(b.s);
    if(ok){c->conversation_used=true;if(record)history_add(c,input,reply->text);}
    else md_chat_reply_free(reply);
    return ok;
}
/* A checkable statement can receive a knowledge-grounded response rather
   than simply being echoed. Evidence still goes through the decision actor;
   user propositions are expected values, never admitted world facts. */
static bool local_ground_render(MdChat *c,const SemPlan *p,ChatBuf *b,size_t *actions,bool *resolved){
    Work w={0};MdDecisionResult d={0};bool ok=true;bool en=p->english;
    for(size_t i=0;i<p->count&&ok;i++){
        const SemFrame *f=&p->frames[i];ok=fact(&w,&c->knowledge,f->subject,f->relation,en);
    }
    if(ok)ok=decide(c,&w,&d);
    if(ok){
        *actions+=d.actions;*resolved=d.closed;
        for(size_t i=0;i<p->count&&ok;i++){
            const SemFrame *f=&p->frames[i];const MdDecisionItem *it=&d.items[i];
            if(i||b->n)cb_add(b,"\n");
            if(it->kind==MD_DECISION_CONFIRMED&&it->value_count==1){
                bool same=chat_equal(kb_alias(&c->knowledge,"entity",f->expected),kb_alias(&c->knowledge,"entity",it->values[0]));
                const char *subject=kb_label(&c->knowledge,"entity",f->subject,en),*relation=kb_label(&c->knowledge,"relation",f->relation,en);
                if(en){
                    if(!same)cb_fmt(b,"The recorded information differs from \"%s\". ",f->expected);
                    else cb_add(b,"That matches the recorded information. ");
                    cb_fmt(b,"The %s of %s is %s.",relation,subject,it->values[0]);
                }else{
                    if(!same)cb_fmt(b,"「%s」という記述は内蔵知識と一致しません。",f->expected);
                    else cb_add(b,"はい。内蔵知識の記述と一致します。");
                    cb_fmt(b,"%sの%sは%sです。",subject,relation,it->values[0]);
                }
                if(it->origin_count){cb_add(b,en?" Source: ":" 根拠: ");for(size_t j=0;j<it->origin_count;j++){if(j)cb_add(b,"; ");cb_add(b,it->origins[j]);}}
            }else{
                *resolved=false;cb_add(b,en?"The local evidence is missing or conflicting; I cannot verify that statement.":"内蔵根拠が不足または競合しているため、その発言は確定できません。");
            }
            ok=!b->failed;
        }
    }
    work_free(&w);md_decision_result_free(&d);return ok;
}
/* Confirm interpretation of the user's speech, not the truth of its contents.
   No conversational claim is inserted into factual memory or sent to WebRun. */
static bool conversation_turn_ex(MdChat *c,ConvPlan *p,const char *input,MdChatReply *reply,bool record,bool *derived){
    if(derived)*derived=false;
    Work w={0};MdDecisionResult d={0};ChatBuf b={0};bool ok=true,complete=!p->ambiguous;
    if(!p->count){
        Evidence *e=coordinate(&w,"利用者発話","応答行為");
        ok=e&&(p->ambiguous||evidence_add(e,conv_act_name(p->act),"利用者発話",input,"conversation-v1"));
    }
    for(size_t i=0;i<p->count&&ok;i++){
        char key[48];snprintf(key,sizeof(key),"発話命題%zu",i+1);
        Evidence *e=coordinate(&w,key,conv_act_name(p->act));const ConvFrame *f=&p->frames[i];
        ok=e&&evidence_add(e,conv_relation_name(f->relation),"利用者発話内の関係",f->document,"conversation-v1");
        if(f->relation==CV_TOPIC)complete=false;
    }
    if(p->contextual&&p->act==CV_CORRECT)complete=false;
    if(p->contextual&&p->act==CV_ASK_PRIORITY&&p->count&&p->frames[0].relation!=CV_PRIORITY&&p->frames[0].relation!=CV_SCOPE&&p->frames[0].relation!=CV_RESTATE)complete=false;
    if(p->contextual&&p->act==CV_ASK_REASON&&p->count&&p->frames[0].relation!=CV_REASON&&p->frames[0].relation!=CV_REASON_CHAIN&&p->frames[0].relation!=CV_CONDITION_APPLIED)complete=false;
    if(ok)ok=decide(c,&w,&d);
    MeaningAnswer inferred={0};SemPlan local={0};Knowledge observed={0};size_t extra=0;bool inferred_resolved=false,local_resolved=true,property=false;
    if(ok&&d.closed&&complete)ok=infer_continue(&c->knowledge,&c->meaning,p,&inferred);
    if(ok&&d.closed&&complete&&!inferred.handled)ok=categorical_continue(&c->knowledge,&c->meaning,p,&inferred);
    if(ok&&d.closed&&complete&&!inferred.handled)ok=meaning_continue(&c->meaning,p,&inferred);
    if(ok&&d.closed&&complete&&!inferred.handled)ok=ground_local(&c->knowledge,p,&local);
    if(ok&&d.closed&&complete&&!inferred.handled&&!local.handled)ok=discussion_continue(&c->knowledge,&c->meaning,p,&inferred);
    if(ok){
        if(inferred.handled)ok=meaning_render(c,&inferred,input,&b,&extra,&inferred_resolved);
        else{
            if(d.closed&&complete&&!local.handled&&!p->contextual&&p->act==CV_RESPOND&&p->count==1&&p->frames[0].relation==CV_REPORT)
                property=passage_fact(&c->knowledge,&observed,input)&&observed.count==1;
            if(property){
                const Fact *f=&observed.facts[0];
                ok=cb_fmt(&b,p->english?"Understood. You have stated that %s / %s is %s. I will use it as a stated value in this conversation.":"%sの%sは%sということですね。この会話で提示された値として扱います。",kb_label(&c->knowledge,"entity",f->subject,p->english),kb_label(&c->knowledge,"relation",f->relation,p->english),f->value);
            }else if(!local.handled||local.count!=p->count)ok=conv_render(&b,p,&d);
            if(ok&&local.handled)ok=local_ground_render(c,&local,&b,&extra,&local_resolved);
        }
    }
    if(ok){
        reply->text=cb_take(&b);reply->resolved=d.closed&&complete&&(!inferred.handled||inferred_resolved)&&local_resolved;reply->decision_actions=d.actions+extra;
        ok=reply->text!=NULL;
        if(ok&&d.closed&&!p->ambiguous){
            if(p->act==CV_STOP||p->act==CV_SWITCH||p->act==CV_CORRECT){
                c->events.focus_valid=false;
                for(size_t i=c->events.count;i>0;i--){
                    EventFrame *f=&c->events.frames[i-1];bool prior=p->act!=CV_CORRECT||(c->last_input&&chat_contains(c->last_input,f->document));
                    if(openverb_is(f->predicate)&&prior){event_frame_free(f);memmove(f,f+1,(c->events.count-i)*sizeof(*f));c->events.count--;}
                }
            }
            if(p->act==CV_CORRECT&&!p->contextual){
                for(size_t i=0;i<p->count&&ok;i++)if(p->frames[i].relation==CV_REPORT){
                    EventFrame f={0};
                    if(event_parse(&c->knowledge,p->frames[i].left,&f)&&f.ask==-2&&openverb_is(f.predicate)){
                        ok=chat_text(&f.document,input)&&event_store(&c->events,&f);
                    }
                    event_frame_free(&f);
                }
            }
            if(ok)ok=conv_context_set(&c->conversation,p)&&meaning_accept(&c->meaning,p,input);
        }
        if(ok){c->conversation_used=true;
            if(!p->contextual||p->act==CV_STOP||p->act==CV_SWITCH){sem_focus_free(&c->focus);free(c->last_topic);c->last_topic=NULL;free(c->last_relation);c->last_relation=NULL;}
            if(property){const Fact *f=&observed.facts[0];const char *subjects[]={f->subject};sem_focus_set(&c->focus,subjects,1,f->relation);}
            if(record)history_add(c,input,reply->text);
        }
    }else free(b.s);
    if(!ok)md_chat_reply_free(reply);
    if(derived)*derived=inferred.handled||local.handled||property;
    meaning_answer_free(&inferred);sem_plan_free(&local);kb_close(&observed);work_free(&w);md_decision_result_free(&d);return ok;
}
static bool conversation_turn(MdChat*c,ConvPlan*p,const char*input,MdChatReply*reply,bool record){
    return conversation_turn_ex(c,p,input,reply,record,NULL);
}
/* Literal edits are evaluated by the same decision actor as generation.
 * The committed document remains unchanged on failure or ambiguity. */
static bool revision_turn(MdChat *c,const char *input,MdChatReply *reply,bool record){
    Work w={0};MdDecisionResult d={0};bool handled=false,previous=false;const char *failure=NULL,*source=NULL;char *candidate=NULL,*observation=NULL,ticket[65]={0};
    RevisionScope scope=revision_scope(input,&previous);
    const FormSnapshot *saved=previous?&c->answer_form:content_material_form(c->document_material);
    const char *draft=c->last_document,*answer=c->answer_form.base;
    char *show_answer=NULL;
    if(scope==REV_SHOW&&previous&&saved&&saved->base){
        bool pass=false;char *obs=NULL;
        bool realized=contract_realize(&saved->format,saved->base,&show_answer,&pass,&obs);free(obs);
        if(!realized){free(show_answer);return false;}
        if(pass)answer=show_answer;else{free(show_answer);show_answer=NULL;answer=NULL;}
    }
    if(scope!=REV_SHOW&&!previous&&saved&&saved->base)draft=saved->base;
    Evidence *e=coordinate(&w,"利用者要求","文書変更候補");
    bool ok=e&&scope!=REV_NONE&&revision_document(input,draft,answer,&handled,&failure,&candidate,&source)&&handled;
    if(ok&&candidate&&scope==REV_LITERAL&&saved&&saved->base){
        char *realized=NULL;bool fulfilled=false;
        ok=form_snapshot_set(&c->pending_form,candidate,&saved->format)&&contract_realize(&saved->format,candidate,&realized,&fulfilled,&observation);
        if(ok&&fulfilled&&!previous&&!strcmp(source,candidate))ok=content_material_clone(c->document_material,&c->pending_material);
        free(candidate);candidate=realized;
        if(ok&&!fulfilled){free(candidate);candidate=NULL;failure="constraint";}
    }
    if(ok&&candidate&&scope==REV_SHOW){c->pending_form_document=!previous;if(saved&&saved->base)ok=form_snapshot_set(&c->pending_form,saved->base,&saved->format);if(ok)ok=writer_state_clone(previous?c->answer_writer:content_material_writer(c->document_material),&c->pending_writer);if(ok&&previous)ok=result_copy(&c->pending_result,&c->answer_form_result);}
    ok=ok&&document_evidence(e,input,source,candidate,ticket)&&decide(c,&w,&d);
    if(ok){
        reply->decision_actions=d.actions;reply->resolved=document_selected(&d,ticket);bool en=chat_is_english(input);const char *message=NULL;
        if(reply->resolved){message=candidate;c->document_candidate=scope!=REV_SHOW;c->document_update_selected=c->document_candidate&&!previous;}
        else if(failure&&!strcmp(failure,"no-document"))message=tr(en,"対象の文書がまだありません。","There is no document to revise yet.");
        else if(failure&&!strcmp(failure,"missing"))message=tr(en,"変更対象の文字列が見つかりません。文書は変更していません。","The target text was not found. The document is unchanged.");
        else if(failure&&!strcmp(failure,"ambiguous"))message=tr(en,"変更対象が複数あります。「すべて」を指定するか対象を特定してください。文書は変更していません。","The target occurs more than once. Specify all occurrences or a unique target. The document is unchanged.");
        else if(failure&&!strcmp(failure,"size"))message=tr(en,"変更後の文書が空になるか上限を超えます。文書は変更していません。","The edited document would be empty or exceed its limit. The document is unchanged.");
        else if(failure&&!strcmp(failure,"constraint"))message=tr(en,"変更後の内容が保持中の出力条件を満たしません。文書は変更していません。","The edited content violates the retained output constraints. The document is unchanged.");
        else message=tr(en,"修正操作を完全に解釈できません。文書は変更していません。","I could not interpret all edit operations. The document is unchanged.");
        if(!reply->resolved&&observation){ChatBuf b={0};cb_add(&b,message);cb_fmt(&b," %s",observation);reply->text=cb_take(&b);}
        else reply->text=chat_dup(message);
        ok=reply->text!=NULL;if(ok&&record)history_add(c,input,reply->text);
    }
    free(show_answer);free(candidate);free(observation);work_free(&w);md_decision_result_free(&d);if(!ok)md_chat_reply_free(reply);return ok;
}
/* Compose from supplied content and submit the whole candidate's identity
 * instead of forcing a potentially long document into scalar evidence. */
static bool draft_turn(MdChat *c,const char *input,MdChatReply *reply,bool record,bool source_only,bool *handled){
    char *candidate=NULL;const char *source=NULL;
    bool ok=compose_candidate(input,c->last_answer,source_only,handled,&candidate,&source);
    if(ok&&*handled){
        Work w={0};MdDecisionResult d={0};char ticket[65]={0};
        Evidence *e=coordinate(&w,"利用者要求","文面構成");
        ok=e&&document_evidence(e,input,source,candidate,ticket)&&decide(c,&w,&d);
        if(ok){
            reply->decision_actions=d.actions;reply->resolved=document_selected(&d,ticket);
            if(reply->resolved){reply->text=candidate;candidate=NULL;c->document_candidate=true;}
            else reply->text=chat_dup(tr(chat_is_english(input),"文面に含める内容や目的を教えてください。","Please provide the content or purpose of the draft."));
            ok=reply->text!=NULL;if(ok&&record)history_add(c,input,reply->text);
        }
        work_free(&w);md_decision_result_free(&d);
    }
    free(candidate);if(!ok)md_chat_reply_free(reply);return ok;
}
static bool turn_one(MdChat *c,const char *input,MdChatReply *reply,bool record){
    if(!reply)return false;
    *reply=(MdChatReply){0};if(!c||!input||!*input||strlen(input)>CHAT_TEXT_MAX||!chat_utf8(input))return false;
    if(revision_recognize(input))return revision_turn(c,input,reply,record);
    Work translation={0};MdDecisionResult td={0};bool handled=false;
    Evidence *te=coordinate(&translation,"原文","意味座標の対訳");
    bool trans_ok=te&&sem_translate(&c->knowledge,&c->focus,input,&handled,te);
    if(handled&&trans_ok){
        trans_ok=decide(c,&translation,&td);
        if(trans_ok){ChatBuf tb={0};trans_ok=render(&tb,&c->knowledge,&translation,&td,false,false);
            if(!td.closed)cb_add(&tb,"\n対応する語彙または質問文構造が不足しています。");
            reply->text=cb_take(&tb);reply->resolved=td.closed;reply->decision_actions=td.actions;trans_ok=trans_ok&&reply->text!=NULL;
            if(trans_ok&&record)history_add(c,input,reply->text);
        }
    }
    work_free(&translation);md_decision_result_free(&td);
    if(!trans_ok){md_chat_reply_free(reply);return false;}
    if(handled)return true;
    Work story={0};MdDecisionResult sd={0};bool unsupported_story=false;
    Evidence *se=coordinate(&story,"利用者要求","創作の状態計画");
    bool story_ok=se&&scene_text(&c->knowledge,input,&handled,&unsupported_story,se);
    if(story_ok&&!handled)story_ok=narrative_text(&c->knowledge,input,&handled,&unsupported_story,se);
    if(handled&&story_ok){
        story_ok=decide(c,&story,&sd);
        if(story_ok){ChatBuf sb={0};
            if(sd.closed&&sd.items[0].value_count)cb_add(&sb,sd.items[0].values[0]);
            else if(unsupported_story)cb_add(&sb,chat_is_english(input)?"That story's goal or output constraints are not yet fully supported.":"指定の創作目的または出力条件にはまだ完全対応していません。");
            else cb_add(&sb,chat_is_english(input)?"Please specify a story protagonist or theme.":"物語の主人公または主題を指定してください。");
            reply->text=cb_take(&sb);reply->resolved=sd.closed;reply->decision_actions=sd.actions;story_ok=reply->text!=NULL;
            if(story_ok&&reply->resolved)c->document_candidate=true;
            if(story_ok&&record)history_add(c,input,reply->text);
        }
    }
    work_free(&story);md_decision_result_free(&sd);
    if(!story_ok){md_chat_reply_free(reply);return false;}
    if(handled)return true;
    if(!draft_turn(c,input,reply,record,false,&handled))return false;
    if(handled)return true;
    EventPlan continuation={0};
    if(!event_followup(&c->events,input,&continuation))return false;
    if(continuation.handled){bool ok=event_turn(c,&continuation,input,reply,record);event_plan_free(&continuation);return ok;}
    PassageTask session={0};SemPlan session_plan={0};
    if(!sessionfact_plan(&c->knowledge,&c->meaning,&c->focus,input,&session,&session_plan))return false;
    if(session.handled){
        bool ok=semantic_turn(c,&session_plan,input,reply,&session,record);
        sem_plan_free(&session_plan);passage_free(&session);return ok;
    }
    sem_plan_free(&session_plan);passage_free(&session);
    /* A single explicit possessive/categorical property assertion is a
       statement, even if its value contains numeric units or slashes.
       Reuse the conversation acceptance path, not factual-memory writes. */
    if(!strpbrk(input,"?\r\n:\"")&&!chat_contains(input,"？")&&!chat_contains(input,"：")&&!chat_contains(input,"「")){
        Knowledge observed={0};
        if(passage_fact(&c->knowledge,&observed,input)&&observed.count==1){
            ConvPlan stated={0};bool ok=conv_parse(&c->knowledge,input,&c->conversation,&stated);
            bool direct=ok&&stated.handled&&!stated.ambiguous&&stated.count==1&&stated.act==CV_RESPOND&&stated.frames[0].relation==CV_REPORT;
            kb_close(&observed);
            if(direct){ok=conversation_turn(c,&stated,input,reply,record);conv_free(&stated);return ok;}
            conv_free(&stated);if(!ok)return false;
        }else kb_close(&observed);
    }
    MeaningAnswer discussion={0};
    if(!categorical_query(&c->knowledge,&c->meaning,input,&discussion))return false;
    if(!discussion.handled&&!infer_query(&c->knowledge,&c->meaning,input,&discussion))return false;
    if(!discussion.handled&&!meaning_query(&c->meaning,input,&discussion))return false;
    if(!discussion.handled&&!deliberate_query(&c->knowledge,&c->meaning,input,&discussion))return false;
    if(!discussion.handled&&!goalplan_query(&c->knowledge,&c->meaning,input,&discussion))return false;
    if(!discussion.handled&&!discussion_query(&c->knowledge,&c->meaning,input,&discussion))return false;
    if(discussion.handled){bool ok=meaning_turn(c,&discussion,input,reply,record);meaning_answer_free(&discussion);return ok;}
    meaning_answer_free(&discussion);
    RequestPlan requested={0};
    if(!request_parse(&c->knowledge,input,&requested))return false;
    if(requested.handled){bool ok=request_turn(c,&requested,input,reply,record);if(ok&&reply->resolved)c->document_candidate=true;request_free(&requested);return ok;}
    request_free(&requested);
    PassageTask passage={0};
    if(!passage_parse(&c->knowledge,input,&passage))return false;
    if(passage.handled){
        SemPlan plan={0};bool ok=true;
        if(passage.question&&*passage.question)ok=sem_parse(&c->knowledge,passage.question,&c->focus,&plan);
        if(ok){if(!plan.handled){plan.handled=true;plan.ambiguous=true;}ok=semantic_turn(c,&plan,input,reply,&passage,record);}
        sem_plan_free(&plan);passage_free(&passage);return ok;
    }
    passage_free(&passage);
    ChatQuery q={0};if(!language_parse(&c->knowledge,input,c->last_topic,c->last_relation,&q))return false;
    if(q.intent==CHAT_SEARCH&&c->web_enabled){
        bool event=false;
        if(!doc_question_event(&c->knowledge,q.text,&event)){query_free(&q);return false;}
        if(event){bool ok=public_clause_turn(c,q.text,input,reply,record);query_free(&q);return ok;}
    }
    bool payload=q.intent==CHAT_REMEMBER||q.intent==CHAT_FORGET||q.intent==CHAT_SUMMARIZE||q.intent==CHAT_SEARCH||q.intent==CHAT_RECALL||q.intent==CHAT_SOCIAL;
    if(!payload){
        RelTask rt={0};
        if(!relation_parse(&c->knowledge,input,&c->relation_context,&rt)){query_free(&q);return false;}
        if(rt.handled){bool ok=relation_turn(c,&rt,input,reply,record);
            if(ok&&rt.valid&&!rt.exhausted){relation_free(&c->relation_context);logic_free(&c->premise_context);c->relation_context=rt;rt=(RelTask){0};}
            else if(ok&&!rt.continuation){relation_free(&c->relation_context);logic_free(&c->premise_context);}
            relation_free(&rt);query_free(&q);return ok;}
        relation_free(&rt);
        LogicTask task={0};if(!logic_parse(&c->knowledge,input,&c->premise_context,&task)){query_free(&q);return false;}
        if(task.handled){bool ok=logic_turn(c,&task,input,reply,record);
            if(ok&&task.valid){logic_free(&c->premise_context);relation_free(&c->relation_context);c->premise_context=task;task=(LogicTask){0};}
            logic_free(&task);query_free(&q);return ok;}
        logic_free(&task);
        ConvPlan conversation={0};bool candidate=q.intent==CHAT_FACT||q.intent==CHAT_CLARIFY||q.intent==CHAT_COMPARE;
        if(candidate&&!conv_parse(&c->knowledge,input,&c->conversation,&conversation)){query_free(&q);return false;}
        if(conversation.handled&&conversation.count==1&&conversation.act==CV_RESPOND&&conversation.frames[0].relation==CV_TOPIC&&q.subject&&kb_relation(&c->knowledge,input))conv_free(&conversation);
        bool direct=conversation.handled&&conversation.act!=CV_RESPOND;
        for(size_t i=0;i<conversation.count;i++)if(conversation.frames[i].relation!=CV_REPORT&&conversation.frames[i].relation!=CV_TOPIC)direct=true;
        if(direct){bool ok=conversation_turn(c,&conversation,input,reply,record);conv_free(&conversation);query_free(&q);return ok;}
        EventPlan event={0};
        if(!event_plan(&c->knowledge,input,&c->events,&event)){conv_free(&conversation);query_free(&q);return false;}
        /* Explicit local discourse has priority. Unrelated local events
           must not prevent an independently scoped public event query. */
        if(candidate&&public_event_scope(c,input)){
            bool live_event=false;
            if(!doc_question_event(&c->knowledge,input,&live_event)){event_plan_free(&event);conv_free(&conversation);query_free(&q);return false;}
            if(live_event){bool ok=public_clause_turn(c,input,input,reply,record);event_plan_free(&event);conv_free(&conversation);query_free(&q);return ok;}
        }
        if(event.handled){
            bool ok=event_turn(c,&event,input,reply,record&&!conversation.handled);
            if(ok&&conversation.handled){
                /* A newly bound open event has its own useful role-based
                   response. Still register the discourse, but do not replace
                   the event answer with an unrecognized-topic echo. */
                bool open_only=event.count>0&&!event.ambiguous;
                for(size_t i=0;i<event.count;i++)open_only&=event.frames[i].ask==-2&&openverb_is(event.frames[i].predicate);
                if(open_only){
                    MdChatReply context={0};bool substantive=false;
                    ok=conversation_turn_ex(c,&conversation,input,&context,false,&substantive);
                    /* An actual reasoning result or contradiction takes
                       precedence over an isolated event acknowledgment. */
                    if(ok&&substantive){
                        size_t actions=reply->decision_actions;md_chat_reply_free(reply);
                        *reply=context;context=(MdChatReply){0};reply->decision_actions+=actions;
                    }else if(ok)reply->decision_actions+=context.decision_actions;
                    if(ok&&record)history_add(c,input,reply->text);
                    md_chat_reply_free(&context);
                }else{
                    size_t actions=reply->decision_actions;md_chat_reply_free(reply);
                    ok=conversation_turn(c,&conversation,input,reply,record);if(ok)reply->decision_actions+=actions;
                }
            }
            event_plan_free(&event);conv_free(&conversation);query_free(&q);return ok;
        }
        event_plan_free(&event);
        if(conversation.handled){bool ok=conversation_turn(c,&conversation,input,reply,record);conv_free(&conversation);query_free(&q);return ok;}
        conv_free(&conversation);
    }
    if(q.intent==CHAT_FACT||q.intent==CHAT_CLARIFY||q.intent==CHAT_COMPARE){
        ExplainPlan ep={0};if(!explain_plan(&c->knowledge,&c->focus,input,&ep)){query_free(&q);return false;}
        if(ep.handled){bool ok=explain_turn(c,&ep,input,reply,record);explain_free(&ep);query_free(&q);return ok;}
        explain_free(&ep);
    }
    if(c->web_enabled&&(q.intent==CHAT_FACT||q.intent==CHAT_CLARIFY)&&public_question(input)&&!sessionfact_private(&c->knowledge,&c->meaning,input,false)){
        GroundQuestion ground={0};if(!ground_question(input,&ground)){query_free(&q);return false;}
        if(ground.kind!=GROUND_NONE){bool ok=grounded_turn(c,&ground,input,reply,record);ground_question_free(&ground);query_free(&q);return ok;}
        ground_question_free(&ground);
    }
    if(q.intent==CHAT_FACT||q.intent==CHAT_CLARIFY){
        SemPlan plan={0};if(!sem_parse(&c->knowledge,input,&c->focus,&plan)){query_free(&q);return false;}
        if(plan.handled){bool ok=semantic_turn(c,&plan,input,reply,NULL,record);sem_plan_free(&plan);query_free(&q);return ok;}
        sem_plan_free(&plan);
    }
    Work w={0};MdDecisionResult d={0};ChatBuf b={0};bool ok=true,en=q.english,fresh_unresolved=false;Evidence *e=NULL;size_t web_actions=0;ChatBuf supp={0};
    switch(q.intent){
    case CHAT_FACT:
        ok=fact_mode(&w,&c->knowledge,q.subject,q.relation,en,q.lexical_definition);
        if(ok&&q.other&&!chat_equal(q.subject,q.other))ok=fact_mode(&w,&c->knowledge,q.other,q.relation,en,q.lexical_definition);
        if(ok&&q.subject&&chat_contains(input,q.subject))ok=retrieve_missing(c,&w,input,en,&supp,&web_actions,&fresh_unresolved);
        break;
    case CHAT_COMPARE:ok=compare_work(c,&w,&q);if(ok&&q.subject&&q.other&&chat_contains(input,q.subject)&&chat_contains(input,q.other))ok=retrieve_missing(c,&w,input,en,&supp,&web_actions,&fresh_unresolved);break;
    case CHAT_CALCULATE:e=coordinate(&w,"数式","計算結果");ok=e!=NULL;if(e)calculation(q.text,e);break;
    case CHAT_SUMMARIZE:e=coordinate(&w,"原文","要点抽出");ok=e!=NULL;if(e)summarize(*q.text?q.text:c->last_answer,e);break;
    case CHAT_PROVE:
        e=coordinate(&w,q.subject,"分類証明");ok=e&&kb_is_a(&c->knowledge,q.subject,q.other,e);
        if(ok&&!e->n&&q.lexical_class){
            LexClassResult result;ChatBuf proof={0};ok=lexicon_classify(c->knowledge.lexicon,q.subject,q.other,&result,&proof);
            if(ok&&result==LEX_CONFIRMED&&proof.s)ok=evidence_add(e,proof.s,"WordNet lexical taxonomy (not individual entity identity)",proof.s,"lexicon-v1");
            free(proof.s);
        }break;
    case CHAT_SEARCH:ok=search_work(c,&w,q.text,en,&b);break;
    case CHAT_RECALL:e=coordinate(&w,"対話履歴","直前の質問");ok=e!=NULL;if(e&&c->last_input)ok=evidence_add(e,c->last_input,"対話履歴",c->last_input,"session-v1");break;
    case CHAT_REMEMBER:case CHAT_FORGET:ok=remember_turn(&q,input,&w);break;
    case CHAT_SOCIAL:e=coordinate(&w,"対話","応答形式");ok=e&&evidence_add(e,"応答","入力の対話行為",input,"language-v1");break;
    case CHAT_CLARIFY:e=coordinate(&w,"利用者要求","対象の特定");ok=e!=NULL;break;
    }
    if(ok)ok=decide(c,&w,&d);
    if(ok){
        reply->decision_actions=d.actions+web_actions;reply->resolved=d.closed&&!fresh_unresolved&&!(q.intent==CHAT_SEARCH&&c->web_enabled&&(!c->web_sources));
        bool confirmed=d.items[0].kind==MD_DECISION_CONFIRMED;
        if((q.intent==CHAT_REMEMBER||q.intent==CHAT_FORGET)&&confirmed&&d.closed){
            if(q.intent==CHAT_REMEMBER){
                if(kb_remember(&c->knowledge,q.subject,q.relation,q.value))cb_fmt(&b,"%s: %s / %s = %s",tr(en,"記憶しました","Remembered"),q.subject,q.relation,q.value);
                else{reply->resolved=false;cb_add(&b,tr(en,"記憶の保存に失敗しました。","Could not save memory."));}
            }else{
                size_t removed=0;if(kb_forget(&c->knowledge,q.subject,chat_equal(q.relation,"定義")?NULL:q.relation,&removed))cb_fmt(&b,"%s: %zu",tr(en,"削除した記憶の件数","Memories removed"),removed);
                else{reply->resolved=false;cb_add(&b,tr(en,"削除に失敗しました。","Could not delete memory."));}
            }
        }else if(q.intent==CHAT_SOCIAL&&confirmed){cb_add(&b,(chat_contains(input,"ありがとう")||chat_contains(input,"thank"))?tr(en,"どういたしまして。","You're welcome."):tr(en,"こんにちは。質問や相談をどうぞ。","Hello. How can I help?"));}
        else if(q.intent==CHAT_CLARIFY){cb_add(&b,tr(en,"対象と知りたいことをもう少し具体的に教えてください。","Please specify the subject and what you'd like to know."));}
        else{
            ok=render(&b,&c->knowledge,&w,&d,en,q.intent==CHAT_COMPARE||q.intent==CHAT_SEARCH||w.n>1);
            if(q.intent==CHAT_COMPARE&&d.count>=4){
                for(size_t i=2;i+1<d.count;i+=2){
                    const MdDecisionItem *a=&d.items[i],*z=&d.items[i+1];if(a->kind==MD_DECISION_CONFIRMED&&z->kind==MD_DECISION_CONFIRMED&&a->value_count&&z->value_count){
                        cb_fmt(&b,"\n%s: %s",kb_label(&c->knowledge,"relation",w.relations[i],en),chat_equal(a->values[0],z->values[0])?tr(en,"同じ","same"):tr(en,"異なる","different"));
                    }
                }
            }
            if(q.intent==CHAT_PROVE&&confirmed){
                bool neg=chat_contains(input,"ではない")||chat_contains(input,"でない")||chat_contains(input,"ではありません")||chat_contains(input," not ");
                cb_add(&b,neg?tr(en,"\nこの肯定分類の根拠は提示された否定命題とは一致しません。","\nThis positive classification does not match the proposed negation."):tr(en,"\n以上の分類関係から成立します。","\nThe classification follows from this chain."));
            }
        }
    }
    if(ok&&reply->resolved&&!supp.n&&(q.intent==CHAT_CALCULATE||q.intent==CHAT_FACT))ok=capture_results(c,&w,&d,q.intent==CHAT_CALCULATE?RESULT_CALC:RESULT_FACT,en,false);
    if(ok&&supp.s)ok=cb_add(&b,supp.s);
    free(supp.s);
    if(ok){reply->text=cb_take(&b);ok=reply->text!=NULL;}
    else free(b.s);
    if(ok){
        if(q.subject&&(q.intent==CHAT_FACT||q.intent==CHAT_PROVE||q.intent==CHAT_COMPARE)){
            const char *subjects[]={q.subject,q.other};
            sem_focus_set(&c->focus,subjects,q.other&&q.intent!=CHAT_PROVE?2:1,q.relation);
            chat_text(&c->last_topic,q.subject);chat_text(&c->last_relation,q.relation);
        }
        if(record)history_add(c,input,reply->text);
    }else md_chat_reply_free(reply);
    work_free(&w);md_decision_result_free(&d);query_free(&q);return ok;
}

static bool independent_question(const char *s){
    const char *const references[]={"it","its","they","their","this","that","these","those","former","latter","both","same"};
    const char *const japanese[]={"それ","その","これ","この","あれ","あの","前者","後者","両者","同じ","先ほど","直前"};
    for(size_t i=0;i<sizeof(references)/sizeof(*references);i++)if(chat_ascii_word_match(s,references[i]))return false;
    for(size_t i=0;i<sizeof(japanese)/sizeof(*japanese);i++)if(chat_contains(s,japanese[i]))return false;
    return true;
}
static bool chat_turn_core(MdChat *c,const char *input,MdChatReply *reply){
    if(!reply)return false;
    *reply=(MdChatReply){0};if(!c||!input||!*input||strlen(input)>CHAT_TEXT_MAX||!chat_utf8(input))return false;
    char *clauses[SEM_MAX]={0};size_t n=lang_sentences(input,clauses,SEM_MAX);
    bool split=n>1,mixed=false,independent=true,definitions=true;ChatIntent first=CHAT_FACT;
    /* Only independent interrogatives may split. A passage, translation,
       premise, quotation, or explicit command remains one input. */
    if(chat_contains(input,":")||chat_contains(input,"：")||chat_contains(input,"「")||chat_contains(input,"『")||chat_contains(input,"\""))split=false;
    for(size_t i=0;i<n&&split;i++){
        size_t len=strlen(clauses[i]);bool q=len&&(clauses[i][len-1]=='?'||(len>=3&&!strcmp(clauses[i]+len-3,"？")));
        ChatQuery cq={0};
        if(!q||!language_parse(&c->knowledge,clauses[i],c->last_topic,c->last_relation,&cq)){split=false;query_free(&cq);break;}
        if(cq.intent!=CHAT_FACT&&cq.intent!=CHAT_COMPARE&&cq.intent!=CHAT_CALCULATE&&cq.intent!=CHAT_PROVE&&cq.intent!=CHAT_CLARIFY)split=false;
        independent&=independent_question(clauses[i]);
        definitions&=cq.intent==CHAT_FACT&&cq.relation&&chat_equal(cq.relation,"定義");
        if(i==0)first=cq.intent;else if(cq.intent!=first)mixed=true;
        query_free(&cq);
    }
    bool separate=split&&mixed&&independent;
    if(split&&!mixed&&independent){
        /* Keep the joint semantic path, including its multi-object
           references, when it represents every question. Otherwise use
           independent ordinary turns before any retrieval or state change. */
        SemPlan joint={0};
        bool ok=sem_parse(&c->knowledge,input,&c->focus,&joint);
        if(!ok){for(size_t i=0;i<n;i++)free(clauses[i]);return false;}
        separate=definitions||first==CHAT_CALCULATE||first==CHAT_COMPARE||!joint.handled||joint.ambiguous||joint.count<n;
        sem_plan_free(&joint);
    }
    if(!separate){for(size_t i=0;i<n;i++)free(clauses[i]);return turn_one(c,input,reply,true);}
    ChatBuf b={0};bool ok=true,resolved=true;size_t actions=0;
    char *subjects[SEM_MAX]={0},*relation=NULL;size_t subject_count=0;
    bool collect=!mixed&&(first==CHAT_FACT||first==CHAT_CLARIFY),homogeneous=true;
    ResultSet combined={.complete=true};
    for(size_t i=0;i<n&&ok;i++){
        result_free(&c->pending_result);
        MdChatReply part={0};ok=turn_one(c,clauses[i],&part,false);
        if(ok){
            if(i)cb_add(&b,"\n\n");
            cb_fmt(&b,"%s\n%s",clauses[i],part.text);resolved&=part.resolved;actions+=part.decision_actions;
            if(!part.resolved)combined.complete=false;
            if(ok)ok=result_append_closed(&combined,&c->pending_result);
            if(collect&&part.resolved&&c->focus.count){
                if(i==0&&c->focus.relation){relation=chat_dup(c->focus.relation);if(!relation)ok=false;}
                else if(!relation||!c->focus.relation||!chat_equal(relation,c->focus.relation))homogeneous=false;
                for(size_t j=0;j<c->focus.count&&ok;j++){
                    bool seen=false;for(size_t k=0;k<subject_count;k++)if(chat_equal(subjects[k],c->focus.subjects[j]))seen=true;
                    if(seen)continue;
                    if(subject_count==SEM_MAX){collect=false;break;}
                    subjects[subject_count]=chat_dup(c->focus.subjects[j]);if(!subjects[subject_count])ok=false;else subject_count++;
                }
            }else if(collect)collect=false;
        }
        md_chat_reply_free(&part);
    }
    for(size_t i=0;i<n;i++)free(clauses[i]);
    if(ok&&collect&&subject_count){const char *focus[SEM_MAX]={0};for(size_t i=0;i<subject_count;i++)focus[i]=subjects[i];
        sem_focus_set(&c->focus,focus,subject_count,homogeneous?relation:NULL);
        ok=chat_text(&c->last_topic,focus[0])&&chat_text(&c->last_relation,homogeneous&&relation?relation:"定義");
    }
    for(size_t i=0;i<subject_count;i++)free(subjects[i]);
    free(relation);
    if(ok){reply->text=cb_take(&b);ok=reply->text!=NULL;reply->resolved=resolved;reply->decision_actions=actions;}
    else free(b.s);
    result_free(&c->pending_result);
    if(ok&&resolved&&combined.complete){c->pending_result=combined;combined=(ResultSet){0};}
    result_free(&combined);
    if(ok)history_add(c,input,reply->text);else md_chat_reply_free(reply);
    return ok;
}

/* Scoped document interaction: the source is immutable until another
 * explicit reference registration or clear command. Do not consult the
 * global knowledge base or WebRun for reference-only questions. */
static bool scoped_read_answer(MdChat *c,const char *input,const char *question,ReferenceDoc *doc,ReadIndex *index,EventGraph *events,MdChatReply *reply,bool record,const char *legacy_rejected);
/* Registry transitions, unlike content answers, cannot replace the user's
 * previous accepted answer. Prepare all allocations and bind the selected
 * revision and exact source hashes before adopting a state change. */
static bool named_reference_turn(MdChat *c,const char *input,const NamedReferenceRequest *r,MdChatReply *reply){
    ReferenceStore *s=&c->references;ReferenceState *current=reference_current(s);
    ReferenceName *name=reference_name(s,r->name),*dest=NULL;
    ReferenceVersion *v=reference_version(name,r->revision);
    ReferenceState *target=v?v->state:NULL,*next=NULL;const char *body=NULL;
    bool valid=r->valid,ok=true,move=false,insert=false,idempotent=false;
    size_t revision=0;ChatBuf proof={0},candidate={0};char digest[65]={0},ticket[65]={0};
    const char *failure=tr(r->english,"指定した参照資料・版・操作を確認できません。","The specified reference, version or operation could not be established.");
    if(valid&&r->kind==NR_ASK&&target){
        return scoped_read_answer(c,input,r->payload,&target->doc,&target->index,&target->events,reply,true,NULL);
    }
    if(valid)switch(r->kind){
        case NR_SET:case NR_UPDATE:
            valid=r->kind!=NR_UPDATE||(name&&name->count);body=r->payload;break;
        case NR_RESTORE:valid=target!=NULL;if(valid)body=target->doc.text;break;
        case NR_SAVE:
            valid=current->doc.text!=NULL;
            if(valid){
                if(name)for(size_t i=0;i<name->count;i++)if(name->versions[i].state==current){idempotent=true;revision=name->versions[i].revision;}
                if(!idempotent){body=current->doc.text;move=current==&s->working;}
            }break;
        case NR_SELECT:case NR_SHOW:valid=target!=NULL;break;
        case NR_DELETE:valid=name&&name->count&&(!r->revision||target);break;
        case NR_WORKING:valid=s->working.doc.text!=NULL;break;
        case NR_LIST:break;
        default:valid=false;break;
    }
    if(valid&&body){
        dest=reference_destination(s,r->name,body);valid=dest!=NULL;
        if(!valid)failure=tr(r->english,"参照資料の保持上限に達しました。既存の資料は変更していません。","Saved reference capacity reached; existing references are unchanged.");
        if(valid){
            revision=dest->next?dest->next:1;
            next=calloc(1,sizeof *next);ok=next!=NULL;
            if(ok&&!move){char *trimmed=chat_trim(body);ok=trimmed!=NULL;valid=ok&&*trimmed;free(trimmed);if(ok&&valid)ok=reference_state_build(&c->knowledge,body,next);}
            insert=ok&&valid;
        }
    }
    if(ok&&valid){
        if(insert||idempotent)ok=cb_fmt(&candidate,tr(r->english,"参照資料「%s」第%zu版を保持しました。","Reference \"%s\" version %zu retained."),r->name,revision);
        else if(r->kind==NR_SELECT)ok=cb_fmt(&candidate,tr(r->english,"参照資料「%s」第%zu版を選択しました。","Reference \"%s\" version %zu selected."),r->name,v->revision);
        else if(r->kind==NR_WORKING)ok=cb_add(&candidate,tr(r->english,"作業用参照資料を選択しました。","Working reference selected."));
        else if(r->kind==NR_SHOW)ok=cb_add(&candidate,target->doc.text);
        else if(r->kind==NR_DELETE)ok=cb_fmt(&candidate,tr(r->english,"指定した参照資料「%s」を削除しました。","Requested reference \"%s\" deleted."),r->name);
        else if(r->kind==NR_LIST){
            ok=cb_add(&candidate,tr(r->english,"保存参照資料：","Saved references:"));
            size_t count=0;
            for(size_t i=0;i<REFERENCE_NAMES&&ok;i++)for(size_t j=0;j<s->names[i].count&&ok;j++){
                const ReferenceVersion *item=&s->names[i].versions[j];count++;
                ok=cb_add(&candidate,"\n- ")&&reference_store_label(s,item->state,r->english,false,&candidate)&&
                   (item->state!=s->active||cb_add(&candidate,tr(r->english,"（選択中）"," (active)")));
            }
            if(ok&&!count)ok=cb_add(&candidate,tr(r->english," なし"," none"));
        }
    }
    /* Include the exact pre-state, even for a delete of an entire owner. */
    if(ok&&valid)ok=cb_fmt(&proof,"op=%d; name=%s; revision=%zu; new=%zu;\n",(int)r->kind,r->name,r->revision,revision);
    for(size_t i=0;i<REFERENCE_NAMES&&ok&&valid;i++)for(size_t j=0;j<s->names[i].count&&ok;j++){
        const ReferenceVersion *item=&s->names[i].versions[j];const char *text=item->state->doc.text;
        ok=md_sha256((const unsigned char*)text,strlen(text),digest)==MD_OK&&cb_fmt(&proof,"%s:%zu:%s:%d\n",s->names[i].name,item->revision,digest,item->state==s->active);
    }
    if(ok&&valid&&s->working.doc.text)ok=md_sha256((const unsigned char*)s->working.doc.text,strlen(s->working.doc.text),digest)==MD_OK&&cb_fmt(&proof,"working:%s:%d\n",digest,s->active==&s->working);
    if(ok&&valid&&body)ok=md_sha256((const unsigned char*)body,strlen(body),digest)==MD_OK&&cb_fmt(&proof,"new-source:%s\n",digest);
    Work w={0};MdDecisionResult d={0};
    if(ok){Evidence *e=coordinate(&w,"利用者要求","名前付き参照資料操作");
        ok=e&&document_evidence(e,input,proof.s,valid?candidate.s:NULL,ticket)&&decide(c,&w,&d);
    }
    if(ok){
        reply->decision_actions=d.actions;reply->resolved=valid&&document_selected(&d,ticket);
        reply->text=reply->resolved?cb_take(&candidate):chat_dup(failure);ok=reply->text!=NULL;
        if(ok&&reply->resolved){
            bool change_scope=insert||(r->kind==NR_SELECT&&s->active!=target)||(r->kind==NR_WORKING&&s->active!=&s->working);
            if(r->kind==NR_DELETE)for(size_t i=0;i<name->count;i++)if((!r->revision||name->versions[i].revision==r->revision)&&s->active==name->versions[i].state)change_scope=true;
            if(insert){
                if(move){*next=s->working;s->working=(ReferenceState){0};}
                if(!dest->name[0])memcpy(dest->name,r->name,strlen(r->name)+1);
                dest->versions[dest->count++]=(ReferenceVersion){revision,next};dest->next=revision+1;s->active=next;next=NULL;
            }else if(r->kind==NR_SELECT)s->active=target;
            else if(r->kind==NR_WORKING)s->active=&s->working;
            else if(r->kind==NR_DELETE)reference_store_delete(s,name,r->revision);
            if(change_scope)c->reading_active=c->legacy_reading_active=false;
        }
        if(ok&&(r->kind==NR_SHOW||r->kind==NR_ASK)&&r->valid)history_add(c,input,reply->text);
    }
    if(next){reference_state_free(next);free(next);}
    free(candidate.s);free(proof.s);work_free(&w);md_decision_result_free(&d);
    if(!ok)md_chat_reply_free(reply);
    return ok;
}
static bool reference_turn(MdChat *c,const char *input,ReferenceRequest req,MdChatReply *reply){
    ReferenceDoc next={0};ReadIndex next_index={0};EventGraph next_events={0};char *candidate=NULL;const char *source=reference_current(&c->references)->doc.text;
    const char *failure=NULL;bool ok=true,replace=false,clear=false,make_draft=false;
    if(req.kind==REF_SET){
        ok=reference_build(&c->knowledge,req.payload,&next);
        if(ok&&next.text)ok=reading_index_build(&c->knowledge,next.text,&next_index,&next_events);
        if(ok&&next.text){candidate=chat_dup(next.text);ok=candidate!=NULL;source=next.text;replace=true;}
        else failure=tr(req.english,"参照資料が空です。","The reference is empty.");
    }else if(!source)failure=tr(req.english,"参照資料がまだありません。","No reference has been provided.");
    else if(req.kind==REF_ASK){
        char *question=chat_trim(req.payload);if(!question)return false;
        if(strlen(question)<=CHAT_TEXT_MAX){
            ok=scoped_read_answer(c,input,question,&reference_current(&c->references)->doc,&reference_current(&c->references)->index,&reference_current(&c->references)->events,reply,true,NULL);free(question);return ok;
        }
        free(question);failure=tr(req.english,"参照資料への質問が処理範囲を超えています。","The reference question exceeds the supported scope.");
    }else if(req.kind==REF_SHOW){candidate=chat_dup(source);ok=candidate!=NULL;}
    else if(req.kind==REF_CLEAR){candidate=chat_dup("clear reference");ok=candidate!=NULL;clear=true;}
    else if(req.kind==REF_FIND){
        char *phrase=chat_trim(req.payload);if(!phrase)return false;
        if(*phrase)ok=reference_find(&reference_current(&c->references)->doc,phrase,&candidate);
        free(phrase);failure=tr(req.english,"参照資料から一致する記述を抽出できません。","No matching passage could be extracted from the reference.");
    }else{
        RequestPlan p={0};p.kind=req.kind==REF_SUMMARY?R_SOURCE_SUMMARY:R_SOURCE_REWRITE;
        p.layout=req.kind==REF_TABLE?R_TABLE:req.kind==REF_BULLETS?R_BULLETS:R_PARAGRAPHS;
        p.english=req.english;p.source=reference_current(&c->references)->doc.text;
        ok=request_document(&p,&candidate);make_draft=true;
        failure=tr(req.english,"指定された形式へ変換できません。","The reference could not be transformed into the requested format.");
    }
    Work w={0};MdDecisionResult d={0};char ticket[65]={0};
    if(ok){Evidence *e=coordinate(&w,"利用者要求","参照資料操作");
        ok=e&&document_evidence(e,input,source,candidate,ticket)&&decide(c,&w,&d);}
    if(ok){
        reply->decision_actions=d.actions;reply->resolved=document_selected(&d,ticket);
        if(reply->resolved){
            if(replace){
                ChatBuf b={0};cb_fmt(&b,tr(req.english,"参照資料を保持しました（%zuバイト、明示関係%zu件）。","Reference retained (%zu bytes, %zu explicit relations)."),strlen(next.text),next.passage.parsed);
                reply->text=cb_take(&b);
                if(reply->text){reference_state_free(&c->references.working);c->references.working=(ReferenceState){.doc=next,.index=next_index,.events=next_events};next=(ReferenceDoc){0};next_index=(ReadIndex){0};next_events=(EventGraph){0};c->references.active=&c->references.working;}
            }else if(clear){
                reply->text=chat_dup(tr(req.english,"参照資料を破棄しました。","The reference has been cleared."));
                if(reply->text){if(c->references.active==&c->references.working)reference_state_free(&c->references.working);c->references.active=NULL;}
            }else{reply->text=candidate;candidate=NULL;if(make_draft)c->document_candidate=true;}
        }else reply->text=chat_dup(failure?failure:tr(req.english,"参照資料の操作を確定できません。","The reference operation could not be committed."));
        ok=reply->text!=NULL;if(ok)history_add(c,input,reply->text);
    }
    free(candidate);reference_free(&next);reading_index_free(&next_index);event_graph_free(&next_events);work_free(&w);md_decision_result_free(&d);
    if(!ok)md_chat_reply_free(reply);
    return ok;
}
/* Route only explicitly delimited source operations as long documents.
 * Unsupported long requests remain unresolved and cannot change memory,
 * execute embedded instructions or trigger network searches. */
static bool long_document_turn(MdChat *c,const char *input,MdChatReply *reply){
    if(revision_recognize(input))return revision_turn(c,input,reply,true);
    bool drafted=false;if(!draft_turn(c,input,reply,true,true,&drafted))return false;if(drafted)return true;
    RequestPlan p={0};
    bool ok=request_parse(&c->knowledge,input,&p);
    if(!ok)return false;
    /* Exposition without a bounded control header is not a source transform. */
    if(p.handled&&p.source&&(p.kind==R_SOURCE_SUMMARY||p.kind==R_SOURCE_REWRITE)){
        ok=request_turn(c,&p,input,reply,true);if(ok&&reply->resolved)c->document_candidate=true;
    }else{
        Work w={0};MdDecisionResult d={0};
        ok=coordinate(&w,"利用者要求","長文処理の適用域")&&decide(c,&w,&d);
        if(ok){
            reply->decision_actions=d.actions;
            reply->text=chat_dup(tr(p.english,"この長文を処理するため、操作と資料を明示してください。例：要約して：本文","Specify the document operation and separate it from the source, for example: Summarize this text: source."));
            ok=reply->text!=NULL;if(ok)history_add(c,input,reply->text);
        }
        work_free(&w);md_decision_result_free(&d);
    }
    request_free(&p);return ok;
}
/* A sectioned document may use new source or the retained reference.
 * Resolve once through the existing content-addressed HDS boundary. */
static bool section_turn(MdChat *c,const char *input,MdChatReply *reply,bool *handled){
    char *candidate=NULL;const char *source=NULL,*failure=NULL;
    bool ok=section_compose(&c->knowledge,input,reference_current(&c->references)->doc.text,handled,&candidate,&source,&failure);
    if(ok&&*handled){
        Work w={0};MdDecisionResult d={0};char ticket[65]={0};
        Evidence *e=coordinate(&w,"利用者要求","任意構成文書");
        ok=e&&document_evidence(e,input,source,candidate,ticket)&&decide(c,&w,&d);
        if(ok){
            reply->decision_actions=d.actions;reply->resolved=document_selected(&d,ticket);
            if(reply->resolved){reply->text=candidate;candidate=NULL;c->document_candidate=true;}
            else reply->text=chat_dup(failure?failure:tr(chat_is_english(input),"構成文書を確定できません。","The sectioned document could not be committed."));
            ok=reply->text!=NULL;if(ok)history_add(c,input,reply->text);
        }
        work_free(&w);md_decision_result_free(&d);
    }
    free(candidate);if(!ok)md_chat_reply_free(reply);return ok;
}
/* A source is selected by ownership, not by injecting its content into a
 * second prompt. All candidate effects remain under the existing HDS gate. */
/* Result coordinates enter composition before any textual realization.
 * Single calculation or property reports keep their established compact
 * presentation. Source answers and multi-property findings compose the
 * underlying evidence in the shared content engine. */
static bool semantic_result(const ResultSet *r){
    if(!r||!r->complete)return false;
    for(size_t i=0;i<r->n;i++)if(r->items[i].kind==RESULT_SOURCE_ANSWER)return true;
    return false;
}
static size_t semantic_facts(const ResultSet *r){
    size_t n=0;if(r&&r->complete)for(size_t i=0;i<r->n;i++)if(r->items[i].kind==RESULT_FACT)n++;
    return n;
}
static bool artifact_semantic_genre(const ArtifactPlan *p){
    return p->op==ART_WRITE&&p->genre&&
        !chat_contains(p->genre,"email")&&!chat_contains(p->genre,"e-mail")&&!chat_contains(p->genre,"letter")&&!chat_contains(p->genre,"メール");
}
static bool artifact_turn(MdChat *c,const char *input,const char *original,const OutContract *format,MdChatReply *reply,bool *handled){
    ArtifactPlan p={0};if(!artifact_plan(input,&p))return false;
    *handled=p.handled;if(!p.handled){artifact_free(&p);return true;}
    const char *source=p.owner==ART_INLINE?p.literal:p.owner==ART_REFERENCE?reference_current(&c->references)->doc.text:p.owner==ART_DRAFT?c->last_document:p.owner==ART_PREVIOUS?(p.op==ART_REPHRASE?c->answer_form.base:c->last_resolved?c->last_answer:NULL):NULL;
    Work w={0};MdDecisionResult d={0};char ticket[65]={0},*candidate=NULL,*observation=NULL;
    size_t changed=0,units=0,source_actions=0;bool ok=true,complete=true;char *selected_material=NULL;MdChatReply acquired={0};
    const ContentMaterial *selected_snapshot=p.owner==ART_DRAFT?c->document_material:NULL;
    char *owner_label=NULL;ReferenceState *named_source=NULL;
    if(p.valid&&(p.owner==ART_NAMED_REFERENCE||p.owner==ART_NAMED_REFERENCE_ANSWERS)){
        ReferenceVersion *v=reference_version(reference_name(&c->references,p.source_name),p.source_revision);
        if(v){
            named_source=v->state;ChatBuf label={0};
            ok=reference_store_label(&c->references,named_source,p.english,p.owner==ART_NAMED_REFERENCE_ANSWERS,&label);
            if(ok){owner_label=cb_take(&label);ok=owner_label!=NULL;}else free(label.s);
            if(p.owner==ART_NAMED_REFERENCE)source=named_source->doc.text;
        }
    }else if(p.valid&&p.owner==ART_NAMED_DRAFT){
        size_t n=named_draft_find(&c->documents,p.source_name);
        if(n!=SIZE_MAX){
            const NamedDraft *draft=&c->documents.items[n];source=named_draft_version(draft,p.source_revision);selected_snapshot=named_draft_material(draft,p.source_revision);
            if(source){ChatBuf label={0};ok=cb_fmt(&label,tr(p.english,"%s 第%zu版","%s version %zu"),draft->name,p.source_revision?p.source_revision:draft->revision);
                if(ok){owner_label=cb_take(&label);ok=owner_label!=NULL;}else free(label.s);}
        }
    }
    p.source_label=owner_label;
    ContentSource typed[CONTENT_SOURCES]={0};char typed_labels[CONTENT_SOURCES][48]={{0}};
    size_t typed_count=0,typed_facts=0;bool typed_semantic=false,typed_overflow=false;
    if(p.owner==ART_TASK&&p.valid){
        ok=task_archive_material(&c->tasks,&p.selection,p.english,&selected_material,&selected_snapshot);
        source=selected_material;
        TaskMask mask=0;
        if(ok&&task_archive_mask(&c->tasks,&p.selection,&mask)){
            for(size_t i=0;i<c->tasks.n;i++)if(mask&(UINT32_C(1)<<i)){
                const TaskRecord *record=&c->tasks.records[i];
                typed_semantic|=semantic_result(&record->result);typed_facts+=semantic_facts(&record->result);
                if(typed_count==CONTENT_SOURCES){typed_overflow=true;continue;}
                snprintf(typed_labels[typed_count],sizeof(typed_labels[typed_count]),p.english?"Step %zu":"工程 %zu",i+1);
                typed[typed_count]=(ContentSource){typed_labels[typed_count],record->text,record->material,&record->result};
                typed_count++;
            }
        }
    }
    if(ok&&(p.owner==ART_PASSAGE_ANSWERS||p.owner==ART_REFERENCE_ANSWERS||p.owner==ART_NAMED_REFERENCE_ANSWERS)&&p.valid){
        bool ref=p.owner==ART_REFERENCE_ANSWERS;const ResultSet *answers=p.owner==ART_NAMED_REFERENCE_ANSWERS?(named_source?&named_source->index.accepted:NULL):ref?&reference_current(&c->references)->index.accepted:&c->reading_index.accepted;
        if(answers&&answers->complete&&answers->n){
            ok=result_material(answers,p.english,&selected_material);source=selected_material;
            typed[0]=(ContentSource){owner_label?owner_label:ref?tr(p.english,"参照資料の採用回答","Accepted reference answers"):tr(p.english,"提示資料の採用回答","Accepted passage answers"),NULL,NULL,answers};
            typed_count=1;typed_semantic=semantic_result(answers);typed_facts=semantic_facts(answers);
        }
    }
    if(p.owner==ART_PREVIOUS&&p.op==ART_WRITE&&c->last_resolved){
        ok=result_material(&c->result,p.english,&selected_material);
        if(selected_material)source=selected_material;
        typed[0]=(ContentSource){p.english?"Previous accepted result":"直前の採用結果",c->last_answer,NULL,&c->result};
        typed_count=1;typed_semantic=semantic_result(&c->result);typed_facts=semantic_facts(&c->result);
    }
    const char *failure=(p.owner==ART_NAMED_REFERENCE||p.owner==ART_NAMED_DRAFT)?tr(p.english,"指定した名前・版の資料を確認できません。","The specified named source or version is unavailable."):(p.owner==ART_PASSAGE_ANSWERS||p.owner==ART_REFERENCE_ANSWERS||p.owner==ART_NAMED_REFERENCE_ANSWERS)?tr(p.english,"指定資料への採用回答が存在しないか、全件を保持できていません。","No complete retained answer set is available for the selected source."):p.owner==ART_TASK?tr(p.english,"指定工程の採用結果を確認できません。未確定・未実行・未保存の工程は資料にできません。","The selected step results are unavailable. Unresolved, unexecuted or unretained steps cannot be used as sources."):tr(p.english,"資料・直前の回答・下書き・参照資料のうち、処理対象を一つ指定してください。","Select exactly one available source: supplied material, the previous answer, the draft or the reference.");
    OutContract contract={0};ok=ok&&(format&&format->handled?contract_clone(format,&contract):contract_parse(p.control,&contract));
    /* A semantic edit of a selected draft keeps its prior accepted
       format unless the user explicitly changes those dimensions. */
    const FormSnapshot *prior_form=p.op==ART_REPHRASE?(p.owner==ART_DRAFT?content_material_form(c->document_material):p.owner==ART_NAMED_DRAFT?content_material_form(selected_snapshot):p.owner==ART_PREVIOUS?&c->answer_form:NULL):NULL;
    if(ok&&prior_form&&prior_form->base){
        OutContract adopted={0};ok=contract_clone(&prior_form->format,&adopted)&&contract_update(&adopted,&contract);
        if(ok){contract_free(&contract);contract=adopted;source=prior_form->base;contract.english=chat_is_english(source);}
        else contract_free(&adopted);
    }
    /* Unsupported requested conditions cannot silently disappear. */
    const char *const constraints[]={"exactly ","at least ","at most ","no more than ","must include","without using","do not use","文字以内","文字で","語で","必ず","禁止"};
    bool constrained=false;for(size_t i=0;i<sizeof(constraints)/sizeof(*constraints);i++)if(chat_contains(p.control,constraints[i]))constrained=true;
    if(ok&&p.valid&&p.owner==ART_TOPIC&&p.topic&&*p.topic&&(!constrained||contract.handled)){
        RequestPlan q={0};q.kind=R_EXPOSITION;q.layout=R_PARAGRAPHS;q.english=p.english;q.handled=true;
        const char *topic=p.topic;if(p.english&&chat_ascii_word_match(topic,"the")&&!strncmp(topic,"the ",4))topic+=4;
        const char *canonical=kb_alias(&c->knowledge,"entity",topic);q.missing=true;
        for(size_t i=0;i<c->knowledge.count;i++)if(chat_equal(c->knowledge.facts[i].subject,canonical)){q.missing=false;break;}
        q.topic=chat_dup(q.missing?topic:canonical);
        ok=q.topic&&request_turn(c,&q,input,&acquired,false);request_free(&q);
        if(ok){source_actions=acquired.decision_actions;
            if(acquired.resolved){
                ok=result_material(&c->pending_result,p.english,&selected_material);
                source=selected_material?selected_material:acquired.text;
                typed[0]=(ContentSource){p.english?"Acquired topic material":"取得した主題資料",acquired.text,NULL,&c->pending_result};
                typed_count=1;typed_semantic=semantic_result(&c->pending_result);typed_facts=semantic_facts(&c->pending_result);
            }else {
                failure=tr(p.english,"処理対象となる文章または具体的な主題を提示してください。","Please provide the source text or specific topic.");
                if(c->web_searches&&acquired.text){candidate=chat_dup(acquired.text);ok=candidate!=NULL;complete=false;}
            }
        }
    }
    if(ok&&p.valid&&source&&*source&&(!constrained||contract.handled)){
        if((typed_semantic||typed_facts>1)&&artifact_semantic_genre(&p)){
            ContentOutput generated={0};ContentRequest composition={0};
            composition.mode=CONTENT_SYNTHESIZE;composition.english=p.english;composition.genre=p.genre;composition.layout=p.layout;
            if(!typed_overflow)ok=content_compose(&c->knowledge,&composition,typed,typed_count,&generated);
            complete=!typed_overflow&&generated.complete;
            if(ok&&generated.text){candidate=generated.text;generated.text=NULL;}
            if(ok&&complete){c->pending_material=generated.material;generated.material=NULL;}
            changed=generated.derived;units=generated.units;
            content_output_free(&generated);
        }else ok=artifact_realize(&c->knowledge,&p,source,&candidate,&changed,&units,selected_snapshot,&c->pending_material,&contract,&complete);
        if(p.op==ART_REPHRASE){
            failure=tr(p.english,"意味関係を保持して言い換えられる構造を確認できません。","No meaning-preserving alternative expression could be established.");
            complete=changed==units&&changed>0;
        }else failure=tr(p.english,"指定資料から文書を構成できません。","The source could not be composed into the requested artifact.");
        if(ok&&candidate)ok=form_snapshot_set(&c->pending_form,candidate,&contract);
        if(ok&&candidate&&contract.handled){
            char *realized=NULL;bool fulfilled=false;
            ok=contract_realize(&contract,candidate,&realized,&fulfilled,&observation);
            if(ok){free(candidate);candidate=realized;complete&=fulfilled;}
            else free(realized);
        }
    }else if(constrained)failure=tr(p.english,"追加の出力条件を解釈できません。","The additional output constraints could not be interpreted.");
    /* The source ticket binds the resolved named ownership and version,
       even when the requested selector was simply "latest" and two
       separately owned versions contain identical bytes. */
    ChatBuf binding={0};
    if(ok&&owner_label&&source){
        char digest[65];ok=md_sha256((const unsigned char*)source,strlen(source),digest)==MD_OK&&
            cb_fmt(&binding,"resolved-owner=%s; source-sha256=%s; source-bytes=%zu",owner_label,digest,strlen(source));
    }
    Evidence *e=ok?coordinate(&w,"利用者要求","資料に基づく文書・表現生成"):NULL;
    ok=ok&&e&&document_evidence(e,original,binding.s?binding.s:source,complete?candidate:NULL,ticket)&&decide(c,&w,&d);
    free(binding.s);
    if(ok){
        reply->decision_actions=d.actions+source_actions;reply->resolved=document_selected(&d,ticket);
        if(reply->resolved){reply->text=candidate;candidate=NULL;c->document_candidate=true;c->document_update_selected=p.owner==ART_DRAFT&&p.op==ART_REPHRASE;}
        else if(candidate){
            ChatBuf b={0};cb_add(&b,candidate);
            cb_add(&b,tr(p.english,"\n\n未完了：要求条件または全素材の意味保持を確認できません。","\n\nIncomplete: the requested constraints or full meaning-preserving transformation could not be established."));
            if(observation)cb_fmt(&b," %s",observation);
            reply->text=cb_take(&b);
        }else reply->text=chat_dup(failure);
        ok=reply->text!=NULL;if(ok)history_add(c,input,reply->text);
    }
    result_free(&c->pending_result);free(candidate);free(observation);free(selected_material);free(owner_label);md_chat_reply_free(&acquired);contract_free(&contract);artifact_free(&p);work_free(&w);md_decision_result_free(&d);
    if(!ok)md_chat_reply_free(reply);
    return ok;
}
/* Named artifact operations are scoped session control. Selection does
 * not register file contents as a proposition, nor expose them to WebRun.
 * A restore adds a version rather than rewriting the historical snapshot. */
static bool named_draft_turn(MdChat *c,const char *input,MdChatReply *reply,bool *handled){
    NamedDraftRequest r={0};if(!named_draft_parse(input,&r))return false;
    *handled=r.op!=ND_NONE;if(!*handled){named_draft_request_free(&r);return true;}
    NamedDrafts *d=&c->documents;size_t i=r.name?named_draft_find(d,r.name):SIZE_MAX;
    const char *source=NULL,*failure=tr(r.english,"指定した名前・版の下書きがありません。","No saved draft with that name and version.");
    ChatBuf result={0};bool ok=true,valid=r.valid;
    if(valid&&r.op==ND_LIST){
        ok=cb_add(&result,tr(r.english,"保存済み下書き（このセッション）：","Saved drafts in this session:"));
        for(size_t j=0;j<d->n&&ok;j++){
            const NamedDraft *x=&d->items[j];ok=cb_fmt(&result,r.english?"\n- %s — versions %zu–%zu%s":"\n- %s — 第%zu〜%zu版%s",x->name,x->revision-x->n+1,x->revision,d->active_valid&&d->active==j?tr(r.english,"（選択中）"," (selected)"):"");
        }
        if(ok&&!d->n)ok=cb_add(&result,tr(r.english," なし"," none"));
        source=result.s;
    }else if(valid&&r.op==ND_SAVE){
        source=c->last_document;valid=source&&*source&&(i!=SIZE_MAX||d->n<NAMED_DRAFT_MAX);
        failure=tr(r.english,"保存する下書きがないか、名前付き文書の上限です。","No draft to save, or the named draft limit has been reached.");
        if(valid)ok=cb_add(&result,source);
    }else if(valid&&i!=SIZE_MAX){
        source=named_draft_version(&d->items[i],r.revision);
        valid=source!=NULL;
        if(valid)ok=cb_add(&result,source);
    }else valid=false;
    Work w={0};MdDecisionResult dec={0};char ticket[65]={0};
    Evidence *e=ok?coordinate(&w,"利用者要求","名前付き文書の操作"):NULL;
    ok=ok&&e&&document_evidence(e,input,source,valid?result.s:NULL,ticket)&&decide(c,&w,&dec);
    if(ok){
        reply->decision_actions=dec.actions;reply->resolved=document_selected(&dec,ticket);
        if(reply->resolved){
            if(r.op==ND_SELECT||r.op==ND_RESTORE||r.op==ND_SHOW){
                const FormSnapshot *form=content_material_form(named_draft_material(&d->items[i],r.revision));
                if(form)ok=form_snapshot_set(&c->pending_form,form->base,&form->format);
                if(ok)ok=writer_state_clone(content_material_writer(named_draft_material(&d->items[i],r.revision)),&c->pending_writer);
                c->pending_form_document=r.op!=ND_SHOW;
            }
            if(ok&&r.op==ND_SAVE){
                ok=named_draft_save(d,r.name,c->last_document,c->document_material);
                if(ok){free(result.s);result=(ChatBuf){0};ok=cb_fmt(&result,tr(r.english,"「%s」を第%zu版として保存しました。","Saved \"%s\" as version %zu."),r.name,d->items[d->active].revision);}
            }else if(ok&&r.op==ND_SELECT){
                ContentMaterial *snapshot=NULL;ok=content_material_clone(named_draft_material(&d->items[i],r.revision),&snapshot)&&chat_text(&c->last_document,source);
                if(ok){content_material_free(c->document_material);c->document_material=snapshot;snapshot=NULL;d->active=i;d->active_valid=true;}
                content_material_free(snapshot);
            }else if(ok&&r.op==ND_RESTORE){
                char *working=chat_dup(source);
                ContentMaterial *snapshot=NULL;ok=working&&content_material_clone(named_draft_material(&d->items[i],r.revision),&snapshot)&&named_draft_save(d,r.name,working,snapshot);
                if(ok){free(c->last_document);c->last_document=working;working=NULL;content_material_free(c->document_material);c->document_material=snapshot;snapshot=NULL;}
                content_material_free(snapshot);
                free(working);
            }else if(ok&&r.op==ND_DELETE){
                bool active=d->active_valid&&d->active==i;named_draft_delete(d,i);
                if(active){free(c->last_document);c->last_document=NULL;content_material_free(c->document_material);c->document_material=NULL;}
                free(result.s);result=(ChatBuf){0};ok=cb_fmt(&result,tr(r.english,"「%s」の保存版を破棄しました。","Removed saved draft \"%s\"."),r.name);
            }
            if(ok){reply->text=cb_take(&result);ok=reply->text!=NULL;}
        }else{reply->text=chat_dup(failure);ok=reply->text!=NULL;}
        if(ok)history_add(c,input,reply->text);
    }
    free(result.s);work_free(&w);md_decision_result_free(&dec);named_draft_request_free(&r);
    if(!ok)md_chat_reply_free(reply);
    return ok;
}
/* Cross-owner reading observes one independently built local index at a time.
 * Fresh question scope prevents a pronoun or cursor from a previous document
 * from silently binding the same question to different entities. Retained
 * reference archives receive only individually adopted source coordinates;
 * the active reference, draft and existing read cursor do not change. */
static bool cross_source_read(MdChat *c,const char *input,const ContentRequest *p,const ContentSource *sources,ReferenceState *const *owners,size_t count,bool valid,const OutContract *format,MdChatReply *reply){
    bool en=p->english,common=p->mode==CONTENT_READ_COMMON,ok=true,complete=valid,agree=true;
    size_t actions=0;char *first_answer=NULL,*question=p->literal?chat_trim(p->literal):NULL;
    ChatBuf body={0},proof={0};ResultSet combined={.complete=true};
    if(p->literal&&!question)ok=false;
    if(!question||!*question||strlen(question)>CHAT_TEXT_MAX)complete=valid=false;
    if(valid&&ok)ok=cb_fmt(&proof,"mode=%d; sources=%zu; question=%s\n",(int)p->mode,count,question);
    for(size_t i=0;i<count&&ok&&valid;i++){
        const ContentSource *src=&sources[i];
        ReferenceState *scope=calloc(1,sizeof(*scope));MdChatReply local={0};char digest[65]={0};ChatBuf label={0};
        if(!scope){ok=false;break;}
        bool reference=owners[i]!=NULL;
        ok=cb_fmt(&label,tr(en,reference?"参照資料 %s":"下書き %s",reference?"Reference %s":"Draft %s"),src->label)&&
            md_sha256((const unsigned char*)src->text,strlen(src->text),digest)==MD_OK&&
            reference_state_build(&c->knowledge,src->text,scope);
        result_free(&c->pending_result);
        if(ok)ok=scoped_read_answer(c,input,question,&scope->doc,&scope->index,&scope->events,&local,false,NULL);
        if(ok){
            actions+=local.decision_actions;
            const ResultSet *accepted=&scope->index.accepted;
            bool retained=local.resolved&&accepted->complete&&accepted->n;
            complete=complete&&retained;
            ok=cb_fmt(&body,"%s%s:\n%s\n",i?"\n":"",label.s,local.text)&&
               cb_fmt(&proof,"owner=%s; sha256=%s; accepted=%d; response=%s\n",label.s,digest,(int)retained,local.text);
            if(ok&&retained){
                if(reference)ok=reading_record_results(&owners[i]->index,accepted);
                for(size_t j=0;j<accepted->n&&ok;j++){
                    const ResultItem *x=&accepted->items[j];ChatBuf origin={0};
                    ok=cb_fmt(&origin,"%s; sha256=%s; %s",label.s,digest,x->origin)&&
                       cb_fmt(&proof,"coordinate=%s; relation=%s; value=%s; evidence=%s; source=%s\n",x->subject,x->relation,x->value,x->origin,x->document?x->document:"");
                    if(ok)ok=x->kind==RESULT_SOURCE_ANSWER?result_add_source_answer(&combined,x->subject,x->value,origin.s,x->document):
                        result_add(&combined,x->kind,x->subject,x->relation,x->value,origin.s,true);
                    free(origin.s);
                }
                if(!first_answer){first_answer=chat_dup(local.text);ok=ok&&first_answer!=NULL;}
                else if(strcmp(first_answer,local.text))agree=false;
            }
            if(!retained&&ok)ok=cb_add(&body,tr(en,"（この資料の回答は根拠を含めて確定していません。）\n","(The answer from this source is not fully established with retained evidence.)\n"));
        }
        md_chat_reply_free(&local);result_free(&c->pending_result);reference_state_free(scope);free(scope);free(label.s);
    }
    complete=complete&&combined.complete&&combined.n>0;
    if(valid&&ok){
        if(common&&complete&&agree)ok=cb_fmt(&body,tr(en,"\n各資料の回答が一致：%s\n","\nSame answer in all selected sources: %s\n"),first_answer);
        else if(common&&complete&&!agree)ok=cb_add(&body,tr(en,"\n各資料の回答が異なります。共通回答は確定できません。","\nThe source answers differ; a common answer cannot be established."));
        else if(!complete)ok=cb_add(&body,tr(en,"\n一部の資料への回答を確定できません。","\nAn answer could not be established for every source."));
        if(common&&!agree)complete=false;
        /* A common answer is identical returned content for this question,
           not proof of common world identity, truth or equivalent wording. */
    }else if(ok)ok=cb_add(&body,tr(en,"指定した資料・版・質問を確認できません。","The selected sources, versions or question could not be established."));
    if(ok&&format&&format->handled&&complete){
        char *candidate=NULL,*observation=NULL;bool fulfilled=false;
        ok=contract_realize(format,body.s,&candidate,&fulfilled,&observation);
        if(ok&&(!fulfilled||!candidate||strcmp(candidate,body.s))){
            complete=false;ok=cb_add(&body,tr(en,"\n資料の根拠を保持したまま出力条件を成立させられません。","\nThe output conditions cannot be satisfied while preserving the source evidence."));
        }
        free(candidate);free(observation);
    }
    Work w={0};MdDecisionResult d={0};char ticket[65]={0};
    Evidence *ev=ok?coordinate(&w,"利用者要求","資料別回答の採用と共通回答の判定"):NULL;
    ok=ok&&ev&&document_evidence(ev,input,proof.s,complete?body.s:NULL,ticket)&&decide(c,&w,&d);
    if(ok){
        reply->decision_actions=actions+d.actions;reply->resolved=document_selected(&d,ticket);
        reply->text=cb_take(&body);ok=reply->text!=NULL;
        if(ok&&reply->resolved){c->pending_result=combined;combined=(ResultSet){0};}
        if(ok)history_add(c,input,reply->text);
    }
    free(first_answer);free(question);free(body.s);free(proof.s);result_free(&combined);work_free(&w);md_decision_result_free(&d);
    if(!ok)md_chat_reply_free(reply);
    return ok;
}
/* Source-owner binding for content synthesis. All material stays local,
 * with no conversion of a document body into a new user command. */
static bool content_turn(MdChat *c,const char *input,const OutContract *format,MdChatReply *reply,bool *handled){
    ContentRequest p={0};if(!content_request(input,&p)){content_request_free(&p);return false;}
    *handled=p.handled;if(!p.handled){content_request_free(&p);return true;}
    ContentSource sources[CONTENT_SOURCES]={0};char *labels[CONTENT_SOURCES]={0};
    ReferenceState *reference_owners[CONTENT_SOURCES]={0};bool reference_answer[CONTENT_SOURCES]={0};
    bool read=p.mode==CONTENT_READ_EACH||p.mode==CONTENT_READ_COMMON;
    bool ok=true,valid=p.valid;ContentOutput content={0};
    const char *failure=tr(p.english,"指定した資料・名前・版・比較対象を確認できません。","The specified source, document name/version or comparison target could not be established.");
    size_t count=0;
    for(size_t i=0;i<p.count&&ok&&valid;i++){
        const ContentRef *r=&p.sources[i];
        if(r->owner==CS_TASK){
            TaskMask mask=0;
            if(!task_archive_mask(&c->tasks,&r->selection,&mask)){valid=false;failure=tr(p.english,"指定工程の採用結果を確認できません。","The selected step results are unavailable.");break;}
            for(size_t j=0;j<c->tasks.n&&ok&&valid;j++)if(mask&(UINT32_C(1)<<j)){
                if(count==CONTENT_SOURCES){valid=false;break;}
                const TaskRecord *record=&c->tasks.records[j];
                ContentSource *src=&sources[count];ChatBuf label={0};
                cb_fmt(&label,tr(p.english,"工程 %zu","Step %zu"),j+1);
                labels[count]=cb_take(&label);ok=labels[count]!=NULL;src->label=labels[count];
                src->text=record->text;src->material=record->material;src->result=&record->result;count++;
            }
            continue;
        }
        if(count==CONTENT_SOURCES){valid=false;break;}
        ContentSource *src=&sources[count];
        if(r->owner==CS_INLINE){src->label=tr(p.english,"提示資料","Supplied material");src->text=p.literal;}
        else if(r->owner==CS_REFERENCE||r->owner==CS_REFERENCE_ANSWERS||r->owner==CS_NAMED_REFERENCE||r->owner==CS_NAMED_REFERENCE_ANSWERS||r->owner==CS_PASSAGE_ANSWERS){
            bool passage=r->owner==CS_PASSAGE_ANSWERS,answers=passage||r->owner==CS_REFERENCE_ANSWERS||r->owner==CS_NAMED_REFERENCE_ANSWERS;
            ReferenceState *state=reference_current(&c->references);
            if(r->owner==CS_NAMED_REFERENCE||r->owner==CS_NAMED_REFERENCE_ANSWERS){
                ReferenceVersion *v=reference_version(reference_name(&c->references,r->name),r->revision);state=v?v->state:NULL;
            }
            if(passage){src->label=tr(p.english,"提示資料の採用回答","Accepted passage answers");src->result=&c->reading_index.accepted;}
            else if(state&&state->doc.text){
                for(size_t j=0;j<count;j++)if(reference_owners[j]==state&&reference_answer[j]==answers)valid=false;
                reference_owners[count]=state;reference_answer[count]=answers;
                ChatBuf label={0};ok=reference_store_label(&c->references,state,p.english,answers,&label);
                if(ok){labels[count]=cb_take(&label);ok=labels[count]!=NULL;src->label=labels[count];}else free(label.s);
                if(answers)src->result=&state->index.accepted;else src->text=state->doc.text;
            }
            if(answers&&(!src->result||!src->result->complete||!src->result->n)){valid=false;failure=tr(p.english,"指定資料への採用回答が存在しないか、全件を保持できていません。","No complete retained answer set is available for the selected source.");}
        }
        else if(r->owner==CS_DRAFT){
            src->label=tr(p.english,"選択中の下書き","Current draft");src->text=c->last_document;src->material=c->document_material;
            if(read&&c->documents.active_valid&&c->documents.active<c->documents.n){
                const NamedDraft *x=&c->documents.items[c->documents.active];ChatBuf label={0};
                ok=cb_fmt(&label,tr(p.english,"%s 第%zu版","%s version %zu"),x->name,x->revision);
                if(ok){labels[count]=cb_take(&label);ok=labels[count]!=NULL;src->label=labels[count];}else free(label.s);
            }
        }
        else if(r->owner==CS_PREVIOUS&&c->last_resolved){src->label=tr(p.english,"直前の採用結果","Previous accepted result");src->text=c->last_answer;src->result=&c->result;}
        else if(r->owner==CS_NAMED){
            size_t j=named_draft_find(&c->documents,r->name);
            if(j!=SIZE_MAX){
                const NamedDraft *x=&c->documents.items[j];src->text=named_draft_version(x,r->revision);src->material=named_draft_material(x,r->revision);
                ChatBuf label={0};cb_fmt(&label,tr(p.english,"%s 第%zu版","%s version %zu"),x->name,r->revision?r->revision:x->revision);
                labels[count]=cb_take(&label);ok=labels[count]!=NULL;src->label=labels[count];
            }
        }
        if(!(src->text&&*src->text)&&!(src->result&&src->result->complete&&src->result->n))valid=false;
        if(read&&src->label&&!reference_owners[count])for(size_t j=0;j<count;j++)if(!reference_owners[j]&&sources[j].label&&!strcmp(src->label,sources[j].label))valid=false;
        count++;
    }
    if(read){
        if(ok)ok=cross_source_read(c,input,&p,sources,reference_owners,count,valid,format,reply);
        for(size_t i=0;i<count;i++)free(labels[i]);
        content_request_free(&p);
        return ok;
    }
    OutContract contract={0};if(ok)ok=format&&format->handled?contract_clone(format,&contract):contract_parse(p.control,&contract);
    const char *const strict[]={"exactly ","at least ","at most ","no more than ","must include","without using","do not use","文字以内","文字で","語で","必ず","禁止"};
    bool constrained=false;for(size_t i=0;i<sizeof(strict)/sizeof(*strict);i++)if(chat_contains(p.control,strict[i]))constrained=true;
    if(constrained&&!contract.handled){valid=false;failure=tr(p.english,"追加の出力条件を解釈できません。","The additional output conditions could not be interpreted.");}
    p.format=contract.handled?&contract:NULL;
    if(ok&&valid)ok=content_compose(&c->knowledge,&p,sources,count,&content);
    char *observation=NULL;
    if(ok&&content.text&&contract.handled&&!content.base){
        char *formatted=NULL;bool fulfilled=false;
        ok=contract_realize(&contract,content.text,&formatted,&fulfilled,&observation);
        /* Case conversion, regrouping or truncating evidence would alter
           named entities, units or citations. Accept only a verified
           unchanged content representation in this path. */
        if(ok)content.complete&=fulfilled&&formatted&&!strcmp(formatted,content.text);
        free(formatted);
    }
    Work w={0};MdDecisionResult d={0};char ticket[65]={0};
    Evidence *e=ok?coordinate(&w,"利用者要求","資料横断の意味構成"):NULL;
    ok=ok&&e&&document_evidence(e,input,content.provenance,valid&&content.complete?content.text:NULL,ticket)&&decide(c,&w,&d);
    if(ok){
        reply->decision_actions=d.actions;reply->resolved=document_selected(&d,ticket);
        if(reply->resolved){
            reply->text=content.text;content.text=NULL;
            c->document_candidate=p.document;if(p.document){c->pending_material=content.material;content.material=NULL;if(content.base)ok=form_snapshot_set(&c->pending_form,content.base,&contract);}
            /* An accepted analysis stays scoped to its original sources. */
            if(!p.document&&content.provenance){
                ok=result_add(&c->pending_result,RESULT_ANALYSIS,"supplied material","source-bound synthesis",reply->text,content.provenance,true);
                c->pending_result.complete=ok;
            }
        }else if(content.text){
            ChatBuf b={0};cb_add(&b,content.text);
            cb_add(&b,tr(p.english,"\n\n未完了：必要な関係・比較値・出力条件の一部を確定できない。","\n\nIncomplete: some required relations, comparison values or output conditions could not be established."));
            if(observation)cb_fmt(&b," %s",observation);
            reply->text=cb_take(&b);
        }else reply->text=chat_dup(failure);
        ok=ok&&reply->text!=NULL;if(ok)history_add(c,input,reply->text);
    }
    for(size_t i=0;i<count;i++)free(labels[i]);
    free(observation);content_output_free(&content);content_request_free(&p);contract_free(&contract);work_free(&w);md_decision_result_free(&d);
    if(!ok)md_chat_reply_free(reply);
    return ok;
}
/* A document-reading conversation has its own event/attribute scope.
 * Resolve a requested coordinate rather than requiring every irrelevant
 * sentence in the passage to be understood. Evidence stays in HDS; the
 * concise answer is not polluted with a diagnostic transcript. */
bool reading_next_discourse_scope(const char*);
bool reading_next_discourse_anchor(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_role_correction(const Knowledge*,const char*,const ReadIndex*,const char*,const Evidence*,Evidence*);
bool reading_exp_route(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool,bool);
bool reading_exp4_route(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool);
bool reading_growth_route(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool);
bool reading_score_profile(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_growth_correction(const Knowledge*,const char*,const ReadIndex*,const char*,const char*,Evidence*);
bool reading_growth_numeric_scope(const Knowledge*,const char*);
bool reading_ja_numeric_scope(const char*);
bool reading_ja_numeric_project(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_ja_coordinates_scope(const Knowledge*,const char*);
bool reading_ja_coordinates_status(const Knowledge*,const char*,const char*,Evidence*,bool*,bool*,bool*);

bool reading_growth_semantic_scope(const Knowledge*,const char*,const char*);
bool reading_growth_semantic_project(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_growth_numeric_project(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp5_route(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool);
bool reading_exp5_role_correction(const Knowledge*,const char*,const ReadIndex*,const char*,const Evidence*,Evidence*);
bool reading_exp6_wh_conjunction(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp6_conj_correction(const Knowledge*,const char*,const ReadIndex*,const char*,const Evidence*,Evidence*);
bool reading_exp4_ctx_scope(const Knowledge*,const char*,const ReadIndex*,const char*);
/* New providers observe the same source and Japanese-canonical request
   coordinate. They do not vote, rank confidence, or decide. A complete
   independently verified matching value is eligible for the existing HDS. */
static bool universal_read_candidate(const Knowledge*k,const char*body,const ReadIndex*index,const char*q,Evidence*out,bool*polar,bool*conflict){
    typedef bool (*Provider)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool*,bool*);
    const Provider providers[]={reading_u_quant_status,reading_u_discourse_status,reading_u_event_status};
    *conflict=false;*polar=false;
    if(index->hard_limited)return true;
    for(size_t j=0;j<sizeof providers/sizeof *providers;j++){
        Evidence candidate={0};bool p=false,recognized=false,c=false;
        bool ok=providers[j](k,body,index,q,&candidate,&p,&recognized,&c);
        if(!ok){evidence_free(&candidate);return false;}
        if(c){*conflict=true;evidence_free(&candidate);break;}
        if(recognized&&candidate.n==1&&hm_source_valid(body,candidate.e[0].document)){
            if(out->n&&(p!=*polar||(p?chat_equal(out->e[0].value,"一致")!=chat_equal(candidate.e[0].value,"一致"):!chat_equal(out->e[0].value,candidate.e[0].value))))*conflict=true;
            else if(!out->n){*out=candidate;candidate=(Evidence){0};*polar=p;}
        }
        evidence_free(&candidate);
        if(*conflict)break;
    }
    if(*conflict)evidence_free(out);
    return true;
}
static bool universal_discourse_complete(const Evidence*e,const char*body){
    if(e->n!=1||!hm_source_valid(body,e->e[0].document))return false;
    const char*origin=e->e[0].origin;
    return origin&&(strstr(origin,"連鎖")||strstr(origin,"明示順序"));
}
static bool universal_quant_compound(const char*q){
    UqQuery query={0};
    return uq_parse(q,&query)&&query.op!=UQ_VALUE;
}
static bool scoped_read_answer(MdChat *c,const char *input,const char *question,ReferenceDoc *doc,ReadIndex *index,EventGraph *events,MdChatReply *reply,bool record,const char *legacy_rejected){
    Work w={0};MdDecisionResult d={0};SemPlan sp={0};EventPlan ep={0};bool use_event=false,polar=false,typed_read=false,en=chat_is_english(question),context_used=false;
    DocCursor cursor={0};char *cursor_value=NULL,*coordinate_label=NULL;bool cursor_polar=false,committed_cursor=false,recorded=false,unbound_projection=false,recover_context=false,recover_reference=false,identity_stop=false;
    const char *q=question;if(en&&strlen(q)>4&&!strncmp(q,"And ",4))q+=4;
    /* Normalize only explicitly equivalent temporal interrogatives.
       Their requested temporal coordinate remains unchanged. Other
       fronted prepositions (from, to, by, etc.) retain their role. */
    if(en){
        static const struct {const char *prefix;size_t skip;} temporal[]={
            {"for how long ",4},{"in what year ",3},{"in which year ",3},
            {"on what day ",3},{"on which day ",3},{"at what time ",3}
        };
        for(size_t i=0;i<sizeof temporal/sizeof *temporal;i++)
            {
            const char *a=q,*b=temporal[i].prefix;
            while(*a&&*b&&tolower((unsigned char)*a)==tolower((unsigned char)*b)){a++;b++;}
            if(!*b){q+=temporal[i].skip;break;}
        }
    }
    Evidence shared={0};bool shared_polar=false,shared_conflict=false;bool ja_rebind=false;
    bool ok=true,complete_event_projection=false;char *resolved_q=reading_resolve_question(&c->knowledge,index,q);ReadResult rd={0};
    ok=ok&&resolved_q;if(ok)q=resolved_q;
    Evidence *e=ok?coordinate(&w,"提示資料","質問への回答"):NULL;ok=ok&&e;
    /* Explicit source region is part of the requested coordinate, not
       an optional lexical modifier. Never fall through to the full
       document when that selected region cannot establish the answer. */
    if(ok&&en&&reading_next_discourse_scope(question)){
        if(record)ok=hm_reading_commit(index,NULL,false);
        if(ok)ok=reading_next_discourse_anchor(&c->knowledge,doc->text,index,question,e,&polar);
        typed_read=e->n>0;unbound_projection=true;rd.blocked=!e->n;
        goto reading_adopt;
    }
    if(ok&&en&&(hm_valency_protection_conflict(&c->knowledge,doc->text,question)||hm_valency_growth_conflict(&c->knowledge,doc->text,question))){
        rd.conflict=true;
        goto reading_adopt;
    }
    /* An explicitly bound conditional request owns its operation, not the
       nominal anchor. Keep missing support and contradiction distinct. */
    if(ok){
        bool owned=false,conflict=false;
        ok=reading_u_condition_status(&c->knowledge,doc->text,index,question,e,&polar,&owned,&conflict);
        if(ok&&owned){
            if(e->n&&!hm_source_valid(doc->text,e->e[0].document))evidence_free(e);
            typed_read=e->n>0;unbound_projection=true;rd.blocked=!e->n;
            rd.conflict=conflict;ja_rebind=e->n==1;q=question;goto reading_adopt;
        }
    }
    /* The typed named-relation chain owns its explicit operands. */
    if(ok){
        bool owned=false,conflict=false;
        ok=reading_u_named_graph_status(&c->knowledge,doc->text,index,question,e,&polar,&owned,&conflict);
        if(ok&&owned){
            if(e->n&&!hm_source_valid(doc->text,e->e[0].document))evidence_free(e);
            typed_read=e->n>0;unbound_projection=true;rd.blocked=!e->n;
            rd.conflict=conflict;ja_rebind=e->n==1;q=question;goto reading_adopt;
        }
    }
    /* A fully parsed relative-count operation owns its semantic coordinate:
       a literal number or subset phrase cannot answer that computation.
       Insufficient/contradictory operands never fall through to retrieval. */
    if(ok&&en&&reading_growth_numeric_scope(&c->knowledge,question)){
        if(!index->hard_limited)ok=reading_growth_numeric_project(&c->knowledge,doc->text,index,question,e,&polar);
        typed_read=e->n>0;unbound_projection=true;rd.blocked=!e->n;goto reading_adopt;
    }
    if(ok&&en&&reading_growth_semantic_scope(&c->knowledge,doc->text,question)){
        if(!index->hard_limited)ok=reading_growth_semantic_project(&c->knowledge,doc->text,index,question,e,&polar);
        /* This operation matched the original request, not the normalized
           temporal alias. Retain that exact coordinate with its proof. */
        q=question;
        typed_read=e->n>0;unbound_projection=true;rd.blocked=!e->n;goto reading_adopt;
    }
    /* 日本語で明示された数量・集合・時系列の演算は、個別語彙の
       抽出へ落とさない。日本語の格・属性読解は直接証拠も確認する。 */
    if(ok&&!en&&(reading_ja_table_scope(question)||reading_ja_table_source_scope(doc->text,question))){
        if(!index->hard_limited)ok=reading_ja_table_coordinates(&c->knowledge,doc->text,index,question,e,&polar);
        typed_read=e->n>0;unbound_projection=true;rd.blocked=!e->n;q=question;goto reading_adopt;
    }
    if(ok&&!en&&reading_ja_numeric_scope(question)){
        if(!index->hard_limited)ok=reading_ja_numeric_project(&c->knowledge,doc->text,index,question,e,&polar);
        typed_read=e->n>0;unbound_projection=true;rd.blocked=!e->n;q=question;goto reading_adopt;
    }
    if(ok&&!en){
        /* Only an explicit operation owns an unanswered coordinate.
         * For overlapping owners both must establish a consistent value.
         * Independent projection may supplement but never invent proof. */
        bool gs=reading_ja_graph_scope(question),ds=reading_ja_discourse_scope(&c->knowledge,question);
        if(gs||ds){
            Evidence graph={0},discourse={0};bool gp=false,dp=false,recognized=false,contrary=false;
            if(!index->hard_limited){
                if(gs)ok=reading_ja_graph_coordinates(&c->knowledge,doc->text,index,question,&graph,&gp);
                if(ok&&ds)ok=reading_ja_discourse_status(&c->knowledge,doc->text,index,question,&discourse,&dp,&recognized,&contrary);
            }
            bool agree=!gs||!ds||(graph.n==1&&discourse.n==1&&gp==dp&&chat_equal(graph.e[0].value,discourse.e[0].value));
            if(ok&&!contrary&&agree){
                if(ds&&discourse.n==1){*e=discourse;discourse=(Evidence){0};polar=dp;ja_rebind=true;}
                else if(gs&&graph.n==1){*e=graph;graph=(Evidence){0};polar=gp;}
            }
            rd.conflict=contrary||(graph.n&&discourse.n&&!agree);
            evidence_free(&graph);evidence_free(&discourse);
            typed_read=e->n>0;unbound_projection=true;rd.blocked=!e->n;q=question;goto reading_adopt;
        }
        if(reading_ja_morphx_scope(&c->knowledge,question)){
            bool recognized=false,contrary=false;
            if(!index->hard_limited)ok=reading_ja_morphx_status(&c->knowledge,doc->text,index,question,e,&polar,&recognized,&contrary);
            if(contrary)evidence_free(e);
            typed_read=e->n>0;unbound_projection=true;rd.blocked=!e->n;rd.conflict=contrary;ja_rebind=e->n==1;q=question;goto reading_adopt;
        }
        if(!index->hard_limited){
            Evidence base={0},discourse={0};bool bp=false,dp=false,br=false,dr=false,bc=false,dc=false;
            if(reading_ja_coordinates_scope(&c->knowledge,question))ok=reading_ja_coordinates_status(&c->knowledge,doc->text,question,&base,&bp,&br,&bc);
            if(ok)ok=reading_ja_discourse_status(&c->knowledge,doc->text,index,question,&discourse,&dp,&dr,&dc);
            bool agree=!base.n||!discourse.n||(base.n==1&&discourse.n==1&&bp==dp&&chat_equal(base.e[0].value,discourse.e[0].value));
            bool conflict=bc||dc||!agree;
            if(ok&&!conflict){
                if(base.n==1){*e=base;base=(Evidence){0};polar=bp;ja_rebind=true;}
                else if(discourse.n==1){*e=discourse;discourse=(Evidence){0};polar=dp;ja_rebind=true;}
            }
            evidence_free(&base);evidence_free(&discourse);
            if(ok&&!e->n&&!conflict){
                bool recognized=false,contrary=false;
                ok=reading_ja_morphx_status(&c->knowledge,doc->text,index,question,e,&polar,&recognized,&contrary);
                if(contrary){conflict=true;evidence_free(e);}else if(e->n==1)ja_rebind=true;
            }
            if(ok&&(e->n||conflict)){typed_read=e->n>0;unbound_projection=true;rd.conflict=conflict;q=question;goto reading_adopt;}
        }
    }
    /* A complete explicit set/number operation must not collapse into
       a literal quantity or an unrelated participant. */
    if(ok&&universal_quant_compound(question)&&!index->hard_limited){
        bool recognized=false,conflict=false;
        ok=reading_u_quant_status(&c->knowledge,doc->text,index,question,e,&polar,&recognized,&conflict);
        if(ok&&(recognized||conflict)){
            typed_read=e->n>0;unbound_projection=true;rd.conflict=conflict;
            rd.blocked=!e->n;ja_rebind=e->n==1;q=question;goto reading_adopt;
        }
    }
    /* 完全節列と型付き正準個数は独立の意味操作。旧経路の部分語では
       当該操作を代替できない。全候補を既存HDSへ渡し、競合は停止する。 */
    if(ok&&en&&!index->hard_limited&&!legacy_rejected){
        bool recognized=false,conflict=false;
        ok=reading_u_event_complete_status(&c->knowledge,doc->text,index,question,e,&polar,&recognized,&conflict);
        if(ok&&(recognized||conflict)){
            if(conflict||e->n!=1||!hm_source_valid(doc->text,e->e[0].document))evidence_free(e);
            typed_read=e->n>0;unbound_projection=true;rd.blocked=!e->n;
            rd.conflict=conflict;ja_rebind=e->n==1;q=question;complete_event_projection=true;goto reading_adopt;
        }
    }
    /* Common observation and role operation precede the compatibility
       extractors; preserve canonical legacy cursor proofs where established. */
    if(ok)ok=hm_reading_query(&c->knowledge,doc->text,index,events,question,&shared,&shared_polar,&shared_conflict);
    if(ok&&legacy_rejected&&(hm_legacy_class_rejected(&c->knowledge,index->meaning,question,legacy_rejected)||hm_mental_actuality_rejected(&c->knowledge,index->meaning,question,legacy_rejected)||hm_causal_legacy_rejected(&c->knowledge,index->meaning,question,legacy_rejected)||reading_wh_privative_rejected(&c->knowledge,doc->text,question,legacy_rejected)||reading_wh_nonliteral_rejected(&c->knowledge,doc->text,question,legacy_rejected))){
        evidence_free(&shared);rd.blocked=true;unbound_projection=true;goto reading_adopt;
    }
    if(ok&&legacy_rejected&&!shared_conflict){
        ok=reading_growth_correction(&c->knowledge,doc->text,index,question,legacy_rejected,e);
        if(ok&&!e->n&&!index->hard_limited)ok=hm_valency_growth_correction(&c->knowledge,doc->text,question,legacy_rejected,e);
        if(ok&&e->n==1){polar=false;typed_read=true;unbound_projection=true;goto reading_adopt;}
        if(ok&&e->n)evidence_free(e);
    }
    if(ok&&legacy_rejected){
        ok=reading_wh_role_correction(&c->knowledge,doc->text,question,legacy_rejected,e);
        if(ok&&e->n==1){polar=false;typed_read=true;unbound_projection=true;goto reading_adopt;}
        if(ok&&e->n)evidence_free(e);
    }
    /* A complete collective/compound operation is itself one coordinate.
       Individual members cannot oppose that operation merely by having
       different values. Submit its complete proof to the unchanged
       decision engine before any single-slot compatibility reduction. */
    if(ok&&shared.n==1&&!shared_conflict&&
       (index->meaning_complete_operation||hm_reference_correction(index,&shared,shared_polar,shared_conflict,legacy_rejected))&&
       hm_source_valid(doc->text,shared.e[0].document)){
        *e=shared;shared=(Evidence){0};polar=shared_polar;typed_read=true;
        unbound_projection=true;q=question;goto reading_adopt;
    }
    if(ok&&!index->hard_limited&&!shared_conflict&&!legacy_rejected){
        Evidence discourse={0};bool recognized=false,contrary=false,p=false;
        ok=reading_u_discourse_status(&c->knowledge,doc->text,index,question,&discourse,&p,&recognized,&contrary);
        if(ok&&recognized&&!contrary&&universal_discourse_complete(&discourse,doc->text)){
            *e=discourse;discourse=(Evidence){0};polar=p;typed_read=true;
            unbound_projection=true;ja_rebind=true;q=question;goto reading_adopt;
        }
        evidence_free(&discourse);
    }
    if(ok&&strlen(q)<=CHAT_TEXT_MAX){
        DocAnswer context={0};ok=doc_graph_context_query(index->graph,question,e,&context);
        if(ok&&context.handled&&context.blocked&&!context.conflict&&!index->recent_answer&&!chat_equal(question,q)){
            /* The prior query was not established, but a complete
               explicit proposition may license an independent role
               query. It must be verified from the source, not from
               the invalid cursor. */
            evidence_free(e);free(context.focus);context=(DocAnswer){0};
        }
        if(ok&&context.handled){
            identity_stop=context.identity_blocked;
            rd.handled=true;rd.conflict=context.conflict;rd.blocked=context.blocked;rd.focus=context.focus;context.focus=NULL;
            polar=context.polar;typed_read=context_used=true;cursor=context.cursor;
            recover_context=context.blocked&&!context.conflict&&!context.identity_blocked&&!index->hard_limited;
            if((cursor.valid||cursor.ambiguous)&&!context.blocked&&!context.conflict&&e->n){
                cursor_value=chat_dup(e->e[0].value);ok=cursor_value!=NULL;cursor_polar=polar;
                for(size_t i=1;i<e->n;i++)if(!chat_equal(e->e[i].value,e->e[0].value))cursor.valid=false;
            }
            if(ok)ok=doc_graph_cursor_label(index->graph,&cursor,question,&coordinate_label);
            free(context.focus);goto reading_decide;
        }
        free(context.focus);
        DocAnswer discourse={0};
        if(ok)ok=doc_graph_discourse_query(&c->knowledge,index->graph,q,e,&discourse);
        if(ok&&discourse.handled){
            rd.handled=true;rd.conflict=discourse.conflict;rd.focus=discourse.focus;discourse.focus=NULL;
            free(discourse.focus);
            goto reading_decide;
        }
        free(discourse.focus);
        /* Explicit source-local identity bindings can reconcile all
           participant coordinates, unlike a literal slot lookup. Only
           an actual identity or lexical relation proof, or identity ambiguity, overrides legacy paths. */
        if(ok){
            DocAnswer identity={0};Evidence ie={0};
            /* Before legacy focal-string substitution, give the original
               role-bearing question its accepted source-event context. */
            if(!chat_equal(question,q)){
                ok=doc_graph_identity_query(&c->knowledge,index->graph,question,&ie,&identity);
                if(ok&&!identity.context_used){evidence_free(&ie);free(identity.focus);identity=(DocAnswer){0};}
            }
            if(ok&&!identity.context_used)ok=doc_graph_identity_query(&c->knowledge,index->graph,q,&ie,&identity);
            if(ok&&identity.context_used){
                context_used=true;ok=doc_graph_cursor_label(index->graph,&identity.cursor,question,&coordinate_label);
            }
            if(ok&&(identity.cursor.valid||identity.cursor.ambiguous)&&!identity.blocked&&!identity.conflict&&ie.n){
                cursor=identity.cursor;cursor_value=chat_dup(ie.e[0].value);ok=cursor_value!=NULL;cursor_polar=identity.polar;
                for(size_t i=1;i<ie.n;i++)if(!chat_equal(ie.e[i].value,ie.e[0].value))cursor.valid=false;
            }
            /* 構文・意味解析器が経路を観測したことと、その経路が
               回答・停止根拠を確定したことは別。根拠が一件もなく
               競合・曖昧性・適用域停止もない観測だけでは、後続の
               原文検証経路を遮断しない。 */
            if(ok&&(identity.identity_used||identity.identity_blocked||identity.lexical_used||identity.semantic_used)&&
                    (ie.n||identity.blocked||identity.conflict||identity.identity_blocked)){
                *e=ie;ie=(Evidence){0};rd.handled=identity.handled;rd.conflict=identity.conflict;
                rd.blocked=identity.blocked;identity_stop=identity.identity_blocked;rd.focus=identity.focus;identity.focus=NULL;polar=identity.polar;
                typed_read=identity.context_used||(identity.semantic_used&&(!en||identity.identity_used));
                if(en&&identity.reference_incomplete&&!identity.identity_blocked&&!identity.conflict&&!index->hard_limited&&!e->n&&!identity.context_used){
                    recover_reference=true;
                    if(!index->limited)ok=reading_reference_candidates(&c->knowledge,doc->text,q,e);
                    if(ok&&!index->limited&&!e->n)ok=reading_anaphoric_candidates(&c->knowledge,doc->text,q,e,&polar);
                    if(ok&&e->n){rd.blocked=false;typed_read=true;unbound_projection=true;}
                }
                evidence_free(&ie);free(identity.focus);goto reading_decide;
            }
            evidence_free(&ie);free(identity.focus);
        }
        if(ok)ok=reading_index_query(&c->knowledge,index,events,q,e,&rd);
        if(ok&&e->n)polar=rd.polar;
        if(ok&&rd.blocked)goto reading_decide;
        if(ok&&!e->n&&!rd.conflict)ok=sem_parse(&c->knowledge,q,&doc->focus,&sp);
        if(ok&&sp.handled&&!sp.ambiguous&&sp.count>1){
            /* Multiple coordinates retain the established structured
             * rendering and complete per-coordinate decision. */
            ok=semantic_turn(c,&sp,input,reply,&doc->passage,record);
            if(ok&&reply->resolved){
                const char *subjects[SEM_MAX]={0},*relation=NULL;size_t n=0;bool homogeneous=true;
                for(size_t i=0;i<sp.count;i++)if(sp.frames[i].op!=SEM_REVERSE){
                    subjects[n++]=sp.frames[i].subject;
                    if(!relation)relation=sp.frames[i].relation;else if(!chat_equal(relation,sp.frames[i].relation))homogeneous=false;
                }
                if(n)sem_focus_set(&doc->focus,subjects,n,homogeneous?relation:NULL);
            }
            goto reading_done;
        }
        if(ok&&sp.handled&&!sp.ambiguous&&sp.count==1){
            const SemFrame *f=&sp.frames[0];
            if(f->op==SEM_LOOKUP){
                ok=kb_collect(&doc->passage.facts,f->subject,f->relation,e);
                if(ok&&e->n&&doc->passage.skipped){
                    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)ok=false;
                    if(parts){
                        size_t n=lang_sentences(doc->text,parts,CHAT_DOCUMENT_SEGMENTS);bool qualified=false;
                        const char *label=kb_label(&c->knowledge,"relation",f->relation,en),*subject=kb_label(&c->knowledge,"entity",f->subject,en);
                        const char *const qualifiers[]={"not ","never ","may ","might "," if "," unless "," possibly "," probably ","ではない","でない","ではありません","なら","場合","かもしれ"};
                        for(size_t j=0;j<n;j++){
                            if(chat_contains(parts[j],subject)&&(chat_contains(parts[j],label)||chat_contains(parts[j],f->relation)))for(size_t z=0;z<sizeof(qualifiers)/sizeof(*qualifiers);z++)if(chat_contains(parts[j],qualifiers[z]))qualified=true;
                            free(parts[j]);
                        }
                        free(parts);if(qualified)evidence_free(e);
                    }
                }
            }
            else if(f->op==SEM_REVERSE)ok=sem_reverse(&doc->passage.facts,f,en,e);
        }
        if(ok&&!e->n&&!rd.conflict){
            ok=event_plan(&c->knowledge,q,events,&ep);
            if(ok&&!ep.handled)ok=event_followup(events,q,&ep);
            if(ok&&ep.handled&&!ep.ambiguous&&ep.count==1&&ep.frames[0].ask!=-2){
                use_event=true;polar=ep.frames[0].ask==-1;
                ok=event_query(&c->knowledge,events,&ep.frames[0],e);
            }
        }
        if(ok&&!e->n&&!rd.conflict){
            DocAnswer da={0};ok=doc_graph_query(&c->knowledge,index->graph,q,e,&da);
            if(ok&&(da.cursor.valid||da.cursor.ambiguous)&&!da.blocked&&!da.conflict&&e->n){
                free(cursor_value);cursor=da.cursor;cursor_value=chat_dup(e->e[0].value);ok=cursor_value!=NULL;cursor_polar=da.polar;
                for(size_t i=1;i<e->n;i++)if(!chat_equal(e->e[i].value,e->e[0].value))cursor.valid=false;
            }
            if(ok&&(e->n||da.conflict||da.blocked)){
                rd.conflict=da.conflict;rd.blocked=da.blocked;identity_stop=da.identity_blocked;polar=da.polar;use_event=false;
                if(en&&da.reference_incomplete&&!da.identity_blocked&&!da.conflict&&!index->hard_limited&&!e->n)recover_reference=true;
                free(rd.focus);rd.focus=da.focus;da.focus=NULL;
            }
            free(da.focus);
        }
        if(ok&&!e->n&&!rd.blocked&&!rd.conflict&&shared.n&&!shared_conflict){
            *e=shared;shared=(Evidence){0};polar=shared_polar;
            typed_read=true;use_event=false;unbound_projection=true;q=question;
        }
        if(ok&&en&&!e->n&&!rd.blocked&&!rd.conflict){
            ok=reading_polar_exact(&c->knowledge,doc->text,q,e);
            if(ok&&e->n){typed_read=true;polar=true;use_event=false;}
            else if(ok){
                char *focus=NULL;ok=reading_span_query(&c->knowledge,doc->text,q,e,&focus);
                bool projected_polar=false;
                if(ok&&!e->n){free(focus);focus=NULL;ok=reading_clause_projection(&c->knowledge,doc->text,q,e,&focus,false);}
                if(ok&&!e->n){free(focus);focus=NULL;ok=reading_clause_projection(&c->knowledge,doc->text,q,e,&focus,true);projected_polar=e->n>0;}
                if(ok&&e->n){typed_read=true;polar=projected_polar;use_event=false;if(focus){free(rd.focus);rd.focus=focus;focus=NULL;}}
                free(focus);
            }
        }
    }
    if(ok&&en&&!e->n&&!rd.blocked&&!rd.conflict){
        DocAnswer paraphrase={0};
        ok=doc_graph_paraphrase_query(&c->knowledge,index->graph,q,e,&paraphrase);
        if(ok&&e->n){typed_read=true;polar=paraphrase.polar;use_event=false;
            free(rd.focus);rd.focus=paraphrase.focus;paraphrase.focus=NULL;
        }
        free(paraphrase.focus);
    }
    if(ok&&en&&!e->n&&!rd.blocked&&!rd.conflict){
        bool projected_polar=false;ok=reading_expanded_query(&c->knowledge,doc->text,q,e,&projected_polar);
        if(ok&&e->n){typed_read=true;polar=projected_polar;use_event=false;}
    }
    if(ok&&en&&!e->n&&!rd.blocked&&!rd.conflict){
        ok=doc_graph_anchor_query(&c->knowledge,index->graph,q,e);
        if(ok&&e->n){typed_read=true;polar=false;use_event=false;}
    }

    if(ok&&en&&!e->n&&!rd.blocked&&!rd.conflict){
        ok=doc_graph_nominal_relation_query(index->graph,q,e);
        if(ok&&e->n){typed_read=true;polar=false;use_event=false;}
    }
    if(ok&&en&&!e->n&&!rd.blocked&&!rd.conflict){
        ok=doc_graph_semantic_roles(&c->knowledge,index->graph,q,e);
        if(ok&&e->n){typed_read=true;polar=false;use_event=false;}
    }
    if(ok&&en&&!e->n&&!rd.blocked&&!rd.conflict){
        ok=doc_graph_auxiliary_roles(&c->knowledge,index->graph,q,e);
        if(ok&&e->n){typed_read=true;polar=false;use_event=false;}
    }
    if(ok&&en&&!e->n&&!rd.blocked&&!rd.conflict){
        ok=doc_graph_relative_question(&c->knowledge,index->graph,q,e);
        if(ok&&e->n){typed_read=true;polar=false;use_event=false;}
    }
    if(ok&&en&&!e->n&&!rd.blocked&&!rd.conflict){
        ok=doc_graph_open_event(&c->knowledge,index->graph,q,e);
        if(ok&&e->n){typed_read=true;polar=false;use_event=false;}
    }
    if(ok&&en&&!e->n&&!rd.blocked&&!rd.conflict){
        ok=doc_graph_role_polar(&c->knowledge,index->graph,q,e);
        if(ok&&e->n){typed_read=true;polar=true;use_event=false;}
    }
    if(ok&&en&&!e->n&&!rd.blocked&&!rd.conflict){
        ok=doc_graph_reparse_query(&c->knowledge,doc->text,q,e);
        if(ok&&e->n){typed_read=true;polar=false;use_event=false;}
    }
    if(ok&&en&&!e->n&&!rd.blocked&&!rd.conflict&&!chat_equal(question,q)){
        /* A focal substitution is a candidate interpretation, not a
           replacement of the original wording. A source-local pronoun
           coordinate can establish the literal question independently. */
        bool literal_polar=false;
        ok=reading_expanded_query(&c->knowledge,doc->text,question,e,&literal_polar);
        if(ok&&e->n){typed_read=true;polar=literal_polar;use_event=false;}
    }
    if(ok&&en&&!e->n&&!rd.blocked&&!rd.conflict){
        char *alternate=reading_question_reference(&c->knowledge,index,question);
        if(alternate){
            bool alt_polar=false;
            ok=reading_polar_exact(&c->knowledge,doc->text,alternate,e);alt_polar=e->n>0;
            if(ok&&!e->n){ok=doc_graph_anchor_query(&c->knowledge,index->graph,alternate,e);alt_polar=false;}
            if(ok&&!e->n)ok=reading_expanded_query(&c->knowledge,doc->text,alternate,e,&alt_polar);
            if(ok&&!e->n){char *focus=NULL;ok=reading_span_query(&c->knowledge,doc->text,alternate,e,&focus);free(focus);}
            if(ok&&e->n){typed_read=true;polar=alt_polar;use_event=false;free(resolved_q);resolved_q=alternate;q=resolved_q;alternate=NULL;}
            free(alternate);
        }
    }

    if(ok&&en&&!e->n&&!rd.blocked&&!rd.conflict){
        DocAnswer extracted={0};
        ok=reading_semantic_candidates(&c->knowledge,index->graph,doc->text,q,e,&extracted);
        if(ok&&e->n){typed_read=true;polar=extracted.polar;use_event=false;
            if(extracted.focus){free(rd.focus);rd.focus=extracted.focus;extracted.focus=NULL;}}
        if(extracted.conflict||extracted.blocked){rd.conflict=extracted.conflict;rd.blocked=extracted.blocked;identity_stop|=extracted.identity_blocked;}
        free(extracted.focus);
    }
    if(ok&&en&&!e->n&&!rd.blocked&&!rd.conflict){
        char *bound=reading_question_reference(&c->knowledge,index,question);
        if(bound&&!chat_equal(bound,q)){
            DocAnswer extracted={0};
            ok=reading_semantic_candidates(&c->knowledge,index->graph,doc->text,bound,e,&extracted);
            if(ok&&e->n){typed_read=true;polar=extracted.polar;use_event=false;
                free(resolved_q);resolved_q=bound;q=resolved_q;bound=NULL;
                if(extracted.focus){free(rd.focus);rd.focus=extracted.focus;extracted.focus=NULL;}}
            free(extracted.focus);
        }
        free(bound);
    }

    if(ok&&en&&!e->n&&!rd.blocked&&!rd.conflict){
        DocAnswer extracted={0};ok=reading_abbreviation_query(&c->knowledge,doc->text,q,e,&extracted);
        if(ok&&e->n){
            typed_read=true;polar=extracted.polar;use_event=false;
            /* 別字句化されたグラフの根拠は回答を支持するが、その
               グラフの参加者・事象位置を元のグラフへ移植しない。 */
            unbound_projection=true;
        }
        free(extracted.focus);
    }

    if(ok&&en&&!e->n&&!rd.blocked&&!rd.conflict){
        ok=reading_quantity_reason(&c->knowledge,index,events,q,e);
        if(ok&&e->n){typed_read=true;polar=false;use_event=false;unbound_projection=true;}
    }

    if(ok&&en&&!e->n&&!rd.blocked&&!rd.conflict){
        DocAnswer extra={0};ok=reading_extended_graph_query(&c->knowledge,index,doc->text,q,e,&extra);
        if(ok&&e->n){typed_read=true;polar=extra.polar;use_event=false;unbound_projection=true;}
        free(extra.focus);
    }

reading_decide:
    /* A previously incomplete derived index is not an absence proof.
       Recover through shared coordinates, never across explicit identity
       ambiguity or a genuine evidence conflict. */
    if(ok&&!e->n&&!rd.conflict&&shared.n&&!shared_conflict&&!index->hard_limited&&
       ((!identity_stop&&(!rd.blocked||recover_context||recover_reference||er_explicit(question)))||hm_reading_bound(index))){
        *e=shared;shared=(Evidence){0};polar=shared_polar;typed_read=true;
        use_event=false;unbound_projection=true;rd.blocked=false;q=question;
        free(rd.focus);rd.focus=NULL;free(cursor_value);cursor_value=NULL;cursor=(DocCursor){0};
    }
    if(ok&&en&&!polar&&!rd.conflict&&!rd.blocked&&reading_object_role_mismatch(&c->knowledge,q,e)){
        evidence_free(e);free(rd.focus);rd.focus=NULL;free(cursor_value);cursor_value=NULL;cursor=(DocCursor){0};
        unbound_projection=false;
        DocAnswer extracted={0};ok=reading_semantic_candidates(&c->knowledge,index->graph,doc->text,q,e,&extracted);
        if(ok&&e->n&&reading_object_role_mismatch(&c->knowledge,q,e))evidence_free(e);
        typed_read=e->n>0;polar=extracted.polar;use_event=false;
        rd.conflict=extracted.conflict;rd.blocked=extracted.blocked;rd.focus=extracted.focus;
    }
    if(ok&&en&&!e->n&&!rd.conflict&&!rd.blocked){
        bool projected_polar=false;
        ok=reading_modular_fallback(&c->knowledge,doc->text,index,question,q,e,&projected_polar,rd.blocked);
        if(ok&&e->n){
            typed_read=true;polar=projected_polar;use_event=false;unbound_projection=true;
            rd.blocked=false;free(rd.focus);rd.focus=NULL;free(cursor_value);cursor_value=NULL;cursor=(DocCursor){0};
        }
    }
    if(ok&&en&&!e->n&&!rd.conflict&&(!rd.blocked||recover_reference||recover_context)){
        bool projected_polar=false;
        ok=reading_wide_fallback(&c->knowledge,doc->text,index,question,e,&projected_polar,rd.blocked&&recover_context);
        if(ok&&e->n){
            typed_read=true;polar=projected_polar;use_event=false;unbound_projection=true;
            rd.blocked=false;free(rd.focus);rd.focus=NULL;free(cursor_value);cursor_value=NULL;cursor=(DocCursor){0};
        }
    }
    /* The existing routes keep precedence. A limited derived index is
       not a proof of absence. An independent source proof may be supplied
       only when identity/semantic conflict did not stop it. */
    if(ok&&en&&!e->n&&!rd.conflict&&!identity_stop&&!index->hard_limited&&
        (!rd.blocked||recover_context||recover_reference||index->limited||doc_graph_source_limited(index->graph))){
        bool projected_polar=false;
        ok=reading_exp_route(&c->knowledge,doc->text,index,question,e,&projected_polar,rd.blocked&&recover_context,rd.blocked);
        if(ok&&e->n){
            typed_read=true;polar=projected_polar;use_event=false;unbound_projection=true;
            rd.blocked=false;free(rd.focus);rd.focus=NULL;free(cursor_value);cursor_value=NULL;cursor=(DocCursor){0};
        }
    }
    /* A failed derived parse is not an assertion that the requested
       relation is absent. Only independently source-grounded providers
       run here; an actual evidence conflict still stops adoption. A
       blocked identity can be recovered only by a context provider,
       unless the original question already identifies its operands. */
    if(ok&&en&&!e->n&&!rd.conflict&&!index->hard_limited){
        bool projected_polar=false;
        ok=reading_exp4_route(&c->knowledge,doc->text,index,question,e,&projected_polar,
            identity_stop&&!er_explicit(question));
        if(ok&&e->n){
            typed_read=true;polar=projected_polar;use_event=false;unbound_projection=true;
            rd.blocked=false;free(rd.focus);rd.focus=NULL;free(cursor_value);cursor_value=NULL;cursor=(DocCursor){0};
        }
    }
    if(ok&&en&&!e->n&&!rd.conflict&&!index->hard_limited){
        bool projected_polar=false;
        ok=reading_exp5_route(&c->knowledge,doc->text,index,question,e,&projected_polar,
            identity_stop&&!er_explicit(question));
        if(ok&&!e->n&&!rd.blocked&&!identity_stop)ok=reading_exp6_wh_conjunction(&c->knowledge,doc->text,index,question,e,&projected_polar);
        if(ok&&e->n){
            typed_read=true;polar=projected_polar;use_event=false;unbound_projection=true;
            rd.blocked=false;free(rd.focus);rd.focus=NULL;free(cursor_value);cursor_value=NULL;cursor=(DocCursor){0};
        }
    }
    if(ok&&en&&!e->n&&!rd.conflict&&!rd.blocked&&!identity_stop&&!index->hard_limited){
        bool projected_polar=false;
        ok=reading_polar_growth(&c->knowledge,doc->text,question,e,&projected_polar);
        if(ok&&!e->n)ok=reading_wh_growth(&c->knowledge,doc->text,question,e,&projected_polar);
        if(ok&&e->n){typed_read=true;polar=projected_polar;use_event=false;unbound_projection=true;
            free(rd.focus);rd.focus=NULL;free(cursor_value);cursor_value=NULL;cursor=(DocCursor){0};}
    }
    /* Further grounded providers only supplement an unestablished route.
       They adjudicate no answer themselves; all evidence enters decide(). */
    if(ok&&en&&!e->n&&!rd.conflict&&!index->hard_limited){
        bool projected_polar=false;
        ok=reading_growth_route(&c->knowledge,doc->text,index,question,e,&projected_polar,
            identity_stop&&!er_explicit(question));
        if(ok&&e->n){
            typed_read=true;polar=projected_polar;use_event=false;unbound_projection=true;
            rd.blocked=false;free(rd.focus);rd.focus=NULL;free(cursor_value);cursor_value=NULL;cursor=(DocCursor){0};
        }
    }
    /* Broad source profiles remain subordinate to established grounded
       results and cannot bypass a conflicting shared observation. */
    if(ok&&en&&!e->n&&!rd.conflict&&!shared_conflict&&!identity_stop&&!index->hard_limited){
        bool projected_polar=false;
        ok=reading_score_profile(&c->knowledge,doc->text,index,question,e,&projected_polar);
        if(ok&&e->n){
            typed_read=true;polar=projected_polar;use_event=false;unbound_projection=true;
            rd.blocked=false;free(rd.focus);rd.focus=NULL;free(cursor_value);cursor_value=NULL;cursor=(DocCursor){0};
        }
    }
    if(ok&&!en&&!e->n&&!rd.conflict&&!identity_stop&&!index->hard_limited){
        bool projected_polar=false;
        ok=reading_ja_graph_coordinates(&c->knowledge,doc->text,index,question,e,&projected_polar);
        if(ok&&e->n){typed_read=true;polar=projected_polar;use_event=false;unbound_projection=true;rd.blocked=false;
            free(rd.focus);rd.focus=NULL;free(cursor_value);cursor_value=NULL;cursor=(DocCursor){0};}
    }
    if(ok&&!en&&!e->n&&!rd.conflict&&!rd.blocked){
        ok=reading_document_overview(&c->knowledge,doc->text,question,e);
        if(ok&&e->n){
            typed_read=true;polar=false;use_event=false;unbound_projection=true;
            free(rd.focus);rd.focus=NULL;free(cursor_value);cursor_value=NULL;cursor=(DocCursor){0};
        }
    }
    if(ok&&en&&e->n&&!polar&&!rd.conflict&&!rd.blocked){
        Evidence corrected={0};
        ok=reading_next_role_correction(&c->knowledge,doc->text,index,question,e,&corrected);
        if(ok&&corrected.n){
            evidence_free(e);*e=corrected;corrected=(Evidence){0};typed_read=true;use_event=false;unbound_projection=true;
            free(rd.focus);rd.focus=NULL;free(cursor_value);cursor_value=NULL;cursor=(DocCursor){0};
        }
        evidence_free(&corrected);
    }
    if(ok&&en&&e->n&&!polar&&!rd.conflict&&!rd.blocked){
        Evidence corrected={0};
        ok=reading_exp5_role_correction(&c->knowledge,doc->text,index,question,e,&corrected);
        if(ok&&!corrected.n)ok=reading_exp6_conj_correction(&c->knowledge,doc->text,index,question,e,&corrected);
        if(ok&&corrected.n){
            evidence_free(e);*e=corrected;corrected=(Evidence){0};typed_read=true;use_event=false;unbound_projection=true;
            free(rd.focus);rd.focus=NULL;free(cursor_value);cursor_value=NULL;cursor=(DocCursor){0};
        }
        evidence_free(&corrected);
    }
    /* New independent semantic projections supplement unestablished
       coordinates, not accepted values. Identity ambiguity, explicit
       source-region restrictions and contradictions remain binding. */
    if(ok&&!e->n&&!rd.conflict&&!shared_conflict&&!identity_stop&&!index->hard_limited&&!reading_next_discourse_scope(question)&&!legacy_rejected){
        bool projected=false,conflict=false;
        ok=universal_read_candidate(&c->knowledge,doc->text,index,question,e,&projected,&conflict);
        if(ok&&(e->n||conflict)){
            polar=projected;typed_read=e->n>0;use_event=false;unbound_projection=true;
            rd.blocked=!e->n;rd.conflict=conflict;ja_rebind=e->n==1;q=question;
            free(rd.focus);rd.focus=NULL;free(cursor_value);cursor_value=NULL;cursor=(DocCursor){0};
        }
    }
reading_adopt:
    /* Correct a proved reference placeholder or a non-composed quantity
       independently, without assigning a new decision authority. */
    if(ok&&en&&e->n==1&&!polar&&!rd.conflict&&!shared_conflict&&!rd.blocked&&!identity_stop&&!complete_event_projection&&
       !reading_next_discourse_scope(question)){
        Evidence corrected={0};
        ok=reading_growth_correction(&c->knowledge,doc->text,index,question,e->e[0].value,&corrected);
        if(ok&&!corrected.n&&!index->hard_limited)ok=hm_valency_growth_correction(&c->knowledge,doc->text,question,e->e[0].value,&corrected);
        if(ok&&corrected.n==1){
            evidence_free(e);*e=corrected;corrected=(Evidence){0};typed_read=true;use_event=false;unbound_projection=true;
            free(rd.focus);rd.focus=NULL;free(cursor_value);cursor_value=NULL;cursor=(DocCursor){0};
        }
        evidence_free(&corrected);
    }
    /* Contradictory shared proof candidates are submitted to the same
       decision authority if no compatibility route established a value. */
    if(ok&&!e->n&&!rd.conflict&&!identity_stop&&!rd.blocked&&shared.n&&shared_conflict){
        *e=shared;shared=(Evidence){0};polar=shared_polar;rd.conflict=true;
        typed_read=true;use_event=false;unbound_projection=true;
    }
    if(ok)ok=decide(c,&w,&d);
    if(ok){
        reply->decision_actions=d.actions;reply->resolved=d.closed&&d.count==1&&d.items[0].value_count==1;
        if(reply->resolved){
            const char *v=d.items[0].values[0];
            reply->text=chat_dup(polar?(chat_equal(v,"一致")?tr(en,"はい","Yes"):tr(en,"いいえ","No")):v);
            if(rd.focus&&!unbound_projection)ok=reading_focus(index,rd.focus);
            if(!unbound_projection&&rd.event_focus_valid&&rd.event_focus<events->count){events->focus=rd.event_focus;events->focus_valid=true;events->used=true;}
            if(use_event){
                event_focus_query(events,&ep.frames[0]);
                const EventFrame *f=&ep.frames[0];const char *focus=f->ask==EV_AGENT?v:f->role[EV_AGENT];
                if(ok&&focus&&!strchr(focus,','))ok=reading_focus(index,focus);
            }
            else if(!unbound_projection&&sp.count==1&&sp.frames[0].op==SEM_LOOKUP){
                const char *focus[]={sp.frames[0].subject};sem_focus_set(&doc->focus,focus,1,sp.frames[0].relation);
            }
            if(reply->text){
                /* A context-dependent label keeps identical elliptical
                   questions about different events distinct in authorship. */
                if(context_used&&!coordinate_label){
                    ChatBuf label={0};cb_fmt(&label,"%s (source event unresolved as a single coordinate)",question);
                    coordinate_label=cb_take(&label);ok=ok&&coordinate_label;
                }
                const char *record_question=coordinate_label?coordinate_label:q;
                if(typed_read){
                    for(size_t i=0;i<e->n&&ok;i++)if(chat_equal(e->e[i].value,v))ok=result_add_source_answer(&c->pending_result,record_question,reply->text,e->e[i].origin,e->e[i].document);
                    c->pending_result.complete=ok;
                }else{
                    ChatBuf proof={0};for(size_t i=0;i<e->n;i++){if(i)cb_add(&proof,"\n");cb_add(&proof,e->e[i].document);}
                    char *origin=cb_take(&proof);
                    ok=ok&&origin&&result_add(&c->pending_result,RESULT_ANALYSIS,"supplied passage","answer",reply->text,origin,true);free(origin);c->pending_result.complete=ok;
                }
                if(ok){ok=reading_record(index,record_question,reply->text,v,e);recorded=true;}
                if(ok&&(cursor.valid||cursor.ambiguous)&&cursor_value&&cursor_polar==polar&&chat_equal(cursor_value,v)){
                    doc_graph_cursor_commit(index->graph,&cursor);committed_cursor=true;
                }
                if(ok&&!committed_cursor&&!unbound_projection){
                    DocCursor fallback={0};ok=doc_graph_cursor_from_evidence(index->graph,e,v,polar,&fallback);
                    if(ok&&(fallback.valid||fallback.ambiguous)){doc_graph_cursor_commit(index->graph,&fallback);committed_cursor=true;}
                }
            }
        }else reply->text=chat_dup((rd.conflict||d.items[0].kind==MD_DECISION_CONFLICT)?tr(en,"資料の記述が競合し、回答を確定できません。","The passage contains conflicting evidence; the answer cannot be established."):tr(en,"資料から回答を確定できません。","The answer cannot be established from the passage."));
        ok=ok&&reply->text!=NULL;if(ok&&record)history_add(c,input,reply->text);
    }
reading_done:
    /* 回答そのものは採用結果・会話履歴に保持済み。recent_answer
       は後続質問に代入できる座標に限る。別グラフの根拠から得た
       値でも元の事象との対応が未観測なら、独立の原文照合を要求。 */
    if(ok&&record)ok=hm_reading_commit(index,reply->text,reply->resolved);
    if(ok&&record)ok=reading_recent(&c->knowledge,index,doc->text,q,
        reply->resolved&&(!unbound_projection||ja_rebind)?reply->text:NULL);
    if(!ok||!reply->resolved||unbound_projection){DocCursor blocked={0};blocked.ambiguous=true;doc_graph_cursor_commit(index->graph,&blocked);}
    else if(!committed_cursor)doc_graph_cursor_commit(index->graph,NULL);
    if(ok&&reply->resolved&&!recorded)ok=reading_record_results(index,&c->pending_result);
    free(cursor_value);free(coordinate_label);evidence_free(&shared);
    reading_result_free(&rd);free(resolved_q);sem_plan_free(&sp);event_plan_free(&ep);work_free(&w);md_decision_result_free(&d);
    if(!ok)md_chat_reply_free(reply);
    return ok;
}
bool reading_legacy_wide_fallback(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool);
#include "chat_exp3_legacy_scope.inc"
#include "chat_exp3_legacy_lane.inc"
bool reading_request_form(const char*);
bool reading_scope_acknowledgment(const char*);
bool reading_scope_continuation(const Knowledge*,const char*,const ReadIndex*,const char*);
static bool reading_turn(MdChat *c,const char *input,MdChatReply *reply,bool *handled){
    char *body=NULL,*question=NULL;bool fresh=false;
    if(!passage_request(input,&body,&question,&fresh))return false;
    *handled=fresh||(c->reading_active&&(passage_question(input)||reading_request_form(input)||reading_ja_table_scope(input)||reading_ja_table_source_scope(c->reading.text,input)||reading_ja_numeric_scope(input)||reading_ja_graph_scope(input)||reading_ja_discourse_scope(&c->knowledge,input)||reading_ja_coordinates_scope(&c->knowledge,input)||reading_ja_morphx_scope(&c->knowledge,input)||reading_scope_continuation(&c->knowledge,c->reading.text,&c->reading_index,input)||reading_exp4_ctx_scope(&c->knowledge,c->reading.text,&c->reading_index,input)));
    if(!*handled){c->legacy_reading_active=false;if(!reading_scope_acknowledgment(input))c->reading_active=false;return true;}
    if(!fresh){question=chat_trim(input);if(!question)return false;}
    ReferenceDoc next={0};EventGraph *events=fresh?calloc(1,sizeof(*events)):&c->reading_events;
    ReferenceDoc *doc=fresh?&next:&c->reading;bool ok=events!=NULL;
    ReadIndex next_index={0},*index=fresh?&next_index:&c->reading_index;
    if(fresh&&ok)ok=reference_build(&c->knowledge,body,doc)&&reading_index_build(&c->knowledge,body,index,events);
    MdChatReply legacy_reply={0};ResultSet legacy_result={0};
    bool legacy_owned=fresh||(c->legacy_reading_active&&passage_question(input));
    if(ok&&legacy_owned)ok=reading_legacy_preview(c,input,body,question,fresh,&legacy_reply,&legacy_result);
    else if(!legacy_owned)c->legacy_reading_active=false;
    bool use_legacy=false;if(ok)ok=reading_legacy_priority(c,doc,index,question,&legacy_reply,&use_legacy);
    if(ok&&use_legacy){
        Evidence candidate={0};bool p=false,owned=false,conflict=false;
        ok=reading_u_condition_status(&c->knowledge,doc->text,index,question,&candidate,&p,&owned,&conflict);
        if(owned)use_legacy=false;
        evidence_free(&candidate);
    }
    /* Explicit graph ownership or contradictory source paths must also
       reach the ordinary answer gate, even when legacy previews resolve. */
    if(ok&&use_legacy){
        Evidence candidate={0};bool p=false,owned=false,conflict=false;
        ok=reading_u_named_graph_status(&c->knowledge,doc->text,index,question,&candidate,&p,&owned,&conflict);
        if(ok&&owned){
            if(conflict||candidate.n!=1||!hm_source_valid(doc->text,candidate.e[0].document))use_legacy=false;
            else {
                const char*v=p?(chat_equal(candidate.e[0].value,"一致")?tr(chat_is_english(question),"はい","Yes"):tr(chat_is_english(question),"いいえ","No")):candidate.e[0].value;
                if(!chat_equal(v,legacy_reply.text))use_legacy=false;
            }
        }
        evidence_free(&candidate);
    }
    if(ok&&use_legacy&&!index->hard_limited&&universal_quant_compound(question)){
        Evidence candidate={0};bool p=false,r=false,conflict=false;
        ok=reading_u_quant_status(&c->knowledge,doc->text,index,question,&candidate,&p,&r,&conflict);
        if(conflict||(r&&!candidate.n))use_legacy=false;
        else if(r&&candidate.n==1){
            const char*v=p?(chat_equal(candidate.e[0].value,"一致")?tr(chat_is_english(question),"はい","Yes"):tr(chat_is_english(question),"いいえ","No")):candidate.e[0].value;
            if(!chat_equal(v,legacy_reply.text))use_legacy=false;
        }
        evidence_free(&candidate);
    }
    if(ok&&use_legacy&&!index->hard_limited){
        Evidence candidate={0};bool p=false,r=false,conflict=false;
        ok=reading_u_discourse_status(&c->knowledge,doc->text,index,question,&candidate,&p,&r,&conflict);
        if(ok&&r&&!conflict&&universal_discourse_complete(&candidate,doc->text)){
            const char*v=p?(chat_equal(candidate.e[0].value,"一致")?tr(chat_is_english(question),"はい","Yes"):tr(chat_is_english(question),"いいえ","No")):candidate.e[0].value;
            if(!chat_equal(v,legacy_reply.text))use_legacy=false;
        }
        evidence_free(&candidate);
    }
    /* 完全な原文射影と旧応答の表面が異なるときだけ、通常採否へ戻す。 */
    if(ok&&use_legacy&&!index->hard_limited){
        Evidence candidate={0};bool p=false,recognized=false,conflict=false;
        ok=reading_u_event_complete_status(&c->knowledge,doc->text,index,question,&candidate,&p,&recognized,&conflict);
        if(conflict||(recognized&&(candidate.n!=1||!hm_source_valid(doc->text,candidate.e[0].document)||strcmp(candidate.e[0].value,legacy_reply.text))))use_legacy=false;
        evidence_free(&candidate);
    }
    bool ja_legacy_conflict=false;
    if(ok&&use_legacy&&!chat_is_english(question)&&!index->hard_limited&&reading_ja_coordinates_scope(&c->knowledge,question)){
        Evidence candidate={0};bool p=false,recognized=false;
        ok=reading_ja_coordinates_status(&c->knowledge,doc->text,question,&candidate,&p,&recognized,&ja_legacy_conflict);
        evidence_free(&candidate);
    }
    if(ok&&use_legacy&&!chat_is_english(question)&&!index->hard_limited){
        Evidence candidate={0};bool p=false,recognized=false,contrary=false;
        ok=reading_ja_discourse_status(&c->knowledge,doc->text,index,question,&candidate,&p,&recognized,&contrary);
        if(contrary)ja_legacy_conflict=true;
        evidence_free(&candidate);
    }
    if(ok&&use_legacy&&!ja_legacy_conflict&&!reading_ja_table_scope(question)&&!reading_ja_table_source_scope(doc->text,question)&&!reading_ja_morphx_scope(&c->knowledge,question)&&!reading_ja_graph_scope(question)&&!reading_ja_discourse_scope(&c->knowledge,question)&&!reading_ja_numeric_scope(question)&&!reading_growth_numeric_scope(&c->knowledge,question)&&!reading_growth_semantic_scope(&c->knowledge,doc->text,question)&&!hm_valency_protection_conflict(&c->knowledge,doc->text,question)&&!hm_valency_growth_conflict(&c->knowledge,doc->text,question)){
        /* Even compatibility-preserved results pass the shared meaning
           observation and proof operation. Never change a known accepted
           result merely because a new parser has a different hypothesis.
           Retain the migration observation separately from the decision. */
        Evidence common={0};bool polar=false,conflict=false;
        ok=hm_reading_query(&c->knowledge,doc->text,index,events,question,&common,&polar,&conflict);
        if(ok){
            index->meaning_legacy_checked++;
            if(!common.n&&!conflict)index->meaning_legacy_unobserved++;
            else if(common.n==1&&!conflict){
                const char*v=common.e[0].value;
                if(polar)v=chat_equal(v,"一致")?tr(chat_is_english(question),"はい","Yes"):tr(chat_is_english(question),"いいえ","No");
                if(chat_equal(v,legacy_reply.text))index->meaning_legacy_agreed++;
                else index->meaning_legacy_different++;
            }else index->meaning_legacy_different++;
        }
        bool complete_chain=ok&&index->meaning_complete_operation&&common.n==1&&!conflict&&
            common.e[0].version&&(chat_equal(common.e[0].version,"hds-relation-chain-v1")||chat_equal(common.e[0].version,"hds-mental-report-v1")||chat_equal(common.e[0].version,"hds-calendar-unit-conversion-v1")||chat_equal(common.e[0].version,"hds-causal-growth-v2")||chat_equal(common.e[0].version,"hds-context-reference-v2")||
            chat_equal(common.e[0].version,"hds-document-meaning-v2")||
            (chat_equal(common.e[0].version,"hds-semantic-reconstruction-v1")&&
             hm_semantic_reconstruction_legacy_rejected(&c->knowledge,index->meaning,question,legacy_reply.text)))&&
            hm_source_valid(doc->text,common.e[0].document);
        /* Preserve a semantically identical accepted infinitive surface.
           The complete mental operation establishes its role, not a
           requirement to remove the explicit infinitive marker. */
        if(complete_chain&&chat_equal(common.e[0].version,"hds-mental-report-v1")&&
           legacy_reply.text&&!strncmp(legacy_reply.text,"to ",3)&&
           chat_equal(legacy_reply.text+3,common.e[0].value))complete_chain=false;
        Evidence wh_correction={0};
        if(ok)ok=reading_wh_role_correction(&c->knowledge,doc->text,question,legacy_reply.text,&wh_correction);
        bool wh_corrected=ok&&wh_correction.n==1;evidence_free(&wh_correction);
        Evidence growth_correction={0};
        if(ok&&!conflict)ok=reading_growth_correction(&c->knowledge,doc->text,index,question,legacy_reply.text,&growth_correction);
        if(ok&&!conflict&&!growth_correction.n&&!index->hard_limited)ok=hm_valency_growth_correction(&c->knowledge,doc->text,question,legacy_reply.text,&growth_correction);
        bool growth_corrected=ok&&growth_correction.n==1;evidence_free(&growth_correction);
        bool correction=ok&&(growth_corrected||wh_corrected||hm_reference_correction(index,&common,polar,conflict,legacy_reply.text)||complete_chain||hm_legacy_class_rejected(&c->knowledge,index->meaning,question,legacy_reply.text)||hm_mental_actuality_rejected(&c->knowledge,index->meaning,question,legacy_reply.text)||hm_causal_legacy_rejected(&c->knowledge,index->meaning,question,legacy_reply.text)||reading_wh_privative_rejected(&c->knowledge,doc->text,question,legacy_reply.text)||reading_wh_nonliteral_rejected(&c->knowledge,doc->text,question,legacy_reply.text));
        evidence_free(&common);
        if(correction){
            ok=scoped_read_answer(c,input,question,doc,index,events,reply,true,legacy_reply.text);
        }else{
            if(ok)ok=hm_reading_commit(index,legacy_reply.text,legacy_reply.resolved);
            if(ok)ok=reading_legacy_sync(c,doc,index,events,&legacy_result);
            if(ok){*reply=legacy_reply;legacy_reply=(MdChatReply){0};history_add(c,input,reply->text);}
        }
    }else if(ok)ok=scoped_read_answer(c,input,question,doc,index,events,reply,true,NULL);
    md_chat_reply_free(&legacy_reply);result_free(&legacy_result);
    if(ok&&fresh&&doc->text){
        reference_free(&c->reading);event_graph_free(&c->reading_events);reading_index_free(&c->reading_index);
        c->reading=next;next=(ReferenceDoc){0};c->reading_events=*events;*events=(EventGraph){0};c->reading_index=next_index;next_index=(ReadIndex){0};
    }
    if(ok)c->reading_active=c->reading.text!=NULL;
    if(fresh&&events){event_graph_free(events);free(events);}reference_free(&next);reading_index_free(&next_index);
    free(body);free(question);return ok;
}

/* Explicit prior-output formatting is an ownership operation, not a
 * fresh topic. Keep the prior document when the conjunction is impossible. */
static bool contract_adds_content(const OutContract *c){
    if(c->prefix||c->suffix)return true;
    for(size_t j=0;j<c->rule_count;j++)if((c->rules[j].measure>=OM_PREFIX&&c->rules[j].measure!=OM_PARA_DIVIDER)&&c->rules[j].range.min)return true;
    return false;
}
/* The displayed provenance label is generated by the product, not the
 * user's content. For English lexical controls, localize that exact
 * terminal label only when an adopted typed result confirms its origin. */
static char *localized_result_surface(const ResultSet *r,const OutContract *contract,const char *source){
    if(!r||!r->complete||r->n!=1||!contract->english||!source)return NULL;
    const struct {const char *origin,*label;} known[]={
        {"内蔵一般知識（編集版）","Edited built-in general knowledge"},
        {"数式評価（C計算）","Native C expression evaluation"}
    };
    const char *marker=strstr(source,"\nEvidence: ");
    if(!marker||strchr(marker+1,'\n'))return NULL;
    const char *origin=marker+11;
    for(size_t j=0;j<sizeof known/sizeof *known;j++)if(r->items[0].origin&&
        chat_equal(r->items[0].origin,known[j].origin)&&!strcmp(origin,known[j].origin)){
        ChatBuf b={0};if(!cb_addn(&b,source,(size_t)(origin-source))||!cb_add(&b,known[j].label)){free(b.s);return NULL;}
        return cb_take(&b);
    }
    return NULL;
}
/* A rejected presentation of independently established content
 * is not a completed answer, but its original content and provenance
 * may survive for an explicit correction of the output contract. */
static void retry_form_clear(MdChat *c){
    form_snapshot_free(&c->retry_form);result_free(&c->retry_result);c->retry_document=false;
}
static bool retry_form_set(MdChat *c,const char *base,const OutContract *format,bool document){
    FormSnapshot snapshot={0};ResultSet result={0};
    bool ok=form_snapshot_set(&snapshot,base,format)&&result_copy(&result,&c->pending_result);
    if(ok){retry_form_clear(c);c->retry_form=snapshot;c->retry_result=result;c->retry_document=document;}
    else{form_snapshot_free(&snapshot);result_free(&result);}
    return ok;
}
/* An unresolved content response is still a meaningful status document.
   If a later conjunctive presentation request is only partly realizable,
   preserve the original status and compatible representations. The
   entire requested contract is retained separately, including failures.
   No partially formatted diagnostic becomes an accepted answer. */
static bool status_projection_one(const OutContract*requested,const char*source,
                              const char*alternate,char**surface,char**proof,bool*selected){
    *surface=*proof=NULL;*selected=false;
    if(!source||requested->contradictory)return true;
    ChatBuf base={0};
    bool ok=alternate?cb_add(&base,alternate):cb_add(&base,source)&&cb_add(&base,chat_is_english(source)?
        " Some output conditions remain unmet.":" 一部の出力条件は未適合です。");
    if(!ok){free(base.s);return false;}
    OutContract p={0};p.handled=true;p.english=chat_is_english(source);
    /* Envelope and exact boundaries are independent of the requested
       semantic content. Discrete layout/lexical axes are added only
       when the same status text supports them without inventing facts. */
    p.json=requested->json;p.quoted=requested->quoted;p.no_comma=requested->no_comma;
    p.uppercase=requested->uppercase;p.lowercase=requested->lowercase;
    if(requested->prefix)ok=chat_text(&p.prefix,requested->prefix);
    if(ok&&requested->suffix)ok=chat_text(&p.suffix,requested->suffix);
    if(ok)ok=contract_realize(&p,base.s,surface,selected,proof);
    if(ok&&!*selected){
        /* JSON serialization has an independent ownership contract.
           It remains valid even when a textual boundary conflicts. */
        free(*surface);free(*proof);*surface=*proof=NULL;
        contract_free(&p);p.handled=true;p.english=chat_is_english(source);p.json=requested->json;
        ok=contract_realize(&p,base.s,surface,selected,proof);
    }
    if(ok&&*selected){
        for(size_t j=0;j<OUT_UNITS;j++){
            if(!requested->range[j].active)continue;
            OutContract trial={0};ok=contract_clone(&p,&trial);if(!ok)break;
            trial.range[j]=requested->range[j];char*x=NULL,*y=NULL;bool pass=false;
            ok=contract_realize(&trial,base.s,&x,&pass,&y);
            if(ok&&pass){contract_free(&p);p=trial;trial=(OutContract){0};free(*surface);free(*proof);*surface=x;*proof=y;x=y=NULL;}
            contract_free(&trial);free(x);free(y);if(!ok)break;
        }
        for(size_t j=0;j<requested->rule_count&&ok;j++){
            /* The borrowed source literal is copied by contract_update. */
            OutContract delta={0},trial={0};delta.handled=delta.additive=true;delta.english=p.english;
            delta.rules[0]=requested->rules[j];delta.rule_count=1;
            ok=contract_clone(&p,&trial)&&contract_update(&trial,&delta);
            char*x=NULL,*y=NULL;bool pass=false;
            if(ok)ok=contract_realize(&trial,base.s,&x,&pass,&y);
            if(ok&&pass){contract_free(&p);p=trial;trial=(OutContract){0};free(*surface);free(*proof);*surface=x;*proof=y;x=y=NULL;}
            contract_free(&trial);free(x);free(y);
        }
    }
    contract_free(&p);free(base.s);return ok;
}
/* Compare truth-preserving status surfaces against every independent
 * user predicate. An alternative may add fulfillment, never trade a
 * satisfied predicate away merely to satisfy a new one. */
static bool status_surface_dominates(const OutContract*c,const char*old,const char*next,bool*better){
    *better=false;bool gain=false;
    for(size_t i=0;i<OUT_UNITS+c->rule_count+7;i++){
        OutContract axis={0};axis.handled=true;axis.english=c->english;
        if(i<OUT_UNITS){if(!c->range[i].active)continue;axis.range[i]=c->range[i];}
        else if(i<OUT_UNITS+c->rule_count){axis.rules[0]=c->rules[i-OUT_UNITS];axis.rule_count=1;}
        else switch(i-OUT_UNITS-c->rule_count){
            case 0:if(!c->json)continue;axis.json=true;break;
            case 1:if(!c->quoted)continue;axis.quoted=true;break;
            case 2:if(!c->no_comma)continue;axis.no_comma=true;break;
            case 3:if(!c->uppercase&&!c->lowercase)continue;axis.uppercase=c->uppercase;axis.lowercase=c->lowercase;break;
            case 4:if(!c->prefix)continue;axis.prefix=c->prefix;axis.quoted=c->quoted;break;
            case 5:if(!c->suffix)continue;axis.suffix=c->suffix;axis.quoted=c->quoted;break;
            case 6:if(!c->bullets&&!c->numbered)continue;axis.bullets=c->bullets;axis.numbered=c->numbered;break;
        }
        char*x=NULL,*y=NULL;bool before=false,after=false;
        bool ok=contract_verify(&axis,old,&before,&x)&&contract_verify(&axis,next,&after,&y);free(x);free(y);
        if(!ok)return false;
        if(before&&!after)return true;
        gain|=!before&&after;
    }
    *better=gain;return true;
}
static bool status_projection(const OutContract*requested,const char*source,
                              char**surface,char**proof,bool*selected){
    bool ok=status_projection_one(requested,source,NULL,surface,proof,selected);
    if(!ok||!*selected||!source)return ok;
    /* Paraphrase only the exact canonical insufficient-evidence status,
       not an arbitrary diagnostic that may contain additional facts. */
    const char*en_status="I don't have sufficient evidence.",*ja_status="確認できる根拠がありません。";
    size_t len=strlen(source),en_len=strlen(en_status),ja_len=strlen(ja_status);
    bool en=len>=en_len&&chat_equal(source+len-en_len,en_status);
    bool ja=len>=ja_len&&chat_equal(source+len-ja_len,ja_status);
    size_t prefix=en?len-en_len:ja?len-ja_len:0;
    if(prefix&&source[prefix-1]!=' ')return true;
    if(!en&&!ja)return true;
    const char*const english[]={"I lack sufficient evidence; some output conditions remain unmet.","Evidence is insufficient; output conditions remain unmet.","I cannot establish the answer; some output conditions remain unmet."};
    const char*const japanese[]={"根拠が不十分で、一部の出力条件も未適合です。","根拠不足・出力条件未適合。"};
    const char*const*variants=en?english:japanese;size_t n=en?sizeof english/sizeof *english:sizeof japanese/sizeof *japanese;
    for(size_t j=0;j<n&&ok;j++){
        char*x=NULL,*y=NULL;bool pass=false,better=false;
        ChatBuf variant={0};
        ok=cb_addn(&variant,source,prefix)&&cb_add(&variant,variants[j]);
        if(ok)ok=status_projection_one(requested,source,variant.s,&x,&y,&pass);
        free(variant.s);
        if(ok&&pass)ok=status_surface_dominates(requested,*surface,x,&better);
        if(ok&&pass&&better){free(*surface);free(*proof);*surface=x;*proof=y;x=y=NULL;}
        free(x);free(y);
    }
    return ok;
}
static bool format_prior_turn(MdChat *c,const char *input,const OutContract *contract,MdChatReply *reply){
    const bool draft=contract->owner==2;
    const FormSnapshot *saved=draft?content_material_form(c->document_material):&c->answer_form;
    bool retry=!draft&&(!saved||!saved->base)&&c->retry_form.base;
    if(retry)saved=&c->retry_form;
    /* 未成立の内容とは別に、実際に返した状態文の表現を保持する。
       無条件の失敗文を「それ」の指示先へ昇格させない。独立した
       応答表現の要求、又は既存状態の明示条件への追加に限る。 */
    bool status=!draft&&!retry&&(!saved||!saved->base)&&c->status_form.base&&
        (contract->status_owner||(c->status_form.format.handled&&(contract->additive||contract->deictic)));
    if(status)saved=&c->status_form;
    const char *source=saved&&saved->base?saved->base:draft?c->last_document:NULL;
    OutContract adopted={0};char *candidate=NULL,*observation=NULL;bool fulfilled=false;
    bool ok=(!saved||!saved->base||contract_clone(&saved->format,&adopted))&&contract_update(&adopted,contract);
    if(ok&&source){
        adopted.english=chat_is_english(source);
        if(!draft&&contract->english&&(adopted.range[OUT_WORDS].active||adopted.range[OUT_TITLES].active||adopted.range[OUT_HIGHLIGHTS].active)){
            OutContract locale=adopted;locale.english=true;
            char *localized=localized_result_surface(&c->answer_form_result,&locale,source);
            if(localized){adopted.english=true;ok=contract_realize(&adopted,localized,&candidate,&fulfilled,&observation);free(localized);}
            else ok=contract_realize(&adopted,source,&candidate,&fulfilled,&observation);
        }else ok=contract_realize(&adopted,source,&candidate,&fulfilled,&observation);
    }
    /* A locally constructed practical draft can have a complete meaning
       while its presentation is still unsatisfied. Retain that draft
       under the retry owner, not as a source fact or accepted document. */
    const bool pending_draft=retry&&c->retry_document&&!c->retry_result.n;
    bool projected=false;
    if(ok&&(status||pending_draft)&&source&&!fulfilled){
        free(candidate);free(observation);candidate=observation=NULL;
        ok=status_projection(&adopted,source,&candidate,&observation,&projected);
    }
    Work w={0};MdDecisionResult d={0};char ticket[65]={0};
    Evidence *e=ok?coordinate(&w,"利用者要求","既存出力の形式変更"):NULL;
    ok=ok&&e&&document_evidence(e,input,source,(fulfilled||projected)?candidate:NULL,ticket)&&decide(c,&w,&d);
    if(ok){
        reply->decision_actions=d.actions;bool format_selected=document_selected(&d,ticket);
        reply->resolved=format_selected&&!status&&(!pending_draft||fulfilled);
        if(format_selected&&pending_draft&&!fulfilled){
            ok=form_snapshot_set(&c->retry_form,source,&adopted);
            reply->text=candidate;candidate=NULL;
        }else if(format_selected&&status){
            /* A presentation-only edit never establishes the missing
               content. Keep its raw diagnostic and selected predicates
               separate from the accepted content and provenance. */
            ok=form_snapshot_set(&c->status_form,source,&adopted);
            reply->text=candidate;candidate=NULL;
        }else if(reply->resolved){
            ok=form_snapshot_set(&c->pending_form,source,&adopted);
            if(ok&&draft){
                c->document_candidate=true;c->document_update_selected=true;
                if(!contract_adds_content(&adopted)||!strcmp(candidate,source))ok=content_material_clone(c->document_material,&c->pending_material);
            }
            if(ok&&!draft)ok=result_copy(&c->pending_result,retry?&c->retry_result:&c->answer_form_result);
            if(ok&&retry&&c->retry_document)c->document_candidate=true;
            reply->text=candidate;candidate=NULL;
        }
        else{ChatBuf b={0};cb_add(&b,tr(contract->english,"指定された既存出力または出力条件を満たせません。","The specified prior output or formatting conditions could not be fulfilled."));if(observation)cb_fmt(&b," %s",observation);reply->text=cb_take(&b);}
        ok=ok&&reply->text!=NULL;if(ok)history_add(c,input,reply->text);
    }
    contract_free(&adopted);free(candidate);free(observation);work_free(&w);md_decision_result_free(&d);if(!ok)md_chat_reply_free(reply);return ok;
}
/* One adopted author plan survives across explicit semantic edits and
 * named document snapshots. The format contract is bound to the plan,
 * not retroactively inferred from the printed text. */
static bool author_turn(MdChat *c,const char *input,const OutContract *parsed,MdChatReply *reply,bool *handled){
    *handled=false;AuthorPlan p={0};
    const AuthorPlan *prior=content_material_author(c->document_material);
    bool ok=true;
    const char *control=parsed->handled&&parsed->request?parsed->request:input;
    if(parsed->owner==2&&prior){
        ok=author_clone(prior,&p);if(ok)p.handled=p.editing=true;
    }else if(!parsed->owner){
        ok=author_edit(control,prior,&p);
        if(ok&&!p.handled){author_free(&p);ok=author_parse(control,&p);}
    }
    if(!ok){author_free(&p);return false;}
    *handled=p.handled;if(!p.handled){author_free(&p);return true;}
    if(parsed->handled&&p.valid)ok=contract_update(&p.format,parsed);
    char *candidate=NULL,*proof=NULL,*observation=NULL,*plain=NULL;
    bool fulfilled=false;
    if(ok&&p.valid)ok=author_satisfy(&p,&candidate,&proof,&observation,&fulfilled,&plain);
    if(ok&&fulfilled)ok=content_material_from_author(&p,&c->pending_material)&&form_snapshot_set(&c->pending_form,plain,&p.format);
    Work w={0};MdDecisionResult d={0};char ticket[65]={0};ChatBuf plan={0};
    if(ok&&proof)ok=cb_add(&plan,proof);
    if(ok&&observation)ok=cb_fmt(&plan,"\nOutput verification: %s",observation);
    Evidence *e=ok?coordinate(&w,"利用者要求","伝達目的と文書構成"):NULL;
    ok=ok&&e&&document_evidence(e,input,plan.s,fulfilled?candidate:NULL,ticket)&&decide(c,&w,&d);
    if(ok){
        reply->decision_actions=d.actions;reply->resolved=document_selected(&d,ticket);
        if(reply->resolved){
            reply->text=candidate;candidate=NULL;c->document_candidate=true;c->document_update_selected=p.editing;
        }else{
            ChatBuf b={0};if(candidate)cb_fmt(&b,"%s\n\n",candidate);
            cb_add(&b,tr(p.english,"未完了：伝達内容・宛先・編集対象または出力条件を一意に成立させられません。","Incomplete: the intended communication, recipient, edit target or output constraints could not be established."));
            if(observation)cb_fmt(&b," %s",observation);
            reply->text=cb_take(&b);
        }
        ok=reply->text!=NULL;if(ok)history_add(c,input,reply->text);
    }
    free(plain);free(candidate);free(proof);free(observation);free(plan.s);work_free(&w);md_decision_result_free(&d);author_free(&p);
    if(!ok)md_chat_reply_free(reply);
    return ok;
}
/* Every ordinary unit is compiled once. Explicit source ownership precedes
 * implicit reading continuity; a raw source payload is not executable text.
 * The selected content path may satisfy the output contract internally only
 * when it retains the typed contract (authorship / explicit prior output). */

/* A dimensioned request is a set of independent meaning coordinates, not
 * permission to insert generic prose for the missing dimensions. Creative
 * and proposed actions never enter the factual result set. */
/* A new writing operation, a content amendment and a re-realization
 * share the same semantic plan and HDS acceptance boundary. Retained
 * evidence belongs to its original coordinate/owner; only explicitly
 * added or changed coordinates acquire new evidence. */
static const WriteCoordinate *writer_prior_coordinate(const WriterState *state,const char *subject,const char *relation){
    if(!state)return NULL;
    for(size_t i=0;i<state->n;i++)if(chat_equal(state->coords[i].subject,subject)&&chat_equal(state->coords[i].relation,relation))return &state->coords[i];
    return NULL;
}
static bool writer_evidence_copy(Evidence *out,const Evidence *in){
    for(size_t j=0;j<in->n;j++){const MdDecisionEvidence *v=&in->e[j];if(!evidence_add(out,v->value,v->origin,v->document,v->version))return false;}
    return true;
}
/* Open-subject composition does not request a single guessed property
 * and then mistake it for the entire explanation. Reuse the ordinary
 * grounded explanation acquisition. Each relevant observed statement
 * is a distinct coordinate, with the original source retained. */
static bool writer_auto_ground(MdChat *c,WritePlan *p,GroundAnswer *answer,bool *attempted){
    *attempted=false;
    if(!c->web_enabled||!p->automatic||p->count!=1||!chat_equal(p->axes[0],"定義")||
       p->session_scope||!ground_public_scope(p->topic)||sessionfact_private(&c->knowledge,&c->meaning,p->topic,false))return true;
    Work probe={0};bool ok=fact(&probe,&c->knowledge,writeplan_subject_key(&c->knowledge,p->topic),"定義",p->english);
    bool local=ok&&probe.n&&probe.evidence[0].n;work_free(&probe);if(!ok||local)return ok;
    GroundQuestion q={GROUND_EXPLAIN,chat_dup(p->topic),p->english};SearchResults hits={0};
    ChatBuf query={0};bool fetched=false;*attempted=true;
    ok=q.target&&cb_fmt(&query,p->english?"Explain %s":"%sについて説明して",p->topic)&&grounded_observe(c,&q,query.s,&hits,answer,&fetched);
    if(ok&&answer->complete&&answer->count){
        free(p->axes[0]);p->axes[0]=NULL;p->count=0;
        for(size_t i=0;i<answer->count&&ok;i++){
            ChatBuf name={0};ok=cb_fmt(&name,"source statement %zu",i+1);
            if(ok){p->axes[p->count]=cb_take(&name);ok=p->axes[p->count]!=NULL;if(ok)p->count++;}
            else free(name.s);
        }
    }
    free(query.s);ground_question_free(&q);search_results_free(&hits);return ok;
}
/* Retain an understood but unfulfilled creative intent, not its rejected
 * surface. It is owned by the current task and never publishes a draft. */
static void retry_write_clear(MdChat *c){
    writeplan_free(&c->retry_write_plan);contract_free(&c->retry_write_contract);
}
static bool retry_write_set(MdChat *c,const WritePlan *p,const OutContract *f){
    WritePlan plan={0};OutContract contract={0};
    bool ok=writeplan_clone(p,&plan)&&contract_clone(f,&contract);
    if(ok){retry_write_clear(c);c->retry_write_plan=plan;c->retry_write_contract=contract;}
    else{writeplan_free(&plan);contract_free(&contract);}
    return ok;
}
static bool writer_execute(MdChat *c,const char *input,WritePlan *p,const WriterState *prior,const OutContract *format,bool editing,MdChatReply *reply){
    Work w={0},accept={0};MdDecisionResult d={0},ad={0};
    ChatBuf candidate={0},proof={0},supp={0};size_t actions=0;bool complete=false,ok=true,fresh=false;
    bool external[WRITE_AXES]={0},session[WRITE_AXES]={0};bool retained[WRITE_AXES]={0};
    char ticket[65]={0};char *realized=NULL,*observation=NULL;
    bool external_any=false,session_any=false,auto_attempt=false;GroundAnswer auto_ground={0};
    size_t min_scene=prior&&chat_equal(prior->plan.topic,p->topic)?prior->scene_units:0;
    bool visible_origins=(prior&&prior->visible_origins)||chat_contains(input,"evidence")||chat_contains(input,"source")||chat_contains(input,"citation")||chat_contains(input,"根拠")||chat_contains(input,"出典");
    if(p->valid&&p->kind==WP_EXPOSITION){
        const char *subjects[WRITE_SUBJECTS]={0};bool session_subject[WRITE_SUBJECTS]={0};size_t nsubjects=p->other_count+1;
        bool implicit_session=p->automatic&&sessionfact_private(&c->knowledge,&c->meaning,p->topic,true);
        if((p->session_scope||implicit_session)&&!p->count&&nsubjects==1){
            bool overflow=false;ok=sessionfact_axes(&c->knowledge,&c->meaning,kb_alias(&c->knowledge,"entity",p->topic),p->english,p->axes,WRITE_AXES,&p->count,&overflow);
            if(overflow)p->valid=false;
        }
        if(ok&&p->automatic&&!p->count&&!p->session_scope&&!implicit_session){
            ok=writeplan_auto_axes(&c->knowledge,p);
            /* A privacy guard covers the entire original request before
               the public-topic acquisition, not merely its parsed noun. */
            if(ok&&ground_public_scope(input)&&!sessionfact_private(&c->knowledge,&c->meaning,input,false))
                ok=writer_auto_ground(c,p,&auto_ground,&auto_attempt);
        }
        if(!p->count||nsubjects*p->count>WRITE_AXES)p->valid=false;
        bool public=!auto_attempt&&!p->session_scope&&ground_public_scope(input)&&!sessionfact_private(&c->knowledge,&c->meaning,input,false);
        bool refresh=current_request(input);
        for(size_t h=0;h<nsubjects&&p->valid;h++){
            const char *topic=writeplan_subject(p,h);subjects[h]=writeplan_subject_key(&c->knowledge,topic);
            session_subject[h]=p->session_scope||sessionfact_private(&c->knowledge,&c->meaning,topic,true);
            if(!ground_public_scope(topic)||session_subject[h])public=false;
            for(size_t j=0;j<h;j++)if(chat_equal(subjects[j],subjects[h]))p->valid=false;
        }
        for(size_t h=0;h<nsubjects&&ok&&p->valid;h++)for(size_t i=0;i<p->count&&ok;i++){
            const char *relation=writeplan_relation(&c->knowledge,p->axes[i]);
            for(size_t j=0;j<w.n;j++)if(chat_equal(w.subjects[j],subjects[h])&&chat_equal(w.relations[j],relation))p->valid=false;
            if(!p->valid)break;
            if(!ground_public_scope(p->axes[i])||sessionfact_private(&c->knowledge,&c->meaning,p->axes[i],true))public=false;
            const WriteCoordinate *old=refresh?NULL:writer_prior_coordinate(prior,subjects[h],relation);
            if(auto_attempt&&auto_ground.complete&&i<auto_ground.count){
                size_t at=w.n;const GroundItem *item=&auto_ground.items[i];Evidence *e=coordinate(&w,subjects[h],relation);
                ok=e&&evidence_add(e,item->text,item->origin,item->document,"grounded-response-v1");external[at]=true;
            }else if(old){
                size_t at=w.n;Evidence *e=coordinate(&w,subjects[h],relation);
                ok=e&&writer_evidence_copy(e,&old->evidence);
                external[at]=old->external;session[at]=old->session;retained[at]=true;
            }else if(session_subject[h]){size_t at=w.n;Evidence *e=coordinate(&w,subjects[h],relation);ok=e&&sessionfact_collect(&c->knowledge,&c->meaning,subjects[h],relation,p->english,e);session[at]=true;}
            else ok=fact(&w,&c->knowledge,subjects[h],relation,p->english);
        }
        if(ok&&p->valid){
            bool missing[WRITE_AXES]={0};
            for(size_t i=0;i<w.n;i++)missing[i]=!w.evidence[i].n||refresh;
            if(public){
                ChatBuf query={0};cb_fmt(&query,p->english?"Explain %s":"%sについて説明して",p->topic);
                if(refresh)cb_add(&query,p->english?" latest":" 最新");
                char *q=cb_take(&query);
                ok=q&&retrieve_missing(c,&w,q,p->english,&supp,&actions,&fresh);free(q);
            }
            for(size_t i=0;i<w.n;i++){if(missing[i]&&!retained[i]&&w.evidence[i].n&&c->web_searches)external[i]=true;external_any|=external[i];session_any|=session[i];}
            if(ok)ok=decide(c,&w,&d);
            if(ok){
                actions+=d.actions;complete=d.closed&&d.count==w.n&&!fresh&&!c->web_failures&&(!auto_attempt||auto_ground.complete);
                if(p->document)ok=cb_add(&candidate,"# ");
                else if(p->english)ok=cb_add(&candidate,"About ");
                for(size_t h=0;h<nsubjects&&ok;h++){
                    if(h)ok=cb_add(&candidate,p->english?" and ":"・");
                    if(ok)ok=cb_add(&candidate,writeplan_subject(p,h));
                }
                if(ok)ok=cb_add(&candidate,p->document?"\n\n":p->english?":\n\n":"について：\n\n");
                for(size_t i=0;i<d.count&&ok;i++){
                    size_t h=i/p->count,axis=i%p->count;const MdDecisionItem *it=&d.items[i];
                    if(nsubjects>1&&axis==0)ok=cb_fmt(&candidate,p->document?"## %s\n\n":"%s:\n",writeplan_subject(p,h));
                    if(ok)ok=cb_fmt(&candidate,p->document?(nsubjects>1?"### %s\n":"## %s\n"):"%s: ",p->axes[axis]);
                    if(it->kind==MD_DECISION_CONFIRMED&&it->value_count==1){
                        const char *value=!strcmp(w.relations[i],"分類")?kb_label(&c->knowledge,"entity",it->values[0],p->english):it->values[0];
                        if(ok&&external[i])ok=cb_add(&candidate,tr(p->english,"資料の主張：","Source claim: "));
                        if(ok&&session[i])ok=cb_add(&candidate,tr(p->english,"会話での発言：","Speaker statement: "));
                        if(ok)ok=cb_add(&candidate,value);
                        if(ok&&p->audience&&chat_equal(w.relations[i],"原理"))ok=cb_add(&candidate,tr(p->english,"\nこれは対象の動作を成立させる原理です。","\nThis names the principle by which it works."));
                        if(ok&&it->origin_count){
                            ok=cb_add(&candidate,tr(p->english,"\n根拠: ","\nEvidence: "));
                            for(size_t j=0;j<it->origin_count&&ok;j++){if(j)ok=cb_add(&candidate,"; ");if(ok)ok=cb_add(&candidate,it->origins[j]);}
                        }
                    }else {
                        complete=false;
                        if(ok)ok=cb_add(&candidate,it->kind==MD_DECISION_CONFLICT?tr(p->english,"根拠が競合しており確定できません。","Conflicting evidence; not established."):tr(p->english,"確認できる根拠がありません。","Insufficient evidence."));
                        for(size_t j=0;j<it->value_count&&ok;j++)ok=cb_fmt(&candidate,"\n- %s",it->values[j]);
                    }
                    if(ok)ok=cb_add(&candidate,"\n\n");
                }
                if(ok&&supp.n)ok=cb_add(&candidate,supp.s);
                if(ok)ok=cb_fmt(&proof,"subjects=%zu; requested-axes=%zu; decision-closed=%d",nsubjects,p->count,(int)complete);
                if(ok&&complete){
                    WriteFact facts[WRITE_AXES]={0};char *origins[WRITE_AXES]={0};bool visible=external_any||session_any||visible_origins;
                    for(size_t i=0;i<d.count&&ok;i++){
                        const MdDecisionItem *it=&d.items[i];ChatBuf origin={0};
                        for(size_t j=0;j<it->origin_count&&ok;j++){if(j)ok=cb_add(&origin,"; ");if(ok)ok=cb_add(&origin,it->origins[j]);}
                        if(ok){origins[i]=cb_take(&origin);ok=origins[i]!=NULL;}else free(origin.s);
                        const char *value=!strcmp(w.relations[i],"分類")?kb_label(&c->knowledge,"entity",it->values[0],p->english):it->values[0];
                        facts[i]=(WriteFact){writeplan_subject(p,i/p->count),p->automatic?kb_label(&c->knowledge,"relation",w.relations[i],p->english):p->axes[i%p->count],w.relations[i],value,origins[i],external[i],session[i]};
                        if(ok)ok=cb_fmt(&proof,"; subject[%zu]=%s; axis=%s; value=%s; origin=%s; retained=%d; external=%d; session=%d",i,w.subjects[i],facts[i].axis,value,origins[i],(int)retained[i],(int)external[i],(int)session[i]);
                    }
                    if(ok&&(format->handled||p->automatic)&&(!supp.n||p->automatic)){
                        char *test=NULL,*obs=NULL;bool pass=false;
                        ok=contract_realize(format,candidate.s,&test,&pass,&obs);free(test);free(obs);
                        if(ok&&(!pass||p->automatic)){
                            char *base=NULL;bool built=false;
                            ok=writeplan_fact_surface(p,facts,d.count,format,visible,&base,&built,&proof);
                            if(ok&&built){free(candidate.s);candidate=(ChatBuf){0};ok=cb_add(&candidate,base);}
                            free(base);
                        }
                    }
                    for(size_t i=0;i<WRITE_AXES;i++)free(origins[i]);
                }
                if(ok&&complete){
                    c->pending_result.complete=true;
                    for(size_t i=0;i<d.count&&ok;i++){
                        const MdDecisionItem *it=&d.items[i];ChatBuf origin={0};
                        for(size_t j=0;j<it->origin_count&&ok;j++){if(j)ok=cb_add(&origin,"; ");if(ok)ok=cb_add(&origin,it->origins[j]);}
                        if(ok)ok=result_add(&c->pending_result,external[i]?RESULT_SOURCE:RESULT_FACT,kb_label(&c->knowledge,"entity",w.subjects[i],p->english),kb_label(&c->knowledge,"relation",w.relations[i],p->english),it->values[0],origin.s?origin.s:"",session[i]);
                        free(origin.s);
                    }
                }
            }
        }
    }else if(p->valid)ok=writeplan_generate(&c->knowledge,p,format,min_scene,&candidate,&proof,&complete);
    bool content_established=complete&&p->kind==WP_EXPOSITION&&c->pending_result.complete&&c->pending_result.n;
    if(ok&&complete){
        bool pass=true;
        if(format->handled)ok=contract_realize(format,candidate.s,&realized,&pass,&observation);
        else{realized=chat_dup(candidate.s);ok=realized!=NULL;}
        complete=ok&&pass;
        if(ok&&observation)ok=cb_fmt(&proof,"; output verification=%s",observation);
        if(ok&&!pass&&content_established)ok=retry_form_set(c,candidate.s,format,p->document);
    }
    Evidence *e=ok?coordinate(&accept,"利用者要求","主題・観点・生成目的の文書候補"):NULL;
    ok=ok&&e&&document_evidence(e,input,proof.s,complete?realized:NULL,ticket)&&decide(c,&accept,&ad);
    if(ok){
        reply->resolved=complete&&document_selected(&ad,ticket);reply->decision_actions=actions+ad.actions;
        if(reply->resolved){
            /* Only the accepted plan can update an answer, draft, or
             * subsequent editing target. Evidence is copied verbatim. */
            WriterState *state=calloc(1,sizeof(*state));ok=state&&writeplan_clone(p,&state->plan);
            if(ok){state->visible_origins=visible_origins;if(p->kind==WP_POEM||p->kind==WP_DIALOGUE)state->scene_units=writeplan_creative_count(format,min_scene);}
            for(size_t i=0;i<w.n&&ok;i++){
                const MdDecisionItem *it=&d.items[i];ChatBuf ob={0};
                for(size_t j=0;j<it->origin_count&&ok;j++){if(j)ok=cb_add(&ob,"; ");if(ok)ok=cb_add(&ob,it->origins[j]);}
                if(ok){
                    const char *value=!strcmp(w.relations[i],"分類")?kb_label(&c->knowledge,"entity",it->values[0],p->english):it->values[0];
                    state->n++;ok=writer_coordinate_set(&state->coords[i],w.subjects[i],w.relations[i],&w.evidence[i],value,ob.s?ob.s:"",external[i],session[i]);
                }
                free(ob.s);
            }
            if(ok)ok=form_snapshot_set(&c->pending_form,candidate.s,format);
            if(ok){
                c->pending_writer=state;state=NULL;
                c->document_candidate=p->document;c->document_update_selected=p->document&&editing;
                if(p->kind==WP_EXPOSITION){
                    const char *focus[WRITE_SUBJECTS]={0};for(size_t i=0;i<=p->other_count;i++)focus[i]=writeplan_subject_key(&c->knowledge,writeplan_subject(p,i));
                    sem_focus_set(&c->focus,focus,p->other_count+1,NULL);
                    ok=chat_text(&c->last_topic,focus[0])&&chat_text(&c->last_relation,"定義");
                }
            }
            writer_state_free(state);reply->text=realized;realized=NULL;
        }else{
            if(candidate.n)ok=cb_add(&candidate,"\n\n");
            if(ok)ok=cb_add(&candidate,p->valid?tr(p->english,"未完了：指定された観点または出力条件のすべてを成立させられていません。","Incomplete: not every requested dimension or output constraint is established."):tr(p->english,"未完了：主題・対象読者・観点・指定された編集対象または付加条件を一意に処理できません。","Incomplete: the topic, audience, dimensions, selected edit owner or additional conditions cannot be fully interpreted."));
            if(ok&&observation&&p->automatic)ok=cb_add(&candidate,tr(p->english," 出力条件未適合。"," Output constraints not fully satisfied."));
            if(ok&&observation)ok=cb_fmt(&candidate," %s",observation);
            if(ok){reply->text=cb_take(&candidate);ok=reply->text!=NULL;}
        }
        if(ok)history_add(c,input,reply->text);
    }
    ground_answer_free(&auto_ground);free(realized);free(observation);free(candidate.s);free(proof.s);free(supp.s);work_free(&w);work_free(&accept);
    md_decision_result_free(&d);md_decision_result_free(&ad);if(!ok)md_chat_reply_free(reply);return ok;
}
/* A concrete owner must be selected before a continuation is compiled.
 * A topic substitution is a new document, whereas an explicit facet or
 * audience change revises the selected document only after acceptance. */
static bool writer_turn(MdChat *c,const char *input,const OutContract *format,MdChatReply *reply,bool *handled){
    WritePlan p={0};WriteFollow follow={0};OutContract adopted={0};
    if(!writeplan_parse(input,&p)){writeplan_free(&p);return false;}
    const WriterState *prior=NULL;const OutContract *effective=format;bool editing=false,ok=true;
    if(!p.handled){
        ok=writefollow_parse(input,&follow);
        if(ok&&follow.kind){
            prior=follow.draft?content_material_writer(c->document_material):c->answer_writer;
            c->writer_followup=prior&&!follow.draft;
            writeplan_free(&p);ok=writefollow_apply(&c->knowledge,&follow,prior?&prior->plan:NULL,&p);
            if(ok&&prior){
                const FormSnapshot *saved=follow.draft?content_material_form(c->document_material):&c->answer_form;
                if(saved)ok=contract_clone(&saved->format,&adopted);
                if(ok&&format->handled)ok=contract_update(&adopted,format);
                adopted.english=p.english;effective=&adopted;editing=follow.kind!=WF_NEW_SUBJECT&&p.document&&(follow.draft||c->answer_form_document);
            }
        }
    }
    *handled=p.handled;
    /* A quantity belonging to the requested original prose is an
       initial contract coordinate. Subsequent explicit amendments
       update the retained coordinate, rather than reimposing it. */
    if(ok&&(p.kind==WP_PROSE||p.kind==WP_EXPOSITION)&&!prior&&p.valid&&p.prose_count_explicit){
        OutContract shape={0};shape.handled=true;shape.english=p.english;
        shape.range[p.prose_unit]=(OutRange){p.prose_units,p.prose_units,true};
        ok=contract_clone(format,&adopted)&&contract_intersect(&adopted,&shape);adopted.english=p.english;effective=&adopted;
    }
    if(ok&&*handled){
        ok=writer_execute(c,input,&p,prior,effective,editing,reply);
        if(ok&&!reply->resolved&&!prior&&p.valid&&
           (p.kind==WP_PROSE||p.kind==WP_POEM||p.kind==WP_DIALOGUE))
            ok=retry_write_set(c,&p,effective);
    }
    contract_free(&adopted);writefollow_free(&follow);writeplan_free(&p);return ok;
}
static bool writer_format_turn(MdChat *c,const char *input,const OutContract *format,MdChatReply *reply,bool *handled){
    bool draft=format->owner==2;
    const WriterState *prior=draft?content_material_writer(c->document_material):c->answer_writer;
    *handled=prior!=NULL;
    if(!prior&&!draft&&!c->answer_form.base&&c->retry_write_plan.valid){
        WritePlan retry={0};OutContract next={0};
        *handled=true;
        bool ok=writeplan_clone(&c->retry_write_plan,&retry)&&
            contract_clone(&c->retry_write_contract,&next)&&contract_update(&next,format);
        next.english=retry.english;
        if(ok)ok=writer_execute(c,input,&retry,NULL,&next,false,reply);
        if(ok&&!reply->resolved)ok=retry_write_set(c,&retry,&next);
        writeplan_free(&retry);contract_free(&next);return ok;
    }
    if(!prior)return true;
    WritePlan p={0};OutContract adopted={0};const FormSnapshot *saved=draft?content_material_form(c->document_material):&c->answer_form;
    bool ok=writeplan_clone(&prior->plan,&p)&&(!saved||contract_clone(&saved->format,&adopted))&&contract_update(&adopted,format);
    p.document=draft;adopted.english=p.english;c->writer_followup=!draft;
    const char *source=saved&&saved->base?saved->base:draft?c->last_document:NULL;
    char *candidate=NULL,*observation=NULL;bool pass=false;
    if(ok&&source)ok=contract_realize(&adopted,source,&candidate,&pass,&observation);
    free(candidate);free(observation);
    if(ok&&((pass&&!format->reset)||p.kind==WP_PROSE)){
        /* A pure form edit of an original example may not invent a
           different event to satisfy a new numerical condition. */
        ok=format_prior_turn(c,input,format,reply);
        if(ok&&reply->resolved){
            ok=writer_state_clone(prior,&c->pending_writer);
            if(ok)c->pending_writer->plan.document=draft;
            if(ok&&draft&&prior->n){
                c->pending_result.complete=true;
                for(size_t i=0;i<prior->n&&ok;i++){const WriteCoordinate *v=&prior->coords[i];
                    ok=result_add(&c->pending_result,v->external?RESULT_SOURCE:RESULT_FACT,kb_label(&c->knowledge,"entity",v->subject,p.english),kb_label(&c->knowledge,"relation",v->relation,p.english),v->selected,v->origin,v->session);
                }
            }
        }
    }else if(ok)ok=writer_execute(c,input,&p,prior,&adopted,draft,reply);
    writeplan_free(&p);contract_free(&adopted);return ok;
}

static bool dictionary_turn(MdChat *c,const char *input,MdChatReply *reply,bool *handled){
    char *candidate=NULL;
    if(!lexicon_request(c->knowledge.lexicon,input,&candidate,handled))return false;
    if(!*handled)return true;
    Work w={0};MdDecisionResult d={0};char ticket[65]={0};
    Evidence *e=coordinate(&w,"利用者要求","語義・対応語");
    bool ok=e&&document_evidence(e,input,"WordNet 3.0 / Open Multilingual WordNet (locally installed lexical resources)",candidate,ticket)&&decide(c,&w,&d);
    if(ok){
        reply->resolved=document_selected(&d,ticket);reply->decision_actions=d.actions;
        if(reply->resolved){reply->text=candidate;candidate=NULL;}
        else reply->text=chat_dup(tr(chat_is_english(input),"辞書の語義を採用できません。","The dictionary senses could not be adopted."));
        ok=reply->text!=NULL;
        if(ok)history_add(c,input,reply->text);
    }
    free(candidate);work_free(&w);md_decision_result_free(&d);
    if(!ok)md_chat_reply_free(reply);
    return ok;
}

static bool source_interrogative(const char *input){
    const char *a=input;while(isspace((unsigned char)*a))a++;
    char first[16]={0};size_t n=0;while(isalpha((unsigned char)*a)&&n<sizeof first-1)first[n++]=(char)tolower((unsigned char)*a++);
    static const char *const wrappers[]={"according to the story,","according to the passage,","according to the text,","according to the article,","according to the document,","based on the passage,","in the passage,","in the story,","can you tell me ","could you tell me ","please tell me "};
    for(size_t j=0;j<sizeof wrappers/sizeof *wrappers;j++){
        const char *x=input,*y=wrappers[j];while(*x&&*y&&tolower((unsigned char)*x)==(unsigned char)*y){x++;y++;}
        if(!*y){while(isspace((unsigned char)*x))x++;
            if(chat_ascii_word_match(x,"what")||chat_ascii_word_match(x,"who")||chat_ascii_word_match(x,"where")||chat_ascii_word_match(x,"when")||chat_ascii_word_match(x,"why")||chat_ascii_word_match(x,"which")||chat_ascii_word_match(x,"how"))return true;
        }
    }
    static const char *const heads[]={"what","who","whom","whose","where","when","why","which","how","did","does","do","is","are","was","were","has","have","had","can","could","would","will","should","and"};
    for(size_t j=0;j<sizeof heads/sizeof *heads;j++)if(chat_equal(first,heads[j])&&!chat_ascii_word_match(input,"you")&&!chat_ascii_word_match(input,"your"))return true;
    if(!chat_ascii_word_match(input,"you")&&!chat_ascii_word_match(input,"your")){
        static const char *const fronted[]={"for how long ","in what year ","in which year ","on what day ","on which day ","at what time ","to whom ","from whom ","from where ","by whom ","with what ","with which "};
        for(size_t i=0;i<sizeof fronted/sizeof *fronted;i++){
            const char *a=input,*b=fronted[i];
            while(*a&&*b&&tolower((unsigned char)*a)==tolower((unsigned char)*b)){a++;b++;}
            if(!*b)return true;
        }
    }
    return false;
}
bool score_author_construct(const char*,char**,char**);
static bool score_author_turn(MdChat*c,const char*input,MdChatReply*reply,bool*handled){
    *handled=false;char *candidate=NULL,*proof=NULL;
    JaDocPlan ja={0};bool ok=ja_doc_parse(input,&ja);
    if(ok&&ja.recognized&&ja.conflict){
        Work w={0};MdDecisionResult d={0};
        Evidence *e=coordinate(&w,"利用者要求","日本語文書の項目束縛");
        ok=e&&decide(c,&w,&d);
        if(ok){
            *handled=true;reply->resolved=false;reply->decision_actions=d.actions;
            reply->text=chat_dup("文書の入力項目が競合しているか、明示された項目の意味を確定できません。未確定の内容を採用せず、文書生成を保留します。");
            ok=reply->text!=NULL;if(ok)history_add(c,input,reply->text);
        }
        work_free(&w);md_decision_result_free(&d);ja_doc_free(&ja);return ok;
    }
    if(ok&&ja.recognized)ok=ja_doc_render(&ja,&candidate,&proof);
    bool ja_recognized=ja.recognized;ja_doc_free(&ja);
    if(ok&&!candidate&&!ja_recognized)ok=score_author_construct(input,&candidate,&proof);
    if(ok&&candidate){
        Work w={0};MdDecisionResult d={0};char ticket[65]={0};
        Evidence*e=coordinate(&w,"利用者要求","目的と対象を保持した実用文書構成");
        ok=e&&document_evidence(e,input,proof,candidate,ticket)&&decide(c,&w,&d);
        if(ok&&document_selected(&d,ticket)){
            *handled=true;reply->resolved=true;reply->decision_actions=d.actions;
            reply->text=candidate;candidate=NULL;
            c->document_candidate=true;c->pending_form_document=true;
            c->reading_active=c->legacy_reading_active=false;
            history_add(c,input,reply->text);
        }
        work_free(&w);md_decision_result_free(&d);
    }
    free(candidate);free(proof);return ok;
}
static bool ja_knowledge_turn(MdChat*c,const char*input,MdChatReply*reply,bool*handled){
    JaKAnswer a={0};*handled=false;
    if(!ja_knowledge_construct(&c->knowledge,input,&a))return false;
    if(!a.recognized){ja_knowledge_answer_free(&a);return true;}
    *handled=true;Work w={0};MdDecisionResult d={0};char ticket[65]={0};
    Evidence *e=coordinate(&w,"利用者要求","日本語の登録知識構成");
    bool ok=e!=NULL;
    if(ok&&a.complete)ok=document_evidence(e,input,a.proof,a.text,ticket);
    if(ok)ok=decide(c,&w,&d);
    if(ok){
        reply->resolved=a.complete&&document_selected(&d,ticket);reply->decision_actions=d.actions;
        if(reply->resolved){reply->text=a.text;a.text=NULL;}
        else reply->text=chat_dup("指定された対象・関係・登録値のいずれかが不足、競合、または範囲外です。確定できる根拠が揃わないため、結論を保留します。");
        ok=reply->text!=NULL;
        if(ok&&reply->resolved){
            c->pending_result.complete=true;
            ok=result_add(&c->pending_result,RESULT_ANALYSIS,"登録知識","日本語構成",reply->text,"明示登録事実の座標照合",false);
        }
        if(ok){c->reading_active=c->legacy_reading_active=false;history_add(c,input,reply->text);}
    }
    ja_knowledge_answer_free(&a);work_free(&w);md_decision_result_free(&d);
    if(!ok)md_chat_reply_free(reply);
    return ok;
}
static bool ja_formula_turn(MdChat*c,const char*input,MdChatReply*reply,bool*handled){
    JfAnswer a={0};*handled=false;if(!ja_formula_construct(input,&a))return false;
    if(!a.recognized){ja_formula_free(&a);return true;}
    *handled=true;Work w={0};MdDecisionResult d={0};char ticket[65]={0};
    Evidence *e=coordinate(&w,"利用者要求","日本語物理量・公式の計算");
    bool ok=e!=NULL;
    if(ok&&a.complete)ok=document_evidence(e,input,a.proof,a.text,ticket);
    if(ok)ok=decide(c,&w,&d);
    if(ok){
        reply->resolved=a.complete&&document_selected(&d,ticket);reply->decision_actions=d.actions;
        if(reply->resolved){reply->text=a.text;a.text=NULL;c->pending_result.complete=true;
            ok=result_add(&c->pending_result,RESULT_CALC,"公式計算","計算値",a.value,a.proof,true);}
        else reply->text=chat_dup("公式の対象・単位・入力条件が不足または不適合です。値を確定できません。");
        ok=ok&&reply->text!=NULL;
        if(ok){c->reading_active=c->legacy_reading_active=false;history_add(c,input,reply->text);}
    }
    ja_formula_free(&a);work_free(&w);md_decision_result_free(&d);if(!ok)md_chat_reply_free(reply);return ok;
}
static bool ja_transform_turn(MdChat*c,const char*input,MdChatReply*reply,bool*handled){
    JtAnswer a={0};*handled=false;
    if(!ja_transform_construct(input,&a))return false;
    if(!a.recognized){ja_transform_free(&a);return true;}
    *handled=true;Work w={0};MdDecisionResult d={0};char ticket[65]={0};
    Evidence *e=coordinate(&w,"利用者要求","日本語原文の構造変換");
    bool ok=e!=NULL;
    if(ok&&a.complete)ok=document_evidence(e,input,a.proof,a.text,ticket);
    if(ok)ok=decide(c,&w,&d);
    if(ok){
        reply->resolved=a.complete&&document_selected(&d,ticket);reply->decision_actions=d.actions;
        if(reply->resolved){reply->text=a.text;a.text=NULL;c->document_candidate=true;c->pending_form_document=true;}
        else reply->text=chat_dup("原文または区切りの範囲を一意に確定できません。原文を補ってから再実行してください。");
        ok=reply->text!=NULL;
        if(ok){c->reading_active=c->legacy_reading_active=false;history_add(c,input,reply->text);}
    }
    ja_transform_free(&a);work_free(&w);md_decision_result_free(&d);
    if(!ok)md_chat_reply_free(reply);
    return ok;
}
/* The generated documents are candidates, not new world facts.  HDS
 * retains the same content-addressed admission operation. */
static bool ja_generated_turn(MdChat*c,const char*input,MdChatReply*reply,bool*handled){
    JwAnswer work={0};JsAnswer story={0};*handled=false;
    bool ok=ja_work_construct(input,&work);
    if(ok&&!work.recognized)ok=ja_story_construct(input,&story);
    if(!ok){ja_work_free(&work);ja_story_free(&story);return false;}
    if(!work.recognized&&!story.recognized){ja_work_free(&work);ja_story_free(&story);return true;}
    *handled=true;Work w={0};MdDecisionResult d={0};char ticket[65]={0};
    bool is_story=story.recognized,complete=is_story?story.complete:work.complete;
    char **candidate=is_story?&story.text:&work.text;
    const char*proof=is_story?story.proof:work.proof;
    Evidence*e=coordinate(&w,"利用者要求",is_story?"日本語創作構成":"日本語の明示記録演算");
    ok=e!=NULL;
    if(ok&&complete)ok=document_evidence(e,input,proof,*candidate,ticket);
    if(ok)ok=decide(c,&w,&d);
    if(ok){
        reply->resolved=complete&&document_selected(&d,ticket);reply->decision_actions=d.actions;
        if(reply->resolved){reply->text=*candidate;*candidate=NULL;c->document_candidate=true;c->pending_form_document=true;}
        else reply->text=chat_dup(is_story?"指定設定の不足・重複・非対応条件があるため、創作内容を確定できません。":"記録の型・参照先・値・計算上限のいずれかが不足または不適合です。処理を保留します。");
        ok=reply->text!=NULL;
        if(ok){c->reading_active=c->legacy_reading_active=false;history_add(c,input,reply->text);}
    }
    ja_work_free(&work);ja_story_free(&story);work_free(&w);md_decision_result_free(&d);
    if(!ok)md_chat_reply_free(reply);
    return ok;
}
static bool ja_grammar_turn(MdChat*c,const char*input,MdChatReply*reply,bool*handled){
    JgrAnswer a={0};*handled=false;
    if(!ja_grammar_construct(input,&a))return false;
    if(!a.recognized){ja_grammar_free(&a);return true;}
    *handled=true;Work w={0};MdDecisionResult d={0};char ticket[65]={0};
    Evidence*e=coordinate(&w,"利用者要求","日本語の明示文法変換");
    bool ok=e!=NULL;
    if(ok&&a.complete)ok=document_evidence(e,input,a.proof,a.text,ticket);
    if(ok)ok=decide(c,&w,&d);
    if(ok){
        reply->resolved=a.complete&&document_selected(&d,ticket);reply->decision_actions=d.actions;
        if(reply->resolved){reply->text=a.text;a.text=NULL;}
        else reply->text=chat_dup("指定された語・形・文法条件から、一意の語形を確定できません。");
        ok=reply->text!=NULL;
        if(ok){c->reading_active=c->legacy_reading_active=false;history_add(c,input,reply->text);}
    }
    ja_grammar_free(&a);work_free(&w);md_decision_result_free(&d);
    if(!ok)md_chat_reply_free(reply);
    return ok;
}
static bool universal_generation_turn(MdChat*c,const char*original,const OutContract*format,MdChatReply*reply,bool*handled){
    *handled=false;UgAnswer a={0};
    bool ok=ug_construct(&c->knowledge,original,c->last_resolved?c->last_answer:NULL,format,&a);
    if(ok&&a.recognized&&(a.exclusive||(a.complete&&a.text&&a.proof))){
        Work w={0};MdDecisionResult d={0};char ticket[65]={0};
        Evidence*e=coordinate(&w,"利用者要求","意味構造と出力制約の構成");
        ok=e&&(!a.complete||document_evidence(e,original,a.proof,a.text,ticket))&&decide(c,&w,&d);
        if(ok&&a.complete&&document_selected(&d,ticket)){
            *handled=true;reply->resolved=true;reply->decision_actions=d.actions;
            reply->text=a.text;a.text=NULL;c->document_candidate=true;c->pending_form_document=true;
            c->reading_active=c->legacy_reading_active=false;history_add(c,original,reply->text);
        }
        else if(ok&&a.exclusive){
            *handled=true;reply->resolved=false;reply->decision_actions=d.actions;
            reply->text=chat_dup(chat_is_english(original)?"The specified operations cannot be completed without changing their constraints.":"指定された操作列を条件を保持したまま完了できません。");
            ok=reply->text!=NULL;
            if(ok){c->reading_active=c->legacy_reading_active=false;history_add(c,original,reply->text);}
        }
        work_free(&w);md_decision_result_free(&d);
    }
    ug_answer_free(&a);return ok;
}
static bool chat_turn_unit_impl(MdChat *c,const char *input,const char *original,const OutContract *format,MdChatReply *reply,bool *validated){
    *validated=false;
    bool ja_generated=false;if(!ja_generated_turn(c,original,reply,&ja_generated))return false;if(ja_generated)return true;
    bool ja_grammar=false;if(!ja_grammar_turn(c,original,reply,&ja_grammar))return false;if(ja_grammar)return true;
    bool ja_transformed=false;if(!ja_transform_turn(c,original,reply,&ja_transformed))return false;if(ja_transformed)return true;
    bool ja_calculated=false;if(!ja_formula_turn(c,input,reply,&ja_calculated))return false;if(ja_calculated)return true;
    if(format->owner){
        bool universal=false;if(!universal_generation_turn(c,original,format,reply,&universal))return false;
        if(universal){*validated=true;return true;}
        c->reading_active=c->legacy_reading_active=false;
        if(format->owner==1){c->conversation_used=true;c->events.used=true;}
        bool authored=false,ok=writer_format_turn(c,original,format,reply,&authored);
        if(ok&&!authored)ok=author_turn(c,original,format,reply,&authored);
        if(ok&&!authored)ok=format_prior_turn(c,original,format,reply);
        *validated=true;return ok;
    }
    /* Fresh passages are explicit local sources, regardless of other
       words in their payload. Retained reference control has precedence
       over the implicit scope of an earlier passage question. */
    if(passage_header(input)){
        bool reading=false;if(!reading_turn(c,input,reply,&reading))return false;if(reading)return true;
    }
    NamedReferenceRequest nr=named_reference_parse(input);
    if(nr.kind!=NR_NONE){c->reading_active=c->legacy_reading_active=false;return named_reference_turn(c,input,&nr,reply);}
    ReferenceRequest reference=reference_parse(input);
    if(reference.kind!=REF_NONE){c->reading_active=c->legacy_reading_active=false;return reference_turn(c,input,reference,reply);}
    /* An active passage owns a subsequent explicit question until a
       new task/reference takes ownership. Do not let a generic writer
       or knowledge lookup intercept a source-bound question. */
    if(c->reading_active&&(source_interrogative(input)||reading_request_form(input)||reading_ja_table_scope(input)||reading_ja_table_source_scope(c->reading.text,input)||reading_ja_numeric_scope(input)||reading_ja_graph_scope(input)||reading_ja_discourse_scope(&c->knowledge,input)||reading_ja_coordinates_scope(&c->knowledge,input)||reading_ja_morphx_scope(&c->knowledge,input)||reading_scope_continuation(&c->knowledge,c->reading.text,&c->reading_index,input)||reading_exp4_ctx_scope(&c->knowledge,c->reading.text,&c->reading_index,input))){
        bool reading=false;if(!reading_turn(c,input,reply,&reading))return false;if(reading)return true;
    }
    bool ja_known=false;if(!ja_knowledge_turn(c,input,reply,&ja_known))return false;if(ja_known)return true;
    /* A complete registered Japanese fact question is an atomic semantic
       coordinate even when its entity contains a number, hyphen or words
       such as "comparison". Session facts still retain normal priority. */
    SemPlan exact={0};
    if(!ja_exact_fact_plan(&c->knowledge,input,&exact))return false;
    if(exact.handled&&!current_request(input)){
        PassageTask session={0};SemPlan session_plan={0};
        bool ok=sessionfact_plan(&c->knowledge,&c->meaning,&c->focus,input,&session,&session_plan);
        if(ok)ok=semantic_turn(c,session.handled?&session_plan:&exact,input,reply,session.handled?&session:NULL,true);
        sem_plan_free(&session_plan);passage_free(&session);sem_plan_free(&exact);
        if(ok)c->reading_active=c->legacy_reading_active=false;
        return ok;
    }
    sem_plan_free(&exact);

    bool named=false;if(!named_draft_turn(c,input,reply,&named))return false;if(named){c->reading_active=c->legacy_reading_active=false;return true;}
    bool universal=false;if(!universal_generation_turn(c,original,format,reply,&universal))return false;
    if(universal){*validated=true;return true;}
    bool composed=false;if(!content_turn(c,input,format,reply,&composed))return false;if(composed){c->reading_active=c->legacy_reading_active=false;*validated=format->handled;return true;}
    bool sections=false;if(!section_turn(c,input,reply,&sections))return false;if(sections){c->reading_active=c->legacy_reading_active=false;return true;}
    bool authored=false;bool author_ok=author_turn(c,original,format,reply,&authored);
    if(!author_ok)return false;
    if(authored){c->reading_active=c->legacy_reading_active=false;*validated=true;return true;}
    bool written=false;if(!writer_turn(c,input,format,reply,&written))return false;
    if(written){c->reading_active=c->legacy_reading_active=false;*validated=true;return true;}
    if(revision_recognize(input)){c->reading_active=c->legacy_reading_active=false;return strlen(input)>CHAT_TEXT_MAX?revision_turn(c,input,reply,true):turn_one(c,input,reply,true);}
    MeaningAnswer plan={0};bool planned_document=false;
    if(!infer_plan_query(&c->knowledge,&c->meaning,input,reference_current(&c->references)->doc.text,c->last_document,&plan,&planned_document))return false;
    if(plan.handled){
        c->reading_active=c->legacy_reading_active=false;
        bool ok=meaning_turn(c,&plan,input,reply,true);
        if(ok&&reply->resolved&&planned_document)c->document_candidate=true;
        meaning_answer_free(&plan);return ok;
    }
    meaning_answer_free(&plan);
    /* Grounded planning owns requests with an established causal goal.
       The general practical author is a fallback, not an alternative source. */
    bool score_authored=false;
    if(!score_author_turn(c,input,reply,&score_authored))return false;
    if(score_authored)return true;
    bool artifact=false;if(!artifact_turn(c,input,original,format,reply,&artifact))return false;
    if(artifact){c->reading_active=c->legacy_reading_active=false;*validated=format->handled;return true;}
    /* Explicit dictionary requests start a new task; ordinary
       passage questions remain in the reading path. */
    bool dictionary=false;if(!dictionary_turn(c,input,reply,&dictionary))return false;if(dictionary){c->reading_active=c->legacy_reading_active=false;return true;}
    bool reading=false;if(!reading_turn(c,input,reply,&reading))return false;if(reading)return true;
    if(strlen(input)>CHAT_TEXT_MAX)return long_document_turn(c,input,reply);
    return chat_turn_core(c,input,reply);
}
static bool validate_unit_format(MdChat *c,const char *input,const OutContract *contract,MdChatReply *reply){
    /* The fact/content decision and the response representation are
       separate contracts. An unresolved answer can still be serialized
       in the explicitly requested format without fabricating a result.
       Do not promote a diagnostic to accepted source or document content. */
    if(!reply->resolved){
        if(!reply->text||contract->owner||contract->contradictory)return true;
        if(!form_snapshot_set(&c->status_form,reply->text,contract))return false;
        char *surface=NULL,*obs=NULL;bool pass=false;
        bool ok=contract_realize(contract,reply->text,&surface,&pass,&obs);
        if(ok&&!pass){free(surface);free(obs);surface=obs=NULL;
            ok=status_projection(contract,reply->text,&surface,&obs,&pass);}
        if(ok&&pass&&surface&&strcmp(surface,reply->text)){
            Work w={0};MdDecisionResult d={0};char ticket[65]={0};
            Evidence *e=coordinate(&w,"利用者要求","未解決状態を保った応答形式");
            ok=e&&document_evidence(e,input,obs,surface,ticket)&&decide(c,&w,&d);
            if(ok){reply->decision_actions+=d.actions;
                if(document_selected(&d,ticket)){free(reply->text);reply->text=surface;surface=NULL;}
            }
            work_free(&w);md_decision_result_free(&d);
        }
        free(surface);free(obs);return ok;
    }
    char *candidate=NULL,*observation=NULL;bool fulfilled=false;
    bool ok=contract_realize(contract,reply->text,&candidate,&fulfilled,&observation);
    if(ok&&!fulfilled&&contract->range[OUT_WORDS].active){
        char *localized=localized_result_surface(&c->pending_result,contract,reply->text);
        if(localized){
            char *alt=NULL,*obs=NULL;bool pass=false;
            ok=contract_realize(contract,localized,&alt,&pass,&obs);
            if(ok&&pass){free(candidate);free(observation);candidate=alt;observation=obs;alt=obs=NULL;fulfilled=true;}
            free(alt);free(obs);free(localized);
        }
    }
    /* A deterministic single calculation has a complete value independent
     * of its local evaluation trace. A requested compact surface may omit
     * the trace from display, never from the retained typed result. Do not
     * do this for facts, retrieved sources, or an explicit evidence request. */
    if(ok&&!fulfilled&&c->pending_result.complete&&c->pending_result.n==1&&c->pending_result.items[0].kind==RESULT_CALC
        &&!chat_contains(input,"evidence")&&!chat_contains(input,"source")&&!chat_contains(input,"explain")&&!chat_contains(input,"show your work")
        &&!chat_contains(input,"根拠")&&!chat_contains(input,"途中式")&&!chat_contains(input,"説明")){
        const char *value=c->pending_result.items[0].value;
        char *alt=NULL,*obs=NULL;bool pass=false;
        ok=contract_realize(contract,value,&alt,&pass,&obs);
        if(ok&&pass){ok=form_snapshot_set(&c->pending_form,value,contract);if(ok){free(candidate);free(observation);candidate=alt;observation=obs;alt=obs=NULL;fulfilled=true;}}
        free(alt);free(obs);
    }
    Work w={0};MdDecisionResult d={0};char ticket[65]={0};
    Evidence *e=ok?coordinate(&w,"利用者要求","出力制約と内容の検証"):NULL;
    if(ok)ok=e&&document_evidence(e,input,observation,fulfilled?candidate:NULL,ticket)&&decide(c,&w,&d);
    if(ok){
        reply->decision_actions+=d.actions;reply->resolved=document_selected(&d,ticket);
        /* A newly supplied literal boundary may itself contain content.
         * A prior source-derived snapshot must not hide that added text. */
        if(c->document_candidate&&contract_adds_content(contract)&&strcmp(candidate,reply->text)){
            content_material_free(c->pending_material);c->pending_material=NULL;
        }
        if(ok&&!reply->resolved&&c->pending_form.base&&((c->pending_result.complete&&c->pending_result.n)||
            (c->pending_form_document&&c->document_candidate)))
            ok=retry_form_set(c,c->pending_form.base,contract,c->document_candidate);
        free(reply->text);reply->text=candidate;candidate=NULL;
        if(!reply->resolved){
            ChatBuf b={0};if(strlen(reply->text)<=CHAT_TEXT_MAX)cb_add(&b,reply->text);
            cb_fmt(&b,contract->english?"\n\nAdditional output constraints not fully satisfied: %s. The requested content or purpose has not been fully fulfilled.":"\n\n指定した出力条件には未適合です: %s。要求された内容・目的を完全には満たしていません。",observation);
            free(reply->text);reply->text=cb_take(&b);ok=reply->text!=NULL;
        }
    }
    if(!ok||!reply->resolved){c->document_candidate=false;c->document_update_selected=false;}
    free(candidate);free(observation);work_free(&w);md_decision_result_free(&d);return ok;
}
/* Failure status is content too. A machine-readable contract must not
 * append free text after a JSON object when some other requirement is
 * unresolved. Keep the diagnostic and the unresolved state, and adopt
 * only the independently verified representation through HDS. */
static bool preserve_json_envelope(MdChat*c,const char*input,const OutContract*format,MdChatReply*reply){
    if(!format->json||!reply->text||reply->resolved)return true;
    OutContract envelope={0};envelope.handled=envelope.json=true;envelope.english=format->english;
    bool pass=false;char *obs=NULL,*surface=NULL;
    bool ok=contract_verify(&envelope,reply->text,&pass,&obs);free(obs);obs=NULL;
    if(!ok||pass)return ok;
    ok=contract_realize(&envelope,reply->text,&surface,&pass,&obs);
    if(ok&&pass&&surface){
        Work w={0};MdDecisionResult d={0};char ticket[65]={0};
        Evidence *e=coordinate(&w,"利用者要求","未解決状態のJSON表現");
        ok=e&&document_evidence(e,input,obs,surface,ticket)&&decide(c,&w,&d);
        if(ok){reply->decision_actions+=d.actions;if(document_selected(&d,ticket)){free(reply->text);reply->text=surface;surface=NULL;}}
        work_free(&w);md_decision_result_free(&d);
    }
    free(surface);free(obs);return ok;
}
/* Publish only an accepted content surface and the exact contract used.
 * A rejected format revision retains its selected preceding owner so
 * a correction can retry without treating the diagnostic as content. */
static bool publish_answer_form(MdChat *c,const MdChatReply *reply,bool retain){
    if(!reply->resolved){if(!retain){form_snapshot_free(&c->answer_form);result_free(&c->answer_form_result);writer_state_free(c->answer_writer);c->answer_writer=NULL;c->answer_form_document=false;}return true;}
    if(!c->pending_form.base&&!form_snapshot_set(&c->pending_form,reply->text,NULL))return false;
    ResultSet result={0};if(!result_copy(&result,&c->pending_result))return false;
    if(c->document_candidate&&(!content_material_set_form(&c->pending_material,&c->pending_form)||
        (c->pending_writer&&!content_material_set_writer(&c->pending_material,c->pending_writer)))){result_free(&result);return false;}
    form_snapshot_free(&c->answer_form);c->answer_form=c->pending_form;c->pending_form=(FormSnapshot){0};
    result_free(&c->answer_form_result);c->answer_form_result=result;writer_state_free(c->answer_writer);c->answer_writer=c->pending_writer;c->pending_writer=NULL;c->answer_form_document=c->document_candidate||c->pending_form_document;return true;
}
/* Standing response controls are a separate decision coordinate. They
 * cannot replace the previous content owner or be sent to WebRun. An
 * invalid change leaves the previously adopted policy untouched. */
/* Base and finite-lifetime overlay are independent owners. Overlay
 * precedence is explicit and expires without changing the base. */
static bool standing_effective(const OutContract*base,const OutContract*temporary,size_t remaining,OutContract*out){
    if(!contract_clone(base,out))return false;
    if(remaining&&!contract_update(out,temporary)){contract_free(out);return false;}
    return true;
}
static bool standing_description(const OutContract*base,const OutContract*temporary,size_t remaining,ChatBuf*b,bool en){
    if(!contract_description(base,b,en))return false;
    if(!remaining)return true;
    if(!cb_fmt(b,tr(en,"\n一時条件：残り %zu 件の成立回答\n","\nTemporary format: %zu accepted answers remaining\n"),remaining))return false;
    if(temporary->reset)return cb_add(b,tr(en,"一時的に基底条件を適用しない","Temporarily bypass the base conditions"));
    return cb_add(b,temporary->additive?tr(en,"追加モード\n","Intersect with base\n"):tr(en,"指定軸の一時変更モード\n","Temporarily replace selected axes\n"))&&contract_description(temporary,b,en);
}
static bool standing_turn(MdChat*c,const char*input,const StandingRequest*p,MdChatReply*reply){
    OutContract next={0},temporary={0},effective={0};ChatBuf previous={0},candidate={0},message={0};Work w={0};MdDecisionResult d={0};
    char ticket[65]={0};char *new_origin=NULL;
    size_t remaining=c->session_remaining;
    bool change=p->kind!=STANDING_STATUS,valid=p->kind!=STANDING_INVALID;
    bool base_change=p->kind==STANDING_CHANGE||p->kind==STANDING_REPLACE||p->kind==STANDING_CLEAR||p->kind==STANDING_REMOVE;
    bool temp_change=p->kind==STANDING_TEMPORARY||p->kind==STANDING_CANCEL_TEMP||p->kind==STANDING_CLEAR;
    bool ok=standing_description(&c->session_format,&c->session_temporary,c->session_remaining,&previous,true);
    if(ok&&c->session_format_source)ok=cb_fmt(&previous,"\nbase control [%zu bytes]: %s",strlen(c->session_format_source),c->session_format_source);
    if(ok&&c->session_temporary_source)ok=cb_fmt(&previous,"\ntemporary control [%zu bytes]: %s",strlen(c->session_temporary_source),c->session_temporary_source);
    if(ok&&valid){
        if(p->kind!=STANDING_REPLACE&&p->kind!=STANDING_CLEAR)ok=contract_clone(&c->session_format,&next);
        if(ok&&(p->kind==STANDING_CHANGE||p->kind==STANDING_REPLACE))ok=contract_update(&next,&p->change);
        if(ok&&p->kind==STANDING_REMOVE)ok=contract_remove(&next,&p->change);
        if(ok&&p->kind==STANDING_TEMPORARY){remaining=p->remaining;ok=contract_clone(&p->change,&temporary);}
        else if(ok&&temp_change)remaining=0;
        else if(ok)ok=contract_clone(&c->session_temporary,&temporary);
        if(ok)ok=standing_effective(&next,&temporary,remaining,&effective);
        valid=ok&&!next.contradictory&&!next.unparsed_constraint&&!temporary.contradictory&&!temporary.unparsed_constraint&&
            !effective.contradictory&&!effective.unparsed_constraint&&!(effective.json&&effective.uppercase)&&(!change||c->session_format_revision<SIZE_MAX);
        if(ok&&valid)ok=standing_description(&next,&temporary,remaining,&candidate,true)&&cb_fmt(&candidate,"\nrevision: %zu",c->session_format_revision+(change?1u:0u));
        if(ok&&valid&&change){new_origin=chat_dup(input);ok=new_origin!=NULL;}
    }
    Evidence *e=ok?coordinate(&w,"利用者要求","会話の継続出力条件"):NULL;
    ok=ok&&e&&document_evidence(e,input,previous.s,valid?candidate.s:NULL,ticket)&&decide(c,&w,&d);
    if(ok){
        bool adopted=document_selected(&d,ticket);reply->decision_actions=d.actions;reply->resolved=adopted;
        if(adopted){
            /* Allocate the complete acknowledgement before modifying the
               adopted state. Control operations are atomic. */
            ok=cb_add(&message,change?tr(p->english,"継続出力条件を更新しました。","Standing response format updated."):tr(p->english,"現在の継続出力条件です。","Standing response format status."))&&
                cb_fmt(&message,tr(p->english," 改訂 %zu。\n"," Revision %zu.\n"),c->session_format_revision+(change?1u:0u))&&standing_description(&next,&temporary,remaining,&message,p->english);
            if(ok){reply->text=cb_take(&message);ok=reply->text!=NULL;}
            if(ok&&change){
                if(base_change){contract_free(&c->session_format);c->session_format=next;next=(OutContract){0};free(c->session_format_source);c->session_format_source=new_origin;new_origin=NULL;}
                if(temp_change){contract_free(&c->session_temporary);c->session_temporary=temporary;temporary=(OutContract){0};free(c->session_temporary_source);c->session_temporary_source=remaining?new_origin:NULL;if(remaining)new_origin=NULL;c->session_remaining=remaining;}
                c->session_format_revision++;
            }
        }else{
            ok=cb_add(&message,tr(p->english,"継続出力条件を成立させられません。従来の条件は変更していません。","Standing response format could not be adopted. The existing conditions are unchanged."));
            if(ok){reply->text=cb_take(&message);ok=reply->text!=NULL;}
        }
        c->conversation_used=true;c->events.used=true;
    }
    free(new_origin);free(previous.s);free(candidate.s);free(message.s);contract_free(&next);contract_free(&temporary);contract_free(&effective);
    work_free(&w);md_decision_result_free(&d);if(!ok)md_chat_reply_free(reply);return ok;
}
static bool standing_conflict(MdChat*c,const char*input,const OutContract*contract,MdChatReply*reply){
    Work w={0};MdDecisionResult d={0};ChatBuf observed={0};
    Evidence*e=coordinate(&w,"利用者要求","継続出力条件と今回条件の両立");
    bool ok=e&&contract_description(contract,&observed,true)&&evidence_add(e,"不適合","出力条件の競合",observed.s,"standing-format-v1")&&decide(c,&w,&d);
    if(ok){reply->decision_actions=d.actions;reply->resolved=false;reply->text=chat_dup(tr(chat_is_english(input),"今回の条件と継続出力条件を両立できません。条件を変更するか「今回だけ：」で明示的に例外を指定してください。","This request and the standing response format are incompatible. Change the conditions or specify an exception with 'For this answer only:'."));
        ok=reply->text!=NULL;c->conversation_used=true;c->events.used=true;}
    free(observed.s);work_free(&w);md_decision_result_free(&d);return ok;
}
static bool continuation_contract(MdChat *c,const char *input,const char *body,OutContract *change,MdChatReply *reply,size_t *actions,bool *accepted){
    OutContract adopted={0};ChatBuf proof={0};Work w={0};MdDecisionResult d={0};char ticket[65]={0};
    bool valid=c->answer_form.base!=NULL&&!change->owner;
    char *request=change->request?chat_dup(change->request):NULL;
    bool ok=!change->request||request!=NULL;
    if(ok&&valid)ok=contract_clone(&c->answer_form.format,&adopted)&&contract_update(&adopted,change)&&
        contract_description(&c->answer_form.format,&proof,true)&&cb_add(&proof,"\nNew body: ")&&cb_add(&proof,body)&&
        cb_add(&proof,"\nAdopted format: ")&&contract_description(&adopted,&proof,true);
    adopted.english=chat_is_english(body);
    valid=valid&&ok&&!adopted.contradictory&&!adopted.unparsed_constraint;
    Evidence *e=ok?coordinate(&w,"利用者要求","直前の成立回答からの形式継承"):NULL;
    ok=ok&&e&&document_evidence(e,input,c->answer_form.base,valid?proof.s:NULL,ticket)&&decide(c,&w,&d);
    *accepted=ok&&document_selected(&d,ticket);
    if(ok&&*accepted){
        *actions+=d.actions;contract_free(change);*change=adopted;adopted=(OutContract){0};change->request=request;request=NULL;
    }else if(ok){
        reply->decision_actions=d.actions;reply->text=chat_dup(tr(chat_is_english(input),"継承できる直前の成立回答の形式がないか、条件が両立しません。","There is no compatible accepted prior answer format to inherit."));
        ok=reply->text!=NULL;c->conversation_used=true;c->events.used=true;
    }
    free(request);free(proof.s);contract_free(&adopted);work_free(&w);md_decision_result_free(&d);return ok;
}
static bool chat_turn_unit_with(MdChat *c,const char *input,const OutContract *each,bool standing,MdChatReply *reply){
    c->reference_control=false;
    NamedReferenceRequest nr=named_reference_parse(input);
    if(nr.kind!=NR_NONE&&(!nr.valid||(nr.kind!=NR_ASK&&nr.kind!=NR_SHOW))){
        c->reference_control=true;c->conversation_used=true;c->events.used=true;
        return named_reference_turn(c,input,&nr,reply);
    }
    result_free(&c->pending_result);form_snapshot_free(&c->pending_form);writer_state_free(c->pending_writer);c->pending_writer=NULL;c->writer_followup=false;c->pending_form_document=false;
    OutContract format={0};bool validated=false;
    char *surface=NULL;size_t compilation_actions=0;
    const char *inherited_body=contract_continuation_body(input);const char *body=inherited_body?inherited_body:input;
    bool ok=request_surface_compile(&c->knowledge,body,&surface);
    if(ok&&surface){
        Work w={0};MdDecisionResult d={0};char ticket[65]={0};
        Evidence *e=coordinate(&w,"利用者要求","外側の依頼形式の同値変換");
        ok=e&&document_evidence(e,input,input,surface,ticket)&&decide(c,&w,&d);
        if(ok){compilation_actions=d.actions;if(!document_selected(&d,ticket)){free(surface);surface=NULL;}}
        work_free(&w);md_decision_result_free(&d);
    }
    const char *normalized=surface?surface:body;
    if(ok)ok=contract_parse(normalized,&format);
    if(ok&&inherited_body){
        bool accepted=false;ok=continuation_contract(c,input,normalized,&format,reply,&compilation_actions,&accepted);
        if(ok&&!accepted){contract_free(&format);free(surface);return true;}
    }
    if(ok&&each&&each->handled){format.english=chat_is_english(normalized);ok=contract_intersect(&format,each);}
    if(ok&&standing&&format.contradictory){
        ok=standing_conflict(c,input,&format,reply);
        contract_free(&format);free(surface);return ok;
    }
    if(ok&&format.deictic&&format.owner==1&&c->answer_form_document)format.owner=2;
    if(ok&&!format.owner){form_snapshot_free(&c->status_form);retry_form_clear(c);retry_write_clear(c);}
    const char *control=ok&&format.handled&&format.request?format.request:normalized;
    /* Explicit free-content constraints may use the compositional spelling /
       grammar planner. A fully verified candidate competes at the same HDS
       document boundary; existing content, standing format and retained
       owners never become delegated fictional generation. */
    char *constructed=NULL;bool recognized=false;
    if(ok&&!inherited_body&&!standing&&(!each||!each->handled)&&!format.owner)
        ok=constrained_construct(&c->knowledge,normalized,&constructed,&recognized);
    if(ok&&constructed&&format.handled){
        OutContract checked=format;checked.unparsed_constraint=false;
        /* Independently parsed original lexical counts remain mandatory. */
        bool pass=false;char *obs=NULL;ok=contract_verify(&checked,constructed,&pass,&obs);
        free(obs);if(ok&&!pass){free(constructed);constructed=NULL;}
    }
    if(ok&&constructed){
        Work w={0};MdDecisionResult d={0};char ticket[65]={0};
        Evidence *e=coordinate(&w,"利用者要求","構成制約の独立検証済み候補");
        ok=e&&document_evidence(e,input,"fully parsed spelling, lexical positions and nested cardinalities; independently verified serialized output",constructed,ticket)&&decide(c,&w,&d);
        if(ok){reply->decision_actions=d.actions;reply->resolved=document_selected(&d,ticket);
            if(reply->resolved){reply->text=constructed;constructed=NULL;validated=true;c->reading_active=c->legacy_reading_active=false;c->document_candidate=false;
                history_add(c,input,reply->text);}
            else ok=chat_turn_unit_impl(c,control,normalized,&format,reply,&validated);
        }
        work_free(&w);md_decision_result_free(&d);
    }else if(ok)ok=chat_turn_unit_impl(c,control,normalized,&format,reply,&validated);
    free(constructed);
    if(ok)reply->decision_actions+=compilation_actions;
    if(ok&&reply->resolved&&!c->pending_form.base)ok=form_snapshot_set(&c->pending_form,reply->text,format.handled&&!validated?&format:NULL);
    if(ok&&format.handled&&!validated)ok=validate_unit_format(c,input,&format,reply);
    if(ok&&format.handled)ok=preserve_json_envelope(c,input,&format,reply);
    /* 非成立応答の本文と形式は、成立内容・文書と分離して保持する。
       後続の明示的な応答形式要求は、その状態文に対して実行可能。 */
    if(ok&&!reply->resolved&&!format.owner&&!format.handled&&!c->retry_form.base&&
       !c->retry_write_plan.valid&&reply->text)
        ok=form_snapshot_set(&c->status_form,reply->text,NULL);
    if(ok&&reply->resolved){form_snapshot_free(&c->status_form);retry_form_clear(c);retry_write_clear(c);}
    if(ok&&(format.handled||surface||inherited_body)){
        ok=chat_text(&c->last_input,input)&&chat_text(&c->last_answer,reply->text);
        if(ok&&c->turn_count){Turn *last=&c->history[c->turn_count-1];ok=chat_text(&last->input,input)&&chat_text(&last->answer,reply->text);}
    }
    bool prior_literal=false;RevisionScope edit=revision_scope(normalized,&prior_literal);
    if(ok)ok=publish_answer_form(c,reply,c->writer_followup||format.owner==1||(format.deictic&&format.owner==2&&c->answer_form_document)||(edit==REV_LITERAL&&prior_literal));
    contract_free(&format);form_snapshot_free(&c->pending_form);writer_state_free(c->pending_writer);c->pending_writer=NULL;
    if(ok){
        result_free(&c->result);c->last_resolved=reply->resolved;
        if(reply->resolved){c->result=c->pending_result;c->pending_result=(ResultSet){0};}
    }else md_chat_reply_free(reply);
    result_free(&c->pending_result);free(surface);return ok;
}
/* Execute an adopted dependency plan through ordinary unit dispatch. Each
 * result retains its identity and each successful document is committed
 * independently; a failed prerequisite cannot become a content source. */
static bool workflow_guard(MdChat *c,const TaskGuard *guard,bool *applies,size_t *actions){
    *applies=true;if(!guard->active)return true;
    if(guard->index>=c->tasks.n)return false;
    TaskState observed=c->tasks.records[guard->index].state;
    bool matches=(observed==guard->state)!=guard->negative;
    Work w={0};MdDecisionResult d={0};ChatBuf proof={0};
    Evidence *e=coordinate(&w,"複合工程","観測済み工程状態による条件適用");
    bool ok=e&&cb_fmt(&proof,"step=%zu; observed-state=%d; required-state=%d; negated=%d",guard->index+1,(int)observed,(int)guard->state,(int)guard->negative)
        &&evidence_add(e,matches?"適用":"非適用","工程状態の観測",proof.s,"workflow-guard-v1")&&decide(c,&w,&d);
    if(ok){
        *actions+=d.actions;ok=d.closed&&d.count==1&&d.items[0].value_count==1;
        if(ok)*applies=chat_equal(d.items[0].values[0],"適用");
    }
    free(proof.s);work_free(&w);md_decision_result_free(&d);return ok;
}

/* Realize an aggregate format independently of the step contracts.
 * No alternative may discard or rewrite an adopted step body. */
static bool workflow_format(MdChat *c,const TaskPlan *p,const char *input,ChatBuf *b,char *const shown[],bool *resolved,size_t *actions,char **base){
    if(!p->aggregate.handled||!p->valid)return true;
    char *candidate=NULL,*observation=NULL;bool pass=false;
    bool ok=contract_realize(&p->aggregate,b->s,&candidate,&pass,&observation);
    if(ok&&pass){*base=chat_dup(b->s);ok=*base!=NULL;}
    if(ok&&!pass){
        SurfacePlan sp={0};char *alts[TASK_MAX][2]={{0}};
        for(size_t i=0;i<p->n&&ok;i++){
            ChatBuf a={0},d={0};ok=shown[i]&&cb_fmt(&a,tr(p->english,"工程 %zu: %s","Step %zu: %s"),i+1,shown[i])
                &&cb_fmt(&d,"%zu. %s",i+1,shown[i]);
            if(ok){alts[i][0]=cb_take(&a);alts[i][1]=cb_take(&d);ok=alts[i][0]&&alts[i][1];}
            free(a.s);free(d.s);
            if(ok){SurfaceUnit *u=&sp.units[sp.n++];u->alt[0]=alts[i][0];u->alt[1]=alts[i][1];u->count=2;u->join=i?"\n":"";if(p->n==1)u->alt[u->count++]=shown[i];}
        }
        if(ok){
            char *alt_base=NULL,*alt_result=NULL,*alt_obs=NULL;bool alt_pass=false;
            ok=contract_compose(&p->aggregate,&sp,&alt_base,&alt_result,&alt_pass,&alt_obs);
            if(ok&&alt_pass){free(candidate);free(observation);candidate=alt_result;observation=alt_obs;*base=alt_base;pass=true;}
            else{free(alt_base);free(alt_result);free(alt_obs);}
        }
        for(size_t i=0;i<p->n;i++){free(alts[i][0]);free(alts[i][1]);}
    }
    Work w={0};MdDecisionResult d={0};char ticket[65]={0};
    Evidence *e=ok?coordinate(&w,"複合工程","回答全体の出力条件の検証"):NULL;
    if(ok)ok=e&&document_evidence(e,input,observation,pass?candidate:NULL,ticket)&&decide(c,&w,&d);
    if(ok){
        *actions+=d.actions;
        if(pass&&document_selected(&d,ticket)){free(b->s);*b=(ChatBuf){0};ok=cb_add(b,candidate);}
        else{*resolved=false;ok=cb_add(b,tr(p->english,"\n\n回答全体の指定条件を満たせませんでした。","\n\nThe aggregate output constraints could not be satisfied."));}
    }
    work_free(&w);md_decision_result_free(&d);free(candidate);free(observation);return ok;
}

static bool chat_turn_with_contract(MdChat *c,const char *input,MdChatReply *reply,const OutContract *standing){
    if(!reply)return false;
    *reply=(MdChatReply){0};
    if(!c||!input||!*input||strlen(input)>CHAT_INPUT_MAX||!chat_utf8(input))return false;
    const char *continued=contract_continuation_body(input);TaskPlan p={0};size_t continuation_actions=0;
    if(!task_plan(continued?continued:input,&p))return false;
    if(!p.handled){task_free(&p);return chat_turn_unit_with(c,input,standing,standing&&standing->handled,reply);}
    if(continued){bool accepted=false;bool ok=continuation_contract(c,input,continued,&p.aggregate,reply,&continuation_actions,&accepted);if(!ok||!accepted){task_free(&p);return ok;}}
    if(standing&&standing->handled){p.aggregate.english=p.english;if(!contract_intersect(&p.aggregate,standing)){task_free(&p);return false;}if(p.aggregate.contradictory){bool ok=standing_conflict(c,input,&p.aggregate,reply);task_free(&p);return ok;}}
    Work w={0};MdDecisionResult d={0};ChatBuf b={0},plan={0};char ticket[65]={0};char *shown[TASK_MAX]={0},*aggregate_base=NULL;
    bool ok=cb_fmt(&plan,"each-scope=%d; aggregate-scope=%d\n",(int)p.each.handled,(int)p.aggregate.handled);
    for(size_t i=0;i<p.n&&ok;i++){
        const TaskStep *s=&p.steps[i];
        ok=cb_fmt(&plan,"%zu requires-mask=%lu optional-mask=%lu guard-active=%d guard-step=%zu state=%d negative=%d source-payload=%d %s\n",i+1,(unsigned long)s->requires,(unsigned long)s->optional_requires,(int)s->guard.active,s->guard.index+1,(int)s->guard.state,(int)s->guard.negative,(int)s->source_payload,s->request);
    }
    Evidence *e=ok?coordinate(&w,"利用者要求","複合工程の採用"):NULL;
    ok=ok&&e&&document_evidence(e,input,input,p.valid?plan.s:NULL,ticket)&&decide(c,&w,&d);
    size_t actions=d.actions+continuation_actions;bool resolved=p.valid&&document_selected(&d,ticket);TaskMask completed=0,not_applicable=0;
    if(ok&&!resolved)ok=cb_add(&b,tr(p.english,"工程を一意に特定できません。各操作と順序を明示してください。","The action sequence could not be established. Specify each action and its order."));
    else if(ok){
        task_archive_free(&c->tasks);
        for(size_t i=0;i<p.n&&ok;i++){
            if(i)ok=cb_add(&b,"\n\n");
            if(ok)ok=cb_fmt(&b,tr(p.english,"## 工程 %zu\n","## Step %zu\n"),i+1);
            if(!ok)break;
            bool applies=false;ok=workflow_guard(c,&p.steps[i].guard,&applies,&actions);
            if(!ok)break;
            if(!applies){
                const char *notice=tr(p.english,"指定条件が成立しないため、この工程は非該当です。","Not applicable: the specified step-state condition does not hold.");
                ok=cb_add(&b,notice)&&task_archive_record(&c->tasks,TASK_NOT_APPLICABLE,NULL,NULL,NULL,false);
                not_applicable|=UINT32_C(1)<<i;c->last_resolved=false;result_free(&c->result);
                if(ok&&p.aggregate.handled){shown[i]=chat_dup(notice);ok=shown[i]!=NULL;}
                if(ok)history_add(c,p.steps[i].request,notice);
                continue;
            }
            TaskMask missing=p.steps[i].requires&~(completed|(not_applicable&p.steps[i].optional_requires));
            if(missing){
                const char *notice=missing==(i?UINT32_C(1)<<(i-1):0)?
                    tr(p.english,"前工程が未確定のため、この依存工程は実行していません。","Not executed: the preceding required action is unresolved."):
                    tr(p.english,"指定された依存工程が未確定のため、実行していません。","Not executed: a specified prerequisite step is unresolved.");
                ok=cb_add(&b,notice)&&task_archive_record(&c->tasks,TASK_BLOCKED,NULL,NULL,NULL,false);
                resolved=false;c->last_resolved=false;result_free(&c->result);
                if(ok&&p.aggregate.handled){shown[i]=chat_dup(notice);ok=shown[i]!=NULL;}
                if(ok)history_add(c,p.steps[i].request,notice);
                continue;
            }
            c->document_candidate=false;c->document_update_selected=false;
            MdChatReply part={0};ok=chat_turn_unit_with(c,p.steps[i].request,&p.each,false,&part);
            if(c->reference_control){result_free(&c->result);c->last_resolved=false;c->reference_control=false;}
            if(ok){
                actions+=part.decision_actions;resolved&=part.resolved;
                bool document=part.resolved&&c->document_candidate;
                ok=cb_add(&b,part.text);
                if(ok&&p.aggregate.handled){shown[i]=chat_dup(part.text);ok=shown[i]!=NULL;}
                if(ok&&document)ok=named_draft_commit(&c->documents,&c->last_document,&c->document_material,part.text,c->document_update_selected,&c->pending_material);
                if(ok)ok=task_archive_record(&c->tasks,part.resolved?TASK_DONE:TASK_UNRESOLVED,part.text,&c->result,document?c->document_material:NULL,document);
                if(part.resolved)completed|=UINT32_C(1)<<i;
            }
            c->document_candidate=false;c->document_update_selected=false;content_material_free(c->pending_material);c->pending_material=NULL;md_chat_reply_free(&part);
        }
    }
    if(ok&&p.valid&&document_selected(&d,ticket)&&p.aggregate.handled)ok=workflow_format(c,&p,input,&b,shown,&resolved,&actions,&aggregate_base);
    result_free(&c->result);
    /* If the *whole* previous answer is a completed set of typed
     * results, preserve its values for a subsequent ordinary document
     * request. Partial workflows remain accessible only by explicit
     * accepted step owners, not by pretending all have closed. */
    if(ok&&resolved){
        c->result.complete=true;
        for(size_t i=0;i<c->tasks.n&&ok&&c->result.complete;i++){
            if(c->tasks.records[i].state==TASK_NOT_APPLICABLE)continue;
            const ResultSet *r=&c->tasks.records[i].result;
            ok=result_append_closed(&c->result,r);
        }
        if(!c->result.complete)result_free(&c->result);
        /* Independent factual questions retain all their accepted subject
           coordinates, not the last dispatched question alone. */
        if(ok&&p.query_group&&c->result.complete&&c->result.n){
            const char *subjects[SEM_MAX]={0},*relation=NULL;size_t n=0;bool factual=true,homogeneous=true;
            for(size_t i=0;i<c->result.n&&factual;i++){
                const ResultItem *x=&c->result.items[i];if(x->kind!=RESULT_FACT||x->supplied){factual=false;break;}
                const char *subject=kb_alias(&c->knowledge,"entity",x->subject),*r=kb_alias(&c->knowledge,"relation",x->relation);
                if(!relation)relation=r;else if(!chat_equal(relation,r))homogeneous=false;
                bool seen=false;for(size_t j=0;j<n;j++)if(chat_equal(subjects[j],subject))seen=true;
                if(!seen){if(n==SEM_MAX){factual=false;break;}subjects[n++]=subject;}
            }
            if(factual&&n){
                sem_focus_set(&c->focus,subjects,n,homogeneous?relation:NULL);
                ok=chat_text(&c->last_topic,subjects[0])&&chat_text(&c->last_relation,homogeneous?relation:"定義");
            }
        }
    }
    if(ok){reply->text=cb_take(&b);reply->resolved=resolved;reply->decision_actions=actions;ok=reply->text!=NULL;if(ok){history_add(c,input,reply->text);c->last_resolved=resolved;}}
    /* The aggregate response supersedes intermediate step surfaces. */
    form_snapshot_free(&c->answer_form);result_free(&c->answer_form_result);writer_state_free(c->answer_writer);c->answer_writer=NULL;c->answer_form_document=false;
    if(ok&&resolved)ok=form_snapshot_set(&c->answer_form,aggregate_base?aggregate_base:reply->text,p.aggregate.handled?&p.aggregate:NULL)&&result_copy(&c->answer_form_result,&c->result);
    free(b.s);free(plan.s);free(aggregate_base);for(size_t i=0;i<TASK_MAX;i++)free(shown[i]);work_free(&w);md_decision_result_free(&d);task_free(&p);
    if(!ok)md_chat_reply_free(reply);
    return ok;
}

bool md_chat_turn(MdChat *c,const char *input,MdChatReply *reply){
    if(c){c->reference_control=false;c->web_searches=c->web_sources=c->web_failures=c->web_general=c->web_wikipedia=c->web_configured=0;c->conversation_used=false;c->events.used=false;c->document_candidate=false;c->document_update_selected=false;}
    if(!reply)return false;
    *reply=(MdChatReply){0};
    if(!c||!input||!*input||strlen(input)>CHAT_INPUT_MAX||!chat_utf8(input))return false;
    StandingRequest policy={0};if(!standing_request(input,&policy))return false;
    bool ok=true,ordinary=policy.kind==STANDING_NONE;
    OutContract effective={0};
    if(ordinary)ok=standing_effective(&c->session_format,&c->session_temporary,c->session_remaining,&effective)&&chat_turn_with_contract(c,input,reply,&effective);
    else if(policy.kind==STANDING_ONCE){
        /* Bind the exact one-turn exception before dispatch. A normal
           request never suspends the user's standing contract by guess. */
        Work w={0};MdDecisionResult d={0};char ticket[65]={0};
        Evidence *e=coordinate(&w,"利用者要求","今回限りの継続条件例外");
        ok=e&&document_evidence(e,input,policy.request,policy.request,ticket)&&decide(c,&w,&d);
        if(ok&&document_selected(&d,ticket)){
            size_t actions=d.actions;
            ok=chat_turn_with_contract(c,policy.request,reply,NULL);
            if(ok){
                reply->decision_actions+=actions;
                if(c->turn_count&&chat_equal(c->last_input,policy.request))ok=chat_text(&c->last_input,input)&&chat_text(&c->history[c->turn_count-1].input,input);
            }
        }else if(ok){reply->decision_actions=d.actions;reply->text=chat_dup(tr(policy.english,"今回限りの例外を成立させられません。","The one-turn exception could not be established."));ok=reply->text!=NULL;c->conversation_used=true;c->events.used=true;}
        work_free(&w);md_decision_result_free(&d);
    }else ok=standing_turn(c,input,&policy,reply);
    standing_request_free(&policy);contract_free(&effective);
    if(!ok)md_chat_reply_free(reply);
    if(ok&&reply->resolved&&c->document_candidate){ok=named_draft_commit(&c->documents,&c->last_document,&c->document_material,reply->text,c->document_update_selected,&c->pending_material);if(!ok)md_chat_reply_free(reply);}
    if(c){content_material_free(c->pending_material);c->pending_material=NULL;}
    /* The adopted finite scope advances exactly once after an accepted
       top-level content answer. Failed answers and explicit exceptions
       do not consume it, and internal steps cannot advance it. */
    if(ok&&ordinary&&reply->resolved&&!c->reference_control&&c->session_remaining){
        if(!--c->session_remaining){contract_free(&c->session_temporary);free(c->session_temporary_source);c->session_temporary_source=NULL;}
    }
    if(ok){if(!c->conversation_used)conv_context_free(&c->conversation);if(!c->events.used)c->events.focus_valid=false;reply->web_searches=c->web_searches;reply->web_sources=c->web_sources;reply->web_failures=c->web_failures;reply->web_general=c->web_general;reply->web_wikipedia=c->web_wikipedia;reply->web_configured=c->web_configured;}
    return ok;
}
