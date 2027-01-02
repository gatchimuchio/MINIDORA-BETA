/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_repair.h"
#include "chat_next_relation_private.h"

/* Source-profile operations.  Unlike an enumerated valency catalog this
 * derives a request's predicate, subject, object and adjunct coordinates
 * independently of the particular lexical verb.  Every answer span is
 * borrowed from the source.  The caller retains the decision authority.
 * A ranked, complete grammatical alignment is required; lexical overlap
 * alone never makes a proposition true. */
#define SP_IS NRX_IS
#define SP_MAX 256u
#define SP_ABSENT SIZE_MAX
#define SP_FORMS (LX_BASE|LX_THIRD|LX_PAST|LX_PART|LX_ING)
bool reading_next_discourse_scope(const char*);

typedef enum {SP_NONE,SP_OBJECT,SP_SUBJECT,SP_TIME,SP_PLACE,SP_CAUSE,
              SP_MANNER,SP_QUANTITY,SP_AGE,SP_DURATION,SP_DESCRIPTION,
              SP_CLASS,SP_NAME,SP_POLAR,SP_PROPERTY,SP_POSSESSOR} SpWant;
typedef enum {SP_TENSE_ANY,SP_TENSE_PAST,SP_TENSE_PRESENT,SP_TENSE_FUTURE} SpTense;
typedef struct {size_t a,z;} SpSpan;
typedef struct {NrxTokens t;size_t start,aux,pivot;SpSpan subject,object,head;
    SpWant want;SpTense tense;bool cop,passive,progressive,neg,modal,subject_gap,reference,complement;
    char prep[32],lemma[80];} SpQuery;
typedef struct {NrxTokens t;const char*a,*z;} SpClause;
typedef struct {size_t verb,first,after,left,right;SpSpan subject,object;
    bool passive,progressive,negative,cop,uncertain;SpTense tense;} SpEvent;
typedef struct {char *value,*source,*context;int rank;bool found,conflict,failed,polar;} SpPick;
static bool sp_empty(SpSpan r){return r.a>=r.z;}
static size_t sp_len(SpSpan r){return sp_empty(r)?0:r.z-r.a;}
static bool sp_eq(const char*a,const char*b){return a&&b&&!strcmp(a,b);}
static bool sp_det(const char*s){return SP_IS(s,"the","a","an","some","any","that","this","these","those");}
static bool sp_personal(const char*s){return SP_IS(s,"i","me","my","mine","we","us","our","ours","you","your","yours","he","him","his","she","her","hers","it","its","they","them","their","theirs","himself","herself","itself","themselves");}
static int sp_refgroup(const char*s){
    if(SP_IS(s,"he","him","his","himself"))return 1;
    if(SP_IS(s,"she","her","hers","herself"))return 2;
    if(SP_IS(s,"it","its","itself"))return 3;
    if(SP_IS(s,"they","them","their","theirs","themselves"))return 4;
    if(SP_IS(s,"i","me","my","mine"))return 5;
    if(SP_IS(s,"we","us","our","ours"))return 6;
    if(SP_IS(s,"you","your","yours"))return 7;
    return 0;
}
static bool sp_modal(const char*s){return SP_IS(s,"can","could","may","might","should","must","would","will","shall");}
static bool sp_aux(const char*s){return nrx_aux(s)||sp_modal(s);}
static bool sp_neg(const char*s){return SP_IS(s,"not","never","neither","nor","no","nothing","nobody","none")||(strlen(s)>3&&sp_eq(s+strlen(s)-3,"n't"));}
static bool sp_conj(const char*s){return SP_IS(s,"and","or","but","yet","then","so","if","unless","while","when","although","though","where","who","whom","whose","which","that","because","whereas","whether","since");}
static bool sp_clause_intro(const char*s){return SP_IS(s,"if","unless","while","when","although","though","where","who","whom","whose","which","that","because","whereas","whether","since");}
static bool sp_uncertain(const char*s){return SP_IS(s,"if","unless","whether","possibly","perhaps","maybe","probably","allegedly","reportedly","purportedly","supposedly","apparently","ostensibly","unconfirmed","unlikely","seems","seemed","appeared","appears","supposed","would","could","might","may","should","wish","wanted","wants","hoped","hopes","expected","expects","planned","plans","imagined","imagines","thought","thinks","believed","believes","pretended","pretends","denied","denies","tried","tries","attempted","attempts","suspected","suspects","doubted","doubts","assumed","assumes","rumored","rumoured");}
static bool sp_report(const char*s){return SP_IS(s,"say","says","said","tell","tells","told","claim","claims","claimed","report","reports","reported","announce","announces","announced","assert","asserts","asserted","state","states","stated","explain","explains","explained","suggest","suggests","suggested","insist","insists","insisted","testify","testifies","testified","allege","alleges","alleged","argue","argues","argued","write","writes","wrote","written","ask","asks","asked","respond","responds","responded","reply","replies","replied");}
static bool sp_adv(const char*s){size_t n=strlen(s);return SP_IS(s,"often","once","always","sometimes","usually","already","yet","again","still","now","then","very","really","quite","almost","just","only","also","even","ever","too","here","there","well","soon","later","earlier","finally","first","last","next","previously","recently","currently","formerly","perhaps")||(n>3&&sp_eq(s+n-2,"ly"));}
static bool sp_time_word(const char*s){return SP_IS(s,"monday","tuesday","wednesday","thursday","friday","saturday","sunday","january","february","march","april","may","june","july","august","september","october","november","december","today","tomorrow","yesterday","tonight","morning","evening","afternoon","night","spring","summer","autumn","fall","winter","noon","midnight","week","weeks","month","months","year","years","day","days","hour","hours","minute","minutes","second","seconds","century","centuries","decade","decades","ago","am","pm");}
static bool sp_timeunit(const char*s){return SP_IS(s,"second","seconds","minute","minutes","hour","hours","day","days","week","weeks","month","months","year","years","century","centuries","decade","decades");}
static bool sp_number(const char*s){
    if(isdigit((unsigned char)s[0]))return true;
    return SP_IS(s,"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty","thirty","forty","fifty","sixty","seventy","eighty","ninety","hundred","thousand","million","billion","trillion","half","quarter","dozen","score","couple","both");
}
static bool sp_wh(const char*s){return SP_IS(s,"what","who","whom","whose","which","where","when","why","how");}
static bool sp_term(const char*s){return *s&&!sp_wh(s)&&!sp_det(s)&&!sp_conj(s)&&!sp_aux(s)&&!sp_adv(s)&&!nrx_prep(s)&&!sp_neg(s)&&!sp_personal(s);}
static bool sp_boundary_gap(const NrxTokens*t,size_t j){return nrx_gap(t,j,".;!?\n\r:");}
static bool sp_pause_gap(const NrxTokens*t,size_t j){return nrx_gap(t,j,",.;!?\n\r:()[]");}
static bool sp_query_verb(const Knowledge*k,const NrxTokens*t,size_t j,unsigned f){
    if(j>=t->n||!sp_term(t->w[j].k)||sp_number(t->w[j].k))return false;
    return lexical_verb_known(k,t->w[j].k,f);
}
static bool sp_word_same(const Knowledge*k,const char*a,const char*b){
    if(sp_eq(a,b)||lexical_noun_equal(a,b))return true;
    if(!*a||!*b)return false;
    /* Same complete lexical sense is permissible; partial overlap is not
       lexical identity.  The noun lookup is deliberately reserved for
       non-proper words and cannot resolve a named reference. */
    if(k->lexicon&&strlen(a)>3&&strlen(b)>3&&sp_term(a)&&sp_term(b))
        return lexicon_equivalent(k->lexicon,a,b,LEX_EN,LEX_NOUN);
    return false;
}
static bool sp_pred_same(const Knowledge*k,const char*a,const char*b){
    if(sp_eq(a,b))return true;
    if(nrx_cop(a)&&nrx_cop(b))return true;
    if(sp_eq(a,"have")&&SP_IS(b,"has","had","having"))return true;
    if(sp_eq(a,"do")&&SP_IS(b,"did","does","doing","done"))return true;
    LexVerbs v={0};LexVerb chosen={0};
    if(lexical_verbs(k,b,&v)&&!v.limited&&lexical_select(&v,SP_FORMS,a,&chosen))return true;
    /* Entailment is directed from the observed verb to requested verb. */
    if(k->lexicon&&lexical_verbs(k,b,&v)&&!v.limited&&lexical_select(&v,SP_FORMS,NULL,&chosen)&&chosen.known)
        return lexicon_verb_entails(k->lexicon,chosen.lemma,a);
    return false;
}
static SpSpan sp_strip(const NrxTokens*t,SpSpan x){
    while(x.a<x.z&&sp_det(t->w[x.a].k))x.a++;
    return x;
}
static bool sp_np(const NrxTokens*t,SpSpan x){
    if(sp_empty(x)||x.z>t->n||sp_len(x)>16)return false;
    x=sp_strip(t,x);
    if(sp_empty(x))return false;
    if(sp_personal(t->w[x.a].k)&&sp_len(x)==1)return true;
    for(size_t i=x.a;i<x.z;i++){
        const char*s=t->w[i].k;
        if(sp_aux(s)||sp_neg(s)||sp_wh(s)||sp_clause_intro(s)||sp_boundary_gap(t,i)||
          (i>x.a&&sp_pause_gap(t,i))||
          (nrx_prep(s)&&!sp_eq(s,"of")&&!sp_eq(s,"in")))return false;
    }
    return true;
}
static bool sp_span_equal(const Knowledge*k,const NrxTokens*a,SpSpan ar,const NrxTokens*b,SpSpan br){
    ar=sp_strip(a,ar);br=sp_strip(b,br);
    if(sp_len(ar)!=sp_len(br)||sp_empty(ar))return false;
    for(size_t i=0;i<sp_len(ar);i++)if(!sp_word_same(k,a->w[ar.a+i].k,b->w[br.a+i].k))return false;
    return true;
}
static bool sp_name_sequence(const NrxTokens*t,SpSpan x){
    if(sp_empty(x)||sp_len(x)>6)return false;
    for(size_t j=x.a;j<x.z;j++)if(!t->w[j].name&&!SP_IS(t->w[j].k,"of","al","de","van","von","da","del","la","the","jr","sr"))return false;
    return true;
}
static bool sp_subject_equal(const Knowledge*k,const NrxTokens*q,SpSpan a,const NrxTokens*s,SpSpan b){
    if(sp_span_equal(k,q,a,s,b))return true;
    a=sp_strip(q,a);b=sp_strip(s,b);
    /* Explicit proper-name abbreviation, never a noun-class assertion.
       A surname or first name can match an observed named subject. */
    if(sp_len(a)==1&&sp_name_sequence(q,a)&&sp_name_sequence(s,b)&&sp_len(b)>1)
        return sp_eq(q->w[a.a].k,s->w[b.a].k)||sp_eq(q->w[a.a].k,s->w[b.z-1].k);
    if(sp_len(b)==1&&sp_name_sequence(s,b)&&sp_name_sequence(q,a)&&sp_len(a)>1)
        return sp_eq(q->w[a.a].k,s->w[b.a].k)||sp_eq(q->w[a.z-1].k,s->w[b.a].k);
    return false;
}
static SpTense sp_tense(const char*s){
    if(SP_IS(s,"did","was","were","had"))return SP_TENSE_PAST;
    if(SP_IS(s,"does","do","is","are","am","has","have"))return SP_TENSE_PRESENT;
    if(SP_IS(s,"will","shall"))return SP_TENSE_FUTURE;
    return SP_TENSE_ANY;
}
static bool sp_setlemma(const Knowledge*k,SpQuery*q,size_t i,unsigned f){
    if(i>=q->t.n)return false;
    if(nrx_cop(q->t.w[i].k)){strcpy(q->lemma,"be");q->cop=true;}
    else if(!nrx_lemma(k,&q->t,i,f,q->lemma)){
        /* Base form immediately following do-support is unambiguous
           grammatical evidence, even for a dictionary-unknown verb. */
        if(f==LX_BASE&&sp_term(q->t.w[i].k))strcpy(q->lemma,q->t.w[i].k);else return false;
    }
    q->pivot=i;return true;
}
static SpWant sp_wh_type(const char*s,const char*t){
    if(sp_eq(s,"who")||sp_eq(s,"whom"))return SP_SUBJECT;
    if(sp_eq(s,"whose"))return SP_POSSESSOR;
    if(sp_eq(s,"where"))return SP_PLACE;
    if(sp_eq(s,"when"))return SP_TIME;
    if(sp_eq(s,"why"))return SP_CAUSE;
    if(sp_eq(s,"how")){
        if(SP_IS(t,"many","much"))return SP_QUANTITY;
        if(sp_eq(t,"old"))return SP_AGE;
        if(sp_eq(t,"long"))return SP_DURATION;
        return SP_MANNER;
    }
    if(SP_IS(t,"kind","type","sort","class","category"))return SP_CLASS;
    if(SP_IS(t,"name","title"))return SP_NAME;
    if(SP_IS(t,"day","year","date","time","month","season"))return SP_TIME;
    if(SP_IS(t,"city","country","town","place","location","region","state","street","area"))return SP_PLACE;
    if(SP_IS(t,"reason","purpose"))return SP_CAUSE;
    return SP_OBJECT;
}
/* Contracted auxiliaries carry an independent grammatical coordinate.
 * Raw offsets remain attached to the original spelling; no source text
 * is rewritten. A possessive noun's apostrophe is not an auxiliary. */
