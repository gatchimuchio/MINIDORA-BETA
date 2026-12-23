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
    const char *const blocked[]={"if ","unless ","although ","whether "," said "," says "," told "," claimed "," claims "," might "," may "," could "," would "," supposed "," reportedly "," probably "," possibly "," allegedly "," hypothetical ","もし","なら","場合","と述べ","と言っ"};
    if(strpbrk(s,"[]#*\"?\r\n")||chat_contains(s,"？")||chat_contains(s,"「")||chat_contains(s,"『")||chat_contains(s,"“"))return false;
    for(size_t i=0;i<sizeof(blocked)/sizeof(*blocked);i++)if(chat_ascii_word_match(s,blocked[i])||find(s,blocked[i]))return false;
    return true;
}
static void observation_free(ReadObservation *o){free(o->subject);free(o->value);free(o->relation);free(o->source);*o=(ReadObservation){0};}
void reading_index_free(ReadIndex *r){
    for(size_t i=0;i<r->count;i++)observation_free(&r->items[i]);
    doc_graph_free(r->graph);free(r->items);free(r->focus);free(r->antecedent);free(r->antecedent_source);*r=(ReadIndex){0};
}
void reading_result_free(ReadResult *r){free(r->focus);*r=(ReadResult){0};}
bool reading_focus(ReadIndex *index,const char *subject){if(!subject)return true;return chat_text(&index->focus,subject);}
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
    if((chat_equal(*subject,"he")||chat_equal(*subject,"she"))&&r->antecedent){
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
    if(pronoun(subject)){free(subject);free(value);return ok;}
    char *doc=NULL;if(ok)ok=source_doc(r,original,resolved,&doc);
    ReadKind kind=RD_STATE;size_t pre=0;const char *v=adjunct(value,&kind,&pre),*relation=NULL;char *property=NULL;
    if(at(subject,"the ")||find(subject,"'s ")||find(subject,"’s ")){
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
    *index=(ReadIndex){0};index->items=calloc(READ_OBSERVATIONS,sizeof(*index->items));if(!index->items)return false;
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
static bool reading_value(const ReadObservation *o,const Query *q){
    if(!same_tense(o->tense,q->tense))return false;
    if(q->any_be){if(o->kind!=RD_STATE&&o->kind!=RD_CLASS)return false;}
    else if(o->kind!=q->kind)return false;
    if(q->relation){if(!o->relation||!chat_equal(o->relation,q->relation))return false;}
    else if(o->relation&&o->kind!=RD_PROPERTY)return false;
    return q->inverse?np_equal(o->value,q->value):np_equal(o->subject,q->subject);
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
bool reading_index_query(const Knowledge *k,ReadIndex *index,const EventGraph *events,const char *question,Evidence *e,ReadResult *r){
    *r=(ReadResult){0};if(!chat_is_english(question))return true;
    Query q={0};if(!query_parse(k,question,&q))return false;
    r->handled=q.handled;r->polar=q.polar;bool ok=true;
    for(size_t i=0;i<index->count&&ok&&q.handled;i++){
        const ReadObservation *o=&index->items[i];
        if(q.polar){
            const char *tail=NULL;if(!same_tense(o->tense,q.tense)||!prefix_entity(q.value,o->subject,&tail)||o->kind==RD_HAVE||o->kind==RD_PROPERTY||o->relation)continue;
            bool negative=false;if(at(tail,"not ")){tail+=4;negative=true;}
            if(np_equal(o->value,tail))ok=evidence_add(e,o->negative==negative?"一致":"反証","提示資料（状態記述）",o->source,"reading-state-v1")&&focus_result(r,o->subject);
        }else if(reading_value(o,&q)&&!o->negative){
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
char *reading_resolve_question(const ReadIndex *index,const char *question){
    /* Question context is only carried from an explicitly adopted focal
       entity. Substitute at a word boundary in a subject slot immediately
       following an interrogative auxiliary. */
    if(!index->focus||!chat_is_english(question))return chat_dup(question);
    const char *const aux[]={" is "," are "," was "," were "," did "," does "," do "};
    for(size_t i=0;i<sizeof(aux)/sizeof(*aux);i++){
        const char *z=find(question,aux[i]);if(!z)continue;const char *a=z+strlen(aux[i]);
        const char *const pron[]={"he","she","it","they","his","her","its","their"};
        for(size_t j=0;j<sizeof(pron)/sizeof(*pron);j++)if(at(a,pron[j])&&(!a[strlen(pron[j])]||!isalnum((unsigned char)a[strlen(pron[j])]))){
            ChatBuf b={0};cb_addn(&b,question,(size_t)(a-question));cb_add(&b,index->focus);
            if(j>=4)cb_add(&b,"'s");
            cb_add(&b,a+strlen(pron[j]));return cb_take(&b);
        }
    }
    return chat_dup(question);
}
