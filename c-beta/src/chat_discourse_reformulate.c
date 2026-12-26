/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 不完全な問を、明示された談話座標を保存した完結疑問の候補へ写像する。
 * 候補は質問であり、新しい資料事実・採否ではない。既存証拠提供器へ渡す。 */
#define DR_N 96
#define DR_E 20
typedef struct {const char*a,*z;char key[64];} DrWord;
typedef struct {
    DrWord w[DR_N];size_t n,start,aux,sub_a,sub_z,pred,whend;
    bool polar,subject_gap,object_gap,negative,past;
} DrFrame;
typedef struct {char*s;unsigned rank,roles;} DrEntity;
enum {DR_SUB=1,DR_OBJ=2,DR_FOCUS=4,DR_PERSON=8};
static bool dr_eq(const DrWord*w,const char*s){return w&&!strcmp(w->key,s);}
static bool dr_one(const DrWord*w,const char*const*v){for(size_t i=0;v[i];i++)if(dr_eq(w,v[i]))return true;return false;}
static bool dr_char(unsigned char c){return isalnum(c)||c>=128||c=='\''||c=='-';}
static size_t dr_words(const char*s,DrWord*w,size_t cap){
    if(!s)return 0;
    size_t n=0,bytes=0;while(*s&&n<cap&&bytes<8192){
        while(*s&&!dr_char((unsigned char)*s)&&bytes<8192){s++;bytes++;}
        if(!*s||bytes>=8192)break;
        DrWord *x=w+n++;x->a=s;size_t k=0;
        while(*s&&dr_char((unsigned char)*s)&&bytes<8192){
            if(k+1<sizeof x->key)x->key[k++]=(char)tolower((unsigned char)*s);
            s++;bytes++;
        }
        x->key[k]=0;x->z=s;
    }
    return n;
}
static bool dr_wh(const DrWord*w){static const char*const v[]={"what","who","whom","whose","where","when","why","which","how",NULL};return dr_one(w,v);}
static bool dr_aux(const DrWord*w){static const char*const v[]={"am","is","are","was","were","do","does","did","have","has","had","can","could","will","would","shall","should","may","might","must","isn't","aren't","wasn't","weren't","don't","doesn't","didn't","can't","couldn't","won't","wouldn't","hasn't","haven't","hadn't",NULL};return dr_one(w,v);}
static bool dr_be(const DrWord*w){static const char*const v[]={"am","is","are","was","were","isn't","aren't","wasn't","weren't",NULL};return dr_one(w,v);}
static bool dr_neg(const DrWord*w){return w&&(dr_eq(w,"not")||dr_eq(w,"never")||strstr(w->key,"n't"));}
static bool dr_det(const DrWord*w){static const char*const v[]={"the","a","an","some","any","this","that","these","those","another",NULL};return dr_one(w,v);}
static bool dr_prep(const DrWord*w){static const char*const v[]={"to","in","on","at","by","with","from","for","of","after","before","during","under","over","near","into","through","inside","outside","because",NULL};return dr_one(w,v);}
static bool dr_pron(const DrWord*w){static const char*const v[]={"he","him","his","she","her","hers","it","its","they","them","their","theirs","one","ones","that","this","those","these","there","here",NULL};return dr_one(w,v);}
static bool dr_poss(const DrWord*w){static const char*const v[]={"his","her","its","their","whose",NULL};return dr_one(w,v);}
static bool dr_intro(const DrWord*w){static const char*const v[]={"and","but","so","then","also","well",NULL};return dr_one(w,v);}
static bool dr_adverb(const DrWord*w){static const char*const v[]={"not","never","also","just","really","ever","only","too","then","still","already","now","exactly","please","instead","again",NULL};return dr_one(w,v);}
static bool dr_time(const DrWord*w){static const char*const v[]={"today","tomorrow","yesterday","monday","tuesday","wednesday","thursday","friday","saturday","sunday","january","february","march","april","may","june","july","august","september","october","november","december","morning","evening","night","noon","winter","summer","spring","autumn","fall",NULL};return dr_one(w,v);}
static bool dr_span(ChatBuf*b,const DrWord*w,size_t a,size_t z){return a<z&&cb_addn(b,w[a].a,(size_t)(w[z-1].z-w[a].a));}
static char*dr_slice(const DrWord*w,size_t a,size_t z){return a<z?chat_slice(w[a].a,(size_t)(w[z-1].z-w[a].a)):NULL;}
static bool dr_equal(const DrWord*a,const DrWord*b){return !strcmp(a->key,b->key);}
static bool dr_boundary(const char*a,const char*z){while(a<z){if(*a=='.'||*a=='?'||*a=='!'||*a=='\n'||*a==';')return true;a++;}return false;}
/* 原資料に表現が存在することを確認。冠詞は同一性を変更しない場合に限り外す。 */
static bool dr_in_body(const char*body,const DrWord*w,size_t a,size_t z){
    if(a>=z||z-a>16||!body)return false;
    while(a+1<z&&dr_det(w+a))a++;
    size_t len=z-a;const char*p=body;size_t matched=0,walk=0;const char*last=NULL;
    while(*p&&walk<240000){
        while(*p&&!dr_char((unsigned char)*p)){p++;walk++;}
        if(!*p)break;
        DrWord x={0};x.a=p;size_t k=0;while(*p&&dr_char((unsigned char)*p)){if(k+1<sizeof x.key)x.key[k++]=(char)tolower((unsigned char)*p);p++;walk++;}
        x.key[k]=0;
        if(last&&dr_boundary(last,x.a))matched=0;
        if(dr_equal(&x,w+a+matched)){if(++matched==len)return true;}
        else matched=dr_equal(&x,w+a)?1:0;
        if(matched==len)return true;
        last=p;
    }
    return false;
}
static bool dr_body_text(const char*body,const char*s){DrWord w[20];size_t n=dr_words(s,w,20);return n&&n<20&&dr_in_body(body,w,0,n);}
static bool dr_verb(const Knowledge*k,const DrWord*w,unsigned flags){return w&&!dr_aux(w)&&!dr_prep(w)&&!dr_pron(w)&&!dr_adverb(w)&&!dr_wh(w)&&!dr_det(w)&&lexical_verb_known(k,w->key,flags);}
static bool dr_nominal(const DrWord*w,size_t a,size_t z){
    if(a>=z||z-a>12||dr_aux(w+a)||dr_wh(w+a)||dr_adverb(w+a)||dr_prep(w+a)||dr_det(w+z-1))return false;
    for(size_t j=a;j<z;j++){
        if(dr_aux(w+j)||dr_wh(w+j)||dr_adverb(w+j)||(dr_prep(w+j)&&!dr_eq(w+j,"of")))return false;
    }
    return true;
}
static bool dr_plural(const char*s){DrWord w[20];size_t n=dr_words(s,w,20);return n&&lexical_nominal_plural(w[n-1].key);}
static const char*dr_agree(const DrWord*w,bool plural){
    if(dr_eq(w,"is")||dr_eq(w,"are")||dr_eq(w,"am"))return plural?"are":"is";
    if(dr_eq(w,"was")||dr_eq(w,"were"))return plural?"were":"was";
    if(dr_eq(w,"does")||dr_eq(w,"do"))return plural?"do":"does";
    if(dr_eq(w,"has")||dr_eq(w,"have"))return plural?"have":"has";
    if(dr_eq(w,"doesn't")||dr_eq(w,"don't"))return plural?"don't":"doesn't";
    if(dr_eq(w,"wasn't")||dr_eq(w,"weren't"))return plural?"weren't":"wasn't";
    if(dr_eq(w,"isn't")||dr_eq(w,"aren't"))return plural?"aren't":"isn't";
    return w->key;
}
static bool dr_equal_text(const char*a,const char*b){
    DrWord x[DR_N],y[DR_N];size_t nx=dr_words(a,x,DR_N),ny=dr_words(b,y,DR_N);
    if(nx!=ny||!nx)return false;
    for(size_t i=0;i<nx;i++)if(!dr_equal(x+i,y+i))return false;
    return true;
}
static size_t dr_subend(const Knowledge*k,const char*body,const DrFrame*f,size_t a){
    const DrWord*w=f->w;size_t z=a;
    if(a>=f->n)return z;
    if(dr_pron(w+a)&&!dr_poss(w+a))return a+1;
    /* 名詞句の最長原文一致を優先する。ただし有限述語や前置詞句を
       対象へ取り込まない。補助動詞が be なら次の属性との境界も扱う。 */
    size_t best=0;
    for(size_t j=a+1;j<=f->n&&j-a<=8;j++){
        if(j>a+1&&(dr_aux(w+j-1)||dr_adverb(w+j-1)||(dr_prep(w+j-1)&&!dr_eq(w+j-1,"of"))))break;
        if(j>a+1&&dr_verb(k,w+j-1,LX_BASE|LX_ING|LX_PART)&&!dr_det(w+j-2)&&!dr_eq(w+j-2,"of"))break;
        if(dr_nominal(w,a,j)&&dr_in_body(body,w,a,j))best=j;
        if(j<f->n&&dr_verb(k,w+j,LX_BASE|LX_ING|LX_PART)&&!dr_det(w+j-1))break;
        if(j<f->n&&dr_prep(w+j)&&!dr_eq(w+j,"of"))break;
    }
    if(best)return best;
    if(dr_det(w+a)||dr_poss(w+a)){
        z=a+1;
        while(z<f->n&&z-a<6&&!dr_prep(w+z)&&!dr_aux(w+z)&&!dr_adverb(w+z)){
            z++;if(z<f->n&&dr_verb(k,w+z,LX_BASE|LX_ING|LX_PART))break;
        }
        return z;
    }
    z=a+1;
    while(z<f->n&&z-a<5&&isupper((unsigned char)*w[z].a)&&!dr_aux(w+z)&&!dr_verb(k,w+z,LX_BASE))z++;
    return z;
}
static bool dr_frame(const Knowledge*k,const char*body,const char*s,DrFrame*f){
    memset(f,0,sizeof *f);f->aux=f->sub_a=f->sub_z=f->pred=f->whend=SIZE_MAX;
    f->n=dr_words(s,f->w,DR_N);if(!f->n||f->n>=DR_N)return false;
    while(f->start<f->n&&dr_intro(f->w+f->start))f->start++;
    if(f->start>=f->n)return true;
    size_t a=f->start,n=f->n;const DrWord*w=f->w;
    for(size_t j=a;j<n;j++)if(dr_neg(w+j))f->negative=true;
    if(dr_aux(w+a)){f->aux=a;f->polar=true;f->whend=a;}
    else if(dr_wh(w+a)){
        for(size_t j=a+1;j<n&&j<a+10;j++)if(dr_aux(w+j)){f->aux=j;break;}
        f->whend=f->aux;
        if(f->aux==SIZE_MAX){
            if(dr_eq(w+a,"who")||dr_eq(w+a,"what")||dr_eq(w+a,"which")){
                for(size_t j=a+1;j<n&&j<a+8;j++)if(dr_verb(k,w+j,LX_PAST|LX_THIRD|LX_BASE)){
                    f->subject_gap=true;f->pred=j;f->whend=j;break;
                }
            }
            return true;
        }
    }else return true;
    f->past=dr_eq(w+f->aux,"did")||dr_eq(w+f->aux,"was")||dr_eq(w+f->aux,"were")||dr_eq(w+f->aux,"had")||dr_eq(w+f->aux,"didn't")||dr_eq(w+f->aux,"wasn't")||dr_eq(w+f->aux,"weren't");
    size_t j=f->aux+1;
    if(j>=n)return true;
    if(!f->polar&&(dr_eq(w+a,"who")||dr_eq(w+a,"what")||dr_eq(w+a,"which"))&&
       dr_be(w+f->aux)&&(dr_verb(k,w+j,LX_ING|LX_PART)||dr_prep(w+j)||dr_det(w+j))){
        /* be + 動作/場所/述語名詞の場合は主体空欄と解せる。明示主語が
            原文にある場合は通常解釈を優先。 */
        if(dr_verb(k,w+j,LX_ING|LX_PART)||dr_prep(w+j)){
            f->subject_gap=true;f->pred=j;return true;
        }
    }
    f->sub_a=j;f->sub_z=dr_subend(k,body,f,j);
    if(f->sub_z<=j){f->sub_a=f->sub_z=SIZE_MAX;return true;}
    f->pred=f->sub_z;
    if(!f->polar&&(dr_eq(w+a,"what")||dr_eq(w+a,"which")||dr_eq(w+a,"who")||dr_eq(w+a,"whom"))&&
       !dr_be(w+f->aux))f->object_gap=true;
    return true;
}
static bool dr_answer_entity(const char*body,const char*s){
    if(!s||!*s||chat_equal(s,"yes")||chat_equal(s,"no")||chat_equal(s,"unknown")||chat_equal(s,"はい")||chat_equal(s,"いいえ")||!dr_body_text(body,s))return false;
    DrWord w[20];size_t n=dr_words(s,w,20);
    if(!n||n>=20||!dr_nominal(w,0,n)||dr_time(w)||isdigit((unsigned char)w[0].key[0]))return false;
    return !dr_pron(w)||n>1;
}
static const char*dr_recent_answer(const ReadIndex*i){
    const char *found=i->recent_answer&&*i->recent_answer?i->recent_answer:NULL;
    for(size_t j=i->accepted.n;j>0;j--){
        const ResultItem*r=i->accepted.items+j-1;
        if(r->kind!=RESULT_SOURCE_ANSWER||!r->supplied||!r->document||!r->subject||!r->value||!dr_equal_text(r->subject,i->recent_question))continue;
        if(found&&!dr_equal_text(found,r->value))return NULL;
        found=r->value;
    }
    return found;
}
static int dr_polar_answer(const char*s){
    if(!s)return 0;
    if(chat_equal(s,"no")||chat_equal(s,"いいえ")||chat_equal(s,"反証"))return -1;
    if(chat_equal(s,"yes")||chat_equal(s,"はい")||chat_equal(s,"一致"))return 1;
    return 0;
}
static void dr_entity(DrEntity*e,size_t*n,const char*body,const char*s,unsigned rank,unsigned role){
    if(*n>=DR_E||!dr_answer_entity(body,s))return;
    for(size_t i=0;i<*n;i++)if(dr_equal_text(e[i].s,s)){if(rank>e[i].rank)e[i].rank=rank;e[i].roles|=role;return;}
    char*x=chat_dup(s);if(x)e[(*n)++]=(DrEntity){x,rank,role};
}
static void dr_entity_span(DrEntity*e,size_t*n,const char*body,const DrWord*w,size_t a,size_t z,unsigned rank,unsigned role){
    char*s=dr_slice(w,a,z);if(s){dr_entity(e,n,body,s,rank,role);free(s);}
}
/* Pronoun type is a semantic constraint, not merely a ranking hint.
   A common nominal without an observed person/animate sense cannot become
   the target of he/she just because it was the most recent answer. Names
   remain compatible where the lexicon cannot classify a named individual. */