static NrxTokens sp_tokens(const char*a,const char*z){
    NrxTokens raw=nrx_tokenize(a,z),out={0};
    if(raw.overflow){out.overflow=true;return out;}
    static const char*const contractions[][3]={
        {"what's","what","is"},{"who's","who","is"},{"where's","where","is"},{"when's","when","is"},{"why's","why","is"},{"how's","how","is"},{"that's","that","is"},{"it's","it","is"},{"he's","he","is"},{"she's","she","is"},{"there's","there","is"},
        {"they're","they","are"},{"we're","we","are"},{"you're","you","are"},{"i'm","i","am"},
        {"didn't","did","not"},{"doesn't","does","not"},{"don't","do","not"},{"wasn't","was","not"},{"weren't","were","not"},{"isn't","is","not"},{"aren't","are","not"},{"haven't","have","not"},{"hasn't","has","not"},{"hadn't","had","not"},{"can't","can","not"},{"couldn't","could","not"},{"won't","will","not"},{"wouldn't","would","not"},{"shouldn't","should","not"},{"mustn't","must","not"},
        {"i've","i","have"},{"you've","you","have"},{"we've","we","have"},{"they've","they","have"},
        {"he'll","he","will"},{"she'll","she","will"},{"they'll","they","will"},{"it'll","it","will"}
    };
    for(size_t j=0;j<raw.n;j++){
        NrxWord w=raw.w[j];char key[80];size_t n=0;
        for(const char*x=w.k;*x&&n+1<sizeof key;){
            if(!strncmp(x,"’",3)){key[n++]='\'';x+=3;}
            else key[n++]=*x++;
        }
        key[n]=0;strcpy(w.k,key);
        const char*one=NULL,*two=NULL;
        for(size_t k=0;k<sizeof contractions/sizeof*contractions;k++)if(sp_eq(key,contractions[k][0])){one=contractions[k][1];two=contractions[k][2];break;}
        if(out.n+(one?2u:1u)>NRX_CAP){out.overflow=true;return out;}
        if(!one){out.w[out.n++]=w;continue;}
        const char*split=w.a;while(split<w.z&&*split!='\''&&strncmp(split,"’",3))split++;
        if(split==w.a||split==w.z){out.w[out.n++]=w;continue;}
        NrxWord first=w,second=w;first.z=split;second.a=split;second.name=false;
        strcpy(first.k,one);strcpy(second.k,two);
        out.w[out.n++]=first;out.w[out.n++]=second;
    }
    return out;
}
static bool sp_question(const Knowledge*k,const char*raw,SpQuery*q){
    memset(q,0,sizeof *q);q->t=sp_tokens(raw,raw+strlen(raw));
    /* The source's explicit region, sequence, conjunctive/alternative
       operation stays owned by its dedicated provider. */
    if(q->t.overflow||q->t.n<2||q->t.n>48||reading_next_discourse_scope(raw))return false;
    NrxTokens*t=&q->t;size_t i=0;
    while(i<t->n&&SP_IS(t->w[i].k,"and","please"))i++;
    if(i>=t->n)return false;
    if(nrx_prep(t->w[i].k)&&i+1<t->n&&sp_wh(t->w[i+1].k)){
        snprintf(q->prep,sizeof q->prep,"%.31s",t->w[i].k);i++;
    }
    q->start=i;q->aux=q->pivot=SP_ABSENT;
    const char*wh=t->w[i].k;
    bool polar=sp_aux(wh);
    if(polar){q->want=SP_POLAR;q->aux=i;}
    else if(sp_wh(wh)){
        if(i+1>=t->n)return false;
        q->want=sp_wh_type(wh,t->w[i+1].k);
        for(size_t j=i+1;j<t->n;j++)if(sp_aux(t->w[j].k)){q->aux=j;break;}
    }else return false;
    if(!polar&&q->aux!=SP_ABSENT&&q->aux>i+1)
        q->head=(SpSpan){i+1,q->aux};
    if(q->aux!=SP_ABSENT){
        const char*a=t->w[q->aux].k;q->tense=sp_tense(a);q->modal=sp_modal(a)&&!SP_IS(a,"will","shall");
        size_t first=q->aux+1,j=first;
        while(j<t->n&&(sp_neg(t->w[j].k)||(sp_adv(t->w[j].k)&&!sp_eq(t->w[j].k,"there"))))j++;
        if(j==t->n)return false;
        /* Who was carrying ... / Which student had departed ... */
        bool who=!polar&&q->want==SP_SUBJECT;
        bool part=nrx_cop(a)&&sp_query_verb(k,t,j,LX_PART|LX_ING);
        bool subject_role=!polar&&q->aux==i+1&&who&&
            (part||sp_query_verb(k,t,j,LX_BASE|LX_PART|LX_ING));
        if(subject_role){
            if(!sp_setlemma(k,q,j,SP_FORMS))return false;
            q->passive=part&&sp_query_verb(k,t,j,LX_PART)&&!sp_query_verb(k,t,j,LX_ING);
            q->subject_gap=!q->passive;
            if(q->passive)q->subject_gap=true; /* passive patient as subject */
            q->object=(SpSpan){j+1,t->n};
        }else if(!polar&&q->aux>i+1&&q->head.z>q->head.a&&
                 j<t->n&&(sp_query_verb(k,t,j,LX_PART|LX_ING)||sp_modal(a))&&
                 (nrx_cop(a)||SP_IS(a,"has","have","had"))){
            /* A typed subject followed by auxiliary and participle. */
            if(!sp_setlemma(k,q,j,SP_FORMS))return false;
            q->subject_gap=true;q->want=SP_SUBJECT;q->object=(SpSpan){j+1,t->n};
            q->passive=nrx_cop(a)&&sp_query_verb(k,t,j,LX_PART)&&!sp_query_verb(k,t,j,LX_ING);
        }else{
            size_t pivot=SP_ABSENT;
            unsigned forms=nrx_do(a)||sp_modal(a)?LX_BASE:(LX_PART|LX_ING);
            for(size_t z=first+1;z<t->n;z++){
                if(sp_neg(t->w[z].k)||sp_adv(t->w[z].k))continue;
                if(!sp_query_verb(k,t,z,forms)||sp_det(t->w[z-1].k)||nrx_prep(t->w[z-1].k))continue;
                if(!sp_np(t,(SpSpan){first,z}))continue;
                pivot=z;break;
            }
            if(pivot!=SP_ABSENT){
                if(!sp_setlemma(k,q,pivot,forms))return false;
                q->subject=(SpSpan){first,pivot};while(!sp_empty(q->subject)&&(sp_neg(t->w[q->subject.z-1].k)||sp_adv(t->w[q->subject.z-1].k)))q->subject.z--;
                q->object=(SpSpan){pivot+1,t->n};
                q->passive=nrx_cop(a)&&sp_query_verb(k,t,pivot,LX_PART)&&!sp_query_verb(k,t,pivot,LX_ING);
                if(who&&q->passive&&!sp_empty(q->object)&&sp_eq(t->w[q->object.z-1].k,"by")){strcpy(q->prep,"by");q->object.z--;q->want=SP_OBJECT;}
                else if(who&&!q->subject_gap)q->want=SP_OBJECT;
            }else if(nrx_cop(a)||SP_IS(a,"has","have","had")){
                if(!sp_setlemma(k,q,q->aux,SP_FORMS))return false;
                if(!polar){
                    q->subject=(SpSpan){first,t->n};
                    /* Who/what was ...? A copular inverse can identify
                       either the named referent or its explicit property. */
                    if(q->want==SP_SUBJECT)q->want=SP_DESCRIPTION;
                }else{
                    /* Copular polar request: independently enumerate
                       subject/complement split against each observation. */
                    q->subject=(SpSpan){first,t->n};q->object=(SpSpan){first,t->n};
                }
            }else return false;
        }
    }else{
        size_t first=i+1;unsigned f=LX_PAST|LX_THIRD|LX_BASE;
        for(size_t j=first;j<t->n;j++)if(sp_query_verb(k,t,j,f)&&
            (j==first||(!sp_det(t->w[j-1].k)&&!nrx_prep(t->w[j-1].k)))){
            if(!sp_setlemma(k,q,j,f))continue;
            q->head=(SpSpan){first,j};q->subject_gap=true;q->want=SP_SUBJECT;q->object=(SpSpan){j+1,t->n};break;
        }
        if(q->pivot==SP_ABSENT)return false;
    }
    if(q->pivot!=SP_ABSENT&&q->aux!=SP_ABSENT&&q->pivot>q->aux&&nrx_cop(t->w[q->aux].k)&&sp_query_verb(k,t,q->pivot,LX_ING))
        q->progressive=true;
    if(q->want==SP_QUANTITY&&q->head.a<q->head.z&&SP_IS(t->w[q->head.a].k,"many","much"))q->head.a++;
    if(q->want==SP_CLASS&&q->head.a<q->head.z){
        if(SP_IS(t->w[q->head.a].k,"kind","type","sort","class","category"))q->head.a++;
        if(q->head.a<q->head.z&&sp_eq(t->w[q->head.a].k,"of"))q->head.a++;
    }
    if(q->want==SP_AGE||q->want==SP_DURATION)q->head=(SpSpan){0,0};
    if(!sp_empty(q->object)){
        const char*last=t->w[q->object.z-1].k;
        if(nrx_prep(last)&&sp_len(q->object)>0){snprintf(q->prep,sizeof q->prep,"%.31s",last);q->object.z--;}
    }
    if(!sp_empty(q->object)&&q->want==SP_OBJECT&&
       SP_IS(q->lemma,"want","like","love","prefer","need","plan","hope","intend","decide","try","say","tell","think","believe","remember","suggest","ask","reply","answer","promise","expect","learn","know","choose","start","begin","finish","stop","continue")){
        SpSpan r=q->object;while(r.a<r.z&&sp_adv(t->w[r.z-1].k))r.z--;
        if(r.a<r.z&&sp_eq(t->w[r.a].k,"to"))r.a++;
        if(r.a+1==r.z&&SP_IS(t->w[r.a].k,"do","say","happen","think")){
            q->complement=true;q->object=(SpSpan){0,0};
        }else if(sp_empty(q->object))q->complement=true;
    }
    for(size_t j=i;j<t->n;j++){if(sp_neg(t->w[j].k))q->neg=true;if(sp_personal(t->w[j].k))q->reference=true;}
    /* Unknown/past intentions cannot become actual events. */
    if(q->modal||(!q->cop&&!*q->lemma)||q->want==SP_NONE)return false;
    return true;
}
/* Sentence boundaries retain source punctuation and permit names with
 * initials, abbreviations, contractions, abbreviations in quotes. */
