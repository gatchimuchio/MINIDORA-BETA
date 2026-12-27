/* Source-only main lane. No external retrieval, no visible duplicate turn.
   The extension cannot alter frozen main's accepted coordinates or HDS session. */
static bool reading_legacy_preview(MdChat*c,const char*input,const char*body,const char*q,bool fresh,MdChatReply*reply,ResultSet*adopted){
    if(fresh){
        ReferenceState*state=calloc(1,sizeof*state);if(!state)return false;
        if(!reference_build(&c->knowledge,body,&state->doc)||!reading_index_build(&c->knowledge,body,&state->index,&state->events)){reference_state_free(state);free(state);return false;}
        if(c->legacy_reading){reference_state_free(c->legacy_reading);free(c->legacy_reading);}
        c->legacy_reading=state;c->legacy_reading_active=true;
    }
    if(!c->legacy_reading||!c->legacy_reading_active)return true;
    MdDecisionSession active=c->decision;ResultSet pending=c->pending_result;
    c->decision=c->legacy_reading_decision;c->legacy_reading_decision=(MdDecisionSession){0};
    c->pending_result=(ResultSet){0};c->legacy_reading_preview=true;
    ReferenceState*state=c->legacy_reading;
    bool ok=reading_legacy_scoped_answer(c,input,q,&state->doc,&state->index,&state->events,reply,true);
    c->legacy_reading_preview=false;c->legacy_reading_decision=c->decision;c->decision=active;
    *adopted=c->pending_result;c->pending_result=pending;
    return ok;
}
static bool reading_legacy_string(char**dst,const char*src){
    if(src)return chat_text(dst,src);
    free(*dst);*dst=NULL;return true;
}
static bool reading_legacy_sync(MdChat*c,ReferenceDoc*doc,ReadIndex*index,EventGraph*events,ResultSet*adopted){
    ReferenceState*state=c->legacy_reading;
    if(!state||!doc->text||!state->doc.text||strcmp(doc->text,state->doc.text))return false;
    const ReadIndex*old=&state->index;
    bool ok=reading_legacy_string(&index->focus,old->focus)&&reading_legacy_string(&index->recent_question,old->recent_question)&&
        reading_legacy_string(&index->recent_answer,old->recent_answer)&&reading_legacy_string(&index->question_focus,old->question_focus);
    if(ok&&old->accepted.complete&&old->accepted.n)ok=reading_record_results(index,&old->accepted);
    if(ok&&!old->accepted.complete)index->accepted.complete=false;
    doc_graph_cursor_transfer(index->graph,old->graph);
    if(events->count==state->events.count){events->focus=state->events.focus;events->focus_valid=state->events.focus_valid;events->used=state->events.used;}
    sem_focus_set(&doc->focus,(const char*const*)state->doc.focus.subjects,state->doc.focus.count,state->doc.focus.relation);
    doc->focus.active=state->doc.focus.active;doc->focus.active_valid=state->doc.focus.active_valid;
    if(ok){
        if(!c->pending_result.n){result_free(&c->pending_result);c->pending_result=*adopted;*adopted=(ResultSet){0};}
        else ok=result_append_closed(&c->pending_result,adopted);
    }
    return ok;
}
/* Explicit source region and a proved wrong grammatical role are
   corrections, not competing free-form answers. The legacy lane still
   advances independently but must not override these constraints. */
static bool reading_legacy_priority(MdChat*c,const ReferenceDoc*doc,const ReadIndex*i,const char*q,const MdChatReply*r,bool*use){
    *use=r->resolved;
    if(!*use)return true;
    if(reading_next_discourse_scope(q)){*use=false;return true;}
    if(chat_equal(r->text,"Yes")||chat_equal(r->text,"No")||!c->legacy_reading)return true;
    const ReadIndex*old=&c->legacy_reading->index;Evidence prior={0},corrected={0};bool ok=true;
    for(size_t j=0;j<old->accepted.n&&ok;j++){
        const ResultItem*x=old->accepted.items+j;
        if(x->kind==RESULT_SOURCE_ANSWER&&x->document&&chat_equal(x->value,r->text)&&
           old->recent_question&&chat_equal(x->subject,old->recent_question))
            ok=evidence_add(&prior,x->value,x->origin,x->document,"legacy-source-v1");
    }
    if(ok&&prior.n)ok=reading_next_role_correction(&c->knowledge,doc->text,i,q,&prior,&corrected);
    if(ok&&prior.n&&!corrected.n)ok=reading_exp5_role_correction(&c->knowledge,doc->text,i,q,&prior,&corrected);
    if(ok&&prior.n&&!corrected.n)ok=reading_exp6_conj_correction(&c->knowledge,doc->text,i,q,&prior,&corrected);
    if(ok&&corrected.n)*use=false;
    evidence_free(&prior);evidence_free(&corrected);return ok;
}
