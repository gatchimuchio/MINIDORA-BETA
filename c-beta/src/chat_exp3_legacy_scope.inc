/* Frozen main reading route: product 30cd51d12cac551ebeed3ba79c56b8f03f1fc0ce.
   Separate source/decision state; visible history is suppressed by caller. */
static bool reading_legacy_scoped_answer(MdChat *c,const char *input,const char *question,ReferenceDoc *doc,ReadIndex *index,EventGraph *events,MdChatReply *reply,bool record){
    Work w={0};MdDecisionResult d={0};SemPlan sp={0};EventPlan ep={0};bool use_event=false,polar=false,typed_read=false,en=chat_is_english(question),context_used=false;
    DocCursor cursor={0};char *cursor_value=NULL,*coordinate_label=NULL;bool cursor_polar=false,committed_cursor=false,recorded=false,unbound_projection=false,recover_context=false,recover_reference=false;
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
    bool ok=true;char *resolved_q=reading_resolve_question(&c->knowledge,index,q);ReadResult rd={0};
    ok=ok&&resolved_q;if(ok)q=resolved_q;
    Evidence *e=ok?coordinate(&w,"提示資料","質問への回答"):NULL;ok=ok&&e;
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
            rd.handled=true;rd.conflict=context.conflict;rd.blocked=context.blocked;rd.focus=context.focus;context.focus=NULL;
            polar=context.polar;typed_read=context_used=true;cursor=context.cursor;
            recover_context=context.blocked&&!context.conflict&&!context.identity_blocked&&!index->limited;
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
                rd.blocked=identity.blocked;rd.focus=identity.focus;identity.focus=NULL;polar=identity.polar;
                typed_read=identity.context_used||(identity.semantic_used&&(!en||identity.identity_used));
                if(en&&identity.reference_incomplete&&!identity.identity_blocked&&!identity.conflict&&!index->limited&&!e->n&&!identity.context_used){
                    recover_reference=true;
                    ok=reading_reference_candidates(&c->knowledge,doc->text,q,e);
                    if(ok&&!e->n)ok=reading_anaphoric_candidates(&c->knowledge,doc->text,q,e,&polar);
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
                rd.conflict=da.conflict;rd.blocked=da.blocked;polar=da.polar;use_event=false;
                free(rd.focus);rd.focus=da.focus;da.focus=NULL;
            }
            free(da.focus);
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
        if(extracted.conflict||extracted.blocked){rd.conflict=extracted.conflict;rd.blocked=extracted.blocked;}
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
        ok=reading_legacy_wide_fallback(&c->knowledge,doc->text,index,question,e,&projected_polar,rd.blocked&&recover_context);
        if(ok&&e->n){
            typed_read=true;polar=projected_polar;use_event=false;unbound_projection=true;
            rd.blocked=false;free(rd.focus);rd.focus=NULL;free(cursor_value);cursor_value=NULL;cursor=(DocCursor){0};
        }
    }
    if(ok&&!en&&!e->n&&!rd.conflict&&!rd.blocked){
        ok=reading_document_overview(&c->knowledge,doc->text,question,e);
        if(ok&&e->n){
            typed_read=true;polar=false;use_event=false;unbound_projection=true;
            free(rd.focus);rd.focus=NULL;free(cursor_value);cursor_value=NULL;cursor=(DocCursor){0};
        }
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
    if(ok&&record)ok=reading_recent(&c->knowledge,index,doc->text,q,
        reply->resolved&&!unbound_projection?reply->text:NULL);
    if(!ok||!reply->resolved||unbound_projection){DocCursor blocked={0};blocked.ambiguous=true;doc_graph_cursor_commit(index->graph,&blocked);}
    else if(!committed_cursor)doc_graph_cursor_commit(index->graph,NULL);
    if(ok&&reply->resolved&&!recorded)ok=reading_record_results(index,&c->pending_result);
    free(cursor_value);free(coordinate_label);
    reading_result_free(&rd);free(resolved_q);sem_plan_free(&sp);event_plan_free(&ep);work_free(&w);md_decision_result_free(&d);
    if(!ok)md_chat_reply_free(reply);
    return ok;
}
