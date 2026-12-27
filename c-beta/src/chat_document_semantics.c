/* SPDX-License-Identifier: Apache-2.0 */
/* Source structure and descriptive relation extraction; no answer synthesis. */
#include "chat_internal.h"

#define DS_WORD_LIMIT 48000
#define DS_UNIT_LIMIT 4096
#define DS_QUERY_LIMIT 96
#define DS_KEY 64
typedef struct {const char *a,*z;char key[DS_KEY];bool capital,possessive;} DsWord;
typedef struct {int a,z,paragraph;const char *start,*end;bool question,heading;} DsUnit;
typedef struct {DsWord *w;DsUnit *u;int n,m,paragraphs;} DsDoc;
typedef enum {DS_NONE,DS_TOPIC,DS_CHARACTER,DS_PART,DS_TITLE,DS_DEFINE,DS_ATTRIBUTE,DS_KIND,DS_ALIAS,DS_DESCRIPTION} DsKind;
typedef struct {DsWord w[DS_QUERY_LIMIT];int n,a,z,property_a,property_z,paragraph;DsKind kind;bool past,person,object,plural;} DsQuestion;
typedef struct {int a,z,first,last;double score;bool tie;} DsAnswer;

static bool ds_in(const char *s,const char *list){
    size_t n=strlen(s);for(const char *p=list;*p;){const char *e=strchr(p,'|');if(!e)e=p+strlen(p);if((size_t)(e-p)==n&&!memcmp(s,p,n))return true;p=*e?e+1:e;}return false;
}
static bool ds_eq(const DsWord *a,const DsWord *b){
    if(!strcmp(a->key,b->key))return true;
    size_t x=strlen(a->key),y=strlen(b->key);
    if(x>3&&x==y+1&&a->key[x-1]=='s'&&!strncmp(a->key,b->key,y))return true;
    if(y>3&&y==x+1&&b->key[y-1]=='s'&&!strncmp(a->key,b->key,x))return true;
    return false;
}
static bool ds_function(const char *s){return ds_in(s,"a|an|the|and|or|of|in|at|on|to|by|with|from|for|as|is|are|was|were|be|been|being|have|has|had|does|did|do|this|that|these|those|it|he|she|they|his|her|their|its|we|you|our|i|my|but|not|what|who|which|how|when|where|there|here|also|some|all|other|than|then|about|more|most|one|two|could|would|should|can|will|may|might|must");}
static bool ds_article(const char *s){return ds_in(s,"a|an|the");}
static bool ds_copula(const char *s){return ds_in(s,"is|are|was|were");}
static bool ds_past(const char *s){return ds_in(s,"was|were|did|had");}
static bool ds_join(const char *s){return ds_in(s,"but|because|when|while|however|although|whereas|unless|if|which|who|that");}
static bool ds_docnoun(const char *s){return ds_in(s,"document|passage|story|article|text|report|paragraph|section|chapter|narrative|extract|piece|book|paper|reading");}
static bool ds_name_marker(const char *s){return ds_in(s,"named|called|known|nicknamed|entitled|titled");}
static bool ds_uncertain(const char *s){return ds_in(s,"not|never|no|neither|nor|isn't|wasn't|aren't|weren't|didn't|doesn't|don't|cannot|can't|may|might|could|would|should|if|unless|allegedly|probably|perhaps|possibly|suspected|supposed|alleged|claimed|claim|suggested|believed|believe|imagined|pretended|wanted|planned|former|previous|prospective|future|possible");}
static bool ds_gap(const DsWord *a,const DsWord *b,const char *punct){for(const char*p=a->z;p<b->a;p++)if(strchr(punct,*p))return true;return false;}
static bool ds_suffix(const char*s,const char*tail){size_t n=strlen(s),m=strlen(tail);return n>m&&!strcmp(s+n-m,tail);}
static bool ds_verb(const Knowledge *k,const DsWord *w){
    if(w->capital||ds_function(w->key))return ds_copula(w->key);
    return ds_in(w->key,"said|says|built|builds|made|makes|went|goes|ran|runs|lives|lived|came|comes|bought|buys|met|meets|found|finds|gave|gives|took|takes|works|worked|opened|opens|closed|closes|began|begins|ended|ends|died|dies|arrived|arrives|stands|stood|contains|includes|called|named|known|left|leaves|became|becomes|walked|walks|slept|sleeps|sat|sits")||
       ds_suffix(w->key,"ed")||ds_suffix(w->key,"ing")||(k&&k->lexicon&&lexical_verb_known(k,w->key,LX_BASE|LX_THIRD|LX_PAST|LX_PART|LX_ING));
}
static const char *ds_token(const char *p,DsWord *w){
    memset(w,0,sizeof(*w));w->a=p;w->capital=isupper((unsigned char)*p)!=0;
    while(isalnum((unsigned char)*p)||((*p=='-'||*p=='\'')&&isalnum((unsigned char)p[1]))||((*p=='.'||*p==',')&&p>w->a&&isdigit((unsigned char)p[-1])&&isdigit((unsigned char)p[1])))p++;
    w->z=p;size_t n=(size_t)(p-w->a);if(n>=DS_KEY)n=DS_KEY-1;for(size_t i=0;i<n;i++)w->key[i]=(char)tolower((unsigned char)w->a[i]);
    if(n>2&&!strcmp(w->key+n-2,"'s")){w->possessive=true;w->key[n-2]=0;}
    return p;
}
static bool ds_push_unit(const Knowledge*k,DsDoc*d,int a,int z,int para,const char *start,const char *end,bool question,bool line){
    if(a>=z)return true;
    if(d->m>=DS_UNIT_LIMIT)return false;
    bool heading=false;
    if(line&&!question&&z-a<=14){
        bool verb=false;for(int i=a;i<z;i++)if(ds_verb(k,d->w+i)&&!d->w[i].capital)verb=true;
        const char *p=start;while(p<d->w[a].a&&isspace((unsigned char)*p))p++;
        bool marked=p<end&&*p=='#';
        bool label=ds_in(d->w[a].key,"title|chapter|section|part|heading|topic|subject")&&a+1<z&&ds_gap(d->w+a,d->w+a+1,":");
        bool allcaps=true;for(int i=a;i<z;i++)if(!d->w[i].capital&&!ds_function(d->w[i].key))allcaps=false;
        heading=marked||label||(!verb&&allcaps);
    }
    d->u[d->m++]=(DsUnit){a,z,para,start,end,question,heading};return true;
}
static void ds_free(DsDoc*d){free(d->w);free(d->u);memset(d,0,sizeof(*d));}
static bool ds_parse(const Knowledge*k,const char*s,DsDoc*d){
    size_t bytes=strlen(s);if(!bytes||bytes>CHAT_DOCUMENT_MAX)return true;
    size_t cap=bytes+1;if(cap>DS_WORD_LIMIT)cap=DS_WORD_LIMIT;
    d->w=calloc(cap,sizeof(*d->w));d->u=calloc(DS_UNIT_LIMIT,sizeof(*d->u));if(!d->w||!d->u)return false;
    int a=0,para=0;const char*start=s;
    for(const char*p=s;*p;){
        if(isalnum((unsigned char)*p)){if(d->n>=(int)cap)return false;p=ds_token(p,d->w+d->n++);continue;}
        if(*p=='.'||*p=='?'||*p=='!'||*p=='\n'){
            bool newline=*p=='\n',question=*p=='?';const char*end=p+(newline?0:1);
            if(!ds_push_unit(k,d,a,d->n,para,start,end,question,newline))return false;
            a=d->n;
            if(newline){const char*next=p+1;while(*next==' '||*next=='\t'||*next=='\r')next++;if(*next=='\n'){para++;p=next+1;while(*p=='\n'||*p=='\r')p++;start=p;continue;}}
            p++;start=p;continue;
        }
        p++;
    }
    const char*end=s+bytes;
    if(!ds_push_unit(k,d,a,d->n,para,start,end,false,true))return false;
    d->paragraphs=para+1;return true;
}
static bool ds_qhas(const DsQuestion*q,const char*list){for(int i=0;i<q->n;i++)if(ds_in(q->w[i].key,list))return true;return false;}
static int ds_ord(const char*s){
    if(ds_in(s,"first|opening|initial|beginning|start|1|1st"))return 0;
    if(ds_in(s,"second|2|2nd"))return 1;
    if(ds_in(s,"third|3|3rd"))return 2;
    if(ds_in(s,"fourth|4|4th"))return 3;
    if(ds_in(s,"fifth|5|5th"))return 4;
    if(ds_in(s,"last|final|closing|end"))return -2;
    return -1;
}
static bool ds_question(const char*s,DsQuestion*q){
    memset(q,0,sizeof(*q));q->a=q->z=q->property_a=q->property_z=q->paragraph=-1;
    for(const char*p=s;*p;){if(isalnum((unsigned char)*p)){if(q->n==DS_QUERY_LIMIT)return false;p=ds_token(p,q->w+q->n++);}else p++;}
    if(q->n<2)return false;
    if(!ds_in(q->w[0].key,"what|who|which|describe|summarize|summary|tell"))return false;
    bool doc=false;for(int i=0;i<q->n;i++)if(ds_docnoun(q->w[i].key))doc=true;
    for(int i=0;i<q->n;i++)if(ds_copula(q->w[i].key)){q->past=ds_past(q->w[i].key);break;}
    bool topic=ds_qhas(q,"about|topic|theme|summary|summarize|focus|subject|message|idea|overview|point");
    bool central=ds_qhas(q,"main|central|primary|principal|key|overall|primarily|mostly");
    bool who=!strcmp(q->w[0].key,"who");
    if(doc&&((who&&(topic||central))||(ds_qhas(q,"character|characters|protagonist|protagonists|hero|heroes|heroine|heroines")&&(central||ds_qhas(q,"story|narrative|book"))))){
        q->kind=DS_CHARACTER;q->plural=ds_qhas(q,"characters|people|protagonists|heroes|heroines|are|were");return true;
    }
    if(who&&doc&&topic)return false;
    if(doc&&ds_qhas(q,"title|headline|heading")&&!ds_qhas(q,"named|called")){q->kind=DS_TITLE;return true;}
    for(int i=0;i<q->n;i++){
        int j=ds_ord(q->w[i].key);if(j==-1)continue;
        bool modifies=false;
        if(i+1<q->n&&ds_docnoun(q->w[i+1].key))modifies=true;
        if(i>0&&ds_docnoun(q->w[i-1].key))modifies=true;
        if((ds_in(q->w[i].key,"beginning|start|end")&&(doc||ds_qhas(q,"happen|happened|occur|occurred"))))modifies=true;
        if(modifies){q->paragraph=j;break;}
    }
    if(q->paragraph!=-1&&(topic||ds_qhas(q,"happen|happened|occur|occurred|describe|described|say|said|discuss|discussed|mention|mentioned|explain|explained"))){
        q->kind=DS_PART;q->object=ds_qhas(q,"happen|happened|occur|occurred")&&!ds_qhas(q,"paragraph|section|chapter");return true;
    }
    if(doc&&ds_qhas(q,"say|said|describe|described|mention|mentioned|tell")&&ds_qhas(q,"about")){
        for(int i=1;i+1<q->n;i++)if(!strcmp(q->w[i].key,"about")){
            q->kind=DS_DESCRIPTION;q->a=i+1;q->z=q->n;while(q->a<q->z&&ds_article(q->w[q->a].key))q->a++;return q->a<q->z&&q->z-q->a<=10;
        }
    }
    if((doc&&(topic||central))||ds_in(q->w[0].key,"summarize|summary")||(q->n<=5&&ds_qhas(q,"main|central")&&ds_qhas(q,"idea|theme|point|topic"))){
        q->kind=DS_TOPIC;return true;
    }

    int cop=-1;for(int i=1;i<q->n;i++)if(ds_copula(q->w[i].key)){cop=i;break;}
    if(cop<0){
        /* Bare "Describe X" and "Tell me about X": only explicit definitions. */
        if(!strcmp(q->w[0].key,"describe")){q->kind=DS_DESCRIPTION;q->a=1;q->z=q->n;}
        else if(q->n>3&&!strcmp(q->w[0].key,"tell")&&!strcmp(q->w[1].key,"me")&&!strcmp(q->w[2].key,"about")){q->kind=DS_DESCRIPTION;q->a=3;q->z=q->n;}
        else return false;
    }else{
        q->person=!strcmp(q->w[0].key,"who");
        q->plural=ds_in(q->w[cop].key,"are|were");
        q->past=ds_past(q->w[cop].key);
        if(cop+1>=q->n)return false;
        q->a=cop+1;q->z=q->n;
        /* "What kind/type of [class] is [entity]?" */
        if(cop>3&&ds_in(q->w[1].key,"kind|type|sort")&&!strcmp(q->w[2].key,"of")){q->kind=DS_KIND;q->property_a=3;q->property_z=cop;}
        else if(cop>1){
            /* Specific labels in front of copula require matching the same
             * explicit property; do not recast arbitrary verbal questions. */
            if(cop==2&&ds_in(q->w[1].key,"color|colour|shape|size|age|name|title|occupation|job|role|material|language|nationality|species|temperature|weight|mass|length|population|capital|height|width|location|address|nickname")){q->kind=DS_ATTRIBUTE;q->property_a=1;q->property_z=2;}
            else return false;
        }else{
            q->kind=DS_DEFINE;
            if(ds_in(q->w[q->n-1].key,"called|named|known")||(!strcmp(q->w[q->n-1].key,"as")&&q->n>3&&!strcmp(q->w[q->n-2].key,"known"))){q->kind=DS_ALIAS;q->z=q->n-1;if(!strcmp(q->w[q->n-1].key,"as"))q->z--;if(q->z>q->a&&!strcmp(q->w[q->z-1].key,"also"))q->z--;}
            else if(ds_in(q->w[q->n-1].key,"like")){q->kind=DS_DESCRIPTION;q->z--;}
            else if(ds_in(q->w[q->a].key,"the")&&q->a+2<q->z&&ds_in(q->w[q->a+1].key,"name|title|color|colour|shape|job|occupation|role|material|language|nationality|species|temperature|weight|mass|length|population|capital|height|width|location|address|nickname")&&!strcmp(q->w[q->a+2].key,"of")){
                q->kind=DS_ATTRIBUTE;q->property_a=q->a+1;q->property_z=q->a+2;q->a+=3;
            }else{
                for(int i=q->a;i<q->z;i++)if(q->w[i].possessive){
                    if(i+1>=q->z)return false;
                    q->kind=DS_ATTRIBUTE;q->property_a=i+1;q->property_z=q->z;q->z=i+1;break;
                }
            }
        }
    }
    while(q->a<q->z&&ds_article(q->w[q->a].key))q->a++;
    if(q->a>=q->z||q->z-q->a>10)return false;
    if(ds_in(q->w[q->a].key,"he|she|it|they|we|you|this|that|there")||ds_qhas(q,"before|after|during|why|happen|happened|occur|occurred"))return false;
    return true;
}
static bool ds_match_phrase(const DsWord*w,int a,int z,const DsWord*q,int x,int y){
    while(a<z&&ds_article(w[a].key))a++;
    while(x<y&&ds_article(q[x].key))x++;
    if(z-a!=y-x||a>=z)return false;
    for(;a<z;a++,x++)if(!ds_eq(w+a,q+x))return false;
    return true;
}
static bool ds_subject(const DsDoc*d,int a,int z,const DsQuestion*q){return ds_match_phrase(d->w,a,z,q->w,q->a,q->z);}
static bool ds_property(const DsDoc*d,int a,int z,const DsQuestion*q){return q->property_a>=0&&ds_match_phrase(d->w,a,z,q->w,q->property_a,q->property_z);}
static bool ds_asserted(const DsDoc*d,int unit){
    const DsUnit*u=d->u+unit;if(u->question)return false;
    for(int i=u->a;i<u->z;i++)if(ds_uncertain(d->w[i].key))return false;
    return true;
}
static bool ds_pick(const DsDoc*d,DsAnswer*b,int a,int z,int first,int last,double score){
    if(a>=z||a<0||z>d->n||first<0||last>=d->m||first>last)return true;
    
    while(z>a&&ds_in(d->w[z-1].key,"and|or|also|then"))z--;
    if(z<=a)return true;
    if(b->a<0||score>b->score+.2){*b=(DsAnswer){a,z,first,last,score,false};return true;}
    if(fabs(score-b->score)<=.2){
        if(a==b->a&&z==b->z)return true;
        if(ds_match_phrase(d->w,a,z,d->w,b->a,b->z))return true;
        b->tie=true;
    }
    return true;
}
static int ds_description_end(const Knowledge*k,const DsDoc*d,int a,int z){
    int j=a;for(;j<z&&j<a+28;j++){
        if(j>a&&ds_gap(d->w+j-1,d->w+j,",;:!?"))break;
        if(j>a&&ds_join(d->w[j].key))break;
        if(j>a&&ds_copula(d->w[j].key))break;
        if(j>a&&ds_in(d->w[j].key,"in|at|on|from|during|before|after")&&j>a+1)break;
        if(j>a&&ds_verb(k,d->w+j)&&ds_suffix(d->w[j].key,"ed")&&!ds_in(d->w[j].key,"called|named|known")&&j>a+1)break;
    }
    return j;
}
static bool ds_name_value(const DsWord*w,int a,int z){
    if(a>=z||(!w[a].capital&&ds_in(w[a].key,"home|back|inside|outside|indoors|outdoors|upstairs|downstairs|up|down|in|out|over|off|again|there|here|away|forward|together")))return false;
    for(int i=a;i<z;i++)if(ds_in(w[i].key,"to|from|by|during|before|after")||ds_copula(w[i].key))return false;
    return true;
}
static bool ds_class_in(const DsDoc*d,int a,int z,const DsQuestion*q){
    if(q->property_a<0)return false;
    int n=q->property_z-q->property_a;
    for(int i=a;i+n<=z;i++)if(ds_property(d,i,i+n,q))return true;
    return false;
}
static bool ds_person_span(const DsDoc*d,int a,int z){
    if(a>=z)return false;
    for(int i=a;i<z;i++)if(d->w[i].capital&&!ds_function(d->w[i].key))return true;
    for(int i=a;i<z;i++)if(ds_in(d->w[i].key,"person|man|woman|boy|girl|child|doctor|teacher|farmer|king|queen|officer|worker|student|author|scientist|engineer|artist|mother|father|friend|sister|brother|husband|wife|actor|director|captain|leader|president|minister|manager|carpenter|lawyer|nurse|pilot|driver|sailor|firefighter|farmer|musician|merchant|baker|cook|soldier|policeman|policewoman"))return true;
    return false;
}
static bool ds_attr_label(const DsQuestion*q,const char*list){return q->property_a>=0&&q->property_z==q->property_a+1&&ds_in(q->w[q->property_a].key,list);}
static bool ds_color(const DsWord*w,int a,int z){
    for(int i=a;i<z;i++)if(ds_in(w[i].key,"red|orange|yellow|green|blue|indigo|violet|purple|pink|brown|white|black|gray|grey|silver|gold|golden|beige|tan|turquoise|teal|navy|cream|maroon|magenta|cyan|crimson|scarlet|amber|lavender"))return true;
    return false;
}
/* Attribute names are exact; implicit color/name is licensed only by its own
 * grammatical construction. No substitution of related dimensions. */
