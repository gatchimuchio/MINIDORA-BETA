/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* Source-local referent and state continuity. Identity/movement/transfer
 * constraints produce evidence coordinates; this module does not decide.
 * Only explicit chronology, classifications and transfer effects are used. */
#define SC_N 128u
#define SC_W 80u
#define SC_E 160u
#define SC_NONE SIZE_MAX
typedef struct{const char*a,*z;} ScSpan;
typedef struct{ScSpan s;char k[72];bool upper;} ScWord;
typedef struct{ScWord w[SC_W];size_t n;} ScText;
typedef struct{ScSpan text,proof;char key[240];bool human,animate,plural,proper;} ScEntity;
typedef enum{SC_ACTION,SC_AT,SC_HOLD,SC_OWN,SC_NAME,SC_DESC,SC_CLASS} ScKind;
typedef struct{
    size_t sub,obj,to,from,loc;char verb[80];ScKind kind;ScSpan proof,clause,action;
    bool linked,now,present,continued;
} ScFact;
typedef struct{
    ScEntity ent[SC_E];size_t ne;ScFact f[SC_N];size_t nf,prev;
    bool before[SC_N][SC_N],bad;
} ScGraph;
typedef enum{SQ_SUB,SQ_OBJ,SQ_TO,SQ_FROM,SQ_LOC,SQ_POLAR,SQ_OWN,SQ_HOLD,SQ_NAME,SQ_DESC,SQ_ACTION} ScRole;
typedef struct{ScRole role;size_t sub,obj,to,from,loc;char verb[80];bool current,after,before,when,atend,typed;ScSpan filter,anchor; } ScQuery;
static bool sc_empty(ScSpan x){return !x.a||!x.z||x.a>=x.z;}
static ScSpan sc_union(ScSpan a,ScSpan b){if(sc_empty(a))return b;if(sc_empty(b))return a;return(ScSpan){a.a<b.a?a.a:b.a,a.z>b.z?a.z:b.z};}
static bool sc_eq(const ScWord*w,const char*s){return !strcmp(w->k,s);}
static bool sc_in(const ScWord*w,const char*const*v){for(size_t i=0;v[i];i++)if(sc_eq(w,v[i]))return true;return false;}
#define SC_IS(w,...) sc_in(w,(const char*const[]){__VA_ARGS__,NULL})
static bool sc_vin(const char*s,const char*const*v){for(size_t i=0;v[i];i++)if(!strcmp(s,v[i]))return true;return false;}
#define SC_V(s,...) sc_vin(s,(const char*const[]){__VA_ARGS__,NULL})
static bool sc_char(unsigned char c){return isalnum(c)||c>=128||c=='\''||c=='-';}
static ScText sc_text(ScSpan x){
    ScText t={0};if(sc_empty(x))return t;
    const char*p=x.a;while(p<x.z&&t.n<SC_W){while(p<x.z&&!sc_char((unsigned char)*p))p++;if(p>=x.z)break;
        ScWord*w=t.w+t.n++;w->s.a=p;w->upper=isupper((unsigned char)*p)!=0;size_t n=0;
        while(p<x.z&&sc_char((unsigned char)*p)){if(n+1<sizeof w->k)w->k[n++]=(char)tolower((unsigned char)*p);p++;}
        w->k[n]=0;w->s.z=p;
    }return t;
}
static ScSpan sc_part(const ScText*t,size_t a,size_t z){return a<z&&z<=t->n?(ScSpan){t->w[a].s.a,t->w[z-1].s.z}:(ScSpan){0};}
static bool sc_det(const ScWord*w){return SC_IS(w,"a","an","the","some","this","that","these","those");}
static bool sc_indef(const ScWord*w){return SC_IS(w,"a","an","some");}
static bool sc_personref(const ScWord*w){return SC_IS(w,"he","him","his","she","her","hers");}
static bool sc_thingref(const ScWord*w){return SC_IS(w,"it","its","this","that");}
static bool sc_pluralref(const ScWord*w){return SC_IS(w,"they","them","their","these","those");}
static bool sc_pron(const ScWord*w){return sc_personref(w)||sc_thingref(w)||sc_pluralref(w)||SC_IS(w,"i","me","we","us","you");}
static bool sc_be(const ScWord*w){return SC_IS(w,"is","are","was","were","am","be");}
static bool sc_do(const ScWord*w){return SC_IS(w,"did","does","do");}
static bool sc_prep(const ScWord*w){return SC_IS(w,"in","at","on","inside","outside","under","over","near","beside","to","into","from","with","by","for","after","before","of","during","through","as");}
static bool sc_placeprep(const ScWord*w){return SC_IS(w,"in","at","on","inside","outside","under","over","near","beside");}
static bool sc_then(const ScWord*w){return SC_IS(w,"then","next","later","afterward","afterwards","subsequently","finally","thereafter");}
static bool sc_now(const ScWord*w){return SC_IS(w,"now","currently","presently");}
static bool sc_risk(const ScWord*w){return SC_IS(w,"not","never","no","if","unless","whether","might","may","could","would","perhaps","possibly","probably","seems","seemed","allegedly","said","thought","believed","claimed","wanted","hoped","planned","supposed","or","although")||strstr(w->k,"n't");}
static bool sc_nominal(ScText*t,size_t a,size_t z){
    if(a>=z||z-a>=14||sc_det(t->w+z-1))return false;
    for(size_t j=a;j<z;j++)if(sc_be(t->w+j)||sc_do(t->w+j)||SC_IS(t->w+j,"and","but","who","when","where","what","which","how","because")||(sc_prep(t->w+j)&&!sc_eq(t->w+j,"of")))return false;
    return true;
}
static bool sc_key(ScSpan s,char out[240]){
    ScText t=sc_text(s);size_t a=0,n=0;while(a<t.n&&sc_det(t.w+a))a++;
    if(!sc_nominal(&t,a,t.n))return false;
    for(size_t j=a;j<t.n;j++){size_t m=strlen(t.w[j].k);if(n+m+2>=240)return false;if(j>a)out[n++]=' ';memcpy(out+n,t.w[j].k,m);n+=m;}out[n]=0;return n>0;
}
static bool sc_verb(const Knowledge*k,const ScWord*w,unsigned forms,char lemma[80]){
    if(w->upper||sc_prep(w)||sc_then(w)||sc_now(w)||sc_pron(w)||sc_det(w))return false;
    LexVerbs set={0};LexVerb v={0};
    if(!lexical_verbs(k,w->k,&set)||set.limited||!lexical_select(&set,forms,NULL,&v)||!v.known)return false;
    snprintf(lemma,80,"%s",v.lemma);return true;
}
static ScFact sc_fact(void){ScFact f={0};f.sub=f.obj=f.to=f.from=f.loc=SC_NONE;return f;}
static bool sc_has(size_t i){return i!=SC_NONE;}
static bool sc_humanrole(const ScEntity*e,const ScWord*w){
    if(sc_personref(w))return e->human||e->animate||e->proper;
    if(sc_thingref(w))return !e->human&&!e->plural;
    if(sc_pluralref(w))return e->plural;
    return false;
}
static size_t sc_find(const ScGraph*g,ScSpan text){
    char key[240];if(!sc_key(text,key))return SC_NONE;
    size_t r=SC_NONE;for(size_t j=0;j<g->ne;j++)if(!strcmp(g->ent[j].key,key)){if(sc_has(r))return SC_NONE;r=j;}return r;
}
static bool sc_motion(const char*v);
static bool sc_put(const char*v);
static bool sc_give(const char*v);
static bool sc_get(const char*v);
static size_t sc_ref(const ScGraph*g,const ScWord*w,size_t exclude,ScSpan*proof){
    if(!sc_has(g->prev))return SC_NONE;
    const ScFact*f=g->f+g->prev;
    size_t r=SC_NONE,roles[]={f->sub,f->obj,f->to,f->from};
    if(sc_motion(f->verb)||sc_put(f->verb)){roles[2]=SC_NONE;roles[3]=SC_NONE;}
    if(f->kind==SC_AT){roles[2]=SC_NONE;roles[3]=SC_NONE;}
    if(sc_eq(w,"there")){size_t dest=(sc_motion(f->verb)||sc_put(f->verb))?f->to:SC_NONE;
        if(sc_has(f->loc)&&sc_has(dest)&&f->loc!=dest)return SC_NONE;
        r=sc_has(f->loc)?f->loc:dest;
    }else for(size_t j=0;j<4;j++){
        size_t a=roles[j];if(!sc_has(a)||a==exclude||!sc_humanrole(g->ent+a,w))continue;
        if(sc_has(r)&&r!=a)return SC_NONE;
        r=a;
    }
    if(sc_has(r)&&proof)*proof=sc_union(*proof,f->proof);
    return r;
}
static size_t sc_entity(const Knowledge*k,ScGraph*g,ScSpan s,ScSpan proof,bool force_human){
    ScText t=sc_text(s);if(!t.n||!sc_nominal(&t,0,t.n))return SC_NONE;
    if(t.n==1&&(sc_pron(t.w)||sc_eq(t.w,"there")))return SC_NONE;
    char key[240];if(!sc_key(s,key))return SC_NONE;
    if(!sc_indef(t.w)){
        size_t count=0,r=SC_NONE;for(size_t i=0;i<g->ne;i++)if(!strcmp(g->ent[i].key,key)){r=i;count++;}
        if(count>1)return SC_NONE;
        if(count==1){if(force_human&&g->ent[r].proper)g->ent[r].human=true;return r;}
    }
    if(g->ne>=SC_E){g->bad=true;return SC_NONE;}
    ScEntity*e=g->ent+g->ne;memset(e,0,sizeof *e);e->text=s;e->proof=proof;snprintf(e->key,sizeof e->key,"%s",key);
    size_t a=0;while(a<t.n&&sc_det(t.w+a))a++;
    e->proper=a==0&&t.w[a].upper;
    e->plural=!e->proper&&lexical_nominal_plural(t.w[t.n-1].k);
    e->human=force_human&&e->proper;LexSenses ls={0};LexClassResult cl=LEX_UNOBSERVED;
    if(k->lexicon){
        if(lexicon_classify(k->lexicon,t.w[t.n-1].k,"person",&cl,NULL)&&cl==LEX_CONFIRMED)e->human=true;
        if(lexicon_narrow(k->lexicon,t.w[t.n-1].k,"person",&ls)&&ls.n)e->animate=true;
        ls=(LexSenses){0};if(lexicon_narrow(k->lexicon,t.w[t.n-1].k,"animal",&ls)&&ls.n)e->animate=true;
    }
    return g->ne++;
}
static size_t sc_resolve(const Knowledge*k,ScGraph*g,ScSpan s,size_t exclude,ScSpan*proof,bool human){
    ScText t=sc_text(s);if(t.n==1&&(sc_pron(t.w)||sc_eq(t.w,"there")))return sc_ref(g,t.w,exclude,proof);
    return sc_entity(k,g,s,*proof,human);
}
static bool sc_motion(const char*v){return SC_V(v,"go","come","travel","move","arrive","return","walk","drive","ride","fly","sail","reach","enter","head","run","visit","journey");}
static bool sc_put(const char*v){return SC_V(v,"put","place","store","keep","carry","take","bring","move","transport","send");}
static bool sc_give(const char*v){return SC_V(v,"give","sell","hand","lend","pass","grant","offer","deliver","send","transfer");}
static bool sc_get(const char*v){return SC_V(v,"buy","purchase","receive","borrow","take","collect","accept","obtain","get","acquire");}
static bool sc_stay(const char*v){return SC_V(v,"stay","remain","live","reside","sit","stand","wait","dwell");}
static bool sc_poss(const char*v){return SC_V(v,"have","own","hold","possess","keep");}
static size_t sc_np_end(const ScText*t,size_t a){size_t z=a;while(z<t->n&&z-a<13&&!sc_prep(t->w+z)&&!sc_then(t->w+z)&&!sc_now(t->w+z)&&!SC_IS(t->w+z,"there","and","but","because","still"))z++;return z;}
/* Source clauses: retain named roles; don't use quoted, qualified, passive
 * or unresolved clauses as positive action assertions. */
