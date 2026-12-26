/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_meaning.h"

/* 資料の場所座標を有向関係として保持する。包含の連鎖、居住と
 * 包含の合成、対称/逆向き関係、移動の起点・目的地を区別する。
 * 近接を包含へ変換せず、異なる時制や主張の条件を併合しない。
 * 本処理は資料根拠を候補として既存判断機構へ返すだけである。 */
#define SP_WORDS 192u
#define SP_QUERY 96u
#define SP_NODES 256u
#define SP_EDGES 768u
#define SP_MOTIONS 256u
#define SP_KEY 192u
typedef struct {const char *a,*z;} SpSpan;
typedef struct {const char *a,*z;char key[80];} SpWord;
typedef enum {
    SP_NONE,SP_IN,SP_AT,SP_ON,SP_NEAR,SP_NEXT,SP_OUT,SP_NORTH,SP_SOUTH,
    SP_EAST,SP_WEST,SP_NE,SP_NW,SP_SE,SP_SW,SP_ABOVE,SP_BELOW,
    SP_LEFT,SP_RIGHT,SP_FRONT,SP_BEHIND,SP_OPPOSITE,SP_BETWEEN,SP_HOME
} SpRel;
typedef enum {
    SP_ANY,SP_CITY,SP_TOWN,SP_COUNTRY,SP_STATE,SP_PROVINCE,SP_REGION,
    SP_COUNTY,SP_DISTRICT,SP_CONTINENT,SP_ISLAND,SP_ROOM,SP_BUILDING,
    SP_STREET,SP_VILLAGE,SP_NEIGHBORHOOD,SP_HOUSE,SP_CONTAINER,SP_FLOOR,
    SP_PLACE,SP_PARK,SP_SCHOOL
} SpType;
typedef enum {SP_PRESENT=1,SP_PAST=2} SpTense;
typedef struct {char key[SP_KEY];SpSpan label;SpType type;unsigned indefinite;bool type_conflict;SpSpan label_source,type_source[2];} SpNode;
typedef struct {size_t a,b;SpRel rel;SpTense time;bool negative;SpSpan source,phrase;} SpEdge;
typedef struct {size_t actor,object,origin,dest;char verb[80];SpTense time;SpSpan source;bool typed_origin,typed_dest;} SpMotion;
typedef struct {
    SpNode node[SP_NODES];size_t nn;SpEdge edge[SP_EDGES];size_t ne;
    SpMotion motion[SP_MOTIONS];size_t nm;bool limited,strict;SpSpan current;SpTense current_time;
} SpGraph;
typedef enum {SP_Q_NONE,SP_Q_WHERE,SP_Q_POLAR,SP_Q_INVERSE,SP_Q_RELATIVE,SP_Q_MOTION} SpMode;
typedef struct {SpMode mode;SpRel rel;SpType type;SpTense time;SpSpan a,b,object,verb;bool origin,negative;} SpQuery;
typedef struct {SpSpan proof,answer;const char *literal;int polarity;bool conflict;} SpResult;
typedef struct {size_t id;SpSpan proof;size_t hops;SpRel initial;} SpPath;

