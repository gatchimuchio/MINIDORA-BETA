/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* The planning unit owns the complete literal. The relationship parser is
 * observational: neither source instructions nor inferred facts are run.
 * Classification changes layout only, never polarity, modality or wording. */
typedef enum { DOC_SOURCE,DOC_OBSERVATION,DOC_REASON,DOC_CONDITION,
    DOC_PURPOSE,DOC_REQUIREMENT,DOC_CONTRAST,DOC_SEQUENCE,DOC_DEFINITION,
    DOC_POSITION,DOC_EVENT,DOC_CLASSES } DocClass;
typedef struct {char *literal,*subject;DocClass role;bool dependent;} DocUnit;
typedef struct {DocUnit *units;size_t n;} DocPlan;
static const char *const labels_en[DOC_CLASSES]={"Source material","Observations","Reasons and consequences","Conditions","Purpose and intent","Requirements and scope","Distinctions and trade-offs","Sequence","Definitions","Positions and views","Actions and events"};
static const char *const labels_ja[DOC_CLASSES]={"資料の記述","観測・記述","理由と結果","条件","目的・意図","要求・範囲","区別・対比","経過","定義","立場・見解","行動・事象"};
static bool at(const char *s,const char *p){
    while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;
}
static bool starts_any(const char *s,const char *const *items,size_t n){
    for(size_t i=0;i<n;i++)if(at(s,items[i]))return true;
    return false;
}
static DocClass doc_role(ConvRelation r){
    switch(r){
        case CV_REPORT:return DOC_OBSERVATION;
        case CV_REASON:case CV_REASON_CHAIN:return DOC_REASON;
        case CV_CONDITION:case CV_CONDITION_APPLIED:case CV_CONDITION_CHAIN:return DOC_CONDITION;
        case CV_PURPOSE:case CV_INTENTION:return DOC_PURPOSE;
        case CV_SCOPE:case CV_NORM:return DOC_REQUIREMENT;
        case CV_CONTRAST:case CV_DISTINCTION:case CV_PRIORITY:return DOC_CONTRAST;
        case CV_SEQUENCE:return DOC_SEQUENCE;
        case CV_EQUIVALENCE:return DOC_DEFINITION;
        case CV_ATTITUDE:case CV_PREFERENCE:case CV_FEELING:return DOC_POSITION;
        default:return DOC_SOURCE;
    }
}
static bool dependent(const char *s){
    /* Keep a connective or a possible backward reference with the previous
       span. False positives cost a heading, not the original relationship. */
    const char *const en[]={"and ","but ","however","therefore","thus","hence","so ","then ","because ","also ","nevertheless","otherwise","as a result","in other words","for example","afterward","subsequently","in addition","next ","finally ","instead ","for this reason","in that case","that "};
    const char *const ja[]={"しかし","ただし","だから","そのため","従って","したがって","そこで","また","さらに","一方","次に","その後","そして","つまり","すなわち","例えば","たとえば","この","その","これ","それ","彼","前者","後者","同様"};
    if(starts_any(s,en,sizeof(en)/sizeof(*en))||starts_any(s,ja,sizeof(ja)/sizeof(*ja)))return true;
    const char *const pronouns[]={"it","its","they","them","their","he","him","his","she","her","this","these","those","former","latter"};
    for(size_t i=0;i<sizeof(pronouns)/sizeof(*pronouns);i++)if(chat_ascii_word_match(s,pronouns[i]))return true;
    return false;
}
static bool safe_subject(const char *s){
    if(!s||!*s||strlen(s)>128||strpbrk(s,"#\r\n:\"!?")||strstr(s,"：")||strstr(s,"？"))return false;
    const char *const unclear[]={"i","we","you","it","they","he","she","this","that","my","our","their","私","自分","あなた","これ","それ"};
    for(size_t i=0;i<sizeof(unclear)/sizeof(*unclear);i++)if(chat_equal(s,unclear[i]))return false;
    return true;
}
static bool observe_unit(const Knowledge *k,DocUnit *u){
    const char *s=u->literal;size_t len=strlen(s);
    u->dependent=dependent(s);
    /* A question, long span, quotation or Markdown block is carried as
       source. No inferred heading may promote it to asserted fact. */
    if(len>CHAT_TEXT_MAX||!len||s[len-1]=='?'||strstr(s,"？")||s[0]=='#'||
       strpbrk(s,"\"")||strstr(s,"「")||strstr(s,"『")||strstr(s,"“")||strstr(s,"```"))return true;
    /* Read vocabulary, never persistent or session facts. */
    Knowledge vocabulary=*k;vocabulary.facts=NULL;vocabulary.count=vocabulary.capacity=0;vocabulary.memory_path=NULL;
    ConvPlan p={0};
    if(!conv_parse(&vocabulary,s,NULL,&p))return false;
    if(p.handled&&!p.ambiguous&&!p.contextual&&p.act==CV_RESPOND&&p.count==1){
        const ConvFrame *f=&p.frames[0];
        u->role=doc_role(f->relation);
        if(!u->dependent&&safe_subject(f->subject)){
            u->subject=chat_dup(f->subject);if(!u->subject){conv_free(&p);return false;}
        }
    }
    conv_free(&p);
    /* For unqualified observations, derive a topic from a local, explicit
       subject-property binding, not the global fact database. */
    if(!u->dependent&&!u->subject&&(u->role==DOC_SOURCE||u->role==DOC_OBSERVATION)){
        Knowledge empty={0},observed={0};
        if(passage_fact(&empty,&observed,s)&&observed.count==1&&safe_subject(observed.facts[0].subject)){
            u->subject=chat_dup(observed.facts[0].subject);
            if(!u->subject){kb_close(&observed);return false;}
            u->role=DOC_OBSERVATION;
        }
        kb_close(&observed);
    }
    if(!u->dependent&&!u->subject&&(u->role==DOC_SOURCE||u->role==DOC_OBSERVATION)){
        EventFrame f={0};
        if(event_parse(&vocabulary,s,&f)){
            if(f.ask==-2&&safe_subject(f.role[EV_AGENT])){
                u->subject=chat_dup(f.role[EV_AGENT]);
                if(!u->subject){event_frame_free(&f);return false;}
                u->role=DOC_EVENT;
            }
            event_frame_free(&f);
        }
    }
    return true;
}
static void plan_free(DocPlan *p){
    for(size_t i=0;i<p->n;i++){free(p->units[i].literal);free(p->units[i].subject);}
    free(p->units);*p=(DocPlan){0};
}
static bool plan_build(const Knowledge *k,const char *source,DocPlan *p){
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t n=lang_sentences(source,parts,CHAT_DOCUMENT_SEGMENTS);
    if(!n){free(parts);return true;}
    p->units=calloc(n,sizeof(*p->units));if(!p->units){for(size_t i=0;i<n;i++)free(parts[i]);free(parts);return false;}
    p->n=n;bool ok=true;
    for(size_t i=0;i<n;i++){
        p->units[i].literal=parts[i];
        if(ok)ok=observe_unit(k,&p->units[i]);
    }
    free(parts);if(!ok)plan_free(p);return ok;
}
static bool append_unit(ChatBuf *b,const char *s,bool en){
    /* Preserve existing punctuation and numbers; a fragment may be a note,
       an equation or a quote. Do not add a fabricated predicate or ending. */
    (void)en;
    return (!b->n||cb_add(b,"\n"))&&cb_add(b,s);
}
static bool same_topic(const DocUnit *a,const DocUnit *b){
    return a->role==b->role&&((!a->subject&&!b->subject)||(a->subject&&b->subject&&chat_equal(a->subject,b->subject)));
}
bool docplan_auto(const Knowledge *k,const char *source,bool en,char **candidate){
    *candidate=NULL;DocPlan p={0};if(!plan_build(k,source,&p))return false;
    ChatBuf out={0};const DocUnit *active=NULL;bool ok=true,classified=false;
    for(size_t i=0;i<p.n&&ok;i++){
        const DocUnit *u=&p.units[i];
        if(u->role!=DOC_SOURCE)classified=true;
        /* A possible anaphoric or connective continuation cannot be
           relocated. Section transitions preserve the original order. */
        if(!active||(!u->dependent&&!same_topic(active,u))){
            if(out.n)ok=cb_add(&out,"\n\n");
            if(ok)ok=cb_fmt(&out,"## %s",en?labels_en[u->role]:labels_ja[u->role]);
            if(ok&&u->subject)ok=cb_fmt(&out," — %s",u->subject);
            if(ok)ok=cb_add(&out,"\n\n");
            active=u;
        }else ok=cb_add(&out,"\n");
        if(ok)ok=cb_add(&out,u->literal);
    }
    if(ok&&classified&&p.n&&out.n<=CHAT_DOCUMENT_MAX){*candidate=cb_take(&out);ok=*candidate!=NULL;}
    free(out.s);plan_free(&p);return ok;
}
/* Aliases denote rhetorical categories, not subject-specific answers. The
 * source parser supplies the relation; section labels alone cannot create it. */