static bool sp_sentence(const char**cursor,SpClause*c){
    const char*a=*cursor;while(*a&&(isspace((unsigned char)*a)||strchr(".!?;\"",*a)))a++;
    if(!*a){*cursor=a;return false;}
    const char*z=a;
    for(;*z;z++){
        if(*z=='\n'||*z=='\r'||*z=='!'||*z=='?'||*z==';')break;
        if(*z!='.')continue;
        if(z>a&&isdigit((unsigned char)z[-1])&&isdigit((unsigned char)z[1]))continue;
        const char*w=z;while(w>a&&isalpha((unsigned char)w[-1]))w--;
        size_t n=(size_t)(z-w);
        if(n==1||(n==2&&(!strncmp(w,"Mr",2)||!strncmp(w,"Dr",2)||!strncmp(w,"St",2)))||(n==3&&!strncmp(w,"Mrs",3)))continue;
        if(z[1]&&!isspace((unsigned char)z[1])&&z[1]!='"'&&z[1]!='\'')continue;
        break;
    }
    c->a=a;c->z=z;c->t=sp_tokens(a,z);
    *cursor=*z?z+1:z;
    return true;
}
/* Reported dialogue is not an observation of the content. Test raw
 * source quote scope, including postposed speakers and quotes spanning
 * sentence boundaries. Apostrophes inside words are not delimiters. */
static bool sp_inside_quote(const char*body,const char*at){
    bool dq=false,sq=false;
    size_t guillemet=0,corner=0,book=0;
    for(const char*p=body;p<at;p++){
        if(at-p>=2){
            if(!strncmp(p,"«",2)){guillemet++;p++;continue;}
            if(!strncmp(p,"»",2)){if(guillemet)guillemet--;p++;continue;}
        }
        if(at-p>=3){
            if(!strncmp(p,"「",3)){corner++;p+=2;continue;}
            if(!strncmp(p,"」",3)){if(corner)corner--;p+=2;continue;}
            if(!strncmp(p,"『",3)){book++;p+=2;continue;}
            if(!strncmp(p,"』",3)){if(book)book--;p+=2;continue;}
        }
        /* An embedded ASCII quotation does not terminate the enclosing
           paired quotation. Only its own closing delimiter can do so. */
        if(guillemet||corner||book)continue;
        if(*p=='"'){dq=!dq;continue;}
        if(*p=='\''&&!dq){
            bool prev=p>body&&isalnum((unsigned char)p[-1]);
            bool next=isalnum((unsigned char)p[1]);
            /* A plural possessive is not the opening of reported speech. */
            if(sq){if(!(prev&&next))sq=false;}
            else if(!prev&&next)sq=true;
            continue;
        }
        if(at-p>=3){
            if(!strncmp(p,"“",3)){dq=true;p+=2;continue;}
            if(!strncmp(p,"”",3)){dq=false;p+=2;continue;}
            if(!strncmp(p,"‘",3)){sq=true;p+=2;continue;}
            if(!strncmp(p,"’",3)&&
               (p==body||!isalnum((unsigned char)p[-1])||!isalnum((unsigned char)p[3]))){sq=false;p+=2;continue;}
        }
    }
    return dq||sq||guillemet||corner||book;
}
/* Non-event projectors must retain attribution/conditional scope too.
 * A local nominal or numeric span is not direct evidence merely because
 * it is contiguous. Keep the original offsets and reject an unasserted
 * coordinate before ranking; the reporting event itself is unaffected. */
static bool sp_direct_coordinate(const char*body,const SpClause*c,size_t at){
    const NrxTokens*t=&c->t;
    if(at>=t->n||sp_inside_quote(body,t->w[at].a))return false;
    for(size_t j=0;j<at;j++){
        const char*w=t->w[j].k;
        if(sp_report(w)||sp_uncertain(w)||sp_neg(w)||SP_IS(w,"or","either","whether"))return false;
    }
    return true;
}
static size_t sp_clause_left(const NrxTokens*t,size_t p){
    size_t j=p;
    while(j>0){
        if(sp_boundary_gap(t,j)||sp_pause_gap(t,j)||sp_conj(t->w[j-1].k))break;
        j--;
    }
    return j;
}
static size_t sp_clause_right(const Knowledge*k,const NrxTokens*t,size_t p){
    size_t j=p+1;
    for(;j<t->n;j++){
        const char*s=t->w[j].k;
        if(sp_boundary_gap(t,j))break;
        if(SP_IS(s,"but","yet","or","whereas","although","though","if","unless","which","who","whom","whose"))break;
        if(sp_eq(s,"and")&&j+2<t->n&&
           (sp_query_verb(k,t,j+1,LX_PAST|LX_THIRD)||sp_aux(t->w[j+2].k)||
            sp_query_verb(k,t,j+2,LX_PAST|LX_THIRD))&&!sp_det(t->w[j+1].k))break;
        if(nrx_gap(t,j,",")&&j+1<t->n&&
           (sp_personal(t->w[j].k)||t->w[j].name)&&
           (sp_aux(t->w[j+1].k)||sp_query_verb(k,t,j+1,LX_PAST|LX_THIRD)))break;
    }
    return j;
}
static SpSpan sp_subject(const Knowledge*k,const NrxTokens*t,size_t first,size_t left){
    size_t z=first;while(z>left&&(sp_neg(t->w[z-1].k)||(sp_adv(t->w[z-1].k)&&!sp_eq(t->w[z-1].k,"there"))))z--;
    if(z==left)return (SpSpan){0,0};
    size_t a=z-1;
    while(a>left){
        const char*prev=t->w[a-1].k;
        /* A prepositional modifier can contain another noun phrase;
           its object is not thereby the matrix subject. Keep the
           containing phrase intact rather than relabeling its tail. */
        if(sp_pause_gap(t,a)||sp_conj(prev)||sp_aux(prev)||sp_neg(prev)||
           sp_query_verb(k,t,a-1,LX_PAST|LX_THIRD))break;
        /* A pre-nominal modifier must not silently disappear on a
           suffix guess (elderly/friendly; likewise compound modifiers).
           Adverb removal is restricted to the predicate edge above. */
        if(a+1==z&&sp_personal(t->w[a].k))break;
        a--;
        if(z-a>=12)break;
    }
    return (SpSpan){a,z};
}
static SpSpan sp_forward_np(const Knowledge*k,const NrxTokens*t,size_t a,size_t z,bool complement){
    while(a<z&&sp_adv(t->w[a].k)&&!sp_time_word(t->w[a].k))a++;
    if(a>=z)return (SpSpan){0,0};
    size_t b=a;
    for(;b<z;b++){
        const char*s=t->w[b].k;
        if(sp_boundary_gap(t,b)||sp_clause_intro(s)||SP_IS(s,"but","yet","or","then"))break;
        if(b>a&&sp_pause_gap(t,b))break;
        if(nrx_prep(s)&&!sp_eq(s,"of")&&!(complement&&b==a))break;
        if(b>a&&sp_eq(s,"and")&&b+1<z&&(sp_aux(t->w[b+1].k)||sp_query_verb(k,t,b+1,LX_PAST|LX_THIRD)))break;
        if(b>a&&sp_aux(s)&&!complement)break;
        if(b>a&&sp_query_verb(k,t,b,LX_PAST|LX_THIRD)&&sp_personal(t->w[b-1].k)&&!complement)break;
        if(b-a>=20)break;
    }
    return (SpSpan){a,b};
}
static SpEvent sp_event(const Knowledge*k,const NrxTokens*t,size_t p){
    SpEvent e={0};e.verb=e.first=p;e.after=p+1;e.cop=nrx_cop(t->w[p].k);e.tense=sp_tense(t->w[p].k);
    /* The token preceding a finite/participial predicate can contain
       auxiliary, explicit negative or manner syntax. */
    size_t j=p;
    while(j>0&&!sp_pause_gap(t,j)&&(sp_aux(t->w[j-1].k)||sp_adv(t->w[j-1].k)||sp_neg(t->w[j-1].k))){
        if(sp_aux(t->w[j-1].k)){
            e.first=j-1;
            SpTense tt=sp_tense(t->w[j-1].k);if(tt!=SP_TENSE_ANY)e.tense=tt;
            if(nrx_cop(t->w[j-1].k)&&sp_query_verb(k,t,p,LX_PART)&&!sp_query_verb(k,t,p,LX_ING))e.passive=true;
            /* Ongoing activity is not evidence of a completed event.
               Retain aspect as a coordinate separate from past/present
               tense and from the grammatical active/passive role. */
            if(nrx_cop(t->w[j-1].k)&&(sp_query_verb(k,t,p,LX_ING)||sp_eq(t->w[j-1].k,"being")))e.progressive=true;
        }
        if(sp_neg(t->w[j-1].k))e.negative=true;
        j--;
    }
    if(e.tense==SP_TENSE_ANY){
        if(sp_query_verb(k,t,p,LX_PAST)&&!sp_query_verb(k,t,p,LX_BASE))e.tense=SP_TENSE_PAST;
        else if(sp_query_verb(k,t,p,LX_THIRD))e.tense=SP_TENSE_PRESENT;
    }
    e.left=sp_clause_left(t,e.first);e.right=sp_clause_right(k,t,p);
    e.subject=sp_subject(k,t,e.first,e.left);
    if(sp_empty(e.subject)&&e.left&&SP_IS(t->w[e.left-1].k,"and","then","but")){
        /* A coordinated predicate may share the explicit earlier subject,
           only if the preceding clause names one and no new NP intervenes. */
        size_t boundary=e.left-1;
        for(size_t z=boundary;z>0;z--){
            size_t at=z-1;
            if(sp_pause_gap(t,at+1)||sp_clause_intro(t->w[at].k))break;
            if(!sp_query_verb(k,t,at,LX_PAST|LX_THIRD)&&!nrx_cop(t->w[at].k))continue;
            size_t first=at;while(first&&sp_aux(t->w[first-1].k))first--;
            e.subject=sp_subject(k,t,first,sp_clause_left(t,first));break;
        }
    }
    for(j=e.left;j<e.right;j++){
        if(sp_neg(t->w[j].k))e.negative=true;
        /* Explicit negative here is a truth coordinate; modality and
           reported/conditional scope remain disqualifiers for actuality. */
        if(j<p&&sp_uncertain(t->w[j].k))e.uncertain=true;
        if(SP_IS(t->w[j].k,"or","either","whether"))e.uncertain=true;
    }
    if(e.left&&(sp_uncertain(t->w[e.left-1].k)||SP_IS(t->w[e.left-1].k,"or","either","whether")))e.uncertain=true;
    /* The embedded subject may follow an attribution or attitude
       predicate, even when 'that' is omitted. Do not promote a reported
       proposition to an observation. The reporting predicate itself
       remains available as its own event. */
    if(!sp_empty(e.subject))for(size_t at=e.subject.a;at>0;at--){
        const char*s=t->w[at-1].k;
        /* Coordinated embedded clauses do not leave the matrix
           reporting/attitude scope by themselves. An independent
           sentence boundary does; conjunction alone is ambiguous. */
        if(sp_boundary_gap(t,at))break;
        if(sp_report(s)||sp_uncertain(s)){e.uncertain=true;break;}
    }
    /* Alternative clauses may occur after this predicate boundary. */
    if(e.right<t->n&&SP_IS(t->w[e.right].k,"or","whether"))e.uncertain=true;
    while(e.after<e.right&&(sp_neg(t->w[e.after].k)||sp_adv(t->w[e.after].k))&&!sp_time_word(t->w[e.after].k)){
        if(sp_neg(t->w[e.after].k))e.negative=true;
        e.after++;
    }
    e.object=sp_forward_np(k,t,e.after,e.right,e.cop);
    return e;
}
/* Query content anchors are required in order within the requested
 * role's source region.  Determiners can be absent, but no content
 * word may disappear.  A gap is bounded and cannot cross a new clause. */