static bool sp_eq(const SpWord*w,const char*s){return !strcmp(w->key,s);}
static bool sp_in(const SpWord*w,const char *const*v,size_t n){
    for(size_t i=0;i<n;i++)if(sp_eq(w,v[i]))return true;
    return false;
}
#define SP_IS(w,...) sp_in((w),(const char *const[]){__VA_ARGS__},sizeof((const char *const[]){__VA_ARGS__})/sizeof(char *))
static bool sp_letter(unsigned char c){return isalnum(c)||c>=128;}
static bool sp_punct(const SpWord*w){return w->z-w->a==1&&!sp_letter((unsigned char)*w->a);}
static bool sp_empty(SpSpan s){return !s.a||s.a>=s.z;}
static size_t sp_words(SpSpan s,SpWord*w,size_t limit){
    size_t n=0;const char*p=s.a;if(sp_empty(s))return 0;
    while(p<s.z){
        unsigned char c=(unsigned char)*p;
        if(isspace(c)){p++;continue;}
        if(n==limit)return limit;
        SpWord*t=w+n++;t->a=p;
        if(sp_letter(c)){
            p++;
            while(p<s.z){
                if(sp_letter((unsigned char)*p)){p++;continue;}
                if((*p=='\''||*p=='-')&&p+1<s.z&&sp_letter((unsigned char)p[1])){p++;continue;}
                break;
            }
        }else p++;
        t->z=p;size_t z=(size_t)(p-t->a);
        if(z>=sizeof t->key){t->key[0]=0;continue;}
        for(size_t i=0;i<z;i++)t->key[i]=(char)tolower((unsigned char)t->a[i]);
        t->key[z]=0;
    }
    return n;
}
static SpSpan sp_range(const SpWord*w,size_t a,size_t z){
    while(a<z&&sp_punct(w+a))a++;
    while(a<z&&sp_punct(w+z-1))z--;
    if(a>=z)return (SpSpan){0};
    return (SpSpan){w[a].a,w[z-1].z};
}
static SpSpan sp_union(SpSpan a,SpSpan b){
    if(sp_empty(a))return b;
    if(sp_empty(b))return a;
    return (SpSpan){a.a<b.a?a.a:b.a,a.z>b.z?a.z:b.z};
}
static bool sp_same(SpSpan a,SpSpan b){
    if(sp_empty(a)||sp_empty(b))return sp_empty(a)&&sp_empty(b);
    if(a.z-a.a!=b.z-b.a)return false;
    for(size_t i=0;i<(size_t)(a.z-a.a);i++)if(tolower((unsigned char)a.a[i])!=tolower((unsigned char)b.a[i]))return false;
    return true;
}
static bool sp_sentence(const char**c,SpSpan*s){
    const char*p=*c;while(*p&&isspace((unsigned char)*p))p++;
    if(!*p){*c=p;return false;}
    const char*a=p;
    while(*p){
        if(*p=='\n'||*p=='?'||*p=='!'){p++;break;}
        if(*p=='.'){
            if(p>a&&isdigit((unsigned char)p[-1])&&isdigit((unsigned char)p[1])){p++;continue;}
            if(p[1]&&!isspace((unsigned char)p[1])&&p[1]!='"'&&p[1]!='\''){p++;continue;}
            const char*x=p;while(x>a&&isalpha((unsigned char)x[-1]))x--;
            size_t len=(size_t)(p-x);
            if((len==1&&isupper((unsigned char)*x))||
               (len==2&&(!strncmp(x,"Mr",2)||!strncmp(x,"Ms",2)||!strncmp(x,"Dr",2)))||
               (len==3&&!strncmp(x,"Mrs",3))){p++;continue;}
            p++;while(*p=='"'||*p=='\'')p++;break;
        }p++;
    }*c=p;*s=(SpSpan){a,p};return true;
}
static bool sp_article(const SpWord*w){return SP_IS(w,"the","a","an");}
static bool sp_pronoun(const SpWord*w){return SP_IS(w,"i","you","he","she","it","we","they","him","her","them","us","me","this","that","these","those","there","here");}
static bool sp_risky(const SpWord*w){
    return SP_IS(w,"if","unless","whether","may","might","could","would","should","perhaps","maybe","possibly",
        "said","says","claimed","claims","imagined","imagines","thought","thinks","believed","believes",
        "wanted","wants","planned","plans","hoped","hopes","tried","tries","or","either","neither","never",
        "formerly","previously","once","then","now","later","until","since","before","after","?");
}
static SpTense sp_be(const SpWord*w){
    if(SP_IS(w,"is","am","are"))return SP_PRESENT;
    if(SP_IS(w,"was","were"))return SP_PAST;
    return (SpTense)0;
}
static SpType sp_type_word(const SpWord*w){
    if(SP_IS(w,"city","cities"))return SP_CITY;
    if(SP_IS(w,"town","towns"))return SP_TOWN;
    if(SP_IS(w,"country","countries","nation","nations"))return SP_COUNTRY;
    if(SP_IS(w,"state","states"))return SP_STATE;
    if(SP_IS(w,"province","provinces"))return SP_PROVINCE;
    if(SP_IS(w,"region","regions"))return SP_REGION;
    if(SP_IS(w,"county","counties"))return SP_COUNTY;
    if(SP_IS(w,"district","districts","borough","boroughs"))return SP_DISTRICT;
    if(SP_IS(w,"continent","continents"))return SP_CONTINENT;
    if(SP_IS(w,"island","islands"))return SP_ISLAND;
    if(SP_IS(w,"room","rooms","kitchen","bathroom","bedroom","living-room","lounge",
               "library","attic","study","dining-room","hallway","basement","garage"))return SP_ROOM;
    if(SP_IS(w,"building","buildings","hospital","museum","hotel","station","terminal","warehouse","office","church"))return SP_BUILDING;
    if(SP_IS(w,"street","streets","road","roads","avenue","avenues","boulevard","lane"))return SP_STREET;
    if(SP_IS(w,"village","villages"))return SP_VILLAGE;
    if(SP_IS(w,"neighborhood","neighbourhood","neighborhoods","neighbourhoods","suburb","suburbs"))return SP_NEIGHBORHOOD;
    if(SP_IS(w,"house","houses","cottage","apartments","apartment","home"))return SP_HOUSE;
    if(SP_IS(w,"container","containers","box","boxes","bag","bags","jar","bottle","basket","pocket","drawer","cupboard","cabinet","suitcase","crate"))return SP_CONTAINER;
    if(SP_IS(w,"floor","floors","story","storey"))return SP_FLOOR;
    if(SP_IS(w,"place","places","location","locations","area","areas"))return SP_PLACE;
    if(SP_IS(w,"park","parks","garden","gardens"))return SP_PARK;
    if(SP_IS(w,"school","schools","college","campus","university"))return SP_SCHOOL;
    return SP_ANY;
}
static bool sp_type_fits(SpType requested,SpType observed){
    if(requested==SP_ANY)return true;
    if(requested==SP_PLACE)return observed!=SP_ANY;
    if(requested==SP_BUILDING)return observed==SP_BUILDING||observed==SP_HOUSE;
    return requested==observed;
}
static bool sp_geo(SpType t){return (t>=SP_CITY&&t<=SP_ISLAND)||t==SP_STREET||t==SP_VILLAGE||t==SP_NEIGHBORHOOD;}
static SpRel sp_relation(const SpWord*w,size_t at,size_t z,size_t*width){
    *width=1;if(at>=z)return SP_NONE;
    const SpWord*x=w+at;
    if(SP_IS(x,"in","inside","within")){
        if(at+2<z&&sp_eq(x,"in")&&sp_eq(x+1,"front")&&sp_eq(x+2,"of")){*width=3;return SP_FRONT;}
        if(at+1<z&&sp_eq(x+1,"of"))*width=2;
        return SP_IN;
    }
    if(sp_eq(x,"into"))return SP_IN;
    if(sp_eq(x,"at"))return SP_AT;
    if(SP_IS(x,"on","onto"))return SP_ON;
    if(SP_IS(x,"near","nearby")){
        if(at+1<z&&sp_eq(x+1,"to"))*width=2;
        return SP_NEAR;
    }
    if(SP_IS(x,"beside","alongside","next")){
        if(sp_eq(x,"next")){
            if(at+1>=z||!sp_eq(x+1,"to"))return SP_NONE;
            *width=2;
        }
        return SP_NEXT;
    }
    if(sp_eq(x,"outside")){
        if(at+1<z&&sp_eq(x+1,"of"))*width=2;
        return SP_OUT;
    }
    if(SP_IS(x,"above","over"))return SP_ABOVE;
    if(SP_IS(x,"below","under","underneath","beneath"))return SP_BELOW;
    if(sp_eq(x,"behind"))return SP_BEHIND;
    if(sp_eq(x,"opposite"))return SP_OPPOSITE;
    if(at+1<z&&sp_eq(x,"across")&&sp_eq(x+1,"from")){*width=2;return SP_OPPOSITE;}
    if(sp_eq(x,"between"))return SP_BETWEEN;
    size_t p=at;
    if(at+2<z&&sp_eq(x,"to")&&sp_eq(x+1,"the"))p+=2;
    else if(at+1<z&&sp_eq(x,"to"))p++;
    if(p+1>=z||!sp_eq(w+p+1,"of"))return SP_NONE;
    *width=p+2-at;x=w+p;
    if(SP_IS(x,"north","northern"))return SP_NORTH;
    if(SP_IS(x,"south","southern"))return SP_SOUTH;
    if(SP_IS(x,"east","eastern"))return SP_EAST;
    if(SP_IS(x,"west","western"))return SP_WEST;
    if(SP_IS(x,"northeast","north-east"))return SP_NE;
    if(SP_IS(x,"northwest","north-west"))return SP_NW;
    if(SP_IS(x,"southeast","south-east"))return SP_SE;
    if(SP_IS(x,"southwest","south-west"))return SP_SW;
    if(sp_eq(x,"left"))return SP_LEFT;
    if(sp_eq(x,"right"))return SP_RIGHT;
    return SP_NONE;
}
static SpRel sp_reverse(SpRel r){
    switch(r){
        case SP_NORTH:return SP_SOUTH;case SP_SOUTH:return SP_NORTH;
        case SP_EAST:return SP_WEST;case SP_WEST:return SP_EAST;
        case SP_NE:return SP_SW;case SP_SW:return SP_NE;case SP_NW:return SP_SE;case SP_SE:return SP_NW;
        case SP_ABOVE:return SP_BELOW;case SP_BELOW:return SP_ABOVE;
        case SP_LEFT:return SP_RIGHT;case SP_RIGHT:return SP_LEFT;
        case SP_FRONT:return SP_BEHIND;case SP_BEHIND:return SP_FRONT;
        case SP_NEAR:case SP_NEXT:case SP_OPPOSITE:return r;
        default:return SP_NONE;
    }
}
static const char* sp_rel_label(SpRel r){
    switch(r){
        case SP_IN:return "in";case SP_AT:return "at";case SP_ON:return "on";case SP_NEAR:return "near";
        case SP_NEXT:return "next to";case SP_OUT:return "outside";case SP_NORTH:return "north of";
        case SP_SOUTH:return "south of";case SP_EAST:return "east of";case SP_WEST:return "west of";
        case SP_NE:return "northeast of";case SP_NW:return "northwest of";case SP_SE:return "southeast of";case SP_SW:return "southwest of";
        case SP_ABOVE:return "above";case SP_BELOW:return "below";case SP_LEFT:return "left of";case SP_RIGHT:return "right of";
        case SP_FRONT:return "in front of";case SP_BEHIND:return "behind";case SP_OPPOSITE:return "opposite";
        case SP_BETWEEN:return "between";case SP_HOME:return "in";default:return NULL;
    }
}
static bool sp_transitive(SpRel r){
    return r==SP_IN||(r>=SP_NORTH&&r<=SP_BELOW);
}
/* 「the city of X」と「X」を同一名として表現し、型と名前を分離。
 * それ以外は完全な名詞句の表面と主体の同一性を保持する。 */
