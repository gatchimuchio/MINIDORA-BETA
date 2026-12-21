/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
typedef struct {MdDecisionQuery qs[8];Evidence evidence[8];char *relations[8],*subjects[8];size_t n;} Work;
static void work_free(Work *w){for(size_t i=0;i<w->n;i++){evidence_free(&w->evidence[i]);free(w->relations[i]);free(w->subjects[i]);}}
static Evidence *coordinate(Work *w,const char *s,const char *r){
    if(w->n==8||!s||!*s||!r||!*r)return NULL;
    size_t i=w->n++;
    w->subjects[i]=chat_dup(s);w->relations[i]=chat_dup(r);
    if(!w->subjects[i]||!w->relations[i])return NULL;
    w->qs[i]=(MdDecisionQuery){w->subjects[i],w->relations[i],"対話","現在",w->evidence[i].e,0};
    return &w->evidence[i];
}
static bool fact(Work *w,const Knowledge *k,const char *s,const char *r,bool english){
    Evidence *e=coordinate(w,s,r);if(!e)return false;
    if(english){ChatBuf b={0};cb_fmt(&b,"%s_en",r);char *rel=cb_take(&b);bool ok=rel&&kb_collect(k,s,rel,e);free(rel);if(!ok)return false;}
    if(!e->n&&!kb_collect(k,s,r,e))return false;
    if(!e->n&&!strcmp(r,"definition"))return kb_collect(k,s,"memory",e);
    return true;
}
static const char *tr(bool en,const char *ja,const char *english){return en?english:ja;}
static bool render(ChatBuf *b,const Knowledge *k,const Work *w,const MdDecisionResult *d,bool en,bool labeled){
    for(size_t i=0;i<d->count;i++){
        const MdDecisionItem *it=&d->items[i];
        if(i)cb_add(b,"\n");
        if(labeled)cb_fmt(b,"%s / %s: ",kb_label(k,"entity",w->subjects[i],en),kb_label(k,"relation",w->relations[i],en));
        if(it->kind==MD_DECISION_UNKNOWN)cb_add(b,tr(en,"確認できる根拠がありません。","I don't have sufficient evidence."));
        else{
            if(it->kind==MD_DECISION_CONFLICT)cb_add(b,tr(en,"根拠が競合しています。確定しません。候補: ","Conflicting evidence; unresolved. Candidates: "));
            for(size_t j=0;j<it->value_count;j++){if(j)cb_add(b," / ");cb_add(b,!strcmp(w->relations[i],"is_a")?kb_label(k,"entity",it->values[j],en):it->values[j]);}
            if(it->origin_count){cb_add(b,tr(en,"\n根拠: ","\nEvidence: "));for(size_t j=0;j<it->origin_count;j++){if(j)cb_add(b,"; ");cb_add(b,it->origins[j]);}}
        }
    }return !b->failed;
}
static bool decide(MdChat *c,Work *w,MdDecisionResult *d){
    for(size_t i=0;i<w->n;i++)w->qs[i].evidence_count=w->evidence[i].n;
    return w->n&&md_decide(&c->decision,w->qs,w->n,d)==MD_OK;
}
static bool search_work(MdChat *c,Work *w,const char *text,bool en,ChatBuf *notice){
    if(c->web_enabled){
        SearchResults results={0};
        if(web_search(text,c->search_endpoint,&results)){
            for(size_t i=0;i<results.count;i++){
                char key[40];snprintf(key,sizeof(key),"検索資料%zu",i+1);Evidence *e=coordinate(w,key,"検索抜粋");
                ChatBuf b={0};cb_fmt(&b,"%s: %s",results.hits[i].title,results.hits[i].snippet);char *doc=cb_take(&b);
                bool ok=e&&doc&&evidence_add(e,doc,results.hits[i].url,doc,"retrieved-v1");free(doc);
                if(!ok){search_results_free(&results);return false;}
            }
            search_results_free(&results);
            if(w->n){cb_add(notice,tr(en,"検索で取得した資料（内容の真偽は未確定）:\n","Retrieved sources (claims not independently verified):\n"));return true;}
        }else{cb_fmt(notice,"%s %s\n",tr(en,"ネット検索失敗:","Network search failed:"),results.error);}
        search_results_free(&results);
    }else cb_add(notice,tr(en,"ネット検索は無効です。\n","Web search is disabled.\n"));
    Evidence *e=coordinate(w,"内蔵検索","関連資料");
    return e&&kb_related(&c->knowledge,text,e);
}
MdChat *md_chat_open(const MdChatConfig *config){
    if(!config||!config->knowledge_path||!config->vocabulary_path||(config->search_endpoint&&strncmp(config->search_endpoint,"https://",8)))return NULL;
    MdChat *c=calloc(1,sizeof(*c));if(!c)return NULL;
    c->web_enabled=config->web_enabled;c->search_endpoint=chat_dup(config->search_endpoint);
    if((config->search_endpoint&&!c->search_endpoint)||!kb_open(&c->knowledge,config->knowledge_path,config->vocabulary_path,config->memory_path)){md_chat_close(c);return NULL;}
    return c;
}
void md_chat_close(MdChat *c){
    if(!c)return;
    kb_close(&c->knowledge);md_decision_session_free(&c->decision);
    free(c->search_endpoint);free(c->last_topic);free(c->last_relation);free(c->last_input);free(c->last_answer);
    for(size_t i=0;i<c->turn_count;i++){free(c->history[i].input);free(c->history[i].answer);}free(c);
}
void md_chat_reply_free(MdChatReply *r){if(r){free(r->text);*r=(MdChatReply){0};}}
static bool compare_work(MdChat *c,Work *w,const ChatQuery *q){
    if(!q->subject||!q->other||chat_equal(q->subject,q->other))return coordinate(w,"比較対象","指定")!=NULL;
    if(!fact(w,&c->knowledge,q->subject,"definition",q->english)||!fact(w,&c->knowledge,q->other,"definition",q->english))return false;
    char *a[64]={0},*b[64]={0};kb_properties(&c->knowledge,q->subject,a,64);kb_properties(&c->knowledge,q->other,b,64);
    bool ok=true;
    for(size_t i=0;i<64&&a[i]&&w->n<8&&ok;i++){
        const char *r=a[i];if(!strcmp(r,"definition")||strstr(r,"_en")||!strcmp(r,"memory"))continue;
        for(size_t j=0;j<64&&b[j];j++)if(!strcmp(r,b[j])){ok=fact(w,&c->knowledge,q->subject,r,q->english)&&fact(w,&c->knowledge,q->other,r,q->english);break;}
    }
    for(size_t i=0;i<64;i++){free(a[i]);free(b[i]);}return ok;
}
static bool remember_turn(const ChatQuery *q,const char *input,Work *w){
    Evidence *e=coordinate(w,"利用者指示","記憶操作");if(!e)return false;
    if(!q->subject||!*q->subject||(q->intent==CHAT_REMEMBER&&!q->value))return true;
    return evidence_add(e,q->intent==CHAT_REMEMBER?"記憶":"削除","利用者の明示指示",input,"dialogue-v1");
}
static void history_add(MdChat *c,const char *input,const char *answer){
    chat_text(&c->last_input,input);chat_text(&c->last_answer,answer);
    if(c->turn_count==32){free(c->history[0].input);free(c->history[0].answer);memmove(c->history,c->history+1,31*sizeof(Turn));c->turn_count--;}
    c->history[c->turn_count++]=(Turn){chat_dup(input),chat_dup(answer)};
}
bool md_chat_turn(MdChat *c,const char *input,MdChatReply *reply){
    if(!reply)return false;
    *reply=(MdChatReply){0};if(!c||!input||!*input||strlen(input)>CHAT_TEXT_MAX||!chat_utf8(input))return false;
    ChatQuery q={0};if(!language_parse(&c->knowledge,input,c->last_topic,c->last_relation,&q))return false;
    Work w={0};MdDecisionResult d={0};ChatBuf b={0};bool ok=true,en=q.english,retrieval=false;Evidence *e=NULL;
    switch(q.intent){
    case CHAT_FACT:
        ok=fact(&w,&c->knowledge,q.subject,q.relation,en);
        if(ok&&q.other&&!chat_equal(q.subject,q.other))ok=fact(&w,&c->knowledge,q.other,q.relation,en);
        if(ok&&w.n==1&&!w.evidence[0].n&&c->web_enabled&&!chat_equal(q.subject,"私")&&!chat_equal(q.relation,"memory")){work_free(&w);w=(Work){0};retrieval=true;ok=search_work(c,&w,q.text,en,&b);}
        break;
    case CHAT_COMPARE:ok=compare_work(c,&w,&q);break;
    case CHAT_CALCULATE:e=coordinate(&w,"数式","計算結果");ok=e!=NULL;if(e)calculation(q.text,e);break;
    case CHAT_SUMMARIZE:e=coordinate(&w,"原文","要点抽出");ok=e!=NULL;if(e)summarize(*q.text?q.text:c->last_answer,e);break;
    case CHAT_PROVE:e=coordinate(&w,q.subject,"分類証明");ok=e&&kb_is_a(&c->knowledge,q.subject,q.other,e);break;
    case CHAT_SEARCH:ok=search_work(c,&w,q.text,en,&b);break;
    case CHAT_RECALL:e=coordinate(&w,"対話履歴","直前の質問");ok=e!=NULL;if(e&&c->last_input)ok=evidence_add(e,c->last_input,"対話履歴",c->last_input,"session-v1");break;
    case CHAT_REMEMBER:case CHAT_FORGET:ok=remember_turn(&q,input,&w);break;
    case CHAT_SOCIAL:e=coordinate(&w,"対話","応答形式");ok=e&&evidence_add(e,"応答","入力の対話行為",input,"language-v1");break;
    case CHAT_CLARIFY:e=coordinate(&w,"利用者要求","対象の特定");ok=e!=NULL;break;
    }
    if(ok)ok=decide(c,&w,&d);
    if(ok){
        reply->decision_actions=d.actions;reply->resolved=d.closed&&!retrieval&&!(q.intent==CHAT_SEARCH&&c->web_enabled&&b.n&&chat_contains(b.s,"検索失敗"))&&!(q.intent==CHAT_SEARCH&&c->web_enabled&&b.n&&chat_contains(b.s,"Network search failed"));
        bool confirmed=d.items[0].kind==MD_DECISION_CONFIRMED;
        if((q.intent==CHAT_REMEMBER||q.intent==CHAT_FORGET)&&confirmed&&d.closed){
            if(q.intent==CHAT_REMEMBER){
                if(kb_remember(&c->knowledge,q.subject,q.relation,q.value))cb_fmt(&b,"%s: %s / %s = %s",tr(en,"記憶しました","Remembered"),q.subject,q.relation,q.value);
                else{reply->resolved=false;cb_add(&b,tr(en,"記憶の保存に失敗しました。","Could not save memory."));}
            }else{
                size_t removed=0;if(kb_forget(&c->knowledge,q.subject,chat_equal(q.relation,"definition")?NULL:q.relation,&removed))cb_fmt(&b,"%s: %zu",tr(en,"削除した記憶の件数","Memories removed"),removed);
                else{reply->resolved=false;cb_add(&b,tr(en,"削除に失敗しました。","Could not delete memory."));}
            }
        }else if(q.intent==CHAT_SOCIAL&&confirmed){cb_add(&b,(chat_contains(input,"ありがとう")||chat_contains(input,"thank"))?tr(en,"どういたしまして。","You're welcome."):tr(en,"こんにちは。質問や相談をどうぞ。","Hello. How can I help?"));}
        else if(q.intent==CHAT_CLARIFY){cb_add(&b,tr(en,"対象と知りたいことをもう少し具体的に教えてください。","Please specify the subject and what you'd like to know."));}
        else{
            ok=render(&b,&c->knowledge,&w,&d,en,q.intent==CHAT_COMPARE||q.intent==CHAT_SEARCH||retrieval||w.n>1);
            if(q.intent==CHAT_COMPARE&&d.count>=4){
                for(size_t i=2;i+1<d.count;i+=2){
                    const MdDecisionItem *a=&d.items[i],*z=&d.items[i+1];if(a->kind==MD_DECISION_CONFIRMED&&z->kind==MD_DECISION_CONFIRMED&&a->value_count&&z->value_count){
                        cb_fmt(&b,"\n%s: %s",kb_label(&c->knowledge,"relation",w.relations[i],en),chat_equal(a->values[0],z->values[0])?tr(en,"同じ","same"):tr(en,"異なる","different"));
                    }
                }
            }
            if(q.intent==CHAT_PROVE&&confirmed)cb_add(&b,tr(en,"\n以上の分類関係から成立します。","\nThe classification follows from this chain."));
        }
    }
    if(ok){reply->text=cb_take(&b);ok=reply->text!=NULL;}
    else free(b.s);
    if(ok){
        if(q.subject&&(q.intent==CHAT_FACT||q.intent==CHAT_PROVE||q.intent==CHAT_COMPARE)){chat_text(&c->last_topic,q.subject);chat_text(&c->last_relation,q.relation);}
        history_add(c,input,reply->text);
    }else md_chat_reply_free(reply);
    work_free(&w);md_decision_result_free(&d);query_free(&q);return ok;
}
