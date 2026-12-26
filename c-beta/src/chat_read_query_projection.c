/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 質問の表面形を同一の要求座標へ射影する。資料・正答の語彙とは
 * 無関係な言語変換。省略された主体はこの作用だけでは補わない。 */
#define QP_MAX 128u
typedef struct {const char*a,*z;char key[64];} QPWord;
typedef struct {QPWord w[QP_MAX];size_t n;} QPWords;
static bool qp_eq(const QPWord*w,const char*s){return !strcmp(w->key,s);}
static bool qp_one(const QPWord*w,const char*const*v){for(size_t i=0;v[i];i++)if(qp_eq(w,v[i]))return true;return false;}
static bool qp_char(unsigned char c){return isalnum(c)||c>=128||c=='\''||c=='-';}
static QPWords qp_words(const char*s){
    QPWords r={0};
    while(*s&&r.n<QP_MAX){
        while(*s&&!qp_char((unsigned char)*s))s++;
        if(!*s)break;
        QPWord*w=&r.w[r.n++];w->a=s;size_t n=0;
        while(*s&&qp_char((unsigned char)*s)){if(n<63)w->key[n++]=(char)tolower((unsigned char)*s);s++;}
        w->key[n]=0;w->z=s;
    }
    return r;
}
static bool qp_wh(const QPWord*w){static const char*const v[]={"what","who","whom","whose","where","when","why","how","which","what's","who's","where's","when's","how's",NULL};return qp_one(w,v);}
static bool qp_aux(const QPWord*w){static const char*const v[]={"is","am","are","was","were","do","does","did","have","has","had","can","could","will","would","shall","should","may","might","must",NULL};return qp_one(w,v);}
static bool qp_be(const QPWord*w){static const char*const v[]={"is","am","are","was","were",NULL};return qp_one(w,v);}
static bool qp_det(const QPWord*w){static const char*const v[]={"the","a","an",NULL};return qp_one(w,v);}
static void qp_add(char**out,size_t*n,size_t cap,char*x,const char*original){
    if(!x)return;
    if(!*x||chat_equal(x,original)){free(x);return;}
    for(size_t i=0;i<*n;i++)if(chat_equal(out[i],x)){free(x);return;}
    if(*n>=cap){free(x);return;}
    out[(*n)++]=x;
}
static bool qp_span(ChatBuf*b,const QPWords*t,size_t a,size_t z){return z>a&&z<=t->n&&cb_addn(b,t->w[a].a,(size_t)(t->w[z-1].z-t->w[a].a));}
static char *qp_slice_words(const QPWords*t,size_t a,size_t z){return a<z&&z<=t->n?chat_slice(t->w[a].a,(size_t)(t->w[z-1].z-t->w[a].a)):NULL;}
static bool qp_verb(const Knowledge*k,const QPWord*w){return lexical_verb_known(k,w->key,LX_BASE|LX_PAST|LX_THIRD|LX_PART|LX_ING);}
static char *qp_question(const QPWords*t,size_t a,size_t z,const char*prefix){
    ChatBuf b={0};if(prefix)cb_add(&b,prefix);
    if(a<z)qp_span(&b,t,a,z);
    cb_add(&b,"?");return cb_take(&b);
}
/* Embedded interrogative order is transformed by moving an existing
 * auxiliary before the subject, never introducing a new event or tense. */