static bool sp_key(SpSpan s,char key[SP_KEY],SpSpan*label,SpType*type,bool*indef){
    SpWord w[SP_QUERY];size_t n=sp_words(s,w,SP_QUERY);
    if(n>=SP_QUERY||n==0)return false;
    size_t a=0,z=n;
    while(a<z&&sp_punct(w+a))a++;
    while(a<z&&sp_punct(w+z-1))z--;
    if(a>=z)return false;
    size_t raw=a;
    *indef=SP_IS(w+a,"a","an");
    if(sp_article(w+a))a++;
    if(a>=z||sp_pronoun(w+a))return false;
    *type=SP_ANY;
    if(a+2<z&&sp_type_word(w+a)!=SP_ANY&&sp_eq(w+a+1,"of")){
        *type=sp_type_word(w+a);a+=2;raw=a;
    }else {
        *type=sp_type_word(w+z-1);
    }
    if(a>=z||sp_pronoun(w+a))return false;
    if(z-a>14)return false;
    size_t used=0;
    for(size_t i=a;i<z;i++){
        if(sp_punct(w+i)||!w[i].key[0]||sp_be(w+i)||sp_risky(w+i)||
           SP_IS(w+i,"which","who","where","when","that","not","with","without","for","because","during","from","into","at","in","on","to"))return false;
        /* "between A and B" is one literal two-landmark coordinate.
           A conjunction elsewhere is not treated as an inferred single entity. */
        size_t len=strlen(w[i].key);if(used+len+1>=SP_KEY)return false;
        if(used)key[used++]=' ';
        memcpy(key+used,w[i].key,len);used+=len;
    }
    key[used]=0;*label=sp_range(w,raw,z);return used!=0;
}
static size_t sp_find(const SpGraph*g,SpSpan s){
    char key[SP_KEY];SpSpan label={0};SpType t=SP_ANY;bool indef=false;
    if(!sp_key(s,key,&label,&t,&indef))return SIZE_MAX;
    for(size_t i=0;i<g->nn;i++)if(!strcmp(g->node[i].key,key)&&g->node[i].indefinite<=1)return i;
    return SIZE_MAX;
}
static size_t sp_node(SpGraph*g,SpSpan s,bool introduction){
    char key[SP_KEY];SpSpan label={0};SpType t=SP_ANY;bool indef=false;
    if(!sp_key(s,key,&label,&t,&indef))return SIZE_MAX;
    for(size_t i=0;i<g->nn;i++)if(!strcmp(g->node[i].key,key)){
        SpNode*n=g->node+i;
        if(introduction&&indef)n->indefinite++;
        if(t&&n->type&&t!=n->type)n->type_conflict=true;
        if(t&&!n->type)n->type=t;
        if(t&&g->current_time&&g->current_time<=SP_PAST&&!n->type_conflict)n->type_source[g->current_time-1]=g->current;
        return i;
    }
    if(g->nn==SP_NODES){g->limited=true;return SIZE_MAX;}
    size_t id=g->nn++;SpNode*n=g->node+id;
    strcpy(n->key,key);n->label=label;n->type=t;n->indefinite=introduction&&indef?1u:0u;n->label_source=g->current;
    if(t&&g->current_time&&g->current_time<=SP_PAST)n->type_source[g->current_time-1]=g->current;
    return id;
}
static void sp_classify(SpGraph*g,size_t id,SpType type){
    if(id>=g->nn||type==SP_ANY)return;
    SpNode*n=g->node+id;
    if(n->type&&n->type!=type)n->type_conflict=true;
    else {n->type=type;if(g->current_time&&g->current_time<=SP_PAST)n->type_source[g->current_time-1]=g->current;}
}
static void sp_edge(SpGraph*g,size_t a,size_t b,SpRel rel,SpTense t,bool neg,SpSpan source,SpSpan phrase){
    if(a==SIZE_MAX||b==SIZE_MAX||a==b||!rel||!t)return;
    if(g->ne==SP_EDGES){g->limited=true;return;}
    g->edge[g->ne++]=(SpEdge){a,b,rel,t,neg,source,phrase};
}
static bool sp_move(const char*s);
static bool sp_resident(const char*s);
static bool sp_locverb(const char*s);
static bool sp_lemma(const Knowledge*k,const SpWord*w,char lemma[80],SpTense*t){
    LexVerbs v={0};if(!lexical_verbs(k,w->key,&v)||v.limited)return false;
    unsigned forms=0;lemma[0]=0;
    for(size_t i=0;i<v.count;i++){
        const LexVerb*x=v.candidates+i;
        unsigned valid=x->forms&(LX_BASE|LX_THIRD|LX_PAST);
        if(!x->known||!valid||(!sp_move(x->lemma)&&!sp_resident(x->lemma)&&!sp_locverb(x->lemma)))continue;
        if(lemma[0]&&strcmp(lemma,x->lemma))return false;
        strcpy(lemma,x->lemma);forms|=valid;
    }
    if(!forms)return false;
    if((forms&LX_PAST)&&(forms&(LX_BASE|LX_THIRD)))*t=(SpTense)(SP_PRESENT|SP_PAST);
    else if(forms&LX_PAST)*t=SP_PAST;
    else *t=SP_PRESENT;
    return true;
}
static bool sp_move(const char*s){
    static const char*const list[]={"go","travel","walk","run","fly","drive","sail","ride","move","come","return",
        "depart","arrive","journey","relocate","migrate","head","leave","carry","bring","take","put","place",
        "store","hide","throw","send","ship","transfer","deliver","transport","visit"};
    for(size_t i=0;i<sizeof list/sizeof *list;i++)if(!strcmp(s,list[i]))return true;
    return false;
}
static bool sp_transport(const char*s){
    return !strcmp(s,"carry")||!strcmp(s,"bring")||!strcmp(s,"take")||!strcmp(s,"put")||!strcmp(s,"place")||
           !strcmp(s,"store")||!strcmp(s,"hide")||!strcmp(s,"throw")||!strcmp(s,"send")||
           !strcmp(s,"ship")||!strcmp(s,"transfer")||!strcmp(s,"deliver")||!strcmp(s,"transport");
}
static bool sp_resident(const char*s){return !strcmp(s,"live")||!strcmp(s,"reside")||!strcmp(s,"dwell");}
static bool sp_locverb(const char*s){return !strcmp(s,"stand")||!strcmp(s,"lie")||!strcmp(s,"sit")||!strcmp(s,"remain");}
static bool sp_generic(const char*q,const char*s){
    if(!strcmp(q,s))return true;
    if(!strcmp(q,"go")||!strcmp(q,"travel"))
        return sp_move(s)&&!sp_transport(s)&&strcmp(s,"visit")&&strcmp(s,"leave")&&strcmp(s,"depart")&&strcmp(s,"arrive");
    return false;
}
static void sp_motion(SpGraph*g,size_t actor,size_t object,size_t origin,size_t dest,const char*v,SpTense t,SpSpan proof,bool typed_origin,bool typed_dest){
    if(actor==SIZE_MAX||(!t)||(origin==SIZE_MAX&&dest==SIZE_MAX))return;
    if(g->nm==SP_MOTIONS){g->limited=true;return;}
    SpMotion*m=g->motion+g->nm++;
    *m=(SpMotion){.actor=actor,.object=object,.origin=origin,.dest=dest,.time=t,.source=proof,
        .typed_origin=typed_origin,.typed_dest=typed_dest};strcpy(m->verb,v);
}
/* Source clause reader. The accepted grammar requires a full subject,
 * spatial predicate, landmark and no unexplained clausal modifiers. */