static bool sc_parse(const Knowledge*k,ScGraph*g,ScSpan s,ScFact*f){
    *f=sc_fact();f->clause=f->proof=s;ScText t=sc_text(s);if(t.n<2||t.n>=SC_W)return false;
    for(const char*p=s.a;p<s.z;p++)if(*p=='"'||((unsigned char)*p==0xe2&&p+2<s.z&&((unsigned char)p[1]==0x80)&&((unsigned char)p[2]==0x9c||(unsigned char)p[2]==0x9d)))return false;
    for(size_t j=0;j<t.n;j++)if(sc_risk(t.w+j)&&!(t.w[j].upper&&sc_eq(t.w+j,"may")))return false;
    size_t a=0;
    while(a<t.n&&(sc_then(t.w+a)||sc_now(t.w+a)||SC_IS(t.w+a,"and","but"))){if(sc_then(t.w+a))f->linked=true;if(sc_now(t.w+a)){f->now=true;f->linked=true;}a++;}
    if(a+1>=t.n)return false;
    size_t v=SC_NONE;bool cop=false;
    for(size_t j=a+1;j<t.n&&j-a<12;j++){
        if(sc_be(t.w+j)){v=j;cop=true;strcpy(f->verb,"be");f->present=SC_IS(t.w+j,"is","are","am");break;}
        if(j>a+1&&sc_det(t.w+j-1))continue;
        if(sc_verb(k,t.w+j,LX_THIRD|LX_PAST,f->verb)){v=j;f->present=lexical_verb_known(k,t.w[j].k,LX_THIRD)&&!lexical_verb_known(k,t.w[j].k,LX_PAST);break;}
    }
    if(!sc_has(v)||!sc_nominal(&t,a,v))return false;
    bool introduced_person=false;
    if(!cop&&(sc_give(f->verb)||sc_get(f->verb)||SC_V(f->verb,"find","read","eat","write","speak","tell","meet","talk","work","think","cook","study","drive","purchase")))introduced_person=true;/* animate transaction actor */
    f->sub=sc_resolve(k,g,sc_part(&t,a,v),SC_NONE,&f->proof,introduced_person);
    if(!sc_has(f->sub))return false;
    f->action=sc_part(&t,v,t.n);
    size_t j=v+1;while(j<t.n&&(sc_then(t.w+j)||sc_now(t.w+j)||sc_eq(t.w+j,"still"))){if(sc_then(t.w+j))f->linked=true;if(sc_now(t.w+j)){f->now=true;f->linked=true;}if(sc_eq(t.w+j,"still"))f->continued=true;j++;}
    if(j>=t.n)return !cop;
    if(cop){
        if(sc_placeprep(t.w+j)||sc_eq(t.w+j,"there")){
            size_t z=sc_eq(t.w+j,"there")?j+1:sc_np_end(&t,j+1);
            size_t l=sc_eq(t.w+j,"there")?j:j+1;f->loc=sc_resolve(k,g,sc_part(&t,l,z),SC_NONE,&f->proof,false);f->kind=SC_AT;
            return sc_has(f->loc)&&z==t.n;
        }
        if(sc_eq(t.w+j,"called")||sc_eq(t.w+j,"named")){j++;f->kind=SC_NAME;}
        else if(sc_indef(t.w+j))f->kind=SC_CLASS;
        else f->kind=SC_DESC;
        if(j>=t.n||!sc_nominal(&t,j,t.n))return false;
        if(sc_verb(k,t.w+j,LX_PART|LX_ING,(char[80]){0})&&f->kind==SC_DESC)return false; /* passive/progressive */
        f->obj=sc_resolve(k,g,sc_part(&t,j,t.n),f->sub,&f->proof,false);
        return sc_has(f->obj);
    }
    if(sc_eq(t.w+j,"there")){
        f->loc=sc_ref(g,t.w+j,SC_NONE,&f->proof);j++;
        if(!sc_has(f->loc))return false;
    }else if(!sc_prep(t.w+j)){
        size_t z=sc_np_end(&t,j);if(z<=j)return false;
        f->obj=sc_resolve(k,g,sc_part(&t,j,z),f->sub,&f->proof,false);if(!sc_has(f->obj))return false;
        j=z;
    }
    while(j<t.n){
        if(sc_eq(t.w+j,"there")){if(sc_has(f->loc))return false;f->loc=sc_ref(g,t.w+j,SC_NONE,&f->proof);if(!sc_has(f->loc))return false;j++;continue;}
        if(sc_then(t.w+j)||sc_now(t.w+j)){if(sc_then(t.w+j))f->linked=true;if(sc_now(t.w+j)){f->now=true;f->linked=true;}j++;continue;}
        if(!sc_prep(t.w+j))return false;
        size_t z=sc_np_end(&t,j+1);if(z<=j+1)return false;
        if(SC_IS(t.w+j,"to","into")&&!sc_has(f->to))f->to=sc_resolve(k,g,sc_part(&t,j+1,z),f->sub,&f->proof,sc_give(f->verb)&&!sc_put(f->verb));
        else if(sc_eq(t.w+j,"from")&&!sc_has(f->from))f->from=sc_resolve(k,g,sc_part(&t,j+1,z),f->sub,&f->proof,sc_get(f->verb));
        else if(sc_placeprep(t.w+j)&&!sc_has(f->loc))f->loc=sc_resolve(k,g,sc_part(&t,j+1,z),SC_NONE,&f->proof,false);
        else return false;
        if((SC_IS(t.w+j,"to","into")&&!sc_has(f->to))||(sc_eq(t.w+j,"from")&&!sc_has(f->from))||(sc_placeprep(t.w+j)&&!sc_has(f->loc)))return false;
        j=z;
    }
    if(sc_poss(f->verb)&&sc_has(f->obj))f->kind=!strcmp(f->verb,"own")?SC_OWN:SC_HOLD;
    return true;
}
static bool sc_sentence(const char**pp,ScSpan*s){
    const char*p=*pp;while(*p&&isspace((unsigned char)*p))p++;if(!*p)return false;
    const char*z=p;while(*z&&*z!='!'&&*z!='?'&&*z!='\n'&&*z!=';'&&(*z!='.'||(z>p&&isdigit((unsigned char)z[-1])&&isdigit((unsigned char)z[1]))))z++;
    *s=(ScSpan){p,z};*pp=*z?z+1:z;return true;
}
static void sc_build(const Knowledge*k,const char*body,ScGraph*g){
    g->prev=SC_NONE;const char*p=body;ScSpan s;
    while(sc_sentence(&p,&s)&&!g->bad){
        if(sc_empty(s)||s.z-s.a>1800){g->prev=SC_NONE;continue;}
        ScFact f=sc_fact();size_t old_n=g->ne;if(!sc_parse(k,g,s,&f)){g->ne=old_n;g->prev=SC_NONE;continue;}
        if(g->nf>=SC_N){g->bad=true;break;}
        size_t x=g->nf++;g->f[x]=f;
        if(f.linked&&sc_has(g->prev)){
            g->before[g->prev][x]=true;
            for(size_t j=0;j<x;j++)if(g->before[j][g->prev])g->before[j][x]=true;
        }
        g->prev=x;
    }
}
/* Queries keep all explicit named coordinates. A failed entity binding is
 * not converted to a wildcard. */