static char *qp_embedded(const Knowledge*k,const QPWords*t,size_t a,size_t z){
    if(a>=z||!qp_wh(t->w+a))return NULL;
    size_t whend=a+1;
    if(qp_eq(t->w+a,"how")&&whend<z&&(qp_eq(t->w+whend,"many")||qp_eq(t->w+whend,"much")||qp_eq(t->w+whend,"long")||qp_eq(t->w+whend,"old")||qp_eq(t->w+whend,"far")))whend++;
    if(whend>=z)return NULL;
    if(qp_aux(t->w+whend))return qp_question(t,a,z,NULL);
    if(qp_eq(t->w+a,"who")&&qp_verb(k,t->w+whend))return qp_question(t,a,z,NULL);
    size_t aux=z;
    for(size_t i=whend+1;i<z;i++)if(qp_aux(t->w+i)){aux=i;break;}
    if(aux==z)return qp_question(t,a,z,NULL);
    ChatBuf b={0};qp_span(&b,t,a,whend);cb_add(&b," ");qp_span(&b,t,aux,aux+1);cb_add(&b," ");qp_span(&b,t,whend,aux);
    if(aux+1<z){cb_add(&b," ");qp_span(&b,t,aux+1,z);}
    cb_add(&b,"?");return cb_take(&b);
}
static size_t qp_find(const QPWords*t,size_t a,const char*s){for(size_t i=a;i<t->n;i++)if(qp_eq(t->w+i,s))return i;return t->n;}
static bool qp_scaffold(const QPWords*t,size_t a,size_t z){
    if(z<=a)return false;
    const QPWord*w=t->w;
    if(z==a+1&&(qp_eq(w+a,"then")||qp_eq(w+a,"please")||qp_eq(w+a,"so")||qp_eq(w+a,"and")))return true;
    if(z-a>=3&&qp_eq(w+a,"according")&&qp_eq(w+a+1,"to")){
        static const char*const source[]={"story","passage","text","article","document","report","author","narrator","paragraph","above","reading",NULL};
        for(size_t j=a+2;j<z;j++)if(qp_one(w+j,source))return true;
    }
    if(z-a>=2&&(qp_eq(w+a,"in")||qp_eq(w+a,"from")||qp_eq(w+a,"based"))){
        static const char*const source[]={"story","passage","text","article","document","report","paragraph","above","reading",NULL};
        for(size_t j=a+1;j<z;j++)if(qp_one(w+j,source))return true;
    }
    return false;
}
static void qp_wrappers(const Knowledge*k,const QPWords*t,const char*q,char**out,size_t*n,size_t cap){
    size_t z=t->n;
    if(!z)return;
    for(size_t i=1;!qp_wh(t->w)&&i<z&&i<12;i++)if(qp_wh(t->w+i)){
        bool wrapper=false;
        for(size_t j=0;j<i;j++)if(qp_eq(t->w+j,"tell")||qp_eq(t->w+j,"know")||qp_eq(t->w+j,"explain")||qp_eq(t->w+j,"say")||qp_eq(t->w+j,"ask"))wrapper=true;
        bool addressed=false;for(size_t j=0;j<i;j++)if(qp_eq(t->w+j,"you")||qp_eq(t->w+j,"please")||qp_eq(t->w+j,"me"))addressed=true;
        if((wrapper&&addressed)||qp_scaffold(t,0,i)){qp_add(out,n,cap,qp_embedded(k,t,i,z),q);break;}
    }
    /* Source labels and polite trailing modifiers do not change requested
       coordinates. Do not drop semantic temporal/locational modifiers. */
    for(size_t i=1;i+1<z;i++)if(qp_scaffold(t,i,z)){qp_add(out,n,cap,qp_question(t,0,i,NULL),q);break;}
    if(z>1&&qp_eq(t->w+z-1,"please"))qp_add(out,n,cap,qp_question(t,0,z-1,NULL),q);
}
static void qp_contract(const QPWords*t,const char*q,char**out,size_t*n,size_t cap){
    if(!t->n)return;
    const char*key=t->w[0].key;size_t len=strlen(key);
    if(len>2&&!strcmp(key+len-2,"'s")&&(qp_wh(t->w)||qp_eq(t->w,"that's"))){
        static const char*const aux[]={" is"," has"};
        for(size_t i=0;i<2;i++){
            ChatBuf b={0};cb_addn(&b,t->w[0].a,(size_t)(t->w[0].z-t->w[0].a)-2);cb_add(&b,aux[i]);cb_add(&b,t->w[0].z);
            qp_add(out,n,cap,cb_take(&b),q);
        }
    }
    /* Apostrophe contractions preserve negation and auxiliary semantics. */
    static const char*const forms[][2]={{"can't","can not"},{"couldn't","could not"},{"won't","will not"},{"wouldn't","would not"},{"didn't","did not"},{"doesn't","does not"},{"don't","do not"},{"isn't","is not"},{"aren't","are not"},{"wasn't","was not"},{"weren't","were not"},{"hasn't","has not"},{"haven't","have not"},{"hadn't","had not"},{"shouldn't","should not"}};
    for(size_t i=0;i<t->n;i++)for(size_t j=0;j<sizeof forms/sizeof*forms;j++)if(qp_eq(t->w+i,forms[j][0])){
        ChatBuf b={0};cb_addn(&b,q,(size_t)(t->w[i].a-q));cb_add(&b,forms[j][1]);cb_add(&b,t->w[i].z);qp_add(out,n,cap,cb_take(&b),q);
    }
}
static void qp_property(const QPWords*t,const char*q,char**out,size_t*n,size_t cap){
    const QPWord*w=t->w;size_t z=t->n;
    if(z<4||!(qp_eq(w,"what")||qp_eq(w,"which"))||!qp_be(w+1))return;
    size_t a=2;if(qp_det(w+a))a++;
    size_t of=qp_find(t,a+1,"of");
    size_t prop=a,suba=of+1,subz=z;char *subject=NULL;
    if(of<z&&a+1==of&&suba<z){subject=qp_slice_words(t,suba,subz);}
    else{
        /* The possessive marker binds the following property to the
           complete nominal subject, including multi-word proper names. */
        for(size_t i=a;i+1<z;i++){
            size_t l=strlen(w[i].key);
            if(l>2&&!strcmp(w[i].key+l-2,"'s")&&i+2==z){
                subject=chat_slice(w[a].a,(size_t)(w[i].z-w[a].a)-2);prop=i+1;break;
            }
        }
    }
    if(!subject)return;
    const char*tense=w[1].key;const char*property=w[prop].key;
    const char*head=NULL,*tail=NULL;
    if(!strcmp(property,"age")){head="How old";tail="";}
    else if(!strcmp(property,"name")){head="What";tail="called";}
    else if(!strcmp(property,"location")||!strcmp(property,"whereabouts")){head="Where";tail="";}
    else if(!strcmp(property,"height")){head="How tall";tail="";}
    else if(!strcmp(property,"length")){head="How long";tail="";}
    else if(!strcmp(property,"width")){head="How wide";tail="";}
    else if(!strcmp(property,"depth")){head="How deep";tail="";}
    else if(!strcmp(property,"weight")){head="How heavy";tail="";}
    if(head){
        ChatBuf b={0};cb_fmt(&b,"%s %s %s",head,tense,subject);if(*tail)cb_fmt(&b," %s",tail);cb_add(&b,"?");
        qp_add(out,n,cap,cb_take(&b),q);
    }
    /* Canonical possessive versus of-phrase retains the same property. */
    if(of<z){ChatBuf b={0};cb_fmt(&b,"What %s %s's %s?",tense,subject,property);qp_add(out,n,cap,cb_take(&b),q);}
    else{ChatBuf b={0};cb_fmt(&b,"What %s the %s of %s?",tense,property,subject);qp_add(out,n,cap,cb_take(&b),q);}
    free(subject);
}
static void qp_type_and_cause(const Knowledge*k,const QPWords*t,const char*q,char**out,size_t*n,size_t cap){
    size_t z=t->n;const QPWord*w=t->w;
    if(z<4)return;
    if((qp_eq(w,"what")||qp_eq(w,"which"))&&(qp_eq(w+1,"kind")||qp_eq(w+1,"type")||qp_eq(w+1,"sort"))&&qp_eq(w+2,"of")){
        ChatBuf b={0};cb_add(&b,"What ");qp_span(&b,t,3,z);cb_add(&b,"?");qp_add(out,n,cap,cb_take(&b),q);
    }
    if(qp_eq(w,"who")&&qp_be(w+1)&&qp_eq(w+2,"the")&&(qp_eq(w+3,"person")||qp_eq(w+3,"man")||qp_eq(w+3,"woman"))&&z>5&&qp_eq(w+4,"who"))
        qp_add(out,n,cap,qp_question(t,5,z,"Who "),q);
    if(qp_eq(w,"what")&&qp_be(w+1)&&qp_eq(w+2,"the")&&(qp_eq(w+3,"reason")||qp_eq(w+3,"cause"))){
        size_t a=4;if(a<z&&(qp_eq(w+a,"that")||qp_eq(w+a,"why")))a++;
        if(a<z){
            ChatBuf b={0};cb_add(&b,"Why ");qp_span(&b,t,a,z);cb_add(&b,"?");char*x=cb_take(&b);
            if(x){QPWords v=qp_words(x);qp_add(out,n,cap,qp_embedded(k,&v,0,v.n),q);free(x);}
        }
    }
    if(qp_eq(w,"what")&&qp_be(w+1)&&qp_eq(w+2,"the")&&(qp_eq(w+3,"method")||qp_eq(w+3,"way"))&&z>5&&qp_eq(w+4,"that")){
        ChatBuf b={0};cb_add(&b,"How ");qp_span(&b,t,5,z);cb_add(&b,"?");char*x=cb_take(&b);
        if(x){QPWords v=qp_words(x);qp_add(out,n,cap,qp_embedded(k,&v,0,v.n),q);free(x);}
    }
    if(qp_eq(w,"what")&&qp_eq(w+1,"year")&&qp_aux(w+2))qp_add(out,n,cap,qp_question(t,2,z,"When "),q);
    if(qp_eq(w,"who")&&z>3&&qp_eq(w+1,"exactly"))qp_add(out,n,cap,qp_question(t,2,z,"Who "),q);
    /* A fronted temporal preposition preserves the same temporal slot.
       Keep the year/month/day/time noun rather than weakening it. */
    if(z>4&&(qp_eq(w,"in")||qp_eq(w,"on")||qp_eq(w,"at"))&&(qp_eq(w+1,"what")||qp_eq(w+1,"which"))){
        static const char*const a[]={"year","month","day","time","date","century",NULL};
        if(qp_one(w+2,a))qp_add(out,n,cap,qp_question(t,1,z,NULL),q);
    }
}
size_t reading_query_projections(const Knowledge*k,const char*q,char**out,size_t cap){
    if(!k||!q||!out||!cap||strlen(q)>CHAT_QUERY_MAX)return 0;
    QPWords t=qp_words(q);if(!t.n||t.n==QP_MAX)return 0;
    size_t n=0;qp_wrappers(k,&t,q,out,&n,cap);qp_contract(&t,q,out,&n,cap);
    qp_property(&t,q,out,&n,cap);qp_type_and_cause(k,&t,q,out,&n,cap);
    return n;
}