static size_t sp_clause(const Knowledge*k,SpGraph*g,const SpWord*w,size_t a,size_t z,SpSpan proof,size_t forced){
    while(a<z&&sp_punct(w+a))a++;
    while(a<z&&sp_punct(w+z-1))z--;
    if(z-a<2)return SIZE_MAX;
    for(size_t i=a;i<z;i++)if(sp_risky(w+i))return SIZE_MAX;
    size_t vi=SIZE_MAX;SpTense t=0;char verb[80]={0};
    for(size_t i=a+(forced==SIZE_MAX?1u:0u);i<z;i++){
        if(forced==SIZE_MAX){
            char key[SP_KEY];SpSpan label={0};SpType ty=SP_ANY;bool indef=false;
            if(!sp_key(sp_range(w,a,i),key,&label,&ty,&indef))continue;
        }
        if((t=sp_be(w+i))!=0){vi=i;strcpy(verb,"be");break;}
        char test[80];SpTense tt=0;
        if(sp_lemma(k,w+i,test,&tt)&&(sp_move(test)||sp_resident(test)||sp_locverb(test))){
            if(i+1==z)continue;
            if(sp_transport(test)){
                if(i+2>=z)continue;
                char next[80];SpTense nt=0;size_t width=0;
                if(sp_lemma(k,w+i+1,next,&nt)&&sp_move(next)&&nt==SP_PAST&&
                   (sp_relation(w,i+2,z,&width)||SP_IS(w+i+2,"from","to")))continue;
            }else {
                size_t width=0;
                if(!sp_relation(w,i+1,z,&width)&&!SP_IS(w+i+1,"from","to","not")&&
                   strcmp(test,"visit")&&strcmp(test,"leave"))continue;
            }
            vi=i;t=tt;strcpy(verb,test);break;
        }
    }
    if(vi==SIZE_MAX)return SIZE_MAX;
    if(t==(SpTense)(SP_PRESENT|SP_PAST)){
        if(forced!=SIZE_MAX||vi==a||lexical_nominal_plural(w[vi-1].key))return SIZE_MAX;
        t=SP_PAST;
    }
    g->current_time=t;
    size_t actor=forced==SIZE_MAX?sp_node(g,sp_range(w,a,vi),true):forced;
    if(actor==SIZE_MAX)return SIZE_MAX;
    size_t p=vi+1;bool neg=false;
    if(p<z&&sp_eq(w+p,"not")){neg=true;p++;}
    if(p>=z)return SIZE_MAX;
    if(!strcmp(verb,"be")){
        if(SP_IS(w+p,"located","situated","based","found","positioned","placed","built"))p++;
        if(p>=z)return SIZE_MAX;
        if(!neg&&p+2==z&&sp_article(w+p)&&sp_type_word(w+p+1)!=SP_ANY){
            sp_classify(g,actor,sp_type_word(w+p+1));return actor;
        }
    }
    if(!sp_move(verb)){
        size_t width=0;SpRel rel=sp_relation(w,p,z,&width);
        if(sp_resident(verb)){if(rel!=SP_IN&&rel!=SP_AT)return SIZE_MAX;rel=SP_HOME;}
        if(!rel||p+width>=z)return SIZE_MAX;
        size_t end=z;
        /* A noun phrase after a spatial relation must not include another
           independent predicate; explicit relative clauses are split outside. */
        for(size_t i=p+width;i<end;i++)if(sp_be(w+i)||(!SP_IS(w+i,"and")&&sp_punct(w+i)))return SIZE_MAX;
        if(rel!=SP_BETWEEN){
            for(size_t i=p+width;i<end;i++)if(sp_eq(w+i,"and"))return SIZE_MAX;
        }
        size_t target=sp_node(g,sp_range(w,p+width,end),true);
        sp_edge(g,actor,target,rel,t,neg,proof,sp_range(w,p,end));return target;
    }
    if(neg)return SIZE_MAX;
    size_t from=SIZE_MAX,to=SIZE_MAX;
    for(size_t i=p;i<z;i++){
        if(sp_eq(w+i,"from")){if(from!=SIZE_MAX)return SIZE_MAX;from=i;}
        else if(SP_IS(w+i,"to","into","onto")){if(to!=SIZE_MAX)return SIZE_MAX;to=i;}
    }
    if(from!=SIZE_MAX&&to!=SIZE_MAX&&to<from)return SIZE_MAX;
    if(to==SIZE_MAX&&from==SIZE_MAX){
        if(sp_transport(verb)||!strcmp(verb,"arrive")){
            for(size_t i=p;i<z;i++)if(SP_IS(w+i,"in","at","on","inside","within")){to=i;break;}
        }
    }
    size_t begin=from!=SIZE_MAX?from:to;
    size_t object=SIZE_MAX,origin=SIZE_MAX,dest=SIZE_MAX;
    if(begin==SIZE_MAX){
        if(!strcmp(verb,"visit"))dest=sp_node(g,sp_range(w,p,z),true);
        else if(!strcmp(verb,"leave"))origin=sp_node(g,sp_range(w,p,z),true);
        else return SIZE_MAX;
    }else{
        if(sp_transport(verb)){
            if(begin<=p)return SIZE_MAX;
            object=sp_node(g,sp_range(w,p,begin),true);if(object==SIZE_MAX)return SIZE_MAX;
        }else if(begin!=p)return SIZE_MAX;
        if(from!=SIZE_MAX){origin=sp_node(g,sp_range(w,from+1,to!=SIZE_MAX?to:z),true);if(origin==SIZE_MAX)return SIZE_MAX;}
        if(to!=SIZE_MAX){dest=sp_node(g,sp_range(w,to+1,z),true);if(dest==SIZE_MAX)return SIZE_MAX;}
    }
    bool typed_origin=(begin==SIZE_MAX&&!strcmp(verb,"leave"))||(origin!=SIZE_MAX&&sp_transport(verb));
    bool typed_dest=!strcmp(verb,"visit")||
        (dest!=SIZE_MAX&&sp_transport(verb)&&to!=SIZE_MAX&&sp_eq(w+to,"to"));
    sp_motion(g,actor,object,origin,dest,verb,t,proof,typed_origin,typed_dest);return dest;
}
static bool sp_finite_ahead(const SpWord*w,size_t a,size_t z){
    for(size_t i=a+1;i<z;i++){
        if(sp_be(w+i))return true;
        if(sp_punct(w+i)||sp_eq(w+i,"and"))break;
    }
    return false;
}
static void sp_read_sentence(const Knowledge*k,SpGraph*g,SpSpan s){
    g->current=s;g->current_time=0;
    SpWord w[SP_WORDS];size_t n=sp_words(s,w,SP_WORDS);
    if(n>=SP_WORDS||n<3)return;
    size_t start=0,forced=SIZE_MAX;
    /* 条件・引用内の主張を、分割で確定事実へ変換しない。 */
    for(size_t i=0;i<n;i++)if(sp_risky(w+i)&&!sp_eq(w+i,"?"))return;
    if(sp_eq(w+n-1,"?"))return;
    for(size_t i=1;i+1<n;i++){
        if(sp_eq(w+i,",")&&sp_eq(w+i+1,"which")&&i+2<n&&sp_be(w+i+2)){
            forced=sp_clause(k,g,w,start,i,s,forced);
            if(forced==SIZE_MAX)return;
            start=i+2;i++;
        }else if(sp_eq(w+i,";")||
                 (sp_eq(w+i,"and")&&sp_finite_ahead(w,i+1,n))){
            sp_clause(k,g,w,start,i,s,forced);
            forced=SIZE_MAX;start=i+1;
        }
    }
    sp_clause(k,g,w,start,n,s,forced);
}
static bool sp_query(const Knowledge*k,const char*question,SpQuery*q){
    SpWord w[SP_QUERY];size_t n=sp_words((SpSpan){question,question+strlen(question)},w,SP_QUERY);
    while(n&&sp_punct(w+n-1))n--;
    if(n<3||n>=SP_QUERY)return false;
    size_t p=0;bool wh=false,relative=false;
    if(sp_eq(w,"where")){p=1;wh=true;}
    else if(SP_IS(w,"what","which")&&n>3){
        SpType t=sp_type_word(w+1);
        if(t){q->type=t;p=2;wh=true;}
        else if(n>4&&sp_eq(w+1,"direction")){p=2;wh=true;relative=true;}
        else if(sp_eq(w,"what")&&sp_be(w+1)){
            size_t width=0;SpRel rel=sp_relation(w,2,n,&width);
            if(rel==SP_IN||rel==SP_AT||rel==SP_ON){
                q->mode=SP_Q_INVERSE;q->rel=rel;q->time=sp_be(w+1);q->b=sp_range(w,2+width,n);return !sp_empty(q->b);
            }
        }
    }else if(n>5&&sp_eq(w,"in")&&SP_IS(w+1,"which","what")&&sp_eq(w+2,"direction")){
        wh=true;relative=true;p=3;
    }
    if((q->time=sp_be(w+p))!=0){
        size_t a=p+1,z=n;
        if(wh){
            for(size_t i=a+1;i+1<n;i++){
                if(relative&&sp_eq(w+i,"from")){q->mode=SP_Q_RELATIVE;q->a=sp_range(w,a,i);q->b=sp_range(w,i+1,n);return true;}
                if(sp_eq(w+i,"relative")&&sp_eq(w+i+1,"to")&&i+2<n){
                    q->mode=SP_Q_RELATIVE;q->a=sp_range(w,a,i);q->b=sp_range(w,i+2,n);return true;
                }
                if(i+3<n&&sp_eq(w+i,"in")&&sp_eq(w+i+1,"relation")&&sp_eq(w+i+2,"to")){
                    q->mode=SP_Q_RELATIVE;q->a=sp_range(w,a,i);q->b=sp_range(w,i+3,n);return true;
                }
            }
            if(relative)return false;
            q->mode=SP_Q_WHERE;
            if(SP_IS(w+z-1,"located","situated","based","positioned","found"))z--;
            if(z>a&&SP_IS(w+z-1,"in","inside","within","at","on")){
                size_t width=0;q->rel=sp_relation(w,z-1,z,&width);z--;
                if(z>a&&SP_IS(w+z-1,"located","situated","based","positioned","found"))z--;
            }
            q->a=sp_range(w,a,z);return !sp_empty(q->a);
        }
        for(size_t i=a+1;i+1<n;i++){
            size_t width=0;SpRel r=sp_relation(w,i,n,&width);
            if(!r)continue;
            size_t end=i;
            if(end>a&&sp_eq(w+end-1,"not")){q->negative=true;end--;}
            if(end>a&&SP_IS(w+end-1,"located","situated","based","positioned","found"))end--;
            q->a=sp_range(w,a,end);q->b=sp_range(w,i+width,n);q->rel=r;q->mode=SP_Q_POLAR;
            return !sp_empty(q->a)&&!sp_empty(q->b);
        }
        return false;
    }
    if(!SP_IS(w+p,"do","does","did"))return false;
    q->time=sp_eq(w+p,"did")?SP_PAST:SP_PRESENT;
    size_t a=p+1;
    for(size_t i=a+1;i<n;i++){
        char lemma[80];SpTense t=0;
        if(!sp_lemma(k,w+i,lemma,&t)||(!sp_move(lemma)&&!sp_resident(lemma)))continue;
        char key[SP_KEY];SpSpan label={0};SpType ty=SP_ANY;bool indef=false;
        if(!sp_key(sp_range(w,a,i),key,&label,&ty,&indef))continue;
        if(sp_transport(lemma)&&i+2==n){
            char next[80];SpTense nt=0;
            if(sp_lemma(k,w+i+1,next,&nt)&&sp_move(next))continue;
        }
        q->a=sp_range(w,a,i);q->verb=sp_range(w,i,i+1);
        if(sp_empty(q->a))return false;
        if(sp_resident(lemma)){
            q->rel=SP_HOME;
            if(wh&&(i+1==n||(i+2==n&&SP_IS(w+i+1,"in","at")))){q->mode=SP_Q_WHERE;return true;}
            if(!wh&&i+2<n&&SP_IS(w+i+1,"in","at")){q->mode=SP_Q_POLAR;q->b=sp_range(w,i+2,n);return true;}
            return false;
        }
        if(!wh)return false;
        q->mode=SP_Q_MOTION;
        size_t z=n;
        if(i+1<z&&sp_eq(w+z-1,"from")){q->origin=true;z--;}
        else if(i+1<z&&SP_IS(w+z-1,"to","into","in","at","on"))z--;
        else if(!strcmp(lemma,"leave")||!strcmp(lemma,"depart"))q->origin=true;
        if(i+1<z){if(!sp_transport(lemma))return false;q->object=sp_range(w,i+1,z);}
        return true;
    }
    return false;
}
static bool sp_valid_node(const SpGraph*g,size_t id){return id<g->nn&&g->node[id].indefinite<=1;}
static bool sp_opposition(SpRel a,SpRel b){
    if((a==SP_IN&&b==SP_OUT)||(a==SP_OUT&&b==SP_IN))return true;
    return a!=b&&sp_reverse(a)==b;
}
/* Direct observation, including explicit inverse or opposite direction. */
static void sp_direct(const SpGraph*g,size_t a,size_t b,SpRel rel,SpTense t,SpSpan*pos,SpSpan*neg){
    for(size_t i=0;i<g->ne;i++){
        const SpEdge*e=g->edge+i;
        if(e->time!=t||!sp_valid_node(g,e->a)||!sp_valid_node(g,e->b))continue;
        SpRel r=e->rel;
        if(e->a==b&&e->b==a)r=sp_reverse(r);
        else if(e->a!=a||e->b!=b)continue;
        if(r==rel){
            if(e->negative)*neg=sp_union(*neg,e->source);
            else *pos=sp_union(*pos,e->source);
        }else if(!e->negative&&sp_opposition(r,rel))*neg=sp_union(*neg,e->source);
    }
}
/* Traversal only along the same transitive spatial axis or containment.
 * Residence can be extended by containment but never converted to presence.
 * Nearby is symmetric, not transitive. */