static bool dr_ref_compatible(const Knowledge*k,const DrWord*ref,const DrEntity*e){
    if(!ref)return true;
    bool plural=dr_eq(ref,"they")||dr_eq(ref,"them")||dr_eq(ref,"their")||dr_eq(ref,"theirs")||dr_eq(ref,"these")||dr_eq(ref,"those")||dr_eq(ref,"ones");
    if(plural!=dr_plural(e->s))return false;
    bool personal=dr_eq(ref,"he")||dr_eq(ref,"him")||dr_eq(ref,"his")||dr_eq(ref,"she")||dr_eq(ref,"her")||dr_eq(ref,"hers");
    bool thing=dr_eq(ref,"it")||dr_eq(ref,"its");
    if(!personal&&!thing)return true;
    DrWord w[20];size_t nw=dr_words(e->s,w,20),a=0;
    while(a<nw&&dr_det(w+a))a++;
    if(a>=nw||nw>=20)return false;
    bool person=(e->roles&DR_PERSON)!=0,animate=person,known_person=person;
    if(k->lexicon){
        LexSenses ls={0};
        if(lexicon_narrow(k->lexicon,w[nw-1].key,"person",&ls)&&ls.n)person=true;
        ls=(LexSenses){0};
        if(lexicon_narrow(k->lexicon,w[nw-1].key,"animal",&ls)&&ls.n)animate=true;
        LexClassResult cls=LEX_UNOBSERVED;
        if(lexicon_classify(k->lexicon,w[nw-1].key,"person",&cls,NULL)&&cls==LEX_CONFIRMED)known_person=true;
    }
    bool name=a==0&&isupper((unsigned char)*w[a].a);
    if(personal)return person||animate||name;
    if(known_person)return false;
    return !name||(e->roles&DR_OBJ);
}
static unsigned dr_answer_role(const DrFrame*f){
    unsigned role=f->subject_gap?DR_SUB:DR_OBJ;
    if(f->start<f->n&&(dr_eq(f->w+f->start,"who")||dr_eq(f->w+f->start,"whom")))role|=DR_PERSON;
    return role;
}
static bool dr_focus_role(const DrFrame*f){
    if(f->subject_gap)return true;
    if(f->start<f->n&&(dr_eq(f->w+f->start,"who")||dr_eq(f->w+f->start,"whom")||dr_eq(f->w+f->start,"what")||dr_eq(f->w+f->start,"which")))return true;
    return false;
}
static void dr_entities(const Knowledge*k,const char*body,const ReadIndex*i,const DrFrame*old,const char*answer,DrEntity*e,size_t*n){
    if(dr_focus_role(old))dr_entity(e,n,body,answer,100,dr_answer_role(old));
    if(old->sub_a!=SIZE_MAX&&old->sub_z!=SIZE_MAX&&old->sub_a<old->sub_z)
        dr_entity_span(e,n,body,old->w,old->sub_a,old->sub_z,96,DR_SUB);
    if(old->pred!=SIZE_MAX&&old->pred<old->n&&!old->object_gap&&(old->aux==SIZE_MAX||!dr_be(old->w+old->aux))){
        size_t a=old->pred+1,z=a;
        while(z<old->n&&z-a<10&&!dr_prep(old->w+z)&&!dr_aux(old->w+z)&&!dr_adverb(old->w+z))z++;
        if(dr_nominal(old->w,a,z))dr_entity_span(e,n,body,old->w,a,z,87,DR_OBJ);
    }
    if(old->pred!=SIZE_MAX&&old->pred<old->n){
        for(size_t p=old->pred+1;p+1<old->n;p++){
            if(!dr_eq(old->w+p,"with")&&!dr_eq(old->w+p,"to")&&!dr_eq(old->w+p,"from")&&!dr_eq(old->w+p,"by"))continue;
            size_t z=p+1;
            while(z<old->n&&z-p<9&&!dr_prep(old->w+z)&&!dr_aux(old->w+z)&&!dr_adverb(old->w+z))z++;
            if(dr_nominal(old->w,p+1,z))dr_entity_span(e,n,body,old->w,p+1,z,88,DR_OBJ);
        }
    }
    dr_entity(e,n,body,i->question_focus,90,DR_FOCUS);
    dr_entity(e,n,body,i->focus,84,DR_FOCUS);
    dr_entity(e,n,body,i->antecedent,80,DR_FOCUS);
    /* 直前の答えが省略されていても採用済みの結果から参照を回収する。
       異なる時点・資料の答えは利用しない。 */
    for(size_t j=i->accepted.n;j>0&&i->accepted.n-j<8;j--){
        const ResultItem*r=i->accepted.items+j-1;
        if(r->kind!=RESULT_SOURCE_ANSWER||!r->supplied||!r->subject||!r->document||!r->value||!dr_body_text(body,r->value))continue;
        DrFrame p={0};if(!dr_frame(k,body,r->subject,&p))continue;
        unsigned rank=(unsigned)(77-(i->accepted.n-j)*2);
        if(dr_focus_role(&p)&&(!dr_equal_text(r->subject,i->recent_question)||answer))dr_entity(e,n,body,r->value,rank,dr_answer_role(&p));
        if(p.sub_a!=SIZE_MAX&&p.sub_z!=SIZE_MAX&&p.sub_z>p.sub_a)dr_entity_span(e,n,body,p.w,p.sub_a,p.sub_z,rank-1,DR_SUB);
    }
}
static bool dr_add(char**out,size_t*n,size_t cap,ChatBuf*b,const char*original){
    if(!b->s||!*b->s||b->n>2048||*n>=cap||dr_equal_text(b->s,original)){free(b->s);b->s=NULL;return true;}
    for(size_t i=0;i<*n;i++)if(dr_equal_text(out[i],b->s)){free(b->s);b->s=NULL;return true;}
    out[(*n)++]=b->s;b->s=NULL;return true;
}
static void dr_emit(char**out,size_t*n,size_t cap,ChatBuf*b,const char*q,bool ok){
    if(ok&&cb_add(b,"?"))dr_add(out,n,cap,b,q);else free(b->s);
}
static bool dr_owner(ChatBuf*b,const char*s){
    size_t n=strlen(s);if(!n)return false;
    return cb_add(b,s)&&cb_add(b,(s[n-1]=='s'&&dr_plural(s))?"'":"'s");
}
static bool dr_intro_about(const DrFrame*f,size_t*a){
    size_t j=f->start;
    if(j+1<f->n&&(dr_eq(f->w+j,"what")||dr_eq(f->w+j,"how"))&&dr_eq(f->w+j+1,"about"))j+=2;
    *a=j;return j<f->n;
}
static bool dr_propword(const DrWord*w){
    static const char*const v[]={"name","age","color","colour","size","length","height","width","weight","depth","distance","temperature","price","cost","occupation","job","profession","nationality","gender","type","kind","breed","species","role","birthday","birthplace","address","number","location","title","author","owner","reason","purpose","favorite","favourite",NULL};return dr_one(w,v);
}
static const char*dr_howprop(const DrWord*w){
    if(dr_eq(w,"age"))return "old";
    if(dr_eq(w,"height"))return "tall";
    if(dr_eq(w,"weight"))return "heavy";
    if(dr_eq(w,"length"))return "long";
    if(dr_eq(w,"width"))return "wide";
    if(dr_eq(w,"depth"))return "deep";
    if(dr_eq(w,"cost")||dr_eq(w,"price"))return "much";
    return NULL;
}
/* 名詞だけの問いは、そのまま資料文の検索語にはしない。属性の
   要求に従い、原文で確認した談話対象へ所有関係または属性述語を付与。 */