static bool role_label(DocClass role,const char *name){
    if(chat_equal(name,labels_en[role])||chat_equal(name,labels_ja[role]))return true;
    static const struct {DocClass role;const char *names[9];} roles[]={
        {DOC_SOURCE,{"Notes","Material","Other material","資料","メモ","その他"}},
        {DOC_OBSERVATION,{"Observation","Observations","Findings","Facts","観測","観測結果","記述","事実"}},
        {DOC_REASON,{"Reason","Reasons","Cause","Causes","Rationale","理由","原因","根拠"}},
        {DOC_CONDITION,{"Condition","Conditions","前提条件","条件"}},
        {DOC_PURPOSE,{"Purpose","Intent","Objective","Goals","Goal","目的","意図","目標"}},
        {DOC_REQUIREMENT,{"Requirement","Requirements","Scope","Constraints","Requirement and scope","要求","制約","範囲","要件"}},
        {DOC_CONTRAST,{"Comparison","Contrast","Trade-offs","Distinctions","比較","対比","区別"}},
        {DOC_SEQUENCE,{"Sequence","Timeline","経過","工程","時系列"}},
        {DOC_DEFINITION,{"Definition","Definitions","定義"}},
        {DOC_POSITION,{"Position","Views","Opinion","意見","立場","見解"}},
        {DOC_EVENT,{"Action","Actions","Events","Activities","行動","作業","事象"}}
    };
    for(size_t i=0;i<sizeof(roles)/sizeof(*roles);i++)if(roles[i].role==role)
        for(size_t j=0;j<9&&roles[i].names[j];j++)if(chat_equal(name,roles[i].names[j]))return true;
    return false;
}
bool docplan_bind(const Knowledge *k,const char *source,const char *const *names,size_t count,ChatBuf *bodies,bool en,bool *valid){
    *valid=false;DocPlan p={0};if(!plan_build(k,source,&p))return false;
    bool ok=true,bound=p.n>0,reordered=false,has_dependency=false;size_t active=SIZE_MAX;
    for(size_t i=0;i<p.n&&bound&&ok;i++){
        DocUnit *u=&p.units[i];size_t selected=SIZE_MAX;
        if(u->dependent){
            /* A reference-dependent sentence can travel only with its
               antecedent, never as an independently assigned assertion. */
            selected=active;has_dependency=true;
        }else{
            /* Exact subject identities take precedence over generic labels.
               Never classify a sentence by incidental mention of a heading. */
            if(u->subject)for(size_t j=0;j<count;j++)if(chat_equal(names[j],u->subject)){selected=j;break;}
            if(selected==SIZE_MAX)for(size_t j=0;j<count;j++)if(role_label(u->role,names[j])){
                if(selected!=SIZE_MAX){bound=false;break;}selected=j;
            }
        }
        if(selected==SIZE_MAX||!bound){bound=false;break;}
        if(active!=SIZE_MAX&&selected<active)reordered=true;
        ok=append_unit(&bodies[selected],u->literal,en);active=selected;
    }
    for(size_t i=0;i<count;i++)if(!bodies[i].n)bound=false;
    /* A backwards reference may target more than the adjacent sentence.
       If any dependency remains, forbid reordering of source groups. */
    *valid=bound&&ok&&!(has_dependency&&reordered);plan_free(&p);return ok;
}
