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
    free(r->ja_edges);result_free(&r->accepted);doc_graph_free(r->graph);free(r->items);free(r->focus);free(r->antecedent);free(r->antecedent_source);free(r->recent_question);free(r->recent_answer);*r=(ReadIndex){0};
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
        size_t v=0;while(isdigit((unsigned char)*end)){if(v>1000000)return false;v=v*10+(unsigned)(*end-'0');end++;}*n=v;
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
static bool count_value(const char *theme,const char *noun,const char *doc,Evidence *e){
    const char *a=theme;
    for(;;){
        const char *z=find(a," and ");const char *comma=strchr(a,',');if(comma&&(!z||comma<z))z=comma;
        size_t skip=z?(z==comma?1:5):0;char *part=span(a,z?z:a+strlen(a));if(!part)return false;
        size_t n=0;const char *rest=NULL;char *value=NULL;bool valid=quantity_prefix(part,&n,&rest,&value);
        if(valid&&noun_equal(rest,noun)){if(!evidence_add(e,value,"提示資料（明示数量）",doc,"reading-quantity-v1")){free(value);free(part);return false;}}
        free(value);free(part);if(!z)break;a=z+skip;while(*a==' ')a++;
    }
    return true;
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
    size_t old_observations=r->count,old_events=events->count;bool ok=parse_clause(k,r,events,left,raw,&first);
    char *subject=NULL;
    if(first){if(events->count>old_events)subject=chat_dup(events->frames[events->count-1].role[EV_AGENT]);else if(r->count>old_observations)subject=chat_dup(r->items[r->count-1].subject);}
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
        for(size_t i=0;i<temp.n&&ok;i++)ok=count_value(temp.e[i].value,noun,temp.e[i].document,e);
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
            if(q.count)ok=count_value(o->value,q.value,o->source,e);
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
        const char *a=s;while(isalnum((unsigned char)*s)||(*s=='\''&&isalnum((unsigned char)s[1]))||(*s=='-'&&isalnum((unsigned char)s[1])))s++;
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
            while(i<nw&&i<5&&isupper((unsigned char)*w[i].a)&&!span_stop(w[i].stem))i++;
            if(!i||i==nw||i>=5||(!span_finite_action(k,w+i,true)&&!span_finite_action(k,w+i,false))){prior=SIZE_MAX;continue;}
            char *name=span(s,w[i-1].z);if(!name){ok=false;break;}
            if(!proper(name)||!safe_subject(name)||strchr(name,'\'')||strchr(name,'-')){free(name);prior=SIZE_MAX;continue;}
            slot=0;while(slot<n&&!chat_equal(name,a[slot].name))slot++;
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
    free(name);for(size_t i=0;i<ns;i++)free(parts[i]);free(parts);return ok;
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
            if(span_preposition(w+wi)||span_raw_is(w+wi,"of")||span_raw_is(w+wi,"not")||span_raw_is(w+wi,"never")||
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

/* Retain accepted question context separately from source assertions.
 * A role-only continuation can reconstruct an explicit request even
 * when the earlier answer came from a span instead of the event graph. */
bool reading_recent(ReadIndex *index,const char *question,const char *answer){
    if(!question){
        free(index->recent_question);free(index->recent_answer);
        index->recent_question=index->recent_answer=NULL;return true;
    }
    char *q=chat_dup(question),*a=answer?chat_dup(answer):NULL;
    if(!q||(answer&&!a)){free(q);free(a);return false;}
    free(index->recent_question);free(index->recent_answer);
    index->recent_question=q;index->recent_answer=a;return true;
}
static char *reading_elliptical(const ReadIndex *index,const char *question){
    if(!index->recent_question)return NULL;
    SpanWord q[96],old[96];size_t n=span_words(question,q,96),m=span_words(index->recent_question,old,96);
    if(n!=1||m<3||m==96)return NULL;
    bool role=span_raw_is(q,"when")||span_raw_is(q,"where")||span_raw_is(q,"why")||span_raw_is(q,"how");
    if(!role)return NULL;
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
char *reading_question_reference(const Knowledge*k,const ReadIndex*index,const char*question){
    if(!index->recent_question)return NULL;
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
char *reading_resolve_question(const ReadIndex *index,const char *question){
    /* Question context is only carried from an explicitly adopted focal
       entity. Substitute at a word boundary in a subject slot immediately
       following an interrogative auxiliary. */
    char *expanded=reading_elliptical(index,question);if(expanded)return expanded;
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