static void dr_attribute(const Knowledge*k,const DrFrame*f,const DrFrame*old,const DrEntity*e,size_t ne,const char*q,char**out,size_t*n,size_t cap){
    size_t a=0;if(!dr_intro_about(f,&a))return;
    const DrWord*w=f->w;bool how=false;
    if(dr_eq(w+a,"how")){how=true;a++;}
    else if(dr_eq(w+a,"what")||dr_eq(w+a,"which"))a++;
    const DrWord*possessive=NULL;
    while(a<f->n&&(dr_det(w+a)||dr_poss(w+a))){if(dr_poss(w+a))possessive=w+a;a++;}
    if(a>=f->n||f->n-a>3)return;
    if(how){
        static const char*const hv[]={"old","tall","big","small","heavy","long","wide","deep","high","fast","far","much","often",NULL};
        if(!dr_one(w+a,hv)||f->n!=a+1)return;
    }else if(!dr_propword(w+a)||f->n!=a+1)return;
    const char*prop=how?w[a].key:dr_howprop(w+a);
    if(!ne)return;
    unsigned best=0;
    unsigned score[DR_E]={0};
    for(size_t i=0;i<ne;i++){
        if(!dr_ref_compatible(k,possessive,e+i))continue;
        score[i]=e[i].rank;
        if(possessive&&dr_eq(possessive,"its")&&(e[i].roles&DR_OBJ))score[i]+=7;
        if(possessive&&(dr_eq(possessive,"his")||dr_eq(possessive,"her"))&&(e[i].roles&DR_SUB))score[i]+=7;
        if(score[i]>best)best=score[i];
    }
    for(size_t i=0;i<ne&&*n<cap;i++){
        if(!score[i]||score[i]+10<best)continue;
        const char*be=old->past?(dr_plural(e[i].s)?"were":"was"):(dr_plural(e[i].s)?"are":"is");
        ChatBuf b={0};
        if(prop)dr_emit(out,n,cap,&b,q,cb_fmt(&b,"How %s %s %s",prop,be,e[i].s));
        else dr_emit(out,n,cap,&b,q,cb_fmt(&b,"What %s ",be)&&dr_owner(&b,e[i].s)&&cb_fmt(&b," %s",w[a].key));
    }
}
/* 直前の問の主語または目的語座標だけを短い名詞句へ変更する。
   未確定回答を補完することはしない。旧疑問の要求種類は維持。 */