#include "chat_hds_meaning.h"
/* Existing property paraphrase grammar projected onto the meaning
 * contract: the requested property is a dimension/locative coordinate,
 * rather than an arbitrary replacement word in a rewritten question. */
bool hm_query_projection_requests(const Knowledge*k,const HmRequests*base,HmRequests*out){
    if(!k||!base||!out)return false;
    if(base->limited)return true;
    static const struct{const char*p;unsigned measure;int ask;} properties[]={
        {"age",HM_MEASURE_AGE,HM_OBJECT},{"height",HM_MEASURE_HEIGHT,HM_OBJECT},
        {"length",HM_MEASURE_EXTENT,HM_OBJECT},{"width",HM_MEASURE_WIDTH,HM_OBJECT},
        {"weight",HM_MEASURE_WEIGHT,HM_OBJECT},{"distance",HM_MEASURE_DISTANCE,HM_OBJECT},
        {"speed",HM_MEASURE_SPEED,HM_OBJECT},{"location",HM_MEASURE_NONE,HM_PLACE},
        {"whereabouts",HM_MEASURE_NONE,HM_PLACE},{"所在地",HM_MEASURE_NONE,HM_PLACE}
    };
    for(size_t j=0;j<base->n&&!out->limited;j++){
        const HmRequest*q=base->v+j;const HmFrame*f=&q->frame;
        if(q->polar||q->open||q->edge_query||q->count||q->measure||q->class_name||q->person||
            q->ask!=HM_OBJECT||f->relation!=HM_PROPERTY||!f->role[HM_SUBJECT]||
            f->scope!=HM_ASSERT||f->negative||f->japanese||f->qualifier||f->modal||f->aspect||
            f->speech||f->complement||f->multiple_roles)continue;
        bool supported=true;
        for(size_t r=0;r<HM_ROLES;r++)if(r!=HM_SUBJECT&&r!=HM_TIME&&f->role[r])supported=false;
        if(!supported)continue;
        for(size_t p=0;p<sizeof properties/sizeof*properties;p++){
            if(!chat_equal(f->predicate,properties[p].p))continue;
            HmRequest x=*q;x.frame.predicate="be";x.frame.relation=HM_PREDICATE;
            x.ask=properties[p].ask;x.measure=properties[p].measure;
            if(!hm_request_add(out,&x))return false;
        }
    }
    return true;
}