static bool sp_anchor(const Knowledge*k,const NrxTokens*q,SpSpan a,const NrxTokens*s,SpSpan b){
    if(sp_empty(a))return true;
    if(sp_empty(b))return false;
    size_t j=b.a;for(size_t i=a.a;i<a.z;i++){
        const char*w=q->w[i].k;
        if(sp_det(w)||sp_neg(w)||sp_adv(w))continue;
        bool found=false;
        for(size_t z=j;z<b.z&&z<j+10;z++){
            if(sp_boundary_gap(s,z)&&z>b.a)break;
            if(sp_word_same(k,w,s->w[z].k)||
               (sp_pred_same(k,w,s->w[z].k)&&sp_query_verb(k,q,i,SP_FORMS))){
                found=true;j=z+1;break;
            }
        }
        if(!found)return false;
    }return true;
}
static bool sp_same_tense(SpTense q,SpTense s){return q==SP_TENSE_ANY||s==SP_TENSE_ANY||q==s;}
static bool sp_time_span(const NrxTokens*t,SpSpan r){
    if(sp_empty(r))return false;
    for(size_t j=r.a;j<r.z;j++){
        if(sp_time_word(t->w[j].k))return true;
        const char*w=t->w[j].k;size_t n=strlen(w);
        if(n==4&&isdigit((unsigned char)w[0])&&isdigit((unsigned char)w[1])&&isdigit((unsigned char)w[2])&&isdigit((unsigned char)w[3]))return true;
    }
    return false;
}
static bool sp_locus_span(const NrxTokens*t,SpSpan r){
    if(sp_empty(r)||sp_time_span(t,r))return false;
    if(sp_len(r)==1&&sp_personal(t->w[r.a].k))return false;
    return true;
}
static char*sp_text(const NrxTokens*t,SpSpan r){
    r=sp_strip(t,r);if(sp_empty(r)||r.z>t->n)return NULL;
    return chat_slice(t->w[r.a].a,(size_t)(t->w[r.z-1].z-t->w[r.a].a));
}
static void sp_offer(SpPick*p,const char*value,const SpClause*c,const char*context,int rank,bool polar){
    if(!value||!*value||rank<1||p->failed||strlen(value)>1600)return;
    if(!polar&&!er_unref(value))return;
    if(polar&&p->found&&p->polar&&strcmp(value,p->value)){p->conflict=true;return;}
    if(polar&&p->found&&p->conflict)return;
    if(p->found&&rank<p->rank)return;
    if(p->found&&rank==p->rank){
        if(polar!=p->polar||!chat_equal(er_surface(p->value),er_surface(value)))p->conflict=true;
        return;
    }
    char*v=chat_dup(value),*s=chat_slice(c->a,(size_t)(c->z-c->a)),*x=context?chat_dup(context):NULL;
    if(!v||!s||(context&&!x)){free(v);free(s);free(x);p->failed=true;return;}
    free(p->value);free(p->source);free(p->context);
    p->value=v;p->source=s;p->context=x;p->rank=rank;p->polar=polar;p->found=true;p->conflict=false;
}
static void sp_offer_span(SpPick*p,const SpClause*c,SpSpan r,const char*context,int rank){
    if(sp_empty(r)||sp_len(r)>25)return;
    char*v=sp_text(&c->t,r);if(v){sp_offer(p,v,c,context,rank,false);free(v);}
}
static bool sp_reference_subject(const Knowledge*k,const ReadIndex*index,const SpQuery*q,const SpClause*c,SpEvent e,int*rank){
    if(sp_empty(q->subject))return q->subject_gap;
    if(sp_empty(e.subject))return false;
    const NrxTokens*s=&c->t;SpSpan x=sp_strip(&q->t,q->subject),y=sp_strip(s,e.subject);
    if(sp_subject_equal(k,&q->t,x,s,y)){*rank+=6;return true;}
    int qr=sp_len(x)==1?sp_refgroup(q->t.w[x.a].k):0,sr=sp_len(y)==1?sp_refgroup(s->w[y.a].k):0;
    if(qr&&sr&&qr==sr){*rank+=3;return true;}
    /* Explicit previously adopted entity can license a pronominal
       continuation.  Without it, use only the literal source subject. */
    if(qr&&index&&index->focus&&*index->focus){
        NrxTokens focus=nrx_tokenize(index->focus,index->focus+strlen(index->focus));
        if(!focus.overflow&&sp_subject_equal(k,&focus,(SpSpan){0,focus.n},s,y)){*rank+=5;return true;}
    }
    return false;
}
static bool sp_predicate_at(const Knowledge*k,const SpQuery*q,const NrxTokens*t,size_t p){
    if(q->cop)return nrx_cop(t->w[p].k);
    if(sp_eq(q->lemma,"have"))return SP_IS(t->w[p].k,"have","has","had","having");
    return sp_pred_same(k,q->lemma,t->w[p].k);
}
static bool sp_has_explicit_tail(const SpQuery*q){return !sp_empty(q->object);}
static void sp_project_adjunct(const Knowledge*k,const SpQuery*q,const SpClause*c,SpEvent e,SpPick*p,int rank){
    const NrxTokens*t=&c->t;
    size_t a=q->want==SP_MANNER?e.verb+1:e.after,z=e.right;
    if(q->want==SP_TIME||q->want==SP_DURATION){
        /* Fronted temporal adjuncts are part of the same sentence. */
        a=e.left;z=e.right;
    }
    for(size_t j=a;j<z;j++){
        const char*s=t->w[j].k;
        bool explicit_prep=*q->prep!=0;
        if(explicit_prep&&!sp_eq(s,q->prep))continue;
        if(!explicit_prep){
            if(q->want==SP_PLACE&&!SP_IS(s,"in","at","on","to","from","into","near","inside","outside","within","among","between","under","over","across","behind","around","beside"))continue;
            if(q->want==SP_TIME&&!SP_IS(s,"in","at","on","during","before","after","until","since","around","by","from","about","between")&&!sp_time_word(s)&&!sp_number(s))continue;
            if(q->want==SP_DURATION&&!SP_IS(s,"for","during","over","since")&&!sp_number(s))continue;
            if(q->want==SP_CAUSE&&!SP_IS(s,"because","since","due","to","for"))continue;
            if(q->want==SP_MANNER&&!SP_IS(s,"by","with","through","using","as")&&!sp_adv(s))continue;
        }
        if(j<e.verb&&q->want!=SP_TIME&&q->want!=SP_DURATION)continue;
        SpSpan value={0,0};int extra=0;
        if(q->want==SP_TIME||q->want==SP_DURATION){
            size_t f=j;
            if(nrx_prep(s)||SP_IS(s,"for","during","over")){f++;extra=2;}
            size_t end=f;
            while(end<z&&end<f+7&&(sp_number(t->w[end].k)||sp_time_word(t->w[end].k)||SP_IS(t->w[end].k,"last","next","this","early","late","the","a","an","of","and","o'clock")))end++;
            value=(SpSpan){f,end};
            if(!sp_time_span(t,value))continue;
            if(q->want==SP_DURATION){
                bool dimension=false;
                for(size_t x=f;x<end;x++)if(sp_timeunit(t->w[x].k))dimension=true;
                if(!dimension||end<=f||!sp_number(t->w[f].k))continue;
            }
            /* Plain number-to-number proximity never yields a date. */
            if(sp_empty(value))continue;
            if(j&&sp_number(s)&&sp_number(t->w[j-1].k))continue;
            extra+=(nrx_prep(s)?2:0)+(value.z-value.a>1?1:0);
        }else if(q->want==SP_CAUSE){
            if(SP_IS(s,"because","since")){value=(SpSpan){j+1,z};extra=5;}
            else if(sp_eq(s,"due")&&j+1<z&&sp_eq(t->w[j+1].k,"to")){value=(SpSpan){j+2,z};extra=5;}
            else if(sp_eq(s,"to")&&j+1<z&&sp_query_verb(k,t,j+1,LX_BASE)){value=(SpSpan){j,z};extra=3;}
            else if(sp_eq(s,"for")){value=sp_forward_np(k,t,j+1,z,false);extra=0;}
            else continue;
        }else if(q->want==SP_MANNER){
            if(sp_adv(s)&&!sp_time_word(s)&&j>e.verb){value=(SpSpan){j,j+1};extra=2;}
            else {value=(SpSpan){j+1,z};extra=3;}
        }else{
            value=sp_forward_np(k,t,j+1,z,false);extra=3;
            if(!sp_locus_span(t,value))continue;
        }
        if(!sp_empty(value)){
            if(q->want==SP_CAUSE&&value.z-value.a<=25){char*v=chat_slice(t->w[value.a].a,(size_t)(t->w[value.z-1].z-t->w[value.a].a));if(v){sp_offer(p,v,c,NULL,rank+extra,false);free(v);}}
            else sp_offer_span(p,c,value,NULL,rank+extra);
        }
    }
}
/* A who/whom gap is a person coordinate, not an arbitrary noun
 * after a matching preposition. Preserve explicit person classification
 * and source-local proper names; an observed location cannot fill it. */
static bool sp_person_span(const Knowledge*k,const NrxTokens*t,SpSpan r){
    r=sp_strip(t,r);if(sp_empty(r))return false;
    const char*h=t->w[r.z-1].k;
    if(sp_len(r)==1&&SP_IS(h,"he","him","she","her","they","them","we","us","i","me","you"))return true;
    if(k->lexicon){
        LexClassResult c=LEX_UNOBSERVED;
        if(lexicon_classify(k->lexicon,h,"person",&c,NULL)&&c==LEX_CONFIRMED)return true;
        if(lexicon_classify(k->lexicon,h,"location",&c,NULL)&&c==LEX_CONFIRMED)return false;
    }
    return sp_name_sequence(t,r);
}
static bool sp_who(const SpQuery*q){return SP_IS(q->t.w[q->start].k,"who","whom");}
static bool sp_type_head(const Knowledge*k,const SpQuery*q,const NrxTokens*t,SpSpan r){
    if(sp_empty(q->head))return true;
    /* Some interrogative head words are entity classes, not required
       lexical nouns in the source name; exact type is handled only if
       explicitly observed. */
    return sp_anchor(k,&q->t,q->head,t,r);
}
/* Explicit existential quantity belongs to the time of its governing
 * copula, not to another occurrence of the same counted noun.
 * An unstated tense remains unspecified (e.g. a part/whole mention). */
/* Temporal adverbs may occur on either side of an existential auxiliary.
 * Only explicit temporal coordinates are used; epistemic modifiers remain
 * subject to the existing direct-evidence checks. */