static bool sp_path(const SpGraph*g,size_t a,size_t b,SpRel rel,SpTense t,SpSpan*proof){
    if(a==b||!sp_valid_node(g,a)||!sp_valid_node(g,b))return false;
    bool visited[SP_NODES]={0};SpPath queue[SP_NODES];size_t h=0,n=0;
    visited[a]=true;queue[n++]=(SpPath){.id=a};
    while(h<n){
        SpPath current=queue[h++];
        if(current.hops&&current.id==b){*proof=current.proof;return true;}
        if(current.hops&&!(sp_transitive(rel)||rel==SP_HOME))continue;
        SpRel wanted=(rel==SP_HOME&&current.hops)?SP_IN:rel;
        for(size_t i=0;i<g->ne;i++){
            const SpEdge*e=g->edge+i;
            if(e->negative||e->time!=t)continue;
            size_t dest=SIZE_MAX;SpRel r=e->rel;
            if(e->a==current.id)dest=e->b;
            else if(e->b==current.id){dest=e->a;r=sp_reverse(r);}
            if(!sp_valid_node(g,dest)||visited[dest])continue;
            if(r!=wanted)continue;
            SpSpan pos={0},neg={0};sp_direct(g,current.id,dest,wanted,t,&pos,&neg);
            if(!sp_empty(neg))continue;
            visited[dest]=true;queue[n++]=(SpPath){.id=dest,.proof=sp_union(current.proof,e->source),
                  .hops=current.hops+1,.initial=current.hops?current.initial:r};
        }
    }
    return false;
}
static void sp_add(SpResult*r,SpSpan answer,const char*literal,SpSpan proof,int polarity){
    if(!polarity&&!literal&&sp_empty(answer))return;
    bool found=r->polarity||r->literal||!sp_empty(r->answer);
    if(found){
        if(polarity!=r->polarity||(!polarity&&((literal&&r->literal&&strcmp(literal,r->literal))||
           (!!literal!=!!r->literal)||(!literal&&!sp_same(r->answer,answer)))))r->conflict=true;
    }else{
        r->answer=answer;r->literal=literal;r->proof=proof;r->polarity=polarity;
    }
}
static bool sp_emit_ex(Evidence*e,const SpResult*r,bool*polar,bool hds){
    if(r->conflict||(!r->polarity&&!r->literal&&sp_empty(r->answer)))return true;
    if(sp_empty(r->proof)||r->proof.z-r->proof.a>16000)return true;
    if(!r->polarity&&!r->literal&&r->answer.z-r->answer.a>1200)return true;
    char *source=chat_slice(r->proof.a,(size_t)(r->proof.z-r->proof.a));
    char *answer=!r->polarity&&!r->literal?chat_slice(r->answer.a,(size_t)(r->answer.z-r->answer.a)):NULL;
    if(!source||(!answer&&!r->polarity&&!r->literal)){free(source);free(answer);return false;}
    bool ok=evidence_add(e,r->polarity?(r->polarity>0?"一致":"反証"):(r->literal?r->literal:answer),
        "提示資料（場所・包含・移動座標）",source,hds?"hds-spatial-v1":"reading-spatial-v1");
    *polar=r->polarity!=0&&ok;free(source);free(answer);return ok;
}
static bool sp_emit(Evidence*e,const SpResult*r,bool*polar){return sp_emit_ex(e,r,polar,false);}
static void sp_polar(const SpGraph*g,const SpQuery*q,size_t a,size_t b,SpResult*r){
    SpSpan pos={0},neg={0},path={0},opposite={0};
    sp_direct(g,a,b,q->rel,q->time,&pos,&neg);
    if(sp_path(g,a,b,q->rel,q->time,&path))pos=sp_union(pos,path);
    SpRel inv=sp_reverse(q->rel);
    if(inv!=SP_NONE&&inv!=q->rel&&sp_path(g,a,b,inv,q->time,&opposite))neg=sp_union(neg,opposite);
    if(!sp_empty(pos)&&!sp_empty(neg)){r->conflict=true;return;}
    if(!sp_empty(pos))sp_add(r,(SpSpan){0},NULL,pos,q->negative?-1:1);
    else if(!sp_empty(neg))sp_add(r,(SpSpan){0},NULL,neg,q->negative?1:-1);
}
static bool sp_type_node(const SpGraph*g,size_t j,SpType t,SpTense tm){
    return sp_valid_node(g,j)&&!g->node[j].type_conflict&&sp_type_fits(t,g->node[j].type)&&
        (!g->strict||t==SP_ANY||!sp_empty(g->node[j].type_source[tm-1]));
}
static SpSpan sp_type_proof(const SpGraph*g,size_t j,SpTense tm,SpSpan proof){
    return g->strict?sp_union(proof,g->node[j].type_source[tm-1]):proof;
}
static void sp_where(const SpGraph*g,const SpQuery*q,size_t a,SpResult*r){
    /* Typed place queries ask for the named level in the hierarchy. */
    if(q->type!=SP_ANY){
        for(size_t j=0;j<g->nn;j++){
            if(j==a||!sp_type_node(g,j,q->type,q->time))continue;
            SpSpan proof={0},pos={0},neg={0};
            SpRel rel=q->rel?q->rel:SP_IN;
            sp_direct(g,a,j,rel,q->time,&pos,&neg);
            if(!sp_empty(neg))continue;
            if(sp_path(g,a,j,rel,q->time,&proof))
                sp_add(r,g->node[j].label,NULL,sp_type_proof(g,j,q->time,proof),0);
            else if(rel==SP_IN&&sp_geo(g->node[j].type)){
                /* At a located place, the encompassing geographic region
                   is a grounded answer; no containment in a nearby landmark. */
                for(size_t i=0;i<g->ne;i++){
                    const SpEdge*e=g->edge+i;
                    if(e->a!=a||e->time!=q->time||e->negative||e->rel!=SP_AT||!sp_valid_node(g,e->b))continue;
                    SpSpan p={0};
                    if(sp_path(g,e->b,j,SP_IN,q->time,&p))
                        sp_add(r,g->node[j].label,NULL,sp_type_proof(g,j,q->time,sp_union(e->source,p)),0);
                }
            }
        }
        return;
    }
    /* Untyped location stays at the most specific explicit coordinate.
       A more general containing coordinate cannot displace it. */
    for(size_t i=0;i<g->ne;i++){
        const SpEdge*e=g->edge+i;
        if(e->a!=a||e->time!=q->time||e->negative||!sp_valid_node(g,e->b))continue;
        if(q->rel&&e->rel!=q->rel)continue;
        if(!q->rel&&e->rel==SP_HOME)continue;
        SpSpan pos={0},neg={0};sp_direct(g,a,e->b,e->rel,q->time,&pos,&neg);
        if(!sp_empty(neg))continue;
        bool specific=true;
        if(e->rel==SP_IN||e->rel==SP_HOME){
            for(size_t j=0;j<g->ne;j++){
                const SpEdge*x=g->edge+j;
                if(x->a!=a||x->b==e->b||x->rel!=e->rel||x->negative||x->time!=q->time)continue;
                SpSpan p={0};if(sp_path(g,x->b,e->b,SP_IN,q->time,&p)){specific=false;break;}
            }
        }
        if(!specific)continue;
        SpSpan value=e->rel==SP_IN||e->rel==SP_AT||e->rel==SP_HOME?g->node[e->b].label:e->phrase;
        sp_add(r,value,NULL,e->source,0);
    }
}
static void sp_inverse(const SpGraph*g,const SpQuery*q,size_t b,SpResult*r){
    for(size_t i=0;i<g->ne;i++){
        const SpEdge*e=g->edge+i;
        if(e->b!=b||e->time!=q->time||e->rel!=q->rel||e->negative||!sp_valid_node(g,e->a))continue;
        SpSpan pos={0},neg={0};sp_direct(g,e->a,b,e->rel,q->time,&pos,&neg);
        if(sp_empty(neg))sp_add(r,g->node[e->a].label,NULL,e->source,0);
    }
}
static void sp_relative(const SpGraph*g,const SpQuery*q,size_t a,size_t b,SpResult*r,char value[512]){
    SpRel found=SP_NONE;SpSpan proof={0};
    for(SpRel rel=SP_NEAR;rel<=SP_OPPOSITE;rel++){
        if(rel==SP_OUT||rel==SP_BETWEEN)continue;
        SpSpan p={0},pos={0},neg={0};
        sp_direct(g,a,b,rel,q->time,&pos,&neg);
        if(!sp_empty(neg))continue;
        if(!sp_path(g,a,b,rel,q->time,&p))continue;
        if(found&&found!=rel){r->conflict=true;return;}
        found=rel;proof=p;
    }
    if(!found)return;
    SpSpan name=g->node[b].label;const char*rel=sp_rel_label(found);
    if(!rel||sp_empty(name)||name.z-name.a>400)return;
    int n=snprintf(value,512,"%s %.*s",rel,(int)(name.z-name.a),name.a);
    if(n>0&&n<512)sp_add(r,(SpSpan){0},value,proof,0);
}
static void sp_movement(const Knowledge*k,const SpGraph*g,const SpQuery*q,size_t a,SpResult*r){
    SpWord w[SP_QUERY];size_t n=sp_words(q->verb,w,SP_QUERY);char v[80];SpTense t=0;
    if(n!=1||!sp_lemma(k,w,v,&t))return;
    size_t object=sp_empty(q->object)?SIZE_MAX:sp_find(g,q->object);
    if(!sp_empty(q->object)&&object==SIZE_MAX)return;
    for(size_t i=0;i<g->nm;i++){
        const SpMotion*m=g->motion+i;
        if(m->actor!=a||m->time!=q->time||!sp_generic(v,m->verb))continue;
        if(m->object!=object)continue;
        size_t id=q->origin?m->origin:m->dest;
        if(!sp_valid_node(g,id))continue;
        /* A direct object or a transfer recipient can be a person as well
           as a place; require an independently established spatial type. */
        if((q->origin?m->typed_origin:m->typed_dest)&&!sp_type_node(g,id,SP_PLACE,q->time))continue;
        SpSpan motion_proof=m->source;
        if((q->origin?m->typed_origin:m->typed_dest))motion_proof=sp_type_proof(g,id,q->time,motion_proof);
        if(q->type==SP_ANY||sp_type_node(g,id,q->type,q->time))sp_add(r,g->node[id].label,NULL,q->type==SP_ANY?motion_proof:sp_type_proof(g,id,q->time,motion_proof),0);
        else{
            for(size_t j=0;j<g->nn;j++)if(sp_type_node(g,j,q->type,q->time)){
                SpSpan p={0};if(sp_path(g,id,j,SP_IN,q->time,&p))
                    sp_add(r,g->node[j].label,NULL,sp_type_proof(g,j,q->time,sp_union(p,motion_proof)),0);
            }
        }
    }
}
bool reading_spatial_reason(const Knowledge*k,const char*body,const char*question,Evidence*e,bool*polar){
    *polar=false;
    if(!k||!body||!question||!chat_is_english(question)||e->n)return true;
    SpQuery q={0};if(!sp_query(k,question,&q))return true;
    SpGraph*g=calloc(1,sizeof(*g));if(!g)return false;
    const char*cur=body;SpSpan s;size_t seen=0;
    while(sp_sentence(&cur,&s)){
        if(++seen>CHAT_DOCUMENT_SEGMENTS){g->limited=true;break;}
        sp_read_sentence(k,g,s);
        if(g->limited)break;
    }
    SpResult r={0};char value[512]={0};
    if(!g->limited){
        size_t a=sp_find(g,q.a),b=sp_find(g,q.b);
        if(q.mode==SP_Q_INVERSE&&b!=SIZE_MAX)sp_inverse(g,&q,b,&r);
        else if(a!=SIZE_MAX){
            if(q.mode==SP_Q_POLAR&&b!=SIZE_MAX)sp_polar(g,&q,a,b,&r);
            else if(q.mode==SP_Q_RELATIVE&&b!=SIZE_MAX)sp_relative(g,&q,a,b,&r,value);
            else if(q.mode==SP_Q_WHERE)sp_where(g,&q,a,&r);
            else if(q.mode==SP_Q_MOTION)sp_movement(k,g,&q,a,&r);
        }
    }
    bool ok=sp_emit(e,&r,polar);free(g);return ok;
}