static bool ds_attribute_value(const DsDoc*d,const DsQuestion*q,int a,int z,bool explicit_label){
    if(a>=z)return false;
    if(ds_attr_label(q,"name|title|nickname"))return ds_name_value(d->w,a,z);
    if(ds_attr_label(q,"color|colour"))return ds_color(d->w,a,z);
    return explicit_label;
}
static bool ds_prop_subject(const DsDoc*d,int a,int p,const DsQuestion*q){
    if(q->property_a<0)return false;
    for(int i=a+1;i<p;i++){
        if(d->w[i-1].possessive&&ds_subject(d,a,i,q)&&ds_property(d,i,p,q))return true;
        if(!strcmp(d->w[i].key,"of")&&ds_property(d,a,i,q)&&ds_subject(d,i+1,p,q))return true;
    }
    return false;
}
static bool ds_previous_subject(const DsDoc*d,int j,const DsQuestion*q,const char*pronoun){
    if(j<1||d->u[j-1].paragraph!=d->u[j].paragraph||!ds_asserted(d,j-1)||d->u[j-1].heading)return false;
    const DsUnit*v=d->u+j-1;
    for(int p=v->a+1;p<v->z;p++)if(ds_copula(d->w[p].key)&&ds_subject(d,v->a,p,q)){
        int e=p+1;if(e>=v->z)return false;
        /* The immediately prior definition explicitly introduces exactly
         * this entity. A second named referent would make a pronoun unsafe. */
        for(int i=e;i<v->z;i++)if(d->w[i].capital&&!ds_function(d->w[i].key))return false;
        if(ds_in(pronoun,"his|her")&&!ds_person_span(d,e,v->z))return false;
        if(!strcmp(pronoun,"its")&&ds_person_span(d,e,v->z))return false;
        if(!strcmp(pronoun,"their")&&!q->plural)return false;
        return true;
    }
    return false;
}
static void ds_definition(const Knowledge*k,const DsDoc*d,const DsQuestion*q,DsAnswer*b){
    int headed=-1;
    for(int j=0;j<d->m;j++){
        const DsUnit*u=d->u+j;int a=u->a,z=u->z;
        if(u->heading){headed=ds_subject(d,a,z,q)?j:-1;continue;}
        if(headed>=0&&u->paragraph>d->u[headed].paragraph+1)headed=-1;
        if(!ds_asserted(d,j))continue;
        for(int p=a+1;p<z;p++){
            if(ds_copula(d->w[p].key)){
                int right=p+1;
                if(q->past!=ds_past(d->w[p].key)&&q->kind!=DS_DESCRIPTION)continue;
                bool subject=ds_subject(d,a,p,q);
                bool explicit_label=ds_prop_subject(d,a,p,q);
                if(q->kind==DS_ATTRIBUTE){
                    if(explicit_label){int e=ds_description_end(k,d,right,z);if(ds_attribute_value(d,q,right,e,true))ds_pick(d,b,right,e,j,j,12);}
                    else if(subject&&ds_attr_label(q,"color|colour")&&ds_color(d->w,right,ds_description_end(k,d,right,z))){
                        int c=right;if(c<z&&ds_in(d->w[c].key,"colored|coloured|painted"))c++;
                        int e=ds_description_end(k,d,c,z);if(ds_color(d->w,c,e))ds_pick(d,b,c,e,j,j,10);
                    }else if(subject&&ds_attr_label(q,"name|title|nickname")&&right<z&&ds_name_marker(d->w[right].key)){
                        int c=right+1;if(c<z&&!strcmp(d->w[c].key,"as"))c++;int e=ds_description_end(k,d,c,z);
                        if(ds_name_value(d->w,c,e))ds_pick(d,b,c,e,j,j,11);
                    }
                    /* An attribute within an explicit entity section may
                     * omit repeated entity name: "Mass is 7 kg." */
                    if(headed>=0&&ds_property(d,a,p,q)){int e=ds_description_end(k,d,right,z);if(ds_attribute_value(d,q,right,e,true))ds_pick(d,b,right,e,headed,j,10);}
                    if(p>a+1&&ds_in(d->w[a].key,"its|his|her|their")&&ds_property(d,a+1,p,q)&&ds_previous_subject(d,j,q,d->w[a].key)){
                        int e=ds_description_end(k,d,right,z);if(ds_attribute_value(d,q,right,e,true))ds_pick(d,b,right,e,j-1,j,10);
                    }
                }else if(q->kind==DS_ALIAS){
                    if(subject&&right<z&&ds_in(d->w[right].key,"also"))right++;
                    if(subject&&right<z&&ds_name_marker(d->w[right].key)){
                        int c=right+1;if(c<z&&!strcmp(d->w[c].key,"as"))c++;int e=ds_description_end(k,d,c,z);
                        if(ds_name_value(d->w,c,e))ds_pick(d,b,c,e,j,j,12);
                    }
                }else{
                    int e=ds_description_end(k,d,right,z);
                    bool direct=subject;
                    /* Heading-scoped pronoun is admissible only in the
                     * first descriptive sentence under that heading. */
                    bool section_subject=headed>=0&&j==headed+1&&p==a+1&&ds_in(d->w[a].key,"it|he|she|they");
                    if((direct||section_subject)&&right<e&&!ds_name_marker(d->w[right].key)&&
                        (q->kind!=DS_KIND||ds_class_in(d,right,e,q))&&(!q->person||ds_person_span(d,right,e))){
                        ds_pick(d,b,right,e,section_subject?headed:j,j,direct?12:10);
                    }
                    /* Inverse explicit identifying copula, not arbitrary
                     * relation or an inferred role. */
                    if((q->kind==DS_DEFINE||q->kind==DS_DESCRIPTION)&&ds_subject(d,right,e,q)&&a<p&&(!q->person||ds_person_span(d,a,p))){
                        ds_pick(d,b,a,p,j,j,11);
                    }
                }
            }
            /* Possession/property-value construction with exact subject and
             * attribute label, avoiding generic "has" object guesses. */
            if(q->kind==DS_ATTRIBUTE&&ds_in(d->w[p].key,"has|have|had")&&q->past==ds_past(d->w[p].key)&&ds_subject(d,a,p,q)){
                int c=p+1;while(c<z&&ds_article(d->w[c].key))c++;
                for(int h=c+1;h<z;h++)if(ds_in(d->w[h].key,"of|equal")&&ds_property(d,c,h,q)){
                    int v=h+1;if(v<z&&!strcmp(d->w[v].key,"to"))v++;
                    int e=ds_description_end(k,d,v,z);if(ds_attribute_value(d,q,v,e,true))ds_pick(d,b,v,e,j,j,12);
                    break;
                }
            }
            /* Colon labels: exact heading and exact key. */
            if(headed>=0&&ds_gap(d->w+p-1,d->w+p,":")&&q->kind==DS_ATTRIBUTE&&ds_property(d,a,p,q)&&ds_attribute_value(d,q,p,z,true)){
                ds_pick(d,b,p,z,headed,j,11);
            }
            if(q->kind==DS_ATTRIBUTE&&ds_gap(d->w+p-1,d->w+p,":")&&ds_prop_subject(d,a,p,q)&&ds_attribute_value(d,q,p,z,true)){
                ds_pick(d,b,p,z,j,j,12);
            }
            /* Named entity / descriptive apposition between commas. */
            if(ds_gap(d->w+p-1,d->w+p,",(")){
                bool paren=ds_gap(d->w+p-1,d->w+p,"(");
                int e=p+1;while(e<z&&!ds_gap(d->w+e-1,d->w+e,paren?")":","))e++;
                if(e<z){
                    if((q->kind==DS_DEFINE||q->kind==DS_DESCRIPTION||q->kind==DS_KIND)&&ds_subject(d,a,p,q)&&
                       (ds_article(d->w[p].key)||ds_person_span(d,p,e))&&
                       (q->kind!=DS_KIND||ds_class_in(d,p,e,q))&&(!q->person||ds_person_span(d,p,e))){
                        ds_pick(d,b,p,e,j,j,13);
                    }
                    if((q->kind==DS_DEFINE||q->kind==DS_DESCRIPTION)&&ds_subject(d,p,e,q)&&(!q->person||ds_person_span(d,a,p))){
                        ds_pick(d,b,a,p,j,j,12);
                    }
                }
            }
            /* "Entity, also known as Alias" or "Entity called Alias". */
            if(q->kind==DS_ALIAS||ds_attr_label(q,"name|title|nickname")){
                int l=p;if(l>a&&!strcmp(d->w[l-1].key,"also"))l--;
                if(ds_name_marker(d->w[p].key)&&ds_subject(d,a,l,q)){
                    int c=p+1;if(c<z&&!strcmp(d->w[c].key,"as"))c++;int e=ds_description_end(k,d,c,z);
                    if(ds_name_value(d->w,c,e))ds_pick(d,b,c,e,j,j,11);
                }
            }
        }
    }
}
typedef struct {const char *key;int count,paragraphs,last_unit,last_paragraph;} DsCount;
typedef struct {DsCount *entries;size_t size;} DsCounts;
static size_t ds_hash(const char *s){size_t h=2166136261u;for(;*s;s++)h=(h^(unsigned char)*s)*16777619u;return h;}
static DsCount *ds_count_slot(const DsCounts*c,const char*key){
    size_t ix=ds_hash(key)&(c->size-1);for(size_t k=0;k<c->size;k++){
        DsCount *entry=c->entries+ix;if(!entry->key||!strcmp(entry->key,key))return entry;
        ix=(ix+1)&(c->size-1);
    }return NULL;
}
static bool ds_counts_init(const DsDoc*d,DsCounts*c){
    size_t size=16;while(size<(size_t)d->n*2u)size*=2u;
    c->entries=calloc(size,sizeof(*c->entries));if(!c->entries)return false;c->size=size;
    for(int j=0;j<d->m;j++){
        const DsUnit*u=d->u+j;if(u->heading||!ds_asserted(d,j))continue;
        for(int i=u->a;i<u->z;i++){
            const char *key=d->w[i].key;if(ds_function(key)||strlen(key)<3)continue;
            DsCount *e=ds_count_slot(c,key);if(!e)continue;
            if(!e->key){e->key=key;e->last_unit=-1;e->last_paragraph=-1;}
            if(e->last_unit!=j){e->count++;e->last_unit=j;}
            if(e->last_paragraph!=u->paragraph){e->paragraphs++;e->last_paragraph=u->paragraph;}
        }
    }return true;
}
static void ds_topic(const DsDoc*d,const DsQuestion*q,DsAnswer*b){
    int para=q->paragraph;if(para==-2)para=d->paragraphs-1;
    int first=-1,last=-1;
    for(int j=0;j<d->m;j++)if(!d->u[j].heading&&ds_asserted(d,j)&&(para<0||d->u[j].paragraph==para)){
        if(first<0)first=j;
        last=j;
    }
    if(first<0)return;
    /* Explicit event ordering concerns document position, not an inferred
     * temporal relation. Return exactly the initial/final event sentence. */
    if(q->kind==DS_PART&&q->object){
        int j=q->paragraph==-2?last:first;
        while(j>=0&&(d->u[j].heading||!ds_asserted(d,j)))j--;
        if(j<0)return;
        ds_pick(d,b,d->u[j].a,d->u[j].z,j,j,1);return;
    }
    DsCounts counts={0};if(!ds_counts_init(d,&counts))return;
    for(int j=first;j<=last;j++){
        const DsUnit*u=d->u+j;if(u->heading||!ds_asserted(d,j)||(para>=0&&u->paragraph!=para))continue;
        int content=0;double score=0;
        for(int i=u->a;i<u->z;i++){
            const DsWord*w=d->w+i;if(ds_function(w->key)||strlen(w->key)<3)continue;
            bool duplicate=false;for(int h=u->a;h<i&&h<u->a+256;h++)if(ds_eq(d->w+h,w))duplicate=true;
            if(duplicate)continue;
            const DsCount *entry=ds_count_slot(&counts,w->key);
            int paragraphs=entry?entry->paragraphs:0,repeat=entry?entry->count:0;content++;
            score+=1.0+(repeat>1?(double)(repeat-1)*1.5:0)+(paragraphs>1?(double)(paragraphs-1)*1.5:0);
        }
        if(content<2)continue;
        score=score/sqrt((double)content)+((j==first)?2.5:0)+((j==last)?0.2:0);
        /* Explicit overview/topic-first sentence can dominate a verbose
         * detail sentence; repetitive concepts reward cross-paragraph scope. */
        ds_pick(d,b,u->a,u->z,j,j,score);
    }
    free(counts.entries);
}
static void ds_title(const DsDoc*d,DsAnswer*b){
    for(int j=0;j<d->m;j++){
        const DsUnit*u=d->u+j;if(u->question)continue;
        int a=u->a,z=u->z;
        if(a+1<z&&ds_in(d->w[a].key,"title|headline|heading")&&ds_gap(d->w+a,d->w+a+1,":"))ds_pick(d,b,a+1,z,j,j,12);
        else if(j==0&&u->heading&&!ds_in(d->w[a].key,"chapter|section|part"))ds_pick(d,b,a,z,j,j,10);
    }
}
static void ds_characters(const DsDoc*d,const DsQuestion*q,DsAnswer*b){
    if(q->plural)return; /* require uniquely foregrounded character. */
    for(int j=0;j<d->m;j++){
        const DsUnit*u=d->u+j;
        if(u->heading||!ds_asserted(d,j))continue;
        int a=u->a,z=u->z;
        while(a<z&&ds_article(d->w[a].key))a++;
        if(a>=z||!d->w[a].capital||ds_function(d->w[a].key)||ds_in(d->w[a].key,"once|one|then|suddenly|later|first|today|yesterday|tomorrow|on|in|at|after|before|early|finally|years"))continue;
        int e=a+1;while(e<z&&d->w[e].capital&&!ds_function(d->w[e].key)&&!ds_gap(d->w+e-1,d->w+e,",;"))e++;
        int heads=0,mentions=0,first=-1,last=-1;
        for(int t=0;t<d->m;t++)if(!d->u[t].heading&&ds_asserted(d,t)){
            const DsUnit*v=d->u+t;int len=e-a;
            for(int h=v->a;h+len<=v->z;h++)if(ds_match_phrase(d->w,h,h+len,d->w,a,e)){
                mentions++;if(h==v->a)heads++;
                if(first<0)first=t;
                last=t;
                break;
            }
        }
        if(heads<2||mentions<2)continue;
        /* Subject occurrence is the ranking dimension. Equal head
         * distributions are not resolved by object mentions or formatting. */
        ds_pick(d,b,a,e,first,last,(double)heads);
    }
}
bool reading_document_semantics(const Knowledge*k,const char*body,const char*question,Evidence*out){
    if(!body||!question||!out)return false;
    DsQuestion q;if(!ds_question(question,&q))return true;
    DsDoc d={0};if(!ds_parse(k,body,&d)){ds_free(&d);return false;}
    DsAnswer best={.a=-1,.z=-1};
    if(q.kind==DS_TOPIC||q.kind==DS_PART)ds_topic(&d,&q,&best);
    else if(q.kind==DS_TITLE)ds_title(&d,&best);
    else if(q.kind==DS_CHARACTER)ds_characters(&d,&q,&best);
    else ds_definition(k,&d,&q,&best);
    bool ok=true;
    if(best.a>=0&&!best.tie){
        int start=best.a;
        if(q.kind!=DS_TITLE&&q.kind!=DS_TOPIC&&q.kind!=DS_PART&&q.kind!=DS_ALIAS&&!ds_attr_label(&q,"name|title|nickname")&&start+1<best.z&&ds_article(d.w[start].key))start++;
        const char*a=d.w[start].a,*z=d.w[best.z-1].z;
        if(q.kind==DS_TOPIC||q.kind==DS_PART){const DsUnit*u=d.u+best.first;if(best.z==u->z)z=u->end;}
        const char*p=d.u[best.first].start,*e=d.u[best.last].end;
        char *value=chat_slice(a,(size_t)(z-a)),*proof=chat_slice(p,(size_t)(e-p));
        ok=value&&proof&&evidence_add(out,value,"提示資料の段落・記述関係座標",proof,"reading-document-semantics-v1");
        free(value);free(proof);
    }
    ds_free(&d);return ok;
}