static ScQuery sc_query_blank(void){ScQuery q={0};q.sub=q.obj=q.to=q.from=q.loc=SC_NONE;return q;}
static bool sc_bind(const ScGraph*g,ScText*t,size_t a,size_t z,size_t*slot){
    if(a>=z)return false;
    *slot=sc_find(g,sc_part(t,a,z));return sc_has(*slot);
}
static bool sc_pattern(const Knowledge*k,const ScGraph*g,ScSpan s,ScQuery*q,bool anchor){
    *q=sc_query_blank();ScText t=sc_text(s);if(t.n<2||t.n>=SC_W)return false;
    size_t end=t.n;
    for(size_t j=0;j<end;j++){
        if(SC_IS(t.w+j,"after","before","when")&&j>1&&!anchor){
            q->after=sc_eq(t.w+j,"after");q->before=sc_eq(t.w+j,"before");q->when=sc_eq(t.w+j,"when");q->anchor=sc_part(&t,j+1,end);end=j;break;
        }
        if(sc_now(t.w+j)&&j>0){q->current=true;end=j;break;}
        if(j+2<end&&sc_eq(t.w+j,"at")&&sc_eq(t.w+j+1,"the")&&sc_eq(t.w+j+2,"end")){q->atend=true;end=j;break;}
    }
    size_t a=0;
    if(!anchor){
        if(sc_eq(t.w,"who")){q->role=SQ_SUB;a=1;}
        else if(sc_eq(t.w,"what")){
            q->role=SQ_OBJ;a=1;
            if(end>3&&SC_IS(t.w+1,"color","colour","name","age","type","kind","occupation","job","profession")&&sc_be(t.w+2)){
                q->role=sc_eq(t.w+1,"name")?SQ_NAME:SQ_DESC;q->filter=sc_part(&t,1,2);a=2;
            }else if(end>3&&sc_be(t.w+1)&&SC_IS(t.w+end-1,"color","colour","name","age","type","kind","occupation","job","profession")){
                size_t p=end-2,len=strlen(t.w[p].k);
                if(len>2&&t.w[p].k[len-2]=='\''&&t.w[p].k[len-1]=='s'){
                    ScSpan owner={t.w[2].s.a,t.w[p].s.z-2};q->sub=sc_find(g,owner);
                    if(!sc_has(q->sub))return false;
                    q->filter=sc_part(&t,end-1,end);q->role=sc_eq(t.w+end-1,"name")?SQ_NAME:SQ_DESC;strcpy(q->verb,"be");return true;
                }
            }
        }
        else if(sc_eq(t.w,"where")){q->role=SQ_LOC;a=1;}
        else if(sc_eq(t.w,"which")&&end>2){q->role=SQ_LOC;q->typed=true;q->filter=sc_part(&t,1,2);a=2;}
        else if(sc_do(t.w)){q->role=SQ_POLAR;}
        else if(sc_be(t.w)){q->role=SQ_POLAR;}
        else return false;
    }else q->role=SQ_ACTION;
    if(a>=end)return false;
    size_t pred=SC_NONE,sub_a=a,sub_z=a;bool inversion=false,cop=false;
    if(sc_do(t.w+a)||sc_be(t.w+a)){
        inversion=true;cop=sc_be(t.w+a);sub_a=a+1;sub_z=sub_a;
        if(cop)strcpy(q->verb,"be");
        if(!cop){
            for(size_t j=sub_a+1;j<end;j++)if(sc_verb(k,t.w+j,LX_BASE,q->verb)){
                if(sc_bind(g,&t,sub_a,j,&q->sub)){pred=j;sub_z=j;break;}
            }
            if(!sc_has(pred))return false;
        }else{
            if(q->role==SQ_SUB&&sub_a<end){
                char l[80];if(sc_verb(k,t.w+sub_a,LX_ING,l)){
                    strcpy(q->verb,l);pred=sub_a;sub_z=sub_a;
                }else if(sc_placeprep(t.w+sub_a)){pred=a;sub_z=sub_a;}
                else if(sc_bind(g,&t,sub_a,end,&q->obj)){pred=a;sub_z=sub_a;}
            }
            if(!sc_has(pred)){
                for(size_t j=end;j>sub_a;j--)if(sc_bind(g,&t,sub_a,j,&q->sub)){sub_z=j;break;}
                if(!sc_has(q->sub))return false;
                pred=sub_z-1;
            }
        }
    }else if(!anchor&&(q->role==SQ_SUB||q->role==SQ_OBJ)&&sc_verb(k,t.w+a,LX_PAST|LX_THIRD|LX_BASE,q->verb)){
        pred=a;sub_z=a;
    }else if(anchor){
        /* The anchor is a statement-like expression, not a new assertion.
         * Pronouns here may be unbound only when the anchor action has one
         * matching source occurrence. */
        for(size_t j=a+1;j<end;j++)if(sc_verb(k,t.w+j,LX_PAST|LX_THIRD|LX_BASE,q->verb)||sc_be(t.w+j)){
            if(sc_be(t.w+j))strcpy(q->verb,"be");
            if(sc_bind(g,&t,a,j,&q->sub)||(j==a+1&&sc_pron(t.w+a))){pred=j;sub_z=j;break;}
        }
        if(!sc_has(pred))return false;
    }else return false;
    size_t j=pred+1;
    if(cop&&inversion&&sub_z>j)j=sub_z;
    if(SC_V(q->verb,"own","possess")&&q->role==SQ_SUB)q->role=SQ_OWN;
    if(SC_V(q->verb,"have","hold","keep")&&q->role==SQ_SUB)q->role=SQ_HOLD;
    if(sc_eq(t.w,"what")&&cop&&sc_has(q->sub)&&j==end&&q->role!=SQ_NAME)q->role=SQ_DESC;
    if(j<end&&!sc_prep(t.w+j)){
        if(sc_eq(t.w+j,"there")&&anchor)j++;
        else{
            size_t z=j;while(z<end&&!sc_prep(t.w+z))z++;
            ScSpan object=sc_part(&t,j,z);
            if(!sc_bind(g,&t,j,z,&q->obj)&&!(anchor&&z==j+1&&sc_pron(t.w+j)))return false;
            if(cop&&q->role==SQ_POLAR)q->role=SQ_POLAR;
            if(sc_empty(object))return false;
            j=z;
        }
    }
    while(j<end){
        if(!sc_prep(t.w+j))return false;
        size_t z=j+1;while(z<end&&!sc_prep(t.w+z))z++;
        if(z==j+1){
            if(q->role==SQ_SUB&&sc_eq(t.w+j,"to"))q->role=SQ_TO;
            else if(q->role==SQ_SUB&&sc_eq(t.w+j,"from"))q->role=SQ_FROM;
            else if(q->role==SQ_LOC&&sc_eq(t.w+j,"from"))q->role=SQ_FROM;
            else if(q->role==SQ_LOC&&sc_placeprep(t.w+j)){}
            else return false;
            j=z;continue;
        }
        size_t*slot=sc_eq(t.w+j,"from")?&q->from:SC_IS(t.w+j,"to","into")?&q->to:sc_placeprep(t.w+j)?&q->loc:NULL;
        if(!slot||(!sc_bind(g,&t,j+1,z,slot)&&!(anchor&&z==j+2&&sc_pron(t.w+j+1))))return false;
        j=z;
    }
    if((q->role==SQ_OWN||q->role==SQ_HOLD)&&!sc_has(q->obj))return false;
    return true;
}
static bool sc_match(const ScFact*f,const ScQuery*q){
    return !strcmp(f->verb,q->verb)&&(!sc_has(q->sub)||f->sub==q->sub)&&(!sc_has(q->obj)||f->obj==q->obj)&&
        (!sc_has(q->loc)||f->loc==q->loc)&&(!sc_has(q->to)||f->to==q->to)&&(!sc_has(q->from)||f->from==q->from);
}
/* State at the assertion/event, not a claim that it persists indefinitely.
 * Physical custody and ownership are deliberately separate. */