static void dr_parallel(const char*body,const DrFrame*f,const DrFrame*old,const char*q,char**out,size_t*n,size_t cap){
    size_t a=0;if(!dr_intro_about(f,&a)||f->n-a>10||old->aux==SIZE_MAX||old->sub_a==SIZE_MAX||old->pred==SIZE_MAX||old->pred>=old->n)return;
    const DrWord*w=f->w;
    if(dr_aux(w+a)||dr_wh(w+a)||dr_poss(w+a)||dr_propword(w+a)||!dr_nominal(w,a,f->n)||!dr_in_body(body,w,a,f->n))return;
    char*t=dr_slice(w,a,f->n);if(!t)return;
    if(!dr_answer_entity(body,t)){free(t);return;}
    /* 原問が複数の完結疑問なら座標を決められない。 */
    for(size_t j=old->pred;j<old->n;j++)if(dr_wh(old->w+j)){free(t);return;}
    ChatBuf b={0};bool ok=true;
    if(old->aux>old->start)ok=dr_span(&b,old->w,old->start,old->aux)&&cb_add(&b," ");
    if(ok)ok=cb_fmt(&b,"%s %s ",dr_agree(old->w+old->aux,dr_plural(t)),t)&&dr_span(&b,old->w,old->pred,old->n);
    dr_emit(out,n,cap,&b,q,ok);
    free(t);
}
static bool dr_no_object(const DrFrame*old){return old->object_gap&&old->pred!=SIZE_MAX&&old->pred+1==old->n;}
/* Did Alice? / Alice did? / Is the roof? のような極性省略。旧述語
   と明示条件を残し、空欄目的語には採用済み原文回答のみを利用する。 */