static bool sp_existential_adverb(const char*w){
    return SP_IS(w,"once","formerly","previously","now","currently","still",
                 "already","then","soon","always","eventually","also","later");
}
static size_t sp_skip_existential_adverbs(const NrxTokens*t,size_t a,size_t z){
    while(a<z&&sp_existential_adverb(t->w[a].k)&&!sp_boundary_gap(t,a))a++;
    return a;
}
static SpTense sp_existential_quantity_tense(const NrxTokens*t,size_t at){
    /* Scan from the quantity toward its nearest existential predicate.
       A later explicit existential must not inherit the first one's time. */
    if(at>t->n)return SP_TENSE_ANY;
    for(size_t j=at;j>0;){
        j--;
        if(sp_boundary_gap(t,j+1))break;
        if(!sp_eq(t->w[j].k,"there"))continue;
        size_t b=j+1;
        b=sp_skip_existential_adverbs(t,b,at);
        if(b>=at)continue;
        if(SP_IS(t->w[b].k,"will","shall")){
            size_t c=sp_skip_existential_adverbs(t,b+1,at);
            if(c<at&&sp_eq(t->w[c].k,"be"))return SP_TENSE_FUTURE;
        }
        if(b+2<at&&sp_eq(t->w[b].k,"used")&&sp_eq(t->w[b+1].k,"to")&&sp_eq(t->w[b+2].k,"be"))return SP_TENSE_PAST;
        if(nrx_cop(t->w[b].k)){
            size_t c=sp_skip_existential_adverbs(t,b+1,at);
            if(c+2<at&&sp_eq(t->w[c].k,"going")&&sp_eq(t->w[c+1].k,"to")&&sp_eq(t->w[c+2].k,"be"))
                return SP_TENSE_FUTURE;
            return sp_tense(t->w[b].k);
        }
        if(sp_eq(t->w[b].k,"had")&&b+1<at&&sp_eq(t->w[b+1].k,"been"))return SP_TENSE_PAST;
    }
    return SP_TENSE_ANY;
}
static void sp_project_quantity(const Knowledge*k,const SpQuery*q,const SpClause*c,SpPick*p,
                                SpSpan region,int rank,const char*body){
    const NrxTokens*t=&c->t;
    if(sp_empty(q->head)||sp_empty(region))return;
    for(size_t a=region.a;a<region.z;a++){
        if(!sp_number(t->w[a].k)||(body&&!sp_direct_coordinate(body,c,a)))continue;
        if(body&&!sp_same_tense(q->tense,sp_existential_quantity_tense(t,a)))continue;
        if(a>region.a&&sp_number(t->w[a-1].k))continue;
        size_t z=a+1;
        while(z<region.z&&(sp_number(t->w[z].k)||(sp_eq(t->w[z].k,"and")&&z+1<region.z&&sp_number(t->w[z+1].k))))z++;
        size_t noun=z;
        if(noun<region.z&&sp_eq(t->w[noun].k,"of")){
            noun++;size_t next=noun;while(next<region.z&&sp_det(t->w[next].k))next++;
            if(next<region.z&&sp_number(t->w[next].k))continue;
        }
        size_t bound=noun+sp_len(q->head)+2;if(bound>region.z)bound=region.z;
        if(noun>=bound||!sp_anchor(k,&q->t,q->head,t,(SpSpan){noun,bound}))continue;
        /* Required counted type is within the same noun phrase, not
           elsewhere in the sentence. */
        if(!sp_np(t,(SpSpan){noun,bound})&&bound-noun>sp_len(q->head)){
            bound=noun+sp_len(q->head);if(bound>region.z)continue;
            if(!sp_anchor(k,&q->t,q->head,t,(SpSpan){noun,bound}))continue;
        }
        sp_offer_span(p,c,(SpSpan){a,z},NULL,rank+5);
    }
}
static bool sp_age_number(const char*s){
    const char*p=s;
    while(isdigit((unsigned char)*p))p++;
    return p>s&&sp_eq(p,"-year-old");
}
/* A stated age may have an explicit time coordinate. Do not turn a
 * past age into a current one, or vice versa. Appositional ages without
 * an explicit local copula retain an unspecified tense. */
static SpTense sp_local_age_tense(const NrxTokens*t,size_t a){
    size_t lo=a>5?a-5:0;
    for(size_t j=a;j>lo;){
        j--;
        if(nrx_gap(t,j+1,",.;!?\n\r"))break;
        const char*w=t->w[j].k;
        if(nrx_cop(w)||SP_IS(w,"will","shall"))return sp_tense(w);
        if(sp_eq(w,"turned"))return SP_TENSE_PAST;
        if(sp_eq(w,"turns"))return SP_TENSE_PRESENT;
        if(sp_eq(w,"turn")&&j&&SP_IS(t->w[j-1].k,"will","shall"))return SP_TENSE_FUTURE;
        if(!SP_IS(w,"now","then","aged","age","of","at","exactly","about","approximately","already","only","just","nearly"))break;
    }
    return SP_TENSE_ANY;
}
static void sp_project_age(const Knowledge*k,const SpQuery*q,const SpClause*c,const char*body,SpPick*p){
    const NrxTokens*t=&c->t;if(sp_empty(q->subject))return;
    for(size_t a=0;a<t->n;a++){
        if(!sp_number(t->w[a].k))continue;
        bool dash=sp_age_number(t->w[a].k);
        bool apposition=a>0&&a+1<t->n&&nrx_gap(t,a,",")&&nrx_gap(t,a+1,",");
        bool unit=a+2<t->n&&SP_IS(t->w[a+1].k,"year","years")&&sp_eq(t->w[a+2].k,"old");
        bool aged=a&&SP_IS(t->w[a-1].k,"age","aged");
        /* A bare number after an age-transition verb is licensed only
           at a clause end or immediately before an explicit age unit.
           "turned 24 valves" is not an age assertion. */
        bool transition=a&&SP_IS(t->w[a-1].k,"turned","turns","turn")&&
            (a+1==t->n||nrx_gap(t,a+1,",;")||unit);
        if(!dash&&!apposition&&!unit&&!aged&&!transition)continue;
        if(!sp_direct_coordinate(body,c,a))continue;
        if(!sp_same_tense(q->tense,sp_local_age_tense(t,a)))continue;
        size_t left=a>9?a-9:0,right=a+9<t->n?a+9:t->n;
        bool before=false,after=false;
        if(a>left)for(size_t b=left;b<a;b++)if(sp_subject_equal(k,&q->t,q->subject,t,(SpSpan){b,a})){before=true;break;}
        /* A copula or appositional age marker can follow the subject. */
        if(!before&&a>left)for(size_t z=a;z>left;z--){
            if(z<a&&!SP_IS(t->w[z].k,"is","was","aged","age","of","at","turned","turns","turn","will","shall","now","then")&&!sp_personal(t->w[z].k))break;
            for(size_t b=left;b<z;b++)if(sp_subject_equal(k,&q->t,q->subject,t,(SpSpan){b,z})){before=true;break;}
            if(before)break;
        }
        if(dash&&a+1<right)for(size_t z=a+2;z<=right;z++)if(sp_subject_equal(k,&q->t,q->subject,t,(SpSpan){a+1,z})){after=true;break;}
        if(!before&&!after)continue;
        if(dash){const char*e=t->w[a].a;while(isdigit((unsigned char)*e))e++;
            char*v=chat_slice(t->w[a].a,(size_t)(e-t->w[a].a));if(v){sp_offer(p,v,c,NULL,18,false);free(v);}}
        else sp_offer_span(p,c,(SpSpan){a,a+1},NULL,18);
    }
}
/* Inverted copular questions have both possible directions.  Each
 * direction requires explicit subject/complement identity, not a token
 * found somewhere in the sentence. */
static void sp_project_copula(const Knowledge*k,const SpQuery*q,const SpClause*c,SpEvent e,SpPick*p,int rank){
    const NrxTokens*t=&c->t;
    if(sp_empty(e.subject)||sp_empty(e.object))return;
    if(q->want==SP_POLAR){
        for(size_t z=q->subject.a+1;z<q->subject.z;z++){
            SpSpan subj={q->subject.a,z},tail={z,q->subject.z};
            while(!sp_empty(tail)&&sp_neg(q->t.w[tail.a].k))tail.a++;
            if(!sp_subject_equal(k,&q->t,subj,t,e.subject))continue;
            if(!sp_anchor(k,&q->t,tail,t,e.object))continue;
            if(tail.z<=tail.a)continue;
            sp_offer(p,(e.negative==q->neg)?"一致":"反証",c,NULL,rank+11,true);
        }return;
    }
    if(q->neg!=e.negative)return;
    if(q->want==SP_DESCRIPTION||q->want==SP_OBJECT||q->want==SP_NAME||q->want==SP_PROPERTY||q->want==SP_CLASS){
        /* A copular subject question either asks for the declared
           complement or for the owner of that exact description. */
        if(sp_subject_equal(k,&q->t,q->subject,t,e.subject)){
            if(q->want!=SP_CLASS||sp_type_head(k,q,t,e.object))sp_offer_span(p,c,e.object,NULL,rank+11);
        }
        if(sp_subject_equal(k,&q->t,q->subject,t,e.object))sp_offer_span(p,c,e.subject,NULL,rank+10);
    }
}
static void sp_project_event(const Knowledge*k,const ReadIndex*index,const SpQuery*q,const SpClause*c,SpEvent e,SpPick*p,bool single){
    const NrxTokens*t=&c->t;
    if(e.uncertain||!sp_same_tense(q->tense,e.tense)||(!q->cop&&(e.passive!=q->passive||e.progressive!=q->progressive)))return;
    /* Literal third-person tokens in different sentences do not
       establish an entity identity. Multi-sentence coreference must
       be supplied by the existing grounded reference resolution. */
    SpSpan qs=sp_strip(&q->t,q->subject),ss=sp_strip(t,e.subject);
    if(!single&&!sp_empty(qs)&&sp_len(ss)==1){
        int qr=sp_refgroup(q->t.w[qs.a].k),sr=sp_refgroup(t->w[ss.a].k);
        if(qr>=1&&qr<=4&&qr==sr)return;
    }
    int rank=10;
    if(q->cop&&(q->want==SP_POLAR||q->want==SP_DESCRIPTION||q->want==SP_NAME||q->want==SP_PROPERTY||q->want==SP_OBJECT||q->want==SP_CLASS)){
        sp_project_copula(k,q,c,e,p,rank);
        if(q->want==SP_POLAR)return;
    }
    if(!sp_reference_subject(k,index,q,c,e,&rank))return;
    if(q->subject_gap&&sp_empty(e.subject))return;
    if(q->want!=SP_POLAR&&q->neg!=e.negative)return;
    if(sp_has_explicit_tail(q)&&!sp_anchor(k,&q->t,q->object,t,(SpSpan){e.after,e.right}))return;
    if(sp_has_explicit_tail(q))rank+=4;
    if(q->want==SP_POLAR){
        if(!sp_has_explicit_tail(q)&&q->object.z>q->object.a)return;
        /* A negative predicate contradicts the same positive request,
           not a different object/action. */
        sp_offer(p,(e.negative==q->neg)?"一致":"反証",c,NULL,rank+4,true);return;
    }
    if(q->want==SP_SUBJECT){
        if(sp_who(q)&&!sp_person_span(k,t,e.subject))return;
        if(!sp_empty(q->head)&&!sp_type_head(k,q,t,e.subject))return;
        sp_offer_span(p,c,e.subject,NULL,rank+4);return;
    }
    if(q->want==SP_QUANTITY){
        sp_project_quantity(k,q,c,p,(SpSpan){e.after,e.right},rank,NULL);return;
    }
    if(q->want==SP_PLACE||q->want==SP_TIME||q->want==SP_DURATION||q->want==SP_CAUSE||q->want==SP_MANNER){
        sp_project_adjunct(k,q,c,e,p,rank);return;
    }
    if(q->want==SP_OBJECT||q->want==SP_DESCRIPTION||q->want==SP_CLASS||q->want==SP_NAME){
        /* Reporting/attitude predicates can introduce a finite complement
           without 'that'. Preserve that complete proposition as the answer
           to the reporting request, never as an independent assertion. */
        if(!sp_has_explicit_tail(q)&&e.after<e.right&&
           (sp_report(q->lemma)||SP_IS(q->lemma,"think","believe","assume","suspect","imagine","expect","remember","know","doubt","hope"))) {
            for(size_t j=e.after+1;j<e.right;j++){
                if(!nrx_cop(t->w[j].k)&&!sp_query_verb(k,t,j,LX_PAST|LX_THIRD))continue;
                SpSpan r={e.after,j};
                if(!sp_np(t,r)||j+1>=e.right||e.right-e.after>24)continue;
                char *v=chat_slice(t->w[e.after].a,(size_t)(t->w[e.right-1].z-t->w[e.after].a));
                if(v){sp_offer(p,v,c,NULL,rank+5,false);free(v);}return;
            }
        }
        if(!sp_has_explicit_tail(q)&&e.after<e.right&&
           SP_IS(q->lemma,"want","like","love","prefer","need","plan","hope","intend","decide","try","say","tell","think","believe","remember","suggest","ask","reply","answer","promise","expect","learn","know","choose","start","begin","finish","stop","continue")&&
           (q->complement||SP_IS(t->w[e.after].k,"to","that","whether"))){
            SpSpan r={e.after,e.right};if(sp_len(r)<24)sp_offer_span(p,c,r,NULL,rank+5);
            return;
        }
        if(*q->prep){
            for(size_t j=e.after;j<e.right;j++)if(sp_eq(t->w[j].k,q->prep)){
                SpSpan r=sp_forward_np(k,t,j+1,e.right,false);
                if(sp_who(q)&&!sp_person_span(k,t,r))continue;
                if(q->want!=SP_CLASS||sp_type_head(k,q,t,r))sp_offer_span(p,c,r,NULL,rank+5);
            }return;
        }
        SpSpan obj=e.object;
        if(sp_who(q)&&!sp_person_span(k,t,obj))return;
        if(q->want==SP_CLASS&&!sp_type_head(k,q,t,obj))return;
        if(!sp_empty(q->head)&&q->want==SP_OBJECT&&!sp_type_head(k,q,t,obj))return;
        if(!sp_empty(obj)&&!sp_has_explicit_tail(q))sp_offer_span(p,c,obj,NULL,rank+3);
    }
}
/* Nominal coordinate extraction covers titles/names, explicit appositions,
 * and the "there once was ..."/"X was a ..." forms. */
