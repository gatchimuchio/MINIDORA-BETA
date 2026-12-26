/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* Explicit relational propositions and locally asserted universal taxonomy.
 * The graph stores source spans, not independently generated conclusions.
 * No closed-world negation, guessed sense, or benchmark-specific knowledge. */
#define SG_WORDS 100
#define SG_FACTS 150
#define SG_KEY 180
#define SG_PATH 7
typedef struct {char s[80];const char*a,*z;bool cap;} SgWord;
typedef struct {SgWord w[SG_WORDS];size_t n;} SgTokens;
typedef enum {SG_NONE,SG_OWN,SG_MEMBER,SG_EMPLOY,SG_AUTHOR,SG_CREATE,SG_INVENT,SG_DESIGN,SG_FOUND,SG_BUILD,SG_COMPOSE,SG_DIRECT,SG_PRODUCE,SG_CITIZEN,SG_PART,SG_CONTAIN,SG_BIRTHPLACE,SG_BIRTHYEAR,SG_ABILITY,SG_CHILDREN,SG_HOME,SG_JOB,SG_MONEY,SG_CLASS,SG_ALL,SG_DISJOINT} SgRel;
typedef struct {char a[SG_KEY],b[SG_KEY];SgRel rel;int time;bool neg;const char*start,*end;} SgFact;
typedef struct {SgFact f[SG_FACTS];size_t n;bool limit;} SgGraph;
typedef struct {size_t n;const SgFact*f[SG_PATH];} SgProof;
typedef struct {SgProof yes,no;bool limited;size_t steps;} SgResult;
static bool sg_eq(const SgWord*w,const char*s){return !strcmp(w->s,s);}
static bool sg_in(const SgWord*w,const char*const*v){for(size_t i=0;v[i];i++)if(sg_eq(w,v[i]))return true;return false;}
#define SG_IS(w,...) sg_in((w),(const char*const[]){__VA_ARGS__,NULL})
static bool sg_char(unsigned char c){return isalnum(c)||c>=128||c=='\''||c=='-';}
static bool sg_tok(const char*a,const char*z,SgTokens*t){
    *t=(SgTokens){0};const char*p=a;
    while(p<z){while(p<z&&!sg_char((unsigned char)*p))p++;if(p==z)break;
        if(t->n==SG_WORDS)return false;
        SgWord*w=t->w+t->n++;w->a=p;w->cap=isupper((unsigned char)*p)!=0;size_t n=0;
        while(p<z&&sg_char((unsigned char)*p)){if(n+1==sizeof w->s)return false;w->s[n++]=(char)tolower((unsigned char)*p++);}w->s[n]=0;w->z=p;
    }return true;
}
static bool sg_sent(const char**p,const char**a,const char**z){
    while(**p&&isspace((unsigned char)**p))(*p)++;
    if(!**p)return false;
    *a=*p;while(**p){char c=**p;(*p)++;if(c=='.'||c=='!'||c=='?'||c=='\n')break;}
    *z=*p;return true;
}
static int sg_be(const SgWord*w){return SG_IS(w,"is","am","are","isn't","aren't")?2:SG_IS(w,"was","were","wasn't","weren't")?1:0;}
static int sg_do(const SgWord*w){return SG_IS(w,"does","do","doesn't","don't")?2:SG_IS(w,"did","didn't")?1:0;}
static int sg_can(const SgWord*w){return SG_IS(w,"can","can't","cannot")?2:SG_IS(w,"could","couldn't")?1:0;}
static int sg_time(const SgWord*w){return sg_be(w)?sg_be(w):sg_do(w)?sg_do(w):sg_can(w);}
static bool sg_neg(const SgWord*w){return SG_IS(w,"not","never","cannot")||strstr(w->s,"n't")!=NULL;}
static bool sg_pron(const SgWord*w){return SG_IS(w,"he","she","it","we","you","they","i","our","your","their","my","his","her","its","this","that","these","those","someone","something","anyone","anything","nobody","everyone");}
static bool sg_risky(const SgTokens*t,const char*a,const char*z,bool question){
    if((!question&&memchr(a,'?',(size_t)(z-a)))||memchr(a,'"', (size_t)(z-a))||memchr(a,';', (size_t)(z-a))||memchr(a,':',(size_t)(z-a)))return true;
    for(size_t i=0;i<t->n;i++)if(SG_IS(t->w+i,"if","unless","whether","or","nor","perhaps","maybe","possibly","probably","allegedly","apparently","would","may","might","should","said","says","say","thought","thinks","think","believe","believed","claimed","claims","asked","asks","wanted","hoped","wished","planned","expected","seems","seemed","pretended","appeared","supposedly","former","formerly","previously","later","now","currently","tomorrow","yesterday","then","fake","alleged","imaginary","only","some","several","many","most","few","except","although","because","when","while","who","which","but","and"))return true;
    return false;
}
static bool sg_key(const SgTokens*t,size_t a,size_t z,char out[SG_KEY],bool category){
    if(a>=z||z-a>12)return false;
    if(category&&SG_IS(t->w+a,"a","an","the"))a++;
    if(a==z||sg_pron(t->w+a))return false;
    size_t n=0;out[0]=0;
    for(size_t i=a;i<z;i++){
        if(sg_time(t->w+i)||sg_neg(t->w+i)||SG_IS(t->w+i,"of","to","in","on","at","from","with","without","by","for","as","than","into","all","every","any","no","each","such","very","really","more","less")||sg_pron(t->w+i))return false;
        if(i>a&&memchr(t->w[i-1].z,',',(size_t)(t->w[i].a-t->w[i-1].z)))return false;
        size_t len=strlen(t->w[i].s);if(n+len+2>=SG_KEY)return false;
        if(n)out[n++]=' ';
        memcpy(out+n,t->w[i].s,len);n+=len;
    }
    out[n]=0;
    if(category&&strchr(out,' '))return false;
    return n>0;
}
static bool sg_same(const char*a,const char*b){return !strcmp(a,b);}
static bool sg_cat(const char*a,const char*b){return sg_same(a,b)||lexical_noun_equal(a,b);}
static bool sg_lemma(const Knowledge*k,const SgWord*w,unsigned allowed,char out[80]){
    LexVerbs v={0};LexVerb one={0};if(!lexical_verbs(k,w->s,&v)||v.limited||!lexical_select(&v,allowed,NULL,&one))return false;strcpy(out,one.lemma);return true;
}
static int sg_verbtime(const Knowledge*k,const SgWord*w,char lemma[80]){
    LexVerbs v={0};if(!lexical_verbs(k,w->s,&v)||v.limited)return 0;
    if(sg_lemma(k,w,LX_PAST,lemma)&&!lexical_verb_known(k,w->s,LX_THIRD|LX_BASE))return 1;
    if(sg_lemma(k,w,LX_THIRD|LX_BASE,lemma)&&!lexical_verb_known(k,w->s,LX_PAST))return 2;
    return 0;
}
static bool sg_physical(const Knowledge*k,const char*s){
    const char*head=strrchr(s,' ');head=head?head+1:s;
    static const char*const common[]={"car","bike","bicycle","truck","bus","boat","ship","airplane","plane","house","home","building","room","cup","plate","book","bag","phone","computer","table","chair","watch","ring","clock","ball","pencil","pen","hat","coat","scarf","land","farm","property","apartment","key","box","dog","cat","horse","pet","animal",NULL};
    for(size_t i=0;common[i];i++)if(sg_cat(head,common[i]))return true;
    if(!k->lexicon)return false;
    LexClassResult r=LEX_UNOBSERVED;ChatBuf p={0};bool ok=lexicon_classify(k->lexicon,head,"artifact",&r,&p);free(p.s);return ok&&r==LEX_CONFIRMED;
}
static bool sg_group(const char*s){
    const char*h=strrchr(s,' ');h=h?h+1:s;
    return sg_cat(h,"club")||sg_cat(h,"team")||sg_cat(h,"committee")||sg_cat(h,"association")||sg_cat(h,"organization")||sg_cat(h,"party")||sg_cat(h,"society")||sg_cat(h,"union")||sg_cat(h,"group")||sg_cat(h,"band");
}
static bool sg_document(const char*s){
    const char*h=strrchr(s,' ');h=h?h+1:s;
    return sg_cat(h,"book")||sg_cat(h,"novel")||sg_cat(h,"poem")||sg_cat(h,"letter")||sg_cat(h,"article")||sg_cat(h,"story")||sg_cat(h,"essay")||sg_cat(h,"report")||sg_cat(h,"play")||sg_cat(h,"script");
}
static bool sg_role_object(SgRel r,const char*s){
    const char*h=strrchr(s,' ');h=h?h+1:s;
    if(r==SG_AUTHOR)return sg_document(s);
    if(r==SG_DIRECT)return sg_cat(h,"film")||sg_cat(h,"movie")||sg_cat(h,"play")||sg_cat(h,"show")||sg_cat(h,"production")||sg_cat(h,"episode")||sg_cat(h,"video")||sg_cat(h,"program");
    if(r==SG_COMPOSE)return sg_cat(h,"song")||sg_cat(h,"music")||sg_cat(h,"symphony")||sg_cat(h,"concerto")||sg_cat(h,"opera")||sg_cat(h,"melody")||sg_cat(h,"tune")||sg_cat(h,"score")||sg_cat(h,"piece");
    return true;
}
static bool sg_year(const SgWord*w){
    if(strlen(w->s)!=4)return false;
    for(size_t i=0;i<4;i++)if(!isdigit((unsigned char)w->s[i]))return false;
    long y=strtol(w->s,NULL,10);return y>=1000&&y<=2999;
}
static const struct{const char*role,*verb,*part;SgRel rel;} sg_roles[]={
 {"owner","own","owned",SG_OWN},{"member","join","",SG_MEMBER},
 {"employer","employ","employed",SG_EMPLOY},{"author","write","written",SG_AUTHOR},
 {"creator","create","created",SG_CREATE},{"inventor","invent","invented",SG_INVENT},
 {"designer","design","designed",SG_DESIGN},{"founder","found","founded",SG_FOUND},
 {"builder","build","built",SG_BUILD},{"composer","compose","composed",SG_COMPOSE},
 {"director","direct","directed",SG_DIRECT},{"producer","produce","produced",SG_PRODUCE},
 {"citizen","","",SG_CITIZEN},{"part","","",SG_PART}
};
static SgRel sg_role(const char*s){for(size_t i=0;i<sizeof sg_roles/sizeof sg_roles[0];i++)if(!strcmp(s,sg_roles[i].role))return sg_roles[i].rel;return SG_NONE;}
static SgRel sg_action(const char*s){for(size_t i=0;i<sizeof sg_roles/sizeof sg_roles[0];i++)if(*sg_roles[i].verb&&!strcmp(s,sg_roles[i].verb))return sg_roles[i].rel;return SG_NONE;}
static SgRel sg_participle(const char*s){for(size_t i=0;i<sizeof sg_roles/sizeof sg_roles[0];i++)if(*sg_roles[i].part&&!strcmp(s,sg_roles[i].part))return sg_roles[i].rel;return SG_NONE;}
static bool sg_set(SgFact*f,const char*a,const char*b,SgRel rel,int time,bool neg){
    if(!rel||!time||!a[0]||!b[0]||strlen(a)>=sizeof f->a||strlen(b)>=sizeof f->b)return false;
    strcpy(f->a,a);strcpy(f->b,b);f->rel=rel;f->time=time;f->neg=neg;return true;
}
static bool sg_unary(SgFact*f,const char*sub,const char*s,int time,bool neg){
    SgRel r=SG_NONE;
    if(!strcmp(s,"childless"))r=SG_CHILDREN;
    else if(!strcmp(s,"homeless"))r=SG_HOME;
    else if(!strcmp(s,"jobless")||!strcmp(s,"unemployed"))r=SG_JOB;
    else if(!strcmp(s,"penniless"))r=SG_MONEY;
    /* Lexical privation under negation needs context: not homeless often
     * indicates a home; not jobless does not necessarily mean employment
     * in a binary distinction. Retain only affirmative privation. */
    if(!r||neg)return false;
    return sg_set(f,sub,"*",r,time,true);
}
static bool sg_have(SgFact*f,const char*sub,const SgTokens*t,size_t p,int time,bool neg){
    if(p>=t->n)return false;
    if(SG_IS(t->w+p,"no")){if(neg)return false;neg=true;p++;}
    if(p<t->n&&SG_IS(t->w+p,"a","an","any"))p++;
    if(p+1!=t->n)return false;
    SgRel r=SG_NONE;
    if(SG_IS(t->w+p,"child","children","kids"))r=SG_CHILDREN;
    else if(sg_eq(t->w+p,"home"))r=SG_HOME;
    else if(SG_IS(t->w+p,"job","employment"))r=SG_JOB;
    else if(sg_eq(t->w+p,"money"))r=SG_MONEY;
    return r&&sg_set(f,sub,"*",r,time,neg);
}
static bool sg_vphrase(const Knowledge*k,const SgTokens*t,size_t p,char out[SG_KEY]){
    if(p>=t->n||!lexical_verb_known(k,t->w[p].s,LX_BASE))return false;
    size_t n=0;out[0]=0;
    for(size_t i=p;i<t->n;i++){
        if(sg_neg(t->w+i)||sg_time(t->w+i)||sg_pron(t->w+i)||SG_IS(t->w+i,"any","every","all","sometimes","always","never","very"))return false;
        size_t z=strlen(t->w[i].s);if(n+z+2>=SG_KEY)return false;
        if(n)out[n++]=' ';
        memcpy(out+n,t->w[i].s,z);n+=z;
    }out[n]=0;return n>0;
}
static bool sg_genitive(const SgWord*w,char name[SG_KEY]){
    size_t n=strlen(w->s);
    if(!w->cap||n<=2||strcmp(w->s+n-2,"'s"))return false;
    memcpy(name,w->s,n-2);name[n-2]=0;return true;
}
static bool sg_possessive_relation(const SgTokens*t,size_t a,size_t z,size_t p,int time,bool neg,SgFact*f){
    char owner[SG_KEY],subject[SG_KEY];SgRel rel=SG_NONE;
    /* "X is Y's owner/author/employer/member"; possessive relation is
     * normalized to the same participant ordering as "... of Y". */
    if(p+2==t->n&&sg_genitive(t->w+p,owner)&&sg_key(t,a,z,subject,false)){
        const char*r=t->w[p+1].s;
        if(!strcmp(r,"employee"))return sg_set(f,owner,subject,SG_EMPLOY,time,neg);
        rel=sg_role(r);if(rel)return sg_set(f,subject,owner,rel,time,neg);
    }
    /* "Y's employer is X", "Y's owner is X". */
    if(a+2==z&&sg_genitive(t->w+a,owner)&&sg_key(t,p,t->n,subject,false)){
        const char*r=t->w[a+1].s;
        if(!strcmp(r,"employee"))return sg_set(f,owner,subject,SG_EMPLOY,time,neg);
        rel=sg_role(r);if(rel)return sg_set(f,subject,owner,rel,time,neg);
        if(!strcmp(r,"birthplace"))return sg_set(f,owner,subject,SG_BIRTHPLACE,3,neg);
        if(!strcmp(r,"birth-year"))return sg_set(f,owner,subject,SG_BIRTHYEAR,3,neg);
    }
    if(a+3==z&&sg_genitive(t->w+a,owner)&&sg_eq(t->w+a+1,"birth")&&sg_eq(t->w+a+2,"year")&&p+1==t->n&&sg_year(t->w+p))return sg_set(f,owner,t->w[p].s,SG_BIRTHYEAR,3,neg);
    return false;
}
static bool sg_cop_clause(const Knowledge*k,const SgTokens*t,size_t a,size_t z,size_t p,int time,bool base_neg,SgFact*f){
    char sub[SG_KEY],obj[SG_KEY],action[SG_KEY];if(!sg_key(t,a,z,sub,false)||p>=t->n)return false;
    bool neg=base_neg;if(sg_neg(t->w+p)){if(neg)return false;neg=true;p++;}if(p>=t->n)return false;
    if(sg_possessive_relation(t,a,z,p,time,neg,f))return true;
    if(p+1==t->n&&sg_unary(f,sub,t->w[p].s,time,neg))return true;
    if(p+2<t->n&&SG_IS(t->w+p,"able","unable")&&sg_eq(t->w+p+1,"to")){
        if(neg&&sg_eq(t->w+p,"unable"))return false;
        return sg_vphrase(k,t,p+2,action)&&sg_set(f,sub,action,SG_ABILITY,time,neg||sg_eq(t->w+p,"unable"));
    }
    if(p+2<t->n&&SG_IS(t->w+p,"capable","incapable")&&sg_eq(t->w+p+1,"of")){
        if(p+3!=t->n||(neg&&sg_eq(t->w+p,"incapable")))return false;
        if(!sg_lemma(k,t->w+p+2,LX_ING,action))return false;
        return sg_set(f,sub,action,SG_ABILITY,time,neg||sg_eq(t->w+p,"incapable"));
    }
    if(p+2<t->n&&sg_eq(t->w+p,"born")&&SG_IS(t->w+p+1,"in","on","at")){
        if(p+3==t->n&&sg_year(t->w+p+2))return sg_set(f,sub,t->w[p+2].s,SG_BIRTHYEAR,3,neg);
        if(p+2<t->n&&t->w[p+2].cap&&p+3>=t->n&&!sg_year(t->w+p+2)&&!SG_IS(t->w+p+2,"january","february","march","april","may","june","july","august","september","october","november","december","monday","tuesday","wednesday","thursday","friday","saturday","sunday"))return sg_key(t,p+2,t->n,obj,false)&&sg_set(f,sub,obj,SG_BIRTHPLACE,3,neg);
        return false;
    }
    SgRel pr=sg_participle(t->w[p].s);
    if(pr&&p+2<t->n&&sg_eq(t->w+p+1,"by")&&sg_key(t,p+2,t->n,obj,false)){
        if(!sg_role_object(pr,sub))return false;
        return sg_set(f,obj,sub,pr,time,neg);
    }
    if(p+2<t->n&&sg_eq(t->w+p,"contained")&&sg_eq(t->w+p+1,"in")&&sg_key(t,p+2,t->n,obj,false))return sg_set(f,sub,obj,SG_CONTAIN,time,neg);
    if(SG_IS(t->w+p,"a","an","the"))p++;
    if(p+2<t->n&&SG_IS(t->w+p+1,"of","in")){
        SgRel r=sg_role(t->w[p].s);
        if(r&&sg_key(t,p+2,t->n,obj,false)&&sg_role_object(r,obj))return sg_set(f,sub,obj,r,time,neg);
        if(sg_eq(t->w+p,"employee")&&sg_key(t,p+2,t->n,obj,false))return sg_set(f,obj,sub,SG_EMPLOY,time,neg);
        if(sg_eq(t->w+p,"property")&&sg_key(t,p+2,t->n,obj,false))return sg_set(f,obj,sub,SG_OWN,time,neg);
    }
    if(p+1==t->n&&sg_key(t,p,t->n,obj,true)&&!t->w[p].cap&&k->lexicon){
        /* Require an explicitly class-marking article. Bare adjectives
         * are not treated as taxonomy membership. */
        if(p==0||!SG_IS(t->w+p-1,"a","an"))return false;
        LexSenses s={0};if(lexicon_nominal_senses(k->lexicon,obj,LEX_EN,&s)&&s.n&&!s.limited)return sg_set(f,sub,obj,SG_CLASS,time,neg);
    }
    return false;
}
static bool sg_act_clause(const Knowledge*k,const SgTokens*t,size_t a,size_t z,size_t p,int time,bool neg,unsigned form,SgFact*f){
    char sub[SG_KEY],obj[SG_KEY],lemma[80];if(!sg_key(t,a,z,sub,false)||p>=t->n)return false;
    if(sg_neg(t->w+p)){if(neg)return false;neg=true;p++;}if(p>=t->n)return false;
    if(!sg_lemma(k,t->w+p,form,lemma))return false;
    if(!strcmp(lemma,"have"))return sg_have(f,sub,t,p+1,time,neg);
    if(!strcmp(lemma,"belong")&&p+2<t->n&&sg_eq(t->w+p+1,"to")&&sg_key(t,p+2,t->n,obj,false)){
        if(sg_group(obj))return sg_set(f,sub,obj,SG_MEMBER,time,neg);
        if(sg_physical(k,sub))return sg_set(f,obj,sub,SG_OWN,time,neg);
        return false;
    }
    if(!strcmp(lemma,"contain")&&sg_key(t,p+1,t->n,obj,false))return sg_set(f,obj,sub,SG_CONTAIN,time,neg);
    if(!strcmp(lemma,"know")&&p+3<t->n&&sg_eq(t->w+p+1,"how")&&sg_eq(t->w+p+2,"to")&&!neg&&sg_vphrase(k,t,p+3,obj))return sg_set(f,sub,obj,SG_ABILITY,time,false);
    SgRel r=sg_action(lemma);
    if(r&&sg_key(t,p+1,t->n,obj,false)){
        if(r==SG_MEMBER&&(form==LX_BASE||neg||time!=1||!sg_group(obj)))return false; /* joining event proves membership only at that event */
        if(!sg_role_object(r,obj))return false;
        return sg_set(f,sub,obj,r,time,neg);
    }
    return false;
}
static bool sg_quantifier(const Knowledge*k,const SgTokens*t,SgFact*f){
    if(t->n<4||!SG_IS(t->w,"all","every","no"))return false;
    char a[SG_KEY],b[SG_KEY];size_t v=2;
    if(!sg_be(t->w+v)||!sg_key(t,1,v,a,true))return false;
    size_t p=v+1;if(p<t->n&&SG_IS(t->w+p,"a","an"))p++;
    if(p+1!=t->n||!sg_key(t,p,t->n,b,true)||!k->lexicon)return false;
    LexSenses x={0},y={0};if(!lexicon_nominal_senses(k->lexicon,a,LEX_EN,&x)||!lexicon_nominal_senses(k->lexicon,b,LEX_EN,&y)||!x.n||!y.n||x.limited||y.limited)return false;
    return sg_set(f,a,b,sg_eq(t->w,"no")?SG_DISJOINT:SG_ALL,sg_be(t->w+v),false);
}
static bool sg_parse(const Knowledge*k,const SgTokens*t,bool question,SgFact*f){
    if(t->n<3)return false;
    if(!question&&sg_quantifier(k,t,f))return true;
    if(question){
        int time=sg_time(t->w);if(!time)return false;
        bool neg=sg_neg(t->w);
        for(size_t p=2;p<t->n&&p<12;p++){
            size_t z=p;bool n=neg;
            if(z>1&&sg_neg(t->w+z-1)){if(n)continue;n=true;z--;}
            if(sg_be(t->w)&&sg_cop_clause(k,t,1,z,p,time,n,f))return true;
            if(sg_do(t->w)&&sg_act_clause(k,t,1,z,p,time,n,LX_BASE,f))return true;
            if(sg_can(t->w)){
                char a[SG_KEY],b[SG_KEY];size_t v=p;
                if(sg_neg(t->w+v)){if(n)continue;n=true;v++;}
                if(sg_key(t,1,z,a,false)&&sg_vphrase(k,t,v,b))return sg_set(f,a,b,SG_ABILITY,time,n);
            }
        }
        return false;
    }
    for(size_t p=1;p+1<t->n&&p<12;p++){
        char sub[SG_KEY],lemma[80];if(!sg_key(t,0,p,sub,false))continue;
        if(sg_be(t->w+p))return sg_cop_clause(k,t,0,p,p+1,sg_be(t->w+p),sg_neg(t->w+p),f);
        if(sg_do(t->w+p))return sg_act_clause(k,t,0,p,p+1,sg_do(t->w+p),sg_neg(t->w+p),LX_BASE,f);
        if(sg_can(t->w+p)){
            size_t v=p+1;bool n=sg_neg(t->w+p);if(v<t->n&&sg_neg(t->w+v)){if(n)return false;n=true;v++;}
            char b[SG_KEY];return sg_vphrase(k,t,v,b)&&sg_set(f,sub,b,SG_ABILITY,sg_can(t->w+p),n);
        }
        int time=sg_verbtime(k,t->w+p,lemma);
        if(time){if(sg_act_clause(k,t,0,p,p,time,false,time==1?LX_PAST:LX_BASE|LX_THIRD,f))return true;}
    }
    return false;
}
static bool sg_compatible(const SgFact*a,const SgFact*b){return a->time==b->time;}
static bool sg_match(const SgFact*a,const SgFact*b){
    return a->rel==b->rel&&sg_compatible(a,b)&&sg_same(a->a,b->a)&&(a->rel==SG_CLASS?sg_cat(a->b,b->b):sg_same(a->b,b->b));
}
static void sg_note(SgResult*r,const SgProof*p,bool yes){
    SgProof*dest=yes?&r->yes:&r->no;if(!dest->n||p->n<dest->n)*dest=*p;
}
static void sg_walk(const SgGraph*g,const SgFact*q,const char*node,bool tax,SgProof*p,SgResult*r){
    if(r->limited||p->n>=SG_PATH||++r->steps>4096){r->limited=true;return;}
    for(size_t i=0;i<g->n;i++){
        const SgFact*f=g->f+i;
        if(!sg_compatible(f,q))continue;
        bool seen=false;for(size_t j=0;j<p->n;j++)if(p->f[j]==f)seen=true;if(seen)continue;
        if(tax){
            if(p->n==0){
                if(f->rel!=SG_CLASS||!sg_same(f->a,node)||f->neg)continue;
            }else if(f->rel==SG_DISJOINT){
                if((sg_cat(f->a,node)&&sg_cat(f->b,q->b))||(sg_cat(f->b,node)&&sg_cat(f->a,q->b))){p->f[p->n++]=f;sg_note(r,p,q->neg);p->n--;}
                continue;
            }else if(f->rel!=SG_ALL||!sg_cat(f->a,node))continue;
        }else{
            /* Part/containment composition only for positive present-state
             * links. Past links can describe different snapshots. */
            if(q->time!=2||f->rel!=q->rel||f->neg||!sg_same(f->a,node))continue;
        }
        p->f[p->n++]=f;
        if((tax?sg_cat(f->b,q->b):sg_same(f->b,q->b)))sg_note(r,p,!q->neg);
        else sg_walk(g,q,f->b,tax,p,r);
        p->n--;
    }
}
bool reading_polar_semantic_graph(const Knowledge*k,const char*body,const char*q,Evidence*out,bool*polar){
    *polar=false;if(!body||!q||out->n)return true;
    SgTokens qt;SgFact query={0};
    if(!sg_tok(q,q+strlen(q),&qt)||sg_risky(&qt,q,q+strlen(q),true)||!sg_parse(k,&qt,true,&query))return true;
    SgGraph g={0};const char*p=body,*a,*z;
    while(sg_sent(&p,&a,&z)){
        SgTokens st;SgFact f={0};
        if(!sg_tok(a,z,&st)||sg_risky(&st,a,z,false)||!sg_parse(k,&st,false,&f))continue;
        if(g.n==SG_FACTS){g.limit=true;break;}f.start=a;f.end=z;g.f[g.n++]=f;
    }
    if(g.limit)return true;
    SgResult r={0};
    for(size_t i=0;i<g.n;i++)if(sg_match(g.f+i,&query)){SgProof proof={1,{g.f+i}};sg_note(&r,&proof,g.f[i].neg==query.neg);}
    if(query.rel==SG_CLASS||query.rel==SG_PART||query.rel==SG_CONTAIN){SgProof path={0};sg_walk(&g,&query,query.a,query.rel==SG_CLASS,&path,&r);}
    if(r.limited||((r.yes.n>0)==(r.no.n>0)))return true;
    SgProof*proof=r.yes.n?&r.yes:&r.no;
    for(size_t i=0;i<proof->n;i++){const SgFact*f=proof->f[i];char*s=chat_slice(f->start,(size_t)(f->end-f->start));if(!s)return false;bool ok=evidence_add(out,r.yes.n?"一致":"反証","提示資料（明示関係の意味正規化・命題連鎖）",s,"reading-polar-semantic-graph-v1");free(s);if(!ok)return false;}
    *polar=true;return true;
}
