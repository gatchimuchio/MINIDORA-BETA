/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_next_relation_private.h"

/* Structured source relation provider. A row's first field/explicit
 * name or a record's own heading identifies the subject; the column or
 * record label identifies the requested relation. Different subjects
 * and fields are never merged merely because their words overlap. */
#define NRS_FIELDS 48u
#define NRS_KEY 160u
typedef struct {const char*a,*z;} NrsText;
typedef struct {NrsText key,value;} NrsField;
typedef struct {NrsText cell[NRS_FIELDS];size_t n;} NrsRow;
typedef struct {NrsField fields[NRS_FIELDS];size_t n;NrsText subject,proof;bool overflow;} NrsRecord;
typedef struct{char subject[NRS_KEY],relation[NRS_KEY];bool valid;} NrsQuery;
static NrsText nrs_trim(NrsText x){
    while(x.a<x.z&&isspace((unsigned char)*x.a))x.a++;
    while(x.z>x.a&&isspace((unsigned char)x.z[-1]))x.z--;
    if(x.z-x.a>=4&&x.a[0]=='*'&&x.a[1]=='*'&&x.z[-1]=='*'&&x.z[-2]=='*'){x.a+=2;x.z-=2;}
    return x;
}
static bool nrs_text(NrsText x){return x.a&&x.a<x.z;}
static bool nrs_line(const char**cursor,NrsText*x){
    const char*p=*cursor;if(!*p)return false;
    x->a=p;const char*z=strchr(p,'\n');if(!z)z=p+strlen(p);x->z=z;*cursor=*z?z+1:z;return true;
}
static bool nrs_key(NrsText span,char out[NRS_KEY]){
    if(!nrs_text(span)||span.z-span.a>1024)return false;
    NrxTokens t=nrx_tokenize(span.a,span.z);
    if(t.overflow||!t.n)return false;
    size_t j=0,n=0;out[0]=0;
    while(j<t.n&&nrx_det(t.w[j].k))j++;
    for(;j<t.n;j++){
        size_t len=strlen(t.w[j].k);
        if(n+len+(n?1:0)>=NRS_KEY)return false;
        if(n)out[n++]=' ';
        memcpy(out+n,t.w[j].k,len);n+=len;
    }
    out[n]=0;return n>0;
}
static bool nrs_span_key(const NrxTokens*t,NrxSpan s,char out[NRS_KEY]){
    if(s.a>=s.z||s.z>t->n)return false;
    return nrs_key((NrsText){t->w[s.a].a,t->w[s.z-1].z},out);
}
static const char*nrs_canon(const char*s){
    static const char*const groups[][12]={
        {"name","full name","official name","formal name",NULL},
        {"birth date","date of birth","birthday","born on",NULL},
        {"birthplace","birth place","place of birth","born in",NULL},
        {"death date","date of death","died on",NULL},
        {"death place","place of death","died in",NULL},
        {"occupation","job","profession",NULL},
        {"nationality",NULL},
        {"headquarters","head office","hq","headquarters location",NULL},
        {"founding date","foundation date","date founded","established on","establishment date",NULL},
        {"founder","founders","founded by","established by",NULL},
        {"publication date","date published","publication year","published on",NULL},
        {"author","writer","written by",NULL},
        {"director","directed by",NULL},
        {"manufacturer","maker","manufactured by",NULL},
        {"population","population size","number of inhabitants","number of residents",NULL},
        {"age","age in years",NULL},
        {"location","located in","site","situated in",NULL},
        {"residence","place of residence","lives in",NULL},
        {"price","list price",NULL},
        {"color","colour",NULL},
        {"mass",NULL},
        {"weight",NULL},
        {"area","surface area",NULL},
        {"acronym","abbreviation","initialism",NULL},
        {"parent organization","parent organisation","parent company",NULL},
        {"employer","employment organization","employment organisation",NULL},
        {"duration","running time",NULL}
    };
    for(size_t j=0;j<sizeof groups/sizeof groups[0];j++)if(nrx_is(s,groups[j]))return groups[j][0];
    return s;
}
static bool nrs_match(const char*relation,NrsText field){
    char key[NRS_KEY]={0};return nrs_key(nrs_trim(field),key)&&!strcmp(nrs_canon(relation),nrs_canon(key));
}
static bool nrs_relation(const NrxTokens*q,NrxSpan field,NrsQuery*out){
    return nrs_span_key(q,field,out->relation)&&strlen(out->relation)>1;
}
static bool nrs_subject(const NrxTokens*q,NrxSpan subject,NrsQuery*out){
    return nrs_span_key(q,subject,out->subject);
}
static bool nrs_parseq(const char*s,NrsQuery*out){
    NrxTokens t=nrx_tokenize(s,s+strlen(s));
    if(t.overflow||t.n<3||nrx_risky(&t))return false;
    const size_t n=t.n;
    bool when=nrx_eq(&t,0,"when"),where=nrx_eq(&t,0,"where");
    if((when||where)&&nrx_aux(t.w[1].k)){
        size_t e=n-1;
        const char*field=NULL;
        if(nrx_eq(&t,e,"born"))field=when?"birth date":"birthplace";
        else if(NRX_IS(t.w[e].k,"die","died"))field=when?"death date":"death place";
        else if(NRX_IS(t.w[e].k,"founded","established")&&when)field="founding date";
        else if(nrx_eq(&t,e,"published")&&when)field="publication date";
        else if(nrx_eq(&t,e,"released")&&when)field="release date";
        else if(NRX_IS(t.w[e].k,"live","lives","reside","resides")&&where)field="residence";
        else if(NRX_IS(t.w[e].k,"located","situated")&&where)field="location";
        if(field&&e>2&&nrs_subject(&t,(NrxSpan){2,e},out)){strcpy(out->relation,field);return true;}
    }
    if(nrx_eq(&t,0,"how")&&nrx_eq(&t,1,"old")&&nrx_cop(t.w[2].k)&&n>3){
        strcpy(out->relation,"age");return nrs_subject(&t,(NrxSpan){3,n},out);
    }
    if(!NRX_IS(t.w[0].k,"what","who","which")||(!nrx_cop(t.w[1].k)&&!nrx_do(t.w[1].k)))return false;
    size_t a=2;
    /* "What is the population of Riverdale?" */
    NrsQuery first={0};bool have_first=false;
    for(size_t j=a+1;j+1<n;j++){
        if(!nrx_eq(&t,j,"of")&&!nrx_eq(&t,j,"for"))continue;
        NrsQuery candidate={0};
        if(!nrs_relation(&t,(NrxSpan){a,j},&candidate)||!nrs_subject(&t,(NrxSpan){j+1,n},&candidate))continue;
        if(nrs_canon(candidate.relation)!=candidate.relation){*out=candidate;return true;}
        if(!have_first){first=candidate;have_first=true;}
    }
    if(have_first){*out=first;return true;}
    /* "What is Mina's job?" Preserve multiword possessors. */
    for(size_t j=a;j+1<n;j++){
        const char*k=t.w[j].k;size_t len=strlen(k);
        if(len<3||strcmp(k+len-2,"'s"))continue;
        const char*z=t.w[j].z-2;
        if(nrs_key((NrsText){t.w[a].a,z},out->subject)&&nrs_relation(&t,(NrxSpan){j+1,n},out))return true;
    }
    /* A subjectless explicit field is allowed for one unambiguous record,
       never by choosing the first row of a table. */
    out->subject[0]=0;
    return nrs_relation(&t,(NrxSpan){a,n},out);
}
static bool nrs_subject_field(NrsText key){
    char k[NRS_KEY]={0};if(!nrs_key(key,k))return false;
    return NRX_IS(k,"name","full name","official name","subject","record","entity","city","country","team","person","organization","organisation","company","title","product","model","item","place","species","school","station","project","program","programme","artist","album","book","film","movie","vehicle","building","village","town");
}
static bool nrs_valid_value(NrsText v){
    v=nrs_trim(v);if(!nrs_text(v)||v.z-v.a>512)return false;
    char s[NRS_KEY]={0};
    if(nrs_key(v,s)&&NRX_IS(s,"unknown","not available","not applicable","unspecified","unavailable","n a","tbd","to be determined"))return false;
    if(v.z-v.a==1&&(*v.a=='-'||*v.a=='?'))return false;
    if(v.z-v.a==3&&!strncmp(v.a,"—",3))return false;
    return true;
}
static void nrs_emit(NrxPick*pick,NrsText value,NrsText proof){
    value=nrs_trim(value);
    if(!nrs_valid_value(value)||!nrx_span_valid(proof.a,proof.z))return;
    char*v=chat_slice(value.a,(size_t)(value.z-value.a));
    if(!v){pick->failed=true;return;}
    nrx_accept_value(pick,v,proof.a,proof.z);free(v);
}
static bool nrs_field(NrsText line,NrsField*out){
    line=nrs_trim(line);
    if(!nrs_text(line))return false;
    if(line.z-line.a>=2&&line.a[0]=='-'&&isspace((unsigned char)line.a[1])){line.a+=2;line=nrs_trim(line);}
    for(const char*p=line.a;p<line.z;p++){
        if(*p!=':'&&*p!='=')continue;
        const char*start=p+1;
        if(line.z-start>=2&&p-line.a>=2&&line.a[0]=='*'&&line.a[1]=='*'&&start[0]=='*'&&start[1]=='*')start+=2;
        NrsText key=nrs_trim((NrsText){line.a,p}),value=nrs_trim((NrsText){start,line.z});
        if(!nrs_text(key)||!nrs_valid_value(value)||key.z-key.a>80)return false;
        NrxTokens kt=nrx_tokenize(key.a,key.z);
        if(kt.overflow||!kt.n||kt.n>7)return false;
        for(size_t j=0;j<kt.n;j++)if(NRX_IS(kt.w[j].k,"said","says","saying","asked","asks","question","answer","replied"))return false;
        *out=(NrsField){key,value};return true;
    }
    return false;
}
static bool nrs_heading(NrsText line,NrsText*out){
    NrsText x=nrs_trim(line);if(!nrs_text(x)||x.z-x.a>120)return false;
    if(*x.a=='#'){
        while(x.a<x.z&&*x.a=='#')x.a++;
        x=nrs_trim(x);if(!nrs_text(x))return false;
        while(x.z>x.a&&x.z[-1]=='#')x.z--;
        x=nrs_trim(x);if(nrs_text(x)){*out=x;return true;}
    }
    if(x.z-x.a>=3&&x.a[0]=='['&&x.z[-1]==']'){x.a++;x.z--;*out=nrs_trim(x);return nrs_text(*out);}
    return false;
}
static bool nrs_subject_matches(const NrsQuery*q,NrsText x){
    char key[NRS_KEY]={0};return !q->subject[0]||(nrs_key(x,key)&&!strcmp(key,q->subject));
}
static void nrs_record_finish(const NrsQuery*q,NrsRecord*r,NrxPick*pick,size_t*unkeyed){
    /* A record requires a structural marker plus field(s) or at least two
       consecutive key/value rows. A dialogue speaker label is not a data
       record in isolation. */
    if(r->overflow||!r->n||(!r->subject.a&&r->n<2)){*r=(NrsRecord){0};return;}
    NrsText subject=r->subject;
    if(!subject.a){
        /* Explicit name/subject label takes precedence; other possible
           entity types only identify the record in first-field position. */
        for(size_t j=0;j<r->n;j++){
            char key[NRS_KEY]={0};
            const NrsField*f=r->fields+j;
            if(nrs_key(f->key,key)&&NRX_IS(key,"name","full name","official name","subject","record","entity")){subject=f->value;break;}
        }
        if(!subject.a&&nrs_subject_field(r->fields[0].key))subject=r->fields[0].value;
    }
    if(q->subject[0]&&!nrs_subject_matches(q,subject)){*r=(NrsRecord){0};return;}
    bool answered=false;
    for(size_t j=0;j<r->n&&!pick->failed;j++){
        if(!nrs_match(q->relation,r->fields[j].key))continue;
        nrs_emit(pick,r->fields[j].value,r->proof);answered=true;
    }
    if(answered&&!q->subject[0]){
        (*unkeyed)++;
        if(*unkeyed>1)pick->conflict=true;
    }
    *r=(NrsRecord){0};
}
static void nrs_records(const char*body,const NrsQuery*q,NrxPick*out){
    NrsRecord r={0};NrsText l;const char*p=body;size_t unkeyed=0;
    while(!out->failed&&!out->conflict&&nrs_line(&p,&l)){
        NrsField f;NrsText heading;
        if(nrs_heading(l,&heading)){
            nrs_record_finish(q,&r,out,&unkeyed);r.subject=heading;r.proof.a=l.a;r.proof.z=l.z;continue;
        }
        if(!nrs_field(l,&f)){
            nrs_record_finish(q,&r,out,&unkeyed);continue;
        }
        /* Repeated primary labels begin another record. Do not attach
           fields from subsequent records to a previous subject. */
        if(r.n&&nrs_subject_field(f.key)){
            char a[NRS_KEY],b[NRS_KEY];
            if(nrs_key(r.fields[0].key,a)&&nrs_key(f.key,b)&&!strcmp(a,b))nrs_record_finish(q,&r,out,&unkeyed);
        }
        if(!r.proof.a)r.proof.a=l.a;
        r.proof.z=l.z;
        if(r.n==NRS_FIELDS)r.overflow=true;else r.fields[r.n++]=f;
    }
    nrs_record_finish(q,&r,out,&unkeyed);
}
static NrsRow nrs_cells(NrsText line,char sep){
    NrsRow r={0};
    if(sep=='|'){
        line=nrs_trim(line);
        if(!nrs_text(line)||line.a[0]!='|')return r;
        line.a++;
        if(line.z>line.a&&line.z[-1]=='|')line.z--;
    }
    const char*a=line.a;
    for(const char*p=a;p<=line.z;p++){
        if(p<line.z&&*p!=sep)continue;
        if(r.n==NRS_FIELDS)return (NrsRow){0};
        NrsText cell=nrs_trim((NrsText){a,p});
        if(!nrs_text(cell))return (NrsRow){0};
        r.cell[r.n++]=cell;a=p+1;
    }
    return r;
}
static bool nrs_rule(NrsText x){
    size_t dashes=0;
    for(const char*p=x.a;p<x.z;p++){
        if(*p=='-')dashes++;
        else if(*p!=':'&&!isspace((unsigned char)*p))return false;
    }
    return dashes>=3;
}
static void nrs_tables(const char*body,const NrsQuery*q,NrxPick*out){
    const char*p=body;NrsText header;size_t unkeyed=0;
    while(!out->failed&&!out->conflict&&nrs_line(&p,&header)){
        NrsRow h={0};char sep='|';
        if(memchr(header.a,'\t',(size_t)(header.z-header.a)))sep='\t';
        h=nrs_cells(header,sep);
        if(h.n<2||!nrs_subject_field(h.cell[0]))continue;
        size_t field=SIZE_MAX;
        for(size_t j=0;j<h.n;j++){
            if(!nrs_match(q->relation,h.cell[j]))continue;
            if(field!=SIZE_MAX){field=SIZE_MAX;break;}
            field=j;
        }
        if(field==SIZE_MAX)continue;
        const char*start=p;NrsText next;
        if(!nrs_line(&p,&next))break;
        NrsRow r=nrs_cells(next,sep);
        if(sep=='|'){
            bool rule=r.n==h.n;
            for(size_t j=0;j<r.n&&rule;j++)if(!nrs_rule(r.cell[j]))rule=false;
            if(!rule){p=start;continue;}
            start=p;
            if(!nrs_line(&p,&next))break;
            r=nrs_cells(next,sep);
        }
        while(r.n==h.n){
            if(nrs_subject_matches(q,r.cell[0])){
                nrs_emit(out,r.cell[field],(NrsText){header.a,next.z});
                if(!q->subject[0]&&++unkeyed>1)out->conflict=true;
                if(out->failed||out->conflict)break;
            }
            start=p;
            if(!nrs_line(&p,&next)){r.n=0;break;}
            r=nrs_cells(next,sep);
        }
        if(r.n!=h.n)p=start;
    }
}
bool reading_next_relation_structured(const Knowledge*k,const char*body,const ReadIndex*idx,const char*q,Evidence*out,bool*polar){
    (void)k;(void)idx;*polar=false;
    if(!body||!q||out->n||strlen(body)>CHAT_DOCUMENT_MAX||!strchr(body,'\n'))return true;
    NrsQuery request={0};
    if(!nrs_parseq(q,&request))return true;
    NrxPick candidate={0};
    nrs_records(body,&request,&candidate);
    if(!candidate.failed&&!candidate.conflict)nrs_tables(body,&request,&candidate);
    return nrx_finish(&candidate,out,"reading-structured-record-v1");
}