/* Existing spatial parser -> immutable HDS observations. Named coordinates
 * and explicit place classifications are independent of location edges;
 * a classification is not an assertion that a subject is there. */
static const char*const sp_hm_rel[]={"none","inside","at","on","near","adjacent","outside","north","south","east","west","northeast","northwest","southeast","southwest","above","below","left","right","front","behind","opposite","between","residence"};
static const char*const sp_hm_types[]={"any","city","town","country","state","province","region","county","district","continent","island","room","building","street","village","neighborhood","house","container","floor","place","park","school"};
static char*sp_owned(SpSpan s){return sp_empty(s)?NULL:chat_slice(s.a,(size_t)(s.z-s.a));}
static SpSpan sp_string(const char*s){return(SpSpan){s,s?s+strlen(s):NULL};}
static bool sp_hm_source(HmGraph*g,HmFrame*f,SpSpan proof,const char*body){
    if(sp_empty(proof))return true;
    f->source=sp_owned(proof);f->source_positioned=true;f->source_offset=(size_t)(proof.a-body);
    bool ok=f->source&&hm_graph_add(g,f);free(f->source);f->source=NULL;return ok;
}
static bool sp_hm_quote(SpSpan s){
    for(const char*p=s.a;p<s.z;p++)if(*p=='"'||(s.z-p>=3&&(!memcmp(p,"“",3)||!memcmp(p,"”",3))))return true;
    return false;
}
static HmTime sp_hm_time(SpTense t){return t==SP_PRESENT?HM_PRESENT:t==SP_PAST?HM_PAST:HM_TENSE_ANY;}
bool hm_observe_spatial(const Knowledge*k,const char*body,HmGraph*g){
    if(!k||!body||!g)return false;
    if(strlen(body)>CHAT_DOCUMENT_MAX)return true;
    SpGraph*x=calloc(1,sizeof*x);if(!x)return false;
    const char*p=body;SpSpan s;size_t seen=0;bool ok=true;
    while(sp_sentence(&p,&s)){
        if(++seen>CHAT_DOCUMENT_SEGMENTS){x->limited=true;break;}
        if(!sp_hm_quote(s))sp_read_sentence(k,x,s);
        if(x->limited)break;
    }
    if(x->limited){free(x);return true;}
    bool used[SP_NODES]={0};
    for(size_t j=0;j<x->ne;j++)if(sp_valid_node(x,x->edge[j].a)&&sp_valid_node(x,x->edge[j].b))
        used[x->edge[j].a]=used[x->edge[j].b]=true;
    for(size_t j=0;j<x->nm;j++){
        const SpMotion*m=x->motion+j;
        if(!sp_valid_node(x,m->actor)||(m->object!=SIZE_MAX&&!sp_valid_node(x,m->object))||
           (m->origin!=SIZE_MAX&&!sp_valid_node(x,m->origin))||(m->dest!=SIZE_MAX&&!sp_valid_node(x,m->dest)))continue;
        used[m->actor]=true;if(m->object!=SIZE_MAX)used[m->object]=true;
        if(m->origin!=SIZE_MAX)used[m->origin]=true;
        if(m->dest!=SIZE_MAX)used[m->dest]=true;
    }
    for(size_t j=0;j<x->nn&&ok;j++)if(used[j]&&sp_valid_node(x,j)){
        const SpNode*n=x->node+j;char*label=sp_owned(n->label);
        HmFrame f={0};f.relation=HM_SPATIAL;f.scope=HM_ASSERT;f.qualifier="spatial-node";f.predicate="entity";
        f.action=(char*)n->key;f.role[HM_SUBJECT]=label;
        ok=label&&sp_hm_source(g,&f,n->label_source,body);
        if(ok&&n->type!=SP_ANY&&!n->type_conflict){
            f.qualifier="spatial-type";f.predicate=(char*)sp_hm_types[n->type];
            for(SpTense t=SP_PRESENT;t<=SP_PAST&&ok;t++)if(!sp_empty(n->type_source[t-1])){
                f.tense=sp_hm_time(t);ok=sp_hm_source(g,&f,n->type_source[t-1],body);
            }
        }
        free(label);
    }
    for(size_t j=0;j<x->ne&&ok;j++){
        const SpEdge*e=x->edge+j;
        if(!sp_valid_node(x,e->a)||!sp_valid_node(x,e->b))continue;
        HmFrame f={0};f.relation=HM_SPATIAL;f.scope=HM_ASSERT;f.qualifier="spatial-edge";
        f.predicate=(char*)sp_hm_rel[e->rel];f.tense=sp_hm_time(e->time);f.negative=e->negative;
        f.role[HM_SUBJECT]=sp_owned(x->node[e->a].label);f.role[HM_OBJECT]=sp_owned(x->node[e->b].label);
        f.role[HM_COMPLEMENT]=sp_owned(e->phrase);
        ok=f.role[HM_SUBJECT]&&f.role[HM_OBJECT]&&f.role[HM_COMPLEMENT]&&sp_hm_source(g,&f,e->source,body);
        free(f.role[HM_SUBJECT]);free(f.role[HM_OBJECT]);free(f.role[HM_COMPLEMENT]);
    }
    for(size_t j=0;j<x->nm&&ok;j++){
        const SpMotion*m=x->motion+j;
        if(!sp_valid_node(x,m->actor)||(m->object!=SIZE_MAX&&!sp_valid_node(x,m->object))||
           (m->origin!=SIZE_MAX&&!sp_valid_node(x,m->origin))||(m->dest!=SIZE_MAX&&!sp_valid_node(x,m->dest)))continue;
        HmFrame f={0};f.relation=HM_SPATIAL;f.scope=HM_ASSERT;f.qualifier="spatial-motion";f.predicate=(char*)m->verb;
        f.tense=sp_hm_time(m->time);f.complement=(m->typed_origin?1u:0u)|(m->typed_dest?2u:0u);
        f.role[HM_SUBJECT]=sp_owned(x->node[m->actor].label);
        if(m->object!=SIZE_MAX)f.role[HM_OBJECT]=sp_owned(x->node[m->object].label);
        if(m->origin!=SIZE_MAX)f.role[HM_ORIGIN]=sp_owned(x->node[m->origin].label);
        if(m->dest!=SIZE_MAX)f.role[HM_DESTINATION]=sp_owned(x->node[m->dest].label);
        ok=f.role[HM_SUBJECT]&&(m->object==SIZE_MAX||f.role[HM_OBJECT])&&
          (m->origin==SIZE_MAX||f.role[HM_ORIGIN])&&(m->dest==SIZE_MAX||f.role[HM_DESTINATION])&&sp_hm_source(g,&f,m->source,body);
        for(size_t r=0;r<HM_ROLES;r++)free(f.role[r]);
    }
    free(x);return ok;
}
static bool sp_hm_frame(const HmFrame*f){
    return f->relation==HM_SPATIAL&&f->scope==HM_ASSERT&&!f->speech&&!f->japanese&&!f->modal&&!f->aspect&&f->qualifier&&f->predicate;
}
static SpSpan sp_hm_proof(const HmGraph*g,const HmFrame*f){
    if(!f->source||!*f->source)return(SpSpan){0};
    size_t z=strlen(g->body),n=strlen(f->source);
    if(f->source_positioned&&f->source_offset<=z&&n<=z-f->source_offset&&!memcmp(g->body+f->source_offset,f->source,n))
        return(SpSpan){g->body+f->source_offset,g->body+f->source_offset+n};
    const char*p=strstr(g->body,f->source);return p?(SpSpan){p,p+n}:(SpSpan){0};
}
static SpTense sp_hm_back_time(HmTime t){return t==HM_PRESENT?SP_PRESENT:t==HM_PAST?SP_PAST:0;}
static bool sp_hm_build(const HmGraph*g,SpGraph*x){
    x->strict=true;
    for(size_t j=0;j<g->n;j++){
        const HmFrame*f=g->v+j;if(!sp_hm_frame(f)||strcmp(f->qualifier,"spatial-node")||f->negative)continue;
        SpSpan label=sp_string(f->role[HM_SUBJECT]),proof=sp_hm_proof(g,f),unused={0};
        char key[SP_KEY];SpType type=SP_ANY;bool indef=false;
        if(sp_empty(proof)||!sp_key(label,key,&unused,&type,&indef)||!f->action||strcmp(key,f->action))continue;
        if(sp_find(x,label)!=SIZE_MAX)continue;
        if(x->nn==SP_NODES)return false;
        SpNode*n=x->node+x->nn++;strcpy(n->key,key);n->label=label;n->label_source=proof;
    }
    for(size_t j=0;j<g->n;j++){
        const HmFrame*f=g->v+j;if(!sp_hm_frame(f)||!strcmp(f->qualifier,"spatial-node")||!strcmp(f->qualifier,"space-axis"))continue;
        SpTense t=sp_hm_back_time(f->tense);SpSpan proof=sp_hm_proof(g,f);
        size_t a=sp_find(x,sp_string(f->role[HM_SUBJECT]));
        if(a==SIZE_MAX||!t||sp_empty(proof))continue;
        if(!strcmp(f->qualifier,"spatial-type")&&!f->negative){
            for(SpType ty=SP_CITY;ty<=SP_SCHOOL;ty++)if(!strcmp(f->predicate,sp_hm_types[ty])){
                SpNode*n=x->node+a;
                if(n->type&&n->type!=ty)n->type_conflict=true;
                else{n->type=ty;n->type_source[t-1]=proof;}break;
            }
        }else if(!strcmp(f->qualifier,"spatial-edge")){
            size_t b=sp_find(x,sp_string(f->role[HM_OBJECT]));if(b==SIZE_MAX)continue;
            for(SpRel rel=SP_IN;rel<=SP_HOME;rel++)if(!strcmp(f->predicate,sp_hm_rel[rel])){
                sp_edge(x,a,b,rel,t,f->negative,proof,sp_string(f->role[HM_COMPLEMENT]));break;
            }
        }else if(!strcmp(f->qualifier,"spatial-motion")&&!f->negative&&sp_move(f->predicate)&&strlen(f->predicate)<80&&f->complement<=3){
            size_t object=sp_find(x,sp_string(f->role[HM_OBJECT])),origin=sp_find(x,sp_string(f->role[HM_ORIGIN])),dest=sp_find(x,sp_string(f->role[HM_DESTINATION]));
            if((f->role[HM_OBJECT]&&object==SIZE_MAX)||(f->role[HM_ORIGIN]&&origin==SIZE_MAX)||(f->role[HM_DESTINATION]&&dest==SIZE_MAX))continue;
            sp_motion(x,a,object,origin,dest,f->predicate,t,proof,(f->complement&1)!=0,(f->complement&2)!=0);
        }
        if(x->limited)return false;
    }
    return true;
}
/* Containment and directional order are strict relations. An observed
 * cycle is not a reason to invent an arbitrary hierarchy. */