static bool sp_key_at(const Knowledge*k,const NrxTokens*t,size_t a,const NrxTokens*q,SpSpan span,size_t*out){
    span=sp_strip(q,span);
    if(sp_empty(span)||a+sp_len(span)>t->n)return false;
    for(size_t j=0;j<sp_len(span);j++)if(!sp_word_same(k,t->w[a+j].k,q->w[span.a+j].k))return false;
    *out=a+sp_len(span);return true;
}
static void sp_nominal(const Knowledge*k,const SpQuery*q,const SpClause*c,const char*body,SpPick*p){
    const NrxTokens*t=&c->t;
    if(q->want!=SP_DESCRIPTION&&q->want!=SP_NAME&&q->want!=SP_OBJECT)return;
    if(sp_empty(q->subject)||q->neg)return;
    for(size_t a=0;a<t->n;a++){
        size_t z=0;if(!sp_key_at(k,t,a,&q->t,q->subject,&z)||!sp_direct_coordinate(body,c,a))continue;
        if(z<t->n&&nrx_gap(t,z,",(")){
            size_t end=z;
            while(end<t->n&&!sp_boundary_gap(t,end)&&!(end>z&&nrx_gap(t,end,",)"))&&!nrx_cop(t->w[end].k)&&!sp_query_verb(k,t,end,LX_PAST|LX_THIRD))end++;
            if(end>z&&sp_len((SpSpan){z,end})<12)sp_offer_span(p,c,(SpSpan){z,end},NULL,17);
        }
        if(z+1<t->n&&SP_IS(t->w[z].k,"named","called","dubbed","entitled")){
            SpSpan value=sp_forward_np(k,t,z+1,t->n,false);
            sp_offer_span(p,c,value,NULL,18);
        }
        if(a&&nrx_gap(t,a,",(")){
            size_t b=a;
            while(b>0&&!sp_pause_gap(t,b)&&!sp_aux(t->w[b-1].k)&&!sp_query_verb(k,t,b-1,LX_THIRD|LX_PAST)&&!sp_conj(t->w[b-1].k))b--;
            if(b<a&&sp_len((SpSpan){b,a})<10)sp_offer_span(p,c,(SpSpan){b,a},NULL,16);
        }
    }
}
/* Postposed WH coordinates occur in informal conversational reading.
 * Treat the material before the WH as a frame, not as a lexical request
 * for the word "what".  An explicit existential/copular anchor and
 * source clause must agree before extracting the missing complement. */
static void sp_postposed(const Knowledge*k,const char*body,const char*question,SpPick*p){
    NrxTokens q=sp_tokens(question,question+strlen(question));if(q.overflow||q.n<3||q.n>16)return;
    const char*tail=q.w[q.n-1].k;
    if(!SP_IS(tail,"what","who","where","when"))return;
    size_t pivot=SP_ABSENT;
    for(size_t j=1;j+1<q.n;j++)if(nrx_cop(q.w[j].k)){pivot=j;break;}
    if(pivot==SP_ABSENT)return;
    SpSpan subject={0,pivot};SpSpan rest={pivot+1,q.n-1};SpTense qt=sp_tense(q.w[pivot].k);
    while(subject.z>subject.a+1&&sp_adv(q.w[subject.z-1].k))subject.z--;
    const char*cursor=body;SpClause c={0};size_t rounds=0;
    while(rounds++<SP_MAX&&sp_sentence(&cursor,&c)){
        const NrxTokens*t=&c.t;
        if(t->overflow||!t->n||*c.z=='?')continue;
        for(size_t j=1;j<t->n;j++){
            if(!nrx_cop(t->w[j].k)||!sp_same_tense(qt,sp_tense(t->w[j].k))||sp_inside_quote(body,t->w[j].a))continue;
            SpEvent e=sp_event(k,t,j);
            if(e.negative||e.uncertain||sp_empty(e.subject)||sp_empty(e.object))continue;
            if(!sp_subject_equal(k,&q,subject,t,e.subject))continue;
            if(!sp_anchor(k,&q,rest,t,(SpSpan){e.after,e.right}))continue;
            sp_offer_span(p,&c,e.object,NULL,16);
        }
    }
}
/* Parse a complete inverted existential frame, allowing temporal adverbs
 * but not silently dropping a location, owner or other unhandled coordinate. */
static bool sp_existential_query_tail(const NrxTokens*t,size_t cop,size_t z,SpTense*tense){
    if(cop>=z)return false;
    size_t b=sp_skip_existential_adverbs(t,cop+1,z);
    if(b>=z||!sp_eq(t->w[b].k,"there"))return false;
    b=sp_skip_existential_adverbs(t,b+1,z);
    if(SP_IS(t->w[cop].k,"will","shall")){
        if(b>=z||!sp_eq(t->w[b].k,"be"))return false;
        *tense=SP_TENSE_FUTURE;
        return sp_skip_existential_adverbs(t,b+1,z)==z;
    }
    if(sp_eq(t->w[cop].k,"had")){
        if(b>=z||!sp_eq(t->w[b].k,"been"))return false;
        *tense=SP_TENSE_PAST;
        return sp_skip_existential_adverbs(t,b+1,z)==z;
    }
    if(!nrx_cop(t->w[cop].k))return false;
    if(b+3==z&&sp_eq(t->w[b].k,"going")&&sp_eq(t->w[b+1].k,"to")&&sp_eq(t->w[b+2].k,"be")){
        *tense=SP_TENSE_FUTURE;return true;
    }
    if(b!=z)return false;
    *tense=sp_tense(t->w[cop].k);return true;
}
/* Copular property assertion: return the first value token only when
 * the finite predicate and its temporal coordinate are explicit. */
static bool sp_property_value(const NrxTokens*t,size_t a,SpTense wanted,size_t*value){
    if(a>=t->n)return false;
    SpTense actual=sp_tense(t->w[a].k);
    size_t b=sp_skip_existential_adverbs(t,a+1,t->n);
    if(SP_IS(t->w[a].k,"will","shall")){
        if(b>=t->n||!sp_eq(t->w[b].k,"be"))return false;
        b=sp_skip_existential_adverbs(t,b+1,t->n);
    }else if(sp_eq(t->w[a].k,"had")){
        if(b>=t->n||!sp_eq(t->w[b].k,"been"))return false;
        b=sp_skip_existential_adverbs(t,b+1,t->n);
    }else if(!nrx_cop(t->w[a].k))return false;
    if(!sp_same_tense(wanted,actual)||b>=t->n||sp_boundary_gap(t,b))return false;
    *value=b;return true;
}
/* Distinguish possession of an attribute from the copular realization.
 * A future auxiliary licenses only the explicitly following possession
 * predicate; no arbitrary future event may be turned into a property. */
static bool sp_property_possession(const NrxTokens*t,size_t a,SpTense wanted,size_t*after){
    if(a>=t->n)return false;
    size_t b=a;SpTense actual=SP_TENSE_ANY;
    if(SP_IS(t->w[a].k,"will","shall")){
        actual=SP_TENSE_FUTURE;
        b=sp_skip_existential_adverbs(t,a+1,t->n);
        if(b>=t->n||!SP_IS(t->w[b].k,"have","contain"))return false;
    }else if(SP_IS(t->w[a].k,"has","have","contains"))actual=SP_TENSE_PRESENT;
    else if(SP_IS(t->w[a].k,"had","contained"))actual=SP_TENSE_PAST;
    else return false;
    if(!sp_same_tense(wanted,actual))return false;
    b=sp_skip_existential_adverbs(t,b+1,t->n);
    if(b>=t->n||sp_boundary_gap(t,b))return false;
    *after=b;return true;
}
/* A nominal owner after a relation marker may carry an article even
 * when its request equivalent is bare. Retain the full owner's lexical
 * span, and never cross a clause boundary to find it. */