static void dr_polar_fragment(const Knowledge*k,const char*body,const DrFrame*f,const DrFrame*old,const char*answer,const DrEntity*e,size_t ne,const char*q,char**out,size_t*n,size_t cap){
    if(old->pred==SIZE_MAX||old->pred>=old->n||old->aux==SIZE_MAX||old->negative)return;
    size_t a=f->start,z=f->n,aux=SIZE_MAX,sa=SIZE_MAX,sz=SIZE_MAX;
    const DrWord*w=f->w;
    if(a>=z)return;
    if(dr_aux(w+a)){aux=a;sa=a+1;sz=z;}
    else if(z>a+1&&dr_aux(w+z-1)){aux=z-1;sa=a;sz=z-1;}
    else return;
    if(z-a>7||sa>=sz||!dr_nominal(w,sa,sz))return;
    if(dr_be(w+aux)!=dr_be(old->w+old->aux))return;
    if(!dr_be(w+aux)&&!dr_eq(w+aux,old->w[old->aux].key)){
        const char*const d[]={"do","does","did","don't","doesn't","didn't",NULL};
        if(!dr_one(w+aux,d)||!dr_one(old->w+old->aux,d))return;
    }
    char*named=NULL;
    if(!dr_pron(w+sa)||sz-sa>1){
        if(!dr_in_body(body,w,sa,sz))return;
        named=dr_slice(w,sa,sz);if(!named)return;
    }
    if(old->object_gap&&(!dr_no_object(old)||!dr_answer_entity(body,answer))){free(named);return;}
    unsigned best=0;for(size_t i=0;i<ne;i++)if(dr_ref_compatible(k,w+sa,e+i)&&e[i].rank>best)best=e[i].rank;
    for(size_t i=0;i<(named?1:ne)&&*n<cap;i++){
        if(!named&&(!dr_ref_compatible(k,w+sa,e+i)||e[i].rank+7<best))continue;
        const char*s=named?named:e[i].s;ChatBuf b={0};
        bool ok=cb_fmt(&b,"%s %s ",dr_agree(w+aux,dr_plural(s)),s)&&dr_span(&b,old->w,old->pred,old->n);
        if(ok&&dr_no_object(old))ok=cb_fmt(&b," %s",answer);
        dr_emit(out,n,cap,&b,q,ok);
    }
    free(named);
}
/* 完全疑問内の一つの代名詞（所有句を含む）を、採用済み回答や
   原資料の局所座標で置換する。未回答の原問の複数主体は比較前提。 */