static bool sp_hm_cycle(const SpGraph*g,SpRel rel,SpTense time){
    for(size_t start=0;start<g->nn;start++){
        bool seen[SP_NODES]={0};size_t queue[SP_NODES],head=0,n=1;
        queue[0]=start;seen[start]=true;
        while(head<n){
            size_t a=queue[head++];
            for(size_t j=0;j<g->ne;j++){
                const SpEdge*e=g->edge+j;if(e->time!=time||e->negative)continue;
                size_t b=SIZE_MAX;
                if(e->a==a&&e->rel==rel)b=e->b;
                else if(e->b==a&&sp_reverse(e->rel)==rel)b=e->a;
                if(b==SIZE_MAX)continue;
                if(b==start)return true;
                if(!seen[b]){seen[b]=true;queue[n++]=b;}
            }
        }
    }
    return false;
}
bool hm_spatial_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar){
    if(!k||!g||!q||!out||!polar)return false;
    if(out->n||!g->body||strlen(q)>CHAT_TEXT_MAX||!chat_is_english(q))return true;
    *polar=false;if(g->limited)return true;
    SpQuery query={0};if(!sp_query(k,q,&query))return true;
    SpGraph*x=calloc(1,sizeof*x);if(!x)return false;
    if(!sp_hm_build(g,x)){free(x);return true;}
    if(sp_hm_cycle(x,SP_IN,query.time)||(query.rel&&sp_transitive(query.rel)&&query.rel!=SP_IN&&sp_hm_cycle(x,query.rel,query.time))){free(x);return true;}
    SpResult r={0};char value[512]={0};
    size_t a=sp_find(x,query.a),b=sp_find(x,query.b);
    if(query.mode==SP_Q_INVERSE&&b!=SIZE_MAX)sp_inverse(x,&query,b,&r);
    else if(a!=SIZE_MAX){
        if(query.mode==SP_Q_POLAR&&b!=SIZE_MAX)sp_polar(x,&query,a,b,&r);
        else if(query.mode==SP_Q_RELATIVE&&b!=SIZE_MAX)sp_relative(x,&query,a,b,&r,value);
        else if(query.mode==SP_Q_WHERE)sp_where(x,&query,a,&r);
        else if(query.mode==SP_Q_MOTION)sp_movement(k,x,&query,a,&r);
    }
    bool ok=sp_emit_ex(out,&r,polar,true);free(x);return ok;
}