static bool sp_nominal_owner_at(const Knowledge*k,const NrxTokens*t,size_t a,const NrxTokens*q,SpSpan owner,size_t*out){
    while(a<t->n&&sp_det(t->w[a].k)&&!sp_boundary_gap(t,a))a++;
    return a<t->n&&!sp_boundary_gap(t,a)&&sp_key_at(k,t,a,q,owner,out);
}
static bool sp_source_nominal_question(const Knowledge*k,const char*body,const char*question,SpPick*p){
    NrxTokens q=sp_tokens(question,question+strlen(question));if(q.overflow||q.n<3||q.n>24)return true;
    size_t i=0;while(i<q.n&&SP_IS(q.w[i].k,"and","please"))i++;
    if(i+2>=q.n)return true;
    if(!SP_IS(q.w[i].k,"what","which","who","how"))return true;
    bool count=sp_eq(q.w[i].k,"how")&&SP_IS(q.w[i+1].k,"many","much");
    SpTense nominal_tense=count?SP_TENSE_ANY:sp_tense(q.w[i+1].k);
    size_t a=i+2,z=q.n;
    SpSpan attribute={0,0},owner={0,0};
    if(count){
        size_t cop=SP_ABSENT;
        for(size_t j=a;j<z;j++){
            if(nrx_cop(q.w[j].k)||SP_IS(q.w[j].k,"will","shall","had")){cop=j;break;}
        }
        if(cop==SP_ABSENT||cop<=a)return true;
        if(!sp_existential_query_tail(&q,cop,z,&nominal_tense))return true;
        attribute=(SpSpan){a,cop};
        while(attribute.z>attribute.a&&sp_existential_adverb(q.w[attribute.z-1].k))attribute.z--;
        if(sp_empty(attribute))return true;
    }else if(nrx_cop(q.w[i+1].k)||SP_IS(q.w[i+1].k,"will","shall","had")){
        if(nominal_tense==SP_TENSE_FUTURE||sp_eq(q.w[i+1].k,"had")){
            const char*tail=nominal_tense==SP_TENSE_FUTURE?"be":"been";
            while(z>a&&sp_existential_adverb(q.w[z-1].k))z--;
            if(z<=a||!sp_eq(q.w[z-1].k,tail))return true;
            z--;
            while(z>a&&sp_existential_adverb(q.w[z-1].k))z--;
        }
        while(a<z&&sp_det(q.w[a].k))a++;
        if(a+1>=z)return true;
        for(size_t j=a;j+1<z;j++)if(sp_eq(q.w[j].k,"of")&&j>a){attribute=(SpSpan){a,j};owner=(SpSpan){j+1,z};break;}
        if(sp_empty(owner)&&a+1<z){
            size_t n=strlen(q.w[a].k);
            if(n>2&&sp_eq(q.w[a].k+n-2,"'s")){q.w[a].k[n-2]=0;owner=(SpSpan){a,a+1};attribute=(SpSpan){a+1,z};}
        }
        if(sp_empty(owner)||sp_empty(attribute))return true;
    }else return true;
    const char*cursor=body;SpClause c={0};size_t rounds=0;
    while(rounds++<SP_MAX&&sp_sentence(&cursor,&c)){
        const NrxTokens*t=&c.t;if(t->overflow||!t->n||*c.z=='?')continue;
        bool uncertain=false;
        for(size_t j=0;j<t->n;j++)if(sp_neg(t->w[j].k)||sp_uncertain(t->w[j].k)||SP_IS(t->w[j].k,"or","either"))uncertain=true;
        if(uncertain)continue;
        if(count){
            for(size_t j=0;j<t->n;j++){
                if(!sp_number(t->w[j].k)||(j&&sp_number(t->w[j-1].k))||!sp_direct_coordinate(body,&c,j))continue;
                if(!sp_same_tense(nominal_tense,sp_existential_quantity_tense(t,j)))continue;
                size_t b=j+1;while(b<t->n&&sp_number(t->w[b].k))b++;
                size_t end=0;if(sp_key_at(k,t,b,&q,attribute,&end))sp_offer_span(p,&c,(SpSpan){j,b},NULL,17);
            }continue;
        }
        for(size_t j=0;j<t->n;j++){
            size_t own=0,prop=0,value=0;
            if(!sp_direct_coordinate(body,&c,j))continue;
            /* Owner's property is Value. */
            if(sp_len(owner)==1){
                char possessed[82];int n=snprintf(possessed,sizeof possessed,"%s's",q.w[owner.a].k);
                if(n>0&&(size_t)n<sizeof possessed&&sp_eq(t->w[j].k,possessed)&&sp_key_at(k,t,j+1,&q,attribute,&prop)&&sp_property_value(t,prop,nominal_tense,&value))
                    sp_offer_span(p,&c,sp_forward_np(k,t,value,t->n,true),NULL,22);
            }
            /* Property of Owner is Value. */
            if(sp_key_at(k,t,j,&q,attribute,&prop)&&prop<t->n&&sp_eq(t->w[prop].k,"of")&&sp_nominal_owner_at(k,t,prop+1,&q,owner,&own)&&sp_property_value(t,own,nominal_tense,&value))
                sp_offer_span(p,&c,sp_forward_np(k,t,value,t->n,true),NULL,22);
            /* Owner has a property of Value. */
            if(sp_key_at(k,t,j,&q,owner,&own)&&sp_property_possession(t,own,nominal_tense,&value)){
                size_t b=value;while(b<t->n&&sp_det(t->w[b].k))b++;
                if(sp_key_at(k,t,b,&q,attribute,&prop)&&prop+1<t->n&&SP_IS(t->w[prop].k,"of","at"))
                    sp_offer_span(p,&c,sp_forward_np(k,t,prop+1,t->n,true),NULL,22);
            }
        }
    }
    return true;
}
static bool sp_finish(SpPick*p,Evidence*out,bool*polar){
    bool ok=!p->failed;
    if(ok&&p->found&&!p->conflict){
        ChatBuf proof={0};ok=cb_add(&proof,p->source);
        if(ok&&p->context)ok=cb_add(&proof,"\n")&&cb_add(&proof,p->context);
        if(ok)ok=evidence_add(out,p->value,"原文述語・役割座標の独立照合",proof.s,"hds-score-source-profile-v1");
        if(ok)*polar=p->polar;
        free(proof.s);
    }
    free(p->value);free(p->source);free(p->context);return ok;
}
static void sp_run_query(const Knowledge*k,const char*body,const ReadIndex*index,const SpQuery*q,SpPick*pick){
    const char*cursor=body;SpClause clause={0};size_t count=0;
    const char*probe=body;bool single=sp_sentence(&probe,&clause)&&!sp_sentence(&probe,&clause);
    while(count++<SP_MAX&&sp_sentence(&cursor,&clause)&&!pick->failed){
        const NrxTokens*t=&clause.t;if(!t->n||t->overflow||*clause.z=='?')continue;
        if(q->want==SP_AGE){sp_project_age(k,q,&clause,body,pick);continue;}
        if(q->want==SP_QUANTITY&&!sp_empty(q->head)&&q->cop&&sp_len(q->subject)==1&&sp_eq(q->t.w[q->subject.a].k,"there")){
            /* This existential coordinate already has a source-aware
               projector. Generic copular event projection does not bind
               "going to be" to its prospective tense and must not
               reintroduce a quantity excluded by that projector. */
            sp_project_quantity(k,q,&clause,pick,(SpSpan){0,t->n},8,body);
            continue;
        }
        if(q->cop)sp_nominal(k,q,&clause,body,pick);
        for(size_t j=0;j<t->n;j++)if(sp_predicate_at(k,q,t,j)&&!sp_inside_quote(body,t->w[j].a)){
            SpEvent e=sp_event(k,t,j);
            sp_project_event(k,index,q,&clause,e,pick,single);
        }
    }
}
/* Open predicate requests use a separate Japanese-basis coordinate:
 * 行為主体／作用／対象／時制／相／付帯条件. The source's predicate is
 * not selected by an answer template or by a fixed list of actions. */
typedef enum {SP_OPEN_ACTION,SP_OPEN_OCCURRENCE,SP_OPEN_PATIENT} SpOpenKind;
typedef struct {
    NrxTokens t;
    SpOpenKind kind;
    SpSpan subject,condition;
    char prep[32];
    SpTense tense;
    bool progressive,perfect,negative;
} SpOpenQuery;

static bool sp_open_qualifier(SpOpenQuery*q,size_t j){
    if(j==q->t.n)return true;
    if(!SP_IS(q->t.w[j].k,"in","at","on","during","with","to","from","for","about","near","inside","outside","before","after"))return false;
    if(j+1>=q->t.n||!sp_np(&q->t,(SpSpan){j+1,q->t.n}))return false;
    snprintf(q->prep,sizeof q->prep,"%.31s",q->t.w[j].k);
    q->condition=(SpSpan){j+1,q->t.n};
    return true;
}
static bool sp_open_parse(const Knowledge*k,const char*raw,SpOpenQuery*q){
    memset(q,0,sizeof *q);q->t=sp_tokens(raw,raw+strlen(raw));
    const NrxTokens*t=&q->t;size_t a=0;
    if(t->overflow||t->n<2||t->n>40)return false;
    if(sp_eq(t->w[a].k,"and"))a++;
    if(a+1>=t->n||!sp_eq(t->w[a].k,"what"))return false;
    a++;
    if(SP_IS(t->w[a].k,"happened","happens")){
        q->tense=sp_eq(t->w[a].k,"happened")?SP_TENSE_PAST:SP_TENSE_PRESENT;
        q->kind=SP_OPEN_OCCURRENCE;
        if(a+1<t->n&&sp_eq(t->w[a+1].k,"to")){
            /* Explicit affected participant: the whole remaining NP
               is the patient, not a location or a guessed event. */
            q->kind=SP_OPEN_PATIENT;q->subject=(SpSpan){a+2,t->n};
            return sp_np(t,q->subject);
        }
        return sp_open_qualifier(q,a+1);
    }
    const char*aux=t->w[a].k;
    if(!SP_IS(aux,"did","do","does","was","were","is","are","will","shall","has","have","had"))return false;
    q->kind=SP_OPEN_ACTION;q->tense=sp_tense(aux);
    q->progressive=nrx_cop(aux);q->perfect=SP_IS(aux,"has","have","had");
    const char*required=q->progressive?"doing":q->perfect?"done":"do";
    for(size_t j=a+2;j<t->n;j++){
        if(!sp_eq(t->w[j].k,required))continue;
        size_t z=j;
        if(z>a+1&&sp_eq(t->w[z-1].k,"not")){q->negative=true;z--;}
        q->subject=(SpSpan){a+1,z};
        if(!sp_np(t,q->subject)||!sp_open_qualifier(q,j+1))return false;
        /* No verb clause inside the query's subject. */
        for(size_t x=q->subject.a+1;x<q->subject.z;x++)
            if(sp_query_verb(k,t,x,LX_PAST|LX_THIRD)&&!t->w[x].name&&
               !sp_det(t->w[x-1].k)&&!nrx_prep(t->w[x-1].k))return false;
        return true;
    }
    return false;
}
static bool sp_open_condition(const Knowledge*k,const SpOpenQuery*q,const NrxTokens*t,SpEvent e){
    if(sp_empty(q->condition))return true;
    if(q->kind==SP_OPEN_ACTION&&sp_eq(q->prep,"to")&&sp_span_equal(k,&q->t,q->condition,t,e.object))return true;
    for(size_t j=e.left;j<e.right;j++){
        if(j==e.verb||!sp_eq(q->prep,t->w[j].k))continue;
        /* A phrase inside the subject does not qualify the event. */
        if(j>=e.subject.a&&j<e.subject.z)continue;
        SpSpan r=sp_forward_np(k,t,j+1,e.right,false);
        if(sp_span_equal(k,&q->t,q->condition,t,r))return true;
    }
    return false;
}
static bool sp_open_actual(const NrxTokens*t,SpEvent e){
    if(e.uncertain||sp_empty(e.subject)||!sp_np(t,e.subject)||e.right<=e.verb||e.right>t->n)return false;
    for(size_t j=e.left;j<e.right;j++){
        const char*w=t->w[j].k;
        /* Clause-level uncertainty and conditional boundaries cannot
           be dropped simply because the subject is otherwise exact. */
        if(SP_IS(w,"if","unless","either","or","whether","perhaps","possibly","maybe","allegedly","reportedly","supposedly"))return false;
    }
    if(e.right<t->n&&SP_IS(t->w[e.right].k,"if","unless","or","whether"))return false;
    return true;
}
static bool sp_open_subject(const Knowledge*k,const SpOpenQuery*q,const NrxTokens*t,SpSpan r,bool single){
    if(sp_empty(r))return false;
    SpSpan a=sp_strip(&q->t,q->subject),b=sp_strip(t,r);
    if(sp_empty(a)||sp_empty(b))return false;
    if(!single&&((sp_len(a)==1&&sp_personal(q->t.w[a.a].k))||
                 (sp_len(b)==1&&sp_personal(t->w[b.a].k))))return false;
    return sp_span_equal(k,&q->t,a,t,b);
}
static bool sp_open_patient_predicate(const Knowledge*k,const NrxTokens*t,SpEvent e){
    /* An active intransitive change has an affected subject. A generic
       active verb with an object instead requires that object to match.
       The distinction prevents returning what the queried patient did
       when the question asks what happened to it. */
    if(!sp_empty(e.object))return false;
    static const char*const stems[]={"fall","break","collapse","sink","disappear","vanish","die","arrive","depart","return","spill","melt","freeze","burst","crash","rise","drop","shatter","explode","decay","recover","escape","slip","trip","fail","stop","sleep","wake","land","float","roll","move","change","grow","shrink","fall apart",NULL};
    for(size_t j=0;stems[j];j++)if(nrx_match(k,t,e.verb,e.tense==SP_TENSE_PAST?LX_PAST:(LX_BASE|LX_THIRD),stems[j]))return true;
    return false;
}
static bool sp_open_affected_object(const Knowledge*k,const NrxTokens*t,SpEvent e){
    static const char*const stems[]={"repair","break","fix","damage","destroy","remove","replace","move","carry","push","pull","open","close","lock","unlock","turn","cut","burn","paint","wash","clean","drop","lift","bend","fold","tear","crush","bury","build","make","give","send","deliver","steal","take","lose","sell","buy","hit","catch","rescue","release","free","injure","kill","help","save","change","melt","freeze","heat","cool","fill","empty","pour","throw","plant","harvest","water","feed","dress","cover","uncover",NULL};
    for(size_t j=0;stems[j];j++)if(nrx_match(k,t,e.verb,e.tense==SP_TENSE_PAST?LX_PAST:(LX_BASE|LX_THIRD),stems[j]))return true;
    return false;
}
static void sp_open_offer(SpPick*p,const SpClause*c,size_t a,size_t z,int rank){
    if(a>=z||z>c->t.n||z-a>50)return;
    char*v=chat_slice(c->t.w[a].a,(size_t)(c->t.w[z-1].z-c->t.w[a].a));
    if(!v){p->failed=true;return;}
    sp_offer(p,v,c,NULL,rank,false);free(v);
}
static SpTense sp_open_infer_tense(const Knowledge*k,const NrxTokens*t,SpEvent e){
    if(e.tense!=SP_TENSE_ANY)return e.tense;
    if(e.first!=e.verb||sp_empty(e.subject))return SP_TENSE_ANY;
    SpSpan r=sp_strip(t,e.subject);if(sp_empty(r))return SP_TENSE_ANY;
    const char*h=t->w[r.z-1].k;
    bool plural=SP_IS(h,"i","you","we","they")||(!sp_name_sequence(t,r)&&lexical_nominal_number(h)==2);
    bool singular=SP_IS(h,"he","she","it")||(!plural&&(sp_name_sequence(t,r)||lexical_nominal_number(h)==1));
    bool past=sp_query_verb(k,t,e.verb,LX_PAST);
    bool base=sp_query_verb(k,t,e.verb,LX_BASE);
    if(singular&&past)return SP_TENSE_PAST; /* base cannot agree */
    if(plural&&base&&!past)return SP_TENSE_PRESENT;
    return SP_TENSE_ANY;
}
static void sp_open_run(const Knowledge*k,const char*body,const SpOpenQuery*q,SpPick*p){
    const char*cursor=body,*probe=body;SpClause c={0};
    bool single=sp_sentence(&probe,&c)&&!sp_sentence(&probe,&c);
    size_t count=0;
    while(count++<SP_MAX&&sp_sentence(&cursor,&c)&&!p->failed){
        const NrxTokens*t=&c.t;
        if(t->overflow||!t->n||*c.z=='?')continue;
        for(size_t j=0;j<t->n;j++){
            /* Only finite or auxiliary-supported predicates qualify.
               A noun with a verbal dictionary entry is not evidence. */
            if(sp_inside_quote(body,t->w[j].a)||
               (!sp_query_verb(k,t,j,LX_PAST)&&!sp_query_verb(k,t,j,LX_THIRD)&&
                !sp_query_verb(k,t,j,LX_BASE)&&!sp_query_verb(k,t,j,LX_PART)&&!sp_query_verb(k,t,j,LX_ING))||t->w[j].name)continue;
            if(j&&sp_det(t->w[j-1].k))continue;
            SpEvent e=sp_event(k,t,j);
            e.tense=sp_open_infer_tense(k,t,e);
            if(!sp_open_actual(t,e)||e.cop||e.tense!=q->tense||
               !sp_open_condition(k,q,t,e))continue;
            if(e.first==j&&!sp_query_verb(k,t,j,e.tense==SP_TENSE_PAST?LX_PAST:(LX_THIRD|LX_BASE)))continue;
            /* Keep the first auxiliary as part of a positive perfect,
               negative event or delivery of a passive occurrence. */
            bool pastperfect=false,prospective=false;
            for(size_t a=e.first;a<j;a++){
                if(SP_IS(t->w[a].k,"had","has","have"))pastperfect=true;
                if(SP_IS(t->w[a].k,"will","shall"))prospective=true;
            }
            if(q->kind==SP_OPEN_ACTION){
                if(e.passive||e.progressive!=q->progressive||e.negative!=q->negative||
                   (q->perfect&&!pastperfect)||!sp_open_subject(k,q,t,e.subject,single))continue;
                if(q->tense==SP_TENSE_FUTURE&&!prospective)continue;
                /* For a bare past/present action the finite source
                   predicate is the answer. For continuous requests
                   use the participle, for negation keep the auxiliary. */
                size_t start=q->negative?e.first:j;
                sp_open_offer(p,&c,start,e.right,20);
            }else{
                if(e.negative||e.progressive||pastperfect)continue;
                if(q->kind==SP_OPEN_PATIENT){
                    bool affected=(e.passive||sp_open_patient_predicate(k,t,e))&&
                        sp_open_subject(k,q,t,e.subject,single);
                    if(!e.passive&&!affected&&!sp_empty(e.object)&&sp_open_affected_object(k,t,e))
                        affected=sp_open_subject(k,q,t,e.object,single);
                    if(!affected)continue;
                }
                /* Occurrence requests need the subject as well as the
                   predicate; an isolated predicate is not a proposition. */
                if(e.subject.z>e.first||e.subject.a>=e.right)continue;
                sp_open_offer(p,&c,e.subject.a,e.right,20);
            }
        }
    }
    /* Never silently treat a partial traversal as exhaustive. */
    if(*cursor)p->conflict=true;
}
static void sp_open_profile(const Knowledge*k,const char*body,const char*q,SpPick*p){
    SpOpenQuery o;
    if(sp_open_parse(k,q,&o))sp_open_run(k,body,&o,p);
}