static bool dr_peer_unresolved(const Knowledge*k,const DrFrame*old){
    if(old->pred==SIZE_MAX||old->pred>=old->n)return false;
    for(size_t p=old->pred+1;p+1<old->n;p++)
        if((dr_eq(old->w+p,"with")||dr_eq(old->w+p,"to")||dr_eq(old->w+p,"from")||dr_eq(old->w+p,"by"))&&
            (isupper((unsigned char)*old->w[p+1].a)||dr_det(old->w+p+1)||dr_pron(old->w+p+1)))return true;
    /* 未確定の対人動詞では、資料にその一方が無い事実から主体を
       同定しない。表現が動詞と分かる場合のみ、この保守則を使う。 */
    if(dr_verb(k,old->w+old->pred,LX_BASE|LX_PAST|LX_THIRD)){
        static const char*const verbs[]={"meet","met","tell","told","ask","asked","call","called","help","helped","discuss","discussed","follow","followed","contact","contacted","invite","invited","join","joined",NULL};
        if(dr_one(old->w+old->pred,verbs)&&old->pred+1<old->n&&
           (isupper((unsigned char)*old->w[old->pred+1].a)||dr_det(old->w+old->pred+1)||dr_pron(old->w+old->pred+1)))return true;
    }
    return false;
}
static void dr_pronominal(const Knowledge*k,const DrFrame*f,const DrFrame*old,const char*answer,const DrEntity*e,size_t ne,const char*q,char**out,size_t*n,size_t cap){
    if(f->aux==SIZE_MAX||f->n<3||(!f->polar&&f->whend==SIZE_MAX))return;
    const DrWord*w=f->w;size_t at=SIZE_MAX,count=0;
    for(size_t j=f->start;j<f->n;j++)
        if(dr_pron(w+j)&&!dr_eq(w+j,"one")&&!dr_eq(w+j,"ones")&&!dr_eq(w+j,"here")&&!dr_eq(w+j,"there")){
            if((dr_eq(w+j,"this")||dr_eq(w+j,"that")||dr_eq(w+j,"these")||dr_eq(w+j,"those"))&&j+1<f->n&&!dr_prep(w+j+1)&&!dr_adverb(w+j+1))continue;
            at=j;count++;
        }
    if(count!=1||at==SIZE_MAX)return;
    bool poss=dr_poss(w+at)&&at+1<f->n&&!dr_prep(w+at+1)&&!dr_adverb(w+at+1);
    bool local_subject=(at==f->aux+1&&!poss);
    bool neutral=dr_eq(w+at,"it")||dr_eq(w+at,"its")||dr_eq(w+at,"this")||dr_eq(w+at,"that");
    if(!answer&&!neutral&&dr_peer_unresolved(k,old))return;
    unsigned best=0,rank[DR_E]={0};
    for(size_t i=0;i<ne;i++){
        if(!dr_ref_compatible(k,w+at,e+i))continue;
        rank[i]=e[i].rank;
        if(local_subject&&(e[i].roles&DR_SUB))rank[i]+=3;
        if(!local_subject&&(e[i].roles&DR_OBJ))rank[i]+=3;
        if(rank[i]>best)best=rank[i];
    }
    for(size_t i=0;i<ne&&*n<cap;i++){
        if(!rank[i]||rank[i]+15<best)continue;
        ChatBuf b={0};bool ok=true;
        if(at>f->start)ok=dr_span(&b,w,f->start,at)&&cb_add(&b," ");
        if(ok)ok=poss?dr_owner(&b,e[i].s):cb_add(&b,e[i].s);
        if(ok&&at+1<f->n)ok=cb_add(&b," ")&&dr_span(&b,w,at+1,f->n);
        dr_emit(out,n,cap,&b,q,ok);
    }
    (void)old;
}
/* 種類・分類の短問が指定した上位概念を保持する。 */
static void dr_class_fragment(const DrFrame*f,const DrFrame*old,const DrEntity*e,size_t ne,const char*q,char**out,size_t*n,size_t cap){
    size_t a=f->start;
    if(a+3>=f->n||(!dr_eq(f->w+a,"what")&&!dr_eq(f->w+a,"which")))return;
    static const char*const kinds[]={"kind","type","sort","breed","species",NULL};
    if(!dr_one(f->w+a+1,kinds)||!dr_eq(f->w+a+2,"of")||!dr_nominal(f->w,a+3,f->n))return;
    unsigned best=0;for(size_t i=0;i<ne;i++)if(e[i].rank>best)best=e[i].rank;
    for(size_t i=0;i<ne&&*n<cap;i++){
        if(e[i].rank+10<best)continue;
        const char*be=old->past?(dr_plural(e[i].s)?"were":"was"):(dr_plural(e[i].s)?"are":"is");
        ChatBuf b={0};dr_emit(out,n,cap,&b,q,dr_span(&b,f->w,a,f->n)&&cb_fmt(&b," %s %s",be,e[i].s));
    }
}
/* 明示された過去イベントへの時間的質問。未確定/反証された
   極性質問を発生済みイベントとして扱わない。 */
