/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
static bool at(const char *s,const char *q){while(*q){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*q++))return false;}return true;}
static const char *find(const char *s,const char *q){for(;*s;s++)if(at(s,q))return s;return NULL;}
static bool ends(const char *s,const char *q){size_t n=strlen(s),z=strlen(q);return n>=z&&at(s+n-z,q);}
static void finish(char *s){size_t n=strlen(s);while(n&&(isspace((unsigned char)s[n-1])||s[n-1]=='.'||s[n-1]=='?'||s[n-1]=='!'))s[--n]=0;if(n>=3&&(ends(s,"。")||ends(s,"？")||ends(s,"！")))s[n-3]=0;}
static char *span(const char *a,const char *z){char *raw=chat_slice(a,(size_t)(z-a));char *t=raw?chat_trim(raw):NULL;free(raw);return t;}
static const char *article(const char *s){if(at(s,"the "))return s+4;if(at(s,"a "))return s+2;if(at(s,"an "))return s+3;return s;}
static bool np_equal(const char *a,const char *b){return a&&b&&chat_equal(article(a),article(b));}
static bool pronoun(const char *s){return chat_equal(s,"he")||chat_equal(s,"she")||chat_equal(s,"it")||chat_equal(s,"they")||chat_equal(s,"him")||chat_equal(s,"her")||chat_equal(s,"them");}
static bool proper(const char *s){return s&&*s&&isupper((unsigned char)s[0])&&!at(s,"The ")&&!at(s,"A ")&&!at(s,"An ")&&!pronoun(s)&&!chat_contains(s," and ")&&!chat_contains(s," or ");}
static bool safe_subject(const char *s){
    const char *const blocked[]={" who "," which "," that "," and "," or "," because "," if "," when "," while "," unless "," would "," might "," may "," said "," told "," is "," are "," was "," were "};
    if(!s||!*s||strlen(s)>220||strpbrk(s,",;:[]()\"\r\n?!"))return false;
    for(size_t i=0;i<sizeof(blocked)/sizeof(*blocked);i++)if(find(s,blocked[i]))return false;
    return !at(s,"if ")&&!at(s,"when ")&&!at(s,"because ")&&!at(s,"there ")&&!at(s,"whether ");
}
static bool safe_clause(const char *s){
    const char *const blocked[]={"if ","unless ","although ","whether "," said "," says "," told "," claimed "," claims "," might "," may "," could "," would "," supposed "," reportedly "," probably "," possibly "," allegedly "," hypothetical ","もし","なら","場合","と述べ","と言っ","と報告","と思う","と考える","かもしれ","だろう","べき","仮に","予定","とのこと"};
    if(strpbrk(s,"[]#*\"?\r\n")||chat_contains(s,"？")||chat_contains(s,"「")||chat_contains(s,"『")||chat_contains(s,"“"))return false;
    for(size_t i=0;i<sizeof(blocked)/sizeof(*blocked);i++)if(chat_ascii_word_match(s,blocked[i])||find(s,blocked[i]))return false;
    return true;
}
static void observation_free(ReadObservation *o){free(o->subject);free(o->value);free(o->relation);free(o->source);*o=(ReadObservation){0};}
void reading_index_free(ReadIndex *r){
    for(size_t i=0;i<r->count;i++)observation_free(&r->items[i]);
    for(size_t i=0;i<r->ja_count;i++){event_frame_free(&r->ja_edges[i].from);event_frame_free(&r->ja_edges[i].to);free(r->ja_edges[i].source);}
    free(r->ja_edges);result_free(&r->accepted);doc_graph_free(r->graph);doc_graph_free(r->extended_graph);free(r->items);free(r->focus);free(r->antecedent);free(r->antecedent_source);free(r->recent_question);free(r->recent_answer);free(r->question_focus);*r=(ReadIndex){0};
}
void reading_result_free(ReadResult *r){free(r->focus);*r=(ReadResult){0};}
bool reading_focus(ReadIndex *index,const char *subject){if(!subject)return true;return chat_text(&index->focus,subject);}
/* Record only HDS-adopted results. Repeated questions with the same
 * source/value are idempotent. A full archive remains visibly incomplete
 * instead of silently evicting an earlier accepted coordinate. */
static bool record_item(ReadIndex *index,const ResultItem *x){
    ResultSet *r=&index->accepted;if(!r->complete)return true;
    for(size_t i=0;i<r->n;i++){
        const ResultItem *y=&r->items[i];
        if(x->kind==y->kind&&x->supplied==y->supplied&&chat_equal(x->subject,y->subject)&&chat_equal(x->relation,y->relation)&&chat_equal(x->value,y->value)&&chat_equal(x->origin,y->origin)&&
           ((!x->document&&!y->document)||(x->document&&y->document&&chat_equal(x->document,y->document))))return true;
    }
    const char *const fields[]={x->subject,x->relation,x->value,x->origin,x->document};size_t bytes=0;
    for(size_t j=0;j<sizeof fields/sizeof *fields;j++){
        size_t n=fields[j]?strlen(fields[j]):0;
        if(n>CHAT_DOCUMENT_MAX-bytes){r->complete=false;return true;}bytes+=n;
    }
    if(r->n==RESULT_MAX||bytes>CHAT_DOCUMENT_MAX-index->accepted_bytes){r->complete=false;return true;}
    bool ok=x->kind==RESULT_SOURCE_ANSWER?result_add_source_answer(r,x->subject,x->value,x->origin,x->document):result_add(r,x->kind,x->subject,x->relation,x->value,x->origin,x->supplied);
    if(ok)index->accepted_bytes+=bytes;
    return ok;
}
static void record_rollback(ReadIndex *index,size_t initial,size_t bytes,bool complete){
    ResultSet *r=&index->accepted;
    while(r->n>initial){
        ResultItem *x=&r->items[--r->n];free(x->subject);free(x->relation);free(x->value);free(x->origin);free(x->document);*x=(ResultItem){0};
    }
    r->complete=complete;index->accepted_bytes=bytes;
}
bool reading_record(ReadIndex *index,const char *question,const char *answer,const char *value,const Evidence *e){
    if(!index->accepted.complete)return true;
    bool found=false;size_t initial=index->accepted.n,bytes=index->accepted_bytes;
    for(size_t i=0;i<e->n;i++)if(chat_equal(e->e[i].value,value)){
        const MdDecisionEvidence *v=&e->e[i];
        ResultItem record={RESULT_SOURCE_ANSWER,(char*)question,"answer",(char*)answer,(char*)v->origin,true,(char*)v->document};
        if(!v->document||!*v->document){index->accepted.complete=false;return true;}
        if(!record_item(index,&record)){record_rollback(index,initial,bytes,true);return false;}
        found=true;
    }
    if(!found)index->accepted.complete=false;
    return true;
}
bool reading_record_results(ReadIndex *index,const ResultSet *result){
    if(!result||!result->complete||!result->n){index->accepted.complete=false;return true;}
    size_t initial=index->accepted.n,bytes=index->accepted_bytes;bool complete=index->accepted.complete;
    for(size_t i=0;i<result->n;i++)if(!record_item(index,&result->items[i])){record_rollback(index,initial,bytes,complete);return false;}
    return true;
}
static bool add(ReadIndex *r,ReadKind kind,const char *subject,const char *relation,const char *value,EvTense tense,bool negative,const char *source){
    if(!subject||!*subject||!value||!*value||!source||!*source)return true;
    if(r->count==READ_OBSERVATIONS){r->limited=true;return true;}
    ReadObservation *o=&r->items[r->count++];
    o->kind=kind;o->tense=tense;o->negative=negative;
    o->subject=chat_dup(subject);o->value=chat_dup(value);o->relation=chat_dup(relation);o->source=chat_dup(source);
    return o->subject&&o->value&&o->source&&(!relation||o->relation);
}
static bool time_value(const char *s){
    const char *const words[]={"Monday","Tuesday","Wednesday","Thursday","Friday","Saturday","Sunday","January","February","March","April","May","June","July","August","September","October","November","December","yesterday","today","tomorrow","noon","midnight","morning","afternoon","evening","night","last week","next week"};
    for(size_t i=0;i<sizeof(words)/sizeof(*words);i++)if(at(s,words[i])&&(!s[strlen(words[i])]||!isalnum((unsigned char)s[strlen(words[i])])))return true;
    if(isdigit((unsigned char)*s)){
        size_t n=0;while(isdigit((unsigned char)s[n]))n++;
        if((n==4&&(!s[n]||isspace((unsigned char)s[n])))||s[n]==':'||at(s+n," am")||at(s+n," pm"))return true;
    }
    return false;
}
/* A preposition identifies a relation, not a generic bag of words. Time
 * and place are kept separate; ambiguous temporal phrases stay literal. */
static const char *adjunct(const char *s,ReadKind *kind,size_t *width){
    const char *const preps[]={"next to ","in front of ","on top of ","inside ","outside ","under ","above ","behind ","beside ","near ","between ","in ","at ","on ","before ","after ","during ","from "};
    for(size_t i=0;i<sizeof(preps)/sizeof(*preps);i++)if(at(s,preps[i])){
        *width=strlen(preps[i]);const char *v=s+*width;
        *kind=time_value(v)||(i>=14&&i<=16)?RD_TIME:RD_PLACE;return v;
    }
    if(time_value(s)){*kind=RD_TIME;*width=0;return s;}return NULL;
}
static bool same_tense(EvTense a,EvTense b){return a==EV_UNSPEC||b==EV_UNSPEC||a==b;}
static bool source_doc(ReadIndex *r,const char *original,bool resolved,char **doc){
    *doc=NULL;if(!resolved){*doc=chat_dup(original);return *doc!=NULL;}
    ChatBuf b={0};cb_fmt(&b,"%s\nAntecedent (same document): %s",original,r->antecedent_source?r->antecedent_source:"");
    *doc=cb_take(&b);return *doc!=NULL;
}
static bool antecedent(ReadIndex *r,const char *subject,const char *source,bool unique){
    if(!subject||!unique||!proper(subject)){free(r->antecedent);free(r->antecedent_source);r->antecedent=r->antecedent_source=NULL;return true;}
    return chat_text(&r->antecedent,subject)&&chat_text(&r->antecedent_source,source);
}
/* Only explicit active-subject continuity with a single named participant
 * is permitted. A name is not a gender classifier. "it" and plural forms
 * are not resolved by guessing a referent. */
static bool resolve_subject(ReadIndex *r,char **subject,bool *resolved){
    *resolved=false;if(!pronoun(*subject))return true;
    if((chat_equal(*subject,"he")||chat_equal(*subject,"she"))&&r->antecedent&&proper(r->antecedent)){
        if(!chat_text(subject,r->antecedent))return false;
        *resolved=true;
    }return true;
}
static const char *copula(const char *s,EvTense *tense,size_t *width){
    const char *const forms[]={" is "," are "," was "," were "};
    const char *best=NULL;for(size_t i=0;i<4;i++){const char *p=find(s,forms[i]);if(p&&(!best||p<best)){best=p;*width=strlen(forms[i]);*tense=i>=2?EV_PAST:EV_NONPAST;}}
    return best;
}
static bool quantity_prefix(const char *s,size_t *n,const char **rest,char **surface){
    *surface=NULL;const char *p=s;while(*p&&isspace((unsigned char)*p))p++;
    const char *end=p;
    const char *const num[]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty"};
    if(isdigit((unsigned char)*p)){
        size_t v=0;end=chat_grouped_integer_end(p);
        for(const char*q=p;q<end;q++){
            if(*q==',')continue;
            unsigned digit=(unsigned)(*q-'0');
            if(v>(SIZE_MAX-digit)/10u)return false;
            v=v*10u+digit;
        }*n=v;
    }else{
        bool ok=false;for(size_t i=0;i<sizeof(num)/sizeof(*num);i++)if(at(p,num[i])&&isspace((unsigned char)p[strlen(num[i])])){*n=i;end=p+strlen(num[i]);ok=true;break;}if(!ok)return false;
    }
    if(!isspace((unsigned char)*end))return false;
    *surface=chat_slice(p,(size_t)(end-p));if(!*surface)return false;
    while(isspace((unsigned char)*end))end++;
    *rest=end;return *end!=0;
}
static bool noun_equal(const char *a,const char *b){
    if(np_equal(a,b))return true;
    a=article(a);b=article(b);size_t n=strlen(a),m=strlen(b);
    if(n>2&&m==n+1&&b[m-1]=='s'&&at(b,a))return true;
    if(m>2&&n==m+1&&a[n-1]=='s'&&at(a,b))return true;
    if(n>2&&m==n+2&&ends(b,"es")&&at(b,a))return true;
    if(m>2&&n==m+2&&ends(a,"es")&&at(a,b))return true;
    return false;
}
static bool count_value(const Knowledge*k,const char *theme,const char *noun,const char *doc,Evidence *e){
    size_t previous=e->n;
    const char *a=theme;
    for(;;){
        const char *z=find(a," and ");const char *comma=NULL;
        for(const char*p=a;*p;p++){
            if(isdigit((unsigned char)*p)){const char*end=chat_grouped_integer_end(p);if(end>p){p=end-1;continue;}}
            if(*p==','){comma=p;break;}
        }
        if(comma&&(!z||comma<z))z=comma;
        size_t skip=z?(z==comma?1:5):0;char *part=span(a,z?z:a+strlen(a));if(!part)return false;
        size_t n=0;const char *rest=NULL;char *value=NULL;bool valid=quantity_prefix(part,&n,&rest,&value);
        if(valid&&noun_equal(rest,noun)){if(!evidence_add(e,value,"提示資料（明示数量）",doc,"reading-quantity-v1")){free(value);free(part);return false;}}
        free(value);free(part);if(!z)break;a=z+skip;while(*a==' ')a++;
    }
    return e->n!=previous||reading_count_enumeration(k,theme,noun,doc,e);
}
/* Source event, including a passive realization or an explicit causal
 * main-clause. Keep original proof, not the reconstructed surface. */
static bool add_event(const Knowledge *k,ReadIndex *r,EventGraph *events,const char *clause,const char *original,const char *reason,bool force_negative,bool *added){
    *added=false;EventFrame f={0};
    if(events->count==EVENT_CAP){r->limited=true;return true;}
    if(!event_parse(k,clause,&f))return true;
    if(f.ask!=-2||f.modal||!f.role[EV_AGENT]||!safe_subject(f.role[EV_AGENT])){event_frame_free(&f);return true;}
    bool resolved=false,ok=resolve_subject(r,&f.role[EV_AGENT],&resolved);
    if(ok&&pronoun(f.role[EV_AGENT])){event_frame_free(&f);return true;}
    if(force_negative)f.negative=true;
    if(ok&&reason&&!f.negative&&!f.role[EV_REASON]){f.role[EV_REASON]=chat_dup(reason);ok=f.role[EV_REASON]!=NULL;}
    char *doc=NULL;if(ok)ok=source_doc(r,original,resolved,&doc);
    if(ok){free(f.document);f.document=doc;doc=NULL;ok=event_store(events,&f);*added=ok;}
    bool unique=true;for(size_t i=1;i<EV_ROLES;i++)if(i!=EV_TIME&&i!=EV_LOC&&i!=EV_REASON&&proper(f.role[i]))unique=false;
    if(ok&&(!resolved||!unique))ok=antecedent(r,f.role[EV_AGENT],original,unique);
    free(doc);event_frame_free(&f);return ok;
}
static bool read_state(const Knowledge *k,ReadIndex *r,EventGraph *events,const char *clause,const char *original,bool *handled){
    *handled=false;EvTense tense=EV_UNSPEC;size_t width=0;const char *z=copula(clause,&tense,&width);
    if(!z)return true;
    char *subject=span(clause,z),*value=chat_trim(z+width);if(!subject||!value){free(subject);free(value);return false;}finish(value);
    if(!safe_subject(subject)||!*value){free(subject);free(value);return true;}
    bool negate=false;if(at(value,"not ")){memmove(value,value+4,strlen(value+4)+1);negate=true;}
    if(!*value){free(subject);free(value);return true;}
    /* Relational participles express an attribute, not an untyped
       adjective. Preserve exact names and distinguish a stated place
       from other senses of the participle. */
    const char *label=at(value,"named ")?value+6:at(value,"called ")&&proper(value+7)?value+7:NULL;
    if(label&&*label&&safe_subject(label)&&(!strchr(label,' ')||proper(label))){
        bool ok=add(r,RD_PROPERTY,subject,kb_alias(k,"relation","name"),label,tense,negate,original);
        /* Explicit naming establishes a local owner for the immediately
           following possessed attribute, including a definite object. */
        if(ok&&!negate)ok=chat_text(&r->antecedent,subject)&&chat_text(&r->antecedent_source,original);
        else if(ok)ok=antecedent(r,NULL,NULL,false);
        free(subject);free(value);*handled=true;return ok;
    }
    /* A passive alternative requires an agent and a role-checked event.
       A preposition "by Friday" is a deadline, not a passive agent. */
    const char *by=find(value," by ");
    if(by&&by>value&&!time_value(by+4)){
        char *verb=span(value,by),*agent=chat_trim(by+4);bool done=false;ChatBuf sentence={0};
        bool single=verb&&!strchr(verb,' ')&&safe_subject(agent);
        bool ok=verb&&agent;
        if(ok&&single&&!find(agent," in ")&&!find(agent," at ")&&!find(agent," on ")&&!find(agent," with ")&&!find(agent," from ")&&!find(agent," to ")){
            cb_fmt(&sentence,"%s %s %s.",agent,verb,subject);EventFrame check={0};
            ok=!sentence.failed;
            if(ok&&event_parse(k,sentence.s,&check)&&np_equal(check.role[EV_AGENT],agent)&&np_equal(check.role[EV_THEME],subject))
                ok=add_event(k,r,events,sentence.s,original,NULL,negate,&done);
            event_frame_free(&check);
        }
        free(verb);free(agent);free(sentence.s);
        if(!ok||done){*handled=done;free(subject);free(value);return ok;}
    }
    /* Don't mistake an auxiliary in a progressive/embedded clause for a
       copular identity. Such a span can remain an unparsed event. */
    const char *space=strchr(value,' ');size_t first=space?(size_t)(space-value):strlen(value);
    if(first>=4&&at(value+first-3,"ing")&&space){free(subject);free(value);return true;}
    if(find(value," and ")||find(value," or ")||find(value," because ")||find(value," when ")||find(value," while ")||strchr(value,';')){
        free(subject);free(value);return true;
    }
    bool resolved=false,ok=resolve_subject(r,&subject,&resolved);
    char *owned_property=NULL;
    if(ok&&r->antecedent&&((at(subject,"its ")&&at(r->antecedent,"the "))||
       ((at(subject,"his ")||at(subject,"her "))&&proper(r->antecedent)))){
        owned_property=chat_trim(subject+4);
        if(!owned_property){free(subject);free(value);return false;}
        if(!*owned_property||!safe_subject(owned_property)){free(owned_property);free(subject);free(value);return true;}
        ok=chat_text(&subject,r->antecedent);resolved=ok;
    }
    if(pronoun(subject)){free(owned_property);free(subject);free(value);return ok;}
    char *doc=NULL;if(ok)ok=source_doc(r,original,resolved,&doc);
    ReadKind kind=RD_STATE;size_t pre=0;const char *v=adjunct(value,&kind,&pre),*relation=NULL;char *property=owned_property;
    if(property){kind=RD_PROPERTY;relation=kb_alias(k,"relation",property);v=NULL;}
    else if(at(subject,"the ")||find(subject,"'s ")||find(subject,"’s ")){
        const char *poss=find(subject,"'s ");size_t w=3;
        if(!poss){poss=find(subject,"’s ");w=strlen("’s ");}
        const char *of=at(subject,"the ")?find(subject+4," of "):NULL;
        if(poss){property=chat_trim(poss+w);subject[(size_t)(poss-subject)]=0;}
        else if(of){
            property=span(subject+4,of);char *object=chat_trim(of+4);
            if(!object)ok=false;else{free(subject);subject=object;}
        }
        if(property){kind=RD_PROPERTY;relation=kb_alias(k,"relation",property);v=NULL;}
    }
    if(kind!=RD_PROPERTY&&!v&&(at(value,"a ")||at(value,"an ")))kind=RD_CLASS;
    /* Birth-like and other stated event-participle adjuncts retain the
       predicate. They are not current whereabouts. */
    if(kind==RD_STATE&&space&&at(value,"born ")){
        const char *q=adjunct(value+5,&kind,&pre);if(q){v=q;relation="born";}
    }
    if(ok){
        const char *actual=relation&&kind!=RD_PROPERTY?value+5:value;
        ok=add(r,kind,subject,relation,actual,tense,negate,doc);
    }
    bool unique=!proper(value);if(ok&&(!resolved||!unique))ok=antecedent(r,subject,original,unique);
    free(doc);free(property);free(subject);free(value);*handled=true;return ok;
}
static bool read_have(ReadIndex *r,const char *clause,const char *original,bool *handled){
    *handled=false;
    const struct {const char *s;EvTense t;bool neg;} forms[]={{" did not have ",EV_PAST,true},{" does not have ",EV_NONPAST,true},{" do not have ",EV_NONPAST,true},{" had ",EV_PAST,false},{" has ",EV_NONPAST,false},{" have ",EV_NONPAST,false},{" owned ",EV_PAST,false},{" owns ",EV_NONPAST,false},{" own ",EV_NONPAST,false}};
    const char *z=NULL;size_t width=0;EvTense tense=EV_UNSPEC;bool neg=false;
    for(size_t i=0;i<sizeof(forms)/sizeof(*forms);i++){const char *p=find(clause,forms[i].s);if(p&&(!z||p<z)){z=p;width=strlen(forms[i].s);tense=forms[i].t;neg=forms[i].neg;}}
    if(!z)return true;
    char *subject=span(clause,z),*value=chat_trim(z+width);
    if(!subject||!value){free(subject);free(value);return false;}finish(value);
    if(!safe_subject(subject)||!*value||at(value,"to ")||find(value," because ")||find(value," that ")){free(subject);free(value);return true;}
    bool resolved=false,ok=resolve_subject(r,&subject,&resolved);if(pronoun(subject)){free(subject);free(value);return ok;}
    char *doc=NULL;if(ok)ok=source_doc(r,original,resolved,&doc);
    if(ok)ok=add(r,RD_HAVE,subject,NULL,value,tense,neg,doc)&&(resolved&&!proper(value)?true:antecedent(r,subject,original,!proper(value)));
    free(doc);free(subject);free(value);*handled=true;return ok;
}
/* Japanese property coordinates: terminal copula is a temporal/polarity
 * operator. No quoted or conditional clause is promoted to a fact. */
static bool ja_cut(char*s,const char*tail){if(!ends(s,tail))return false;s[strlen(s)-strlen(tail)]=0;return true;}
static bool ja_copula(char*s,EvTense*t,bool*negative){
    const struct{const char*tail;EvTense tense;bool neg;} forms[]={
        {"ではありませんでした",EV_PAST,true},{"じゃありませんでした",EV_PAST,true},{"ではなかった",EV_PAST,true},
        {"じゃなかった",EV_PAST,true},{"でなかった",EV_PAST,true},{"ではありません",EV_NONPAST,true},
        {"じゃありません",EV_NONPAST,true},{"ではない",EV_NONPAST,true},{"じゃない",EV_NONPAST,true},
        {"であった",EV_PAST,false},{"だった",EV_PAST,false},{"でした",EV_PAST,false},
        {"である",EV_NONPAST,false},{"です",EV_NONPAST,false},{"だ",EV_NONPAST,false}};
    for(size_t i=0;i<sizeof forms/sizeof *forms;i++){
        /* A verbal polite negative past ends in ませんでした, not the
           independent copula. Negative copular forms above remain valid. */
        if(!strcmp(forms[i].tail,"でした")&&ends(s,"ませんでした"))return false;
        if(ja_cut(s,forms[i].tail)){*t=forms[i].tense;*negative=forms[i].neg;return true;}
    }
    return false;
}
static bool ja_point(const char*s){
    if(!s||!*s||strlen(s)>CHAT_QUERY_MAX||strpbrk(s,"[]()\";:\r\n!?")||chat_contains(s,"、")||chat_contains(s,"。")||chat_contains(s,"？"))return false;
    const char*words[]={"もし","なら","場合","ので","けれど","と述べ","と言っ","かもしれ","と思","と考え"};
    for(size_t i=0;i<sizeof words/sizeof *words;i++)if(chat_contains(s,words[i]))return false;
    return true;
}
/* Candidate topic particles in a complete nominal relation. If there
 * are competing separators, only a lexically attested whole noun on
 * one side licenses a split; otherwise the clause is left unresolved. */
static bool ja_nominal(const Knowledge*k,const char*s){
    LexSenses x;
    return lexicon_nominal_senses(k->lexicon,s,LEX_JA,&x)&&x.n&&!x.limited;
}
static bool ja_slots(const Knowledge*k,const char*s,char**subject,char**relation,char**value){
    *subject=*relation=*value=NULL;const char*pick=NULL;unsigned best=0;bool tied=false;
    for(const char*p=s;*p;){
        unsigned char c=(unsigned char)*p;size_t step=c<128?1u:c<224?2u:c<240?3u:4u;
        if(p>s&&(at(p,"は")||at(p,"が"))&&p[3]){
            char*a=span(s,p),*b=chat_trim(p+3);if(!a||!b){free(a);free(b);return false;}
            if(ja_point(a)&&ja_point(b)){
                unsigned score=1u+(ja_nominal(k,b)?2u:0u)+(ja_nominal(k,a)?2u:0u);
                if(!pick||score>best){pick=p;best=score;tied=false;}else if(score==best)tied=true;
            }
            free(a);free(b);
        }
        p+=step;
    }
    if(!pick||tied)return true;
    char *left=span(s,pick),*right=chat_trim(pick+3);
    if(!left||!right){free(left);free(right);return false;}
    /* Last genitive binds the property; retain any nested subject phrase.
       A complete lexical noun never loses its internal の. */
    const char*no=NULL;
    if(!ja_nominal(k,left)){
        const char*p=left;while((p=strstr(p,"の"))){if(p>left&&p[3])no=p;p+=3;}
    }
    if(no&&no==left+3&&(at(left,"その")||at(left,"この")||at(left,"あの")||at(left,"どの")))no=NULL;
    if(no){*subject=span(left,no);*relation=chat_dup(kb_alias(k,"relation",no+3));free(left);}
    else *subject=left;
    *value=right;
    if(!*subject||(no&&!*relation)){free(*subject);free(*relation);free(*value);*subject=*relation=*value=NULL;return false;}
    const char*canonical=kb_alias(k,"entity",*subject);if(!chat_equal(canonical,*subject)&&!chat_text(subject,canonical))return false;
    return true;
}
static bool read_ja_state(const Knowledge*k,ReadIndex*r,const char*clause,const char*original,bool*used){
    *used=false;char*s=chat_trim(clause);if(!s)return false;finish(s);
    EvTense t=EV_UNSPEC;bool negative=false;
    if(!ja_copula(s,&t,&negative)){free(s);return true;}
    char*a=NULL,*rel=NULL,*v=NULL;bool ok=ja_slots(k,s,&a,&rel,&v);free(s);
    if(ok&&a&&v&&*v&&ja_point(a)&&ja_point(v)){
        /* A full event embedded under a reporting/copular shell is not
           reinterpreted as an atomic state. */
        EventFrame f={0};
        if(event_parse(k,v,&f)){event_frame_free(&f);}
        else {ok=add(r,rel?RD_PROPERTY:RD_STATE,a,rel,v,t,negative,original);*used=ok;}
    }
    free(a);free(rel);free(v);return ok;
}
static bool ja_edge_append(ReadIndex*r,JaEdge*x){
    if(r->ja_count==JA_EDGE_CAP){r->limited=true;return true;}
    if(r->ja_count==r->ja_capacity){
        size_t n=r->ja_capacity?r->ja_capacity*2:16;if(n>JA_EDGE_CAP)n=JA_EDGE_CAP;
        JaEdge*v=realloc(r->ja_edges,n*sizeof(*v));if(!v)return false;r->ja_edges=v;r->ja_capacity=n;
    }
    r->ja_edges[r->ja_count++]=*x;*x=(JaEdge){0};return true;
}
static void ja_edge_free(JaEdge*x){event_frame_free(&x->from);event_frame_free(&x->to);free(x->source);*x=(JaEdge){0};}
typedef struct {const char*mark;JaEdgeKind kind;bool reverse;} JaConnector;
static const JaConnector ja_connectors[]={
    {"後に、",JA_EDGE_BEFORE,false},{"後、",JA_EDGE_BEFORE,false},{"後で、",JA_EDGE_BEFORE,false},
    {"前に、",JA_EDGE_BEFORE,true},{"前に",JA_EDGE_BEFORE,true},
    {"ので、",JA_EDGE_CAUSE,false},{"ので",JA_EDGE_CAUSE,false},{"ため、",JA_EDGE_CAUSE,false},
    {"後に",JA_EDGE_BEFORE,false},{"後で",JA_EDGE_BEFORE,false}
};
static bool ja_connect(const Knowledge*k,ReadIndex*r,EventGraph*events,const char*raw,bool*used){
    *used=false;const char*split=NULL;const JaConnector*c=NULL;
    for(size_t i=0;i<sizeof ja_connectors/sizeof *ja_connectors;i++){
        const char*p=find(raw,ja_connectors[i].mark);
        if(p&&p>raw&&(!split||p<split||(p==split&&strlen(ja_connectors[i].mark)>strlen(c->mark)))){split=p;c=&ja_connectors[i];}
    }
    if(!split)return true;
    *used=true; /* never reinterpret a failed two-clause parse as one */
    char*a=span(raw,split),*b=chat_trim(split+strlen(c->mark));
    if(!a||!b){free(a);free(b);return false;}
    EventFrame left={0},right={0};bool left_parsed=event_parse(k,a,&left);
    if(!left_parsed&&!strstr(c->mark,"、")&&c->kind==JA_EDGE_BEFORE){*used=false;free(a);free(b);return true;} /* nonverbal location/adjunct */
    bool parsed=left_parsed&&event_parse(k,b,&right)&&
        left.ask==-2&&right.ask==-2&&!left.modal&&!right.modal&&left.role[EV_AGENT]&&right.role[EV_AGENT];
    free(a);free(b);
    if(!parsed){event_frame_free(&left);event_frame_free(&right);return true;}
    JaEdge x={0};x.kind=c->kind;
    if(c->reverse){x.from=right;x.to=left;x.from_asserted=true;x.to_asserted=left.tense==EV_PAST;}
    else{x.from=left;x.to=right;x.from_asserted=c->kind==JA_EDGE_CAUSE||left.tense==EV_PAST;x.to_asserted=true;}
    x.source=chat_dup(raw);bool ok=x.source!=NULL;
    if(ok&&x.from_asserted&&events->count<EVENT_CAP){
        /* The frame's literal clause is useful as answer text; the
           joined original is the actual source for event evidence. */
        char*clause=x.from.document;x.from.document=x.source;ok=event_store(events,&x.from);x.from.document=clause;
    }
    if(ok&&x.to_asserted&&events->count<EVENT_CAP){
        char*clause=x.to.document;x.to.document=x.source;ok=event_store(events,&x.to);x.to.document=clause;
    }
    if(ok)ok=ja_edge_append(r,&x);
    ja_edge_free(&x);return ok;
}
static bool parse_clause(const Knowledge *k,ReadIndex *r,EventGraph *events,const char *clause,const char *source,bool *recognized){
    *recognized=false;bool ok=true,used=false;
    if(!safe_clause(clause))return true;
    if(chat_is_english(clause)){
        const char *because=find(clause," because ");
        if(because){char *main=span(clause,because),*reason=chat_trim(because+9);if(!main||!reason){free(main);free(reason);return false;}finish(reason);
            ok=add_event(k,r,events,main,source,*reason?reason:NULL,false,recognized);free(main);free(reason);return ok;}
        ok=read_have(r,clause,source,&used);
        if(ok&&!used)ok=read_state(k,r,events,clause,source,&used);
        if(!ok||used){*recognized=used;return ok;}
    }else{
        ok=ja_connect(k,r,events,clause,&used);
        if(ok&&!used)ok=read_ja_state(k,r,clause,source,&used);
        if(!ok||used){*recognized=used;return ok;}
    }
    return add_event(k,r,events,clause,source,NULL,false,recognized);
}
static bool coordinate_sentence(const Knowledge *k,ReadIndex *r,EventGraph *events,const char *raw,bool *used){
    *used=false;const char *z=find(raw," and ");if(!z||find(z+5," and ")||!safe_clause(raw))return true;
    /* Determine whether the conjunction begins another predicate, not
       a second noun in an object list. Use the existing verb morphology. */
    const char *tail=z+5;VerbMatch m={0};
    bool shared=(morph_verb_en(k,tail,&m)&&m.offset==0)||at(tail,"is ")||at(tail,"was ")||at(tail,"has ")||at(tail,"had ");
    if(!shared)return true;
    char *left=span(raw,z);if(!left)return false;bool first=false;
    /* A copular/passive first conjunct has its own grammatical
       subject. The event index may have inverted its agent and
       patient for retrieval; never inherit that inverted agent. */
    EvTense tense=EV_UNSPEC;size_t width=0;const char *be=copula(left,&tense,&width);
    char *subject=be?span(left,be):NULL;
    bool ok=!be||subject!=NULL;
    if(ok&&subject){
        bool resolved=false;ok=resolve_subject(r,&subject,&resolved);
        if(ok&&(!safe_subject(subject)||pronoun(subject))){free(subject);subject=NULL;}
    }
    size_t old_observations=r->count,old_events=events->count;
    if(ok)ok=parse_clause(k,r,events,left,raw,&first);
    if(!first){free(subject);subject=NULL;}
    if(first&&!be){if(events->count>old_events)subject=chat_dup(events->frames[events->count-1].role[EV_AGENT]);else if(r->count>old_observations)subject=chat_dup(r->items[r->count-1].subject);}
    if(ok&&subject){
        ChatBuf b={0};cb_fmt(&b,"%s %s",subject,tail);bool second=false;ok=!b.failed&&parse_clause(k,r,events,b.s,raw,&second);free(b.s);
        *used=true;if(!second)r->limited=true;
    }else if(first)*used=true;
    free(subject);free(left);return ok;
}
bool reading_index_build(const Knowledge *k,const char *body,ReadIndex *index,EventGraph *events){
    *index=(ReadIndex){0};index->accepted.complete=true;index->items=calloc(READ_OBSERVATIONS,sizeof(*index->items));if(!index->items)return false;
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts){reading_index_free(index);return false;}
    size_t n=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true;
    if(n>=CHAT_DOCUMENT_SEGMENTS)index->limited=true;
    for(size_t i=0;i<n;i++){
        bool used=false;
        if(ok&&chat_is_english(parts[i])&&safe_clause(parts[i])&&!find(parts[i]," because "))ok=coordinate_sentence(k,index,events,parts[i],&used);
        if(ok&&!used)ok=parse_clause(k,index,events,parts[i],parts[i],&used);
        if(ok&&!used)ok=antecedent(index,NULL,NULL,false);
        free(parts[i]);
    }
    free(parts);events->focus_valid=false;
    if(ok)ok=doc_graph_build(k,body,&index->graph);
    if(!ok)reading_index_free(index);
    return ok;
}
/* Questions are compiled to a typed slot. No answer is chosen inside this
 * index; every supported value is submitted to HDS with the source span. */
typedef struct {ReadKind kind;char *subject,*value,*relation;EvTense tense;bool inverse,polar,negative,count,handled,any_be,any_property;} Query;
static void read_query_free(Query *q){free(q->subject);free(q->value);free(q->relation);*q=(Query){0};}
static bool query_parse(const Knowledge *k,const char *raw,Query *q){
    *q=(Query){0};char *s=chat_trim(raw);if(!s)return false;finish(s);
    const char *a=s;bool ok=true;const char *z=NULL;
    const struct {const char *s;ReadKind kind;bool any;} ask[]={{"where ",RD_PLACE,false},{"when ",RD_TIME,false},{"who ",RD_CLASS,true},{"what ",RD_STATE,true}};
    for(size_t i=0;i<4;i++)if(at(a,ask[i].s)){
        const char *p=a+strlen(ask[i].s);const char *const verb[]={"is ","are ","was ","were "};
        for(size_t j=0;j<4;j++)if(at(p,verb[j])){
            q->kind=ask[i].kind;q->any_be=ask[i].any;q->tense=j>=2?EV_PAST:EV_NONPAST;q->handled=true;
            const char *sub=p+strlen(verb[j]);size_t len=strlen(sub);
            if((q->kind==RD_PLACE||q->kind==RD_TIME)&&len>5&&ends(sub," born")){q->subject=span(sub,sub+len-5);q->relation=chat_dup("born");ok=q->subject&&q->relation;}
            else if(q->kind==RD_STATE&&(ends(sub," named")||ends(sub," called"))&&len>7){
                size_t tail=ends(sub," named")?6:7;
                q->subject=span(sub,sub+len-tail);q->relation=chat_dup(kb_alias(k,"relation","name"));
                q->kind=RD_PROPERTY;q->any_be=false;ok=q->subject&&q->relation;
            }
            else if(q->kind==RD_CLASS&&(at(sub,"a ")||at(sub,"an "))){q->inverse=true;q->value=chat_dup(sub);ok=q->value!=NULL;}
            else{
                const char *poss=find(sub,"'s ");size_t w=3;if(!poss){poss=find(sub,"’s ");w=strlen("’s ");}
                const char *of=q->any_be&&at(sub,"the ")?find(sub+4," of "):NULL;
                if(poss&&q->any_be){q->subject=span(sub,poss);q->relation=chat_dup(kb_alias(k,"relation",poss+w));q->kind=RD_PROPERTY;q->any_be=false;ok=q->subject&&q->relation;}
                else if(of&&of>sub+4){
                    char *property=span(sub+4,of);q->subject=chat_trim(of+4);
                    q->relation=property?chat_dup(kb_alias(k,"relation",property)):NULL;free(property);
                    q->kind=RD_PROPERTY;q->any_be=false;ok=q->subject&&q->relation;
                }
                else{q->subject=chat_dup(sub);ok=q->subject!=NULL;}
            }goto done;
        }
    }
    /* Open property name in "What <attribute> is <subject>?" */
    if(at(a,"what ")){
        EvTense t=EV_UNSPEC;size_t width=0;const char *p=copula(a+5,&t,&width);
        if(p&&p>a+5){char *property=span(a+5,p);if(!property){ok=false;goto done;}
            q->subject=chat_trim(p+width);q->relation=chat_dup(kb_alias(k,"relation",property));free(property);q->kind=RD_PROPERTY;q->tense=t;q->handled=true;ok=q->subject&&q->relation;goto done;}
    }
    if(at(a,"how many ")){
        const char *const aux[]={" does "," do "," did "};
        size_t w=0;for(size_t i=0;i<3;i++)if((z=find(a+9,aux[i]))){w=strlen(aux[i]);q->tense=i==2?EV_PAST:EV_NONPAST;break;}
        if(z){const char *tail=z+w;size_t n=strlen(tail);const char *const verbs[]={" have"," own"};for(size_t i=0;i<2;i++)if(ends(tail,verbs[i])){
            q->subject=span(tail,tail+n-strlen(verbs[i]));q->value=span(a+9,z);q->kind=RD_HAVE;q->count=q->handled=true;ok=q->subject&&q->value;goto done;}}
    }
    if(at(a,"what ")){
        const char *p=a+5;const char *const aux[]={"does ","do ","did "};
        for(size_t i=0;i<3;i++)if(at(p,aux[i])){
            const char *tail=p+strlen(aux[i]);size_t n=strlen(tail);const char *const verbs[]={" have"," own"};
            for(size_t j=0;j<2;j++)if(ends(tail,verbs[j])){q->subject=span(tail,tail+n-strlen(verbs[j]));q->kind=RD_HAVE;q->handled=true;q->tense=i==2?EV_PAST:EV_NONPAST;ok=q->subject!=NULL;goto done;}
        }
    }
    if(at(a,"who has ")||at(a,"who had ")||at(a,"who owns ")||at(a,"who owned ")){
        const char *p=strchr(a+4,' ');q->kind=RD_HAVE;q->inverse=q->handled=true;q->value=chat_trim(p+1);q->tense=at(a,"who had ")||at(a,"who owned ")?EV_PAST:EV_NONPAST;ok=q->value!=NULL;goto done;
    }
    {const char *const cop[]={"is ","are ","was ","were "};for(size_t i=0;i<4;i++)if(at(a,cop[i])){q->value=chat_trim(a+strlen(cop[i]));q->polar=q->any_be=q->handled=true;q->tense=i>=2?EV_PAST:EV_NONPAST;ok=q->value!=NULL;goto done;}}
done:free(s);if(!ok)read_query_free(q);return ok;
}
static bool prefix_entity(const char *s,const char *entity,const char **tail){
    const char *a=article(s),*name=article(entity);size_t n=strlen(name);
    if(at(a,name)&&a[n]==' '){*tail=a+n+1;return true;}
    return false;
}
static bool identity(const ReadObservation *a,const ReadObservation *b){
    return a->kind==b->kind&&np_equal(a->subject,b->subject)&&same_tense(a->tense,b->tense)&&np_equal(a->value,b->value)&&((!a->relation&&!b->relation)||(a->relation&&b->relation&&chat_equal(a->relation,b->relation)));
}
static bool shortened_subject(const ReadIndex *r,const char *source,const char *request){
    if(!source||!request||!at(request,"the ")||article(source)==source||!safe_subject(source)||!safe_subject(request))return false;
    const char *a=article(source),*b=article(request);size_t n=strlen(a),m=strlen(b);
    if(n<=m||a[n-m-1]!=' '||!chat_equal(a+n-m,b))return false;
    for(size_t i=0;i<r->count;i++){
        const char *other=r->items[i].subject,*x=article(other);size_t k=strlen(x);
        if(!np_equal(other,source)&&((k>m&&x[k-m-1]==' '&&chat_equal(x+k-m,b))||
           (k==m&&!at(other,"the ")&&chat_equal(x,b))))return false;
    }
    return !r->limited;
}
static bool reading_value(const ReadIndex *index,const ReadObservation *o,const Query *q){
    if(!same_tense(o->tense,q->tense))return false;
    if(q->any_be){if(o->kind!=RD_STATE&&o->kind!=RD_CLASS)return false;}
    else if(o->kind!=q->kind)return false;
    if(q->relation){if(!o->relation||!chat_equal(o->relation,q->relation))return false;}
    else if(o->relation&&o->kind!=RD_PROPERTY)return false;
    return q->inverse?np_equal(o->value,q->value):np_equal(o->subject,q->subject)||shortened_subject(index,o->subject,q->subject);
}
static bool focus_result(ReadResult *r,const char *s){
    if(!s)return true;
    if(r->focus&&!np_equal(r->focus,s)){free(r->focus);r->focus=NULL;r->focus_ambiguous=true;return true;}
    if(!r->focus&&!r->focus_ambiguous){r->focus=chat_dup(s);return r->focus!=NULL;}return true;
}
static bool count_event(const Knowledge *k,const EventGraph *events,const char *question,Evidence *e,ReadResult *r){
    if(!at(question,"how many "))return true;
    const char *a=question+9,*z=find(a," did ");if(!z)z=find(a," does ");if(!z)z=find(a," do ");if(!z)return true;
    char *noun=span(a,z);if(!noun)return false;ChatBuf b={0};cb_fmt(&b,"What%s",z);EventPlan p={0};bool ok=!b.failed&&event_plan(k,b.s,events,&p);
    if(ok&&p.handled&&!p.ambiguous&&p.count==1&&p.frames[0].ask==EV_THEME){
        Evidence temp={0};ok=event_query(k,events,&p.frames[0],&temp);
        for(size_t i=0;i<temp.n&&ok;i++)ok=count_value(k,temp.e[i].value,noun,temp.e[i].document,e);
        if(ok&&e->n){r->handled=true;ok=focus_result(r,p.frames[0].role[EV_AGENT]);}
        evidence_free(&temp);
    }
    event_plan_free(&p);free(noun);free(b.s);return ok;
}
/* Compare against the actual event set, not against a guessed timeline.
 * A contradictory fully matching frame blocks adoption. */
static bool ja_opposed(const EventGraph*g,const EventFrame*f){
    for(size_t i=0;i<g->count;i++)if(g->frames[i].negative!=f->negative&&event_frame_same(&g->frames[i],f))return true;
    return false;
}
static bool ja_event_answer(const Knowledge*k,const EventGraph*g,const char*q,Evidence*e,ReadResult*r){
    EventFrame query={0};EventPlan follow={0};
    bool parsed=event_parse(k,q,&query)&&query.ask!=-2;
    if(!parsed){
        event_frame_free(&query);
        if(!event_followup(g,q,&follow))return false;
        if(follow.handled&&follow.count==1){query=follow.frames[0];follow.frames[0]=(EventFrame){0};parsed=true;}
        event_plan_free(&follow);
    }
    if(!parsed||query.modal){event_frame_free(&query);return true;}
    r->handled=true;r->polar=query.ask==-1;bool ok=true;size_t candidate_count=0;
    ChatBuf values={0},docs={0};const char*seen[EVENT_CAP];size_t n=0;
    for(size_t i=0;i<g->count&&ok;i++){
        const EventFrame*f=&g->frames[i];if(!event_frame_matches(f,&query,false))continue;
        if(query.ask==-1){
            if(f->negative!=query.negative){
                bool extra=false;for(size_t z=0;z<EV_ROLES;z++)if(f->role[z]&&!query.role[z])extra=true;
                if(extra)continue;
            }
            ok=evidence_add(e,f->negative==query.negative?"一致":"反証","提示資料（事象）",f->document,"ja-event-v2");
            if(ok){r->event_focus=i;candidate_count++;ok=focus_result(r,f->role[EV_AGENT]);}
        }else if(f->negative==query.negative&&f->role[query.ask]){
            if(ja_opposed(g,f)){r->conflict=true;continue;}
            r->event_focus=i;candidate_count++;
            const char*v=kb_label(k,"entity",f->role[query.ask],false);bool dup=false;
            for(size_t j=0;j<n;j++)if(chat_equal(seen[j],v))dup=true;
            if(!dup){if(n)cb_add(&values,"、");cb_add(&values,v);seen[n++]=v;}
            if(docs.n)cb_add(&docs,"\n");
            cb_add(&docs,f->document);
            if(ok)ok=focus_result(r,query.ask==EV_AGENT?f->role[EV_AGENT]:query.role[EV_AGENT]?query.role[EV_AGENT]:f->role[EV_AGENT]);
        }
    }
    if(ok&&n&&!r->conflict){
        ok=!values.failed&&!docs.failed&&values.n<=CHAT_TEXT_MAX&&docs.n<=CHAT_TEXT_MAX&&evidence_add(e,values.s,"提示資料（事象の集合）",docs.s,"ja-event-v2");
    }
    if(r->conflict){evidence_free(e);free(r->focus);r->focus=NULL;}
    if(!e->n)r->blocked=true;
    r->event_focus_valid=candidate_count==1&&!r->conflict&&e->n>0;
    free(values.s);free(docs.s);event_frame_free(&query);return ok;
}
static bool ja_state_answer(const Knowledge*k,ReadIndex*index,const char*question,Evidence*e,ReadResult*r){
    char*s=chat_trim(question);if(!s)return false;bool interrogation=ends(s,"？")||ends(s,"?")||ends(s,"か");finish(s);
    if(ja_cut(s,"か"))interrogation=true;
    EvTense tense=EV_UNSPEC;bool neg=false;bool copula=ja_copula(s,&tense,&neg);
    char*a=NULL,*rel=NULL,*v=NULL;bool ok=ja_slots(k,s,&a,&rel,&v);free(s);
    if(!ok||!a||!v){free(a);free(rel);free(v);return ok;}
    bool wh=chat_equal(v,"何")||chat_equal(v,"なに")||chat_equal(v,"誰")||chat_equal(v,"どれ");
    if(!(wh||(interrogation&&copula))){free(a);free(rel);free(v);return true;}
    r->handled=true;r->polar=!wh;
    for(size_t i=0;i<index->count&&ok;i++){
        ReadObservation*o=&index->items[i];
        if(!chat_equal(o->subject,a)||!same_tense(o->tense,tense)||(rel?!o->relation||!chat_equal(o->relation,rel):o->relation!=NULL))continue;
        if(!wh){
            if(chat_equal(o->value,v))ok=evidence_add(e,o->negative==neg?"一致":"反証","提示資料（状態記述）",o->source,"ja-state-v1");
        }else if(!o->negative){
            for(size_t j=0;j<index->count;j++){
                ReadObservation*p=&index->items[j];
                if(p->negative&&chat_equal(o->subject,p->subject)&&chat_equal(o->value,p->value)&&same_tense(o->tense,p->tense)&&
                   ((!o->relation&&!p->relation)||(o->relation&&p->relation&&chat_equal(o->relation,p->relation))))r->conflict=true;
            }
            if(!r->conflict)ok=evidence_add(e,o->value,"提示資料（状態記述）",o->source,"ja-state-v1");
        }
        if(ok&&e->n)ok=focus_result(r,o->subject);
    }
    if(r->conflict){evidence_free(e);free(r->focus);r->focus=NULL;r->blocked=true;}
    /* Absence in this index is not a negative proposition; other
       source-local explicit-relation observations may still apply. */
    free(a);free(rel);free(v);return ok;
}
static bool ja_discourse_answer(const Knowledge*k,ReadIndex*r,const EventGraph*g,const char*question,Evidence*e,ReadResult*result){
    char*s=chat_trim(question);if(!s)return false;finish(s);ja_cut(s,"か");
    const char*anchor=s;char*owned=NULL;bool before=false,cause=false,recognized=false;
    const char*reason[]={"なぜ","どうして","何故"};
    for(size_t i=0;i<sizeof reason/sizeof *reason;i++)if(at(s,reason[i])){anchor=s+strlen(reason[i]);cause=true;recognized=true;break;}
    const char*reason_tail[]={"理由は何です","理由は何","理由は"};
    if(!recognized)for(size_t i=0;i<sizeof reason_tail/sizeof *reason_tail;i++)if(ja_cut(s,reason_tail[i])){cause=true;recognized=true;break;}
    const struct{const char*sep;bool before;} marks[]={{"前に",true},{"前、",true},{"後に",false},{"後、",false},{"後で",false}};
    const char*ask[]={"何が起きた","何があった","何をした","何が発生した","何が行われた","何が起きました","何をしました"};
    if(!recognized)for(size_t i=0;i<sizeof marks/sizeof *marks;i++){
        const char*p=find(s,marks[i].sep);if(!p||p==s)continue;
        const char*z=p+strlen(marks[i].sep);if(at(z,"、"))z+=3;
        for(size_t j=0;j<sizeof ask/sizeof *ask;j++)if(chat_equal(z,ask[j])){
            owned=span(s,p);anchor=owned;before=marks[i].before;recognized=true;break;
        }
        if(recognized)break;
    }
    if(!recognized){free(s);free(owned);return true;}
    if(!anchor){free(s);return false;}
    EventFrame q={0};bool parsed=event_parse(k,anchor,&q)&&q.ask==-2;
    if(!parsed){event_frame_free(&q);free(s);free(owned);return true;}
    bool ok=true;result->handled=true;
    for(size_t i=0;i<r->ja_count&&ok;i++){
        JaEdge*x=&r->ja_edges[i];if((cause&&x->kind!=JA_EDGE_CAUSE)||(!cause&&x->kind!=JA_EDGE_BEFORE))continue;
        const EventFrame*ref=(before||cause)?&x->to:&x->from,*answer=(before||cause)?&x->from:&x->to;
        bool asserted=(before||cause)?x->from_asserted:x->to_asserted;
        /* Relative nonpast anchors are a constituent, not a new event
           assertion. Past anchors retain their explicit tense. */
        bool relative=q.tense==EV_NONPAST&&!cause;
        if(!asserted||ref->negative!=q.negative||!event_frame_matches(ref,&q,relative))continue;
        if(ja_opposed(g,ref)||ja_opposed(g,answer)){result->conflict=true;continue;}
        char*value=chat_trim(answer->document);if(!value){ok=false;break;}finish(value);
        ok=evidence_add(e,value,"提示資料（明示時間・因果関係）",x->source,"ja-discourse-v1");free(value);
        if(ok)ok=focus_result(result,answer->role[EV_AGENT]);
    }
    if(result->conflict){evidence_free(e);free(result->focus);result->focus=NULL;}
    /* Why-questions may also use an independently stated reason role. */
    if(!e->n&&!cause)result->blocked=true;
    event_frame_free(&q);free(s);free(owned);return ok;
}
static bool ja_reading_query(const Knowledge*k,ReadIndex*r,const EventGraph*g,const char*q,Evidence*e,ReadResult*out){
    bool ok=ja_discourse_answer(k,r,g,q,e,out);
    if(ok&&!e->n&&!out->blocked&&!out->conflict)ok=ja_state_answer(k,r,q,e,out);
    if(ok&&!e->n&&!out->blocked&&!out->conflict&&!out->polar)ok=ja_event_answer(k,g,q,e,out);
    return ok;
}
bool reading_index_query(const Knowledge *k,ReadIndex *index,const EventGraph *events,const char *question,Evidence *e,ReadResult *r){
    *r=(ReadResult){0};if(!chat_is_english(question))return ja_reading_query(k,index,events,question,e,r);
    Query q={0};if(!query_parse(k,question,&q))return false;
    r->handled=q.handled;r->polar=q.polar;bool ok=true;
    for(size_t i=0;i<index->count&&ok&&q.handled;i++){
        const ReadObservation *o=&index->items[i];
        if(q.polar){
            const char *tail=NULL;if(!same_tense(o->tense,q.tense)||!prefix_entity(q.value,o->subject,&tail)||o->kind==RD_HAVE||o->kind==RD_PROPERTY||o->relation)continue;
            bool negative=false;if(at(tail,"not ")){tail+=4;negative=true;}
            if(np_equal(o->value,tail))ok=evidence_add(e,o->negative==negative?"一致":"反証","提示資料（状態記述）",o->source,"reading-state-v1")&&focus_result(r,o->subject);
        }else if(reading_value(index,o,&q)&&!o->negative){
            bool excluded=false;for(size_t j=0;j<index->count;j++)if(index->items[j].negative&&identity(o,&index->items[j]))excluded=true;
            if(excluded){r->conflict=true;continue;}
            if(q.count)ok=count_value(k,o->value,q.value,o->source,e);
            else ok=evidence_add(e,q.inverse?o->subject:o->value,"提示資料（明示関係）",o->source,"reading-state-v1");
            if(ok&&e->n)ok=focus_result(r,o->subject);
        }
    }
    if(r->conflict&&!q.polar){evidence_free(e);free(r->focus);r->focus=NULL;}
    if(ok&&!e->n&&!r->conflict&&!q.handled)ok=count_event(k,events,question,e,r);
    read_query_free(&q);return ok;
}
/* Source-local span completion for questions not resolved by the structured
 * interpretation paths. It uses typed interrogatives and aligned lexical
 * coordinates, not an answer corpus or the most similar whole sentence.
 * Ambiguous, negated, reported, and hypothetical clauses do not establish
 * a new affirmative answer. */
typedef struct {const char *a,*z;char stem[80];} SpanWord;
static void span_stem(char *s){
    static const struct {const char *form,*base;} irregular[]={
      {"went","go"},{"gone","go"},{"came","come"},{"left","leave"},{"saw","see"},{"seen","see"},{"bought","buy"},{"brought","bring"},{"broke","break"},{"broken","break"},{"took","take"},{"taken","take"},{"gave","give"},{"given","give"},{"made","make"},{"found","find"},{"thought","think"},{"told","tell"},{"said","say"},{"wrote","write"},{"written","write"},{"ran","run"},{"drank","drink"},{"ate","eat"},{"eaten","eat"},{"drove","drive"},{"spoke","speak"},{"spoken","speak"},{"met","meet"},{"knew","know"},{"known","know"},{"fell","fall"},{"fallen","fall"},{"stood","stand"},{"sat","sit"},{"slept","sleep"},{"held","hold"},{"caught","catch"},{"lost","lose"},{"won","win"},{"paid","pay"},{"spent","spend"},{"sent","send"},{"read","read"},{"heard","hear"},{"began","begin"},{"begun","begin"},{"became","become"},{"grew","grow"},{"grown","grow"},{"died","die"}};
    for(size_t j=0;j<sizeof irregular/sizeof *irregular;j++)if(!strcmp(s,irregular[j].form)){strcpy(s,irregular[j].base);return;}
    size_t n=strlen(s);
    if(n>4&&!strcmp(s+n-3,"ies"))strcpy(s+n-3,"y");
    else if(n>5&&!strcmp(s+n-3,"ing"))s[n-3]=0;
    else if(n>4&&!strcmp(s+n-2,"ed"))s[n-2]=0;
    else if(n>3&&s[n-1]=='s'&&s[n-2]!='s')s[n-1]=0;
}
static size_t span_words(const char *s,SpanWord *w,size_t cap){
    size_t n=0;
    while(*s&&n<cap){
        if(!isalnum((unsigned char)*s)){s++;continue;}
        const char *a=s;
        if(isdigit((unsigned char)*s))s=chat_grouped_integer_end(s);
        while(isalnum((unsigned char)*s)||(*s=='\''&&isalnum((unsigned char)s[1]))||(*s=='-'&&isalnum((unsigned char)s[1])))s++;
        size_t z=(size_t)(s-a);if(z>=sizeof w[n].stem)continue;
        w[n].a=a;w[n].z=s;
        for(size_t j=0;j<z;j++)w[n].stem[j]=(char)tolower((unsigned char)a[j]);
        w[n].stem[z]=0;span_stem(w[n].stem);n++;
    }
    return n;
}
static bool span_eq(const SpanWord *a,const SpanWord *b){
    if(!strcmp(a->stem,b->stem))return true;
    size_t n=strlen(a->stem),m=strlen(b->stem);
    return (n==m+1&&a->stem[n-1]=='e'&&!strncmp(a->stem,b->stem,m))||
           (m==n+1&&b->stem[m-1]=='e'&&!strncmp(a->stem,b->stem,n));
}
static bool span_stop(const char *s){
    static const char *const words[]={"what","where","when","why","which","who","how","many","much","did","do","doe","wa","were","is","are","be","a","an","the","of","to","in","on","at","by","from","for","with","and","or","it","he","she","they","her","his","their","its","that","thi","there","then","have","ha","had","would","could","can","will","about"};
    for(size_t i=0;i<sizeof words/sizeof *words;i++)if(!strcmp(s,words[i]))return true;
    return false;
}
static bool span_all(const SpanWord *q,size_t nq,const SpanWord *w,size_t nw,size_t stop,size_t *anchors){
    *anchors=0;
    for(size_t i=0;i<nq;i++)if(!span_stop(q[i].stem)){
        bool found=false;for(size_t j=0;j<stop&&j<nw;j++)if(span_eq(q+i,w+j)){found=true;break;}
        if(!found)return false;
        (*anchors)++;
    }
    return *anchors>=2;
}
static bool span_boundary(const char *s){return !*s||isspace((unsigned char)*s)||strchr(".,;:!?)]",*s)!=NULL;}
static char *span_clean(const char *a,const char *z){
    while(z>a&&(isspace((unsigned char)z[-1])||strchr(".,;:!?",z[-1])))z--;
    return z>a?span(a,z):NULL;
}
/* A closed polar proposition must align every subject, predicate,
 * argument and preposition. Only the syntactic transformation from
 * auxiliary inversion to a declarative is licensed; no token-subset
 * inference, purpose-to-action promotion or argument dropping. */
static bool span_raw_equal(const SpanWord *a,const SpanWord *b){
    size_t n=(size_t)(a->z-a->a);
    if(n!=(size_t)(b->z-b->a))return false;
    for(size_t j=0;j<n;j++)if(tolower((unsigned char)a->a[j])!=tolower((unsigned char)b->a[j]))return false;
    return true;
}
static bool span_raw_is(const SpanWord *a,const char *s){
    return (size_t)(a->z-a->a)==strlen(s)&&at(a->a,s);
}
static bool span_inflected(const Knowledge *k,const SpanWord *actual,const SpanWord *base,unsigned form){
    char *surface=span(actual->a,actual->z),*lemma=span(base->a,base->z);
    if(!surface||!lemma){free(surface);free(lemma);return false;}
    for(char *p=lemma;*p;p++)*p=(char)tolower((unsigned char)*p);
    LexVerbs v={0};LexVerb selected={0};
    bool yes=lexical_verbs(k,surface,&v)&&lexical_select(&v,form,lemma,&selected)&&selected.known;
    free(surface);free(lemma);return yes;
}
static bool span_past(const Knowledge *k,const SpanWord *actual,const SpanWord *base){
    return span_inflected(k,actual,base,LX_PAST);
}
static bool span_subject(const SpanWord *q,size_t n,const SpanWord *w,size_t m);
static bool span_article(const SpanWord *w);
static bool span_negated_aux(const SpanWord *w,const SpanWord *aux){
    const char *pairs[][2]={{"didn't","did"},{"doesn't","does"},{"don't","do"},{"isn't","is"},{"aren't","are"},{"wasn't","was"},{"weren't","were"},{"hasn't","has"},{"haven't","have"},{"hadn't","had"},{"can't","can"},{"couldn't","could"},{"won't","will"},{"wouldn't","would"},{"shouldn't","should"},{"mustn't","must"}};
    for(size_t j=0;j<sizeof pairs/sizeof *pairs;j++)if(span_raw_is(w,pairs[j][0])&&span_raw_is(aux,pairs[j][1]))return true;
    return false;
}
/* Calendar/time qualification of an affirmative event entails that
 * event without a requested time. Negated or hypothetical assertions
 * do not license removing time: "not on Monday" is not "never". */
static bool read_polar_temporal_tail(const SpanWord *w,size_t n){
    if(!n)return false;
    ReadKind type=RD_STATE;size_t width=0;const char *value=adjunct(w[0].a,&type,&width);
    if(!value||type!=RD_TIME||!time_value(value))return false;
    for(size_t j=0;j<n;j++)if(span_raw_is(w+j,"and")||span_raw_is(w+j,"or")||span_raw_is(w+j,"but")||span_raw_is(w+j,"not")||span_raw_is(w+j,"never")||span_raw_is(w+j,"only")||span_raw_is(w+j,"except"))return false;
    /* Accept the closed calendar phrase, not an unparsed subordinate
       event introduced by a temporal preposition. */
    return n<=5;
}
bool reading_polar_exact(const Knowledge *k,const char *body,const char *question,Evidence *e){
    if(!chat_is_english(question)||find(question,"n't"))return true;
    SpanWord q[96];size_t nq=span_words(question,q,96);if(nq<3||nq==96)return true;
    bool past=span_raw_is(q,"did"),third=span_raw_is(q,"does"),present=span_raw_is(q,"do");
    bool modal=span_raw_is(q,"can")||span_raw_is(q,"could")||span_raw_is(q,"will")||span_raw_is(q,"would")||
        span_raw_is(q,"must")||span_raw_is(q,"should")||span_raw_is(q,"may")||span_raw_is(q,"might");
    bool state=modal||span_raw_is(q,"is")||span_raw_is(q,"are")||span_raw_is(q,"was")||span_raw_is(q,"were")||span_raw_is(q,"has")||span_raw_is(q,"have")||span_raw_is(q,"had");
    if(!state&&!past&&!third&&!present)return true;
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true;
    for(size_t j=0;j<ns&&ok;j++){
        const char *s=parts[j],*assertion=s;
        /* A preposed, closed time adjunct does not change the
           proposition's affirmative polarity. Retain it as evidence. */
        const char *comma=strchr(s,',');
        if(comma){
            ReadKind kind=RD_STATE;size_t width=0;const char *time=adjunct(s,&kind,&width);
            if(!time||kind!=RD_TIME||!time_value(time)||strchr(comma+1,','))continue;
            assertion=comma+1;while(isspace((unsigned char)*assertion))assertion++;
        }
        if(strpbrk(assertion,",;:")||find(s," and ")||find(s," or ")||find(s," but ")||find(s," because "))continue;
        SpanWord w[256];size_t nw=span_words(assertion,w,256);if(nw<2||nw==256||pronoun(w[0].stem)||w[0].a!=assertion)continue;
        if(!safe_clause(s)){
            if(!modal)continue;
            /* Verify the exact modal separately. Its mere presence
               is not hypothetical evidence for an unmodalized event. */
            size_t hit=SIZE_MAX;
            for(size_t t=1;t<nw;t++)if(span_raw_equal(w+t,q)||span_negated_aux(w+t,q)){if(hit!=SIZE_MAX){hit=SIZE_MAX;break;}hit=t;}
            if(hit==SIZE_MAX)continue;
            ChatBuf probe={0};bool built=cb_addn(&probe,s,(size_t)(w[hit].a-s))&&cb_add(&probe,w[hit].z);
            bool safe=built&&safe_clause(probe.s);free(probe.s);if(!safe)continue;
        }
        for(size_t split=1;split<nw&&ok;split++)for(size_t qs=1;qs<nq-1&&ok;qs++){
            if(!span_subject(q+1,qs,w,split))continue;
            size_t a=split,b=qs+1;bool neg=false,qneg=false;
            if(b<nq&&span_raw_is(q+b,"not")){qneg=true;b++;}
            if(state){
                if(span_negated_aux(w+a,q)){neg=true;a++;}
                else if(span_raw_equal(q,w+a)){a++;if(a<nw&&span_raw_is(w+a,"not")){neg=true;a++;}}
                else continue;
            }else if(a+1<nw&&span_negated_aux(w+a,q)){neg=true;a++;}
            else if(a+2<nw&&span_raw_equal(w+a,q)&&span_raw_is(w+a+1,"not")){neg=true;a+=2;}
            else{
                if(b>=nq||!span_inflected(k,w+a,q+b,past?LX_PAST:third?LX_THIRD:LX_BASE))continue;
                a++;b++;
            }
            /* Normalize articles only in a positive proposition.
               A determiner does not replace a requested noun, and
               other quantifiers/prepositions stay mandatory. */
            while(a<nw&&b<nq){
                if(span_raw_equal(w+a,q+b)){a++;b++;continue;}
                if(!neg&&!qneg&&span_article(w+a)&&span_article(q+b)){a++;b++;continue;}
                break;
            }
            if(b!=nq)continue;
            if((a!=nw&&(neg||qneg||modal||!read_polar_temporal_tail(w+a,nw-a)))||(comma&&(neg||qneg||modal)))continue;
            char *subject=span(assertion,w[split].a);bool safe=safe_subject(subject);free(subject);if(!safe)continue;
            ok=evidence_add(e,neg==qneg?"一致":"反証","提示資料（命題の完全対応）",s,"reading-polar-exact-v2");
        }
    }
    for(size_t j=0;j<ns;j++)free(parts[j]);
    free(parts);return ok;
}
/* An exact noun phrase coordinate supports a single-token name as
 * well as a multi-token name; it cannot be replaced with arbitrary
 * lexical overlap. Articles are optional but prepositions are not. */
static bool span_article(const SpanWord *w){return span_raw_is(w,"the")||span_raw_is(w,"a")||span_raw_is(w,"an");}
static bool span_subject(const SpanWord *q,size_t n,const SpanWord *w,size_t m){
    if(n&&span_article(q)){q++;n--;}
    if(m&&span_article(w)){w++;m--;}
    if(!n||n!=m||pronoun(q[0].stem))return false;
    for(size_t i=0;i<n;i++)if(!span_raw_equal(q+i,w+i))return false;
    return true;
}
static bool span_preposition(const SpanWord *w);
/* These modifiers change whether the head denotes a current instance.
 * Dropping one is not the same operation as dropping a color or size. */
static bool span_non_subsective(const SpanWord*w){
    const char*const terms[]={"former","future","fake","alleged","possible","hypothetical","imaginary","pretend","would-be","counterfeit","pseudo","toy","prospective"};
    for(size_t j=0;j<sizeof terms/sizeof *terms;j++)if(span_raw_is(w,terms[j]))return true;
    return false;
}
/* A definite common-noun description may omit source modifiers, but
 * may not change its head, drop a requested modifier, or cross a named
 * entity boundary. The caller still retains all competing source values. */
static bool span_subject_description(const SpanWord *q,size_t n,const SpanWord *w,size_t m){
    if(span_subject(q,n,w,m))return true;
    if(n<2||m<2||!span_raw_is(q,"the")||!span_article(w))return false;
    q++;n--;w++;m--;
    if(!n||m<=n||!span_eq(q+n-1,w+m-1))return false;
    size_t i=0;
    for(size_t j=0;j<m;j++){
        if(isupper((unsigned char)*w[j].a)||span_preposition(w+j)||
           span_raw_is(w+j,"another")||span_raw_is(w+j,"other")||span_raw_is(w+j,"not")||
           (j&&strpbrk(w[j].stem,"'")))return false;
        if(i<n&&span_raw_equal(q+i,w+j))i++;
        else if(span_non_subsective(w+j))return false;
    }
    return i==n;
}
static bool span_finite_action(const Knowledge *k,const SpanWord *w,bool past){
    char *word=span(w->a,w->z);if(!word)return false;
    LexVerbs v={0};bool ok=lexical_verbs(k,word,&v);free(word);
    if(ok)for(size_t j=0;j<v.count;j++)if(v.candidates[j].known&&(v.candidates[j].forms&(past?LX_PAST:LX_BASE|LX_THIRD)))return true;
    return false;
}
static bool span_adverb(const Knowledge *k,const SpanWord *w){
    char *word=span(w->a,w->z);if(!word)return false;
    LexSenses a={0};bool ok=lexicon_senses(k->lexicon,word,LEX_EN,LEX_ADV,&a)&&a.n&&!a.limited;
    free(word);return ok;
}
static bool span_preposition(const SpanWord *w){
    static const char *const words[]={"in","on","at","to","from","by","with","for","into","onto","through","during","before","after","because","while","when","and","or","but"};
    for(size_t j=0;j<sizeof words/sizeof *words;j++)if(span_raw_is(w,words[j]))return true;
    return false;
}
static bool span_particle(const SpanWord *w){
    static const char *const words[]={"up","down","off","on","out","in","over","back","away","through","around","along","apart","together"};
    for(size_t j=0;j<sizeof words/sizeof *words;j++)if(span_raw_is(w,words[j]))return true;
    return false;
}
/* Exact actor + inflection + optional particle / adjunct binds the
 * requested object gap even when a modifier intervenes. The result
 * is a contiguous source span, not a similarity-selected sentence. */
static bool reading_object_gap(const Knowledge *k,const char *body,const char *question,Evidence *e,char **focus){
    SpanWord q[96];size_t nq=span_words(question,q,96);if(nq<4||nq==96)return true;
    bool person=span_raw_is(q,"who"),typed=span_raw_is(q,"which");
    if(!person&&!typed&&!span_raw_is(q,"what"))return true;
    size_t aux=1;while(aux<nq&&aux<=4&&!span_raw_is(q+aux,"did")&&!span_raw_is(q+aux,"does")&&!span_raw_is(q+aux,"do"))aux++;
    if(aux>4||aux+2>=nq||(!span_raw_is(q+aux,"did")&&!span_raw_is(q+aux,"does")&&!span_raw_is(q+aux,"do")))return true;
    if((person&&aux!=1)||(typed&&aux==1))return true;
    bool past=span_raw_is(q+aux,"did");
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);char *best=NULL,*proof=NULL,*actor=NULL;bool conflict=false,ok=true;
    for(size_t j=0;j<ns&&ok;j++){
        const char *s=parts[j];if(!safe_clause(s)||find(s," not ")||find(s," never ")||find(s,"n't"))continue;
        SpanWord w[256];size_t nw=span_words(s,w,256);if(nw<3||nw==256||w[0].a!=s)continue;
        for(size_t v=1;v+1<nw&&ok;v++){
            size_t subject=v;while(subject>1&&span_adverb(k,w+subject-1))subject--;
            for(size_t x=aux+2;x<nq&&ok;x++){
                if(!span_subject_description(q+aux+1,x-aux-1,w,subject)||!span_finite_action(k,q+x,false))continue;
                if(past?!span_past(k,w+v,q+x):!span_eq(w+v,q+x))continue;
                const char *sa=w[0].a,*sz=w[subject-1].z;
                char *owner=span(sa,sz);if(!owner){ok=false;break;}
                bool safe=safe_subject(owner);if(!safe){free(owner);continue;}
                size_t start=v+1,end=nw,query=x+1;
                if(query<nq&&span_particle(q+query)){
                    const SpanWord *p=q+query++;
                    if(start<nw&&span_raw_equal(w+start,p))start++;
                    else{
                        size_t atp=start;while(atp<nw&&!span_raw_equal(w+atp,p)&&!span_preposition(w+atp))atp++;
                        if(atp>=nw||!span_raw_equal(w+atp,p)||atp==start){free(owner);continue;}end=atp;
                    }
                }
                if(query<nq){
                    /* Explicit adjunct on the question must also exist
                     * verbatim after the object, including its preposition. */
                    if(!span_preposition(q+query)){free(owner);continue;}
                    size_t a=start;for(;a<nw;a++){
                        size_t n=0;while(query+n<nq&&a+n<nw&&span_raw_equal(q+query+n,w+a+n))n++;
                        if(query+n==nq)break;
                    }
                    if(a==nw||a==start){free(owner);continue;}
                    if(end>a)end=a;
                }else if(end==nw){
                    for(size_t a=start+1;a<nw;a++)if(span_preposition(w+a)){end=a;break;}
                }
                if(start>=end||span_preposition(w+start)||pronoun(w[start].stem)){free(owner);continue;}
                const char *a=w[start].a,*z=w[end-1].z;
                if(z-a>250||memchr(a,',',(size_t)(z-a))||memchr(a,';', (size_t)(z-a))){free(owner);continue;}
                char *value=span_clean(a,z);if(!value){free(owner);continue;}
                /* "Who" requests a person/group, not an arbitrary object. */
                if(person){
                    LexSenses people={0};bool person_ok=proper(value)||(lexicon_narrow(k->lexicon,article(value),"person",&people)&&people.n&&!people.limited);
                    if(!person_ok){free(value);free(owner);continue;}
                }
                if(aux>1){
                    char *category=span(q[1].a,q[aux-1].z);
                    char *head=span(w[end-1].a,w[end-1].z);
                    LexSenses senses={0},all={0};bool category_ok=false;
                    if(category&&head){
                        if(aux==2&&span_eq(q+1,w+end-1))category_ok=true;
                        else if(aux>2&&end-start>=aux-1){
                            category_ok=true;for(size_t j=1;j<aux;j++)if(!span_raw_equal(q+j,w+end-(aux-j)))category_ok=false;
                        }
                        if(!category_ok&&lexicon_senses(k->lexicon,head,LEX_EN,LEX_NOUN,&all)&&all.n&&!all.limited&&
                            lexicon_narrow(k->lexicon,head,category,&senses)&&!senses.limited&&senses.n==all.n)category_ok=true;
                    }
                    free(category);free(head);if(!category_ok){free(value);free(owner);continue;}
                }
                if(!best){best=value;actor=owner;proof=chat_dup(s);ok=proof!=NULL;}
                else{if(!chat_equal(best,value)||!np_equal(actor,owner))conflict=true;free(value);free(owner);}
            }
        }
    }
    if(ok&&best&&!conflict){ok=evidence_add(e,best,"提示資料（明示主体・述語・目的語）",proof,"reading-object-gap-v1");if(ok&&proper(actor)){*focus=chat_dup(actor);ok=*focus!=NULL;}}
    free(best);free(proof);free(actor);for(size_t j=0;j<ns;j++)free(parts[j]);
    free(parts);return ok;
}
/* Speech has a separate epistemic coordinate: quoted words are
 * evidence of what was reported, never evidence that their content
 * happened. Support both attribution orders and exact participant
 * binding, independently of any declarative-sentence parser. */
static bool speech_verb(const SpanWord *w){
    static const char *const verbs[]={"say","ask","reply","answer","tell","shout","whisper","exclaim","remark","respond"};
    for(size_t i=0;i<sizeof verbs/sizeof *verbs;i++)if(span_raw_is(w,verbs[i]))return true;
    return false;
}
static bool speech_attribution(const Knowledge*k,const char*a,const char*z,const SpanWord *verb,char **actor){
    *actor=NULL;
    while(a<z&&(isspace((unsigned char)*a)||strchr(",.;:!?-",*a)))a++;
    while(z>a&&(isspace((unsigned char)z[-1])||strchr(",.;:!?-",z[-1])))z--;
    if(a==z||z-a>280)return true;
    char *text=span(a,z);if(!text)return false;
    SpanWord w[32];size_t n=span_words(text,w,32);bool ok=true;
    if(n>=2&&n<32&&w[0].a==text){
        size_t start=0,end=0;
        if(span_past(k,w+n-1,verb)){start=0;end=n-1;}
        else if(span_past(k,w,verb)){start=1;end=n;}
        if(end>start&&end-start<=8){
            char *name=span(w[start].a,w[end-1].z);
            if(!name)ok=false;
            else if(safe_subject(name)&&!pronoun(name)&&!find(name," not ")&&!find(name," never ")&&
               !find(name," then ")&&!find(name," and ")){*actor=name;name=NULL;}
            free(name);
        }
    }
    free(text);return ok;
}
static bool reading_speech_gap(const Knowledge*k,const char*body,const char*question,Evidence*e,char**focus){
    SpanWord q[96];size_t n=span_words(question,q,96);
    if(n<3||n>=96)return true;
    bool inverse=span_raw_is(q,"who"),forward=span_raw_is(q,"what")&&span_raw_is(q+1,"did");
    /* Inverse question uses the reported verb in its inflected form.
       Build the lemma from a unique reporting-verb surface. */
    const char *const verbs[]={"say","ask","reply","answer","tell","shout","whisper","exclaim","remark","respond"};
    SpanWord lemma={0};const SpanWord *verb=NULL;char *actor_query=NULL,*utterance_query=NULL;
    if(forward&&n>=4&&speech_verb(q+n-1)){
        verb=q+n-1;actor_query=span(q[2].a,q[n-2].z);
        if(!actor_query)return false;
        if(!safe_subject(actor_query)||pronoun(actor_query)){free(actor_query);return true;}
    }else if(inverse){
        for(size_t i=0;i<sizeof verbs/sizeof *verbs;i++){
            SpanWord b={verbs[i],verbs[i]+strlen(verbs[i]),""};
            if(span_past(k,q+1,&b)){if(verb){verb=NULL;break;}lemma=b;verb=&lemma;}
        }
        if(verb){utterance_query=span_clean(q[2].a,q[n-1].z);if(!utterance_query)return false;}
    }
    if(!verb){free(actor_query);free(utterance_query);return true;}
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts){free(actor_query);free(utterance_query);return false;}
    size_t ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);
    char *best=NULL,*proof=NULL,*name_best=NULL;bool conflict=false,ok=true;
    for(size_t i=0;i<ns&&ok;i++){
        const char *s=parts[i],*open=strchr(s,'"');
        if(!open)continue;
        const char *close=strchr(open+1,'"');if(!close||strchr(close+1,'"')||close==open+1)continue;
        char *pre=NULL,*post=NULL;
        ok=speech_attribution(k,s,open,verb,&pre)&&speech_attribution(k,close+1,s+strlen(s),verb,&post);
        if(!ok){free(pre);free(post);break;}
        if(pre&&post&&!np_equal(pre,post)){free(pre);free(post);continue;}
        const char *name=pre?pre:post;
        if(!name){free(pre);free(post);continue;}
        char *utterance=span_clean(open+1,close);if(!utterance){free(pre);free(post);continue;}
        bool match=forward&&np_equal(name,actor_query);
        if(inverse){
            SpanWord x[96],y[96];size_t xn=span_words(utterance_query,x,96),yn=span_words(utterance,y,96);
            match=xn&&xn==yn&&xn<96;
            for(size_t j=0;j<xn&&match;j++)match=span_raw_equal(x+j,y+j);
        }
        if(match){
            const char *value=inverse?name:utterance;
            if(!best){best=chat_dup(value);proof=chat_dup(s);name_best=chat_dup(name);ok=best&&proof&&name_best;}
            else if(!chat_equal(best,value)||!np_equal(name_best,name))conflict=true;
        }
        free(utterance);free(pre);free(post);
    }
    if(ok&&best&&!conflict){ok=evidence_add(e,best,"提示資料（発話主体・引用内容）",proof,"reading-speech-gap-v1");
        if(ok&&proper(name_best)){*focus=chat_dup(name_best);ok=*focus!=NULL;}}
    free(best);free(proof);free(name_best);free(actor_query);free(utterance_query);
    for(size_t i=0;i<ns;i++)free(parts[i]);
    free(parts);return ok;
}
/* Reported speech is an attributed source relation. Recover speaker,
 * recipient and the literal utterance independently of the content's
 * truth. Ordinary quote pairs and typographic double quotes share this
 * path. A question may name the recipient or quote a distinctive
 * contiguous portion of the utterance. */
typedef struct {char *speaker,*recipient;} ReadSpeech;
static void read_speech_free(ReadSpeech*x){free(x->speaker);free(x->recipient);*x=(ReadSpeech){0};}
static bool read_speech_verb(const Knowledge*k,const SpanWord*w,const char*requested){
    static const char *const verbs[]={"say","ask","reply","answer","tell","shout","whisper","exclaim","remark","respond","announce","explain","cry","call"};
    for(size_t i=0;i<sizeof verbs/sizeof *verbs;i++){
        if(!chat_equal(requested,"say")&&!chat_equal(requested,verbs[i]))continue;
        SpanWord base={verbs[i],verbs[i]+strlen(verbs[i]),""};
        if(span_past(k,w,&base)||span_inflected(k,w,&base,LX_THIRD)||span_raw_equal(w,&base))return true;
    }
    return false;
}
static bool read_speech_nominal(const char*s){
    return s&&safe_subject(s)&&!find(s," not ")&&!find(s," never ")&&!find(s," then ")&&!find(s," and ")&&!find(s," to ")&&!find(s," or ");
}
static bool read_speech_roles(const Knowledge*k,const char*a,const char*z,const char*requested,ReadSpeech*out){
    *out=(ReadSpeech){0};
    while(a<z&&(isspace((unsigned char)*a)||strchr(",.;:!?-",*a)))a++;
    while(z>a&&(isspace((unsigned char)z[-1])||strchr(",.;:!?-",z[-1])))z--;
    if(a==z||z-a>260)return true;
    char *text=span(a,z);if(!text)return false;
    SpanWord w[48];size_t n=span_words(text,w,48);bool ok=true;
    if(n<2||n==48||w[0].a!=text||find(text," if ")||find(text," would ")||find(text," might ")||find(text," not ")||find(text," never ")){free(text);return true;}
    for(size_t v=0;v<n&&ok;v++){
        if(!read_speech_verb(k,w+v,requested))continue;
        size_t sa=0,sz=v,ra=n,rz=n;
        if(v){
            while(sz>1&&span_adverb(k,w+sz-1))sz--;
            size_t tail=v+1;while(tail<n&&span_adverb(k,w+tail))tail++;
            if(tail<n){
                if(span_raw_is(w+tail,"to"))ra=tail+1;
                else if(chat_equal(requested,"tell")||chat_equal(requested,"ask"))ra=tail;
                else continue;
                if(ra>=n)continue;
            }
        }else{
            sa=1;sz=n;
            while(sz>sa+1&&span_adverb(k,w+sz-1))sz--;
            for(size_t j=sa+1;j<sz;j++)if(span_raw_is(w+j,"to")){ra=j+1;sz=j;break;}
        }
        if(sz<=sa||sz-sa>8||(ra<rz&&rz-ra>8))continue;
        char *speaker=span(w[sa].a,w[sz-1].z),*recipient=ra<rz?span(w[ra].a,w[rz-1].z):NULL;
        if(!speaker||(ra<rz&&!recipient)){free(speaker);free(recipient);ok=false;break;}
        if(!read_speech_nominal(speaker)||(recipient&&!read_speech_nominal(recipient))){free(speaker);free(recipient);continue;}
        if(out->speaker&&(!np_equal(out->speaker,speaker)||((out->recipient||recipient)&&!np_equal(out->recipient,recipient)))){
            free(speaker);free(recipient);read_speech_free(out);break;
        }
        if(!out->speaker){out->speaker=speaker;out->recipient=recipient;}else{free(speaker);free(recipient);}
    }
    free(text);return ok;
}
static bool read_speech_match(const char*asked,const char*actual){
    if(!asked||!actual)return false;
    if(np_equal(asked,actual))return true;
    SpanWord q[32],w[32];size_t nq=span_words(asked,q,32),nw=span_words(actual,w,32);
    return nq<32&&nw<32&&span_subject_description(q,nq,w,nw);
}
static bool read_quote_fragment(const char*asked,const char*actual){
    SpanWord q[96],w[256];size_t nq=span_words(asked,q,96),nw=span_words(actual,w,256);
    if(!nq||nq==96||nw==256||nq>nw)return false;
    if(nq<3&&nq!=nw)return false;
    for(size_t i=0;i+nq<=nw;i++){
        bool match=true;for(size_t j=0;j<nq;j++)if(!span_raw_equal(q+j,w+i+j))match=false;
        if(match)return true;
    }
    return false;
}
static bool reading_dialogue_quote(const Knowledge*k,const char*body,const char*question,Evidence*e){
    SpanWord q[96];size_t n=span_words(question,q,96);
    if(n<3||n==96)return true;
    bool forward=span_raw_is(q,"what")&&span_raw_is(q+1,"did"),inverse=span_raw_is(q,"who");
    if(!forward&&!inverse)return true;
    char *speaker=NULL,*recipient=NULL,*utterance=NULL,*verb=NULL;
    static const char *const verbs[]={"say","ask","reply","answer","tell","shout","whisper","exclaim","remark","respond","announce","explain","cry","call"};
    if(forward){
        for(size_t v=3;v<n&&!verb;v++)for(size_t j=0;j<sizeof verbs/sizeof *verbs;j++){
            if(!span_raw_is(q+v,verbs[j]))continue;
            size_t a=v+1;if(a<n&&span_raw_is(q+a,"to"))a++;
            else if(a<n&&!chat_equal(verbs[j],"ask")&&!chat_equal(verbs[j],"tell"))continue;
            speaker=span(q[2].a,q[v-1].z);recipient=a<n?span(q[a].a,q[n-1].z):NULL;verb=chat_dup(verbs[j]);break;
        }
    }else{
        for(size_t j=0;j<sizeof verbs/sizeof *verbs;j++){
            SpanWord base={verbs[j],verbs[j]+strlen(verbs[j]),""};
            if(span_past(k,q+1,&base)){if(verb){free(verb);verb=NULL;break;}verb=chat_dup(verbs[j]);}
        }
        if(verb)utterance=span(q[2].a,q[n-1].z);
    }
    if(!verb||(forward&&(!speaker||!read_speech_nominal(speaker)||(recipient&&!read_speech_nominal(recipient))))||(inverse&&!utterance)){
        free(speaker);free(recipient);free(utterance);free(verb);return true;
    }
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts){free(speaker);free(recipient);free(utterance);free(verb);return false;}
    size_t ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    for(size_t i=0;i<ns&&ok;i++){
        const char *s=parts[i];const char *open=strchr(s,'"'),*curly=strstr(s,"“");size_t width=1;
        if(curly&&(!open||curly<open)){open=curly;width=3;}
        if(!open)continue;
        const char *close=width==1?strchr(open+1,'"'):strstr(open+3,"”");
        if(!close||close==open+width||strchr(close+width,'"')||strstr(close+width,"“"))continue;
        ReadSpeech pre={0},post={0};ok=read_speech_roles(k,s,open,verb,&pre)&&read_speech_roles(k,close+width,s+strlen(s),verb,&post);
        if(ok&&pre.speaker&&post.speaker&&!np_equal(pre.speaker,post.speaker)){read_speech_free(&pre);read_speech_free(&post);continue;}
        ReadSpeech *x=pre.speaker?&pre:&post;
        if(ok&&x->speaker){
            char *quoted=span_clean(open+width,close);
            if(quoted){
                bool match=forward?read_speech_match(speaker,x->speaker)&&(!recipient||read_speech_match(recipient,x->recipient)):
                    !pronoun(x->speaker)&&read_quote_fragment(utterance,quoted);
                if(match){
                    const char *value=forward?quoted:x->speaker;
                    if(e->n>=CHAT_EVIDENCE_MAX)limited=true;
                    else ok=evidence_add(e,value,"提示資料（発話主体・受け手・引用内容）",s,"reading-dialogue-quote-v1");
                }
                free(quoted);
            }
        }
        read_speech_free(&pre);read_speech_free(&post);
    }
    for(size_t i=0;i<ns;i++)free(parts[i]);
    free(parts);free(speaker);free(recipient);free(utterance);free(verb);
    if(limited)evidence_free(e);
    return ok;
}
/* Narrative protagonist is a discourse coordinate, not an arbitrary
 * capitalized token. Require an explicit finite-action subject in
 * independent clauses and an unambiguous dominant repeated actor.
 * No inference from a lone mention or an equally prominent actor. */
static bool narrative_actor(const Knowledge *k,const char *body,const char *question,Evidence *e,char **focus,bool *handled){
    *handled=false;char *q=chat_trim(question);if(!q)return false;finish(q);
    static const char *const forms[]={"who is the story about","who was the story about","who is the passage about","who is the main character","who was the main character","who is the main character of the story","who is the main character in the story","who is this story about","who was this story about","who is this passage about","who is the main person in the story"};
    for(size_t j=0;j<sizeof forms/sizeof *forms;j++)if(chat_equal(q,forms[j]))*handled=true;
    free(q);if(!*handled)return true;
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    typedef struct {char *name;size_t count,explicit_count;} Actor;
    Actor a[64]={0};size_t n=0,ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS),prior=SIZE_MAX;bool ok=true,limited=false;ChatBuf proof={0};
    for(size_t j=0;j<ns&&ok;j++){
        const char *s=parts[j];if(!safe_clause(s)){prior=SIZE_MAX;continue;}
        SpanWord w[256];size_t nw=span_words(s,w,256);if(nw<2||nw==256||w[0].a!=s){prior=SIZE_MAX;continue;}
        size_t i=0,slot=SIZE_MAX;bool explicit_name=false;
        if((span_raw_is(w,"he")||span_raw_is(w,"she"))&&prior<n){
            if(span_finite_action(k,w+1,true)||span_finite_action(k,w+1,false)){slot=prior;i=1;}
        }else{
            bool common=span_article(w);
            if(common){
                for(size_t j2=2;j2<nw&&j2<6;j2++){
                    if(!span_finite_action(k,w+j2,true)&&!span_finite_action(k,w+j2,false)&&!span_raw_is(w+j2,"is")&&!span_raw_is(w+j2,"was"))continue;
                    char *head=span(w[j2-1].a,w[j2-1].z);if(!head){ok=false;break;}
                    LexSenses person={0},animal={0};
                    bool animate=(lexicon_narrow(k->lexicon,head,"person",&person)&&person.n&&!person.limited)||(lexicon_narrow(k->lexicon,head,"animal",&animal)&&animal.n&&!animal.limited);
                    free(head);if(animate){i=j2;break;}
                }
            }else while(i<nw&&i<5&&isupper((unsigned char)*w[i].a)&&!span_stop(w[i].stem))i++;
            if(!ok)break;
            if(!i||i==nw||i>=6||(!span_finite_action(k,w+i,true)&&!span_finite_action(k,w+i,false)&&!span_raw_is(w+i,"is")&&!span_raw_is(w+i,"was"))){prior=SIZE_MAX;continue;}
            char *name=span(s,w[i-1].z);if(!name){ok=false;break;}
            if((!proper(name)&&!common)||!safe_subject(name)||strchr(name,'\'')||strchr(name,'-')){free(name);prior=SIZE_MAX;continue;}
            slot=0;while(slot<n&&!(common?np_equal(name,a[slot].name):chat_equal(name,a[slot].name)))slot++;
            if(common&&slot<n&&!at(name,"the ")){limited=true;free(name);prior=SIZE_MAX;continue;}
            if(slot==n){if(n==64){limited=true;free(name);prior=SIZE_MAX;continue;}a[n++]=(Actor){name,0,0};}else free(name);
            explicit_name=true;
        }
        if(slot==SIZE_MAX){prior=SIZE_MAX;continue;}
        a[slot].count++;if(explicit_name)a[slot].explicit_count++;
        prior=slot;
        /* A newly mentioned proper name may be an alternative
         * antecedent. The next pronoun is no longer bound by adjacency. */
        for(size_t k2=i+1;k2<nw&&prior!=SIZE_MAX;k2++){
            if(isupper((unsigned char)*w[k2].a)&&!span_raw_is(w+k2,a[slot].name)){prior=SIZE_MAX;break;}
            char *word=span(w[k2].a,w[k2].z);if(!word){ok=false;break;}
            LexSenses person={0};bool lexical=lexicon_narrow(k->lexicon,word,"person",&person);free(word);
            if(!lexical||person.limited||person.n)prior=SIZE_MAX;
        }
        if(proof.n+strlen(s)+1>CHAT_TEXT_MAX)limited=true;
        if(!limited){if(proof.n)ok=cb_add(&proof,"\n");if(ok)ok=cb_add(&proof,s);}
    }
    size_t best=0,second=0,selected=0;
    for(size_t j=0;j<n;j++)if(a[j].count>best){second=best;best=a[j].count;selected=j;}else if(a[j].count>second)second=a[j].count;
    if(ok&&!limited&&best>=2&&best>=2*second&&(a[selected].explicit_count>=2||(!second&&best>=3))){
        ok=evidence_add(e,a[selected].name,"提示資料（反復する明示主体）",proof.s,"reading-narrative-actor-v1");
        if(ok){*focus=chat_dup(a[selected].name);ok=*focus!=NULL;}
    }
    free(proof.s);for(size_t j=0;j<n;j++)free(a[j].name);
    for(size_t j=0;j<ns;j++)free(parts[j]);
    free(parts);return ok;
}
static bool read_role_actor_match(const SpanWord*q,size_t nq,const SpanWord*w,size_t nw);
static bool read_actor_scope_compatible(const SpanWord*q,size_t nq,const SpanWord*w,size_t nw);
bool reading_span_query(const Knowledge *k,const char *body,const char *question,Evidence *e,char **focus){
    *focus=NULL;
    if(!body||!question||strlen(question)>CHAT_QUERY_MAX||!chat_is_english(question))return true;
    bool narrative=false;
    if(!narrative_actor(k,body,question,e,focus,&narrative))return false;
    if(narrative)return true;
    if(!reading_speech_gap(k,body,question,e,focus))return false;
    if(e->n)return true;
    if(!reading_object_gap(k,body,question,e,focus))return false;
    if(e->n)return true;
    enum { SP_CAUSE,SP_TIME,SP_PLACE,SP_COUNT,SP_OBJECT,SP_PERSON,SP_DESC,SP_ACTION } kind;
    if(at(question,"why "))kind=SP_CAUSE;
    else if(at(question,"when "))kind=SP_TIME;
    else if(at(question,"where "))kind=SP_PLACE;
    else if(at(question,"how many "))kind=SP_COUNT;
    else if((at(question,"what did ")||at(question,"what does ")||at(question,"what do "))&&(ends(question," do?")||ends(question," do")))kind=SP_ACTION;
    else if(at(question,"what did ")||at(question,"what does ")||at(question,"what do ")||at(question,"who did ")||at(question,"who does "))kind=SP_OBJECT;
    else if(at(question,"who ")&&!at(question,"who is ")&&!at(question,"who was "))kind=SP_PERSON;
    else if(at(question,"what is ")||at(question,"what was ")||at(question,"what are ")||at(question,"what were ")||at(question,"who is ")||at(question,"who was "))kind=SP_DESC;
    else return true;
    SpanWord q[96];size_t nq=span_words(question,q,96);
    if(nq<3||nq==96)return true;
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);char *best=NULL,*proof=NULL;bool conflict=false,ok=true;
    for(size_t j=0;j<ns&&ok;j++){
        const char *s=parts[j];bool negative=find(s," not ")||find(s," never ")||at(s,"not ");
        if(!safe_clause(s)||negative)continue;
        SpanWord w[256];size_t nw=span_words(s,w,256);if(nw==256)continue;
        for(size_t i=0;i<nw&&ok;i++){
            const char *a=NULL,*z=NULL;size_t anchors=0;
            if(kind==SP_CAUSE){
                if(i>0&&(at(w[i].a,"because ")||at(w[i].a,"due to "))){
                    if(!span_all(q,nq,w,nw,i,&anchors))continue;
                    a=w[i].a+(at(w[i].a,"because ")?8:7);z=s+strlen(s);
                }
                else if(i==0&&at(w[i].a,"because ")){
                    const char *comma=strchr(s,',');if(!comma)continue;
                    size_t k=0;while(k<nw&&w[k].a<comma)k++;
                    if(k<nw&&span_all(q,nq,w+k,nw-k,nw-k,&anchors)){a=s+8;z=comma;}
                }
            }else if(kind==SP_COUNT){
                size_t n=0;const char *tail=NULL;char *quantity=NULL;
                if(!quantity_prefix(w[i].a,&n,&tail,&quantity)){free(quantity);continue;}
                /* The measured noun must follow the value and be the
                 * explicitly requested kind. The other coordinates still
                 * have to align elsewhere in the same source clause. */
                bool unit=i+1<nw&&nq>2&&span_eq(q+2,w+i+1);
                if(unit&&span_all(q,nq,w,nw,nw,&anchors)){a=w[i].a;z=a+strlen(quantity);}
                free(quantity);
            }else if(kind==SP_TIME||kind==SP_PLACE){
                ReadKind type=RD_STATE;size_t width=0;
                const char *v=adjunct(w[i].a,&type,&width);
                if(v&&((kind==SP_TIME&&type==RD_TIME)||(kind==SP_PLACE&&type==RD_PLACE))&&span_all(q,nq,w,nw,i,&anchors)){
                    a=v;z=s+strlen(s);
                    for(const char *p=a;*p;p++)if(*p==','||*p==';'||at(p," because ")||at(p," after ")||at(p," before ")||at(p," and ")){z=p;break;}
                    if(kind==SP_PLACE&&(!width||at(a,"a time ")||at(a,"the time ")))a=NULL;
                    if(kind==SP_TIME&&!time_value(a)&&!width)a=NULL;
                }
            }else if(kind==SP_PERSON&&i>0&&nq>1&&span_eq(q+1,w+i)&&span_all(q,nq,w,nw,nw,&anchors)){
                a=s;z=w[i].a;
                if(z-a>150||memchr(a,',',(size_t)(z-a))||find(s," and ")||pronoun(w[0].stem)||
                   at(a,"after ")||at(a,"before ")||at(a,"while ")||at(a,"because ")||at(a,"when ")||at(a,"as ")||at(a,"in ")||at(a,"on ")||at(a,"at ")||at(a,"with ")||at(a,"during ")||
                   span_stop(w[i-1].stem)||!strcmp(w[i-1].stem,"been")||!strcmp(w[i-1].stem,"being"))a=NULL;
                /* The candidate subject must end before a finite
                   predicate, never inside an auxiliary chain.
                   A passive patient cannot be returned as its agent. */
                for(size_t h=0;h<i&&a;h++)if(span_raw_is(w+h,"is")||span_raw_is(w+h,"are")||span_raw_is(w+h,"was")||span_raw_is(w+h,"were")||
                    span_raw_is(w+h,"be")||span_raw_is(w+h,"been")||span_raw_is(w+h,"being"))a=NULL;
            }else if(kind==SP_ACTION&&i>0&&nq>3&&span_subject_description(q+2,nq-3,w,i)){
                bool past=at(question,"what did ");
                if(!span_finite_action(k,w+i,past)||find(s," planned to ")||find(s," hoped to ")||find(s," tried to ")||find(s," intended to ")||find(s," wanted to "))continue;
                a=w[i].a;z=s+strlen(s);
                for(const char *x=a;*x;x++)if(*x==';'||at(x," because ")){z=x;break;}
            }else if(kind==SP_DESC&&i>0&&(at(w[i].a,"is ")||at(w[i].a,"are ")||at(w[i].a,"was ")||at(w[i].a,"were "))&&(span_all(q,nq,w,nw,i,&anchors)||span_subject_description(q+2,nq-2,w,i))){
                bool past=at(question,"what was ")||at(question,"what were ")||at(question,"who was ");
                if(past!=(at(w[i].a,"was ")||at(w[i].a,"were ")))continue;
                if(i+1<nw){a=w[i+1].a;z=s+strlen(s);for(const char *x=a;*x;x++)if(*x==';'||at(x," because ")||at(x," but ")){z=x;break;}}
            }else if(kind==SP_OBJECT&&i>0&&span_eq(q+nq-1,w+i)&&(span_all(q,nq,w,nw,i+1,&anchors)||(nq>3&&span_subject_description(q+2,nq-3,w,i)))&&
                     (nq<=3||read_actor_scope_compatible(q+2,nq-3,w,i))){
                /* Final question predicate aligned to the source verb;
                 * the answer is the following explicit noun phrase. */
                if(i+1<nw){
                    a=w[i+1].a;z=s+strlen(s);
                    for(const char *p=a;*p;p++)if(*p==','||*p==';'||at(p," because ")||at(p," while ")||at(p," when ")||at(p," after ")||at(p," before ")){z=p;break;}
                    if(at(a,"it")&&span_boundary(a+2))a=NULL;
                    else if(at(a,"them")&&span_boundary(a+4))a=NULL;
                    else if(at(a,"him")&&span_boundary(a+3))a=NULL;
                    else if(at(a,"her")&&span_boundary(a+3))a=NULL;
                }
            }
            if(!a||!z||z<=a||z-a>300)continue;
            char *candidate=span_clean(a,z);if(!candidate)continue;
            if(!best){best=candidate;proof=chat_dup(s);ok=proof!=NULL;}
            else{if(!chat_equal(best,candidate))conflict=true;free(candidate);}
        }
    }
    if(ok&&best&&!conflict){
        ok=evidence_add(e,best,"提示資料（質問型と直接対応する範囲）",proof,"reading-aligned-span-v1");
        if(ok&&kind==SP_PERSON&&proper(best)&&safe_subject(best)){*focus=chat_dup(best);ok=*focus!=NULL;}
        if(ok&&(kind==SP_DESC||kind==SP_ACTION)){
            size_t end=kind==SP_ACTION?nq-1:nq;
            char *subject=span(q[2].a,q[end-1].z);
            if(subject&&proper(subject)&&safe_subject(subject)){*focus=subject;subject=NULL;}
            free(subject);
        }
    }
    free(best);free(proof);for(size_t j=0;j<ns;j++)free(parts[j]);
    free(parts);return ok;
}
/* Project only explicitly asserted grammatical constituents. A
 * conjunction is not a bag of tokens: each projected event must have
 * an independently identifiable finite predicate and an explicit or
 * grammatically shared subject. Quoted, conditional, subordinate and
 * negated scopes are excluded rather than promoted to assertions. */
static bool projection_scope(const char *s){
    static const char *const barred[]={" or "," not "," never ","n't"," thought "," thinks "," believed "," believes "," imagined "," hoped "," wanted "," planned "," tried "," wished "," intended "," seemed "," appeared "," heard "," reported "," learned "," knew "," knows "," wondered "," asked "," that "," because "," before "," after "," while "," when "," until "," as if "," instead "," rather than "};
    if(!safe_clause(s)||strpbrk(s,";:()"))return false;
    for(size_t i=0;i<sizeof barred/sizeof *barred;i++)if(find(s,barred[i]))return false;
    return true;
}
static bool projection_finite(const Knowledge *k,const SpanWord*w,bool shared){
    if(span_raw_is(w,"was")||span_raw_is(w,"were")||span_raw_is(w,"is")||span_raw_is(w,"are")||span_raw_is(w,"had")||span_raw_is(w,"has"))return true;
    char*word=span(w->a,w->z);if(!word)return false;
    LexVerbs v={0};bool ok=lexical_verbs(k,word,&v);free(word);
    if(ok)for(size_t i=0;i<v.count;i++)if(v.candidates[i].known&&(v.candidates[i].forms&(LX_PAST|LX_THIRD|(!shared?LX_BASE:0))))return true;
    return false;
}
static char *projection_actor(const Knowledge*k,const char*s){
    SpanWord w[96];size_t n=span_words(s,w,96);
    if(n<2||n==96||w[0].a!=s||pronoun(w[0].stem))return NULL;
    for(size_t i=1;i<n&&i<9;i++){
        if(!projection_finite(k,w+i,false))continue;
        char *a=span(s,w[i-1].z);if(!a)return NULL;
        bool allowed=safe_subject(a)&&(proper(a)||span_article(w));
        if(allowed)return a;
        free(a);
    }
    return NULL;
}
static bool projection_candidate(const Knowledge*k,const char*clause,const char*source,const char*q,bool polar,Evidence*ev,char**focus){
    Evidence local={0};char *actor=NULL;bool ok=true;
    if(polar)ok=reading_polar_exact(k,clause,q,&local);
    else ok=reading_object_gap(k,clause,q,&local,&actor);
    for(size_t i=0;i<local.n&&ok;i++)ok=evidence_add(ev,local.e[i].value,"提示資料（明示節の文法的射影）",source,"reading-clause-projection-v1");
    if(ok&&local.n&&actor&&!*focus){*focus=actor;actor=NULL;}
    free(actor);evidence_free(&local);return ok;
}
bool reading_clause_projection(const Knowledge*k,const char*body,const char*q,Evidence*e,char**focus,bool polar){
    *focus=NULL;
    if(!body||!q||!chat_is_english(q))return true;
    if(polar){if(!at(q,"did ")&&!at(q,"does ")&&!at(q,"do ")&&!at(q,"is ")&&!at(q,"are ")&&!at(q,"was ")&&!at(q,"were ")&&!at(q,"has ")&&!at(q,"have "))return true;}
    else if(!at(q,"what ")&&!at(q,"which ")&&!at(q,"who "))return true;
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof *parts);if(!parts)return false;
    size_t n=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true;
    for(size_t i=0;i<n&&ok;i++){
        const char*s=parts[i];if(!projection_scope(s))continue;
        /* A single conjunction between finite clauses. A list of
         * objects is not a conjunction of propositions. */
        const char *split=find(s," and ");size_t width=5;
        const char *but=find(s," but ");if(but&&(!split||but<split)){split=but;width=5;}
        if(split&&!find(split+width," and ")&&!find(split+width," but ")){
            const char *end=split;while(end>s&&(isspace((unsigned char)end[-1])||end[-1]==','))end--;
            char *left=span(s,end),*right=chat_trim(split+width);
            if(!left||!right){free(left);free(right);ok=false;break;}
            char *actor=projection_actor(k,left),*other=projection_actor(k,right);
            SpanWord w[96];size_t nw=span_words(right,w,96);
            if(actor&&nw>=2&&nw<96&&w[0].a==right){
                if(other){
                    ok=projection_candidate(k,left,s,q,polar,e,focus)&&projection_candidate(k,right,s,q,polar,e,focus);
                }else if(projection_finite(k,w,true)){
                    ChatBuf b={0};ok=cb_fmt(&b,"%s %s",actor,right);
                    if(ok){char*verified=projection_actor(k,b.s);if(verified)ok=projection_candidate(k,left,s,q,polar,e,focus)&&projection_candidate(k,b.s,s,q,polar,e,focus);free(verified);}
                    free(b.s);
                }
            }
            free(actor);free(other);free(left);free(right);
        }
        /* Nonrestrictive subject-relative clauses have an exact,
         * delimited antecedent. Keep main and relative assertions
         * independent and never extract a clause from reported speech. */
        const char *comma=strchr(s,',');
        if(comma&&ok){
            const char*rel=comma+1;while(isspace((unsigned char)*rel))rel++;
            size_t skip=at(rel,"who ")?4:at(rel,"which ")?6:0;
            const char *close=skip?strchr(rel+skip,','):NULL;
            if(close&&!strchr(close+1,',')&&!split){
                char *ante=span(s,comma);
                if(!ante){ok=false;break;}
                if(safe_subject(ante)&&!pronoun(ante)&&(proper(ante)||article(ante)!=ante)){
                    ChatBuf r={0},m={0};
                    ok=cb_fmt(&r,"%s %.*s",ante,(int)(close-rel-skip),rel+skip)&&cb_fmt(&m,"%s%s",ante,close+1);
                    if(ok){char *ra=projection_actor(k,r.s),*ma=projection_actor(k,m.s);
                        if(ra&&ma&&np_equal(ra,ante)&&np_equal(ma,ante))
                            ok=projection_candidate(k,r.s,s,q,polar,e,focus)&&projection_candidate(k,m.s,s,q,polar,e,focus);
                        free(ra);free(ma);}
                    free(r.s);free(m.s);
                }
                free(ante);
            }
        }
    }
    for(size_t i=0;i<n;i++)free(parts[i]);
    free(parts);
    return ok;
}
/* A question is a selected role in a proposition, not a requirement that
 * the entire sentence have a fixed surface form. Preserve the original
 * sentence as evidence while projecting independent clauses and explicit
 * temporal/locative adjuncts. Do not promote a reported, hypothetical,
 * negated or subordinate proposition to an asserted event. */
static bool read_clause_boundary(const char *a,const char *b){
    for(;a<b;a++)if(*a==';'||*a==','||*a==':'||*a=='('||*a==')')return true;
    return false;
}
static bool read_aux_do(const SpanWord *w){
    return span_raw_is(w,"did")||span_raw_is(w,"does")||span_raw_is(w,"do");
}
static bool read_aux_be(const SpanWord *w){
    return span_raw_is(w,"was")||span_raw_is(w,"were")||span_raw_is(w,"is")||span_raw_is(w,"are");
}
static bool read_word_equal(const SpanWord *a,const SpanWord *b){
    return span_raw_equal(a,b)||span_eq(a,b);
}
static bool read_aligned_tail(const SpanWord *q,size_t nq,const SpanWord *w,size_t nw){
    if(nq>nw)return false;
    for(size_t i=0;i<nq;i++)if(!read_word_equal(q+i,w+i))return false;
    return true;
}
/* Recognize the head and complement of a finite clause. An explicitly
 * requested subject must match the entire nominal coordinate, not just
 * an overlapping word. A subject question may omit the object, but the
 * verb remains a finite predicate and its stated arguments must align. */
static bool read_duration_unit(const SpanWord *w);
static char *read_calendar_part(char *value,const SpanWord *kind){
    if(!value)return NULL;
    SpanWord t[96];size_t n=span_words(value,t,96),hit=SIZE_MAX;
    for(size_t i=0;i<n;i++){
        size_t len=(size_t)(t[i].z-t[i].a);bool yes=false;
        if(span_raw_is(kind,"year"))yes=len==4&&strspn(t[i].stem,"0123456789")==4;
        if(span_raw_is(kind,"month")){
            const char *month[]={"january","february","march","april","may","june","july","august","september","october","november","december"};
            for(size_t j=0;j<sizeof month/sizeof *month;j++)if(span_raw_is(t+i,month[j]))yes=true;
        }
        if(span_raw_is(kind,"day")){
            const char *day[]={"monday","tuesday","wednesday","thursday","friday","saturday","sunday"};
            for(size_t j=0;j<sizeof day/sizeof *day;j++)if(span_raw_is(t+i,day[j]))yes=true;
        }
        if(yes){if(hit!=SIZE_MAX){free(value);return NULL;}hit=i;}
    }
    char *part=hit!=SIZE_MAX?span(t[hit].a,t[hit].z):NULL;free(value);return part;
}
static bool read_role_clause(const Knowledge *k,const char *s,const char *question,char **answer){
    *answer=NULL;
    if(!safe_clause(s)||find(s," not ")||find(s," never ")||find(s,"n't")||
       at(s,"if ")||at(s,"unless ")||at(s,"when ")||at(s,"while ")||
       at(s,"although ")||find(s," planned to ")||find(s," tried to ")||
       find(s," hoped to ")||find(s," wanted to ")||find(s," intended to "))return true;
    SpanWord q[96],w[256];size_t nq=span_words(question,q,96),nw=span_words(s,w,256);
    if(nq<2||nq==96||nw<2||nw==256)return true;
    if(w[0].a!=s)return true;
    bool who=span_raw_is(q,"who"),what=span_raw_is(q,"what");
    bool when=span_raw_is(q,"when"),where=span_raw_is(q,"where");
    bool duration=nq>=5&&span_raw_is(q,"how")&&span_raw_is(q+1,"long");
    bool calendar=nq>=5&&(what||span_raw_is(q,"which"))&&(span_raw_is(q+1,"year")||span_raw_is(q+1,"month")||span_raw_is(q+1,"day"));
    if(calendar){when=true;what=false;}
    size_t aux=duration||calendar?2:1;
    bool query_do=nq>=aux+3&&read_aux_do(q+aux);
    bool query_be=nq>=aux+2&&read_aux_be(q+aux);
    if(!who&&!what&&!when&&!where&&!duration)return true;
    /* Move a source's initial explicitly bounded adjunct aside; its role
       remains available for the answer, and it is never a subject. */
    size_t start=0,leading_end=0;
    ReadKind lead_type=RD_STATE;size_t lead_width=0;
    const char *lead=adjunct(s,&lead_type,&lead_width);
    if(lead&&strchr(s,',')){
        const char *comma=strchr(s,',');
        while(start<nw&&w[start].a<comma)start++;
        if(start==nw||start<1)return true;
        leading_end=start;
    }else{
        lead=NULL;
        if(at(s,"then ")||at(s,"later ")||at(s,"finally ")||
           at(s,"subsequently ")||at(s,"afterwards "))start=1;
    }
    if(start>=nw-1)return true;
    /* WHO/WHAT subject gap with a complete finite verb and any explicit
       following arguments. This also supports intransitive predicates. */
    if((who||what)&&!query_do&&!query_be&&
       (span_finite_action(k,q+1,true)||span_finite_action(k,q+1,false))){
        for(size_t v=start+1;v<nw;v++){
            if(!span_finite_action(k,w+v,true)&&!span_finite_action(k,w+v,false))continue;
            if(!span_raw_equal(q+1,w+v)&&!span_past(k,w+v,q+1)&&!span_past(k,q+1,w+v)&&!span_eq(q+1,w+v))continue;
            if(!read_aligned_tail(q+2,nq-2,w+v+1,nw-v-1))continue;
            size_t end=v;while(end>start+1&&span_adverb(k,w+end-1))end--;
            if(read_clause_boundary(w[start].a,w[end-1].z))continue;
            char *subject=span(w[start].a,w[end-1].z);
            if(!subject)return false;
            bool safe=safe_subject(subject)&&!pronoun(subject)&&!at(subject,"there ")&&!at(subject,"after ")&&!at(subject,"before ");
            if(safe&&who){
                /* Nominal persons/groups may be common nouns as well as names. */
                char *head=span(w[end-1].a,w[end-1].z);
                LexSenses people={0};
                safe=proper(subject)||(head&&lexicon_narrow(k->lexicon,head,"person",&people)&&people.n&&!people.limited);
                free(head);
            }
            if(safe){*answer=subject;return true;}
            free(subject);
        }
        return true;
    }
    /* Copular inversion has two possible nominal roles. Only adopt the
       inverse if the question's complete complement matches the source. */
    if((who||what)&&query_be){
        for(size_t v=start+1;v+1<nw;v++)if(span_raw_equal(w+v,q+1)&&
            span_subject_description(q+2,nq-2,w+v+1,nw-v-1)){
            char *a=span(w[start].a,w[v-1].z);if(!a)return false;
            if(safe_subject(a)&&!pronoun(a)&&(!who||proper(a))){*answer=a;return true;}
            free(a);
        }
    }
    if(!when&&!where&&!duration)return true;
    /* WHERE/WHEN with auxiliary inversion, including passive forms.
       Identify the exact nominal subject first, then match the predicate
       and the explicit complements before finding a typed adjunct. */
    if(!query_do&&!query_be)return true;
    for(size_t v=start+1;v<nw;v++){
        size_t se=v;while(se>start+1&&span_adverb(k,w+se-1))se--;
        if(read_clause_boundary(w[start].a,w[se-1].z))continue;
        char *subject=span(w[start].a,w[se-1].z);
        if(!subject)return false;
        bool safe=safe_subject(subject)&&!pronoun(subject);free(subject);if(!safe)continue;
        size_t subj=aux+1,qi=SIZE_MAX;
        /* Enumerate the question's complete nominal coordinate.
           The source may carry additional explicit modifiers. */
        for(size_t split=subj+1;split<=nq;split++){
            if(query_do&&(split==nq||!span_finite_action(k,q+split,false)))continue;
            if(!span_subject_description(q+subj,split-subj,w+start,se-start))continue;
            if(qi!=SIZE_MAX){qi=SIZE_MAX;break;}qi=split;
        }
        if(qi==SIZE_MAX)continue;
        size_t pi=v;
        if(query_do){
            if(qi>=nq||!span_finite_action(k,q+qi,false))continue;
            bool past=span_raw_is(q+aux,"did");
            if(past?!span_past(k,w+v,q+qi):!span_eq(w+v,q+qi))continue;
            pi++;qi++;
        }else{
            bool past=span_raw_is(q+aux,"was")||span_raw_is(q+aux,"were");
            if(!read_aux_be(w+v)||past!=(span_raw_is(w+v,"was")||span_raw_is(w+v,"were")))continue;
            pi++;
        }
        if(!read_aligned_tail(q+qi,nq-qi,w+pi,nw-pi))continue;
        pi+=nq-qi;
        if(duration){
            for(size_t i=pi;i+2<nw;i++)if(span_raw_is(w+i,"for")){
                size_t count=0;const char *rest=NULL;char *amount=NULL;
                if(quantity_prefix(w[i+1].a,&count,&rest,&amount)&&rest){
                    size_t j=i+2;while(j<nw&&w[j].a<rest)j++;
                    if(j<nw&&read_duration_unit(w+j)&&!read_clause_boundary(w[i].a,w[j].z))
                        *answer=span(w[i+1].a,w[j].z);
                }
                free(amount);if(*answer)return true;
            }
            continue;
        }
        ReadKind desired=when?RD_TIME:RD_PLACE;
        if(lead&&leading_end&&lead_type==desired){
            *answer=span_clean(lead,strchr(s,','));if(calendar)*answer=read_calendar_part(*answer,q+1);if(*answer)return true;
        }
        for(size_t i=pi;i<nw;i++){
            ReadKind type=RD_STATE;size_t width=0;
            const char *a=adjunct(w[i].a,&type,&width);
            if(!a&&where&&(span_raw_is(w+i,"to")||span_raw_is(w+i,"into")||span_raw_is(w+i,"onto"))&&i+1<nw){
                a=w[i+1].a;type=RD_PLACE;width=(size_t)(a-w[i].a);
                /* An infinitive is a purpose, not a place. */
                if(span_finite_action(k,w+i+1,false))a=NULL;
            }
            if(!a||type!=desired||(where&&!width))continue;
            const char *z=s+strlen(s);
            for(const char *p=a;*p;p++)if(*p==','||*p==';'||at(p," because ")||at(p," while ")||at(p," and ")||at(p," but ")||at(p," after ")||at(p," before ")){z=p;break;}
            /* A second explicit adjunct belongs to its own role. */
            for(size_t j=i+1;j<nw&&w[j].a<z;j++){
                ReadKind t=RD_STATE;size_t ww=0;
                if(w[j].a>a&&adjunct(w[j].a,&t,&ww)&&ww&&t!=desired){z=w[j].a;break;}
            }
            if(z<=a||z-a>200)continue;
            *answer=span_clean(a,z);if(calendar)*answer=read_calendar_part(*answer,q+1);if(*answer)return true;
        }
    }
    return true;
}
/* Project only explicit independent clauses. Keep the full source in the
 * resulting evidence (including punctuation and the clause's neighbors).
 * If two projected clauses yield different answers, both go to the
 * existing decision core; no arbitrary first-match or majority adoption. */
static bool read_attribute_query(const Knowledge *k,const char *body,const char *question,Evidence *e);
static bool read_projected_candidate(const Knowledge *k,const char *clause,const char *source,const char *q,Evidence *out,bool polar){
    if(!*clause||!safe_clause(clause))return true;
    Evidence local={0};char *focus=NULL,*answer=NULL;bool ok=true;
    if(polar)ok=reading_polar_exact(k,clause,q,&local);
    else{
        ok=read_role_clause(k,clause,q,&answer);
        if(ok&&answer)ok=evidence_add(&local,answer,"提示資料（明示された役割）",source,"reading-role-clause-v1");
        else if(ok){ok=read_attribute_query(k,clause,q,&local);if(ok&&!local.n)ok=reading_span_query(k,clause,q,&local,&focus);}
    }
    for(size_t j=0;j<local.n&&ok;j++){
        if(out->n>=CHAT_EVIDENCE_MAX)break;
        ok=evidence_add(out,local.e[j].value,"提示資料（独立節と質問の役割対応）",source,"reading-projected-clause-v1");
    }
    free(answer);free(focus);evidence_free(&local);return ok;
}
typedef enum { RPROP_NONE,RPROP_COLOR,RPROP_AGE,RPROP_NAME,RPROP_JOB } RoleProperty;
static RoleProperty read_property_word(const SpanWord *w){
    if(span_raw_is(w,"color")||span_raw_is(w,"colour"))return RPROP_COLOR;
    if(span_raw_is(w,"age"))return RPROP_AGE;
    if(span_raw_is(w,"name"))return RPROP_NAME;
    if(span_raw_is(w,"job")||span_raw_is(w,"occupation")||span_raw_is(w,"profession"))return RPROP_JOB;
    return RPROP_NONE;
}
static bool read_color(const SpanWord *w){
    const char *const names[]={"black","white","red","orange","yellow","green","blue","purple","violet","pink","brown","grey","gray","gold","silver","beige","turquoise","cyan","magenta","maroon","navy","cream","tan","olive"};
    for(size_t j=0;j<sizeof names/sizeof *names;j++)if(span_raw_is(w,names[j]))return true;
    return false;
}
static bool read_duration_unit(const SpanWord *w){
    static const char *const units[]={"second","minute","hour","day","week","month","year","decade","century","centurie"};
    for(size_t j=0;j<sizeof units/sizeof *units;j++)if(!strcmp(w->stem,units[j]))return true;
    return false;
}
static char *read_owner(const SpanWord *q,size_t a,size_t z,bool possessive){
    if(a>=z)return NULL;
    char *s=span(q[a].a,q[z-1].z);if(!s)return NULL;
    if(possessive){
        size_t n=strlen(s);
        if(n>2&&!strcmp(s+n-2,"'s"))s[n-2]=0;
        else{free(s);return NULL;}
    }
    return s;
}
/* A nominal modifier is a local source observation. It is not a global
 * identity rule (e.g. not every bicycle is red). A possessive question
 * and an attributive question request the same explicit property. */
static bool read_attribute_query(const Knowledge *k,const char *body,const char *question,Evidence *e){
    SpanWord q[96];size_t nq=span_words(question,q,96);
    RoleProperty kind=RPROP_NONE;char *owner=NULL;
    if(nq>=4&&span_raw_is(q,"what")&&read_aux_be(q+2)){
        kind=read_property_word(q+1);if(kind)owner=read_owner(q,3,nq,false);
    }else if(nq>=6&&span_raw_is(q,"what")&&read_aux_be(q+1)&&span_raw_is(q+2,"the")&&span_raw_is(q+4,"of")){
        kind=read_property_word(q+3);if(kind)owner=read_owner(q,5,nq,false);
    }else if(nq>=4&&span_raw_is(q,"what")&&read_aux_be(q+1)){
        kind=read_property_word(q+nq-1);
        if(kind)owner=read_owner(q,2,nq-1,true);
    }else if(nq>=4&&span_raw_is(q,"how")&&span_raw_is(q+1,"old")&&read_aux_be(q+2)){
        kind=RPROP_AGE;owner=read_owner(q,3,nq,false);
    }
    if(!kind||!owner){free(owner);return true;}
    SpanWord nom[96];size_t nn=span_words(owner,nom,96);
    size_t na=nn&&span_article(nom)?1:0;
    if(nn<=na||nn==96||pronoun(nom[na].stem)){free(owner);return true;}
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts){free(owner);return false;}
    size_t total=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    for(size_t j=0;j<total&&ok;j++){
        const char *s=parts[j];if(!safe_clause(s)||find(s," not ")||find(s," never ")||find(s,"n't"))continue;
        SpanWord w[256];size_t nw=span_words(s,w,256);
        for(size_t i=0;i<nw&&ok;i++){
            size_t count=nn-na;
            if(i+count>nw||!span_subject(nom+na,count,w+i,count))continue;
            size_t end=i+count;char *candidate=NULL;
            if(end<nw&&!read_clause_boundary(w[end-1].z,w[end].a)&&!span_preposition(w+end)&&
               !read_aux_be(w+end)&&!span_raw_is(w+end,"named")&&!span_raw_is(w+end,"called")){
                char *tail=span(w[end].a,w[end].z);if(!tail){ok=false;break;}
                LexSenses noun={0};
                bool continuation=lexicon_senses(k->lexicon,tail,LEX_EN,LEX_NOUN,&noun)&&noun.n&&
                    ((!span_finite_action(k,w+end,true)&&!span_finite_action(k,w+end,false))||
                     (end+1<nw&&(read_aux_be(w+end+1)||span_finite_action(k,w+end+1,true)||span_finite_action(k,w+end+1,false))));
                free(tail);if(continuation)continue;
            }
            /* Attributive colour/age immediately before the requested
               noun phrase, with the adjective itself as the answer. */
            if(kind==RPROP_COLOR&&i>0&&read_color(w+i-1)){
                size_t a=i-1;
                if(a>0&&(span_raw_is(w+a-1,"dark")||span_raw_is(w+a-1,"light")||span_raw_is(w+a-1,"pale")||span_raw_is(w+a-1,"bright")))a--;
                if(!read_clause_boundary(w[a].a,w[i].a))candidate=span(w[a].a,w[i-1].z);
            }
            if(kind==RPROP_AGE&&i>0){
                const SpanWord *m=w+i-1;
                const char *hyphen=NULL;
                for(const char *p=m->a;p<m->z;p++)if(*p=='-'){hyphen=p;break;}
                if(hyphen&&at(hyphen,"-year-old")&&hyphen+9==m->z){
                    char *number=span(m->a,hyphen),*amount=NULL;size_t qty=0;const char *rest=NULL;
                    ChatBuf measure={0};
                    if(!number||!cb_fmt(&measure,"%s years",number)){free(number);free(measure.s);ok=false;break;}
                    if(quantity_prefix(measure.s,&qty,&rest,&amount)&&rest&&chat_equal(rest,"years"))candidate=amount;
                    else free(amount);
                    free(measure.s);free(number);
                }
            }
            if(kind==RPROP_NAME&&end+1<nw&&(span_raw_is(w+end,"named")||span_raw_is(w+end,"called"))&&isupper((unsigned char)*w[end+1].a)){
                size_t z=end+2;while(z<nw&&z<end+6&&isupper((unsigned char)*w[z].a)&&!read_clause_boundary(w[z-1].z,w[z].a))z++;
                candidate=span(w[end+1].a,w[z-1].z);
            }
            /* The appositive or "worked as" construction explicitly
               classifies the named owner as a person with a role. */
            if(kind==RPROP_JOB&&end<nw){
                size_t a=end,z=end;
                const char *p=w[end-1].z;while(isspace((unsigned char)*p))p++;
                if(*p==','){
                    while(a<nw&&span_article(w+a))a++;
                    z=a;while(z<nw&&!read_clause_boundary(w[a].a,w[z].a)&&!span_preposition(w+z))z++;
                    if(z==a||z==nw||(*w[z-1].z!=','&&!read_clause_boundary(w[z-1].z,w[z].a)))z=a;
                }else if(end+2<nw&&span_raw_is(w+end,"worked")&&span_raw_is(w+end+1,"as")){
                    a=end+2;while(a<nw&&span_article(w+a))a++;
                    z=a;while(z<nw&&!span_preposition(w+z)&&!read_clause_boundary(w[a].a,w[z].a))z++;
                }
                if(z>a&&z-a<=5){
                    char *head=span(w[z-1].a,w[z-1].z);
                    LexSenses people={0};
                    if(head&&lexicon_narrow(k->lexicon,head,"person",&people)&&people.n&&!people.limited)candidate=span(w[a].a,w[z-1].z);
                    free(head);
                }
            }
            /* Predicative age is a quantity, not a birth year. */
            if(kind==RPROP_AGE&&end+3<nw&&read_aux_be(w+end)&&read_duration_unit(w+end+2)&&span_raw_is(w+end+3,"old")){
                size_t num=0;const char *rest=NULL;char *amount=NULL;
                if(quantity_prefix(w[end+1].a,&num,&rest,&amount)&&rest&&rest<=w[end+2].a){
                    if(candidate&&!chat_equal(candidate,amount)){
                        if(e->n>=CHAT_EVIDENCE_MAX)limited=true;
                        else ok=evidence_add(e,candidate,"提示資料（名詞句の明示属性）",s,"reading-nominal-attribute-v1");
                    }
                    free(candidate);candidate=amount;
                }else free(amount);
            }
            if(candidate&&*candidate){
                if(e->n>=CHAT_EVIDENCE_MAX)limited=true;
                else ok=evidence_add(e,candidate,"提示資料（名詞句の明示属性）",s,"reading-nominal-attribute-v1");
            }
            free(candidate);
        }
    }
    if(limited)evidence_free(e);
    for(size_t j=0;j<total;j++)free(parts[j]);
    free(parts);free(owner);return ok;
}

/* Adjacent source clauses can share a participant by an ordinary
 * third-person pronoun. This is a document-local link, and is only used
 * when the preceding finite clause has one explicit human participant.
 * It never follows a quotation, reported belief or an ambiguous name. */
static char *read_single_actor(const Knowledge *k,const char *s){
    if(!safe_clause(s)||find(s," not ")||find(s,"n't"))return NULL;
    SpanWord w[256];size_t nw=span_words(s,w,256);if(nw<2||nw==256||w[0].a!=s)return NULL;
    for(size_t v=1;v<nw;v++){
        if(!read_aux_be(w+v)&&!span_finite_action(k,w+v,true)&&!span_finite_action(k,w+v,false))continue;
        if(read_clause_boundary(w[0].a,w[v-1].z))return NULL;
        char *actor=span(w[0].a,w[v-1].z);if(!actor)return NULL;
        char *head=span(w[v-1].a,w[v-1].z);LexSenses people={0};
        bool human=proper(actor)||(head&&lexicon_narrow(k->lexicon,head,"person",&people)&&people.n&&!people.limited);
        free(head);
        if(!human||!safe_subject(actor)){free(actor);return NULL;}
        for(size_t j=v+1;j<nw;j++){
            if(span_raw_is(w+j,"he")||span_raw_is(w+j,"she")||span_raw_is(w+j,"him")||span_raw_is(w+j,"her")||span_raw_is(w+j,"they")||span_raw_is(w+j,"them")){free(actor);return NULL;}
            /* A name or human noun in another role may be a competing
             * antecedent. A clearly introduced place/time is not a
             * human-role observation. */
            bool loc=j>0&&(span_raw_is(w+j-1,"in")||span_raw_is(w+j-1,"at")||span_raw_is(w+j-1,"to")||span_raw_is(w+j-1,"from"));
            if(isupper((unsigned char)*w[j].a)&&!loc){free(actor);return NULL;}
            char *word=span(w[j].a,w[j].z);if(!word){free(actor);return NULL;}
            LexSenses other={0};bool person=lexicon_narrow(k->lexicon,word,"person",&other)&&other.n;
            free(word);if(person){free(actor);return NULL;}
        }
        return actor;
    }
    return NULL;
}
static bool read_pronoun_projection(const Knowledge *k,const char *previous,const char *current,const char *q,Evidence *e,bool polar){
    if(!previous||!safe_clause(current))return true;
    SpanWord w[256];size_t n=span_words(current,w,256);
    if(n<2||n==256||(!span_raw_is(w,"he")&&!span_raw_is(w,"she")))return true;
    char *actor=read_single_actor(k,previous);if(!actor)return true;
    /* Avoid inventing a gender or replacing another participant. The
       question must name this exact antecedent; unrelated pronouns are
       not bound from a global conversation focus. */
    if(!chat_ascii_word_match(q,actor)){free(actor);return true;}
    ChatBuf clause={0},proof={0};bool ok=cb_fmt(&clause,"%s%s",actor,w[0].z)&&cb_fmt(&proof,"%s\n%s",previous,current);
    if(ok)ok=read_projected_candidate(k,clause.s,proof.s,q,e,polar);
    free(actor);free(clause.s);free(proof.s);return ok;
}

/* A pronoun in a question is a requested reference coordinate, not
 * a reason to discard every source assertion with the same explicit
 * pronoun. When the document has not licensed a named antecedent, keep
 * the participant uninstantiated. A local internal nominal marks just
 * that role while the existing clause reader tests the complete
 * predicate and arguments. Only original source values are retained;
 * the marker cannot be an answer or become a conversation focus. */
static bool read_pronoun_coordinate(const Knowledge*k,const char*body,const char*question,Evidence*out,bool*polar){
    SpanWord q[96];size_t nq=span_words(question,q,96);
    if(nq<3||nq==96)return true;
    bool closed=read_aux_do(q)||read_aux_be(q);
    bool wh=span_raw_is(q,"what")||span_raw_is(q,"where")||span_raw_is(q,"when")||
        span_raw_is(q,"why")||span_raw_is(q,"how")||span_raw_is(q,"who")||span_raw_is(q,"which");
    if(!closed&&!wh)return true;
    size_t a=closed?0:1;
    while(a<nq&&a<6&&!read_aux_do(q+a)&&!read_aux_be(q+a))a++;
    if(a>=nq||a+2>=nq||a>=6)return true;
    size_t p=a+1;bool possessive=span_raw_is(q+p,"his")||span_raw_is(q+p,"her")||span_raw_is(q+p,"its")||span_raw_is(q+p,"their");
    if(!possessive&&!pronoun(q[p].stem))return true;
    if(!possessive&&(span_raw_is(q+p,"him")||span_raw_is(q+p,"her")||span_raw_is(q+p,"them")))return true;
    const char *marker="the referenced participant";
    if(find(body,marker)||find(question,marker))return true;
    /* Another third-person pronoun in the same question would add a
       second unresolved reference coordinate. Do not conflate them. */
    for(size_t j=p+1;j<nq;j++)if(pronoun(q[j].stem)||span_raw_is(q+j,"his")||span_raw_is(q+j,"its")||span_raw_is(q+j,"their"))return true;
    ChatBuf bound={0};bool ok=cb_addn(&bound,question,(size_t)(q[p].a-question))&&cb_add(&bound,marker);
    if(ok&&possessive)ok=cb_add(&bound,"'s");
    if(ok)ok=cb_add(&bound,q[p].z);
    if(!ok){free(bound.s);return false;}
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts){free(bound.s);return false;}
    size_t n=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool limited=false,opposed=false;
    for(size_t i=0;i<n&&ok;i++){
        const char *source=parts[i];SpanWord w[256];size_t nw=span_words(source,w,256);
        if(nw<2||nw==256||!safe_clause(source)||!span_raw_equal(q+p,w))continue;
        if(!closed&&(find(source," not ")||find(source," never ")||find(source,"n't"))){
            /* The same explicit pronoun and action with a negation
               makes its affirmative reading uncertain. */
            for(size_t x=p+1;x<nq;x++)if(span_finite_action(k,q+x,false)||span_finite_action(k,q+x,true))
                for(size_t y=1;y<nw;y++)if(span_eq(q+x,w+y)||span_past(k,w+y,q+x))opposed=true;
            continue;
        }
        ChatBuf clause={0};ok=cb_add(&clause,marker);
        if(ok&&possessive)ok=cb_add(&clause,"'s");
        if(ok)ok=cb_add(&clause,w[0].z);
        Evidence local={0};char *focus=NULL,*value=NULL;
        if(ok&&closed)ok=reading_polar_exact(k,clause.s,bound.s,&local);
        else if(ok){
            ok=read_role_clause(k,clause.s,bound.s,&value);
            if(ok&&value)ok=evidence_add(&local,value,"提示資料（代名詞に明示された役割）",source,"reading-pronoun-coordinate-v1");
            if(ok&&!local.n)ok=read_attribute_query(k,clause.s,bound.s,&local);
            if(ok&&!local.n)ok=reading_span_query(k,clause.s,bound.s,&local,&focus);
        }
        for(size_t j=0;j<local.n&&ok;j++){
            const char *answer=local.e[j].value;
            if(!answer||find(answer,marker))continue;
            /* An uninstantiated pronoun never proves a named identity.
               All matching source values are exposed to HDS. */
            if(out->n>=CHAT_EVIDENCE_MAX){limited=true;break;}
            ok=evidence_add(out,answer,"提示資料（代名詞と述語の明示された対応）",source,"reading-pronoun-coordinate-v1");
        }
        free(value);free(focus);evidence_free(&local);free(clause.s);
    }
    for(size_t i=0;i<n;i++)free(parts[i]);
    free(parts);free(bound.s);
    if(limited||opposed)evidence_free(out);
    if(ok&&out->n)*polar=closed;
    return ok;
}
/* The strict graph reader already handles lexical predicates on complete
 * clauses. A raw source sentence that failed graph construction still
 * has usable grammar. Bind a shared, independently supplied lexical
 * sense only with an aligned explicit participant or argument; rewrite
 * the requested predicate, never the source value or the oracle. */
static bool read_shared_predicate(const Knowledge*k,const SpanWord*asked,unsigned af,const SpanWord*actual,unsigned sf,char lemma[80]){
    lemma[0]=0;
    char *a=span(asked->a,asked->z),*b=span(actual->a,actual->z);
    if(!a||!b){free(a);free(b);return false;}
    LexVerbs x={0},y={0};bool ok=lexical_verbs(k,a,&x)&&lexical_verbs(k,b,&y)&&!x.limited&&!y.limited;
    free(a);free(b);if(!ok)return false;
    size_t proven=0;
    for(size_t i=0;i<x.count;i++)if(x.candidates[i].known&&(x.candidates[i].forms&af)){
        const char *qa=x.candidates[i].lemma;
        if(chat_equal(qa,"be")||chat_equal(qa,"have")||chat_equal(qa,"do"))continue;
        LexSenses q={0};if(!lexicon_senses(k->lexicon,qa,LEX_EN,LEX_VERB,&q)||q.limited)continue;
        for(size_t j=0;j<y.count;j++)if(y.candidates[j].known&&(y.candidates[j].forms&sf)){
            const char *sv=y.candidates[j].lemma;
            if(af==sf&&!(x.candidates[i].forms&y.candidates[j].forms&af))continue;
            if(chat_equal(qa,sv))return false; /* exact paths precede this */
            LexSenses r={0};if(!lexicon_senses(k->lexicon,sv,LEX_EN,LEX_VERB,&r)||r.limited)continue;
            size_t common=0;for(size_t u=0;u<q.n;u++)for(size_t v=0;v<r.n;v++)if(q.id[u]==r.id[v])common++;
            if(common==1&&strlen(sv)<80){if(++proven>1)return false;strcpy(lemma,sv);}
        }
    }
    return proven==1;
}
static bool read_lexical_projection(const Knowledge*k,const char*body,const char*question,Evidence*e){
    SpanWord q[96];size_t nq=span_words(question,q,96);if(nq<3||nq==96)return true;
    bool wh=span_raw_is(q,"what")||span_raw_is(q,"where")||span_raw_is(q,"when")||
        span_raw_is(q,"why")||span_raw_is(q,"how")||span_raw_is(q,"who")||span_raw_is(q,"which");
    if(!wh)return true;
    size_t a=1;while(a<nq&&a<6&&!read_aux_do(q+a))a++;
    bool inverted=a<nq&&a<6&&a+2<nq;
    bool subject_gap=!inverted&&(span_raw_is(q,"who")||span_raw_is(q,"what"));
    if(!inverted&&!subject_gap)return true;
    if(subject_gap){a=0;size_t anchors=0;for(size_t j=2;j<nq;j++)if(!span_stop(q[j].stem))anchors++;if(!anchors)return true;}
    unsigned sf=subject_gap?LX_PAST|LX_THIRD:span_raw_is(q+a,"did")?LX_PAST:span_raw_is(q+a,"does")?LX_THIRD:LX_BASE;
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t n=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    for(size_t i=0;i<n&&ok;i++){
        const char *s=parts[i];if(!safe_clause(s)||find(s," not ")||find(s," never ")||find(s,"n't")||
           find(s," planned to ")||find(s," tried to ")||find(s," wanted to ")||find(s," hoped to ")||find(s," intended to "))continue;
        SpanWord w[256];size_t nw=span_words(s,w,256);if(nw<3||nw==256||w[0].a!=s)continue;
        size_t start=0;
        if(strchr(s,',')){ReadKind kind=RD_STATE;size_t width=0;const char *lead=adjunct(s,&kind,&width);const char *comma=strchr(s,',');
            if(lead&&comma>lead)while(start<nw&&w[start].a<comma)start++;}
        if(start>=nw-2||pronoun(w[start].stem))continue;
        for(size_t v=start+1;v<nw&&ok;v++){
            size_t se=v;while(se>start+1&&span_adverb(k,w+se-1))se--;
            if(read_clause_boundary(w[start].a,w[se-1].z))continue;
            char *subject=span(w[start].a,w[se-1].z);if(!subject){ok=false;break;}
            bool subject_ok=safe_subject(subject);free(subject);if(!subject_ok)continue;
            size_t first=subject_gap?1:a+2,last=subject_gap?2:nq;
            for(size_t x=first;x<last&&ok;x++){
                if(inverted&&!span_subject(q+a+1,x-a-1,w+start,se-start))continue;
                if(subject_gap&&!read_aligned_tail(q+2,nq-2,w+v+1,nw-v-1))continue;
                char lemma[80];if(!read_shared_predicate(k,q+x,subject_gap?sf:LX_BASE,w+v,sf,lemma))continue;
                ChatBuf rewritten={0};ok=cb_addn(&rewritten,question,(size_t)(q[x].a-question));
                if(ok)ok=subject_gap?cb_addn(&rewritten,w[v].a,(size_t)(w[v].z-w[v].a)):cb_add(&rewritten,lemma);
                if(ok)ok=cb_add(&rewritten,q[x].z);
                if(ok)ok=read_projected_candidate(k,s,s,rewritten.s,e,false);
                free(rewritten.s);if(e->n>=CHAT_EVIDENCE_MAX){limited=true;break;}
            }
            if(limited)break;
        }
        if(limited)break;
    }
    for(size_t i=0;i<n;i++)free(parts[i]);
    free(parts);if(limited)evidence_free(e);
    return ok;
}
/* The full-text reader also supports answer spans whose requested
 * coordinate appears in a nominal construction rather than a complete
 * simple predicate clause (apposition, a cardinal measurement or an
 * explicit reason/manner phrase). Identifying the relevant clause and
 * extracting its role are independent: the lexical anchors must all be
 * observed and the value must occupy the requested role. */
static size_t read_anchor_count(const SpanWord *q,size_t nq,const SpanWord *w,size_t nw,size_t omit_a,size_t omit_z,bool *all){
    size_t count=0;*all=true;
    for(size_t i=0;i<nq;i++){
        if(i>=omit_a&&i<omit_z)continue;
        if(span_stop(q[i].stem)||span_raw_is(q+i,"old")||span_raw_is(q+i,"long"))continue;
        bool matched=false;
        for(size_t j=0;j<nw;j++)if(read_word_equal(q+i,w+j)){matched=true;break;}
        if(matched)count++;
        else *all=false;
    }
    return count;
}
static bool reading_nominal_gap(const Knowledge *k,const char *body,const char *question,Evidence *out){
    SpanWord q[96];size_t nq=span_words(question,q,96);
    if(nq<3||nq==96)return true;
    bool person=span_raw_is(q,"who"),thing=span_raw_is(q,"what"),count=span_raw_is(q,"how")&&span_raw_is(q+1,"many");
    bool manner=span_raw_is(q,"how")&&!count&&!span_raw_is(q+1,"long")&&!span_raw_is(q+1,"old")&&!span_raw_is(q+1,"much");
    bool cause=span_raw_is(q,"why");
    bool identify=(person||thing)&&read_aux_be(q+1);
    if(!count&&!manner&&!cause&&!identify)return true;
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t n=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    for(size_t j=0;j<n&&ok;j++){
        const char *s=parts[j];if(!safe_clause(s)||find(s," not ")||find(s," never ")||find(s,"n't"))continue;
        SpanWord w[256];size_t nw=span_words(s,w,256);if(nw<2||nw==256)continue;
        for(size_t i=0;i<nw&&ok;i++){
            char *value=NULL;
            if(count&&nq>=3&&i+1<nw){
                size_t number=0;const char *tail=NULL;char *quantity=NULL;
                if(quantity_prefix(w[i].a,&number,&tail,&quantity)&&tail){
                    size_t unit=i+1;while(unit<nw&&w[unit].a<tail)unit++;
                    /* The measured kind may include modifiers, but must
                     * contain the requested nominal head before the next
                     * independent predicate or prepositional phrase. */
                    if(unit<nw&&span_eq(q+2,w+unit)){
                        bool all=false;size_t anchors=read_anchor_count(q,nq,w,nw,0,2,&all);
                        if(all&&anchors>=1)value=quantity,quantity=NULL;
                    }
                }
                free(quantity);
            }else if(identify&&i>0&&i+1<nw&&*w[i-1].z==','&&span_article(w+i)){
                /* "Ari, a geologist, ..." explicitly supplies a nominal
                   description of Ari. Require the complete name, then
                   return the appositive as a contiguous source span. */
                size_t end=i+1;
                while(end<nw&&!read_clause_boundary(w[end-1].z,w[end].a)&&!span_preposition(w+end))end++;
                if(end>i+1&&end<nw&&*w[end-1].z==','&&span_subject(q+2,nq-2,w,i)){
                    char *head=span(w[end-1].a,w[end-1].z);LexSenses senses={0};
                    if(head&&(!person||(lexicon_narrow(k->lexicon,head,"person",&senses)&&senses.n&&!senses.limited)))value=span(w[i].a,w[end-1].z);
                    free(head);
                }
            }else if((manner||cause)&&i>0&&i+1<nw){
                bool marker=cause?(span_raw_is(w+i,"because")||(span_raw_is(w+i,"to")&&span_finite_action(k,w+i+1,false))):
                    (span_raw_is(w+i,"by")||span_raw_is(w+i,"using"));
                if(!marker)continue;
                /* The premise must contain every content anchor, within
                   the same source clause. The requested reason/manner is
                   outside that premise, not another nearby event. */
                bool all=false;size_t anchors=read_anchor_count(q,nq,w,i,0,1,&all);
                if(!all||anchors<2)continue;
                size_t a=cause&&span_raw_is(w+i,"because")?i+1:i;
                size_t end=a+1;while(end<nw&&!read_clause_boundary(w[end-1].z,w[end].a)&&!span_raw_is(w+end,"but"))end++;
                if(end>a&&w[end-1].z-w[a].a<=220)value=span(w[a].a,w[end-1].z);
            }
            if(value&&*value){
                if(out->n>=CHAT_EVIDENCE_MAX)limited=true;
                else ok=evidence_add(out,value,"提示資料（質問座標に対応する名詞・数量・理由）",s,"reading-nominal-gap-v1");
            }
            free(value);
        }
    }
    if(limited)evidence_free(out);
    for(size_t j=0;j<n;j++)free(parts[j]);
    free(parts);return ok;
}

/* A compound source is a set of asserted clauses, not a single
 * predicate. Split only at coordination with an independently licensed
 * predicate, retaining the shared actor only for finite verb coordination.
 * Unrecognized fragments stay together (noun/adjunct lists). Each projected
 * value is extracted via the existing role reader, not a new decision path. */
static bool read_composite_projection(const Knowledge*k,const char*body,const char*question,Evidence*e,bool polar){
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    for(size_t j=0;j<ns&&ok&&!limited;j++){
        const char*s=parts[j];
        if(!projection_scope(s))continue;
        const char*beg=s;char *actor=NULL;size_t cuts=0;
        /* Do not discard a list operand just because it is followed by AND.
           Scan forward until the right side is a finite proposition. */
        for(const char*p=s;*p&&ok;p++){
            if(!at(p," and ")&&!at(p," but ")&&!at(p," yet "))continue;
            const char*after=p+5;while(isspace((unsigned char)*after))after++;
            if(!*after)continue;
            const char*end=p;while(end>beg&&(isspace((unsigned char)end[-1])||end[-1]==','))end--;
            char *left=span(beg,end);if(!left){ok=false;break;}
            char *la=projection_actor(k,left);
            if(!la&&actor){
                ChatBuf joined={0};ok=cb_fmt(&joined,"%s %s",actor,left);
                if(ok){free(left);left=cb_take(&joined);la=projection_actor(k,left);}else free(joined.s);
            }
            if(!ok){free(la);free(left);break;}
            char *ra=projection_actor(k,after);
            SpanWord right[96];size_t nr=span_words(after,right,96);
            bool shared=nr>=2&&nr<96&&right[0].a==after&&projection_finite(k,right,true);
            /* An explicit subject is preferred. A finite verb as first
               token is accepted only when an actor was established on left. */
            if(la&&(ra||shared)){
                ok=read_projected_candidate(k,left,s,question,e,polar);
                limited=e->n>=CHAT_EVIDENCE_MAX;
                cuts++;beg=after;p=after-1;
                free(actor);actor=ra?NULL:chat_dup(la);
                if(!ra&&!actor)ok=false;
            }
            free(la);free(ra);free(left);
            if(limited)break;
        }
        if(ok&&cuts&&!limited){
            ChatBuf last={0};
            if(actor)ok=cb_fmt(&last,"%s %s",actor,beg);
            else ok=cb_add(&last,beg);
            if(ok){char *la=projection_actor(k,last.s);if(la)ok=read_projected_candidate(k,last.s,s,question,e,polar);free(la);}
            free(last.s);limited=e->n>=CHAT_EVIDENCE_MAX;
        }
        free(actor);
    }
    for(size_t j=0;j<ns;j++)free(parts[j]);
    free(parts);if(limited)evidence_free(e);return ok;
}
/* Past-tense temporal clause conjunction connects two asserted events.
 * Avoid dropping a time condition from WHEN: a question matching the
 * main proposition can recover the original dependent clause as its time. */
static bool read_temporal_projection(const Knowledge*k,const char*body,const char*question,Evidence*e,bool polar){
    SpanWord q[96];size_t nq=span_words(question,q,96);
    bool when=nq>=4&&nq<96&&span_raw_is(q,"when")&&span_raw_is(q+1,"did");
    char *probe=when?chat_trim(q[1].a):NULL;
    if(when&&!probe)return false;
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts){free(probe);return false;}
    size_t ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    const char*const markers[]={"after ","before ","when ","while "};
    for(size_t j=0;j<ns&&ok&&!limited;j++){
        const char*s=parts[j];
        bool unsafe=false;
        /* Remove only the temporal linker for the scope check, not any
           other modality, reported speech or qualification. */
        for(size_t m=0;m<4&&!unsafe&&ok;m++){
            size_t width=strlen(markers[m]);const char*a=NULL,*z=NULL,*main=NULL,*main_end=NULL;
            if(at(s,markers[m])){
                a=s+width;z=strchr(a,',');
                if(!z)continue;
                main=z+1;main_end=s+strlen(s);
            }else{
                const char*link=find(s,markers[m]);if(!link||link==s||link[-1]!=' ')continue;
                main=s;main_end=link;a=link+width;z=s+strlen(s);
            }
            if(!z||a>=z||main>=main_end)continue;
            char *dependent=span_clean(a,z),*primary=span_clean(main,main_end);
            if(!dependent||!primary){free(dependent);free(primary);ok=false;break;}
            size_t pn=strlen(primary);while(pn&&(isspace((unsigned char)primary[pn-1])||primary[pn-1]==','))primary[--pn]=0;
            if(!projection_scope(dependent)||!projection_scope(primary)){free(dependent);free(primary);continue;}
            char *da=projection_actor(k,dependent),*pa=projection_actor(k,primary);
            /* Both clauses must contain explicit past finite predicates,
               not future conditions or nonfinite purpose phrases. */
            bool valid=da&&pa;
            const char*owned[]={dependent,primary};const char*actors[]={da,pa};
            for(size_t x=0;x<2&&valid;x++){
                SpanWord words[96];size_t n=span_words(owned[x],words,96);
                size_t actor_words=0;SpanWord subject[96];actor_words=span_words(actors[x],subject,96);
                if(!actor_words||actor_words>=n||n==96){valid=false;break;}
                const SpanWord*v=words+actor_words;
                valid=span_raw_is(v,"was")||span_raw_is(v,"were")||span_raw_is(v,"had")||span_finite_action(k,v,true);
            }
            if(valid){
                if(when){
                    Evidence match={0};ok=reading_polar_exact(k,primary,probe,&match);
                    bool yes=ok&&match.n==1&&chat_equal(match.e[0].value,"一致");
                    evidence_free(&match);
                    if(yes){ChatBuf time={0};ok=cb_fmt(&time,"%s%s",markers[m],dependent);if(ok)ok=evidence_add(e,time.s,"提示資料（明示された時間節）",s,"reading-temporal-projection-v1");free(time.s);}
                    if(ok){
                        Evidence reverse={0};ok=reading_polar_exact(k,dependent,probe,&reverse);
                        bool ryes=ok&&reverse.n==1&&chat_equal(reverse.e[0].value,"一致");evidence_free(&reverse);
                        if(ryes){const char*rel=m==0?"before ":m==1?"after ":markers[m];ChatBuf time={0};ok=cb_fmt(&time,"%s%s",rel,primary);if(ok)ok=evidence_add(e,time.s,"提示資料（明示された逆時間関係）",s,"reading-temporal-projection-v1");free(time.s);}
                    }
                }else ok=read_projected_candidate(k,primary,s,question,e,polar)&&read_projected_candidate(k,dependent,s,question,e,polar);
                unsafe=true; /* one bounded linker, no nested projection */
            }
            free(da);free(pa);free(dependent);free(primary);
            limited=e->n>=CHAT_EVIDENCE_MAX;
        }
    }
    for(size_t j=0;j<ns;j++)free(parts[j]);
    free(parts);free(probe);if(limited)evidence_free(e);return ok;
}
/* A requested typed adjunct can occur before, inside, or after
 * the source's remaining coordinates. Align all content anchors
 * outside that role; do not require their order to be identical to
 * inverted question syntax. Quantity heads and modifiers are independently
 * aligned to the noun phrase governed by the observed quantity. */
/* 意味照合を表記上の語幹一致から分離する。規則活用・不規則活用、
 * 名詞の数、語義IDを独立辞書で確かめる。名称は表記一致のみ。 */
static bool read_semantic_word_equal(const Knowledge*k,const SpanWord*a,const SpanWord*b){
    if(span_raw_equal(a,b))return true;
    if(isupper((unsigned char)*a->a)&&isupper((unsigned char)*b->a))return false;
    char *x=span(a->a,a->z),*y=span(b->a,b->z);
    if(!x||!y){free(x);free(y);return false;}
    bool match=lexical_noun_equal(x,y);
    LexVerbs v={0},w={0};
    if(!match&&lexical_verbs(k,x,&v)&&lexical_verbs(k,y,&w)&&!v.limited&&!w.limited){
        size_t related=0;
        for(size_t i=0;i<v.count;i++)for(size_t j=0;j<w.count;j++)if(v.candidates[i].known&&w.candidates[j].known&&
           (chat_equal(v.candidates[i].lemma,w.candidates[j].lemma)||lexicon_equivalent(k->lexicon,v.candidates[i].lemma,w.candidates[j].lemma,LEX_EN,LEX_VERB)))related++;
        match=related==1;
    }
    if(!match)match=lexicon_equivalent(k->lexicon,x,y,LEX_EN,LEX_NOUN)||lexicon_equivalent(k->lexicon,x,y,LEX_EN,LEX_ADJ);
    free(x);free(y);return match;
}
/* 名詞・動詞兼用の語を、名詞句の位置だけで動詞にしない。
 * 冠詞に続く中心名詞と複合名称を保存する。 */
static bool read_nominal_token(const Knowledge*k,const SpanWord*w){
    if(span_article(w)||isdigit((unsigned char)*w->a)||isupper((unsigned char)*w->a))return true;
    char *word=span(w->a,w->z);if(!word)return false;
    LexSenses n={0},adj={0};
    bool ok=(lexicon_nominal_senses(k->lexicon,word,LEX_EN,&n)&&n.n&&!n.limited)||
        (lexicon_senses(k->lexicon,word,LEX_EN,LEX_ADJ,&adj)&&adj.n&&!adj.limited);
    free(word);return ok;
}
static size_t read_nominal_end(const Knowledge*k,const SpanWord*w,size_t a,size_t n){
    size_t z=a+1;
    while(z<n&&z<a+9&&!read_clause_boundary(w[z-1].z,w[z].a)&&!span_preposition(w+z)&&
          !read_aux_do(w+z)&&!read_aux_be(w+z)&&!span_raw_is(w+z,"who")&&!span_raw_is(w+z,"which")&&!span_raw_is(w+z,"that")&&
          !span_raw_is(w+z,"has")&&!span_raw_is(w+z,"had")&&!span_raw_is(w+z,"have")){
        if(!read_nominal_token(k,w+z))break;
        if(span_raw_is(w+z,"not")||span_raw_is(w+z,"never")||span_raw_is(w+z,"only"))break;
        z++;
    }
    return z;
}
static bool read_grounded_adjunct(const Knowledge*k,const char*body,const char*question,Evidence*out,bool semantic){
    SpanWord q[96];size_t nq=span_words(question,q,96);
    if(nq<3||nq==96)return true;
    bool count=span_raw_is(q,"how")&&span_raw_is(q+1,"many");
    bool calendar=(span_raw_is(q,"what")||span_raw_is(q,"which"))&&span_raw_is(q+1,"year");
    bool when=span_raw_is(q,"when")||calendar,where=span_raw_is(q,"where");
    if(!when&&!where&&!count)return true;
    size_t head=2;
    if(count){
        while(head+1<nq&&!read_aux_be(q+head+1)&&!read_aux_do(q+head+1)&&
              !span_finite_action(k,q+head+1,true)&&!span_finite_action(k,q+head+1,false)&&head<7)head++;
        if(head>=nq)return true;
    }
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    for(size_t j=0;j<ns&&ok;j++){
        const char *source=parts[j];if(!safe_clause(source)||find(source," not ")||find(source," never ")||find(source,"n't"))continue;
        SpanWord w[256];size_t nw=span_words(source,w,256);if(nw<3||nw==256)continue;
        for(size_t i=0;i<nw&&ok;i++){
            size_t a=i,z=i;char *value=NULL;
            if(count){
                size_t quantity=0;const char *tail=NULL;char *surface=NULL;
                if(!quantity_prefix(w[i].a,&quantity,&tail,&surface)||!tail){free(surface);continue;}
                z=i+1;while(z<nw&&w[z].a<tail)z++;
                if(z>=nw){free(surface);continue;}
                size_t end=z;
                while(end<nw&&end<z+5&&!span_preposition(w+end)&&!read_clause_boundary(w[i].a,w[end].z)){
                    if(span_eq(q+head,w+end))break;
                    if(span_finite_action(k,w+end,true))break;
                    end++;
                }
                if(end>=nw||end>=z+5||!span_eq(q+head,w+end)){free(surface);continue;}
                size_t m=2;for(size_t x=z;x<=end&&m<=head;x++)if(span_eq(q+m,w+x))m++;
                if(m<=head){free(surface);continue;}
                z=end+1;value=surface;
            }else{
                ReadKind type=RD_STATE;size_t width=0;const char *v=adjunct(w[i].a,&type,&width);
                if(!v&&where&&(span_raw_is(w+i,"to")||span_raw_is(w+i,"into")||span_raw_is(w+i,"onto"))&&i+1<nw&&!span_finite_action(k,w+i+1,false)){
                    v=w[i+1].a;type=RD_PLACE;width=(size_t)(v-w[i].a);
                }
                if(semantic&&when&&(!v||type!=RD_TIME)&&i+1<nw&&
                   (span_raw_is(w+i,"on")||span_raw_is(w+i,"in")||span_raw_is(w+i,"at"))&&
                   isdigit((unsigned char)*w[i+1].a)){
                    size_t number_len=(size_t)(w[i+1].z-w[i+1].a);
                    if(number_len==4||(i+2<nw&&time_value(w[i+2].a))){v=w[i+1].a;type=RD_TIME;width=(size_t)(v-w[i].a);}
                }
                if(!v||(when&&type!=RD_TIME)||(where&&(type!=RD_PLACE||!width)))continue;
                if(when&&!time_value(v)&&!(semantic&&i+2<nw&&isdigit((unsigned char)*v)&&time_value(w[i+2].a)))continue;
                a=i;size_t first=i;while(first<nw&&w[first].a<v)first++;
                if(first>=nw)continue;
                z=first+1;
                if(when){
                    /* Calendar names are complete time constituents
                       unless followed by an explicit date number.
                       Do not absorb the following proper-noun subject. */
                    while(z<nw&&z<first+4&&
                          (isdigit((unsigned char)*w[z].a)||(semantic&&z==first+1&&isdigit((unsigned char)*w[first].a)&&time_value(w[z].a))||span_raw_is(w+z,"am")||span_raw_is(w+z,"pm")||
                           ((span_raw_is(w+first,"last")||span_raw_is(w+first,"next"))&&z==first+1)))z++;
                }else if(semantic)z=read_nominal_end(k,w,first,nw);
                else while(z<nw&&z<first+6&&!read_clause_boundary(w[z-1].z,w[z].a)&&!span_preposition(w+z)&&
                      !span_finite_action(k,w+z,true)&&!span_finite_action(k,w+z,false))z++;
                /* An exact temporal/locative preposition is the role
                   marker; retain its actual bounded operand. */
                if(where){
                    if(semantic&&nq>1&&(span_raw_is(q+nq-1,"from")||span_raw_is(q+nq-1,"to")||span_raw_is(q+nq-1,"in")||span_raw_is(q+nq-1,"at"))&&
                       !span_raw_equal(q+nq-1,w+i))continue;
                    char *noun=span(w[z-1].a,w[z-1].z);LexSenses location={0};
                    bool loc=isupper((unsigned char)*w[first].a)||(noun&&lexicon_narrow(k->lexicon,noun,"location",&location)&&location.n&&!location.limited);
                    if(!loc&&semantic&&noun){
                        LexClassResult category=LEX_UNOBSERVED;
                        loc=(lexicon_classify(k->lexicon,noun,"structure",&category,NULL)&&category==LEX_CONFIRMED)||
                            (lexicon_classify(k->lexicon,noun,"geographical area",&category,NULL)&&category==LEX_CONFIRMED);
                        if(!loc&&first+1<z&&span_article(w+first)&&isupper((unsigned char)*w[first+1].a))loc=true;
                    }
                    free(noun);if(!loc)continue;
                }
                value=span(v,w[z-1].z);if(calendar)value=read_calendar_part(value,q+1);
            }
            if(!value||!*value){free(value);continue;}
            bool all=true;size_t anchors=0;
            for(size_t x=count?head+1:calendar?2:1;x<nq;x++){
                if(span_stop(q[x].stem))continue;
                bool hit=false;
                for(size_t y=0;y<nw;y++)if(y<a||y>=z){if(span_eq(q+x,w+y)||(semantic&&read_semantic_word_equal(k,q+x,w+y))){hit=true;break;}}
                if(!hit){all=false;break;}anchors++;
            }
            if(all&&anchors>=(count?1u:2u)){
                if(out->n>=CHAT_EVIDENCE_MAX)limited=true;
                else ok=evidence_add(out,value,"提示資料（明示役割と質問座標の照合）",source,"reading-adjunct-alignment-v1");
            }
            free(value);
        }
    }
    if(limited)evidence_free(out);
    for(size_t j=0;j<ns;j++)free(parts[j]);
    free(parts);return ok;
}
/* Preserve independent assertions in nonrestrictive relative clauses
 * and appositions. A closed comma pair and an explicit nominal prefix
 * establish the antecedent. No quoted, conditional or conjectural
 * content is promoted to fact by this transformation. */
static bool read_appositive_projection(const Knowledge*k,const char*body,const char*q,Evidence*e,bool polar){
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t n=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    for(size_t j=0;j<n&&ok;j++){
        const char *source=parts[j],*a=strchr(source,',');if(!a||!safe_clause(source))continue;
        const char *z=strchr(a+1,',');if(!z||strchr(z+1,','))continue;
        char *actor=span(source,a),*extra=span(a+1,z),*main=chat_trim(z+1);
        if(!actor||!extra||!main){free(actor);free(extra);free(main);ok=false;break;}
        SpanWord subject[32],relative[96],tail[96];size_t ns=span_words(actor,subject,32),nr=span_words(extra,relative,96),nt=span_words(main,tail,96);
        bool nominal=ns&&ns<32&&nr&&nr<96&&nt&&nt<96&&safe_subject(actor)&&!pronoun(subject[0].stem);
        if(nominal){
            bool named=proper(actor);
            for(size_t t=0;t<ns&&named;t++)if(!isupper((unsigned char)*subject[t].a))named=false;
            if(!named&&!span_article(subject))nominal=false;
            if(!named)for(size_t t=1;t<ns;t++)if(span_finite_action(k,subject+t,true)||span_finite_action(k,subject+t,false))nominal=false;
        }
        bool relative_clause=nr>1&&(span_raw_is(relative,"who")||span_raw_is(relative,"which"))&&
            (span_finite_action(k,relative+1,true)||span_finite_action(k,relative+1,false)||read_aux_be(relative+1));
        bool appositive=nr>1&&span_article(relative)&&safe_subject(extra);
        if(appositive)for(size_t t=1;t<nr;t++)if(span_finite_action(k,relative+t,true))appositive=false;
        if(nominal&&(relative_clause||appositive)&&(read_aux_be(tail)||span_finite_action(k,tail,true)||span_finite_action(k,tail,false))){
            ChatBuf b={0};ok=cb_fmt(&b,"%s %s",actor,main);
            if(ok)ok=read_projected_candidate(k,b.s,source,q,e,polar);
            free(b.s);b=(ChatBuf){0};
            if(ok&&relative_clause)ok=cb_fmt(&b,"%s %s",actor,relative[1].a);
            else if(ok){
                bool past=span_raw_is(tail,"was")||span_raw_is(tail,"were")||span_finite_action(k,tail,true);
                ok=cb_fmt(&b,"%s %s %s",actor,past?"was":"is",extra);
            }
            if(ok)ok=read_projected_candidate(k,b.s,source,q,e,polar);
            free(b.s);
        }
        free(actor);free(extra);free(main);if(e->n>=CHAT_EVIDENCE_MAX){limited=true;break;}
    }
    for(size_t j=0;j<n;j++)free(parts[j]);
    free(parts);if(limited)evidence_free(e);return ok;
}
/* Alternative questions have a value gap, not a yes/no gap. Expand
 * a single explicit disjunction into two polar propositions sharing
 * the same prefix. Only a complete affirmative source match licenses
 * the corresponding alternative; absence is never a negative proof. */
static bool read_alternative_query(const Knowledge*k,const char*body,const char*question,Evidence*out){
    SpanWord q[96];size_t n=span_words(question,q,96),split=SIZE_MAX;
    if(n<5||n==96||(!read_aux_be(q)&&!read_aux_do(q)))return true;
    for(size_t j=1;j<n;j++){
        if(span_raw_is(q+j,"or")){if(split!=SIZE_MAX)return true;split=j;}
        else if(span_raw_is(q+j,"and")||span_raw_is(q+j,"not")||span_raw_is(q+j,"never")||
                span_raw_is(q+j,"if")||span_raw_is(q+j,"unless"))return true;
    }
    if(split==SIZE_MAX||split<3||split+1>=n||split>16||n-split>8)return true;
    char *left=span(question,q[split-1].z),*right=span(q[split+1].a,q[n-1].z);
    if(!left||!right){free(left);free(right);return false;}
    if(!safe_subject(right)){free(left);free(right);return true;}
    Evidence first={0};bool ok=reading_polar_exact(k,body,left,&first);
    /* Split before the actual changed constituent. Prefer the
       longest shared grammatical prefix that supports the alternative;
       the original left proposition is unchanged at every boundary. */
    for(size_t a=split-1;a>=2&&ok;a--){
        if(span_preposition(q+a)||read_aux_do(q+a)||read_aux_be(q+a))continue;
        char *option=span(q[a].a,q[split-1].z);if(!option){ok=false;break;}
        if(!safe_subject(option)){free(option);continue;}
        ChatBuf b={0};ok=cb_addn(&b,question,(size_t)(q[a].a-question))&&cb_add(&b,right);
        Evidence second={0};if(ok)ok=reading_polar_exact(k,body,b.s,&second);
        bool l=false,r=false,ln=false,rn=false;
        for(size_t j=0;j<first.n;j++){l|=chat_equal(first.e[j].value,"一致");ln|=chat_equal(first.e[j].value,"反証");}
        for(size_t j=0;j<second.n;j++){r|=chat_equal(second.e[j].value,"一致");rn|=chat_equal(second.e[j].value,"反証");}
        /* For one-word alternatives the change boundary is explicit.
           For longer alternatives require matched parallel lengths,
           or evidence for the second complete proposition to locate
           its exact shared prefix. */
        bool aligned=(split-a==n-split-1);
        if(ok&&((l&&!ln&&aligned)||(r&&!rn))){
            if(l&&!ln&&aligned)for(size_t j=0;j<first.n&&ok&&out->n<CHAT_EVIDENCE_MAX;j++)
                if(chat_equal(first.e[j].value,"一致"))ok=evidence_add(out,option,"提示資料（選択疑問の肯定根拠）",first.e[j].document,"reading-alternative-v1");
            if(r&&!rn)for(size_t j=0;j<second.n&&ok&&out->n<CHAT_EVIDENCE_MAX;j++)
                if(chat_equal(second.e[j].value,"一致"))ok=evidence_add(out,right,"提示資料（選択疑問の肯定根拠）",second.e[j].document,"reading-alternative-v1");
        }
        evidence_free(&second);free(b.s);free(option);
        if(out->n||a==2)break;
    }
    evidence_free(&first);free(left);free(right);return ok;
}
/* 文書内で省略された主語を、明示された先行主体から連続して
 * 束縛する。発話・別の人物・曖昧な節は連鎖を切る。各候補の
 * 原資料を残し、採用の可否は判断コアへ渡す。 */
static bool read_actor_chain(const Knowledge*k,const char*body,const char*q,Evidence*e,bool polar){
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    char *actor=NULL;ChatBuf proof={0};
    for(size_t i=0;i<ns&&ok&&!limited;i++){
        const char *source=parts[i];SpanWord w[256];size_t n=span_words(source,w,256);
        bool continuation=n>=2&&n<256&&(span_raw_is(w,"he")||span_raw_is(w,"she"));
        if(actor&&continuation&&safe_clause(source)){
            ChatBuf clause={0};ok=cb_fmt(&clause,"%s%s",actor,w[0].z);
            if(ok&&proof.n+strlen(source)+1<=CHAT_TEXT_MAX)ok=cb_fmt(&proof,"\n%s",source);
            else if(ok){free(actor);actor=NULL;free(proof.s);proof=(ChatBuf){0};}
            if(ok&&actor&&chat_ascii_word_match(q,actor)){
                ok=read_projected_candidate(k,clause.s,proof.s,q,e,polar);
                limited=e->n>=CHAT_EVIDENCE_MAX;
            }
            /* 継続節が新たな人物を導入したら次の代名詞を束縛しない。 */
            char *next=ok&&actor?read_single_actor(k,clause.s):NULL;
            if(!next||!np_equal(actor,next)){free(actor);actor=NULL;free(proof.s);proof=(ChatBuf){0};}
            free(next);free(clause.s);
        }else{
            free(actor);free(proof.s);proof=(ChatBuf){0};
            actor=read_single_actor(k,source);
            if(actor)ok=cb_add(&proof,source);
        }
    }
    free(actor);free(proof.s);
    for(size_t i=0;i<ns;i++)free(parts[i]);
    free(parts);if(limited)evidence_free(e);return ok;
}
/* 名称の前方・後方省略を資料に含まれる完全な名称へ展開する。
 * 略称候補が複数なら不確定。疑問文の対象だけを置換して、
 * 元の述語・引数・時制を既存の役割処理に再入力する。 */
static bool read_name_projection(const Knowledge*k,const char*body,const char*q,Evidence*e,bool polar){
    SpanWord ask[96];size_t n=span_words(q,ask,96),a=0;
    if(n<3||n==96)return true;
    while(a<n&&a<6&&!read_aux_do(ask+a)&&!read_aux_be(ask+a)&&!span_raw_is(ask+a,"has")&&!span_raw_is(ask+a,"have")&&!span_raw_is(ask+a,"had"))a++;
    if(a>=n-1||a>=6)return true;
    size_t start=a+1,z=start;
    while(z<n&&z<start+5&&isupper((unsigned char)*ask[z].a)&&!pronoun(ask[z].stem)&&!span_article(ask+z))z++;
    if(z==start)return true;
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);char *name=NULL;bool conflict=false,ok=true;
    for(size_t i=0;i<ns&&ok&&!conflict;i++){
        SpanWord w[256];size_t nw=span_words(parts[i],w,256);
        if(nw==256||!safe_clause(parts[i]))continue;
        for(size_t j=0;j<nw;){
            if(!isupper((unsigned char)*w[j].a)||span_article(w+j)||pronoun(w[j].stem)){j++;continue;}
            size_t end=j+1;
            while(end<nw&&end-j<6&&isupper((unsigned char)*w[end].a)&&!span_article(w+end)&&!pronoun(w[end].stem)&&!read_clause_boundary(w[end-1].z,w[end].a))end++;
            if(end-j>z-start){
                size_t len=z-start;
                bool head=true,tail=true;
                for(size_t t=0;t<len;t++){
                    head&=span_raw_equal(ask+start+t,w+j+t);
                    tail&=span_raw_equal(ask+start+t,w+end-len+t);
                }
                if(head||tail){
                    char *candidate=span(w[j].a,w[end-1].z);
                    if(!candidate){ok=false;break;}
                    if(!safe_subject(candidate)){free(candidate);j=end;continue;}
                    if(!name)name=candidate;
                    else{if(!chat_equal(name,candidate))conflict=true;free(candidate);}
                }
            }
            j=end;
        }
    }
    if(ok&&name&&!conflict){
        ChatBuf expanded={0};
        ok=cb_addn(&expanded,q,(size_t)(ask[start].a-q))&&cb_add(&expanded,name)&&cb_add(&expanded,ask[z-1].z);
        for(size_t i=0;i<ns&&ok&&e->n<CHAT_EVIDENCE_MAX;i++)ok=read_projected_candidate(k,parts[i],parts[i],expanded.s,e,polar);
        if(e->n>=CHAT_EVIDENCE_MAX)evidence_free(e);
        free(expanded.s);
    }
    free(name);for(size_t i=0;i<ns;i++)free(parts[i]);
    free(parts);return ok;
}
/* 「どの種類の主体が作用したか」を一般の主語欠落質問へ射影する。
 * 求められる種類の根拠は語彙の上位概念関係から独立に照合する。 */
static bool read_typed_subject(const Knowledge*k,const char*body,const char*q,Evidence*e){
    SpanWord ask[96];size_t n=span_words(q,ask,96);
    if(n<3||n==96||(!span_raw_is(ask,"which")&&!span_raw_is(ask,"what")))return true;
    for(size_t v=2;v<n&&v<6;v++){
        if(read_aux_do(ask+v)||read_aux_be(ask+v)||!span_finite_action(k,ask+v,true))continue;
        char *category=span(ask[1].a,ask[v-1].z);if(!category)return false;
        LexSenses categories={0};
        bool recognized=lexicon_nominal_senses(k->lexicon,category,LEX_EN,&categories)&&categories.n&&!categories.limited;
        if(!recognized){free(category);continue;}
        ChatBuf question={0};bool ok=cb_fmt(&question,"What %s",ask[v].a);
        char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));
        if(!parts){free(category);free(question.s);return false;}
        size_t ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);
        for(size_t i=0;i<ns&&ok&&e->n<CHAT_EVIDENCE_MAX;i++){
            char *value=NULL;ok=read_role_clause(k,parts[i],question.s,&value);
            if(value){SpanWord w[96];size_t nw=span_words(value,w,96);
                char *head=nw&&nw<96?span(w[nw-1].a,w[nw-1].z):NULL;LexClassResult cls=LEX_UNOBSERVED;ChatBuf proof={0};
                bool valid=head&&(chat_equal(head,category)||(lexicon_classify(k->lexicon,head,category,&cls,&proof)&&cls==LEX_CONFIRMED));
                free(proof.s);
                if(valid)ok=evidence_add(e,value,"提示資料（主体の作用と語彙上位概念）",parts[i],"reading-typed-subject-v1");
                free(head);free(value);
            }
        }
        for(size_t i=0;i<ns;i++)free(parts[i]);
        free(parts);free(category);free(question.s);
        if(!ok)return false;
        if(e->n>=CHAT_EVIDENCE_MAX){evidence_free(e);break;}
    }
    return true;
}
/* 主語名詞句の表層差を、資料の名詞句が質問の種類と修飾条件を
 * 含意する場合だけ解消する。述語の一致は独立条件で、名詞語彙の
 * 類似度を根拠とした任意の文の採用はしない。 */
static bool read_nominal_entails(const Knowledge*k,const SpanWord*q,size_t nq,const SpanWord*w,size_t nw){
    if(nq<2||nw<2||!span_article(q)||!span_article(w)||nq>nw)return false;
    if(span_subject_description(q,nq,w,nw))return false; /* 既存経路 */
    for(size_t j=1;j<nw;j++)if(span_non_subsective(w+j)){bool retained=false;for(size_t i=1;i<nq;i++)if(span_raw_equal(q+i,w+j))retained=true;if(!retained)return false;}
    for(size_t j=1;j<nw;j++)if(isupper((unsigned char)*w[j].a)||span_preposition(w+j)||strchr(w[j].stem,'\'')||
       span_raw_is(w+j,"not")||span_raw_is(w+j,"other")||span_raw_is(w+j,"another"))return false;
    size_t qi=1;
    for(size_t j=1;j+1<nw&&qi+1<nq;j++)if(span_raw_equal(q+qi,w+j))qi++;
    if(qi+1!=nq)return false;
    char *asked=span(q[nq-1].a,q[nq-1].z),*observed=span(w[nw-1].a,w[nw-1].z);
    if(!asked||!observed){free(asked);free(observed);return false;}
    LexClassResult relation=LEX_UNOBSERVED;ChatBuf fact={0};
    bool ok=lexicon_classify(k->lexicon,observed,asked,&relation,&fact)&&relation==LEX_CONFIRMED;
    if(!ok)ok=lexicon_equivalent(k->lexicon,observed,asked,LEX_EN,LEX_NOUN);
    free(fact.s);free(asked);free(observed);return ok;
}
static bool read_nominal_projection(const Knowledge*k,const char*body,const char*q,Evidence*e,bool polar){
    SpanWord ask[96];size_t nq=span_words(q,ask,96),a=0;
    if(nq<3||nq==96)return true;
    while(a<nq&&a<6&&!read_aux_do(ask+a)&&!read_aux_be(ask+a))a++;
    if(a+2>=nq||a>=6||!span_article(ask+a+1))return true;
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    for(size_t i=0;i<ns&&ok&&!limited;i++){
        const char *source=parts[i];if(!projection_scope(source))continue;
        SpanWord w[256];size_t nw=span_words(source,w,256),start=0;
        if(nw<3||nw==256)continue;
        if(!span_article(w)){const char *comma=strchr(source,',');ReadKind type=RD_STATE;size_t width=0;
            if(!comma||!adjunct(source,&type,&width))continue;
            while(start<nw&&w[start].a<comma)start++;
        }
        if(start>=nw-2||!span_article(w+start))continue;
        for(size_t v=start+2;v<nw&&v<start+9&&ok;v++){
            if(read_clause_boundary(w[start].a,w[v-1].z))break;
            size_t se=v;
            while(se>start+2&&span_adverb(k,w+se-1))se--;
            for(size_t x=a+3;x<=nq&&ok;x++){
                bool copula=read_aux_be(ask+a);
                if(!copula){
                    if(x==nq||!span_finite_action(k,ask+x,false))continue;
                    bool past=span_raw_is(ask+a,"did");
                    bool action_gap=x+1==nq&&span_raw_is(ask+x,"do")&&span_raw_is(ask,"what");
                    if(action_gap){if(!span_finite_action(k,w+v,past))continue;}
                    else if(past?!span_past(k,w+v,ask+x):!span_eq(w+v,ask+x))continue;
                }else if(!read_aux_be(w+v)||!span_raw_equal(ask+a,w+v))continue;
                if(!read_nominal_entails(k,ask+a+1,x-a-1,w+start,se-start))continue;
                char *subject=span(w[start].a,w[se-1].z);if(!subject){ok=false;break;}
                ChatBuf expanded={0};
                ok=cb_addn(&expanded,q,(size_t)(ask[a+1].a-q))&&cb_add(&expanded,subject)&&cb_add(&expanded,ask[x-1].z);
                if(ok)ok=read_projected_candidate(k,source,source,expanded.s,e,polar);
                free(subject);free(expanded.s);if(e->n>=CHAT_EVIDENCE_MAX){limited=true;break;}
            }
            if(limited)break;
        }
    }
    for(size_t i=0;i<ns;i++)free(parts[i]);
    free(parts);if(limited)evidence_free(e);return ok;
}
/* 質問と資料の対応を、語順を保った役割列として観測する。
 * 冠詞や資料側の修飾語が介在しても、明示した意味座標を削らない。
 * 前置詞・否定・数量・主体の境界は別の座標として扱う。 */
static bool read_role_sequence(const SpanWord*q,size_t nq,const SpanWord*w,size_t nw){
    size_t qi=0,wi=0;
    for(;qi<nq;qi++){
        if(span_article(q+qi))continue;
        bool found=false;
        for(;wi<nw;wi++){
            if(read_word_equal(q+qi,w+wi)){wi++;found=true;break;}
            if(span_non_subsective(w+wi)||span_preposition(w+wi)||span_raw_is(w+wi,"of")||span_raw_is(w+wi,"not")||span_raw_is(w+wi,"never")||
               span_raw_is(w+wi,"no")||span_raw_is(w+wi,"only"))return false;
        }
        if(!found)return false;
    }
    return true;
}
static bool read_role_actor_match(const SpanWord*q,size_t nq,const SpanWord*w,size_t nw){
    if(span_subject_description(q,nq,w,nw))return true;
    if(!nq||!nw)return false;
    /* 名称・代名詞の場合、別の名詞句の所有者・修飾者を
       行為主体に置き換えない。 */
    if(pronoun(q[0].stem)||isupper((unsigned char)*q[0].a))return false;
    size_t qa=span_article(q)?1:0,wa=span_article(w)?1:0,head=nw;
    if(qa==nq||wa==nw)return false;
    for(size_t j=wa;j<nw;j++)if(span_preposition(w+j)||span_raw_is(w+j,"of")){head=j;break;}
    if(head<=wa||!span_eq(q+nq-1,w+head-1))return false;
    return read_role_sequence(q+qa,nq-qa,w+wa,head-wa);
}
/* 既存の表層照合で成立していた質問を維持しつつ、
 * 主体名詞句の前置詞の内側だけに現れた名詞を主体にしない。 */
static bool read_actor_scope_compatible(const SpanWord*q,size_t nq,const SpanWord*w,size_t nw){
    if(span_subject(q,nq,w,nw))return true;
    size_t head=nw;
    for(size_t j=1;j<nw;j++)if(span_preposition(w+j)||span_raw_is(w+j,"of")){head=j;break;}
    if(head==nw)return true;
    /* 明示の前置詞を含む名称・名詞句はその全体が対象。 */
    for(size_t j=0;j<nq;j++)if(span_preposition(q+j)||span_raw_is(q+j,"of"))return true;
    bool prefix=false,suffix=false;
    for(size_t j=0;j<nq;j++){
        if(span_article(q+j)||span_stop(q[j].stem))continue;
        for(size_t t=0;t<head;t++)if(span_eq(q+j,w+t))prefix=true;
        for(size_t t=head+1;t<nw;t++)if(span_eq(q+j,w+t))suffix=true;
    }
    /* 明示対象が前置詞句の内部だけにある場合に限り拒否。 */
    return prefix||!suffix;
}
static bool read_role_type(const Knowledge*k,const SpanWord*q,size_t nq,const char*value,bool person){
    if(!person&&!nq)return true;
    SpanWord w[96];size_t nw=span_words(value,w,96);
    if(!nw||nw==96)return false;
    if(nq&&read_role_sequence(q,nq,w,nw))return true;
    if(person&&proper(value))return true;
    char *head=span(w[nw-1].a,w[nw-1].z),*cat=nq?span(q[0].a,q[nq-1].z):chat_dup("person");
    LexClassResult cls=LEX_UNOBSERVED;ChatBuf proof={0};
    bool valid=head&&cat&&lexicon_classify(k->lexicon,head,cat,&cls,&proof)&&cls==LEX_CONFIRMED;
    free(proof.s);free(cat);free(head);return valid;
}
static bool read_role_predicate(const Knowledge*k,const SpanWord*q,const SpanWord*w,unsigned form){
    if(span_inflected(k,w,q,form))return true;
    if(form!=LX_BASE&&span_eq(q,w)&&span_finite_action(k,w,form==LX_PAST))return true;
    char lemma[80];return read_shared_predicate(k,q,LX_BASE,w,form,lemma);
}
/* 述語・主体・客体の独立した列を用いる汎用の穴埋め読解。
 * 質問の残り座標を答えの外側に対応させ、同一の資料文の
 * 無関係な名詞を答えとして採用しない。 */
static bool read_role_alignment(const Knowledge*k,const char*body,const char*question,Evidence*out){
    SpanWord q[96];size_t nq=span_words(question,q,96);
    if(nq<2||nq==96)return true;
    bool person=span_raw_is(q,"who"),typed=span_raw_is(q,"which"),object=span_raw_is(q,"what")||person||typed;
    if(!object)return true;
    size_t aux=1;while(aux<nq&&aux<6&&!read_aux_do(q+aux)&&!read_aux_be(q+aux))aux++;
    bool inverted=aux+2<nq&&aux<6&&read_aux_do(q+aux);
    bool copula=aux+1<nq&&aux<6&&read_aux_be(q+aux);
    size_t predicate=1;
    if(!inverted&&!copula&&typed){
        while(predicate<nq&&predicate<5&&!span_finite_action(k,q+predicate,true)&&!span_finite_action(k,q+predicate,false))predicate++;
    }
    if(!inverted&&!copula&&(predicate>=nq||!projection_finite(k,q+predicate,false)))return true;
    if(!inverted&&!copula&&person&&predicate!=1)return true;
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    for(size_t i=0;i<ns&&ok&&!limited;i++){
        const char *s=parts[i];
        if(!safe_clause(s)||find(s," not ")||find(s," never ")||find(s,"n't")||
           find(s," planned to ")||find(s," tried to ")||find(s," intended to ")||
           find(s," wanted to ")||find(s," hoped to ")||find(s," thought ")||find(s," believed ")||
           find(s," wondered ")||find(s," or "))continue;
        SpanWord w[256];size_t nw=span_words(s,w,256),start=0;
        if(nw<2||nw==256)continue;
        const char *comma=strchr(s,',');
        if(comma){ReadKind kind=RD_STATE;size_t width=0;
            if(adjunct(s,&kind,&width)){while(start<nw&&w[start].a<comma)start++;}
        }
        if(start>=nw-1)continue;
        for(size_t v=start+1;v<nw&&v<start+20&&ok;v++){
            size_t se=v;while(se>start+1&&span_adverb(k,w+se-1))se--;
            if(read_clause_boundary(w[start].a,w[se-1].z))break;
            char *actor=span(w[start].a,w[se-1].z);if(!actor){ok=false;break;}
            if(!safe_subject(actor)||pronoun(actor)){free(actor);continue;}
            /* 名詞句内部の有限節を別の主体に帰属させない。 */
            bool embedded=false;
            for(size_t j=start;j<se;j++)if(span_raw_is(w+j,"who")||span_raw_is(w+j,"which")||span_raw_is(w+j,"that")||span_raw_is(w+j,"and")||span_raw_is(w+j,"or"))embedded=true;
            if(embedded){free(actor);continue;}
            if(!inverted&&!copula){
                bool same=(span_raw_equal(q+predicate,w+v)||span_eq(q+predicate,w+v))&&projection_finite(k,w+v,false);
                if(!same){char lemma[80];same=read_shared_predicate(k,q+predicate,LX_PAST|LX_THIRD|LX_BASE,w+v,LX_PAST|LX_THIRD|LX_BASE,lemma);}
                if(same&&read_role_sequence(q+predicate+1,nq-predicate-1,w+v+1,nw-v-1)&&
                   read_role_type(k,q+1,typed?predicate-1:0,actor,person)){
                    ok=evidence_add(out,actor,"提示資料（述語と主語の役割列照合）",s,"reading-role-alignment-v2");
                }
            }else if(copula&&read_aux_be(w+v)&&span_raw_equal(w+v,q+aux)){
                if(v+1<nw&&read_role_actor_match(q+aux+1,nq-aux-1,w+start,se-start)){
                    size_t z=v+1;while(z<nw&&!read_clause_boundary(w[v+1].a,w[z].a)&&!span_raw_is(w+z,"but")&&!span_raw_is(w+z,"because"))z++;
                    if(z>v+1&&z-v<=16){char *value=span(w[v+1].a,w[z-1].z);
                        if(value&&read_role_type(k,q+1,typed?aux-1:0,value,person))ok=evidence_add(out,value,"提示資料（主語と述語補語の照合）",s,"reading-role-alignment-v2");
                        free(value);}
                }else if(v+1<nw&&read_role_sequence(q+aux+1,nq-aux-1,w+v+1,nw-v-1)&&
                         read_role_type(k,q+1,typed?aux-1:0,actor,person)){
                    /* 補語の先頭名詞句が指定された属性と対応する場合だけ逆照合。 */
                    size_t end=v+1;while(end<nw&&!span_preposition(w+end)&&!read_clause_boundary(w[v+1].a,w[end].a))end++;
                    if(end>v+1&&read_role_sequence(q+aux+1,nq-aux-1,w+v+1,end-v-1))
                        ok=evidence_add(out,actor,"提示資料（補語と主体の逆照合）",s,"reading-role-alignment-v2");
                }
            }else if(inverted&&v+1<nw){
                unsigned form=span_raw_is(q+aux,"did")?LX_PAST:span_raw_is(q+aux,"does")?LX_THIRD:LX_BASE;
                for(size_t x=aux+2;x<nq&&ok&&out->n<CHAT_EVIDENCE_MAX;x++){
                    if(!read_role_actor_match(q+aux+1,x-aux-1,w+start,se-start)||!read_role_predicate(k,q+x,w+v,form))continue;
                    size_t begin=v+1;
                    while(begin<nw&&span_adverb(k,w+begin)&&!span_article(w+begin))begin++;
                    if(begin>=nw||span_preposition(w+begin)||pronoun(w[begin].stem))continue;
                    size_t z=begin+1;
                    while(z<nw&&!read_clause_boundary(w[z-1].z,w[z].a)&&!span_preposition(w+z)&&
                          !span_raw_is(w+z,"who")&&!span_raw_is(w+z,"which")&&!span_raw_is(w+z,"that"))z++;
                    if(x+1<nq&&!read_role_sequence(q+x+1,nq-x-1,w+z,nw-z))continue;
                    if(z-begin>16)continue;
                    char *value=span(w[begin].a,w[z-1].z);
                    if(value&&read_role_type(k,q+1,typed?aux-1:0,value,person))ok=evidence_add(out,value,"提示資料（主体・述語・客体の役割列照合）",s,"reading-role-alignment-v2");
                    free(value);
                }
            }
            free(actor);if(out->n>=CHAT_EVIDENCE_MAX){limited=true;break;}
        }
    }
    for(size_t i=0;i<ns;i++)free(parts[i]);
    free(parts);if(limited)evidence_free(out);return ok;
}
bool reading_expanded_query(const Knowledge *k,const char *body,const char *question,Evidence *e,bool *polar){
    *polar=false;
    SpanWord q[96];size_t nq=span_words(question,q,96);
    if(nq<2||nq==96)return true;
    bool is_polar=read_aux_do(q)||read_aux_be(q);
    bool wh=span_raw_is(q,"who")||span_raw_is(q,"what")||span_raw_is(q,"when")||
            span_raw_is(q,"where")||span_raw_is(q,"why")||span_raw_is(q,"how")||span_raw_is(q,"which");
    {
        /* Interrogative contractions are grammatical alternatives, not
           distinct entities. For ambiguous 's, require independently
           grounded agreement or a unique candidate across both readings. */
        static const char *const heads[]={"what","who","where","when","why","how"};
        for(size_t j=0;j<sizeof heads/sizeof *heads;j++){
            size_t n=strlen(heads[j]);if(!at(question,heads[j]))continue;
            const char *tail=question+n;size_t width=at(tail,"'s ")?3:at(tail,"’s ")?5:0;
            if(!width)continue;
            const char *const aux[]={" is "," has "};bool ok=true;
            for(size_t a=0;a<2&&ok;a++){
                ChatBuf expanded={0};ok=cb_add(&expanded,heads[j])&&cb_add(&expanded,aux[a])&&cb_add(&expanded,tail+width);
                Evidence local={0};bool pp=false;
                if(ok)ok=reading_expanded_query(k,body,expanded.s,&local,&pp);
                if(ok&&!local.n){char *focus=NULL;ok=reading_span_query(k,body,expanded.s,&local,&focus);free(focus);}
                for(size_t i=0;i<local.n&&ok;i++){
                    const MdDecisionEvidence *item=&local.e[i];ok=evidence_add(e,item->value,item->origin,item->document,item->version);
                }
                evidence_free(&local);free(expanded.s);
            }
            return ok;
        }
    }
    if(!wh&&!is_polar)return true;
    if(is_polar){if(!read_alternative_query(k,body,question,e))return false;if(e->n)return true;}
    if(!is_polar){if(!read_attribute_query(k,body,question,e))return false;if(e->n)return true; if(!reading_nominal_gap(k,body,question,e))return false;if(e->n)return true;}
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t n=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true;
    for(size_t j=0;j<n&&ok;j++){
        const char *s=parts[j];if(!safe_clause(s))continue;
        if(j&&e->n<CHAT_EVIDENCE_MAX)ok=read_pronoun_projection(k,parts[j-1],s,question,e,is_polar);
        if(!ok)break;
        /* New role extraction operates on the original, unabridged text. */
        char *role=NULL;
        if(!is_polar){
            ok=read_role_clause(k,s,question,&role);
            if(ok&&role&&e->n<CHAT_EVIDENCE_MAX)ok=evidence_add(e,role,"提示資料（明示された役割）",s,"reading-role-clause-v1");
            free(role);
        }
        /* A semicolon or an adversative coordinating conjunction
           can separate independent asserted clauses. A conditional,
           report, subordinate or negated source is not simplified. */
        if(!ok||find(s," that ")||find(s," because ")||find(s," while ")||find(s," when ")||
           find(s," not ")||find(s," never ")||find(s,"n't")||at(s,"after ")||at(s,"before "))continue;
        const char *begin=s;
        for(const char *p=s;;p++){
            size_t width=*p==';'?1:at(p,", and ")?6:at(p,", but ")?6:at(p,", yet ")?6:0;
            if(!*p||width){
                if(begin!=s||width){
                    char *clause=span(begin,p);
                    if(!clause){ok=false;break;}
                    ok=read_projected_candidate(k,clause,s,question,e,is_polar);free(clause);
                    if(!ok)break;
                }
                if(!*p)break;
                p+=width-1;begin=p+1;
            }
        }
        /* Preposed temporal/locative adjunct: the clause itself is still
           asserted. Source time/place is not dropped for WHERE/WHEN. */
        ReadKind type=RD_STATE;size_t width=0;
        const char *v=adjunct(s,&type,&width),*comma=strchr(s,',');
        if(ok&&v&&comma&&comma>v&&!span_raw_is(q,"where")&&!span_raw_is(q,"when")&&!is_polar){
            char *clause=chat_trim(comma+1);
            if(!clause)ok=false;
            else{ok=read_projected_candidate(k,clause,s,question,e,false);free(clause);}
        }
    }
    for(size_t j=0;j<n;j++)free(parts[j]);
    free(parts);if(e->n>=CHAT_EVIDENCE_MAX)evidence_free(e);if(ok&&e->n)*polar=is_polar;
    if(ok&&!e->n){ok=read_composite_projection(k,body,question,e,is_polar);if(ok&&e->n)*polar=is_polar;}
    if(ok&&!e->n){ok=read_temporal_projection(k,body,question,e,is_polar);if(ok&&e->n)*polar=is_polar;}
    if(ok&&!e->n){ok=read_appositive_projection(k,body,question,e,is_polar);if(ok&&e->n)*polar=is_polar;}
    if(ok&&!e->n&&!is_polar)ok=reading_dialogue_quote(k,body,question,e);
    if(ok&&!e->n&&!is_polar)ok=read_lexical_projection(k,body,question,e);
    if(ok&&!e->n&&!is_polar)ok=read_grounded_adjunct(k,body,question,e,false);
    if(ok&&!e->n)ok=read_pronoun_coordinate(k,body,question,e,polar);
    if(ok&&!e->n){ok=read_actor_chain(k,body,question,e,is_polar);if(ok&&e->n)*polar=is_polar;}
    if(ok&&!e->n){ok=read_name_projection(k,body,question,e,is_polar);if(ok&&e->n)*polar=is_polar;}
    if(ok&&!e->n&&!is_polar)ok=read_typed_subject(k,body,question,e);
    if(ok&&!e->n){ok=read_nominal_projection(k,body,question,e,is_polar);if(ok&&e->n)*polar=is_polar;}
    if(ok&&!e->n&&!is_polar)ok=read_role_alignment(k,body,question,e);
    if(ok&&!e->n&&!is_polar)ok=read_grounded_adjunct(k,body,question,e,true);
    return ok;
}

/* A passage may contain a long, incompletely parsed proposition. Extract
 * explicitly marked semantic coordinates independently of a full parse.
 * A question's content anchors must all align to the same proposition
 * and the returned span must have the requested grammatical role. */
typedef enum { LOCAL_NONE,LOCAL_TIME,LOCAL_PLACE,LOCAL_REASON,LOCAL_METHOD,LOCAL_COUNT,LOCAL_OBJECT,LOCAL_SUBJECT,LOCAL_DESC } LocalRole;
static bool local_function(const SpanWord*w){
    static const char*const f[]={"what","where","when","why","which","who","whom","how","many","much","kind","type","sort","did","do","does","was","were","is","are","am","been","be","a","an","the","of","to","in","on","at","by","from","for","with","and","it","he","she","they","him","her","his","their","its","this","that","there","have","has","had"};
    for(size_t i=0;i<sizeof f/sizeof *f;i++)if(span_raw_is(w,f[i]))return true;
    return false;
}
static bool local_word(const Knowledge*k,const SpanWord*x,const SpanWord*y){
    if(span_raw_equal(x,y))return true;
    char *a=span(x->a,x->z),*b=span(y->a,y->z);if(!a||!b){free(a);free(b);return false;}
    for(char*p=a;*p;p++)*p=(char)tolower((unsigned char)*p);
    for(char*p=b;*p;p++)*p=(char)tolower((unsigned char)*p);
    bool ok=lexical_noun_equal(a,b)||span_inflected(k,x,y,LX_PAST|LX_PART|LX_THIRD|LX_ING)||span_inflected(k,y,x,LX_PAST|LX_PART|LX_THIRD|LX_ING);
    if(!ok&&!isupper((unsigned char)*x->a)&&!isupper((unsigned char)*y->a)){
        /* A shared dictionary sense is permitted only between the same
           part of speech. Named entities are never synonym-substituted. */
        for(unsigned pos=LEX_NOUN;pos<=LEX_ADV&&!ok;pos++){
            LexSenses as={0},bs={0};
            if(!lexicon_senses(k->lexicon,a,LEX_EN,pos,&as)||!lexicon_senses(k->lexicon,b,LEX_EN,pos,&bs)||as.limited||bs.limited)continue;
            if(as.n==1&&bs.n==1&&as.id[0]==bs.id[0])ok=true;
        }
    }
    free(a);free(b);return ok;
}
/* A verb's surface inflection is not its semantic concept. Compare
 * lexical verb senses after morphological compilation, and use the
 * already-bound actor and remaining role arguments to constrain the
 * candidate reading. Multiple incompatible answers remain competing
 * evidence; no most-frequent dictionary meaning is installed. */
/* Directional generalization of actions. A source specialization may
 * satisfy a generic action question; the inverse does not follow.
 * These are lexical concept relations, not world facts or answers. */
static bool local_event_subtype(const char*q,const char*s){
    static const struct {const char*general,*specific;} relations[]={
        {"go","walk"},{"go","run"},{"go","travel"},{"go","drive"},{"go","ride"},{"go","fly"},{"go","sail"},{"go","head"},{"go","proceed"},{"go","return"},{"go","arrive"},
        {"move","walk"},{"move","run"},{"move","travel"},{"move","drive"},{"move","ride"},{"move","fly"},{"move","sail"},{"move","crawl"},{"move","climb"},
        {"get","receive"},{"get","obtain"},{"get","acquire"},{"get","buy"},{"get","collect"},{"get","retrieve"},
        {"make","create"},{"make","produce"},{"make","construct"},{"make","build"},{"make","manufacture"},
        {"say","reply"},{"say","answer"},{"say","respond"},{"say","whisper"},{"say","shout"},{"say","exclaim"},{"say","remark"},{"say","announce"},
        {"speak","talk"},{"speak","converse"},{"speak","address"},{"help","assist"},{"help","aid"},{"give","donate"},{"give","present"},
        {"eat","consume"},{"drink","sip"},{"look","glance"},{"look","stare"},{"look","gaze"},
        {"see","notice"},{"see","observe"},{"see","spot"},{"work","labor"},{"work","labour"},
        {"leave","depart"},{"arrive","reach"},{"start","begin"},{"finish","complete"},{"stop","cease"}
    };
    for(size_t i=0;i<sizeof relations/sizeof *relations;i++)if(chat_equal(q,relations[i].general)&&chat_equal(s,relations[i].specific))return true;
    return false;
}
static bool local_predicate_align(const Knowledge*k,const SpanWord*query,const SpanWord*source){
    if(local_word(k,query,source))return true;
    char*x=span(query->a,query->z),*y=span(source->a,source->z);if(!x||!y){free(x);free(y);return false;}
    LexVerbs a={0},b={0};bool ok=lexical_verbs(k,x,&a)&&lexical_verbs(k,y,&b)&&!a.limited&&!b.limited;
    free(x);free(y);if(!ok)return false;
    uint32_t chosen=0;bool found=false;
    for(size_t i=0;i<a.count;i++)for(size_t j=0;j<b.count;j++){
        if(!a.candidates[i].known||!b.candidates[j].known)continue;
        if(local_event_subtype(a.candidates[i].lemma,b.candidates[j].lemma)||lexicon_verb_entails(k->lexicon,b.candidates[j].lemma,a.candidates[i].lemma))return true;
        LexSenses as={0},bs={0};
        if(!lexicon_senses(k->lexicon,a.candidates[i].lemma,LEX_EN,LEX_VERB,&as)||!lexicon_senses(k->lexicon,b.candidates[j].lemma,LEX_EN,LEX_VERB,&bs)||as.limited||bs.limited)continue;
        for(size_t u=0;u<as.n;u++)for(size_t v=0;v<bs.n;v++)if(as.id[u]==bs.id[v]){
            if(found&&chosen!=as.id[u])return false;
            found=true;chosen=as.id[u];
        }
    }
    return found;
}
static bool local_same_np(const Knowledge*k,const SpanWord*q,size_t qn,const SpanWord*w,size_t wn){
    while(qn&&span_article(q)){q++;qn--;}while(wn&&span_article(w)){w++;wn--;}
    if(!qn||!wn)return false;
    if(qn==wn){
        bool match=true;for(size_t j=0;j<qn;j++)if(!local_word(k,q+j,w+j)){match=false;break;}if(match)return true;
    }
    if(span_subject_description(q,qn,w,wn))return true;
    if(qn==1&&isupper((unsigned char)*q->a)&&isupper((unsigned char)*w->a)&&!pronoun(q->stem)){
        bool all_names=true,found=false;
        for(size_t j=0;j<wn;j++){if(!isupper((unsigned char)*w[j].a))all_names=false;if(span_raw_equal(q,w+j))found=true;}
        if(all_names&&found)return true;
    }
    if(qn==1&&wn>=1&&!isupper((unsigned char)*q->a)&&!isupper((unsigned char)*w->a)){
        for(size_t j=0;j<wn;j++)if(span_non_subsective(w+j))return false;
        char*source=span(w[wn-1].a,w[wn-1].z),*target=span(q->a,q->z);LexClassResult cls=LEX_UNOBSERVED;
        bool confirmed=source&&target&&lexicon_classify(k->lexicon,source,target,&cls,NULL)&&cls==LEX_CONFIRMED;
        free(source);free(target);if(confirmed)return true;
    }
    return false;
}
static bool local_proposition(const char*s){
    if(!safe_clause(s)||at(s,"if ")||at(s,"unless ")||at(s,"whether ")||
       find(s," not ")||find(s," never ")||find(s,"n't"))return false;
    const char*const forbidden[]={" thought "," thinks "," believed "," believes "," hoped "," hoped to "," wanted to "," planned to "," tried to "," imagined "," wondered "," supposed "," seemed "," heard that "," learned that "," claimed "," may "," might "," could "," would "," should "," rather than "," instead of "};
    for(size_t j=0;j<sizeof forbidden/sizeof *forbidden;j++)if(find(s,forbidden[j]))return false;
    return true;
}
static bool local_prep(const SpanWord*w){
    static const char*const p[]={"in","on","at","to","from","near","by","of","with","for","into","onto","inside","outside","under","over","through","across","beside","behind","during","since","until","before","after","because","while","when","as","but","yet","and","or","if","which","who","that"};
    for(size_t i=0;i<sizeof p/sizeof *p;i++)if(span_raw_is(w,p[i]))return true;
    return false;
}
static bool local_finite(const Knowledge*k,const SpanWord*w){
    return read_aux_be(w)||span_finite_action(k,w,true)||span_inflected(k,w,w,LX_THIRD);
}
static bool local_anchor_match(const Knowledge*k,const SpanWord*q,size_t a,size_t z,const SpanWord*w,size_t b,size_t e,size_t*count){
    *count=0;
    for(size_t i=a;i<z;i++){
        if(local_function(q+i))continue;
        bool found=false;
        for(size_t j=b;j<e;j++)if(local_word(k,q+i,w+j)||local_predicate_align(k,q+i,w+j)){found=true;break;}
        if(!found)return false;
        (*count)++;
    }
    return true;
}
static size_t local_end(const SpanWord*w,size_t from,size_t n,bool keep_of,bool keep_and){
    size_t j=from;
    for(;j<n;j++){
        if(j>from&&read_clause_boundary(w[j-1].z,w[j].a))break;
        if(j>from&&local_prep(w+j)&&!(keep_of&&span_raw_is(w+j,"of"))&&!(keep_and&&span_raw_is(w+j,"and")))break;
    }
    return j;
}
static bool local_tail_match(const Knowledge*k,const SpanWord*q,size_t a,size_t z,const SpanWord*w,size_t b,size_t e){
    if(a==z)return true;
    if(b>=e)return false;
    for(size_t i=a;i<z;i++){
        bool found=false;
        for(;b<e;b++)if(local_word(k,q+i,w+b)){found=true;b++;break;}
        if(!found){
            if(span_article(q+i))continue;
            return false;
        }
    }
    return true;
}
static bool local_typed_name(const Knowledge*k,const SpanWord*w,size_t a,size_t z,const SpanWord*q,size_t ca,size_t cz){
    if(a>=z)return false;
    if(ca>=cz)return true;
    const SpanWord*head=w+z-1,*cat=q+cz-1;
    if(local_word(k,head,cat))return true;
    char*x=span(head->a,head->z),*y=span(cat->a,cat->z);if(!x||!y){free(x);free(y);return false;}
    LexClassResult cls=LEX_UNOBSERVED;bool ok=lexicon_classify(k->lexicon,x,y,&cls,NULL)&&cls==LEX_CONFIRMED;
    free(x);free(y);return ok;
}
static bool local_person(const Knowledge*k,const SpanWord*w,size_t a,size_t z){
    if(a>=z)return false;
    if(isupper((unsigned char)*w[a].a)&&!span_article(w+a)&&!pronoun(w[a].stem))return true;
    char*x=span(w[z-1].a,w[z-1].z);if(!x)return false;
    LexSenses narrowed={0};bool ok=lexicon_narrow(k->lexicon,x,"person",&narrowed)&&narrowed.n&&!narrowed.limited;free(x);return ok;
}
static bool local_add(Evidence*e,const SpanWord*w,size_t a,size_t z,const char*source,LocalRole role){
    if(a>=z||z-a>24||w[z-1].z-w[a].a>220)return true;
    if((role==LOCAL_OBJECT||role==LOCAL_SUBJECT||role==LOCAL_DESC)&&pronoun(w[a].stem)&&a+1==z)return true;
    if(e->n==CHAT_EVIDENCE_MAX)return true;
    char*v=span_clean(w[a].a,w[z-1].z);if(!v)return false;
    bool ok=evidence_add(e,v,"提示資料（質問の意味座標に対応する原文範囲）",source,"reading-local-coordinate-v1");free(v);return ok;
}
/* A predicate lexically embedded in intention, expectation or
 * reported content cannot be promoted by a loose nominal match.
 * Inspect the portion of the candidate clause before its predicate.
 * A governing verb at the requested predicate itself remains eligible. */
static bool local_scope_asserted(const Knowledge*k,const SpanWord*w,size_t a,size_t v){
    for(size_t j=a+1;j<v;j++){
        char*word=span(w[j].a,w[j].z);if(!word)return false;
        LexVerbs f={0};bool known=lexical_verbs(k,word,&f)&&!f.limited;free(word);
        if(!known)continue;
        for(size_t h=0;h<f.count;h++){
            const LexVerb*x=&f.candidates[h];
            if(!x->known||!(x->forms&(LX_PAST|LX_THIRD|LX_BASE)))continue;
            const char*const governors[]={"want","wish","hope","intend","plan","expect","suppose","imagine","believe","think","suspect","consider","ask","order","tell","request","require","try","promise","decide","suggest","say","report","claim","deny"};
            for(size_t k2=0;k2<sizeof governors/sizeof *governors;k2++)
                if(chat_equal(x->lemma,governors[k2]))return false;
        }
    }
    return true;
}
/* Manner adverbs describe how a performed action proceeds, distinct
 * from its time, frequency, certainty or discourse position. */
static bool local_manner(const SpanWord*w){
    static const char*const terms[]={"quickly","slowly","carefully","carelessly","quietly","loudly","softly","gently","roughly","smoothly","steadily","rapidly","swiftly","easily","badly","well","happily","sadly","angrily","calmly","eagerly","reluctantly","patiently","politely","rudely","silently","noisily","gracefully","awkwardly","deliberately","accidentally","skillfully","skilfully","firmly","loosely","tightly","closely","openly","secretly","briskly","cautiously","fearfully","boldly","cheerfully","nervously","desperately","frantically"};
    for(size_t j=0;j<sizeof terms/sizeof *terms;j++)if(span_raw_is(w,terms[j]))return true;
    return false;
}
static bool local_question_clause(const Knowledge*k,const SpanWord*q,size_t nq,const SpanWord*w,size_t nw,
    size_t a,size_t v,size_t pe,size_t z,const char*source,LocalRole role,size_t aux,size_t ca,size_t cz,Evidence*e){
    if(a>=v||v>=z||pe>z||a>=nw||z>nw||!local_scope_asserted(k,w,a,v))return true;
    bool person=span_raw_is(q,"who");
    size_t as=a,ae=v;while(ae>as+1&&span_adverb(k,w+ae-1))ae--;
    if(read_clause_boundary(w[as].a,w[ae-1].z))return true;
    char*subject=span(w[as].a,w[ae-1].z);if(!subject)return false;
    bool subject_ok=safe_subject(subject)&&!at(subject,"there ")&&!at(subject,"then ");free(subject);if(!subject_ok)return true;
    if(role==LOCAL_SUBJECT){
        size_t qp=cz;
        if(qp>=nq||!local_predicate_align(k,q+qp,w+v)||!local_tail_match(k,q,qp+1,nq,w,pe,z))return true;
        if(person&&!local_person(k,w,as,ae))return true;
        if(!local_typed_name(k,w,as,ae,q,ca,cz))return true;
        return local_add(e,w,as,ae,source,role);
    }
    if(aux>=nq||aux+1>=nq)return true;
    bool copula=read_aux_be(q+aux),do_aux=read_aux_do(q+aux);
    if(!copula&&!do_aux)return true;
    for(size_t p=aux+2;p<=nq;p++){
        if(!local_same_np(k,q+aux+1,p-aux-1,w+as,ae-as))continue;
        size_t tail=p;
        if(do_aux){
            if(p==nq||!span_finite_action(k,q+p,false))continue;
            if(role==LOCAL_OBJECT&&p+1==nq&&span_raw_is(q+p,"do")){
                if(!local_finite(k,w+v)||pe>z||find(w[v].a," or "))continue;
                if(!local_add(e,w,v,z,source,LOCAL_OBJECT))return false;
                continue;
            }
            if(!local_predicate_align(k,q+p,w+pe-1))continue;
            bool past=span_raw_is(q+aux,"did");
            if(past&&!(span_finite_action(k,w+pe-1,true)||(pe>v+1&&span_raw_is(w+v,"had"))||span_raw_equal(w+pe-1,q+p)))continue;
            if(!past&&span_inflected(k,w+pe-1,q+p,LX_PAST)&&!span_raw_equal(w+pe-1,q+p))continue;
            tail=p+1;
        }else{
            if(!read_aux_be(w+v)||!span_raw_equal(q+aux,w+v))continue;
            if(pe>v+1){if(p==nq||!local_word(k,q+p,w+pe-1))continue;tail=p+1;}
        }
        if(role==LOCAL_OBJECT||role==LOCAL_DESC){
            if(pe>=z)continue;
            /* A stranded preposition in the question selects its
               dependent, not the whole predicative complement. */
            if(tail+1==nq&&local_prep(q+tail)&&span_raw_equal(q+tail,w+pe)&&pe+1<z){
                size_t end=local_end(w,pe+1,z,true,false);
                if(end>pe+1&&local_typed_name(k,w,pe+1,end,q,ca,cz)&&(!person||local_person(k,w,pe+1,end)))
                    if(!local_add(e,w,pe+1,end,source,role))return false;
                continue;
            }
            if(local_prep(w+pe))continue;
            size_t end=local_end(w,pe,z,true,false);
            /* In a two-object construction retain the explicitly
               constrained suffix and return only the missing operand. */
            if(tail<nq){
                size_t hit=SIZE_MAX;
                for(size_t j=pe+1;j<z;j++)if(local_tail_match(k,q,tail,nq,w,j,z)){if(hit!=SIZE_MAX){hit=SIZE_MAX;break;}hit=j;}
                if(hit==SIZE_MAX)continue;
                if(hit<end)end=hit;
            }
            if(end<=pe||!local_typed_name(k,w,pe,end,q,ca,cz)||(person&&!local_person(k,w,pe,end)))continue;
            if(!local_add(e,w,pe,end,source,role))return false;
            continue;
        }
        if(role==LOCAL_COUNT){
            for(size_t j=pe;j+1<z;j++){
                size_t number=0;const char*rest=NULL;char*amount=NULL;
                if(!quantity_prefix(w[j].a,&number,&rest,&amount)||!rest){free(amount);continue;}
                size_t h=j+1;while(h<z&&w[h].a<rest)h++;
                if(h>=z||cz<=ca||!local_word(k,q+cz-1,w+h)){free(amount);continue;}
                if(tail<nq&&!local_tail_match(k,q,tail,nq,w,pe,j)&&!local_tail_match(k,q,tail,nq,w,h+1,z)){free(amount);continue;}
                bool ok=e->n==CHAT_EVIDENCE_MAX||evidence_add(e,amount,"提示資料（数量と対象の明示関係）",source,"reading-local-quantity-v1");free(amount);if(!ok)return false;
            }
            continue;
        }
        if(role==LOCAL_METHOD&&tail==nq&&ae<v&&local_manner(w+v-1)){
            if(!local_add(e,w,v-1,v,source,role))return false;
        }
        /* A modifier is tied to the requested event: the remaining
           question arguments must precede it or be independently aligned. */
        for(size_t j=pe;j<z;j++){
            if(j>pe&&(span_raw_is(w+j,"and")||span_raw_is(w+j,"but")||span_raw_is(w+j,"yet")))break;
            bool time=role==LOCAL_TIME,place=role==LOCAL_PLACE,reason=role==LOCAL_REASON,method=role==LOCAL_METHOD;
            if(!time&&!place&&!reason&&!method)continue;
            size_t start=j,end=j+1;bool match=false;
            ReadKind type=RD_STATE;size_t width=0;const char*adj=adjunct(w[j].a,&type,&width);
            if(time&&adj&&type==RD_TIME){match=true;start=j;while(start<z&&w[start].a<adj)start++;}
            if(place&&adj&&type==RD_PLACE&&width){match=true;start=j;while(start<z&&w[start].a<adj)start++;}
            if(place&&span_raw_is(w+j,"from")&&j+1<z){match=true;start=j+1;}
            if(place&&(span_raw_is(w+j,"to")||span_raw_is(w+j,"into")||span_raw_is(w+j,"onto")||span_raw_is(w+j,"near")||span_raw_is(w+j,"inside")||span_raw_is(w+j,"outside")||span_raw_is(w+j,"beside"))&&j+1<z&&(!span_finite_action(k,w+j+1,false)||isupper((unsigned char)*w[j+1].a)||span_article(w+j+1))){match=true;start=j+1;}
            if(reason&&span_raw_is(w+j,"because")&&j+1<z){match=true;start=j+1;}
            if(reason&&j+2<z&&span_raw_is(w+j,"in")&&span_raw_is(w+j+1,"order")&&span_raw_is(w+j+2,"to")){match=true;start=j+2;}
            if(reason&&j+1<z&&span_raw_is(w+j,"so")&&span_raw_is(w+j+1,"that")){match=true;start=j+2;}
            if(method&&(span_raw_is(w+j,"by")||span_raw_is(w+j,"with")||span_raw_is(w+j,"using"))&&j+1<z){match=true;start=j+1;}
            if(method&&span_adverb(k,w+j)&&!local_function(w+j)&&tail==nq&&(j+1==z||(j==pe&&local_manner(w+j)))){
                if(!local_add(e,w,j,j+1,source,role))return false;
            }
            if(!match||start>=z)continue;
            size_t suffix=tail;bool explicit_prep=tail<nq&&local_prep(q+nq-1)&&nq-tail==1;
            if(explicit_prep&&!span_raw_equal(q+nq-1,w+j))continue;
            if(!explicit_prep&&suffix<nq&&!local_tail_match(k,q,suffix,nq,w,pe,j))continue;
            end=reason?z:local_end(w,start,z,true,false);
            if(end<=start)continue;
            if(!reason&&end-start>12)continue;
            if(!local_add(e,w,start,end,source,role))return false;
        }
    }
    return true;
}
static bool reading_local_query(const Knowledge*k,const char*body,const char*question,Evidence*e){
    SpanWord q[96];size_t nq=span_words(question,q,96);if(nq<3||nq==96||!chat_is_english(question))return true;
    LocalRole role=LOCAL_NONE;size_t ca=1,cz=1,aux=1;
    if(span_raw_is(q,"where"))role=LOCAL_PLACE;
    else if(span_raw_is(q,"when"))role=LOCAL_TIME;
    else if(span_raw_is(q,"why"))role=LOCAL_REASON;
    else if(span_raw_is(q,"how")&&span_raw_is(q+1,"many")){role=LOCAL_COUNT;ca=aux=2;}
    else if(span_raw_is(q,"how"))role=LOCAL_METHOD;
    else if(span_raw_is(q,"what")||span_raw_is(q,"which")||span_raw_is(q,"who"))role=LOCAL_OBJECT;
    else return true;
    if(find(question," or ")||find(question," not ")||find(question," never ")||find(question," before ")||find(question," after "))return true;
    while(aux<nq&&!read_aux_do(q+aux)&&!read_aux_be(q+aux))aux++;
    if(aux==nq&&role==LOCAL_OBJECT){
        size_t p=1;while(p<nq&&!local_finite(k,q+p))p++;
        if(p==nq)return true;
        role=LOCAL_SUBJECT;cz=p;
    }else if(aux==nq)return true;
    else if(aux>ca){cz=aux;
        if(role==LOCAL_OBJECT&&(span_raw_is(q+ca,"year")||span_raw_is(q+ca,"date")||span_raw_is(q+ca,"month")||span_raw_is(q+ca,"day")))role=LOCAL_TIME;
        else if(role==LOCAL_OBJECT&&(span_raw_is(q+ca,"place")||span_raw_is(q+ca,"location")))role=LOCAL_PLACE;
    }
    if(role==LOCAL_OBJECT&&aux<nq&&read_aux_be(q+aux))role=LOCAL_DESC;
    if(role==LOCAL_OBJECT&&cz>ca+2&&(span_raw_is(q+ca,"kind")||span_raw_is(q+ca,"type")||span_raw_is(q+ca,"sort"))&&span_raw_is(q+ca+1,"of"))ca+=2;
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t n=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    for(size_t j=0;j<n&&ok&&!limited;j++){
        const char*s=parts[j];if(!local_proposition(s)||strchr(s,'?'))continue;
        SpanWord w[256];size_t nw=span_words(s,w,256);if(nw<2||nw==256)continue;
        /* A lightweight anchor check prevents unrelated clauses from
           competing when no question content is present at all. Gap
           resolution below is still mandatory. */
        size_t anchors=0;
        if(!local_anchor_match(k,q,aux<nq?aux+1:cz,nq,w,0,nw,&anchors)||(!anchors&&role!=LOCAL_PLACE&&role!=LOCAL_TIME))continue;
        for(size_t a=0;a+1<nw&&ok;a++){
            if(a){
                const char*prev=w[a-1].z;while(prev<w[a].a&&isspace((unsigned char)*prev))prev++;
                if(*prev!=';'&&!(a==1&&(span_raw_is(w,"then")||span_raw_is(w,"later")||span_raw_is(w,"finally")))&&
                   !(*prev==','&&(span_raw_is(w,"in")||span_raw_is(w,"on")||span_raw_is(w,"at")||span_raw_is(w,"after")||span_raw_is(w,"before"))))continue;
            }
            size_t z=nw;
            for(size_t h=a+1;h<nw;h++){
                const char*p=w[h-1].z;while(p<w[h].a&&isspace((unsigned char)*p))p++;
                if(*p==';'){z=h;break;}
            }
            for(size_t v=a+1;v<z&&v<=a+20&&ok;v++){
                if(read_clause_boundary(w[a].a,w[v-1].z))break;
                if(!local_finite(k,w+v)&&!span_finite_action(k,w+v,false))continue;
                size_t pe=v+1;
                if(read_aux_be(w+v)||span_raw_is(w+v,"had")||span_raw_is(w+v,"has")||span_raw_is(w+v,"have")){
                    if(pe<z){
                        LexVerbs f={0};char*word=span(w[pe].a,w[pe].z);if(!word){ok=false;break;}
                        LexVerb selected={0};bool verbal=lexical_verbs(k,word,&f)&&lexical_select(&f,LX_PART|LX_ING,NULL,&selected)&&selected.known;free(word);
                        if(verbal)pe++;
                    }
                }
                ok=local_question_clause(k,q,nq,w,nw,a,v,pe,z,s,role,aux,ca,cz,e);
                if(e->n>=CHAT_EVIDENCE_MAX)limited=true;
            }
        }
    }
    for(size_t j=0;j<n;j++)free(parts[j]);
    free(parts);
    if(limited)evidence_free(e);
    return ok;
}
/* Recover a nominal gap in an asserted matrix, including an apposition
 * and a coordinated predicate. The known subject and predicate are
 * checked at their respective positions, and question suffix operands
 * are not mistaken for the missing answer. */
static bool gap_subject_link(const Knowledge*k,const SpanWord*w,size_t end,size_t verb){
    if(end>verb)return false;
    bool modifier=true;
    for(size_t i=end;i<verb;i++)if(!span_adverb(k,w+i)&&!read_aux_be(w+i)&&!span_raw_is(w+i,"had")&&!span_raw_is(w+i,"has")&&!span_raw_is(w+i,"have")&&!read_aux_do(w+i))modifier=false;
    if(modifier)return true;
    const char*p=w[end-1].z;while(p<w[end].a&&isspace((unsigned char)*p))p++;
    const char*r=w[verb-1].z;while(r<w[verb].a&&isspace((unsigned char)*r))r++;
    if(*p==','&&*r==',')return true;
    size_t c=verb;while(c>end&&span_adverb(k,w+c-1))c--;
    if(c<=end||(!span_raw_is(w+c-1,"and")&&!span_raw_is(w+c-1,"but")&&!span_raw_is(w+c-1,"yet")))return false;
    bool finite=false;
    for(size_t i=end;i+1<c;i++){
        if(span_raw_is(w+i,"that")||span_raw_is(w+i,"if")||span_raw_is(w+i,"whether")||span_raw_is(w+i,"or")||span_raw_is(w+i,"wanted")||span_raw_is(w+i,"hoped")||span_raw_is(w+i,"tried"))return false;
        if(local_finite(k,w+i)||span_finite_action(k,w+i,true))finite=true;
    }
    return finite;
}
static bool gap_answer(const Knowledge*k,const SpanWord*q,size_t nq,size_t tail,const SpanWord*w,size_t from,size_t end,size_t*start,size_t*stop){
    if(from>=end)return false;
    if(tail<nq&&span_particle(q+tail)&&span_raw_equal(q+tail,w+from)){tail++;from++;}
    if(tail+1==nq&&span_preposition(q+tail)){
        size_t found=SIZE_MAX;
        for(size_t j=from;j+1<end;j++)if(span_raw_equal(q+tail,w+j)){if(found!=SIZE_MAX)return false;found=j;}
        if(found==SIZE_MAX)return false;
        from=found+1;tail++;
    }
    if(from>=end||local_prep(w+from))return false;
    size_t z=local_end(w,from,end,true,false);
    if(tail<nq){
        size_t hit=SIZE_MAX;
        for(size_t i=from+1;i<end;i++)if(local_tail_match(k,q,tail,nq,w,i,end)&&local_word(k,q+tail,w+i)){
            if(hit!=SIZE_MAX)return false;
            hit=i;
        }
        if(hit==SIZE_MAX)return false;
        if(hit<z)z=hit;
    }
    if(z<=from||z-from>22)return false;
    *start=from;*stop=z;return true;
}
static bool reading_clause_gap_query(const Knowledge*k,const char*body,const char*question,Evidence*e){
    SpanWord q[96];size_t n=span_words(question,q,96);
    if(n<3||n==96||(!span_raw_is(q,"what")&&!span_raw_is(q,"which")&&!span_raw_is(q,"who")))return true;
    if(find(question," or ")||find(question," not ")||find(question," never ")||find(question," before ")||find(question," after "))return true;
    size_t aux=1;while(aux<n&&!read_aux_do(q+aux)&&!read_aux_be(q+aux))aux++;
    bool subject_gap=aux==n,person=span_raw_is(q,"who");
    size_t ca=1,cz=subject_gap?1:aux;
    if(cz>ca+2&&(span_raw_is(q+ca,"kind")||span_raw_is(q+ca,"type")||span_raw_is(q+ca,"sort"))&&span_raw_is(q+ca+1,"of"))ca+=2;
    if(subject_gap){while(cz<n&&!local_finite(k,q+cz)&&!span_finite_action(k,q+cz,false))cz++;if(cz==n)return true;}
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    for(size_t j=0;j<ns&&ok&&!limited;j++){
        const char*s=parts[j];if(!local_proposition(s)||strchr(s,'?'))continue;
        SpanWord w[256];size_t nw=span_words(s,w,256);if(nw<2||nw==256)continue;
        size_t anchor=0;if(!local_anchor_match(k,q,subject_gap?cz:aux+1,n,w,0,nw,&anchor))continue;
        for(size_t a=0;a+1<nw&&ok&&!limited;a++){
            if(a){
                const char*p=w[a-1].z;while(p<w[a].a&&isspace((unsigned char)*p))p++;
                if(*p!=';'&&!(a>1&&span_raw_is(w+a-1,"and")&&read_clause_boundary(w[a-2].z,w[a-1].a))&&
                   !(*p==','&&(span_raw_is(w,"in")||span_raw_is(w,"on")||span_raw_is(w,"at")||span_raw_is(w,"before")||span_raw_is(w,"after")))&&
                   !(a==1&&(span_raw_is(w,"then")||span_raw_is(w,"later")||span_raw_is(w,"finally"))))continue;
            }
            for(size_t end=a+1;end<nw&&end<=a+12&&ok&&!limited;end++){
                if(read_clause_boundary(w[a].a,w[end-1].z))break;
                char*actor=span(w[a].a,w[end-1].z);if(!actor){ok=false;break;}
                bool nominal=safe_subject(actor)&&!at(actor,"there ")&&(proper(actor)||span_article(w+a)||pronoun(w[a].stem)||lexical_nominal_plural(w[end-1].stem));free(actor);
                if(!nominal)continue;
                for(size_t p=subject_gap?cz:aux+2;p<=n&&ok&&!limited;p++){
                    if(subject_gap&&p!=cz)break;
                    if(!subject_gap&&!local_same_np(k,q+aux+1,p-aux-1,w+a,end-a))continue;
                    bool copular=!subject_gap&&read_aux_be(q+aux);
                    if(!copular&&(p==n||(!span_finite_action(k,q+p,false)&&!span_finite_action(k,q+p,true))))continue;
                    for(size_t v=end;v<nw&&ok&&!limited;v++){
                        if(!gap_subject_link(k,w,end,v))continue;
                        if(copular){if(!read_aux_be(w+v)||!span_raw_equal(q+aux,w+v))continue;}
                        else if(!local_predicate_align(k,q+p,w+v)||!local_finite(k,w+v))continue;
                        if(!subject_gap&&read_aux_do(q+aux)&&span_raw_is(q+aux,"did")&&!span_finite_action(k,w+v,true))continue;
                        if(subject_gap){
                            if(!local_tail_match(k,q,p+1,n,w,v+1,nw)||!local_typed_name(k,w,a,end,q,ca,cz)||(person&&!local_person(k,w,a,end)))continue;
                            ok=local_add(e,w,a,end,s,LOCAL_SUBJECT);
                        }else{
                            size_t b=0,z=0;size_t tail=copular?p:p+1;
                            if(!gap_answer(k,q,n,tail,w,v+1,nw,&b,&z))continue;
                            if(!local_typed_name(k,w,b,z,q,ca,cz)||(person&&!local_person(k,w,b,z)))continue;
                            ok=local_add(e,w,b,z,s,LOCAL_OBJECT);
                        }
                        if(e->n==CHAT_EVIDENCE_MAX)limited=true;
                    }
                }
            }
        }
    }
    for(size_t j=0;j<ns;j++)free(parts[j]);
    free(parts);if(limited)evidence_free(e);return ok;
}
/* Modifier and quantity questions can be resolved independently of an
 * otherwise unparsed matrix. The explicit lexical anchors must all be
 * present in one clause, and a typed role marker fixes the answer span.
 * Distinct equally supported values are exposed as competing evidence. */
static bool reading_anchored_role_query(const Knowledge*k,const char*body,const char*question,Evidence*e){
    SpanWord q[96];size_t n=span_words(question,q,96);
    if(n<2||n==96||find(question," or ")||find(question," not ")||find(question," never "))return true;
    LocalRole role=LOCAL_NONE;size_t head=1,ca=0,cz=0;
    if(span_raw_is(q,"where"))role=LOCAL_PLACE;
    else if(span_raw_is(q,"when"))role=LOCAL_TIME;
    else if(span_raw_is(q,"why"))role=LOCAL_REASON;
    else if(span_raw_is(q,"how")&&span_raw_is(q+1,"many")){role=LOCAL_COUNT;head=2;ca=2;}
    else if(span_raw_is(q,"how")&&n>=3&&(read_aux_do(q+1)||read_aux_be(q+1)))role=LOCAL_METHOD;
    else if((span_raw_is(q,"what")||span_raw_is(q,"which"))&&n>2&&(span_raw_is(q+1,"year")||span_raw_is(q+1,"month")||span_raw_is(q+1,"day")||span_raw_is(q+1,"date")||span_raw_is(q+1,"time"))){role=LOCAL_TIME;head=2;}
    else return true;
    if(role==LOCAL_COUNT){cz=ca;while(cz<n&&!read_aux_do(q+cz)&&!read_aux_be(q+cz)&&!span_raw_is(q+cz,"has")&&!span_raw_is(q+cz,"have")&&!span_raw_is(q+cz,"had"))cz++;if(cz<=ca)return true;head=cz;}
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t count=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    for(size_t j=0;j<count&&ok&&!limited;j++){
        const char*s=parts[j];if(!local_proposition(s)||strchr(s,'?'))continue;
        SpanWord w[256];size_t nw=span_words(s,w,256);if(nw<2||nw==256)continue;
        /* A semicolon or an independently conjoined finite clause ends
           the coordinate's scope. Adjuncts separated by commas remain
           attached to their matrix unless another subject intervenes. */
        for(size_t a=0;a<nw&&ok;){
            size_t z=nw;
            for(size_t i=a+1;i<nw;i++){
                const char*p=w[i-1].z;while(p<w[i].a&&isspace((unsigned char)*p))p++;
                if(*p==';'||((span_raw_is(w+i,"and")||span_raw_is(w+i,"but")||span_raw_is(w+i,"yet"))&&i+1<nw&&(*p==','||local_finite(k,w+i+1)||span_finite_action(k,w+i+1,true)||read_aux_be(w+i+1)))){z=i;break;}
            }
            size_t anchors=0;
            if(!local_anchor_match(k,q,head,n,w,a,z,&anchors)){a=z+(z<nw&&span_raw_is(w+z,"and"));continue;}
            /* An unresolved third-person operand must be literally
             * present in the same clause. It cannot be discarded as
             * a mere stop word. */
            bool pron_ok=true;for(size_t i=head;i<n;i++)if(pronoun(q[i].stem)){
                bool has=false;for(size_t h=a;h<z;h++)if(span_raw_equal(q+i,w+h)){has=true;break;}
                if(!has)pron_ok=false;
            }
            if(!pron_ok||(role!=LOCAL_COUNT&&anchors<2)){a=z+(z<nw&&span_raw_is(w+z,"and"));continue;}
            for(size_t i=a;i<z&&ok;i++){
                if(!local_scope_asserted(k,w,a,i))continue;
                size_t start=i,end=i+1;bool match=false;
                if(role==LOCAL_COUNT){
                    size_t number=0;const char*rest=NULL;char*amount=NULL;
                    if(!quantity_prefix(w[i].a,&number,&rest,&amount)||!rest){free(amount);continue;}
                    size_t h=i+1;while(h<z&&w[h].a<rest)h++;
                    if(h>=z){free(amount);continue;}
                    /* Quantity directly governs the requested noun
                       phrase, even when an attributive adjective intervenes. */
                    size_t he=h;
                    while(he<z&&he<h+5&&!local_prep(w+he)&&!read_clause_boundary(w[h].a,w[he].a)){
                        if(local_word(k,q+cz-1,w+he))break;
                        he++;
                    }
                    if(he>=z||he>=h+5||!local_word(k,q+cz-1,w+he)){free(amount);continue;}
                    bool valid=true;
                    for(size_t c=ca;c+1<cz;c++){bool hit=false;for(size_t v=h;v<he;v++)if(local_word(k,q+c,w+v))hit=true;if(!hit)valid=false;}
                    if(valid){if(e->n==CHAT_EVIDENCE_MAX)limited=true;else ok=evidence_add(e,amount,"提示資料（数詞の支配対象と質問条件）",s,"reading-anchored-quantity-v1");}
                    free(amount);continue;
                }
                ReadKind kind=RD_STATE;size_t width=0;
                const char*adj=adjunct(w[i].a,&kind,&width);
                if(role==LOCAL_TIME&&adj&&kind==RD_TIME)match=true;
                if(role==LOCAL_PLACE&&adj&&kind==RD_PLACE&&width)match=true;
                if(match){while(start<z&&w[start].a<adj)start++;}
                else if(role==LOCAL_PLACE&&(span_raw_is(w+i,"to")||span_raw_is(w+i,"into")||span_raw_is(w+i,"onto"))&&i+1<z&&(!span_finite_action(k,w+i+1,false)||span_article(w+i+1)||isupper((unsigned char)*w[i+1].a))){start=i+1;match=true;}
                else if(role==LOCAL_REASON&&span_raw_is(w+i,"because")){start=i+1;match=true;}
                else if(role==LOCAL_REASON&&i+2<z&&span_raw_is(w+i,"in")&&span_raw_is(w+i+1,"order")&&span_raw_is(w+i+2,"to")){start=i+2;match=true;}
                else if(role==LOCAL_METHOD&&(span_raw_is(w+i,"with")||span_raw_is(w+i,"by")||span_raw_is(w+i,"using"))){start=i+1;match=true;}
                if(!match||start>=z)continue;
                if(role==LOCAL_PLACE&&span_raw_is(q+n-1,"from")&&!span_raw_is(w+i,"from"))continue;
                if(role==LOCAL_PLACE&&span_raw_is(q+n-1,"to")&&!span_raw_is(w+i,"to")&&!span_raw_is(w+i,"into")&&!span_raw_is(w+i,"onto"))continue;
                end=role==LOCAL_REASON?z:local_end(w,start,z,true,false);
                if(end<=start||end-start>18)continue;
                /* The answer itself cannot be used to satisfy a
                   question operand; all known anchors must align outside
                   the missing coordinate. */
                size_t outside=0;
                for(size_t h=head;h<n;h++){
                    if(local_function(q+h))continue;
                    bool hit=false;for(size_t b=a;b<z;b++)if((b<start||b>=end)&&(local_word(k,q+h,w+b)||local_predicate_align(k,q+h,w+b))){hit=true;break;}
                    if(hit)outside++;
                }
                if(outside!=anchors)continue;
                if(e->n==CHAT_EVIDENCE_MAX){limited=true;break;}
                if(role==LOCAL_TIME&&head==2&&(span_raw_is(q+1,"year")||span_raw_is(q+1,"month")||span_raw_is(q+1,"day"))){
                    char*value=span_clean(w[start].a,w[end-1].z);value=read_calendar_part(value,q+1);
                    if(value){ok=evidence_add(e,value,"提示資料（質問条件と暦の明示座標）",s,"reading-anchored-calendar-v1");free(value);}
                }else ok=local_add(e,w,start,end,s,role);
            }
            a=z+(z<nw&&(span_raw_is(w+z,"and")||span_raw_is(w+z,"but")));
        }
    }
    for(size_t j=0;j<count;j++)free(parts[j]);
    free(parts);if(limited)evidence_free(e);return ok;
}
/* A source-local anaphoric chain keeps an explicit antecedent through
 * successive independently stated clauses. It does not rely on a
 * previous benchmark answer or accept a new name inferred from a
 * pronoun. A competing person or switch in pronominal form ends the
 * chain. Original sentences, not the projected surfaces, are evidence. */
/* A lexical word can have both an artifact and a person sense. In a
 * physical-object action the artifact sense of its direct operand does
 * not introduce another possible human antecedent. Conversely an
 * interaction verb or an explicitly human type must terminate the link. */
static char *chain_actor(const Knowledge*k,const char*s){
    char*actor=projection_actor(k,s);if(!actor)return NULL;
    SpanWord w[256],a[32];size_t n=span_words(s,w,256),an=span_words(actor,a,32);
    if(!an||n<=an||n==256||an==32||!local_person(k,a,0,an)){free(actor);return NULL;}
    size_t v=an;while(v<n&&span_adverb(k,w+v))v++;
    if(v>=n){free(actor);return NULL;}
    bool physical=false;static const char*const verbs[]={"repair","wash","clean","paint","build","carry","buy","sell","pack","open","close","move","polish","measure","inspect","fix","cut","hold","pick","replace","remove","drive"};
    for(size_t j=0;j<sizeof verbs/sizeof *verbs;j++){
        SpanWord base={verbs[j],verbs[j]+strlen(verbs[j]),""};
        if(span_raw_is(w+v,verbs[j])||span_inflected(k,w+v,&base,LX_PAST|LX_THIRD|LX_PART|LX_ING))physical=true;
    }
    for(size_t j=v+1;j<n;j++){
        if(pronoun(w[j].stem)&&!span_raw_is(w+j,"it")){free(actor);return NULL;}
        bool location=j>0&&(span_raw_is(w+j-1,"in")||span_raw_is(w+j-1,"at")||span_raw_is(w+j-1,"to")||span_raw_is(w+j-1,"from"));
        if(isupper((unsigned char)*w[j].a)&&!location){free(actor);return NULL;}
        char*word=span(w[j].a,w[j].z);if(!word){free(actor);return NULL;}
        LexSenses human={0},artifact={0};LexClassResult cls=LEX_UNOBSERVED;
        bool possible=lexicon_narrow(k->lexicon,word,"person",&human)&&human.n;
        bool confirmed=lexicon_classify(k->lexicon,word,"person",&cls,NULL)&&cls==LEX_CONFIRMED;
        bool object=physical&&lexicon_narrow(k->lexicon,word,"artifact",&artifact)&&artifact.n;
        free(word);
        if(confirmed||(possible&&!object)){free(actor);return NULL;}
    }
    return actor;
}
/* 同じ談話連鎖を人物だけでなく物体・複数主語にも適用する。
 * 先行節の別の同型名詞は候補競合であり、主語の優先だけで解消しない。 */
static int chain_pronoun(const SpanWord*w){
    return span_raw_is(w,"he")?1:span_raw_is(w,"she")?2:span_raw_is(w,"it")?3:span_raw_is(w,"they")?4:0;
}
static int chain_nominal_kind(const Knowledge*k,const SpanWord*w){
    char*raw=span(w->a,w->z);if(!raw)return 0;
    LexSenses physical={0},people={0};
    bool person=lexicon_narrow(k->lexicon,raw,"person",&people)&&people.n&&!people.limited;
    bool object=lexicon_narrow(k->lexicon,raw,"physical entity",&physical)&&physical.n&&!physical.limited;
    int number=lexical_nominal_number(raw);free(raw);
    return number==2&&(person||object)?4:number==1&&object&&!person?3:0;
}
static char* chain_nominal_actor(const Knowledge*k,const char*s,int*kind){
    *kind=0;
    char*actor=chain_actor(k,s);
    if(actor){*kind=1;return actor;}
    actor=projection_actor(k,s);if(!actor)return NULL;
    SpanWord a[32],w[256];size_t na=span_words(actor,a,32),nw=span_words(s,w,256);
    if(na<2||na==32||nw==256||nw<=na||!span_article(a)){free(actor);return NULL;}
    int type=chain_nominal_kind(k,a+na-1);
    if(!type){free(actor);return NULL;}
    for(size_t j=na+1;j<nw;j++){
        if(pronoun(w[j].stem)||isupper((unsigned char)*w[j].a)||chain_nominal_kind(k,w+j)==type){
            free(actor);return NULL;
        }
    }
    *kind=type;return actor;
}
static bool chain_matches(int type,int pron){return type==1?(pron==1||pron==2):type==pron;}
static bool reading_local_polar(const Knowledge*k,const char*body,const char*question,Evidence*e);
static bool polar_assertion_scope(const char*s,bool negative);
static bool reading_chain_query(const Knowledge*k,const char*body,const char*question,Evidence*e,bool*polar){
    *polar=false;
    if(!body||!question||!chat_is_english(question))return true;
    SpanWord q[96];size_t nq=span_words(question,q,96);if(nq<3||nq==96)return true;
    bool closed=read_aux_do(q)||read_aux_be(q);
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t n=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;char*actor=NULL;int gender=0,type=0;
    ChatBuf chain={0};
    for(size_t i=0;i<n&&ok&&!limited;i++){
        const char*s=parts[i];SpanWord w[256];size_t nw=span_words(s,w,256);
        int current=nw>1&&nw<256?chain_pronoun(w):0;
        bool human=current!=0;
        bool asserted=local_proposition(s)||(closed&&(find(s," not ")||find(s," never ")||find(s,"n't"))&&polar_assertion_scope(s,true));
        if(human&&actor&&chain_matches(type,current)&&asserted){
            if(gender&&gender!=current){free(actor);actor=NULL;free(chain.s);chain=(ChatBuf){0};gender=0;continue;}
            gender=current;
            bool relevant=chat_ascii_word_match(question,actor);
            if(!relevant){
                SpanWord topic[32];size_t tn=span_words(actor,topic,32);
                for(size_t a=0;a<nq&&!relevant;a++)for(size_t z=a+1;z<=nq&&z<=a+tn+3;z++)if(span_subject_description(q+a,z-a,topic,tn)){relevant=true;break;}
            }
            ChatBuf projected={0};
            ok=cb_fmt(&projected,"%s%s",actor,w[0].z);
            if(ok&&relevant&&chain.n+strlen(s)+1<=CHAT_TEXT_MAX){
                Evidence local={0};char*focus=NULL;
                if(closed){ok=reading_polar_exact(k,projected.s,question,&local);if(ok&&!local.n)ok=reading_local_polar(k,projected.s,question,&local);}
                else{
                    ok=reading_span_query(k,projected.s,question,&local,&focus);
                    if(ok&&!local.n)ok=reading_local_query(k,projected.s,question,&local);
                    if(ok&&!local.n)ok=reading_clause_gap_query(k,projected.s,question,&local);
                    if(ok&&!local.n)ok=reading_anchored_role_query(k,projected.s,question,&local);
                }
                ChatBuf proof={0};if(ok&&local.n)ok=cb_fmt(&proof,"%s\n%s",chain.s,s);
                for(size_t h=0;h<local.n&&ok;h++){
                    if(e->n==CHAT_EVIDENCE_MAX){limited=true;break;}
                    ok=evidence_add(e,local.e[h].value,"提示資料（同一資料中の明示先行詞と連続参照）",proof.s,"reading-anaphoric-chain-v1");
                }
                free(proof.s);free(focus);evidence_free(&local);
            }
            int next_type=0;char*continued=ok&&local_proposition(s)?chain_nominal_actor(k,projected.s,&next_type):NULL;
            free(projected.s);
            if(!continued||next_type!=type||!np_equal(continued,actor)||chain.n+strlen(s)+1>CHAT_TEXT_MAX){
                free(actor);actor=NULL;free(chain.s);chain=(ChatBuf){0};gender=0;
            }else ok=cb_add(&chain,"\n")&&cb_add(&chain,s);
            free(continued);continue;
        }
        free(actor);actor=NULL;free(chain.s);chain=(ChatBuf){0};gender=0;
        if(!human&&nw>1&&local_proposition(s)){
            actor=chain_nominal_actor(k,s,&type);
            if(actor)ok=cb_add(&chain,s);
        }
    }
    free(actor);free(chain.s);
    for(size_t j=0;j<n;j++)free(parts[j]);
    free(parts);
    if(limited)evidence_free(e);
    if(ok&&e->n)*polar=closed;
    return ok;
}
/* Unbound subject pronouns can use a unique, explicit source discourse
 * chain. Resolve the referent before inspecting the requested predicate;
 * a matching answer must never be used to choose among possible actors. */
bool reading_anaphoric_candidates(const Knowledge*k,const char*body,const char*q,Evidence*e,bool*polar){
    *polar=false;
    SpanWord ask[96];size_t n=span_words(q,ask,96),aux=0;
    if(n<3||n==96)return true;
    while(aux<n&&!read_aux_do(ask+aux)&&!read_aux_be(ask+aux))aux++;
    if(aux>3||aux+2>=n)return true;
    int requested=chain_pronoun(ask+aux+1);if(!requested)return true;
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t count=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);
    char*active=NULL,*unique=NULL;int kind=0,gender=0;bool ok=true,ambiguous=false,linked=false;
    for(size_t j=0;j<count&&!ambiguous&&ok;j++){
        SpanWord w[256];const char*s=parts[j];size_t nw=span_words(s,w,256);
        if(!nw||nw==256){ambiguous=true;break;}
        int pron=chain_pronoun(w);
        if(pron==requested){
            if(!active||!chain_matches(kind,pron)||(gender&&gender!=pron)||
               (!local_proposition(s)&&!polar_assertion_scope(s,true))){ambiguous=true;break;}
            if(unique&&!np_equal(unique,active)){ambiguous=true;break;}
            if(!unique){unique=chat_dup(active);if(!unique){ok=false;break;}}
            linked=true;gender=pron;
            ChatBuf projected={0};ok=cb_fmt(&projected,"%s%s",active,w[0].z);
            int next_kind=0;char*next=ok&&local_proposition(s)?chain_nominal_actor(k,projected.s,&next_kind):NULL;
            free(projected.s);
            if(!next||next_kind!=kind||!np_equal(next,active)){free(active);active=NULL;kind=gender=0;}
            free(next);continue;
        }
        free(active);active=NULL;kind=gender=0;
        if(pron||!local_proposition(s))continue;
        active=chain_nominal_actor(k,s,&kind);
        if(active&&chain_matches(kind,requested)){
            if(unique&&!np_equal(unique,active))ambiguous=true;
            else if(!unique){unique=chat_dup(active);if(!unique)ok=false;}
        }else{
            /* A compatible mention that could not establish a clean chain
             * is still possible competition, not evidence for uniqueness. */
            for(size_t h=0;h<nw&&!ambiguous;h++){
                if(requested<3){
                    if(h&&isupper((unsigned char)*w[h].a))ambiguous=true;
                    else if(local_person(k,w,h,h+1))ambiguous=true;
                }else if(chain_nominal_kind(k,w+h)==requested)ambiguous=true;
            }
        }
    }
    if(ok&&!ambiguous&&linked&&unique){
        ChatBuf expanded={0};ok=cb_addn(&expanded,q,(size_t)(ask[aux+1].a-q))&&cb_add(&expanded,unique)&&cb_add(&expanded,ask[aux+1].z);
        if(ok)ok=reading_chain_query(k,body,expanded.s,e,polar);
        free(expanded.s);
    }
    free(active);free(unique);for(size_t j=0;j<count;j++)free(parts[j]);free(parts);
    return ok;
}
/* 未束縛の人物主語を問う場合、先行詞が明示されている連続節の
 * 同一役割だけを投影する。対象名を抽出候補で上書きしない。
 * 各原文節を独立検証し、異なる先行詞はHDSの競合判定へ返す。 */
bool reading_reference_candidates(const Knowledge*k,const char*body,const char*q,Evidence*e){
    SpanWord ask[96];size_t n=span_words(q,ask,96);
    if(n<3||n==96||!span_raw_is(ask,"who")||
       (!span_finite_action(k,ask+1,true)&&!span_finite_action(k,ask+1,false)))return true;
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);char*actor=NULL;
    ChatBuf proof={0};bool ok=true,limited=false;int gender=0;
    for(size_t i=0;i<ns&&ok&&!limited;i++){
        const char*s=parts[i];SpanWord w[256];size_t nw=span_words(s,w,256);
        bool pron=nw>1&&nw<256&&(span_raw_is(w,"he")||span_raw_is(w,"she"));
        if(pron&&actor&&local_proposition(s)){
            int g=span_raw_is(w,"he")?1:2;
            if(gender&&gender!=g){free(actor);actor=NULL;free(proof.s);proof=(ChatBuf){0};gender=0;continue;}
            gender=g;ChatBuf projected={0};
            ok=cb_fmt(&projected,"%s%s",actor,w[0].z);
            if(ok&&proof.n+strlen(s)+1<=CHAT_TEXT_MAX){
                Evidence local={0};DocGraph*graph=NULL;DocAnswer r={0};
                ok=doc_graph_build(k,projected.s,&graph);
                if(ok)ok=doc_graph_query(k,graph,q,&local,&r);
                if(ok)ok=cb_fmt(&proof,"\n%s",s);
                if(ok&&!r.blocked&&!r.conflict&&local.n){
                    for(size_t j=0;j<local.n&&ok;j++)if(np_equal(local.e[j].value,actor)){
                        if(e->n==CHAT_EVIDENCE_MAX){limited=true;break;}
                        ok=evidence_add(e,actor,"提示資料（主語の明示先行詞）",proof.s,"reading-reference-candidate-v1");
                    }
                }
                free(r.focus);evidence_free(&local);doc_graph_free(graph);
            }
            char*next=ok?chain_actor(k,projected.s):NULL;free(projected.s);
            if(!next||!np_equal(next,actor)||proof.n>CHAT_TEXT_MAX){free(actor);actor=NULL;free(proof.s);proof=(ChatBuf){0};gender=0;}
            free(next);continue;
        }
        free(actor);actor=NULL;free(proof.s);proof=(ChatBuf){0};gender=0;
        if(!pron&&local_proposition(s)){actor=chain_actor(k,s);if(actor)ok=cb_add(&proof,s);}
    }
    free(actor);free(proof.s);for(size_t i=0;i<ns;i++)free(parts[i]);
    free(parts);
    if(limited)evidence_free(e);
    return ok;
}
/* Alternative interrogatives ask for an operand, not a yes/no
 * answer. Compile each alternative to the same closed proposition and
 * require source evidence for precisely one. The absence of support
 * for the other is never itself evidence for the selected one. */
static bool reading_choice_query(const Knowledge*k,const DocGraph*g,const char*body,const char*question,Evidence*e){
    SpanWord q[96];size_t n=span_words(question,q,96);
    if(n<5||n==96||(!read_aux_do(q)&&!read_aux_be(q)))return true;
    size_t join=SIZE_MAX;
    for(size_t j=1;j<n;j++)if(span_raw_is(q+j,"or")){if(join!=SIZE_MAX)return true;join=j;}
    if(join==SIZE_MAX||join<3||join+1>=n)return true;
    char *right=span(q[join+1].a,q[n-1].z);
    if(!right)return false;
    bool ok=true;
    Evidence chosen={0};char*value=NULL;bool ambiguous=false;
    for(size_t a=2;a<join&&ok&&!ambiguous;a++){
        if(read_clause_boundary(q[a].a,q[join-1].z)||read_clause_boundary(q[join+1].a,q[n-1].z))continue;
        if(read_aux_do(q)&&(a<3||(!span_finite_action(k,q+a-1,false)&&!span_preposition(q+a-1))))continue;
        if(span_article(q+a)!=span_article(q+join+1))continue;
        if((join-a)!=(n-join-1)&&!span_article(q+a))continue;
        char *left=span(q[a].a,q[join-1].z);
        if(!left){ok=false;break;}
        ChatBuf p[2]={{0}};Evidence ev[2]={0};bool supported[2]={false,false};
        for(size_t j=0;j<2&&ok;j++){
            const char*option=j?right:left;
            ok=cb_addn(p+j,question,(size_t)(q[a].a-question))&&cb_add(p+j,option)&&cb_add(p+j,"?");
            if(!ok)break;
            ok=reading_polar_exact(k,body,p[j].s,ev+j);
            if(ok&&!ev[j].n){DocAnswer r={0};ok=doc_graph_query(k,g,p[j].s,ev+j,&r);if(r.conflict||r.blocked)evidence_free(ev+j);free(r.focus);}
            supported[j]=ev[j].n>0;
            for(size_t h=0;h<ev[j].n;h++)if(!chat_equal(ev[j].e[h].value,"一致"))supported[j]=false;
        }
        if(ok&&supported[0]&&supported[1])ambiguous=true;
        if(ok&&(supported[0]!=supported[1])){
            size_t j=supported[1]?1:0;const char*answer=j?right:left;
            if(value&&!chat_equal(value,answer))ambiguous=true;
            else if(!value){
                value=chat_dup(answer);if(!value)ok=false;
                for(size_t h=0;h<ev[j].n&&ok;h++)ok=evidence_add(&chosen,answer,"提示資料（選択肢の命題照合）",ev[j].e[h].document,"reading-choice-v1");
            }
        }
        for(size_t j=0;j<2;j++){free(p[j].s);evidence_free(ev+j);}free(left);
    }
    if(ok&&!ambiguous&&value)for(size_t j=0;j<chosen.n&&ok;j++)ok=evidence_add(e,chosen.e[j].value,chosen.e[j].origin,chosen.e[j].document,chosen.e[j].version);
    free(value);free(right);evidence_free(&chosen);return ok;
}
/* The local reader's final extraction boundary. All routes produce
 * original-source evidence; only the existing decision core adopts it.
 * No route is permitted to bypass a detected conflict or blocked
 * reference. */

/* Nominal relations are semantic coordinates regardless of whether the
 * text expresses them by genitive, an OF phrase, a copula or an
 * apposition. Do not infer ownership from unrelated nearby mentions. */
typedef struct {char *owner,*relation;bool person;} NominalCoordinate;
static void nominal_coordinate_free(NominalCoordinate*c){free(c->owner);free(c->relation);*c=(NominalCoordinate){0};}
static bool nominal_coordinate(const SpanWord*w,size_t a,size_t z,NominalCoordinate*c){
    *c=(NominalCoordinate){0};
    if(z<=a+1||z-a>18)return false;
    size_t gen=SIZE_MAX,of=SIZE_MAX;
    for(size_t i=a;i<z;i++){
        size_t n=(size_t)(w[i].z-w[i].a);
        if(n>2&&w[i].z[-2]=='\''&&(w[i].z[-1]=='s'||w[i].z[-1]=='S')){
            if(gen!=SIZE_MAX)return false;
            gen=i;
        }
        if(span_raw_is(w+i,"of")){if(of!=SIZE_MAX)return false;of=i;}
        if(span_raw_is(w+i,"and")||span_raw_is(w+i,"or")||read_aux_be(w+i)||
           (i>a&&read_clause_boundary(w[i-1].z,w[i].a)))return false;
    }
    if(gen!=SIZE_MAX&&of==SIZE_MAX&&gen+1<z){
        c->owner=span(w[a].a,w[gen].z-2);c->relation=span(w[gen+1].a,w[z-1].z);
    }else if(gen==SIZE_MAX&&of!=SIZE_MAX&&of>a&&of+1<z){
        c->relation=span(w[a].a,w[of-1].z);c->owner=span(w[of+1].a,w[z-1].z);
    }else return false;
    if(!c->owner||!c->relation||!safe_subject(c->owner)||!safe_subject(c->relation)||pronoun(c->owner)){
        nominal_coordinate_free(c);return false;
    }
    return true;
}
static bool nominal_phrase_match(const Knowledge*k,const char*x,const char*y){
    SpanWord a[32],b[32];size_t an=span_words(x,a,32),bn=span_words(y,b,32);
    return an&&bn&&an<32&&bn<32&&local_same_np(k,a,an,b,bn);
}
static bool nominal_coordinate_match(const Knowledge*k,const NominalCoordinate*q,const SpanWord*w,size_t a,size_t z){
    NominalCoordinate s={0};if(!q->owner||!q->relation||!nominal_coordinate(w,a,z,&s))return false;
    bool result=nominal_phrase_match(k,q->owner,s.owner)&&nominal_phrase_match(k,q->relation,s.relation);
    nominal_coordinate_free(&s);return result;
}
static bool nominal_value(const Knowledge*k,const NominalCoordinate*q,Evidence*e,const SpanWord*w,size_t a,size_t z,const char*source){
    if(a>=z||z-a>18||local_prep(w+a)||pronoun(w[a].stem))return true;
    if(q->person&&!local_person(k,w,a,z))return true;
    for(size_t i=a;i<z;i++)if(read_aux_be(w+i)||span_raw_is(w+i,"not")||span_raw_is(w+i,"or")||span_raw_is(w+i,"which")||span_raw_is(w+i,"who"))return true;
    if(nominal_coordinate_match(k,q,w,a,z))return true;
    return local_add(e,w,a,z,source,LOCAL_DESC);
}
static const char *nominal_separator(const SpanWord*w,size_t i){
    const char*p=w[i-1].z;while(p<w[i].a&&isspace((unsigned char)*p))p++;return p;
}
static bool reading_nominal_coordinate(const Knowledge*k,const char*body,const char*question,Evidence*e){
    SpanWord q[96];size_t n=span_words(question,q,96);
    if(n<4||n==96||(!span_raw_is(q,"who")&&!span_raw_is(q,"what")&&!span_raw_is(q,"which"))||!read_aux_be(q+1))return true;
    NominalCoordinate req={0};
    bool relation=nominal_coordinate(q,2,n,&req);
    if(!relation){
        char*target=span(q[2].a,q[n-1].z);if(!target)return false;
        bool valid=safe_subject(target)&&!pronoun(target)&&(proper(target)||span_article(q+2));
        for(size_t i=2;i<n&&valid;i++)if(read_aux_be(q+i)||span_raw_is(q+i,"not")||span_raw_is(q+i,"like")||span_raw_is(q+i,"about")||span_raw_is(q+i,"or"))valid=false;
        free(target);if(!valid)return true;
    }
    req.person=span_raw_is(q,"who");
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts){nominal_coordinate_free(&req);return false;}
    size_t ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    for(size_t j=0;j<ns&&ok&&!limited;j++){
        const char*s=parts[j];if(!local_proposition(s))continue;
        SpanWord w[256];size_t nw=span_words(s,w,256);if(nw<3||nw==256)continue;
        for(size_t i=1;i+1<nw&&ok;i++){
            /* Only matrix equality is projected. The noun relation
               stays in its own argument and does not absorb adjuncts. */
            if(relation&&read_aux_be(w+i)&&span_raw_equal(q+1,w+i)){
                size_t end=local_end(w,i+1,nw,true,false);
                if(nominal_coordinate_match(k,&req,w,0,i))
                    ok=nominal_value(k,&req,e,w,i+1,end,s);
                if(ok&&nominal_coordinate_match(k,&req,w,i+1,end))
                    ok=nominal_value(k,&req,e,w,0,i,s);
            }
            /* X, the relation of Y, ... or the relation of Y, X, ...
               delimit an explicit identity, not an arbitrary mention. */
            if(ok&&(*nominal_separator(w,i)==','||*nominal_separator(w,i)=='(')){
                size_t end=i+1;
                while(end<nw&&!read_clause_boundary(w[end-1].z,w[end].a))end++;
                if(end<nw&&(*nominal_separator(w,end)==','||*nominal_separator(w,end)==')')&&
                   (local_finite(k,w+end)||span_finite_action(k,w+end,false))){
                    if(relation){
                        if(nominal_coordinate_match(k,&req,w,i,end))
                            ok=nominal_value(k,&req,e,w,0,i,s);
                        else if(nominal_coordinate_match(k,&req,w,0,i))
                            ok=nominal_value(k,&req,e,w,i,end,s);
                    }else{
                        /* A descriptive appositive and a name provide
                           two surfaces for the same entity. A list of
                           named entities is not an identity assertion. */
                        bool left_name=isupper((unsigned char)*w[0].a)&&!span_article(w)&&!pronoun(w[0].stem);
                        bool right_name=isupper((unsigned char)*w[i].a)&&!span_article(w+i)&&!pronoun(w[i].stem);
                        if(left_name&&span_article(w+i)){
                            if(local_same_np(k,q+2,n-2,w,i)&&!req.person)
                                ok=nominal_value(k,&req,e,w,i,end,s);
                            else if(local_same_np(k,q+2,n-2,w+i,end-i))
                                ok=nominal_value(k,&req,e,w,0,i,s);
                        }else if(right_name&&span_article(w)){
                            if(local_same_np(k,q+2,n-2,w+i,end-i)&&!req.person)
                                ok=nominal_value(k,&req,e,w,0,i,s);
                            else if(local_same_np(k,q+2,n-2,w,i))
                                ok=nominal_value(k,&req,e,w,i,end,s);
                        }
                    }
                }
            }
            if(e->n>=CHAT_EVIDENCE_MAX){limited=true;break;}
        }
    }
    for(size_t j=0;j<ns;j++)free(parts[j]);
    free(parts);
    nominal_coordinate_free(&req);if(limited)evidence_free(e);return ok;
}
/* A delimited nominal apposition names a participant even when it is
 * an object or adjunct of the matrix. The queried noun phrase must
 * occupy the complete left or right coordinate, and the other side
 * must be a name/description, not a list of names. */
static bool nominal_name_span(const SpanWord*w,size_t a,size_t z){
    if(a>=z||z-a>8)return false;
    for(size_t j=a;j<z;j++)if(!isupper((unsigned char)*w[j].a)||span_article(w+j)||pronoun(w[j].stem))return false;
    return true;
}
static bool embedded_nominal_query(const Knowledge*k,const char*body,const char*question,Evidence*e){
    SpanWord q[96];size_t n=span_words(question,q,96);
    if(n<3||n==96||(!span_raw_is(q,"who")&&!span_raw_is(q,"what")&&!span_raw_is(q,"which"))||!read_aux_be(q+1))return true;
    NominalCoordinate req={0};bool relation=nominal_coordinate(q,2,n,&req);
    req.person=span_raw_is(q,"who");bool ok=true,limited=false;
    char*target=span(q[2].a,q[n-1].z);if(!target){nominal_coordinate_free(&req);return false;}
    bool valid=safe_subject(target)&&!pronoun(target)&&(relation||proper(target)||span_article(q+2));
    free(target);if(!valid){nominal_coordinate_free(&req);return true;}
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts){nominal_coordinate_free(&req);return false;}
    size_t ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);
    for(size_t j=0;j<ns&&ok&&!limited;j++){
        const char*s=parts[j];if(!local_proposition(s))continue;
        SpanWord w[256];size_t nw=span_words(s,w,256);if(nw<3||nw==256)continue;
        for(size_t i=1;i<nw&&ok&&!limited;i++){
            char delim=*nominal_separator(w,i);if(delim!=','&&delim!='(')continue;
            size_t end=i+1;
            while(end<nw&&!read_clause_boundary(w[end-1].z,w[end].a))end++;
            const char*close=w[end-1].z;
            while(isspace((unsigned char)*close))close++;
            if(*close!=(delim=='('?')':','))continue;
            bool right_name=nominal_name_span(w,i,end);
            bool right_desc=span_article(w+i);
            if(!right_name&&!right_desc&&!relation)continue;
            /* A noun-phrase left boundary may follows a finite verb,
               preposition, or a determiner. Do not find a name hidden
               in an unrelated earlier lexical sequence. */
            for(size_t a=i>18?i-18:0;a<i&&ok&&!limited;a++){
                if(a&&!span_article(w+a)&&!nominal_name_span(w,a,i)&&!local_prep(w+a-1)&&!local_finite(k,w+a-1))continue;
                if(a&&isupper((unsigned char)*w[a-1].a)&&nominal_name_span(w,a-1,i))continue;
                if(read_clause_boundary(w[a].a,w[i-1].z))continue;
                bool left_name=nominal_name_span(w,a,i),left_desc=span_article(w+a);
                if(relation){
                    if(right_name&&nominal_coordinate_match(k,&req,w,a,i))
                        ok=nominal_value(k,&req,e,w,i,end,s);
                    if(ok&&left_name&&nominal_coordinate_match(k,&req,w,i,end))
                        ok=nominal_value(k,&req,e,w,a,i,s);
                }else if(left_name&&right_desc){
                    if(local_same_np(k,q+2,n-2,w+a,i-a))ok=nominal_value(k,&req,e,w,i,end,s);
                    else if(local_same_np(k,q+2,n-2,w+i,end-i))ok=nominal_value(k,&req,e,w,a,i,s);
                }else if(left_desc&&right_name){
                    if(local_same_np(k,q+2,n-2,w+a,i-a))ok=nominal_value(k,&req,e,w,i,end,s);
                    else if(local_same_np(k,q+2,n-2,w+i,end-i))ok=nominal_value(k,&req,e,w,a,i,s);
                }
                if(e->n>=CHAT_EVIDENCE_MAX)limited=true;
            }
        }
    }
    for(size_t j=0;j<ns;j++)free(parts[j]);
    free(parts);nominal_coordinate_free(&req);if(limited)evidence_free(e);return ok;
}
static bool acronym_word(const SpanWord*w){
    size_t n=(size_t)(w->z-w->a);if(n<2||n>12)return false;
    for(const char*p=w->a;p<w->z;p++)if(!isupper((unsigned char)*p))return false;
    return true;
}
static bool acronym_initials(const SpanWord*abbr,const SpanWord*w,size_t a,size_t z,bool skip_functions){
    size_t n=(size_t)(abbr->z-abbr->a),i=0;
    if(z-a<2||z-a>18)return false;
    for(size_t j=a;j<z;j++){
        if(skip_functions&&(span_article(w+j)||span_raw_is(w+j,"of")||span_raw_is(w+j,"for")||span_raw_is(w+j,"and")||span_raw_is(w+j,"the")||span_raw_is(w+j,"in")||span_raw_is(w+j,"on")))continue;
        if(i>=n||toupper((unsigned char)*w[j].a)!=abbr->a[i++])return false;
    }
    return i==n;
}
/* The initials are a reversible lexical relation only where the source
 * explicitly pairs the acronym and expanded name in parentheses. */
static bool reading_acronym_query(const Knowledge*k,const char*body,const char*question,Evidence*e){
    (void)k;SpanWord q[96];size_t n=span_words(question,q,96),name=SIZE_MAX;
    if(n<3||n==96||!span_raw_is(q,"what"))return true;
    if(n==5&&span_raw_is(q+1,"does")&&span_raw_is(q+3,"stand")&&span_raw_is(q+4,"for"))name=2;
    else if(n==5&&read_aux_be(q+1)&&span_raw_is(q+3,"short")&&span_raw_is(q+4,"for"))name=2;
    else if(n==7&&read_aux_be(q+1)&&span_raw_is(q+2,"the")&&span_raw_is(q+3,"full")&&span_raw_is(q+4,"name")&&span_raw_is(q+5,"of"))name=6;
    else if(n==4&&span_raw_is(q+1,"does")&&span_raw_is(q+3,"mean"))name=2;
    if(name==SIZE_MAX||!acronym_word(q+name))return true;
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    for(size_t j=0;j<ns&&ok&&!limited;j++){
        const char*s=parts[j];if(!local_proposition(s))continue;
        SpanWord w[256];size_t nw=span_words(s,w,256);if(nw<3||nw==256)continue;
        for(size_t i=1;i<nw&&ok&&!limited;i++){
            if(*nominal_separator(w,i)!='(')continue;
            size_t end=i+1;while(end<nw&&!read_clause_boundary(w[end-1].z,w[end].a))end++;
            const char*close=w[end-1].z;while(isspace((unsigned char)*close))close++;
            if(*close!=')')continue;
            if(end==i+1&&span_raw_equal(q+name,w+i)){
                for(size_t a=i>18?i-18:0;a+1<i&&ok;a++){
                    if(span_article(w+a)&&a+1<i)continue;
                    if(read_clause_boundary(w[a].a,w[i-1].z))continue;
                    if(acronym_initials(q+name,w,a,i,false)||acronym_initials(q+name,w,a,i,true)){
                        if(e->n==CHAT_EVIDENCE_MAX){limited=true;break;}
                        ok=local_add(e,w,a,i,s,LOCAL_DESC);
                    }
                }
            }else if(span_raw_equal(q+name,w+i-1)&&
                 (acronym_initials(q+name,w,i,end,false)||acronym_initials(q+name,w,i,end,true))){
                if(e->n==CHAT_EVIDENCE_MAX)limited=true;
                else ok=local_add(e,w,i,end,s,LOCAL_DESC);
            }
        }
    }
    for(size_t j=0;j<ns;j++)free(parts[j]);
    free(parts);if(limited)evidence_free(e);return ok;
}

/* Measurement questions have a missing quantity and dimension, not
 * a generic manner slot. Keep units and explicit bound qualifiers as
 * source text. The subject and event are matched before the quantity
 * can be offered to the core. */
enum ReadDimension { RMEASURE_NONE=0,RMEASURE_TIME=1,RMEASURE_LENGTH=2,RMEASURE_MASS=4,RMEASURE_PRICE=8,RMEASURE_SPEED=16,RMEASURE_VOLUME=32,RMEASURE_FREQ=64 };
static unsigned measure_unit(const SpanWord*w){
    if(read_duration_unit(w))return RMEASURE_TIME;
    static const struct {const char *word;unsigned dim;} u[]={
        {"meter",RMEASURE_LENGTH},{"metre",RMEASURE_LENGTH},{"kilometer",RMEASURE_LENGTH},{"kilometre",RMEASURE_LENGTH},{"centimeter",RMEASURE_LENGTH},{"centimetre",RMEASURE_LENGTH},{"millimeter",RMEASURE_LENGTH},{"millimetre",RMEASURE_LENGTH},{"mile",RMEASURE_LENGTH},{"yard",RMEASURE_LENGTH},{"foot",RMEASURE_LENGTH},{"feet",RMEASURE_LENGTH},{"inch",RMEASURE_LENGTH},{"inche",RMEASURE_LENGTH},
        {"gram",RMEASURE_MASS},{"kilogram",RMEASURE_MASS},{"ton",RMEASURE_MASS},{"tonne",RMEASURE_MASS},{"ounce",RMEASURE_MASS},{"pound",RMEASURE_MASS|RMEASURE_PRICE},
        {"dollar",RMEASURE_PRICE},{"euro",RMEASURE_PRICE},{"yen",RMEASURE_PRICE},{"cent",RMEASURE_PRICE},{"rupee",RMEASURE_PRICE},{"yuan",RMEASURE_PRICE},
        {"mph",RMEASURE_SPEED},{"kph",RMEASURE_SPEED},{"knot",RMEASURE_SPEED},{"liter",RMEASURE_VOLUME},{"litre",RMEASURE_VOLUME},{"gallon",RMEASURE_VOLUME},{"milliliter",RMEASURE_VOLUME},{"millilitre",RMEASURE_VOLUME},{"time",RMEASURE_FREQ}
    };
    for(size_t j=0;j<sizeof u/sizeof *u;j++)if(!strcmp(w->stem,u[j].word))return u[j].dim;
    return 0;
}
static unsigned measure_dimension(const SpanWord*w){
    if(span_raw_is(w,"long"))return RMEASURE_TIME|RMEASURE_LENGTH;
    if(span_raw_is(w,"old"))return RMEASURE_TIME;
    if(span_raw_is(w,"far")||span_raw_is(w,"tall")||span_raw_is(w,"wide")||span_raw_is(w,"high")||span_raw_is(w,"deep"))return RMEASURE_LENGTH;
    if(span_raw_is(w,"heavy"))return RMEASURE_MASS;
    if(span_raw_is(w,"fast"))return RMEASURE_SPEED;
    if(span_raw_is(w,"much"))return RMEASURE_PRICE|RMEASURE_MASS|RMEASURE_VOLUME;
    if(span_raw_is(w,"often"))return RMEASURE_FREQ;
    return 0;
}
static bool measure_cardinal(const SpanWord*w){
    static const char *const words[]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty","thirty","forty","fifty","sixty","seventy","eighty","ninety","hundred","thousand","million","billion"};
    for(size_t i=0;i<sizeof words/sizeof *words;i++)if(span_raw_is(w,words[i]))return true;
    const char *dash=memchr(w->a,'-',(size_t)(w->z-w->a));
    if(dash){
        for(size_t i=20;i<28;i++)if((size_t)(dash-w->a)==strlen(words[i])&&at(w->a,words[i]))
            for(size_t j=1;j<=9;j++)if((size_t)(w->z-dash-1)==strlen(words[j])&&at(dash+1,words[j]))return true;
    }
    return false;
}
static size_t measure_number_end(const SpanWord*w,size_t i,size_t z){
    if(i>=z)return i;
    if(isdigit((unsigned char)*w[i].a)){
        if(chat_grouped_integer_end(w[i].a)!=w[i].z)return i;
        size_t j=i+1;bool decimal=false;
        while(j<z&&w[j].a-w[j-1].z==1&&(*w[j-1].z=='.'||(!decimal&&*w[j-1].z==','))){
            bool digits=true;for(const char*p=w[j].a;p<w[j].z;p++)if(!isdigit((unsigned char)*p))digits=false;
            if(!digits||(*w[j-1].z==','&&w[j].z-w[j].a!=3))break;
            decimal|=*w[j-1].z=='.';j++;if(decimal)break;
        }
        return j;
    }
    if(!measure_cardinal(w+i))return i;
    size_t j=i+1;
    while(j<z&&j-i<8&&!read_clause_boundary(w[j-1].z,w[j].a)){
        if(measure_cardinal(w+j)){j++;continue;}
        if(span_raw_is(w+j,"and")&&j+1<z&&measure_cardinal(w+j+1)&&(span_raw_is(w+j-1,"hundred")||span_raw_is(w+j-1,"thousand")||span_raw_is(w+j-1,"million"))){j++;continue;}
        break;
    }
    return j;
}
static bool reading_measure_query(const Knowledge*k,const char*body,const char*question,Evidence*e){
    SpanWord q[96];size_t n=span_words(question,q,96);
    if(n<4||n==96||!span_raw_is(q,"how")||(!read_aux_be(q+2)&&!read_aux_do(q+2)))return true;
    unsigned dimension=measure_dimension(q+1);if(!dimension||find(question," or ")||find(question," not ")||find(question," never "))return true;
    bool copular=read_aux_be(q+2);
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t count=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    for(size_t j=0;j<count&&ok&&!limited;j++){
        const char*s=parts[j];if(!local_proposition(s)||strchr(s,'?'))continue;
        SpanWord w[256];size_t nw=span_words(s,w,256);if(nw<3||nw==256)continue;
        for(size_t a=0;a+2<nw&&ok&&!limited;a++){
            if(a&&*w[a-1].z!=';'&&!(a==1&&(span_raw_is(w,"then")||span_raw_is(w,"later"))))continue;
            size_t z=nw;for(size_t h=a+1;h<nw;h++)if(*w[h-1].z==';'||span_raw_is(w+h,"but")||span_raw_is(w+h,"yet")){z=h;break;}
            for(size_t split=4;split<=n&&ok&&!limited;split++){
                if(!copular&&(split==n||!span_finite_action(k,q+split,false)))continue;
                for(size_t v=a+1;v<z&&v<=a+12&&ok&&!limited;v++){
                    if(read_clause_boundary(w[a].a,w[v-1].z))break;
                    size_t se=v;while(se>a+1&&span_adverb(k,w+se-1))se--;
                    if(!local_same_np(k,q+3,split-3,w+a,se-a))continue;
                    if(copular){
                        if(!read_aux_be(w+v)||!span_raw_equal(q+2,w+v))continue;
                    }else{
                        unsigned form=span_raw_is(q+2,"did")?LX_PAST:span_raw_is(q+2,"does")?LX_THIRD:LX_BASE;
                        if(!span_inflected(k,w+v,q+split,form)&&!(span_raw_equal(w+v,q+split)&&form==LX_BASE))continue;
                    }
                    size_t tail=copular?split:split+1;
                    for(size_t i=v+1;i<z&&ok&&!limited;i++){
                        size_t h=i;
                        if(span_raw_is(w+h,"about")||span_raw_is(w+h,"approximately")||span_raw_is(w+h,"nearly")||span_raw_is(w+h,"over")||span_raw_is(w+h,"under"))h++;
                        else if(h+1<z&&((span_raw_is(w+h,"at")&&(span_raw_is(w+h+1,"least")||span_raw_is(w+h+1,"most")))||((span_raw_is(w+h,"more")||span_raw_is(w+h,"less"))&&span_raw_is(w+h+1,"than"))))h+=2;
                        size_t u=measure_number_end(w,h,z);
                        if(u==h||u>=z)continue;
                        unsigned unit=measure_unit(w+u);
                        size_t end=u+1;
                        if((dimension&RMEASURE_SPEED)&&(unit&RMEASURE_LENGTH)&&u+2<z&&span_raw_is(w+u+1,"per")&&measure_unit(w+u+2)==RMEASURE_TIME){unit=RMEASURE_SPEED;end=u+3;}
                        if(!(unit&dimension))continue;
                        if(span_raw_is(q+1,"old")&&(end>=z||!span_raw_is(w+end,"old")))continue;
                        if(copular&&(span_raw_is(q+1,"tall")||span_raw_is(q+1,"wide")||span_raw_is(q+1,"high")||span_raw_is(q+1,"deep"))&&(end>=z||!span_raw_equal(q+1,w+end)))continue;
                        if(span_raw_is(q+1,"long")&&end<z&&span_raw_is(w+end,"old"))continue;
                        if(unit==RMEASURE_FREQ){
                            if(end+1>=z||(!span_raw_is(w+end,"a")&&!span_raw_is(w+end,"per")&&!span_raw_is(w+end,"every")))continue;
                            size_t period=end+1,after=measure_number_end(w,period,z);
                            if(after>period)period=after;
                            if(period>=z||measure_unit(w+period)!=RMEASURE_TIME)continue;
                            end=period+1;
                        }

                        /* A measurement must be the direct complement
                         * or an explicitly marked adjunct. Remaining
                         * question operands must match outside it. */
                        size_t marker=i;
                        if(i>v+1&&(span_raw_is(w+i-1,"for")||span_raw_is(w+i-1,"by")||span_raw_is(w+i-1,"about")))marker--;
                        if(tail<n&&!local_tail_match(k,q,tail,n,w,v+1,marker)&&!local_tail_match(k,q,tail,n,w,end,z))continue;
                        if(tail==n&&marker!=v+1&&marker==i)continue;
                        if(span_raw_is(q+1,"long")&&(unit&RMEASURE_LENGTH)&&copular&&end<z&&!span_raw_is(w+end,"long")&&!span_raw_is(w+end,"in"))continue;
                        if(e->n==CHAT_EVIDENCE_MAX){limited=true;break;}
                        ok=local_add(e,w,i,end,s,LOCAL_COUNT);
                        i=end-1;
                    }
                }
            }
        }
    }
    for(size_t j=0;j<count;j++)free(parts[j]);
    free(parts);if(limited)evidence_free(e);return ok;
}

/* A scalar polar question is a value comparison on a functional
 * coordinate. Compile it into a missing-value query, then compare only
 * source-backed values with identical units and conditions. An unknown
 * value, approximate value, or competing values do not prove "No". */
typedef enum { SCALAR_EXACT,SCALAR_GT,SCALAR_GE,SCALAR_LT,SCALAR_LE } ScalarCompare;
static bool scalar_number(const SpanWord*w,size_t a,size_t z,double*out){
    if(a>=z)return false;
    char*surface=span(w[a].a,w[z-1].z);if(!surface)return false;
    bool ok=false;double v=0;
    if(isdigit((unsigned char)*surface)){
        char clean[128];size_t n=0,digits=0;bool bounded=true;
        for(const char*p=surface;*p;p++)if(*p!=','){
            if(n+1>=sizeof clean){bounded=false;break;}
            if(isdigit((unsigned char)*p))digits++;
            clean[n++]=*p;
        }
        clean[n]=0;char*end=NULL;v=strtod(clean,&end);ok=bounded&&digits<=15&&end&&*clean&&!*end&&isfinite(v);
    }else{
        ChatBuf b={0};if(cb_fmt(&b,"%s units",surface)){
            size_t amount=0;char*value=NULL;const char*rest=NULL;
            ok=quantity_prefix(b.s,&amount,&rest,&value)&&rest&&chat_equal(rest,"units");
            if(ok&&amount>9007199254740991ULL)ok=false;
            if(ok)v=(double)amount;
            free(value);
        }
        free(b.s);
    }
    free(surface);if(ok)*out=v;return ok;
}
static bool scalar_compare(double actual,double requested,ScalarCompare op){
    switch(op){case SCALAR_GT:return actual>requested;case SCALAR_GE:return actual>=requested;
        case SCALAR_LT:return actual<requested;case SCALAR_LE:return actual<=requested;default:return actual==requested;}
}
static bool scalar_polar_measure(const Knowledge*k,const char*body,const char*question,Evidence*e){
    SpanWord q[96];size_t n=span_words(question,q,96);
    if(n<5||n==96||!read_aux_be(q)||!measure_dimension(q+n-1)||span_raw_is(q+n-1,"much")||span_raw_is(q+n-1,"often"))return true;
    for(size_t i=1;i<n;i++)if(span_raw_is(q+i,"or")||span_raw_is(q+i,"not")||span_raw_is(q+i,"about")||span_raw_is(q+i,"approximately")||span_raw_is(q+i,"nearly")||span_raw_is(q+i,"if")||span_raw_is(q+i,"unless"))return true;
    /* [aux] [subject] [comparison] [quantity] [unit] [dimension] */
    size_t number=2;
    while(number+2<n&&measure_number_end(q,number,n)==number)number++;
    if(number+2>=n)return true;
    size_t unit=measure_number_end(q,number,n);
    if(unit+2!=n||!(measure_unit(q+unit)&measure_dimension(q+n-1)))return true;
    ScalarCompare op=SCALAR_EXACT;size_t subject_end=number;
    if(number>=4){
        if(span_raw_is(q+number-2,"more")&&span_raw_is(q+number-1,"than")){op=SCALAR_GT;subject_end-=2;}
        else if(span_raw_is(q+number-2,"less")&&span_raw_is(q+number-1,"than")){op=SCALAR_LT;subject_end-=2;}
        else if(span_raw_is(q+number-2,"at")&&span_raw_is(q+number-1,"least")){op=SCALAR_GE;subject_end-=2;}
        else if(span_raw_is(q+number-2,"at")&&span_raw_is(q+number-1,"most")){op=SCALAR_LE;subject_end-=2;}
    }
    if(subject_end<=1)return true;
    char*subject=span(q[1].a,q[subject_end-1].z);if(!subject)return false;
    bool valid=safe_subject(subject)&&!pronoun(subject);
    double requested=0;if(!valid||!scalar_number(q,number,unit,&requested)){free(subject);return true;}
    ChatBuf ask={0};bool ok=cb_fmt(&ask,"How %.*s %.*s %s?",(int)(q[n-1].z-q[n-1].a),q[n-1].a,(int)(q[0].z-q[0].a),q[0].a,subject);
    free(subject);Evidence values={0};if(ok)ok=reading_measure_query(k,body,ask.s,&values);free(ask.s);
    double actual=0;bool established=false,ambiguous=false;
    for(size_t i=0;i<values.n&&ok;i++){
        SpanWord w[96];size_t z=span_words(values.e[i].value,w,96);size_t u=measure_number_end(w,0,z);double v=0;
        if(!u||u+1!=z||!lexical_noun_equal(w[u].stem,q[unit].stem)||!scalar_number(w,0,u,&v)){ambiguous=true;break;}
        if(established&&actual!=v){ambiguous=true;break;}
        actual=v;established=true;
    }
    if(ok&&established&&!ambiguous)for(size_t i=0;i<values.n&&ok;i++)
        ok=evidence_add(e,scalar_compare(actual,requested,op)?"一致":"反証","提示資料（同一主体・次元・単位の数値比較）",values.e[i].document,"reading-scalar-polar-v1");
    evidence_free(&values);return ok;
}

/* 年齢条件付き事象は年齢・主体・事象・時点を一つの座標に
 * まとめる。年齢が別人物や別事象に帰属する場合は採用しない。 */
static bool reading_event_age(const Knowledge*k,const char*body,const char*question,Evidence*e){
    SpanWord q[96];size_t n=span_words(question,q,96);
    if(n<7||n==96||!span_raw_is(q,"how")||!span_raw_is(q+1,"old")||!read_aux_be(q+2))return true;
    size_t when=4;while(when<n&&!span_raw_is(q+when,"when"))when++;
    if(when+2>=n)return true;
    size_t vp=when+2;bool pronominal=span_raw_is(q+when+1,"he")||span_raw_is(q+when+1,"she")||span_raw_is(q+when+1,"they");
    if(!pronominal){
        while(vp<n&&!local_finite(k,q+vp))vp++;
        if(vp==n||!local_same_np(k,q+3,when-3,q+when+1,vp-when-1))return true;
    }
    if(!local_finite(k,q+vp))return true;
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    for(size_t i=0;i<ns&&ok&&!limited;i++){
        const char*src=parts[i];if(!local_proposition(src)||strchr(src,'?'))continue;
        SpanWord w[256];size_t nw=span_words(src,w,256);if(nw<5||nw==256)continue;
        size_t a=0,number=0,endnum=0,actor=0,verb=0;
        if(span_raw_is(w,"at")){
            a=1;if(a<nw&&span_raw_is(w+a,"the"))a++;
            if(a>=nw||!span_raw_is(w+a,"age"))continue;
            number=a+1;if(number<nw&&span_raw_is(w+number,"of"))number++;
            endnum=measure_number_end(w,number,nw);
            if(endnum<=number||endnum>=nw)continue;
            const char*sep=w[endnum-1].z;while(isspace((unsigned char)*sep))sep++;
            if(*sep!=',')continue;
            actor=endnum;
        }else if(span_raw_is(w,"when")){
            size_t be=2;while(be<nw&&be<15&&!read_aux_be(w+be))be++;
            if(be>=nw||be>=15||!local_same_np(k,q+3,when-3,w+1,be-1))continue;
            number=be+1;endnum=measure_number_end(w,number,nw);
            if(endnum<=number||endnum+2>=nw||!span_raw_is(w+endnum,"years")||!span_raw_is(w+endnum+1,"old"))continue;
            const char*sep=w[endnum+1].z;while(isspace((unsigned char)*sep))sep++;
            if(*sep!=',')continue;
            actor=endnum+2;
        }else continue;
        verb=actor+1;while(verb<nw&&verb-actor<16&&!local_finite(k,w+verb))verb++;
        if(verb>=nw||verb-actor>=16||!local_same_np(k,q+3,when-3,w+actor,verb-actor))continue;
        if(!local_predicate_align(k,q+vp,w+verb)||!local_tail_match(k,q,vp+1,n,w,verb+1,nw))continue;
        char*value=span(w[number].a,w[endnum-1].z);if(!value){ok=false;break;}
        if(e->n==CHAT_EVIDENCE_MAX)limited=true;
        else ok=evidence_add(e,value,"提示資料（事象時点の年齢）",src,"reading-event-age-v1");
        free(value);
    }
    for(size_t i=0;i<ns;i++)free(parts[i]);
    free(parts);
    if(limited)evidence_free(e);
    return ok;
}
/* 名称を照会する受動構文を名前属性へ射影。原文の明示的な
 * named/called 補語のみを値とし、分類名や別人の名称を代用しない。 */
static bool reading_named_description(const Knowledge*k,const char*body,const char*question,Evidence*e){
    SpanWord q[96];size_t n=span_words(question,q,96);
    if(n<4||n==96||!span_raw_is(q,"what")||!read_aux_be(q+1)||
       (!span_raw_is(q+n-1,"called")&&!span_raw_is(q+n-1,"named")))return true;
    size_t end=n-1;
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    for(size_t i=0;i<ns&&ok&&!limited;i++){
        const char*src=parts[i];if(!local_proposition(src)||strchr(src,'?'))continue;
        SpanWord w[256];size_t nw=span_words(src,w,256);if(nw<4||nw==256)continue;
        for(size_t be=1;be+2<nw&&be<15&&ok&&!limited;be++){
            if(!read_aux_be(w+be)||!local_same_np(k,q+2,end-2,w,be))continue;
            size_t label=be+1;
            if(span_article(w+label)){
                label++;while(label<nw&&label-be<7&&!span_raw_is(w+label,"named")&&!span_raw_is(w+label,"called"))label++;
                if(label>=nw||label-be>=7||!local_person(k,w,be+2,label))continue;
            }
            if(label+1>=nw||(!span_raw_is(w+label,"named")&&!span_raw_is(w+label,"called")))continue;
            size_t z=label+1;while(z<nw&&z-label<=8&&isupper((unsigned char)*w[z].a)&&!pronoun(w[z].stem)&&!local_finite(k,w+z))z++;
            if(z==label+1)continue;
            char*name=span(w[label+1].a,w[z-1].z);if(!name){ok=false;break;}
            if(e->n==CHAT_EVIDENCE_MAX)limited=true;
            else ok=evidence_add(e,name,"提示資料（明示名称補語）",src,"reading-named-description-v1");
            free(name);
        }
    }
    for(size_t i=0;i<ns;i++)free(parts[i]);
    free(parts);
    if(limited)evidence_free(e);
    return ok;
}
/* Local polar entailment shares the semantic noun/predicate coordinates
 * with extractive reading. Unlike a substring match, a question's
 * participant and argument positions must be accounted for. Negative
 * entailment may not discard a requested or source qualifier. */
static bool polar_term(const Knowledge*k,const SpanWord*q,size_t qn,const SpanWord*w,size_t wn,bool exact){
    if(!qn||!wn)return qn==wn;
    if(qn==wn){
        bool same=true;for(size_t i=0;i<qn;i++)if(!(exact?span_raw_equal(q+i,w+i):local_word(k,q+i,w+i)))same=false;
        if(same)return true;
    }
    if(exact)return false;
    if(local_same_np(k,q,qn,w,wn))return true;
    while(wn>1&&span_adverb(k,w)&&!span_raw_is(w,"not")&&!span_raw_is(w,"never")){w++;wn--;}
    if(qn!=wn)return false;
    for(size_t i=0;i<qn;i++)if(!local_word(k,q+i,w+i))return false;
    return true;
}
static bool polar_arguments(const Knowledge*k,const SpanWord*q,size_t a,size_t n,const SpanWord*w,size_t b,size_t z,bool exact){
    /* Compare ordered grammatical operands. An additional affirmative
       adjunct can be absent from the question, never from a negative
       assertion being generalized. */
    while(a<n){
        if(b>=z)return false;
        if(local_prep(q+a)){
            if(!span_raw_equal(q+a,w+b))return false;
            a++;b++;continue;
        }
        size_t qa=a+1,wb=b+1;
        while(qa<n&&!local_prep(q+qa))qa++;
        while(wb<z&&!local_prep(w+wb)&&!read_clause_boundary(w[wb-1].z,w[wb].a))wb++;
        if(!polar_term(k,q+a,qa-a,w+b,wb-b,exact))return false;
        a=qa;b=wb;
    }
    if(b==z)return true;
    if(exact)return false;
    if(local_prep(w+b)){
        ReadKind kind=RD_STATE;size_t width=0;
        if(adjunct(w[b].a,&kind,&width)&&(kind==RD_PLACE||kind==RD_TIME))return true;
        if(span_raw_is(w+b,"with")||span_raw_is(w+b,"by")||span_raw_is(w+b,"for"))return true;
        return false;
    }
    /* Intransitive request for the occurrence of an explicitly asserted
       transitive event is licensed only when no argument was requested. */
    return false;
}
static bool polar_assertion_scope(const char*s,bool negative){
    if(!negative)return local_proposition(s);
    if(!safe_clause(s))return false;
    static const char*const blocked[]={" thought "," thinks "," believed "," believes "," hoped "," wanted "," planned "," tried "," imagined "," wondered "," supposed "," seemed "," heard "," learned "," claimed "," rather than "," instead of "," because "," that "," or "," but "," yet "};
    for(size_t j=0;j<sizeof blocked/sizeof *blocked;j++)if(find(s,blocked[j]))return false;
    return !at(s,"if ")&&!at(s,"unless ")&&!at(s,"whether ");
}
static bool reading_local_polar(const Knowledge*k,const char*body,const char*question,Evidence*e){
    SpanWord q[96];size_t n=span_words(question,q,96);
    if(n<3||n==96||(!read_aux_be(q)&&!read_aux_do(q)))return true;
    for(size_t i=1;i<n;i++)if(span_raw_is(q+i,"or")||span_raw_is(q+i,"if")||span_raw_is(q+i,"unless")||span_raw_is(q+i,"never")||span_raw_is(q+i,"all")||span_raw_is(q+i,"every")||span_raw_is(q+i,"any")||span_raw_is(q+i,"only")||span_raw_is(q+i,"always"))return true;
    bool copular=read_aux_be(q),ok=true,limited=false;
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t count=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);
    for(size_t j=0;j<count&&ok&&!limited;j++){
        const char*s=parts[j];SpanWord w[256];size_t nw=span_words(s,w,256);
        if(nw<2||nw==256||strchr(s,'?'))continue;
        size_t start=0;
        /* A closed fronted adjunct leaves an independent matrix. */
        const char*comma=strchr(s,',');ReadKind lead=RD_STATE;size_t width=0;
        if(comma&&adjunct(s,&lead,&width)&&(lead==RD_TIME||lead==RD_PLACE)){
            while(start<nw&&w[start].a<comma)start++;
        }
        for(size_t v=start+1;v<nw&&v<=start+20&&ok&&!limited;v++){
            size_t se=v;while(se>start+1&&span_adverb(k,w+se-1))se--;
            if(read_clause_boundary(w[start].a,w[se-1].z))break;
            char*actor=span(w[start].a,w[se-1].z);if(!actor){ok=false;break;}
            bool subject=safe_subject(actor)&&!pronoun(actor);free(actor);if(!subject)continue;
            for(size_t p=2;p<=n&&ok&&!limited;p++){
                bool qneg=p<n&&span_raw_is(q+p,"not");size_t qp=p+(qneg?1:0);
                if(!local_same_np(k,q+1,p-1,w+start,se-start))continue;
                bool neg=false;size_t wp=v;
                if(copular){
                    if(!span_raw_equal(w+v,q)&&!span_negated_aux(w+v,q))continue;
                    neg=span_negated_aux(w+v,q);wp++;
                    if(wp<nw&&span_raw_is(w+wp,"not")){if(neg)continue;neg=true;wp++;}
                    if(qp==n||wp==nw)continue;
                }else{
                    if(qp>=n||!span_finite_action(k,q+qp,false))continue;
                    unsigned form=span_raw_is(q,"did")?LX_PAST:span_raw_is(q,"does")?LX_THIRD:LX_BASE;
                    if(span_raw_equal(w+wp,q)||span_negated_aux(w+wp,q)){
                        neg=span_negated_aux(w+wp,q);wp++;
                        if(wp<nw&&span_raw_is(w+wp,"not")){if(neg)continue;neg=true;wp++;}
                        if(!neg||wp>=nw||!span_raw_equal(w+wp,q+qp))continue;
                    }else{
                        /* A perfect assertion explicitly locates a completed
                           event before the reference time. The occurrence
                           is available to past-tense questions. A progressive
                           form does not establish completion. */
                        unsigned actual=form;
                        if(form==LX_PAST&&span_raw_is(w+wp,"had")&&wp+1<nw){wp++;actual=LX_PART;}
                        if(span_raw_is(w+wp,"never")&&wp+1<nw){neg=true;wp++;}
                        if(!span_inflected(k,w+wp,q+qp,actual)){
                            /* For a positive assertion only, an independently
                               attested narrower event can
                               establish the requested event, with tense
                               checked on the source rather than its lemma. */
                            if(neg||qneg)continue;
                            char*word=span(w[wp].a,w[wp].z),*asked=span(q[qp].a,q[qp].z);
                            if(!word||!asked){free(word);free(asked);ok=false;break;}
                            LexVerbs forms={0};bool finite=false;
                            if(lexical_verbs(k,word,&forms)&&!forms.limited)
                                for(size_t i=0;i<forms.count;i++)if(forms.candidates[i].known&&(forms.candidates[i].forms&actual)&&(local_event_subtype(asked,forms.candidates[i].lemma)||lexicon_verb_entails(k->lexicon,forms.candidates[i].lemma,asked)))finite=true;
                            free(word);free(asked);if(!finite)continue;
                        }
                    }
                    wp++;qp++;
                }
                if(!polar_assertion_scope(s,neg))continue;
                bool qualified=false;
                for(size_t h=wp;h<nw;h++)if(span_raw_is(w+h,"not")||span_raw_is(w+h,"never")||span_raw_is(w+h,"only")||span_raw_is(w+h,"except")||span_raw_is(w+h,"rather")||span_raw_is(w+h,"or")||span_raw_is(w+h,"and")||span_raw_is(w+h,"but")||span_raw_is(w+h,"yet")||span_raw_is(w+h,"if")||span_raw_is(w+h,"that"))qualified=true;
                if(qualified)continue;
                bool exact=neg||qneg;
                if(exact&&start)continue;
                if(qp==n&&!exact&&!copular){
                    /* The asserted event with its object entails that
                       the requested actor performed the event. */
                }else if(!polar_arguments(k,q,qp,n,w,wp,nw,exact))continue;
                if(e->n==CHAT_EVIDENCE_MAX){limited=true;break;}
                ok=evidence_add(e,neg==qneg?"一致":"反証","提示資料（局所命題の主体・作用・引数・肯否）",s,"reading-local-polar-v1");
            }
        }
    }
    for(size_t j=0;j<count;j++)free(parts[j]);
    free(parts);if(limited)evidence_free(e);return ok;
}

/* A causal edge is not an adjacency heuristic. Match the question's
 * effect proposition independently, then project the explicitly linked
 * reason or purpose. Fronted, postposed and intersentential causal
 * operators all retain the source document and scope. */
static bool causal_effect(const Knowledge*k,const char*effect,const char*probe,bool*matched){
    *matched=false;Evidence local={0};bool ok=reading_polar_exact(k,effect,probe,&local);
    if(ok&&!local.n)ok=reading_local_polar(k,effect,probe,&local);
    if(ok&&local.n){*matched=true;for(size_t i=0;i<local.n;i++)if(!chat_equal(local.e[i].value,"一致"))*matched=false;}
    evidence_free(&local);return ok;
}
static bool causal_pair(const Knowledge*k,const char*effect_a,const char*effect_z,const char*cause_a,const char*cause_z,const char*source,const char*probe,Evidence*e){
    char*effect=span_clean(effect_a,effect_z),*cause=span_clean(cause_a,cause_z);
    if(!effect||!cause){free(effect);free(cause);return false;}
    bool matched=false,ok=true;
    if(*effect&&*cause&&safe_clause(effect)&&safe_clause(cause)&&!at(cause,"if ")&&!at(cause,"unless ")&&!at(cause,"whether ")){
        ok=causal_effect(k,effect,probe,&matched);
        if(ok&&!matched&&local_proposition(cause)&&local_proposition(effect)){
            SpanWord w[96];size_t nw=span_words(effect,w,96);
            int kind=0,ref=nw>1&&nw<96?chain_pronoun(w):0;
            char*actor=ref?chain_nominal_actor(k,cause,&kind):NULL;
            if(actor&&chain_matches(kind,ref)){
                ChatBuf projected={0};ok=cb_fmt(&projected,"%s%s",actor,w[0].z);
                if(ok)ok=causal_effect(k,projected.s,probe,&matched);
                free(projected.s);
            }
            free(actor);
        }
        if(ok&&matched&&e->n<CHAT_EVIDENCE_MAX)ok=evidence_add(e,cause,"提示資料（明示因果・目的関係の作用照合）",source,"reading-causal-edge-v1");
    }
    free(effect);free(cause);return ok;
}
static bool reading_causal_edge(const Knowledge*k,const char*body,const char*question,Evidence*e){
    SpanWord q[96];size_t n=span_words(question,q,96);
    if(n<4||n==96||!span_raw_is(q,"why")||(!read_aux_do(q+1)&&!read_aux_be(q+1)))return true;
    char*probe=span(q[1].a,question+strlen(question));if(!probe)return false;
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts){free(probe);return false;}
    size_t ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    static const struct {const char*marker;bool front,reverse;} markers[]={
        {"because of ",true,false},{"because ",true,false},{"due to ",true,false},{"owing to ",true,false},{"as a result of ",true,false},{"in order to ",false,false},{"so as to ",false,false},{"so that ",false,false},{"therefore, ",false,true},{"therefore ",false,true},{"consequently, ",false,true},{"consequently ",false,true},{"as a consequence, ",false,true},{"as a consequence ",false,true},{"as a result, ",false,true},{"as a result ",false,true}
    };
    for(size_t j=0;j<ns&&ok&&!limited;j++){
        const char*s=parts[j],*end=s+strlen(s);if(!safe_clause(s))continue;
        for(size_t m=0;m<sizeof markers/sizeof *markers&&ok&&!limited;m++){
            const char*marker=markers[m].marker;size_t len=strlen(marker);
            if(markers[m].front&&at(s,marker)){
                const char*comma=strchr(s+len,',');
                if(comma&&comma>s+len)ok=causal_pair(k,comma+1,end,s+len,comma,s,probe,e);
            }else if(markers[m].reverse){
                if(j&&at(s,marker)&&local_proposition(parts[j-1])){
                    ChatBuf source={0};ok=cb_fmt(&source,"%s\n%s",parts[j-1],s);
                    if(ok)ok=causal_pair(k,s+len,end,parts[j-1],parts[j-1]+strlen(parts[j-1]),source.s,probe,e);
                    free(source.s);
                }
                const char*p=find(s,marker);
                if(ok&&p&&p>s&&isspace((unsigned char)p[-1])){
                    const char*cut=p;while(cut>s&&isspace((unsigned char)cut[-1]))cut--;
                    if(cut>s&&(cut[-1]==','||cut[-1]==';'))ok=causal_pair(k,p+len,end,s,cut-1,s,probe,e);
                }
            }else{
                const char*p=find(s,marker);
                if(p&&p>s&&isspace((unsigned char)p[-1])){
                    /* "because of" owns its entire preposition, not
                       the nested shorter "because" spelling. */
                    if(!strcmp(marker,"because ")&&at(p,"because of "))continue;
                    const char*cut=p;while(cut>s&&isspace((unsigned char)cut[-1]))cut--;
                    if(cut>s&&cut[-1]==',')cut--;
                    ok=causal_pair(k,s,cut,p+len,end,s,probe,e);
                }
            }
            if(e->n>=CHAT_EVIDENCE_MAX)limited=true;
        }
        if(ok&&!limited){
            const char*p=find(s,", so ");
            if(p)ok=causal_pair(k,p+5,end,s,p,s,probe,e);
            if(e->n>=CHAT_EVIDENCE_MAX)limited=true;
        }
    }
    for(size_t j=0;j<ns;j++)free(parts[j]);
    free(parts);free(probe);if(limited)evidence_free(e);return ok;
}

/* Split only independently asserted matrices at explicit grammatical
 * boundaries. In particular, a sentence containing reported speech or
 * a conjecture may still contain another independently asserted
 * coordinate. Quotes and parenthetical scopes are not sentence breaks.
 * Evidence always retains the complete original sentence. */
static bool reading_asserted_attribution(const Knowledge*k,const char*s);
static bool reading_independent_clause(const Knowledge*k,const char*source,const char*a,const char*z,const char*q,Evidence*out,bool*polar){
    char*clause=span(a,z);if(!clause)return false;
    /* 引用を伴う独立節は発話関係としてだけ評価する。
       同じ節の引用内容を独立した世界事実には昇格させない。 */
    bool quoted=strchr(clause,'"')||strstr(clause,"“");
    if(quoted){
        if(!reading_asserted_attribution(k,clause)){free(clause);return true;}
        Evidence local={0};bool ok=reading_dialogue_quote(k,clause,q,&local);
        if(ok&&!local.n){char*focus=NULL;ok=reading_speech_gap(k,clause,q,&local,&focus);free(focus);}
        if(ok&&local.n&&out->n&&*polar){evidence_free(out);evidence_free(&local);free(clause);return true;}
        for(size_t j=0;j<local.n&&ok;j++){
            if(out->n==CHAT_EVIDENCE_MAX){evidence_free(out);break;}
            ok=evidence_add(out,local.e[j].value,"提示資料（独立した発話・引用関係）",source,local.e[j].version);
        }
        evidence_free(&local);free(clause);return ok;
    }
    char*actor=local_proposition(clause)?projection_actor(k,clause):NULL;
    if(!actor){free(clause);return true;}
    free(actor);
    Evidence local={0};bool ok=true,p=false;
    ok=reading_polar_exact(k,clause,q,&local);p=local.n>0;
    if(ok&&!local.n){ok=reading_local_polar(k,clause,q,&local);p=local.n>0;}
    if(ok&&!local.n)ok=reading_measure_query(k,clause,q,&local);
    if(ok&&!local.n)ok=reading_local_query(k,clause,q,&local);
    if(ok&&!local.n)ok=reading_clause_gap_query(k,clause,q,&local);
    if(ok&&!local.n)ok=reading_anchored_role_query(k,clause,q,&local);
    if(ok&&!local.n)ok=reading_nominal_coordinate(k,clause,q,&local);
    if(ok&&local.n&&out->n&&p!=*polar){evidence_free(out);evidence_free(&local);free(clause);return true;}
    if(ok&&local.n)*polar=p;
    for(size_t j=0;j<local.n&&ok;j++){
        if(out->n==CHAT_EVIDENCE_MAX){evidence_free(out);break;}
        ok=evidence_add(out,local.e[j].value,"提示資料（独立節の意味射影）",source,local.e[j].version);
    }
    evidence_free(&local);free(clause);return ok;
}
/* A coordinate or nonrestrictive clause carries the same subject
 * without spelling it twice. Compile each asserted predicate with that
 * subject before selecting the requested role. Negative scope is not
 * distributed through an ordinary conjunction. */
static bool reading_shared_matrices(const Knowledge*k,const char*body,const char*q,Evidence*e,bool*polar){
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t n=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true;
    for(size_t i=0;i<n&&ok;i++){
        const char*s=parts[i];
        if(strpbrk(s,"?;:()\"")||strstr(s,"“")||!safe_clause(s))continue;
        const char*split=find(s," but ");bool contrast=split!=NULL;
        if(!split)split=find(s," yet "),contrast=split!=NULL;
        if(!split)split=find(s," and ");
        if(split){
            const char*right=split+5;
            if(find(right," and ")||find(right," but ")||find(right," yet "))continue;
            char*left=span(s,split);if(!left){ok=false;break;}
            bool neg=find(left," not ")||find(left," never ")||find(left,"n't");
            bool valid=projection_scope(left)||(contrast&&neg&&polar_assertion_scope(left,true));
            /* Reported or nonfactive negative matrices are not
               permitted to lend their subject to another predicate. */
            if(neg&&(find(left," want ")||find(left," intend ")||find(left," plan ")||
                find(left," try ")||find(left," hope ")||find(left," think ")||
                find(left," believe ")||find(left," to ")||find(left," and ")))valid=false;
            char*actor=valid?projection_actor(k,left):NULL;
            SpanWord w[96];size_t nw=span_words(right,w,96);
            char*other=projection_actor(k,right);
            if(actor&&!other&&nw>=2&&nw<96&&w[0].a==right&&projection_finite(k,w,true)&&
                projection_scope(right)&&local_proposition(right)){
                ChatBuf b={0};ok=cb_fmt(&b,"%s %s",actor,right);
                if(ok){
                    char*va=projection_actor(k,b.s);
                    if(va&&np_equal(va,actor)){
                        if(!neg)ok=reading_independent_clause(k,s,left,left+strlen(left),q,e,polar);
                        if(ok)ok=reading_independent_clause(k,s,b.s,b.s+b.n,q,e,polar);
                    }
                    free(va);
                }
                free(b.s);
            }
            free(actor);free(other);free(left);
            continue;
        }
        if(!projection_scope(s)||!local_proposition(s))continue;
        const char*comma=strchr(s,',');if(!comma)continue;
        const char*rel=comma+1;while(isspace((unsigned char)*rel))rel++;
        size_t skip=at(rel,"who ")?4:at(rel,"which ")?6:0;
        const char*close=strchr(rel,',');if(!close||strchr(close+1,','))continue;
        char*ante=span(s,comma);if(!ante){ok=false;break;}
        if(!safe_subject(ante)||pronoun(ante)||(!proper(ante)&&article(ante)==ante)){free(ante);continue;}
        ChatBuf matrix={0},relative={0};
        ok=cb_fmt(&matrix,"%s%s",ante,close+1);
        if(ok&&skip)ok=cb_fmt(&relative,"%s %.*s",ante,(int)(close-rel-skip),rel+skip);
        if(ok){
            char*ma=projection_actor(k,matrix.s),*ra=skip?projection_actor(k,relative.s):NULL;
            /* A nominal appositive must be a bounded noun phrase,
               not a participial/adverbial or hypothetical clause. */
            bool appos=false;
            if(!skip){
                char*nom=span(rel,close);
                if(!nom)ok=false;
                else{
                    SpanWord w[48];size_t nw=span_words(nom,w,48);
                    appos=nw>=2&&nw<48&&span_article(w)&&safe_subject(nom);
                    for(size_t j=1;j<nw&&appos;j++)if(local_prep(w+j)||projection_finite(k,w+j,true))appos=false;
                }
                free(nom);
            }
            if(ok&&ma&&np_equal(ma,ante)&&((ra&&np_equal(ra,ante))||appos)){
                ok=reading_independent_clause(k,s,matrix.s,matrix.s+matrix.n,q,e,polar);
                if(ok&&ra)ok=reading_independent_clause(k,s,relative.s,relative.s+relative.n,q,e,polar);
            }
            free(ma);free(ra);
        }
        free(ante);free(matrix.s);free(relative.s);
    }
    for(size_t i=0;i<n;i++)free(parts[i]);
    free(parts);return ok;
}

/* 一列の並列述語を独立した意味座標へ射影する。列挙された
 * 名詞は節ではない。省略主語を補うのは、一つ前の明示主語と
 * 実際の定形述語を全要素で検証できた場合だけである。 */
static bool reading_series_matrices(const Knowledge*k,const char*body,const char*q,Evidence*e,bool*polar){
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t n=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true;
    for(size_t i=0;i<n&&ok;i++){
        const char*s=parts[i],*a=s,*p=s;char*unit[32]={0};size_t count=0;bool joined=false,valid=true;
        if(!projection_scope(s)||!local_proposition(s)||strpbrk(s,"\"?")||strstr(s,"“")||!find(s," and "))continue;
        while(*p&&valid&&ok){
            bool comma=*p==',',andword=p>s&&p[-1]==' '&&at(p,"and ");
            if(!comma&&!andword){p++;continue;}
            const char*z=p;while(z>a&&isspace((unsigned char)z[-1]))z--;
            if(z<=a||count>=31){valid=false;break;}
            unit[count]=span(a,z);if(!unit[count++]){ok=false;break;}
            p+=comma?1:4;while(isspace((unsigned char)*p))p++;
            if(andword)joined=true;
            if(comma&&at(p,"and ")){joined=true;p+=4;while(isspace((unsigned char)*p))p++;}
            a=p;
        }
        if(ok&&valid&&a<p&&count<32){unit[count]=span(a,p);if(!unit[count++])ok=false;}
        else valid=false;
        if(!joined||count<3)valid=false;
        char*active=NULL;char*projected[32]={0};
        for(size_t j=0;j<count&&ok&&valid;j++){
            if(!local_proposition(unit[j])||!projection_scope(unit[j])){valid=false;break;}
            SpanWord w[96];size_t nw=span_words(unit[j],w,96);
            if(nw<2||nw==96){valid=false;break;}
            char*own=projection_actor(k,unit[j]);
            if(own){free(active);active=own;projected[j]=chat_dup(unit[j]);if(!projected[j])ok=false;}
            else if(j&&active&&projection_finite(k,w,true)){
                ChatBuf b={0};ok=cb_fmt(&b,"%s %s",active,unit[j]);
                char*check=ok?projection_actor(k,b.s):NULL;
                if(!check||!np_equal(check,active))valid=false;
                free(check);projected[j]=cb_take(&b);if(!projected[j])ok=false;
            }else valid=false;
        }
        if(ok&&valid){
            Evidence local={0};bool pl=false;
            for(size_t j=0;j<count&&ok;j++)ok=reading_independent_clause(k,s,projected[j],projected[j]+strlen(projected[j]),q,&local,&pl);
            if(local.n&&e->n&&pl!=*polar){evidence_free(e);valid=false;}
            if(ok&&valid&&local.n){*polar=pl;for(size_t j=0;j<local.n&&ok;j++){
                if(e->n==CHAT_EVIDENCE_MAX){evidence_free(e);break;}
                ok=evidence_add(e,local.e[j].value,"提示資料（並列述語の主語保持）",s,local.e[j].version);
            }}
            evidence_free(&local);
        }
        free(active);for(size_t j=0;j<count;j++){free(unit[j]);free(projected[j]);}
    }
    for(size_t j=0;j<n;j++)free(parts[j]);free(parts);return ok;
}
/* Factive discourse connections are not conditional scope. Connective
 * ownership is parsed before projecting either asserted clause. The
 * independent reader verifies the actual participant and relation;
 * no answer is obtained from word overlap alone. */
static bool reading_factive_matrices(const Knowledge*k,const char*body,const char*q,Evidence*e,bool*polar){
    static const char*const markers[]={"although ","even though ","whereas ","because "};
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t n=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true;
    for(size_t i=0;i<n&&ok;i++){
        const char*s=parts[i];if(strchr(s,'?')||strchr(s,'"')||strstr(s,"“"))continue;
        for(size_t m=0;m<sizeof markers/sizeof *markers&&ok;m++){
            const char*a=NULL,*z=NULL,*b=NULL,*end=s+strlen(s);
            size_t width=strlen(markers[m]);
            if(at(s,markers[m])){
                a=s+width;z=strchr(a,',');if(!z)continue;b=z+1;
            }else{
                const char*link=find(s,markers[m]);
                if(!link||link==s||link[-1]!=' ')continue;
                a=s;z=link;while(z>a&&(z[-1]==' '||z[-1]==','))z--;
                b=link+width;
                /* Matrix-final because/contrast must be a separate
                 * finite subordinate clause, not a modified noun. */
            }
            if(a>=z||b>=end)continue;
            char*left=span(a,z),*right=span(b,end);
            if(!left||!right){free(left);free(right);ok=false;break;}
            char*la=NULL,*ra=NULL;
            if(projection_scope(left)&&projection_scope(right)&&local_proposition(left)&&local_proposition(right)){
                la=projection_actor(k,left);ra=projection_actor(k,right);
            }
            if(la&&ra){
                ok=reading_independent_clause(k,s,left,left+strlen(left),q,e,polar);
                if(ok)ok=reading_independent_clause(k,s,right,right+strlen(right),q,e,polar);
            }
            free(la);free(ra);free(left);free(right);
            if(e->n>=CHAT_EVIDENCE_MAX){evidence_free(e);goto done_factive;}
        }
    }
done_factive:
    for(size_t i=0;i<n;i++)free(parts[i]);
    free(parts);return ok;
}
/* A quoted complement may contain arbitrary modality; validate only
 * the external attribution before treating coordination as independent. */
static bool reading_asserted_attribution(const Knowledge*k,const char*s){
    const char*open=strchr(s,'"'),*curly=strstr(s,"“");size_t width=1;
    if(curly&&(!open||curly<open)){open=curly;width=3;}
    if(!open)return false;
    const char*close=width==1?strchr(open+1,'"'):strstr(open+3,"”");
    if(!close||strchr(close+width,'"')||strstr(close+width,"“"))return false;
    char*pre=span(s,open),*post=span(close+width,s+strlen(s));
    if(!pre||!post){free(pre);free(post);return false;}
    bool valid=true;const char*parts[]={pre,post};
    for(size_t i=0;i<2;i++){
        SpanWord words[48];size_t n=span_words(parts[i],words,48);
        if(n==48)valid=false;
        for(size_t j=0;j<n;j++){
            static const char *const barred[]={"if","unless","whether","although","because","before","after","when","while","that","not","never","may","might","could","would","should","must","probably","possibly","perhaps","allegedly","reported"};
            for(size_t k2=0;k2<sizeof barred/sizeof *barred;k2++)if(span_raw_is(words+j,barred[k2]))valid=false;
        }
    }
    ReadSpeech a={0},b={0};
    if(valid)valid=read_speech_roles(k,s,open,"say",&a)&&read_speech_roles(k,close+width,s+strlen(s),"say",&b)&&
        ((a.speaker&&!*post&&!b.speaker)||(b.speaker&&!*pre&&!a.speaker));
    read_speech_free(&a);read_speech_free(&b);free(pre);free(post);return valid;
}
static bool reading_independent_matrices(const Knowledge*k,const char*body,const char*q,Evidence*e,bool*polar){
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t n=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true;
    for(size_t j=0;j<n&&ok;j++){
        const char*s=parts[j];
        if(at(s,"if ")||at(s,"unless ")||at(s,"whether ")||at(s,"suppose ")||at(s,"imagine "))continue;
        const char*start=s,*cursor=s;bool quoted=false,split=false;unsigned brackets=0;
        for(;*cursor&&ok;cursor++){
            if(*cursor=='"'){quoted=!quoted;continue;}
            if(at(cursor,"“")){quoted=true;cursor+=2;continue;}
            if(at(cursor,"”")){quoted=false;cursor+=2;continue;}
            if(quoted)continue;
            if(*cursor=='('||*cursor=='['){brackets++;continue;}
            if(*cursor==')'||*cursor==']'){if(brackets)brackets--;continue;}
            if(brackets)continue;
            /* Explicit independent subjects do not need a comma to
               coordinate clauses. Require an asserted matrix and both
               sides to carry their own nominal actor before splitting. */
            size_t conjunction=0;
            if(cursor>s&&isspace((unsigned char)cursor[-1])&&(at(cursor,"and ")||at(cursor,"but ")||at(cursor,"yet "))){
                if(at(cursor,"and "))conjunction=4;
                else if(at(cursor,"but "))conjunction=4;
                else if(at(cursor,"yet "))conjunction=4;
            }
            if(*cursor!=';'&&*cursor!=','&&!conjunction)continue;
            const char*next=cursor+(conjunction?conjunction:1);while(isspace((unsigned char)*next))next++;
            if(conjunction){
                char*left=span(start,cursor);if(!left){ok=false;break;}
                char*actor=projection_scope(s)?projection_actor(k,left):NULL;
                bool assertion=actor||reading_asserted_attribution(k,left);
                free(left);free(actor);
                if(!assertion)continue;
            }
            if(*cursor==','){
                size_t lead=at(next,"and ")?4:at(next,"but ")?4:at(next,"yet ")?4:0;
                if(!lead)continue;
                next+=lead;
            }
            char*possible=projection_actor(k,next);
            if(!possible)continue;
            free(possible);
            ok=reading_independent_clause(k,s,start,cursor,q,e,polar);
            split=true;start=next;cursor=next-1;
        }
        if(ok&&split&&!quoted&&!brackets&&start<cursor)ok=reading_independent_clause(k,s,start,cursor,q,e,polar);
    }
    for(size_t j=0;j<n;j++)free(parts[j]);
    free(parts);return ok;
}
/* A temporal question has two propositions: a requested role and an
 * explicit anchor event. Match the anchor against a source clause before
 * projecting the missing role of its related clause. Before/after are
 * inverse relations, whereas when/while are symmetric only at the stated
 * concurrent event coordinate. No chronological adjacency is inferred. */
static int temporal_link(const SpanWord*w){
    if(span_raw_is(w,"after"))return 1;
    if(span_raw_is(w,"before"))return 2;
    if(span_raw_is(w,"when"))return 3;
    if(span_raw_is(w,"while"))return 4;
    return 0;
}
static bool temporal_past_matrix(const Knowledge*k,const char*s){
    if(!projection_scope(s)||!local_proposition(s))return false;
    char*actor=projection_actor(k,s);if(!actor)return false;
    SpanWord w[96],a[32];size_t n=span_words(s,w,96),an=span_words(actor,a,32);free(actor);
    if(!an||an>=n||an==32||n==96)return false;
    while(an<n&&span_adverb(k,w+an))an++;
    return an<n&&(span_raw_is(w+an,"was")||span_raw_is(w+an,"were")||span_raw_is(w+an,"had")||span_finite_action(k,w+an,true));
}
static bool temporal_same_anchor(const SpanWord*q,size_t qn,const char*clause){
    SpanWord w[96];size_t n=span_words(clause,w,96);
    if(n!=qn||n==96)return false;
    for(size_t j=0;j<n;j++)if(!span_raw_equal(q+j,w+j))return false;
    return true;
}
static bool reading_temporal_role(const Knowledge*k,const char*body,const char*question,Evidence*e){
    SpanWord q[96];size_t n=span_words(question,q,96);
    if(n<7||n==96||(!span_raw_is(q,"what")&&!span_raw_is(q,"who")&&!span_raw_is(q,"where")&&!span_raw_is(q,"how")))return true;
    size_t link=0;int relation=0;
    for(size_t j=3;j+2<n;j++){int r=temporal_link(q+j);if(r){if(link)return true;link=j;relation=r;}}
    if(!link)return true;
    char*anchor=span(q[link+1].a,q[n-1].z);if(!anchor)return false;
    if(!temporal_past_matrix(k,anchor)){free(anchor);return true;}free(anchor);
    ChatBuf ask={0};bool ok=cb_addn(&ask,q[0].a,(size_t)(q[link-1].z-q[0].a))&&cb_add(&ask,"?");
    char**parts=ok?calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts)):NULL;if(!parts){free(ask.s);return false;}
    size_t count=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool limited=false;
    for(size_t j=0;j<count&&ok&&!limited;j++){
        const char*s=parts[j];if(strchr(s,'?')||strchr(s,'"')||strstr(s,"“"))continue;
        SpanWord w[256];size_t nw=span_words(s,w,256);if(nw<6||nw==256)continue;
        size_t sep=SIZE_MAX;int rel=0;
        for(size_t i=0;i<nw;i++){int r=temporal_link(w+i);if(r){if(sep!=SIZE_MAX){sep=SIZE_MAX;break;}sep=i;rel=r;}}
        if(sep==SIZE_MAX||sep+2>=nw)continue;
        size_t a=0,z=sep,b=sep+1,end=nw;
        if(!sep){
            a=1;z=0;
            for(size_t i=3;i+2<nw;i++)if(read_clause_boundary(w[i-1].z,w[i].a)){
                const char*p=w[i-1].z;while(p<w[i].a&&isspace((unsigned char)*p))p++;
                if(*p==','){z=i;break;}
            }
            if(!z)continue;
            b=z;
        }
        if(a>=z||b>=end)continue;
        char*left=span(w[a].a,w[z-1].z),*right=span(w[b].a,w[end-1].z);
        if(!left||!right){free(left);free(right);ok=false;break;}
        if(temporal_past_matrix(k,left)&&temporal_past_matrix(k,right)){
            /* main R dependent; if the dependent comes first, swap
               the two surface operands, not the directed relation. */
            const char*primary=sep?left:right,*dependent=sep?right:left;
            const char*answer_clause=NULL;
            if(rel==relation&&temporal_same_anchor(q+link+1,n-link-1,dependent))answer_clause=primary;
            int inverse=rel==1?2:rel==2?1:rel;
            if(inverse==relation&&temporal_same_anchor(q+link+1,n-link-1,primary)){
                if(answer_clause){free(left);free(right);continue;}
                answer_clause=dependent;
            }
            if(answer_clause){
                Evidence local={0};bool polar=false;
                ok=reading_independent_clause(k,s,answer_clause,answer_clause+strlen(answer_clause),ask.s,&local,&polar);
                if(ok&&!local.n){
                    char*focus=NULL;ok=reading_span_query(k,answer_clause,ask.s,&local,&focus);free(focus);
                }
                for(size_t i=0;i<local.n&&ok&&!polar;i++){
                    if(e->n==CHAT_EVIDENCE_MAX){limited=true;break;}
                    ok=evidence_add(e,local.e[i].value,"提示資料（時間関係で束縛した事象座標）",s,"reading-temporal-role-v1");
                }
                evidence_free(&local);
            }
        }
        free(left);free(right);
    }
    for(size_t j=0;j<count;j++)free(parts[j]);
    free(parts);free(ask.s);if(limited)evidence_free(e);return ok;
}

/* A past, independently asserted temporal subordinate clause and its
 * matrix are each source facts. No dependent "before" clause is
 * projected here, because its mere mention need not establish occurrence.
 * Nonfinite "after V-ing" has explicit anterior aspect and inherits the
 * grammatical matrix subject; never infer this across a passive matrix,
 * a conditional, a quoted utterance, or a competing subject. */
static bool reading_temporal_matrices(const Knowledge*k,const char*body,const char*q,Evidence*e,bool*polar){
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t count=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    for(size_t j=0;j<count&&ok&&!limited;j++){
        const char*s=parts[j];if(strchr(s,'?')||strchr(s,'"')||strstr(s,"“")||strchr(s,';'))continue;
        SpanWord w[256];size_t nw=span_words(s,w,256);if(nw<5||nw==256)continue;
        size_t sep=SIZE_MAX;int rel=0;bool competing=false;
        for(size_t i=0;i<nw;i++){int r=temporal_link(w+i);if(r){if(sep!=SIZE_MAX){competing=true;break;}sep=i;rel=r;}}
        if(competing||sep==SIZE_MAX||rel==2||sep+2>=nw)continue;
        size_t a=0,z=sep,b=sep+1,end=nw;
        if(!sep){
            a=1;z=0;
            for(size_t i=3;i+2<nw;i++){
                const char*p=w[i-1].z;while(p<w[i].a&&isspace((unsigned char)*p))p++;
                if(*p==','){z=i;break;}
            }
            if(!z)continue;
            b=z;
        }
        if(a>=z||b>=end)continue;
        char*left=span(w[a].a,w[z-1].z),*right=span(w[b].a,w[end-1].z);
        if(!left||!right){free(left);free(right);ok=false;break;}
        const char*primary=sep?left:right,*dependent=sep?right:left;
        if(temporal_past_matrix(k,primary)){
            if(temporal_past_matrix(k,dependent)){
                ok=reading_independent_clause(k,s,primary,primary+strlen(primary),q,e,polar);
                if(ok)ok=reading_independent_clause(k,s,dependent,dependent+strlen(dependent),q,e,polar);
            }else if(rel==1&&projection_scope(dependent)&&local_proposition(dependent)){
                SpanWord dw[96],pw[96],aw[32];size_t dn=span_words(dependent,dw,96),pn=span_words(primary,pw,96);
                char*actor=projection_actor(k,primary);
                size_t an=actor?span_words(actor,aw,32):0;
                /* A direct lexical past action, not a passive or a
                   subject-control guess from a copula. */
                if(dn>=2&&dn<96&&pn<96&&an&&an<32&&an<pn&&span_finite_action(k,pw+an,true)&&!read_aux_be(pw+an)){
                    char*verb=span(dw[0].a,dw[0].z);LexVerbs f={0};LexVerb v={0};char*finite=NULL;
                    bool valid=verb&&lexical_verbs(k,verb,&f)&&lexical_select(&f,LX_ING,NULL,&v)&&v.known;
                    if(valid&&lexical_realize(k,v.lemma,LX_PAST,&finite)){
                        ChatBuf projected={0};ok=cb_fmt(&projected,"%s %s%s",actor,finite,dw[0].z);
                        if(ok)ok=reading_independent_clause(k,s,projected.s,projected.s+projected.n,q,e,polar);
                        free(projected.s);
                    }
                    free(finite);free(verb);
                }
                free(actor);
            }
        }
        free(left);free(right);
        if(e->n>=CHAT_EVIDENCE_MAX)limited=true;
    }
    for(size_t j=0;j<count;j++)free(parts[j]);
    free(parts);
    if(limited)evidence_free(e);
    return ok;
}

/* Completion operators license only their stated complement event.
 * Attempt, intention, permission, and mere ability do not. Construct
 * the finite event with the same controller and verify it through the
 * ordinary role extractors, rather than treating every infinitive as
 * a completed action. */
static bool reading_completion_event(const Knowledge*k,const char*body,const char*q,Evidence*e,bool*polar){
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t count=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true;
    for(size_t j=0;j<count&&ok;j++){
        const char*s=parts[j];if(!projection_scope(s)||!local_proposition(s)||strpbrk(s,",;:"))continue;
        SpanWord w[96];size_t n=span_words(s,w,96);if(n<4||n==96)continue;
        char*actor=projection_actor(k,s);if(!actor)continue;
        SpanWord a[32];size_t na=span_words(actor,a,32);if(!na||na==32||na+2>=n){free(actor);continue;}
        size_t g=na;while(g<n&&span_adverb(k,w+g))g++;
        if(g+2>=n){free(actor);continue;}
        bool infinitive=span_raw_is(w+g,"managed"),gerund=span_raw_is(w+g,"finished")||span_raw_is(w+g,"completed"),succeeded=span_raw_is(w+g,"succeeded");
        size_t v=g+1;
        if(infinitive&&span_raw_is(w+v,"to"))v++;
        else if(succeeded&&span_raw_is(w+v,"in")){v++;gerund=true;}
        else if(!gerund){free(actor);continue;}
        if(v+1>=n){free(actor);continue;}
        char*word=span(w[v].a,w[v].z);if(!word){free(actor);ok=false;break;}
        LexVerbs f={0};LexVerb x={0};
        bool valid=lexical_verbs(k,word,&f)&&lexical_select(&f,gerund?LX_ING:LX_BASE,NULL,&x)&&x.known;
        free(word);char*finite=NULL;
        if(valid&&lexical_realize(k,x.lemma,LX_PAST,&finite)){
            ChatBuf projected={0};ok=cb_fmt(&projected,"%s %s%s",actor,finite,w[v].z);
            if(ok)ok=reading_independent_clause(k,s,projected.s,projected.s+projected.n,q,e,polar);
            free(projected.s);
        }
        free(finite);free(actor);
    }
    for(size_t j=0;j<count;j++)free(parts[j]);
    free(parts);return ok;
}
/* A question's property head, owner and the source's property
 * coordinate can be expressed in different syntactic orders.
 * Reuse the existing nominal relation extractor; do not invent
 * an attribute merely because two operands occur nearby. */
static bool reading_property_coordinate(const Knowledge*k,const char*body,const char*qtext,Evidence*e){
    SpanWord q[96];size_t n=span_words(qtext,q,96);
    if(n<4||n==96||(!span_raw_is(q,"what")&&!span_raw_is(q,"which")))return true;
    size_t aux=2;while(aux<n&&aux<=5&&!read_aux_be(q+aux))aux++;
    if(aux>=n-1||aux>5||span_article(q+1)||span_raw_is(q+1,"kind")||span_raw_is(q+1,"type")||span_raw_is(q+1,"sort"))return true;
    for(size_t j=1;j<aux;j++)if(local_prep(q+j)||span_finite_action(k,q+j,true))return true;
    char*owner=span(q[aux+1].a,q[n-1].z),*property=span(q[1].a,q[aux-1].z);
    if(!owner||!property){free(owner);free(property);return false;}
    bool valid=safe_subject(owner)&&!pronoun(owner)&&safe_subject(property);
    for(size_t j=aux+1;j<n&&valid;j++)if(local_prep(q+j)||read_aux_be(q+j)||span_raw_is(q+j,"not"))valid=false;
    ChatBuf b={0};bool ok=true;
    if(valid)ok=cb_fmt(&b,"What %.*s the %s of %s?",(int)(q[aux].z-q[aux].a),q[aux].a,property,owner)&&reading_nominal_coordinate(k,body,b.s,e);
    free(b.s);free(owner);free(property);return ok;
}
/* Existence and possession are relation coordinates rather than
 * arbitrary co-occurrence. Extract quantified nominal objects and
 * exact location/owner operands, including inverted source grammar.
 * A count is returned only when an explicit source quantity binds the
 * requested nominal and all requested qualifiers. */
typedef struct {size_t noun_a,noun_z,owner_a,owner_z;bool count,exist,polar,negative;size_t aux;} PresenceQuery;
static bool presence_question(const SpanWord*q,size_t n,PresenceQuery*r){
    *r=(PresenceQuery){0};if(n<3||n==96)return false;
    size_t a=0,z=0;
    if(span_raw_is(q,"how")&&span_raw_is(q+1,"many")){a=2;r->count=true;}
    else if((span_raw_is(q,"what")||span_raw_is(q,"which"))){a=1;}
    else if(read_aux_be(q)||read_aux_do(q)){r->polar=true;r->aux=0;}
    else return false;
    if(!r->polar){
        z=a;while(z<n&&!read_aux_be(q+z)&&!read_aux_do(q+z))z++;
        if(z>=n||z==0||z+1>=n)return false;
        r->aux=z;r->noun_a=a;r->noun_z=z;
        if(r->count&&a==z)return false;
        if(read_aux_be(q+z)&&span_raw_is(q+z+1,"there")){r->exist=true;r->owner_a=z+2;r->owner_z=n;return true;}
        if(read_aux_do(q+z)&&span_raw_is(q+n-1,"have")&&z+2<n){r->owner_a=z+1;r->owner_z=n-1;return true;}
        return false;
    }
    if(read_aux_be(q)&&span_raw_is(q+1,"there")){
        r->exist=true;a=2;if(span_raw_is(q+a,"any"))a++;
        z=a;while(z<n&&!local_prep(q+z))z++;
        r->noun_a=a;r->noun_z=z;r->owner_a=z;r->owner_z=n;return a<z;
    }
    if(read_aux_do(q)){
        z=1;while(z<n&&!span_raw_is(q+z,"have"))z++;
        if(z<=1||z+1>=n)return false;
        r->owner_a=1;r->owner_z=z;a=z+1;if(span_raw_is(q+a,"any"))a++;
        r->noun_a=a;r->noun_z=n;return a<n;
    }
    return false;
}
static bool presence_location(const Knowledge*k,const SpanWord*q,size_t a,size_t z,const SpanWord*w,size_t b,size_t e){
    if(a==z)return true;
    if(a>=z||b>=e||!span_raw_equal(q+a,w+b)||!local_prep(q+a))return false;
    return local_same_np(k,q+a+1,z-a-1,w+b+1,e-b-1);
}
static bool presence_nominal(const Knowledge*k,const SpanWord*q,size_t a,size_t z,const SpanWord*w,size_t b,size_t e){
    if(a==z)return b<e;
    if(b>=e)return false;
    /* An existential count concerns the exact described set; a
       narrower source subclass is not a proof of the total. */
    while(a<z&&span_article(q+a))a++;
    while(b<e&&span_article(w+b))b++;
    if(a==z||b==e||z-a!=e-b)return false;
    for(size_t j=0;j<z-a;j++)if(!local_word(k,q+a+j,w+b+j))return false;
    return true;
}
static bool reading_presence_coordinate(const Knowledge*k,const char*body,const char*qtext,Evidence*e,bool*polar){
    SpanWord q[96];size_t n=span_words(qtext,q,96);PresenceQuery r;
    if(!presence_question(q,n,&r))return true;
    if(r.count&&r.noun_a==r.noun_z)return true;
    for(size_t j=0;j<n;j++)if(span_raw_is(q+j,"or")||span_raw_is(q+j,"not")||span_raw_is(q+j,"never")||span_raw_is(q+j,"only"))return true;
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    for(size_t j=0;j<ns&&ok&&!limited;j++){
        const char*s=parts[j];if(!safe_clause(s)||find(s," not ")||find(s," never ")||find(s,"n't")||find(s," or ")||find(s," if "))continue;
        SpanWord w[256];size_t nw=span_words(s,w,256);if(nw<3||nw==256)continue;
        size_t begin=0,end=nw,loc=nw,lead=0;bool past=false;
        if(r.exist){
            if(span_raw_is(w,"there")&&read_aux_be(w+1)){past=span_raw_is(w+1,"was")||span_raw_is(w+1,"were");begin=2;}
            else{
                /* Location-first inversion: In the vault there are
                   two cabinets. The location is a bound qualifier. */
                size_t d=1;while(d+2<nw&&!span_raw_is(w+d,"there"))d++;
                if(d+2>=nw||!read_aux_be(w+d+1)||!local_prep(w))continue;
                if(!presence_location(k,q,r.owner_a,r.owner_z,w,0,d))continue;
                past=span_raw_is(w+d+1,"was")||span_raw_is(w+d+1,"were");begin=d+2;lead=d;
            }
        }else{
            size_t v=1;while(v<nw&&!span_raw_is(w+v,"has")&&!span_raw_is(w+v,"have")&&!span_raw_is(w+v,"had"))v++;
            if(v>=nw-1||!local_same_np(k,q+r.owner_a,r.owner_z-r.owner_a,w,v))continue;
            past=span_raw_is(w+v,"had");begin=v+1;
        }
        bool qp=span_raw_is(q+r.aux,"did")||span_raw_is(q+r.aux,"was")||span_raw_is(q+r.aux,"were");
        if(qp!=past||begin>=nw)continue;
        if(read_clause_boundary(w[begin].a,w[nw-1].z))continue;
        for(size_t h=begin;h<nw;h++){
            if(span_raw_is(w+h,"and")||span_raw_is(w+h,"but")||span_raw_is(w+h,"or")){end=0;break;}
            if(local_prep(w+h)){loc=h;break;}
        }
        if(!end)continue;
        end=loc;
        if(r.exist&&!lead&&!presence_location(k,q,r.owner_a,r.owner_z,w,loc,nw))continue;
        if(!r.exist&&loc<nw)continue;
        /* With a leading location the remaining nominal must be
           complete; never drop an additional qualifier. */
        if(lead&&loc<nw)continue;
        if(begin>=end)continue;
        const char*rest=NULL;size_t count=0;char*amount=NULL;size_t noun=begin;
        bool explicit_count=quantity_prefix(w[begin].a,&count,&rest,&amount)&&rest;
        if(explicit_count){while(noun<end&&w[noun].a<rest)noun++;}
        else if(span_raw_is(w+begin,"no")){count=0;explicit_count=true;noun++;amount=chat_dup("0");}
        else if(span_raw_is(w+begin,"a")||span_raw_is(w+begin,"an")){count=1;explicit_count=true;noun++;amount=chat_dup("1");}
        if(!presence_nominal(k,q,r.noun_a,r.noun_z,w,noun,end)){free(amount);continue;}
        if(e->n>=CHAT_EVIDENCE_MAX){limited=true;free(amount);break;}
        if(r.count&&explicit_count&&amount)ok=evidence_add(e,amount,"提示資料（存在・所有の明示数量）",s,"reading-presence-v1");
        else if(r.polar&&explicit_count)ok=evidence_add(e,count?"一致":"反証","提示資料（存在・所有の明示命題）",s,"reading-presence-v1");
        else if(!r.count&&!r.polar&&r.noun_a==r.noun_z&&(!explicit_count||count))ok=local_add(e,w,begin,end,s,LOCAL_OBJECT);
        free(amount);
    }
    for(size_t j=0;j<ns;j++)free(parts[j]);
    free(parts);
    if(limited)evidence_free(e);
    if(e->n)*polar=r.polar;
    return ok;
}

/* A modal attitude, reported statement or intended act is itself an
 * asserted matrix fact. Its dependent proposition must not be promoted
 * into a performed event. Answer only questions that explicitly retain
 * the governing predicate; preserve the complement as source text. */
static bool content_governor(const SpanWord*w){
    static const char*const verbs[]={"want","hope","plan","intend","try","attempt","decide","wish","expect","think","believe","know","realize","learn","remember","forget","suppose","wonder","ask","say","tell","reply","report","claim","suggest","promise","agree","refuse","offer","choose","need","prefer","fear","imagine","consider","mean"};
    for(size_t j=0;j<sizeof verbs/sizeof *verbs;j++)if(span_raw_is(w,verbs[j]))return true;
    return false;
}
static bool reading_governed_content(const Knowledge*k,const char*body,const char*qtext,Evidence*e,bool*polar){
    SpanWord q[96];size_t n=span_words(qtext,q,96);if(n<3||n==96)return true;
    bool wh=span_raw_is(q,"what"),yesno=read_aux_do(q),progress=false;
    size_t aux=wh?1:0;
    if(wh&&!read_aux_do(q+aux)&&!read_aux_be(q+aux))return true;
    if(!wh&&!yesno)return true;
    if(wh&&read_aux_be(q+aux))progress=true;
    if(find(qtext," or ")||find(qtext," not ")||find(qtext," never ")||find(qtext," if "))return true;
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    for(size_t j=0;j<ns&&ok&&!limited;j++){
        const char*s=parts[j];SpanWord w[256];size_t nw=span_words(s,w,256);
        if(nw<3||nw==256||at(s,"if ")||at(s,"unless ")||at(s,"although ")||at(s,"whether "))continue;
        for(size_t p=aux+2;p<n&&p<=aux+10&&ok;p++){
            char*governor=NULL;
            if(progress){
                char*surface=span(q[p].a,q[p].z);LexVerbs v={0};LexVerb chosen={0};
                if(surface&&lexical_verbs(k,surface,&v)&&lexical_select(&v,LX_ING,NULL,&chosen)&&chosen.known)governor=chat_dup(chosen.lemma);
                free(surface);
                if(!governor)continue;
                SpanWord tmp[2];if(span_words(governor,tmp,2)!=1||!content_governor(tmp)){free(governor);continue;}
            }else if(!content_governor(q+p))continue;
            else governor=span(q[p].a,q[p].z);
            if(!governor){ok=false;break;}
            size_t a=p+1;bool action=wh&&a+2==n&&span_raw_is(q+a,"to")&&span_raw_is(q+a+1,"do");
            if(wh&&a!=n&&!action){free(governor);continue;}
            for(size_t v=1;v<nw&&v<=12&&ok&&!limited;v++){
                if(!local_same_np(k,q+aux+1,p-aux-1,w,v))continue;
                if(read_clause_boundary(w[0].a,w[v-1].z))continue;
                size_t source_verb=v;unsigned form=span_raw_is(q+aux,"did")?LX_PAST:span_raw_is(q+aux,"does")?LX_THIRD:LX_BASE;
                bool negative=false;
                if(progress){
                    if(!span_raw_equal(q+aux,w+v)||v+1>=nw)continue;
                    source_verb=v+1;form=LX_ING;
                }else if(span_raw_equal(q+aux,w+v)||span_negated_aux(w+v,q+aux)){
                    negative=span_negated_aux(w+v,q+aux);source_verb=v+1;form=LX_BASE;
                }
                if(source_verb<nw&&(span_raw_is(w+source_verb,"not")||span_raw_is(w+source_verb,"never"))){negative=true;source_verb++;}
                if(source_verb>=nw-1||(!yesno&&negative))continue;
                SpanWord g[2];if(span_words(governor,g,2)!=1||!span_inflected(k,w+source_verb,g,form))continue;
                size_t from=source_verb+1;
                /* The matrix has been completely accounted for up to
                   its lexical head. Preserve its dependent material.
                   Independent coordinated clauses remain separate. */
                size_t end=nw;
                for(size_t h=from;h<nw;h++){
                    if(h>from&&read_clause_boundary(w[h-1].z,w[h].a)){end=h;break;}
                    if(span_raw_is(w+h,"but")||span_raw_is(w+h,"yet")){end=h;break;}
                }
                if(end<=from)continue;
                if(yesno){
                    if(a==n){if(negative)continue;}
                    else{
                        if(n-a!=end-from)continue;
                        bool same=true;for(size_t h=0;h<n-a;h++)if(!span_raw_equal(q+a+h,w+from+h))same=false;
                        if(!same)continue;
                    }
                    ok=evidence_add(e,negative?"反証":"一致","提示資料（主節の作用と従属内容）",s,"reading-governed-content-v1");
                }else{
                    if(action){if(!span_raw_is(w+from,"to")||from+1==end)continue;from++;}
                    else if(span_raw_is(w+from,"that")&&from+1<end)from++;
                    if(from==end)continue;
                    ok=local_add(e,w,from,end,s,LOCAL_OBJECT);
                }
                if(e->n>=CHAT_EVIDENCE_MAX)limited=true;
            }
            free(governor);
        }
    }
    for(size_t j=0;j<ns;j++)free(parts[j]);
    free(parts);if(limited)evidence_free(e);if(e->n)*polar=yesno;return ok;
}

/* Explicit document-wide questions own the whole supplied passage,
 * not a missing property of one event. Return a source-extractive
 * overview or the protagonist supported by recurrent actor relations. */
static bool reading_document_query(const DocGraph*g,const char*body,const char*question,Evidence*e){
    SpanWord q[48];size_t n=span_words(question,q,48);
    if(n<3||n==48)return true;
    bool doc=false,topic=false,main=false,person=false,about=false;
    for(size_t j=0;j<n;j++){
        if(span_raw_is(q+j,"passage")||span_raw_is(q+j,"story")||span_raw_is(q+j,"text")||span_raw_is(q+j,"article")||span_raw_is(q+j,"narrative")||span_raw_is(q+j,"document"))doc=true;
        if(span_raw_is(q+j,"topic")||span_raw_is(q+j,"subject")||span_raw_is(q+j,"theme")||span_raw_is(q+j,"idea")||span_raw_is(q+j,"summary"))topic=true;
        if(span_raw_is(q+j,"main")||span_raw_is(q+j,"central")||span_raw_is(q+j,"primary")||span_raw_is(q+j,"overall"))main=true;
        if(span_raw_is(q+j,"character")||span_raw_is(q+j,"protagonist"))person=true;
        if(span_raw_is(q+j,"about"))about=true;
        if(span_raw_is(q+j,"why")||span_raw_is(q+j,"not")||span_raw_is(q+j,"or")||span_raw_is(q+j,"which")||span_raw_is(q+j,"first")||span_raw_is(q+j,"last")||span_raw_is(q+j,"paragraph"))return true;
    }
    if(!doc)return true;
    /* Only a complete question about the supplied document qualifies;
       a named character or other predicate makes it a local question. */
    for(size_t j=0;j<n;j++){
        if(span_raw_is(q+j,"what")||span_raw_is(q+j,"who")||span_article(q+j)||read_aux_be(q+j)||
           span_raw_is(q+j,"this")||span_raw_is(q+j,"that")||span_raw_is(q+j,"of")||span_raw_is(q+j,"in")||
           span_raw_is(q+j,"about")||span_raw_is(q+j,"is")||span_raw_is(q+j,"was")||
           span_raw_is(q+j,"passage")||span_raw_is(q+j,"story")||span_raw_is(q+j,"text")||span_raw_is(q+j,"article")||span_raw_is(q+j,"narrative")||span_raw_is(q+j,"document")||
           span_raw_is(q+j,"main")||span_raw_is(q+j,"central")||span_raw_is(q+j,"primary")||span_raw_is(q+j,"overall")||
           span_raw_is(q+j,"topic")||span_raw_is(q+j,"subject")||span_raw_is(q+j,"theme")||span_raw_is(q+j,"idea")||span_raw_is(q+j,"summary")||
           span_raw_is(q+j,"character")||span_raw_is(q+j,"protagonist"))continue;
        return true;
    }
    if(span_raw_is(q,"who")&&(person||about))return doc_graph_narrative_focus(g,body,e);
    if(!span_raw_is(q,"what")||(!about&&!topic)||person||(!about&&!main&&!topic))return true;
    char *summary=NULL;bool ok=summary_document(body,&summary);
    if(ok&&summary&&*summary)ok=evidence_add(e,summary,"提示資料（原文の要点抽出）",body,"reading-document-topic-v1");
    free(summary);return ok;
}
/* Ownership and emotional state are relations, not surface synonyms
 * between arbitrary words. All selected operands come from asserted
 * source matrices and share the original sentence as evidence. */
static bool reading_ownership(const Knowledge*k,const char*body,const char*qtext,Evidence*e,bool*polar){
    SpanWord q[96];size_t n=span_words(qtext,q,96);
    if(n<3||n==96)return true;
    bool whose=span_raw_is(q,"whose"),own=false;
    for(size_t h=1;h<n;h++)if(span_raw_is(q+h,"own")||span_raw_is(q+h,"owns")||span_raw_is(q+h,"owned"))own=true;
    if(!whose&&!own)return true;
    bool closed=read_aux_do(q),ok=true,limited=false;
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t count=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);
    for(size_t j=0;j<count&&ok&&!limited;j++){
        const char*s=parts[j];if(!local_proposition(s))continue;
        SpanWord w[256];size_t nw=span_words(s,w,256);
        if(nw<4||nw==256)continue;
        for(size_t v=1;v+2<nw&&v<=16&&ok&&!limited;v++){
            size_t oa=0,oz=v,pa=v+2,pz=nw;bool past=false;
            if((span_raw_is(w+v,"belongs")||span_raw_is(w+v,"belonged"))&&span_raw_is(w+v+1,"to")){
                past=span_raw_is(w+v,"belonged");
            }else if(read_aux_be(w+v)&&v+4<nw&&span_raw_is(w+v+1,"the")&&span_raw_is(w+v+2,"owner")&&span_raw_is(w+v+3,"of")){
                pa=0;pz=v;oa=v+4;oz=nw;past=span_raw_is(w+v,"was")||span_raw_is(w+v,"were");
            }else continue;
            if(oa>=oz||pa>=pz||read_clause_boundary(w[oa].a,w[oz-1].z)||read_clause_boundary(w[pa].a,w[pz-1].z))continue;
            bool clean=true;
            for(size_t h=oa;h<oz;h++)if(local_prep(w+h)||pronoun(w[h].stem))clean=false;
            for(size_t h=pa;h<pz;h++)if(local_prep(w+h)||pronoun(w[h].stem))clean=false;
            if(!clean)continue;
            char*object=span(w[oa].a,w[oz-1].z),*owner=span(w[pa].a,w[pz-1].z);
            if(!object||!owner){free(object);free(owner);ok=false;break;}
            if(!safe_subject(object)||!safe_subject(owner)){free(object);free(owner);continue;}
            Evidence local={0};
            if(whose){
                size_t aux=1;while(aux<n&&!read_aux_be(q+aux))aux++;
                if(aux==n&&n>1&&local_same_np(k,q+1,n-1,w+oa,oz-oa)){
                    ok=evidence_add(&local,owner,"明示所有関係",s,"reading-ownership-v1");
                }else if(aux>1&&aux+1<n){
                    /* Attributive restrictions must be present on the same
                     * source nominal. A distinct property assertion is
                     * not silently inferred from ownership. */
                    size_t head=oz-1;
                    if(local_word(k,q+aux-1,w+head)){
                        bool match=true;
                        for(size_t h=aux+1;h<n;h++){
                            bool hit=false;for(size_t m=oa;m<head;m++)if(local_word(k,q+h,w+m))hit=true;
                            if(!hit)match=false;
                        }
                        for(size_t h=1;h+1<aux;h++){
                            bool hit=false;for(size_t m=oa;m<head;m++)if(local_word(k,q+h,w+m))hit=true;
                            if(!hit)match=false;
                        }
                        if(match&&past==(span_raw_is(q+aux,"was")||span_raw_is(q+aux,"were")))ok=evidence_add(&local,owner,"明示所有・属性関係",s,"reading-ownership-v1");
                    }
                }
            }else if(span_raw_is(q,"who")&&(span_raw_is(q+1,"owns")||span_raw_is(q+1,"owned"))&&
                     past==span_raw_is(q+1,"owned")&&local_same_np(k,q+2,n-2,w+oa,oz-oa)){
                if(local_person(k,w,pa,pz))ok=evidence_add(&local,owner,"明示所有関係",s,"reading-ownership-v1");
            }else if(span_raw_is(q,"what")&&read_aux_do(q+1)&&span_raw_is(q+n-1,"own")&&n>=4&&
                     past==span_raw_is(q+1,"did")&&local_same_np(k,q+2,n-3,w+pa,pz-pa)){
                ok=evidence_add(&local,object,"明示所有関係",s,"reading-ownership-v1");
            }else{
                ChatBuf projected={0};char*verb=NULL;
                unsigned form=past?LX_PAST:LX_THIRD;
                char*owner_head=span(w[pz-1].a,w[pz-1].z);
                if(!past&&owner_head&&lexical_nominal_plural(owner_head))form=LX_BASE;
                free(owner_head);
                if(lexical_realize(k,"own",form,&verb)){
                    ok=cb_fmt(&projected,"%s %s %s.",owner,verb,object);
                    if(ok&&closed)ok=reading_local_polar(k,projected.s,qtext,&local);
                    if(ok&&!closed)ok=reading_local_query(k,projected.s,qtext,&local);
                }
                free(verb);free(projected.s);
            }
            for(size_t h=0;h<local.n&&ok;h++){
                if(e->n==CHAT_EVIDENCE_MAX){limited=true;break;}
                ok=evidence_add(e,local.e[h].value,"提示資料（明示された所有者と所有対象）",s,"reading-ownership-v1");
            }
            evidence_free(&local);free(object);free(owner);
        }
    }
    for(size_t j=0;j<count;j++)free(parts[j]);
    free(parts);
    if(limited)evidence_free(e);
    if(e->n)*polar=closed;
    return ok;
}
static bool feeling_quality(const SpanWord*w){
    static const char*const terms[]={"happy","sad","afraid","scared","frightened","terrified","angry","upset","worried","anxious","nervous","excited","surprised","disappointed","pleased","delighted","relieved","proud","ashamed","embarrassed","lonely","bored","confused","tired","exhausted","sleepy","hungry","thirsty","sick","ill","unwell","dizzy","weak","strong","comfortable","uncomfortable","miserable","joyful","cheerful","grateful","hopeful","helpless","hopeless","frustrated","depressed","calm","relaxed","content","unhappy","uneasy","alarmed","puzzled","satisfied","unsatisfied","hurt","cold","hot","warm","painful"};
    for(size_t j=0;j<sizeof terms/sizeof *terms;j++)if(span_raw_is(w,terms[j]))return true;
    return false;
}
static bool reading_feeling_state(const Knowledge*k,const char*body,const char*qtext,Evidence*e){
    SpanWord q[96];size_t n=span_words(qtext,q,96);
    if(n<4||n==96||!span_raw_is(q,"how")||(!read_aux_do(q+1)&&!read_aux_be(q+1))||(!span_raw_is(q+n-1,"feel")&&!span_raw_is(q+n-1,"feeling")))return true;
    bool past=span_raw_is(q+1,"did")||span_raw_is(q+1,"was")||span_raw_is(q+1,"were");
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t count=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    for(size_t j=0;j<count&&ok&&!limited;j++){
        const char*s=parts[j];if(!local_proposition(s))continue;
        SpanWord w[256];size_t nw=span_words(s,w,256);if(nw<3||nw==256)continue;
        for(size_t v=1;v+1<nw&&v<=12&&ok&&!limited;v++){
            if(!local_same_np(k,q+2,n-3,w,v))continue;
            bool stated=read_aux_be(w+v)||span_raw_is(w+v,"felt")||span_raw_is(w+v,"feels")||span_raw_is(w+v,"feel");
            bool old=span_raw_is(w+v,"was")||span_raw_is(w+v,"were")||span_raw_is(w+v,"felt");
            if(!stated||old!=past)continue;
            size_t a=v+1;if(span_raw_is(w+a,"feeling"))a++;
            size_t b=a;while(b<nw&&(span_raw_is(w+b,"very")||span_raw_is(w+b,"extremely")||span_raw_is(w+b,"quite")||span_raw_is(w+b,"really")||span_raw_is(w+b,"rather")||span_raw_is(w+b,"so")))b++;
            if(b>=nw||!feeling_quality(w+b))continue;
            size_t z=b+1;
            while(z+1<nw&&span_raw_is(w+z,"and")&&feeling_quality(w+z+1))z+=2;
            if(z<nw&&!local_prep(w+z))continue;
            if(z<nw&&span_raw_is(w+z,"but"))continue;
            if(e->n==CHAT_EVIDENCE_MAX){limited=true;break;}
            ok=local_add(e,w,a,z,s,LOCAL_DESC);
        }
    }
    for(size_t j=0;j<count;j++)free(parts[j]);
    free(parts);
    if(limited)evidence_free(e);
    return ok;
}
/* A physical container's explicitly empty or nonempty state establishes
 * existence within it. A missing mention is not a negative assertion. */
static bool reading_container_state(const Knowledge*k,const char*body,const char*qtext,Evidence*e,bool*polar){
    SpanWord q[96];size_t n=span_words(qtext,q,96);
    if(n<3||n==96||!read_aux_be(q))return true;
    bool exist=n>=5&&span_raw_is(q+1,"there")&&(span_raw_is(q+2,"anything")||span_raw_is(q+2,"something"))&&span_raw_is(q+3,"in");
    bool empty=span_raw_is(q+n-1,"empty");
    if(!exist&&!empty)return true;
    size_t a=exist?4:1,z=exist?n:n-1;
    if(a>=z)return true;
    char*head=span(q[z-1].a,q[z-1].z);if(!head)return false;
    LexSenses senses={0};bool container=lexicon_narrow(k->lexicon,head,"container",&senses)&&senses.n&&!senses.limited;free(head);
    if(!container)return true;
    bool past=span_raw_is(q,"was")||span_raw_is(q,"were"),ok=true,limited=false;
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t count=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);
    for(size_t j=0;j<count&&ok&&!limited;j++){
        const char*s=parts[j];if(!local_proposition(s))continue;
        SpanWord w[256];size_t nw=span_words(s,w,256);if(nw<3||nw==256)continue;
        for(size_t v=1;v+1<nw&&v<=12&&ok&&!limited;v++){
            if(!local_same_np(k,q+a,z-a,w,v))continue;
            bool known=false,has=false;
            if(read_aux_be(w+v)&&span_raw_equal(q,w+v)&&v+2==nw){
                if(span_raw_is(w+v+1,"empty"))known=true;
                else if(span_raw_is(w+v+1,"full"))known=has=true;
            }else if((past&&span_raw_is(w+v,"contained"))||(!past&&(span_raw_is(w+v,"contains")||span_raw_is(w+v,"contain")))){
                if(read_clause_boundary(w[v+1].a,w[nw-1].z))continue;
                bool valid=true;for(size_t h=v+1;h<nw;h++)if(local_prep(w+h)||span_raw_is(w+h,"no")||span_raw_is(w+h,"nothing")||span_raw_is(w+h,"zero")||span_raw_is(w+h,"only"))valid=false;
                if(valid){size_t amount=0;const char*rest=NULL;char*amount_text=NULL;bool quantified=quantity_prefix(w[v+1].a,&amount,&rest,&amount_text);free(amount_text);
                    if(!quantified||amount){known=has=true;}}
            }
            if(known){if(e->n==CHAT_EVIDENCE_MAX){limited=true;break;}
                ok=evidence_add(e,has==exist?"一致":"反証","提示資料（容器の明示内容・空状態）",s,"reading-container-state-v1");}
        }
    }
    for(size_t j=0;j<count;j++)free(parts[j]);
    free(parts);
    if(limited)evidence_free(e);
    if(e->n)*polar=true;
    return ok;
}
/* Transfer frames keep agent, recipient and theme distinct under
 * active and recipient-passive alternations. The grammar selects a
 * source role rather than guessing from the order of nouns. */
static const char*transfer_lemma(const Knowledge*k,const SpanWord*w,unsigned form){
    static const char*const verbs[]={"give","send","offer","award","lend","show","hand","grant","mail","pay","teach","promise","sell","bring","pass","present"};
    char*surface=span(w->a,w->z);if(!surface)return NULL;
    LexVerbs v={0};bool ok=lexical_verbs(k,surface,&v);free(surface);
    if(ok)for(size_t i=0;i<sizeof verbs/sizeof *verbs;i++){LexVerb x={0};if(lexical_select(&v,form,verbs[i],&x)&&x.known)return verbs[i];}
    return NULL;
}
static bool transfer_np(const Knowledge*k,const SpanWord*w,size_t a,size_t z){
    if(a>=z||z-a>12)return false;
    char*t=span(w[a].a,w[z-1].z);if(!t)return false;
    bool ok=safe_subject(t)&&!pronoun(t)&&(proper(t)||span_article(w+a));
    free(t);
    for(size_t j=a+1;j<z&&ok;j++)if(local_prep(w+j)||read_aux_be(w+j)||read_aux_do(w+j))ok=false;
    (void)k;return ok;
}
static bool reading_transfer_frame(const Knowledge*k,const char*body,const char*question,Evidence*e){
    SpanWord q[96];size_t nq=span_words(question,q,96);
    if(nq<5||nq==96||!span_raw_is(q,"what")||!read_aux_do(q+1))return true;
    unsigned tense=span_raw_is(q+1,"did")?LX_PAST:span_raw_is(q+1,"does")?LX_THIRD:LX_BASE;
    size_t verb=2;const char*lemma=NULL;
    for(;verb+1<nq;verb++)if((lemma=transfer_lemma(k,q+verb,LX_BASE)))break;
    if(!lemma||verb==2||verb+1>=nq)return true;
    size_t recipient=verb+1;if(span_raw_is(q+recipient,"to"))recipient++;
    if(!transfer_np(k,q,2,verb)||!transfer_np(k,q,recipient,nq))return true;
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t np=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    for(size_t i=0;i<np&&ok&&!limited;i++){
        const char*s=parts[i];if(!projection_scope(s)||!local_proposition(s)||strchr(s,','))continue;
        SpanWord w[96];size_t n=span_words(s,w,96);if(n<5||n==96)continue;
        for(size_t v=1;v+2<n&&ok&&!limited;v++){
            const char*actual=transfer_lemma(k,w+v,tense);
            size_t a=0,z=0;
            if(actual&&!strcmp(actual,lemma)&&transfer_np(k,w,0,v)&&local_same_np(k,q+2,verb-2,w,v)){
                /* Double object or explicit to-recipient realization. */
                for(size_t j=v+2;j<n;j++)if(span_raw_is(w+j,"to")&&local_same_np(k,q+recipient,nq-recipient,w+j+1,n-j-1)){
                    a=v+1;z=j;break;
                }
                if(!z)for(size_t j=v+2;j<n;j++)if(transfer_np(k,w,v+1,j)&&local_same_np(k,q+recipient,nq-recipient,w+v+1,j-v-1)){
                    a=j;z=n;break;
                }
            }else if(read_aux_be(w+v)&&v+3<n&&
                     ((tense==LX_PAST&&(span_raw_is(w+v,"was")||span_raw_is(w+v,"were")))||
                      (tense!=LX_PAST&&(span_raw_is(w+v,"is")||span_raw_is(w+v,"are"))))){
                actual=transfer_lemma(k,w+v+1,LX_PART);
                if(!actual||strcmp(actual,lemma)||!transfer_np(k,w,0,v)||!local_same_np(k,q+recipient,nq-recipient,w,v))continue;
                for(size_t j=v+3;j+1<n;j++)if(span_raw_is(w+j,"by")&&transfer_np(k,w,j+1,n)&&local_same_np(k,q+2,verb-2,w+j+1,n-j-1)){
                    a=v+2;z=j;break;
                }
            }
            if(z>a&&transfer_np(k,w,a,z)){
                if(e->n==CHAT_EVIDENCE_MAX){limited=true;break;}
                ok=local_add(e,w,a,z,s,LOCAL_OBJECT);
            }
        }
    }
    for(size_t i=0;i<np;i++)free(parts[i]);
    free(parts);if(limited)evidence_free(e);return ok;
}
/* Deverbal nouns and gerunds refer to the same stated event when the
 * base lemma and its explicit operand are retained. Only the duration
 * complement of that event is projected, not a nearby scalar. */
static bool reading_nominal_duration(const Knowledge*k,const char*body,const char*question,Evidence*e){
    SpanWord q[96];size_t nq=span_words(question,q,96);
    if(nq<6||nq==96||!span_raw_is(q,"how")||!span_raw_is(q+1,"long")||!span_raw_is(q+2,"did")||!span_raw_is(q+nq-1,"take"))return true;
    char*gerund=span(q[3].a,q[3].z);if(!gerund)return false;
    LexVerbs v={0};LexVerb chosen={0};bool valid=lexical_verbs(k,gerund,&v)&&lexical_select(&v,LX_ING,NULL,&chosen)&&chosen.known;free(gerund);
    if(!valid)return true;
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t np=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true,limited=false;
    for(size_t i=0;i<np&&ok&&!limited;i++){
        const char*s=parts[i];if(!projection_scope(s)||!local_proposition(s))continue;
        SpanWord w[96];size_t n=span_words(s,w,96),a=0;if(n<6||n==96)continue;
        if(span_article(w))a++;
        if(!span_raw_is(w+a,chosen.lemma)||!span_raw_is(w+a+1,"of"))continue;
        for(size_t j=a+3;j+2<n;j++){
            if(!span_raw_is(w+j,"took")||!local_same_np(k,q+4,nq-5,w+a+2,j-a-2))continue;
            size_t z=measure_number_end(w,j+1,n);
            if(z==j+1||z+1!=n||measure_unit(w+z)!=RMEASURE_TIME)continue;
            if(e->n==CHAT_EVIDENCE_MAX){limited=true;break;}
            ok=local_add(e,w,j+1,z+1,s,LOCAL_COUNT);
        }
    }
    for(size_t i=0;i<np;i++)free(parts[i]);
    free(parts);if(limited)evidence_free(e);return ok;
}
/* Possessive anaphora is a relation to an explicit antecedent, not an
 * independent entity. Project only a consecutive assertion whose
 * previous subject has no competing compatible participant. The
 * original antecedent and assertion are both retained as proof. */
static int possessive_pronoun(const SpanWord*w){
    return span_raw_is(w,"his")?1:span_raw_is(w,"her")?2:span_raw_is(w,"its")?3:span_raw_is(w,"their")?4:0;
}
static bool reading_possessive_chain(const Knowledge*k,const char*body,const char*question,Evidence*e,bool*polar){
    *polar=false;SpanWord q[96];size_t nq=span_words(question,q,96);
    if(nq<3||nq==96)return true;
    int requested=0;size_t pr=0;
    for(size_t i=0;i<nq;i++){int p=possessive_pronoun(q+i);
        if(p){if(requested)return true;requested=p;pr=i;}
    }
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t n=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);
    char*unique=NULL;bool ok=true,ambiguous=false,limited=false;
    /* Bind any question pronoun before looking for its answer. */
    if(requested)for(size_t i=0;i<n&&ok&&!ambiguous;i++){
        SpanWord w[256];size_t nw=span_words(parts[i],w,256);
        if(!nw||nw==256||possessive_pronoun(w)!=requested)continue;
        int kind=0;char*owner=i&&local_proposition(parts[i-1])?chain_nominal_actor(k,parts[i-1],&kind):NULL;
        if(!owner||!chain_matches(kind,requested)||(unique&&!np_equal(unique,owner)))ambiguous=true;
        else if(!unique){unique=chat_dup(owner);ok=unique!=NULL;}
        free(owner);
    }
    char*expanded=NULL;
    if(ok&&requested&&unique&&!ambiguous){
        ChatBuf b={0};ok=cb_addn(&b,question,(size_t)(q[pr].a-question))&&cb_add(&b,unique)&&cb_add(&b,"'s")&&cb_add(&b,q[pr].z);
        if(ok){expanded=cb_take(&b);ok=expanded!=NULL;}else free(b.s);
    }
    const char*ask=expanded?expanded:question;
    bool closed=read_aux_do(q)||read_aux_be(q);
    if(ok&&(!requested||expanded))for(size_t i=1;i<n&&ok&&!limited;i++){
        const char*source=parts[i];SpanWord w[256];size_t nw=span_words(source,w,256);
        int p=nw>2&&nw<256?possessive_pronoun(w):0;
        if(!p||(requested&&p!=requested)||!local_proposition(source)||!local_proposition(parts[i-1]))continue;
        int kind=0;char*owner=chain_nominal_actor(k,parts[i-1],&kind);
        if(!owner||!chain_matches(kind,p)||(unique&&!np_equal(unique,owner))){free(owner);continue;}
        /* Only an explicit owner coordinate can license the projected
           clause. Avoid making a new topic from an unrelated answer. */
        bool relevant=chat_ascii_word_match(ask,owner);
        if(!relevant){
            ChatBuf possessive={0};if(!cb_fmt(&possessive,"%s's",owner)){free(owner);ok=false;break;}
            relevant=find(ask,possessive.s)!=NULL;free(possessive.s);
        }
        if(!relevant){free(owner);continue;}
        ChatBuf projected={0},proof={0};ok=cb_fmt(&projected,"%s's%s",owner,w[0].z)&&cb_fmt(&proof,"%s\n%s",parts[i-1],source);
        free(owner);if(!ok){free(projected.s);free(proof.s);break;}
        /* This temporary graph never becomes a persistent source event.
           All normal role, identity and polarity operations remain
           responsible for establishing the requested value. */
        DocGraph*g=NULL;Evidence local={0};DocAnswer r={0};
        ok=doc_graph_build(k,projected.s,&g);
        if(ok)ok=doc_graph_query(k,g,ask,&local,&r);
        if(ok&&!local.n&&!r.conflict&&!r.blocked&&!closed)ok=doc_graph_nominal_relation_query(g,ask,&local);
        if(ok&&!local.n&&!r.conflict&&!r.blocked&&!closed)ok=doc_graph_semantic_roles(k,g,ask,&local);
        if(ok&&!local.n&&!r.conflict&&!r.blocked&&closed){ok=doc_graph_role_polar(k,g,ask,&local);r.polar=local.n>0;}
        if(ok&&!local.n&&!r.conflict&&!r.blocked&&!closed)ok=reading_property_coordinate(k,projected.s,ask,&local);
        if(ok&&!local.n&&!r.conflict&&!r.blocked)ok=reading_ownership(k,projected.s,ask,&local,&r.polar);
        if(ok&&!r.conflict&&!r.blocked&&local.n&&r.polar==closed){
            for(size_t j=0;j<local.n&&ok;j++){
                if(e->n==CHAT_EVIDENCE_MAX){limited=true;break;}
                ok=evidence_add(e,local.e[j].value,"提示資料（所有・所属関係と明示先行詞）",proof.s,"reading-possessive-anaphora-v1");
            }
        }
        if(r.conflict)limited=true;
        free(r.focus);evidence_free(&local);doc_graph_free(g);free(projected.s);free(proof.s);
    }
    free(expanded);free(unique);for(size_t j=0;j<n;j++)free(parts[j]);free(parts);
    if(limited)evidence_free(e);
    if(ok&&e->n)*polar=closed;
    return ok;
}
bool reading_semantic_candidates(const Knowledge*k,const DocGraph*g,const char*body,const char*q,Evidence*e,DocAnswer*r){
    *r=(DocAnswer){0};
    bool ok=reading_document_query(g,body,q,e);
    if(ok&&!e->n)ok=reading_event_age(k,body,q,e);
    if(ok&&!e->n)ok=reading_named_description(k,body,q,e);
    if(ok&&!e->n)ok=reading_measure_query(k,body,q,e);
    if(!ok||e->n){r->handled=e->n>0;return ok;}
    ok=doc_graph_partial_query(k,g,body,q,e,r);
    if(!ok||e->n||r->blocked||r->conflict)return ok;
    free(r->focus);*r=(DocAnswer){0};
    ok=reading_local_polar(k,body,q,e);
    if(ok&&!e->n)ok=scalar_polar_measure(k,body,q,e);
    if(ok&&e->n){r->handled=r->polar=true;return true;}
    if(ok)ok=reading_local_query(k,body,q,e);
    if(ok&&!e->n)ok=doc_graph_aux_polar_query(k,g,q,e,r);
    if(!ok||e->n||r->blocked||r->conflict)return ok;
    free(r->focus);*r=(DocAnswer){0};
    ok=reading_choice_query(k,g,body,q,e);
    if(ok&&!e->n)ok=reading_anchored_role_query(k,body,q,e);
    if(ok&&!e->n)ok=reading_clause_gap_query(k,body,q,e);
    if(ok&&!e->n)ok=reading_nominal_coordinate(k,body,q,e);
    if(ok&&!e->n)ok=embedded_nominal_query(k,body,q,e);
    if(ok&&!e->n)ok=reading_acronym_query(k,body,q,e);
    if(ok&&!e->n)ok=reading_chain_query(k,body,q,e,&r->polar);
    if(ok&&!e->n)ok=reading_anaphoric_candidates(k,body,q,e,&r->polar);
    if(ok&&!e->n)ok=reading_independent_matrices(k,body,q,e,&r->polar);
    if(ok&&!e->n)ok=reading_factive_matrices(k,body,q,e,&r->polar);
    if(ok&&!e->n)ok=reading_shared_matrices(k,body,q,e,&r->polar);
    if(ok&&!e->n)ok=reading_series_matrices(k,body,q,e,&r->polar);
    if(ok&&!e->n)ok=reading_transfer_frame(k,body,q,e);
    if(ok&&!e->n)ok=reading_nominal_duration(k,body,q,e);
    if(ok&&!e->n)ok=reading_temporal_role(k,body,q,e);
    if(ok&&!e->n)ok=reading_temporal_matrices(k,body,q,e,&r->polar);
    if(ok&&!e->n)ok=reading_completion_event(k,body,q,e,&r->polar);
    if(ok&&!e->n)ok=reading_causal_edge(k,body,q,e);
    if(ok&&!e->n)ok=reading_property_coordinate(k,body,q,e);
    if(ok&&!e->n)ok=reading_presence_coordinate(k,body,q,e,&r->polar);
    if(ok&&!e->n)ok=reading_governed_content(k,body,q,e,&r->polar);
    if(ok&&!e->n)ok=reading_ownership(k,body,q,e,&r->polar);
    if(ok&&!e->n)ok=reading_possessive_chain(k,body,q,e,&r->polar);
    if(ok&&!e->n)ok=reading_feeling_state(k,body,q,e);
    if(ok&&!e->n)ok=reading_container_state(k,body,q,e,&r->polar);
    r->handled=e->n>0;
    return ok;
}
/* The supplementary graph is cached per immutable source. It is used only
 * when canonical reading provides no value or contrary coordinate.
 * The caller must not transplant its frame positions into the primary graph. */
bool reading_extended_graph_query(const Knowledge*k,ReadIndex*index,const char*body,const char*q,Evidence*out,DocAnswer*r){
    *r=(DocAnswer){0};
    if(!index->extended_graph&&!doc_graph_build_extended(k,body,&index->extended_graph))return false;
    DocGraph*g=index->extended_graph;if(doc_graph_source_limited(g))return true;
    Evidence local={0};DocAnswer a={0};
    bool ok=doc_graph_query(k,g,q,&local,&a);
    /* Every role-composition capability is applicable to the same
       independently compiled source graph. Do not restrict secondary
       grammar to exact surface predicate matches. */
    if(ok&&!local.n&&!a.blocked&&!a.conflict)ok=doc_graph_nominal_relation_query(g,q,&local);
    if(ok&&!local.n&&!a.blocked&&!a.conflict)ok=doc_graph_semantic_roles(k,g,q,&local);
    if(ok&&!local.n&&!a.blocked&&!a.conflict)ok=doc_graph_auxiliary_roles(k,g,q,&local);
    if(ok&&!local.n&&!a.blocked&&!a.conflict)ok=doc_graph_relative_question(k,g,q,&local);
    if(ok&&!local.n&&!a.blocked&&!a.conflict)ok=doc_graph_open_event(k,g,q,&local);
    if(ok&&!local.n&&!a.blocked&&!a.conflict)ok=doc_graph_anchor_query(k,g,q,&local);
    if(ok&&!local.n&&!a.blocked&&!a.conflict){ok=doc_graph_role_polar(k,g,q,&local);a.polar=local.n>0;}
    if(ok&&!local.n&&!a.blocked&&!a.conflict){free(a.focus);a=(DocAnswer){0};ok=doc_graph_partial_query(k,g,body,q,&local,&a);}
    if(ok&&!a.blocked&&!a.conflict&&local.n){*out=local;local=(Evidence){0};r->handled=true;r->polar=a.polar;}
    evidence_free(&local);free(a.focus);return ok;
}
/* 句読点が名称や略称に属する場合のみ、同じ原文の別の字句化を
 * 構成する。既存観測を置換せず、通常の役割解析が解決しなかった
 * 場合に原文への根拠付き候補として利用する。 */
static bool reading_abbreviation_skip(const char*text,const char*p){
    return *p=='.'&&p>text&&!isdigit((unsigned char)p[-1])&&lang_nonterminal_period(text,p);
}
/* Reversible typography projection. Keep quotation delimiters and
 * apostrophes as grammar rather than discarding them; never conflate
 * an em dash (clause boundary) with a lexical hyphen. */
static size_t reading_surface_unit(const char*raw,const char*p,char*replacement){
    *replacement=0;
    if(reading_abbreviation_skip(raw,p))return 1;
    if(!strncmp(p,"\xe2\x80\x99",3)||!strncmp(p,"\xe2\x80\x98",3)){*replacement='\'';return 3;}
    if(!strncmp(p,"\xe2\x80\x9c",3)||!strncmp(p,"\xe2\x80\x9d",3)){*replacement='"';return 3;}
    if(!strncmp(p,"\xc2\xa0",2)){*replacement=' ';return 2;}
    if(!strncmp(p,"\xe2\x80\xaf",3)){*replacement=' ';return 3;}
    if(!strncmp(p,"\xe2\x80\x91",3)||!strncmp(p,"\xe2\x80\x90",3)){*replacement='-';return 3;}
    *replacement=*p;return 1;
}
static char *reading_abbreviation_surface(const char*text,bool*changed){
    ChatBuf b={0};*changed=false;
    for(const char*p=text;*p;){
        char c;size_t step=reading_surface_unit(text,p,&c);
        if(step!=1||c!=*p)*changed=true;
        if(c&&!cb_addn(&b,&c,1)){free(b.s);return NULL;}
        p+=step;
    }
    return cb_take(&b);
}
static char *reading_abbreviation_original(const char*raw,const char*normalized,const char*span_text){
    const char*found=strstr(normalized,span_text);if(!found||!*span_text)return NULL;
    size_t start=(size_t)(found-normalized),end=start+strlen(span_text),n=0;
    const char*a=NULL,*z=NULL;
    for(const char*p=raw;*p;){
        char c;size_t step=reading_surface_unit(raw,p,&c);
        if(c){
            if(n==start)a=p;
            n++;
            if(n==end){z=p+step;break;}
        }
        p+=step;
    }
    return a&&z?chat_slice(a,(size_t)(z-a)):NULL;
}
bool reading_abbreviation_query(const Knowledge*k,const char*body,const char*q,Evidence*out,DocAnswer*r){
    bool source_changed=false,question_changed=false;
    char*source=reading_abbreviation_surface(body,&source_changed);
    char*question=reading_abbreviation_surface(q,&question_changed);
    if(!source||!question){free(source);free(question);return false;}
    if(!source_changed&&!question_changed){free(source);free(question);return true;}
    DocGraph*g=NULL;Evidence e={0};DocAnswer observed={0};
    bool ok=doc_graph_build(k,source,&g);
    if(ok)ok=doc_graph_query(k,g,question,&e,&observed);
    if(ok&&!e.n&&!observed.blocked&&!observed.conflict){
        free(observed.focus);observed=(DocAnswer){0};
        ok=doc_graph_anchor_query(k,g,question,&e);
    }
    if(ok&&!e.n&&!observed.blocked&&!observed.conflict){
        ok=doc_graph_role_polar(k,g,question,&e);observed.polar=e.n>0;
    }
    if(ok&&!e.n&&!observed.blocked&&!observed.conflict){
        free(observed.focus);observed=(DocAnswer){0};
        ok=reading_semantic_candidates(k,g,source,question,&e,&observed);
    }
    if(ok&&!observed.blocked&&!observed.conflict&&e.n){
        for(size_t i=0;i<e.n&&ok;i++){
            const char*value=e.e[i].value;
            /* 再解析の根拠範囲を変更前の原文に戻す。数量・肯否は
               変換しない。抽出語が原文に対応するときは表記も復元。 */
            char*doc=reading_abbreviation_original(body,source,e.e[i].document);
            char*surface=observed.polar?NULL:reading_abbreviation_original(body,source,value);
            ok=evidence_add(out,surface?surface:value,"提示資料（略称・文字表記を正規化した再解析）",doc?doc:body,"reading-abbreviation-v1");
            free(doc);free(surface);
        }
        if(ok){r->handled=out->n>0;r->polar=observed.polar;
            r->focus=observed.focus;observed.focus=NULL;}
    }
    free(observed.focus);evidence_free(&e);doc_graph_free(g);free(source);free(question);return ok;
}
/* A noun-object interrogative cannot be satisfied by a spatial
 * adjunct simply because the source verb shares a polysemous sense.
 * Reported speech and infinitival contents have their own coordinates. */
bool reading_object_role_mismatch(const Knowledge*k,const char*q,const Evidence*e){
    SpanWord w[96];size_t n=span_words(q,w,96);
    if(n>=4&&n<96&&span_raw_is(w,"how")&&measure_dimension(w+1)&&e->n){
        bool incompatible=true;
        for(size_t j=0;j<e->n;j++){
            SpanWord val[96];size_t vn=span_words(e->e[j].value,val,96);
            bool wrong=false,right=false;
            for(size_t i=0;i<vn;i++){
                if(span_raw_equal(w+1,val+i))right=true;
                else if(span_raw_is(val+i,"tall")||span_raw_is(val+i,"wide")||span_raw_is(val+i,"high")||span_raw_is(val+i,"deep")||span_raw_is(val+i,"old"))wrong=true;
            }
            incompatible&=wrong&&!right;
        }
        if(incompatible)return true;
    }
    if(n<4||n==96||!span_raw_is(w,"what")||!read_aux_do(w+1)||!span_finite_action(k,w+n-1,false)||span_raw_is(w+n-1,"do"))return false;
    static const char*const content[]={"say","tell","ask","reply","answer","write","report","plan","want","decide","hope","intend","try","promise","agree","suggest","think","believe","feel","mean"};
    for(size_t j=0;j<sizeof content/sizeof *content;j++)if(span_raw_is(w+n-1,content[j]))return false;
    if(!e->n)return false;
    for(size_t j=0;j<e->n;j++){
        SpanWord val[96];size_t vn=span_words(e->e[j].value,val,96);if(vn<2||vn==96)return false;
        ReadKind role=RD_STATE;size_t width=0;
        const char*adj=adjunct(val[0].a,&role,&width);
        bool place=adj&&role==RD_PLACE&&width;
        if(!place&&(span_raw_is(val,"to")||span_raw_is(val,"into")||span_raw_is(val,"onto"))&&(!span_finite_action(k,val+1,false)||span_article(val+1)||isupper((unsigned char)*val[1].a)))place=true;
        if(!place)return false;
    }
    return true;
}
/* A question can identify a discourse entity without proving its
 * proposition. Keep that operand separately from adopted factual
 * results. Match the explicit nominal against the original source. */
static bool question_source_mention(const char*body,const SpanWord*q,size_t a,size_t z){
    if(a>=z||!body||z-a>12)return false;
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t n=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool found=false;
    for(size_t i=0;i<n&&!found;i++){
        SpanWord w[256];size_t nw=span_words(parts[i],w,256);
        for(size_t j=0;j<nw&&!found;j++){
            for(size_t end=j+1;end<=nw&&end<=j+(z-a)+4;end++){
                if(span_subject_description(q+a,z-a,w+j,end-j)&&!read_clause_boundary(w[j].a,w[end-1].z)){found=true;break;}
            }
        }
    }
    for(size_t i=0;i<n;i++)free(parts[i]);
    free(parts);return found;
}
static char *question_topic(const Knowledge*k,const char*body,const char*question){
    SpanWord q[96];size_t n=span_words(question,q,96);
    if(n<3||n==96)return NULL;
    size_t aux=0;while(aux<n&&aux<6&&!read_aux_do(q+aux)&&!read_aux_be(q+aux)&&!span_raw_is(q+aux,"has")&&!span_raw_is(q+aux,"have")&&!span_raw_is(q+aux,"had"))aux++;
    if(aux>=n||aux>=6||aux+1>=n)return NULL;
    size_t a=aux+1;
    if(pronoun(q[a].stem)||span_raw_is(q+a,"his")||span_raw_is(q+a,"her")||span_raw_is(q+a,"its")||span_raw_is(q+a,"their"))return NULL;
    char *selected=NULL;size_t selected_end=0;
    for(size_t z=a+1;z<=n&&z<=a+8;z++){
        if(read_aux_do(q+aux)&&(z==n||!span_finite_action(k,q+z,false)))continue;
        if(z<n&&(!span_finite_action(k,q+z,false)&&!span_preposition(q+z)&&read_aux_be(q+aux)&&!span_raw_is(q+z,"like")))continue;
        char*topic=span(q[a].a,q[z-1].z);if(!topic){free(selected);return NULL;}
        bool nominal=safe_subject(topic)&&(proper(topic)||article(topic)!=topic||lexical_nominal_plural(q[z-1].stem));
        if(nominal&&question_source_mention(body,q,a,z)){
            if(selected&&!np_equal(selected,topic)){free(selected);free(topic);return NULL;}
            free(selected);selected=topic;selected_end=z;
        }else free(topic);
    }
    if(!selected)return NULL;
    /* A second independently mentioned person/name prevents a unique
       personal reference. Grammatical modifiers and ordinary objects
       need not prevent continuation about the explicit subject. */
    for(size_t i=selected_end+1;i<n;i++){
        if(local_function(q+i))continue;
        if(isupper((unsigned char)*q[i].a)){free(selected);return NULL;}
        char*word=span(q[i].a,q[i].z);if(!word){free(selected);return NULL;}
        LexSenses possible_person={0};
        bool person=lexicon_narrow(k->lexicon,word,"person",&possible_person)&&possible_person.n;free(word);
        if(person){free(selected);return NULL;}
    }
    return selected;
}
bool reading_recent(const Knowledge*k,ReadIndex *index,const char*body,const char *question,const char *answer){
    if(!question){
        free(index->recent_question);free(index->recent_answer);free(index->question_focus);
        index->recent_question=index->recent_answer=index->question_focus=NULL;return true;
    }
    char *q=chat_dup(question),*a=answer?chat_dup(answer):NULL;
    if(!q||(answer&&!a)){free(q);free(a);return false;}
    char*topic=chat_is_english(question)?question_topic(k,body,question):NULL;
    if(topic){free(index->question_focus);index->question_focus=topic;}
    else{
        SpanWord w[96];size_t n=span_words(question,w,96);bool reference=n==1;
        /* Preserve the explicitly identified discourse subject only
           across a pronominal/elliptical continuation. */
        for(size_t j=0;j<n&&j<5;j++)if(pronoun(w[j].stem)||span_raw_is(w+j,"his")||span_raw_is(w+j,"her")||span_raw_is(w+j,"its")||span_raw_is(w+j,"their"))reference=true;
        if(!reference){free(index->question_focus);index->question_focus=NULL;}
    }
    free(index->recent_question);free(index->recent_answer);
    index->recent_question=q;index->recent_answer=a;return true;
}
/* Count-only follow-ups reuse a prior quantity-bearing relation, not a
 * prior answer inferred as a new fact. The count noun is either the
 * explicit plural object of a polar question or the adopted plural
 * object of a WH question. The normal source reader must establish
 * its cardinality independently. */
static char *reading_count_ellipsis(const Knowledge*k,const ReadIndex*index,const char*question){
    if(!index->recent_question)return NULL;
    SpanWord q[32],old[96];size_t n=span_words(question,q,32),m=span_words(index->recent_question,old,96);
    if(n<2||n>4||m<3||m==96||!span_raw_is(q,"how")||!span_raw_is(q+1,"many"))return NULL;
    if(n>2&&!(n==4&&span_raw_is(q+2,"of")&&span_raw_is(q+3,"them")))return NULL;
    bool object_gap=span_raw_is(old,"what")&&m>=4&&read_aux_do(old+1);
    size_t aux=object_gap?1:0;
    if(!read_aux_do(old+aux))return NULL;
    for(size_t j=aux+1;j<m;j++)if(pronoun(old[j].stem)||span_raw_is(old+j,"not")||span_raw_is(old+j,"never")||
        span_raw_is(old+j,"and")||span_raw_is(old+j,"or")||local_prep(old+j)||read_aux_be(old+j))return NULL;
    size_t v=aux+1;while(v<m&&isupper((unsigned char)*old[v].a)&&!span_article(old+v))v++;
    if(v<=aux+1||v>=m)return NULL;
    char*actor=span(old[aux+1].a,old[v-1].z);
    char*verb=span(old[v].a,old[v].z);if(!actor||!verb){free(actor);free(verb);return NULL;}
    bool valid=proper(actor)&&safe_subject(actor)&&lexical_verb_known(k,verb,LX_BASE);
    free(actor);free(verb);if(!valid)return NULL;
    SpanWord a[96];size_t count=0,first=0;const SpanWord*obj=NULL;
    if(object_gap){
        if(v+1!=m||!index->recent_answer)return NULL;
        count=span_words(index->recent_answer,a,96);obj=a;
    }else{count=m-v-1;obj=old+v+1;}
    if(!count||count>8)return NULL;
    if(span_raw_is(obj,"some")||span_raw_is(obj,"any")||span_raw_is(obj,"the"))first++;
    if(first>=count)return NULL;
    /* An exact plural noun (possibly modified) is required; a numeric
       prior answer or a coordinated list cannot supply a counting unit. */
    for(size_t j=first;j<count;j++)if(!isalpha((unsigned char)*obj[j].a)||pronoun(obj[j].stem)||local_prep(obj+j)||read_aux_be(obj+j)||read_aux_do(obj+j)||isupper((unsigned char)*obj[j].a))return NULL;
    char*noun=span(obj[count-1].a,obj[count-1].z);if(!noun)return NULL;
    LexSenses sense={0};bool plural=lexical_nominal_plural(noun)&&lexicon_nominal_senses(k->lexicon,noun,LEX_EN,&sense)&&sense.n&&!sense.limited;free(noun);
    if(!plural)return NULL;
    ChatBuf b={0};bool ok=cb_add(&b,"How many ")&&cb_addn(&b,obj[first].a,(size_t)(obj[count-1].z-obj[first].a))&&cb_add(&b," ")&&
        cb_addn(&b,old[aux].a,(size_t)(old[v].z-old[aux].a))&&cb_add(&b,"?");
    if(!ok){free(b.s);return NULL;}return cb_take(&b);
}

static char *reading_elliptical(const Knowledge*k,const ReadIndex *index,const char *question){
    if(!index->recent_question)return NULL;
    SpanWord q[96],old[96];size_t n=span_words(question,q,96),m=span_words(index->recent_question,old,96);
    if(m<3||m==96||!n||n==96)return NULL;
    bool role=span_raw_is(q,"when")||span_raw_is(q,"where")||span_raw_is(q,"why")||span_raw_is(q,"how");
    if(!role)return NULL;
    /* 「その事象はいつ／どこで起きたか」は新しい事象ではなく、
       直前の事象の副詞的座標。指示語＋事象発生述語の全体を確認。 */
    bool event_ref=n==4&&(span_raw_is(q+1,"did")||span_raw_is(q+1,"does"))&&
       (span_raw_is(q+2,"that")||span_raw_is(q+2,"this")||span_raw_is(q+2,"it"))&&
       (span_raw_is(q+3,"happen")||span_raw_is(q+3,"occur"));
    if(n!=1&&!event_ref)return NULL;
    /* A complete earlier polar proposition or an adjunct-gap question
       denotes its event even when its answer was not established.
       Changing only the interrogative role does not assert that event. */
    bool prior_adjunct=span_raw_is(old,"where")||span_raw_is(old,"when")||span_raw_is(old,"why")||span_raw_is(old,"how");
    bool prior_polar=read_aux_do(old)||read_aux_be(old);
    if(!index->recent_answer||prior_adjunct||(prior_polar&&chat_equal(index->recent_answer,"Yes"))){
        size_t aux=0;
        if(span_raw_is(old,"where")||span_raw_is(old,"when")||span_raw_is(old,"why")||span_raw_is(old,"how"))aux=1;
        if(aux+2>=m||(!read_aux_do(old+aux)&&!read_aux_be(old+aux)))return NULL;
        for(size_t j=aux+1;j<m;j++){
            if(pronoun(old[j].stem)||span_raw_is(old+j,"not")||span_raw_is(old+j,"never")||
               span_raw_is(old+j,"and")||span_raw_is(old+j,"or")||span_raw_is(old+j,"but")||
               span_raw_is(old+j,"if")||span_raw_is(old+j,"unless")||span_raw_is(old+j,"whether"))return NULL;
        }
        ChatBuf b={0};bool ok=cb_addn(&b,q[0].a,(size_t)(q[0].z-q[0].a))&&cb_add(&b," ")&&
            cb_addn(&b,old[aux].a,(size_t)(old[m-1].z-old[aux].a));
        /* 採用済みの場所・時点を、後続質問でも同じ事象の条件として保持。
           前置詞を持たない回答や理由・様態は文法上の位置が確定しない。 */
        if(ok&&prior_adjunct&&index->recent_answer&&!span_raw_equal(old,q)){
            SpanWord answer[96];size_t count=span_words(index->recent_answer,answer,96);
            if(count>1&&count<96&&span_preposition(answer)&&
               (span_raw_is(old,"where")||span_raw_is(old,"when")))
                ok=cb_add(&b," ")&&cb_add(&b,index->recent_answer);
        }
        if(ok)ok=cb_add(&b,"?");
        if(!ok){free(b.s);return NULL;}return cb_take(&b);
    }
    if(m<4||!read_aux_do(old+1))return NULL;
    /* 採用済みの単一動作を動詞原形と残りの参与者へ分解し、
       元の質問の主語・時制と組み合わせる。回答を事実として
       注入せず、復元した質問を資料に対して再検証する。 */
    if(span_raw_is(old,"what")&&span_raw_is(old+m-1,"do")&&index->recent_answer&&
       !strpbrk(index->recent_answer,";?!\n")&&safe_clause(index->recent_answer)&&
       !find(index->recent_answer," and ")&&!find(index->recent_answer," or ")&&
       !find(index->recent_answer," not ")&&!find(index->recent_answer," never ")){
        char*actor=span(old[2].a,old[m-2].z);
        SpanWord a[96];size_t an=span_words(index->recent_answer,a,96);
        if(actor&&safe_subject(actor)&&!pronoun(actor)&&an&&an<96){
            char*verb=span(a[0].a,a[0].z);LexVerbs forms={0};LexVerb selected={0};
            unsigned desired=span_raw_is(old+1,"did")?LX_PAST:span_raw_is(old+1,"does")?LX_THIRD:LX_BASE;
            bool known=verb&&lexical_verbs(k,verb,&forms)&&!forms.limited&&
                lexical_select(&forms,desired,NULL,&selected)&&selected.known;
            free(verb);
            if(known){
                ChatBuf b={0};bool ok=cb_addn(&b,q[0].a,(size_t)(q[0].z-q[0].a))&&
                    cb_fmt(&b," %.*s %s %s",(int)(old[1].z-old[1].a),old[1].a,actor,selected.lemma);
                if(ok&&an>1)ok=cb_add(&b," ")&&cb_addn(&b,a[1].a,(size_t)(a[an-1].z-a[1].a));
                if(ok)ok=cb_add(&b,"?");
                free(actor);if(!ok){free(b.s);return NULL;}return cb_take(&b);
            }
        }
        free(actor);return NULL;
    }
    /* Where/when/why after an accepted "what did X VERB" retains
       the adopted object. An action question ending in DO has no
       such role and is not rewritten. */
    bool object=span_raw_is(old,"what")&&!span_raw_is(old+m-1,"do")&&safe_subject(index->recent_answer);
    if(!object)return NULL;
    for(size_t j=2;j<m;j++)if(span_preposition(old+j))return NULL;
    ChatBuf b={0};bool ok=cb_addn(&b,q[0].a,(size_t)(q[0].z-q[0].a))&&
        cb_add(&b," ")&&cb_addn(&b,old[1].a,(size_t)(old[m-1].z-old[1].a))&&
        cb_fmt(&b," %s?",index->recent_answer);
    if(!ok){free(b.s);return NULL;}return cb_take(&b);
}
/* A question denotes a discourse referent even if its requested answer
 * could not be proved. It does not assert the questioned predicate. As a
 * fallback only, carry one explicit named actor from the immediately prior
 * question, only if there is no competing named or human
 * participant in that question or its accepted answer. The new proposition still must find evidence
 * independently in the source. */
static char *question_bind_topic(const char*question,const char*actor){
    if(!actor||!question)return NULL;
    SpanWord q[96];size_t n=span_words(question,q,96);if(n<2||n==96)return NULL;
    size_t aux=0;while(aux<n&&aux<6&&!read_aux_do(q+aux)&&!read_aux_be(q+aux)&&!span_raw_is(q+aux,"has")&&!span_raw_is(q+aux,"have")&&!span_raw_is(q+aux,"had"))aux++;
    if(aux>=n||aux>=6||aux+1>=n)return NULL;
    size_t i=aux+1;
    bool personal=span_raw_is(q+i,"he")||span_raw_is(q+i,"she")||span_raw_is(q+i,"they")||span_raw_is(q+i,"it");
    bool possess=span_raw_is(q+i,"his")||span_raw_is(q+i,"her")||span_raw_is(q+i,"its")||span_raw_is(q+i,"their");
    if(!personal&&!possess)return NULL;
    ChatBuf out={0};bool ok=cb_addn(&out,question,(size_t)(q[i].a-question))&&cb_add(&out,actor)&&(!possess||cb_add(&out,"'s"))&&cb_add(&out,q[i].z);
    if(!ok){free(out.s);return NULL;}return cb_take(&out);
}
/* A completed WHO question can create a new human discourse referent.
 * The adopted answer, not an arbitrary name found in the question, is
 * the binding. A second person in the previous question makes that
 * reference ambiguous; no candidate is manufactured in that case. */
static char *question_bind_answer(const Knowledge*k,const ReadIndex*index,const char*question){
    if(!index->recent_answer||!index->recent_question)return NULL;
    SpanWord prior[96],answer[96],next[96];
    size_t np=span_words(index->recent_question,prior,96),na=span_words(index->recent_answer,answer,96),nn=span_words(question,next,96);
    if(np<2||np==96||!na||na>6||nn<2||nn==96||!span_raw_is(prior,"who"))return NULL;
    if(!safe_subject(index->recent_answer)||!local_person(k,answer,0,na))return NULL;
    for(size_t i=0;i<na;i++){
        if(pronoun(answer[i].stem)||span_preposition(answer+i)||read_aux_be(answer+i)||span_finite_action(k,answer+i,true))return NULL;
    }
    for(size_t i=1;i<np;i++){
        if(local_function(prior+i))continue;
        if(isupper((unsigned char)*prior[i].a))return NULL;
        if(!span_finite_action(k,prior+i,false)&&local_person(k,prior,i,i+1))return NULL;
    }
    size_t aux=0;while(aux<nn&&aux<6&&!read_aux_do(next+aux)&&!read_aux_be(next+aux)&&!span_raw_is(next+aux,"has")&&!span_raw_is(next+aux,"have")&&!span_raw_is(next+aux,"had"))aux++;
    if(aux>=nn||aux>=6||aux+1>=nn)return NULL;
    const SpanWord*r=next+aux+1;
    if(!span_raw_is(r,"he")&&!span_raw_is(r,"she")&&!span_raw_is(r,"his")&&!span_raw_is(r,"her"))return NULL;
    if(span_raw_is(answer,"the")&&lexical_nominal_plural(answer[na-1].stem))return NULL;
    return question_bind_topic(question,index->recent_answer);
}
/* A source-adopted object can introduce a new discourse entity.
 * Distinguish the previous human agent from a physically typed object,
 * require singular/plural agreement and retain the complete noun span.
 * Neither an unresolved answer nor an arbitrary capitalized string is
 * an object referent. */
static char *question_bind_object_answer(const Knowledge*k,const ReadIndex*index,const char*question){
    if(!index->recent_answer||!index->recent_question||!index->question_focus)return NULL;
    SpanWord prev[96],ans[96],subj[32],next[96];
    size_t np=span_words(index->recent_question,prev,96),na=span_words(index->recent_answer,ans,96),
        ns=span_words(index->question_focus,subj,32),nn=span_words(question,next,96);
    if(np<3||np==96||!na||na>8||!ns||ns==32||nn<2||nn==96||
       (!span_raw_is(prev,"what")&&!span_raw_is(prev,"which"))||
       !safe_subject(index->recent_answer)||!local_person(k,subj,0,ns))return NULL;
    size_t pa=0;while(pa<np&&pa<6&&!read_aux_do(prev+pa))pa++;
    if(pa>=np||pa>=6||pa+1+ns>=np)return NULL;
    for(size_t j=0;j<ns;j++)if(!span_raw_equal(subj+j,prev+pa+1+j))return NULL;
    if(!span_finite_action(k,prev+pa+1+ns,false))return NULL;
    /* Only an object-gap question with no competing nominal tail. */
    if(pa+ns+2!=np)return NULL;
    for(size_t i=0;i<na;i++)if(pronoun(ans[i].stem)||span_preposition(ans+i)||read_aux_be(ans+i)||read_aux_do(ans+i)||span_raw_is(ans+i,"and")||span_raw_is(ans+i,"or"))return NULL;
    char*head=span(ans[na-1].a,ans[na-1].z);if(!head)return NULL;
    LexClassResult cls=LEX_UNOBSERVED;
    bool artifact=lexicon_classify(k->lexicon,head,"artifact",&cls,NULL)&&cls==LEX_CONFIRMED;free(head);
    if(!artifact)return NULL;
    bool plural=lexical_nominal_plural(ans[na-1].stem);
    size_t aux=0;while(aux<nn&&aux<6&&!read_aux_do(next+aux)&&!read_aux_be(next+aux))aux++;
    if(aux>=nn||aux>=6||aux+1>=nn)return NULL;
    if(plural?(!span_raw_is(next+aux+1,"they")&&!span_raw_is(next+aux+1,"their")):
              (!span_raw_is(next+aux+1,"it")&&!span_raw_is(next+aux+1,"its")))return NULL;
    ChatBuf b={0};const char*value=index->recent_answer;
    if(at(value,"a ")||at(value,"an ")){
        if(!cb_fmt(&b,"the %s",article(value)))return NULL;
        value=b.s;
    }
    char*r=question_bind_topic(question,value);free(b.s);return r;
}
/* A coordinated follow-up can replace the explicit subject of the
 * immediately preceding question without adopting its questioned
 * proposition. The new subject has to occupy a complete nominal
 * coordinate and the prior subject must be recoverable uniquely. */
static char *question_parallel_subject(const Knowledge*k,const ReadIndex*index,const char*question){
    if(!index->recent_question||!index->question_focus)return NULL;
    const char*s=question;
    if(at(s,"and "))s+=4;
    if(at(s,"what about "))s+=11;
    else if(at(s,"how about "))s+=10;
    else return NULL;
    char*next=chat_dup(s);if(!next)return NULL;finish(next);
    SpanWord neww[32],oldw[96],focus[32];size_t nn=span_words(next,neww,32),on=span_words(index->recent_question,oldw,96),fn=span_words(index->question_focus,focus,32);
    bool valid=nn&&nn<10&&on>2&&on<96&&fn&&fn<16&&safe_subject(next)&&!pronoun(next);
    if(valid&&!proper(next)&&!span_article(neww)&&!lexical_nominal_plural(neww[nn-1].stem))valid=false;
    for(size_t i=0;i<nn&&valid;i++)if(span_preposition(neww+i)||read_aux_be(neww+i)||read_aux_do(neww+i)||span_raw_is(neww+i,"not")||span_raw_is(neww+i,"his")||span_raw_is(neww+i,"her"))valid=false;
    size_t aux=0;while(aux<on&&!read_aux_do(oldw+aux)&&!read_aux_be(oldw+aux))aux++;
    if(!valid||aux>=on||aux>5||aux+1+fn>on){free(next);return NULL;}
    for(size_t i=0;i<fn;i++)if(!span_raw_equal(focus+i,oldw+aux+1+i)){free(next);return NULL;}
    /* Never preserve an inflected singular auxiliary across a change
       of grammatical number or turn a person into a thing by analogy. */
    bool oldplural=lexical_nominal_plural(focus[fn-1].stem),newplural=lexical_nominal_plural(neww[nn-1].stem);
    if(oldplural!=newplural){free(next);return NULL;}
    if(aux+1+fn<on&&read_aux_do(oldw+aux)&&!span_finite_action(k,oldw+aux+1+fn,false)){free(next);return NULL;}
    if(read_aux_do(oldw+aux)&&aux+1+fn==on){free(next);return NULL;}
    ChatBuf b={0};bool ok=cb_addn(&b,index->recent_question,(size_t)(oldw[aux+1].a-index->recent_question))&&cb_add(&b,next)&&cb_add(&b,oldw[aux+fn].z);
    free(next);if(!ok){free(b.s);return NULL;}return cb_take(&b);
}
char *reading_question_reference(const Knowledge*k,const ReadIndex*index,const char*question){
    if(!index->recent_question)return NULL;
    char *parallel=question_parallel_subject(k,index,question);if(parallel)return parallel;
    char *answer_bound=question_bind_answer(k,index,question);if(answer_bound)return answer_bound;
    answer_bound=question_bind_object_answer(k,index,question);if(answer_bound)return answer_bound;
    /* 回答に別の人物・名称が含まれる場合は、直前質問の主語を
       代名詞の指示先として一意に採用できない。 */
    if(index->recent_answer&&!chat_equal(index->recent_answer,"Yes")&&!chat_equal(index->recent_answer,"No")){
        SpanWord answer[96];size_t na=span_words(index->recent_answer,answer,96);
        if(!na||na==96)return NULL;
        for(size_t j=0;j<na;j++){
            if(isupper((unsigned char)*answer[j].a)||pronoun(answer[j].stem))return NULL;
            if(span_stop(answer[j].stem))continue;
            char *word=span(answer[j].a,answer[j].z);if(!word)return NULL;
            LexSenses people={0};bool human=lexicon_narrow(k->lexicon,word,"person",&people)&&people.n;
            free(word);if(human)return NULL;
        }
    }
    char *bound=question_bind_topic(question,index->question_focus);if(bound)return bound;
    SpanWord old[96],q[96];size_t n=span_words(index->recent_question,old,96),m=span_words(question,q,96);
    if(n<3||n==96||m<3||m==96)return NULL;
    size_t aux=0;while(aux<n&&!read_aux_do(old+aux)&&!read_aux_be(old+aux))aux++;
    if(aux+1>=n||aux>3)return NULL;
    size_t a=aux+1,z=a;bool definite=span_raw_is(old+a,"the"),common_human=false;
    if(definite){
        /* A definite human noun phrase can be the discourse referent
         * as well as a name. Identify its complete nominal head and
         * the next finite verb rather than treating a lexical hit as
         * an assertion. Ambiguous boundaries remain unresolved. */
        for(size_t j=a+2;j<n&&j<=a+5;j++){
            if(!read_aux_be(old+aux)&&!span_finite_action(k,old+j,false))continue;
            char *head=span(old[j-1].a,old[j-1].z);if(!head)return NULL;
            LexSenses people={0};bool human=lexicon_narrow(k->lexicon,head,"person",&people)&&people.n&&!people.limited;
            free(head);
            if(!human)continue;
            if(z!=a)return NULL;
            z=j;common_human=true;
        }
        if(!common_human)return NULL;
    }else{
        if(!isupper((unsigned char)*old[a].a))return NULL;
        while(z<n&&isupper((unsigned char)*old[z].a)&&!pronoun(old[z].stem)&&!span_article(old+z))z++;
    }
    /* A name at the end of a copular identity question is a
       discourse referent even without a second predicate. This does
       not supply an answer to that question. */
    bool identity=aux==1&&read_aux_be(old+aux)&&(span_raw_is(old,"who")||span_raw_is(old,"what"));
    if(z>n||(!identity&&z==n)||z<a+1||z-a>5)return NULL;
    if(!read_aux_be(old+aux)&&!span_finite_action(k,old+z,false))return NULL;
    for(size_t i=z+1;i<n;i++){
        if(isupper((unsigned char)*old[i].a)||pronoun(old[i].stem))return NULL;
        if(span_stop(old[i].stem))continue;
        char *word=span(old[i].a,old[i].z);if(!word)return NULL;
        LexSenses people={0};
        bool human=lexicon_narrow(k->lexicon,word,"person",&people)&&people.n;
        free(word);if(human)return NULL;
    }
    char *actor=span(old[a].a,old[z-1].z);
    if(!actor||(!common_human&&!proper(actor))||!safe_subject(actor)){free(actor);return NULL;}
    size_t which=0;while(which<m&&!read_aux_do(q+which)&&!read_aux_be(q+which))which++;
    if(which+2>=m||which>3||(!span_raw_is(q+which+1,"he")&&!span_raw_is(q+which+1,"she")&&!span_raw_is(q+which+1,"they")&&!span_raw_is(q+which+1,"it"))){free(actor);return NULL;}
    if(common_human&&span_raw_is(q+which+1,"it")){free(actor);return NULL;}
    ChatBuf out={0};bool ok=cb_addn(&out,question,(size_t)(q[which+1].a-question))&&cb_add(&out,actor)&&cb_add(&out,q[which+1].z);
    free(actor);if(!ok){free(out.s);return NULL;}return cb_take(&out);
}
char *reading_resolve_question(const Knowledge*k,const ReadIndex *index,const char *question){
    /* Question context is only carried from an explicitly adopted focal
       entity. Substitute at a word boundary in a subject slot immediately
       following an interrogative auxiliary. */
    char *expanded=reading_count_ellipsis(k,index,question);if(expanded)return expanded;
    expanded=reading_elliptical(k,index,question);if(expanded)return expanded;
    expanded=question_bind_object_answer(k,index,question);if(expanded)return expanded;
    if(!index->focus)return chat_dup(question);
    if(!chat_is_english(question)){
        const char*refs[]={"その人","その人物","その対象","それ"};
        for(size_t i=0;i<sizeof refs/sizeof *refs;i++)if(at(question,refs[i])){
            const char*tail=question+strlen(refs[i]);
            if(at(tail,"は")||at(tail,"が")||at(tail,"の")||at(tail,"を")){
                ChatBuf b={0};cb_add(&b,index->focus);cb_add(&b,tail);return cb_take(&b);
            }
        }
        return chat_dup(question);
    }
    const char *const aux[]={" is "," are "," was "," were "," did "," does "," do "};
    for(size_t i=0;i<sizeof(aux)/sizeof(*aux);i++){
        const char *z=find(question,aux[i]);const char *a=NULL;
        if(z)a=z+strlen(aux[i]);
        else if(at(question,aux[i]+1))a=question+strlen(aux[i])-1;
        if(!a)continue;
        /* A subject-gap containment question locates its explicit
           possessive noun phrase after the locative preposition.
           Retain the governing preposition and the owner selected in
           the last accepted source answer. */
        if(at(question,"what ")&&(at(a,"in ")||at(a,"inside ")||at(a,"within "))){
            const char *np=strchr(a,' ');if(np&&(at(np+1,"its ")||at(np+1,"his ")||at(np+1,"her ")||at(np+1,"their ")))a=np+1;
        }
        const char *const pron[]={"he","she","it","they","his","her","its","their"};
        for(size_t j=0;j<sizeof(pron)/sizeof(*pron);j++)if(at(a,pron[j])&&(!a[strlen(pron[j])]||!isalnum((unsigned char)a[strlen(pron[j])]))){
            ChatBuf b={0};cb_addn(&b,question,(size_t)(a-question));cb_add(&b,index->focus);
            if(j>=4)cb_add(&b,"'s");
            cb_add(&b,a+strlen(pron[j]));return cb_take(&b);
        }
    }
    return chat_dup(question);
}

/* Exact owner selectors. The payload starts only after the outer delimiter. */
static const char *nr_space(const char *s){while(isspace((unsigned char)*s))s++;return s;}
static bool nr_end(const char *s){s=nr_space(s);return !*s||!strcmp(s,".")||!strcmp(s,"。")||!strcmp(s,"!")||!strcmp(s,"！");}
static bool nr_name(const char *s,NamedReferenceRequest *r,const char **tail){
    const char *close=NULL;s=nr_space(s);
    if(at(s,"\"")){s++;close="\"";}else if(at(s,"「")){s+=3;close="」";}else if(at(s,"“")){s+=3;close="”";}
    if(!close)return false;
    const char *z=strstr(s,close);if(!z||z==s||z-s>128||isspace((unsigned char)*s)||isspace((unsigned char)z[-1]))return false;
    size_t n=(size_t)(z-s);memcpy(r->name,s,n);r->name[n]=0;
    if(strpbrk(r->name,"\r\n:;\"")||strstr(r->name,"：")||strstr(r->name,"「")||strstr(r->name,"」")||strstr(r->name,"“")||strstr(r->name,"”")||!chat_utf8(r->name))return false;
    s=nr_space(z+strlen(close));bool jp=at(s,"第"),version=jp||at(s,"version ");
    if(version){
        s+=jp?3:8;size_t v=0;if(!isdigit((unsigned char)*s))return false;
        while(isdigit((unsigned char)*s)){size_t digit=(size_t)(*s++-'0');if(v>(1000000000u-digit)/10u)return false;v=v*10u+digit;}
        if(!v)return false;
        if(jp){if(!at(s,"版"))return false;s+=3;}
        r->revision=v;s=nr_space(s);
    }
    *tail=s;return true;
}
NamedReferenceRequest named_reference_parse(const char *input){
    NamedReferenceRequest r={0};const char *s=nr_space(input);
    const char *const polite[]={"please ","could you ","can you ","would you "};
    for(size_t i=0;i<4;i++)if(at(s,polite[i])){s+=strlen(polite[i]);break;}
    r.english=chat_is_english(s);
    if(at(s,"list saved references")||at(s,"保存参照資料の一覧")){
        const char *p=s+(at(s,"list saved references")?strlen("list saved references"):strlen("保存参照資料の一覧"));
        r.kind=NR_LIST;r.valid=nr_end(p);return r;
    }
    if(at(s,"use working reference")||at(s,"作業用参照資料を選択")){
        const char *p=s+(at(s,"use working reference")?strlen("use working reference"):strlen("作業用参照資料を選択"));
        r.kind=NR_WORKING;r.valid=nr_end(p);return r;
    }
    static const struct {const char *prefix;NamedReferenceKind kind;} heads[]={
        {"question about reference named ",NR_ASK},{"register reference named ",NR_SET},{"reference named ",NR_SET},
        {"update reference named ",NR_UPDATE},{"save reference as ",NR_SAVE},{"select reference named ",NR_SELECT},
        {"use reference named ",NR_SELECT},{"open reference named ",NR_SELECT},{"show reference named ",NR_SHOW},
        {"delete reference named ",NR_DELETE},{"restore reference named ",NR_RESTORE},
        {"名前付き参照資料への質問",NR_ASK},{"名前付き参照資料を登録",NR_SET},{"名前付き参照資料を更新",NR_UPDATE},{"名前付き参照資料を保存",NR_SAVE},
        {"名前付き参照資料を選択",NR_SELECT},{"名前付き参照資料を表示",NR_SHOW},{"名前付き参照資料を削除",NR_DELETE},{"名前付き参照資料を復元",NR_RESTORE}
    };
    for(size_t i=0;i<sizeof heads/sizeof *heads;i++)if(at(s,heads[i].prefix)){
        r.kind=heads[i].kind;s+=strlen(heads[i].prefix);break;
    }
    if(r.kind==NR_NONE)return r;
    if(!nr_name(s,&r,&s))return r;
    if(r.kind==NR_SET||r.kind==NR_UPDATE||r.kind==NR_ASK){
        if((*s!=':'&&!at(s,"："))||(r.kind!=NR_ASK&&r.revision))return r;
        s+=*s==':'?1:3;r.payload=nr_space(s);r.valid=*r.payload!=0;
    }else r.valid=nr_end(s)&&(r.kind!=NR_SAVE||!r.revision)&&(r.kind!=NR_RESTORE||r.revision);
    return r;
}
bool named_reference_source(const char *input,NamedReferenceRequest *r,bool *answers){
    *r=(NamedReferenceRequest){0};*answers=false;
    static const struct {const char *prefix;bool answers;} heads[]={
        {"accepted answers from reference named ",true},{"answers from reference named ",true},
        {"reference named ",false},{"the reference named ",false},{"参照資料の採用回答",true},{"参照資料",false}};
    for(size_t i=0;i<sizeof heads/sizeof *heads;i++)if(at(input,heads[i].prefix)){
        const char *s=input+strlen(heads[i].prefix),*tail=NULL;
        /* Bare Japanese reference remains the existing implicit owner. */
        if(i>=4&&!at(nr_space(s),"「")&&!at(nr_space(s),"\""))return false;
        r->kind=NR_SHOW;*answers=heads[i].answers;r->valid=nr_name(s,r,&tail)&&nr_end(tail);return true;
    }
    return false;
}
void reference_state_free(ReferenceState *s){
    reference_free(&s->doc);reading_index_free(&s->index);event_graph_free(&s->events);*s=(ReferenceState){0};
}
bool reference_state_build(const Knowledge *k,const char *body,ReferenceState *s){
    *s=(ReferenceState){0};
    if(!reference_build(k,body,&s->doc)){reference_state_free(s);return false;}
    if(!s->doc.text||!*s->doc.text||!reading_index_build(k,s->doc.text,&s->index,&s->events)){reference_state_free(s);return false;}
    return true;
}
ReferenceState *reference_current(ReferenceStore *s){return s->active?s->active:&s->vacant;}
ReferenceName *reference_name(ReferenceStore *s,const char *name){
    for(size_t i=0;i<REFERENCE_NAMES;i++)if(s->names[i].name[0]&&!strcmp(s->names[i].name,name))return &s->names[i];
    return NULL;
}
ReferenceVersion *reference_version(ReferenceName *name,size_t revision){
    if(!name||!name->count)return NULL;
    if(!revision)return &name->versions[name->count-1];
    for(size_t i=0;i<name->count;i++)if(name->versions[i].revision==revision)return &name->versions[i];
    return NULL;
}
ReferenceName *reference_destination(ReferenceStore *s,const char *name,const char *body){
    ReferenceName *n=reference_name(s,name),*empty=NULL;size_t count=0,bytes=strlen(body);
    for(size_t i=0;i<REFERENCE_NAMES;i++){
        ReferenceName *x=&s->names[i];if(!x->name[0]&&!empty)empty=x;
        count+=x->count;for(size_t j=0;j<x->count;j++){size_t add=strlen(x->versions[j].state->doc.text);if(add>REFERENCE_BYTES||bytes>REFERENCE_BYTES-add)return NULL;bytes+=add;}
    }
    if(bytes>REFERENCE_BYTES||count>=REFERENCE_TOTAL||(n&&(n->count>=REFERENCE_VERSIONS||n->next>1000000000u)))return NULL;
    return n?n:empty;
}
void reference_store_delete(ReferenceStore *s,ReferenceName *n,size_t revision){
    for(size_t j=0;j<n->count;){
        ReferenceVersion *v=&n->versions[j];if(revision&&v->revision!=revision){j++;continue;}
        if(s->active==v->state)s->active=NULL;
        reference_state_free(v->state);free(v->state);
        memmove(v,v+1,(n->count-j-1)*sizeof *v);n->versions[--n->count]=(ReferenceVersion){0};
    }
    if(!revision)*n=(ReferenceName){0};
}
void reference_store_free(ReferenceStore *s){
    for(size_t i=0;i<REFERENCE_NAMES;i++)reference_store_delete(s,&s->names[i],0);
    reference_state_free(&s->working);reference_state_free(&s->vacant);*s=(ReferenceStore){0};
}
bool reference_store_label(const ReferenceStore *s,const ReferenceState *state,bool english,bool answers,ChatBuf *b){
    for(size_t i=0;i<REFERENCE_NAMES;i++)for(size_t j=0;j<s->names[i].count;j++){
        const ReferenceVersion *v=&s->names[i].versions[j];
        if(v->state==state)return cb_fmt(b,english?(answers?"Accepted answers from %s version %zu":"%s version %zu"):(answers?"%s 第%zu版の採用回答":"%s 第%zu版"),s->names[i].name,v->revision);
    }
    return cb_add(b,english?(answers?"Accepted reference answers":"Retained reference"):(answers?"参照資料の採用回答":"参照資料"));
}