/* 感覚・状態の補語: manner is not always an adverbial manner.
 * In a linking predicate (feel/look/sound/taste/smell) the requested
 * value is the explicit subject property, not an action on an object.
 * No emotion or physical property is inferred from behaviour alone. */
static bool sp_state_word(const Knowledge*k,const char*w){
    if(SP_IS(w,"happy","sad","angry","afraid","scared","tired","sleepy","hungry","thirsty","excited","bored","surprised","worried","nervous","anxious","upset","lonely","proud","ashamed","confused","relieved","disappointed","embarrassed","grateful","comfortable","uncomfortable","calm","quiet","sick","ill","well","fine","better","worse","good","bad","cold","warm","hot","cool","soft","hard","rough","smooth","sweet","sour","bitter","salty","fresh","stale","bright","dark","beautiful","ugly","strange","odd","nice","terrible","wonderful","loud","faint","clear","dull","heavy","light","wet","dry","safe","unsafe","ready","weak","strong","painful","pleasant","unpleasant","different","similar","normal","unusual","great","awful"))return true;
    LexSenses x={0};return k->lexicon&&lexicon_senses(k->lexicon,w,LEX_EN,LEX_ADJ,&x)&&x.n&&!x.limited;
}
static bool sp_state_link(const char*w){return SP_IS(w,"feel","look","sound","taste","smell","seem","appear");}
static void sp_state_run(const Knowledge*k,const char*body,const SpQuery*q,SpPick*p){
    if(q->want!=SP_MANNER||q->neg||q->passive||sp_empty(q->subject)||!sp_empty(q->object)||
       !sp_state_link(q->lemma)||*q->prep)return;
    const char*cursor=body,*probe=body;SpClause c={0};
    bool single=sp_sentence(&probe,&c)&&!sp_sentence(&probe,&c);size_t count=0;
    while(count++<SP_MAX&&sp_sentence(&cursor,&c)&&!p->failed){
        const NrxTokens*t=&c.t;if(t->overflow||*c.z=='?')continue;
        for(size_t j=0;j<t->n;j++){
            if(!sp_predicate_at(k,q,t,j)||sp_inside_quote(body,t->w[j].a))continue;
            SpEvent e=sp_event(k,t,j);e.tense=sp_open_infer_tense(k,t,e);
            if(!sp_open_actual(t,e)||e.negative||e.passive||e.progressive!=q->progressive||
               e.tense!=q->tense||e.after>=e.right)continue;
            /* A linking predicate can report an appearance; only its
               property coordinate is supplied, not an independent fact. */
            SpSpan a=sp_strip(&q->t,q->subject),b=sp_strip(t,e.subject);
            if(sp_empty(a)||sp_empty(b)||!sp_span_equal(k,&q->t,a,t,b))continue;
            if(!single&&((sp_len(a)==1&&sp_personal(q->t.w[a.a].k))||
                         (sp_len(b)==1&&sp_personal(t->w[b.a].k))))continue;
            size_t begin=j+1;
            if(begin>=e.right)continue;
            size_t z=begin;bool adj=false;
            /* Modifier + adjective or coordinated adjectives; an
               unresolved noun/verb after a sensory action is excluded. */
            for(;z<e.right&&z-begin<16;z++){
                const char*w=t->w[z].k;
                if(nrx_prep(w)||sp_clause_intro(w)||sp_time_word(w)||sp_pause_gap(t,z))break;
                if(SP_IS(w,"and","but")){
                    if(!adj||z+1>=e.right||!sp_state_word(k,t->w[z+1].k))break;
                    continue;
                }
                if(sp_state_word(k,w)){adj=true;continue;}
                if(!adj&&sp_adv(w)&&!sp_uncertain(w))continue;
                break;
            }
            if(!adj||z<=begin)continue;
            if(z<e.right&&!nrx_prep(t->w[z].k)&&!sp_clause_intro(t->w[z].k)&&
                !sp_time_word(t->w[z].k)&&!sp_pause_gap(t,z))continue;
            sp_open_offer(p,&c,begin,z,20);
        }
    }
    if(*cursor)p->conflict=true;
}
static void sp_state_profile(const Knowledge*k,const char*body,const char*question,SpPick*p){
    SpQuery q;if(sp_question(k,question,&q))sp_state_run(k,body,&q,p);
}

#include "chat_source_views_private.h"
#include "chat_source_assertions_private.h"
#include "chat_source_clausegraph_private.h"

bool reading_score_profile(const Knowledge*k,const char*body,const ReadIndex*index,const char*question,Evidence*out,bool*polar){
    if(!k||!body||!index||!question||!out||!polar||out->n||index->hard_limited||
        strlen(body)>CHAT_DOCUMENT_MAX||strlen(question)>CHAT_TEXT_MAX)return true;
    SpQuery q={0};char*resolved=reading_resolve_question(k,index,question);
    if(!resolved)return false;
    SpPick pick={0};
    /* The typed state complement is more specific than the old generic
       manner coordinate (e.g. "very tired" is not merely "very").
       All other existing routes keep their original precedence. */
    sp_state_profile(k,body,resolved,&pick);
    if(!pick.found&&!pick.failed&&!pick.conflict&&!chat_equal(resolved,question))sp_state_profile(k,body,question,&pick);
    if(!pick.found&&!pick.failed&&!pick.conflict&&sp_question(k,resolved,&q))sp_run_query(k,body,index,&q,&pick);
    if(!pick.found&&!pick.failed&&!pick.conflict&&!chat_equal(resolved,question)&&sp_question(k,question,&q))sp_run_query(k,body,index,&q,&pick);
    if(!pick.found&&!pick.failed&&!pick.conflict)sp_postposed(k,body,question,&pick);
    if(!pick.found&&!pick.failed&&!pick.conflict)sp_source_nominal_question(k,body,resolved,&pick);
    if(!pick.found&&!pick.failed&&!pick.conflict&&!chat_equal(resolved,question))sp_source_nominal_question(k,body,question,&pick);
    if(!pick.found&&!pick.failed&&!pick.conflict)sp_open_profile(k,body,resolved,&pick);
    if(!pick.found&&!pick.failed&&!pick.conflict&&!chat_equal(resolved,question))sp_open_profile(k,body,question,&pick);
    if(!pick.found&&!pick.failed&&!pick.conflict)sp_source_views_profile(k,body,resolved,&pick);
    if(!pick.found&&!pick.failed&&!pick.conflict&&!chat_equal(resolved,question))sp_source_views_profile(k,body,question,&pick);
    if(!pick.found&&!pick.failed&&!pick.conflict)sp_assertion_profile(k,body,resolved,&pick);
    if(!pick.found&&!pick.failed&&!pick.conflict&&!chat_equal(resolved,question))sp_assertion_profile(k,body,question,&pick);
    if(!pick.found&&!pick.failed&&!pick.conflict)sp_clausegraph_profile(k,body,index,resolved,&pick);
    if(!pick.found&&!pick.failed&&!pick.conflict&&!chat_equal(resolved,question))sp_clausegraph_profile(k,body,index,question,&pick);
    free(resolved);
    /* A true and contradicted identical request may not be decided by
       encounter order or by a weak profile. */
    return sp_finish(&pick,out,polar);
}