static void dr_temporal(const Knowledge*k,const char*body,const DrFrame*f,const DrFrame*old,const char*answer,const char*q,char**out,size_t*n,size_t cap){
    DrWord v[DR_N];size_t m=dr_words(q,v,DR_N),a=0;
    while(a<m&&(dr_eq(v+a,"and")||dr_eq(v+a,"but")||dr_eq(v+a,"so")))a++;
    const char*rel=NULL;
    if(a+1==m&&(dr_eq(v+a,"then")||dr_eq(v+a,"afterward")||dr_eq(v+a,"afterwards")||dr_eq(v+a,"next")))rel="after";
    if(a+2==m&&dr_eq(v+a+1,"that")&&(dr_eq(v+a,"before")||dr_eq(v+a,"after")))rel=v[a].key;
    if(a+2==m&&dr_eq(v+a,"what")&&dr_eq(v+a+1,"next"))rel="after";
    if(!rel||!old->past||old->negative||old->aux==SIZE_MAX||old->sub_a==SIZE_MAX||old->pred==SIZE_MAX||old->pred>=old->n||!answer)return;
    if(old->polar&&dr_polar_answer(answer)!=1)return;
    if(!old->polar&&(!dr_body_text(body,answer)||!dr_no_object(old)))return;
    if(!dr_eq(old->w+old->aux,"did")&&!dr_be(old->w+old->aux))return;
    char *subject=dr_slice(old->w,old->sub_a,old->sub_z);
    if(!subject||!dr_answer_entity(body,subject)){free(subject);return;}
    ChatBuf b={0};bool ok=cb_fmt(&b,"What happened %s %s ",rel,subject);
    if(dr_be(old->w+old->aux)){
        if(ok)ok=cb_fmt(&b,"%s ",old->w[old->aux].key)&&dr_span(&b,old->w,old->pred,old->n);
    }else{
        LexVerbs vv={0};LexVerb verb={0};char*past=NULL;
        if(!lexical_verbs(k,old->w[old->pred].key,&vv)||vv.limited||!lexical_select(&vv,LX_BASE,NULL,&verb)||!verb.known||!lexical_realize(k,verb.lemma,LX_PAST,&past))ok=false;
        if(ok)ok=cb_add(&b,past);
        free(past);
        if(ok&&old->pred+1<old->n)ok=cb_add(&b," ")&&dr_span(&b,old->w,old->pred+1,old->n);
        if(ok&&dr_no_object(old)){if(!dr_answer_entity(body,answer))ok=false;else ok=cb_fmt(&b," %s",answer);}
        /* WH place/time coordinates need explicit completion, otherwise the
           event is underdetermined. */
        if(ok&&!old->polar&&!old->object_gap)ok=false;
    }
    dr_emit(out,n,cap,&b,q,ok);
    free(subject);(void)f;
}
static bool dr_cmpword(const DrWord*w){static const char*const v[]={"older","younger","taller","shorter","larger","smaller","bigger","heavier","lighter","longer","wider","closer","farther","faster","slower","more","less","better","worse","earlier","later","higher","lower","cheaper","richer","poorer","safer","harder","easier","stronger","weaker","hotter","colder","warmer","cooler","deeper","shallower","thicker","thinner","narrower",NULL};return dr_one(w,v);}
static void dr_comparison(const Knowledge*k,const char*body,const DrFrame*f,const DrEntity*e,size_t ne,const DrFrame*old,const char*q,char**out,size_t*n,size_t cap){
    size_t a=f->start;if(a>=f->n)return;
    const DrWord*explicit_aux=NULL;
    if(dr_aux(f->w+a)){if(!dr_be(f->w+a))return;explicit_aux=f->w+a;a++;}
    const DrWord*ref=NULL;
    if(a<f->n&&dr_pron(f->w+a)){ref=f->w+a;a++;}
    if(a+2>=f->n)return;
    size_t delimiter=a+1;
    if(dr_cmpword(f->w+a)){
        if(dr_eq(f->w+a,"more")||dr_eq(f->w+a,"less")){
            while(delimiter<f->n&&delimiter-a<4&&!dr_eq(f->w+delimiter,"than")&&
                  !dr_aux(f->w+delimiter)&&!dr_prep(f->w+delimiter)&&!dr_wh(f->w+delimiter))delimiter++;
        }
        if(delimiter>=f->n||!dr_eq(f->w+delimiter,"than"))return;
    }else if(dr_eq(f->w+a,"as")||dr_eq(f->w+a,"same")){
        while(delimiter<f->n&&delimiter-a<4&&!dr_eq(f->w+delimiter,"as")&&
              !dr_aux(f->w+delimiter)&&!dr_prep(f->w+delimiter)&&!dr_wh(f->w+delimiter))delimiter++;
        if(delimiter<=a+1||delimiter>=f->n||!dr_eq(f->w+delimiter,"as"))return;
    }else return;
    if(delimiter+1>=f->n||!dr_nominal(f->w,delimiter+1,f->n)||!dr_in_body(body,f->w,delimiter+1,f->n))return;
    unsigned best=0;for(size_t i=0;i<ne;i++)if(dr_ref_compatible(k,ref,e+i)&&e[i].rank>best)best=e[i].rank;
    for(size_t i=0;i<ne&&*n<cap;i++){
        if(!dr_ref_compatible(k,ref,e+i)||e[i].rank+7<best)continue;
        const char*be=explicit_aux?dr_agree(explicit_aux,dr_plural(e[i].s)):(old->past?(dr_plural(e[i].s)?"Were":"Was"):(dr_plural(e[i].s)?"Are":"Is"));
        ChatBuf b={0};dr_emit(out,n,cap,&b,q,cb_fmt(&b,"%s %s ",be,e[i].s)&&dr_span(&b,f->w,a,f->n));
    }
}
size_t reading_discourse_reformulations(const Knowledge*k,const char*body,const ReadIndex*index,const char*question,char**out,size_t cap){
    if(!k||!body||!index||index->limited||!question||!out||!cap)return 0;
    DrFrame f={0},old={0};if(!dr_frame(k,body,question,&f))return 0;
    bool have=dr_frame(k,body,index->recent_question,&old);
    const char*answer=have?dr_recent_answer(index):NULL;
    DrEntity ent[DR_E]={0};size_t ne=0,n=0;
    dr_entities(k,body,index,&old,answer,ent,&ne);
    dr_attribute(k,&f,&old,ent,ne,question,out,&n,cap);
    dr_class_fragment(&f,&old,ent,ne,question,out,&n,cap);
    if(have){
        dr_parallel(body,&f,&old,question,out,&n,cap);
        dr_polar_fragment(k,body,&f,&old,answer,ent,ne,question,out,&n,cap);
        dr_comparison(k,body,&f,ent,ne,&old,question,out,&n,cap);
        dr_temporal(k,body,&f,&old,answer,question,out,&n,cap);
    }
    dr_pronominal(k,&f,&old,answer,ent,ne,question,out,&n,cap);
    for(size_t j=0;j<ne;j++)free(ent[j].s);
    return n;
}