static size_t sc_state(const ScFact*f,ScRole role,size_t target){
    if(role==SQ_LOC){
        if(f->kind==SC_AT&&f->sub==target)return f->loc;
        if(sc_stay(f->verb)&&f->sub==target)return f->loc;
        if(sc_motion(f->verb)&&f->sub==target&&!sc_has(f->obj)){
            if(sc_has(f->to))return f->to;
            if(SC_V(f->verb,"arrive","go","come","return","move","visit","reach","enter"))return f->loc;
        }
        if(SC_V(f->verb,"reach","enter","visit")&&f->sub==target&&sc_has(f->obj))return f->obj;
        if(sc_put(f->verb)&&f->obj==target&&!SC_V(f->verb,"send","keep")){
            if(sc_has(f->to))return f->to;
            return f->loc;
        }
        return SC_NONE;
    }
    if(f->obj!=target)return SC_NONE;
    if(role==SQ_OWN){
        if(f->kind==SC_OWN||SC_V(f->verb,"buy","purchase","acquire"))return f->sub;
        if(SC_V(f->verb,"sell")&&sc_has(f->to))return f->to;
        return SC_NONE;
    }
    if(role==SQ_HOLD){
        if(f->kind==SC_HOLD||f->kind==SC_OWN||sc_get(f->verb))return f->sub;
        if(sc_give(f->verb)&&!SC_V(f->verb,"offer","send","grant")&&sc_has(f->to))return f->to;
    }
    return SC_NONE;
}
static size_t sc_answer(const ScFact*f,const ScQuery*q){
    switch(q->role){
        case SQ_SUB:return f->sub;
        case SQ_OBJ:case SQ_DESC:case SQ_NAME:return f->obj;
        case SQ_TO:return f->to;
        case SQ_FROM:return f->from;
        case SQ_LOC:
            if(sc_has(f->loc))return f->loc;
            if(sc_motion(f->verb)&&sc_has(f->to))return f->to;
            if(SC_V(f->verb,"reach","visit","enter"))return f->obj;
            return SC_NONE;
        default:return SC_NONE;
    }
}
static bool sc_attribute(const Knowledge*k,const ScGraph*g,const ScFact*f,const ScQuery*q){
    if(sc_empty(q->filter)||q->typed)return true;
    if(!sc_has(f->obj))return false;
    char name[240];if(!sc_key(q->filter,name))return false;
    const ScEntity*e=g->ent+f->obj;
    if(!strcmp(name,"name"))return f->kind==SC_NAME;
    if(SC_V(name,"type","kind"))return f->kind==SC_CLASS;
    if(SC_V(name,"color","colour")){
        if(f->kind!=SC_DESC)return false;
        if(SC_V(e->key,"red","orange","yellow","green","blue","purple","violet","pink","black","white","gray","grey","brown","beige","gold","silver","cyan","magenta","maroon","turquoise","navy"))return true;
        LexClassResult cls=LEX_UNOBSERVED;
        return k->lexicon&&lexicon_classify(k->lexicon,e->key,"color",&cls,NULL)&&cls==LEX_CONFIRMED;
    }
    if(!strcmp(name,"age")){
        ScText t=sc_text(e->text);
        return f->kind==SC_DESC&&t.n>=2&&sc_eq(t.w+t.n-1,"old")&&SC_IS(t.w+t.n-2,"years","year","months","month","days","weeks");
    }
    if(SC_V(name,"job","occupation","profession")){
        ScText t=sc_text(e->text);if(!t.n||f->kind!=SC_CLASS)return false;
        const char*head=t.w[t.n-1].k;
        if(SC_V(head,"teacher","doctor","nurse","engineer","architect","carpenter","mechanic","lawyer","artist","musician","writer","journalist","farmer","gardener","actor","actress","scientist","researcher","professor","pilot","sailor","driver","plumber","cook","chef","baker","painter","dentist","tailor","merchant","electrician","technician","clerk"))return true;
        LexClassResult cls=LEX_UNOBSERVED;
        return k->lexicon&&lexicon_classify(k->lexicon,head,"occupation",&cls,NULL)&&cls==LEX_CONFIRMED;
    }return false;
}
static bool sc_type_match(const Knowledge*k,const ScGraph*g,size_t x,ScSpan type){
    if(!sc_has(x))return false;
    char key[240];if(!sc_key(type,key))return false;
    for(size_t i=0;i<g->nf;i++){const ScFact*f=g->f+i;if(f->sub==x&&f->kind==SC_CLASS&&sc_has(f->obj)&&!strcmp(g->ent[f->obj].key,key))return true;}
    LexClassResult r=LEX_UNOBSERVED;
    return k->lexicon&&lexicon_classify(k->lexicon,g->ent[x].key,key,&r,NULL)&&r==LEX_CONFIRMED;
}
static size_t sc_container(const Knowledge*k,const ScGraph*g,size_t x,ScSpan type,ScSpan*proof){
    bool seen[SC_E]={0};
    for(size_t depth=0;depth<8&&sc_has(x);depth++){
        if(seen[x])return SC_NONE;
        seen[x]=true;
        if(sc_type_match(k,g,x,type)){
            for(size_t j=0;j<g->nf;j++)if(g->f[j].sub==x&&g->f[j].kind==SC_CLASS)*proof=sc_union(*proof,g->f[j].proof);
            return x;
        }
        size_t y=SC_NONE;ScSpan p={0};
        for(size_t i=0;i<g->nf;i++){
            const ScFact*f=g->f+i;if(f->sub!=x||f->kind!=SC_AT||!sc_has(f->loc)||f->now||f->linked)continue;
            if(sc_has(y)&&y!=f->loc)return SC_NONE;
            y=f->loc;p=sc_union(p,f->proof);
        }
        if(!sc_has(y))return SC_NONE;
        x=y;*proof=sc_union(*proof,p);
    }
    return SC_NONE;
}
static bool sc_emit(const ScGraph*g,Evidence*out,size_t ans,ScSpan proof,bool is_polar,bool*polar){
    if(sc_empty(proof)||proof.z-proof.a>20000||(!is_polar&&!sc_has(ans)))return true;
    ScSpan a=is_polar?(ScSpan){0}:g->ent[ans].text;
    char *v=is_polar?NULL:chat_slice(a.a,(size_t)(a.z-a.a)),*p=chat_slice(proof.a,(size_t)(proof.z-proof.a));
    if(!p||(!v&&!is_polar)){free(v);free(p);return false;}
    bool ok=evidence_add(out,is_polar?"一致":v,"提示資料（文脈連続・関係合成）",p,"reading-source-continuity-v1");
    if(ok&&is_polar)*polar=true;
    free(v);free(p);return ok;
}
bool reading_source_continuity(const Knowledge*k,const char*body,const ReadIndex*index,const char*q,Evidence*out,bool*polar){
    (void)index;
    if(!k||!body||!q||!out||!polar||out->n||strlen(body)>CHAT_DOCUMENT_MAX)return true;
    *polar=false;ScGraph*g=calloc(1,sizeof*g);if(!g)return false;sc_build(k,body,g);
    if(g->bad){free(g);return true;}
    ScQuery query=sc_query_blank();if(!sc_pattern(k,g,(ScSpan){q,q+strlen(q)},&query,false)){free(g);return true;}
    size_t anchor=SC_NONE,nanchor=0;ScQuery aq=sc_query_blank();
    if(!sc_empty(query.anchor)){
        if(!sc_pattern(k,g,query.anchor,&aq,true)){free(g);return true;}
        for(size_t i=0;i<g->nf;i++)if(sc_match(g->f+i,&aq)){anchor=i;nanchor++;}
        if(nanchor!=1){free(g);return true;}
    }
    bool state=(query.role==SQ_OWN||query.role==SQ_HOLD||(query.role==SQ_LOC&&!strcmp(query.verb,"be")))&&(sc_has(anchor)||query.current||query.atend);
    size_t target=query.role==SQ_LOC?query.sub:query.obj;
    size_t ans=SC_NONE;ScSpan proof={0};bool polar_found=false,ok=true;
    bool possible[SC_N]={0};size_t answers[SC_N];ScSpan proofs[SC_N]={0};
    for(size_t i=0;i<g->nf;i++){
        ScFact*f=g->f+i;size_t a=SC_NONE;ScSpan p=f->proof;
        if(state){
            a=sc_state(f,query.role,target);if(!sc_has(a))continue;
            if(sc_has(anchor)){
                if(query.before){if(!g->before[i][anchor])continue;}
                else if(i!=anchor){
                    if(!g->before[i][anchor])continue;
                    if(query.role==SQ_OWN){const ScFact*af=g->f+anchor;if(af->obj==target&&sc_give(af->verb)&&!SC_V(af->verb,"lend","offer")&&!sc_has(sc_state(af,SQ_OWN,target)))continue;}
                    if(query.role==SQ_LOC&&!g->f[anchor].continued&&g->f[anchor].loc!=a)continue;
                    if(query.role==SQ_OWN){bool uncertain=false;for(size_t z=0;z<g->nf;z++)if(g->before[i][z]&&g->before[z][anchor]&&g->f[z].obj==target&&sc_give(g->f[z].verb)&&!SC_V(g->f[z].verb,"lend","offer")&&!sc_has(sc_state(g->f+z,SQ_OWN,target)))uncertain=true;if(uncertain)continue;}
                }
                p=sc_union(p,g->f[anchor].proof);
            }else if(query.current&&!f->now&&!f->present)continue;
            else if(query.atend){bool ordered=false;for(size_t z=0;z<g->nf;z++)if(g->f[z].linked||g->f[z].now)ordered=true;if(!ordered)continue;}
        }else{
            if(!sc_match(f,&query)||!sc_attribute(k,g,f,&query))continue;
            if(sc_has(anchor)){
                if(i==anchor)continue;
                if(query.after&&!g->before[anchor][i])continue;
                if(query.before&&!g->before[i][anchor])continue;
                if(query.when)continue;
                p=sc_union(p,g->f[anchor].proof);
            }
            if(query.role==SQ_POLAR){
                if(p.a==f->clause.a)continue; /* direct single statement belongs to ordinary provider */
                polar_found=true;proof=sc_union(proof,p);continue;
            }
            a=sc_answer(f,&query);
        }
        if(!sc_has(a))continue;
        if(state&&query.role==SQ_OWN&&query.atend){bool uncertain=false;for(size_t z=0;z<g->nf;z++)if(g->before[i][z]&&g->f[z].obj==target&&sc_give(g->f[z].verb)&&!SC_V(g->f[z].verb,"lend","offer")&&!sc_has(sc_state(g->f+z,SQ_OWN,target)))uncertain=true;if(uncertain)continue;}
        if(query.typed){a=sc_container(k,g,a,query.filter,&p);if(!sc_has(a))continue;}
        if(!state&&p.a==f->clause.a&&p.z==f->clause.z)continue;
        possible[i]=true;answers[i]=a;proofs[i]=p;
    }
    /* State candidates at the same requested coordinate: remove only those
     * explicitly preceded by a later transition. Competing unordered
     * assertions remain incompatible, never resolved by text position. */
    if(state){
        for(size_t i=0;i<g->nf;i++)if(possible[i])for(size_t j=0;j<g->nf;j++)if(i!=j&&possible[j]&&g->before[i][j]){possible[i]=false;break;}
    }
    for(size_t i=0;i<g->nf;i++)if(possible[i]){
        if(sc_has(ans)&&ans!=answers[i]){free(g);return true;}
        ans=answers[i];proof=sc_union(proof,proofs[i]);
    }
    if(sc_has(ans)||polar_found)ok=sc_emit(g,out,ans,proof,polar_found,polar);
    free(g);return ok;
}
