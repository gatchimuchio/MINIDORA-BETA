/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_next_relation_private.h"
#include "chat_hds_meaning.h"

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
/* Source quotations may contain an apparent record/table using the same
   line syntax. Such nested text is not an asserted record. Single-line
   quoted field values remain valid literal values. */
#define NRS_QUOTE_LIMIT 512u
typedef struct {NrsText range[NRS_QUOTE_LIMIT];size_t n;bool limited;} NrsQuotes;
static NrsQuotes nrs_quote_ranges(const char*body){
    NrsQuotes x={0};const char*p=body;
    while(*p){
        size_t width=0;const char*close=NULL;
        if(*p=='"'){width=1;close="\"";}
        else if(!strncmp(p,"“",3)){width=3;close="”";}
        else if(!strncmp(p,"‘",3)){width=3;close="’";}
        else if(!strncmp(p,"「",3)){width=3;close="」";}
        if(!width){p++;continue;}
        const char*z=strstr(p+width,close);if(z)z+=strlen(close);else z=p+strlen(p);
        if(memchr(p,'\n',(size_t)(z-p))){
            if(x.n==NRS_QUOTE_LIMIT){x.limited=true;break;}
            x.range[x.n++]=(NrsText){p,z};
        }
        p=z;
    }
    return x;
}
static bool nrs_quoted_line(const NrsQuotes*x,NrsText line){
    size_t a=0,z=x->n;
    while(a<z){size_t m=a+(z-a)/2;if(x->range[m].z<=line.a)a=m+1;else z=m;}
    return a<x->n&&x->range[a].a<line.z;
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
/* Keep the source spelling of the field in HM_TOPIC alongside the
   canonical predicate, and bind value + subject within one source range. */
static bool nrs_copy(char**d,NrsText x){
    *d=nrs_text(x)?chat_slice(x.a,(size_t)(x.z-x.a)):NULL;return !nrs_text(x)||*d;
}
static bool nrs_observe_field(HmGraph*g,NrsText subject,NrsText key,NrsText value,NrsText proof,bool table){
    value=nrs_trim(value);key=nrs_trim(key);
    if(!nrx_span_valid(proof.a,proof.z)||
       value.a<proof.a||value.z>proof.z||key.a<proof.a||key.z>proof.z||
       (nrs_text(subject)&&(subject.a<proof.a||subject.z>proof.z)))return true;
    char canonical[NRS_KEY];if(!nrs_key(key,canonical))return true;
    HmFrame f={.relation=HM_PROPERTY,.scope=HM_ASSERT,.tense=HM_TENSE_ANY,
        .source_positioned=true,.source_offset=(size_t)(proof.a-g->body)};
    f.predicate=chat_dup(nrs_canon(canonical));f.qualifier=chat_dup(table?"structured-row":"structured-field");
    bool ok=f.predicate&&f.qualifier&&nrs_copy(&f.role[HM_SUBJECT],subject)&&nrs_copy(&f.role[HM_OBJECT],nrs_valid_value(value)?value:(NrsText){0})&&
        nrs_copy(&f.role[HM_TOPIC],key)&&nrs_copy(&f.source,proof)&&strstr(g->body,f.source)&&hm_graph_add(g,&f);
    hm_frame_free(&f);return ok;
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
        if(!nrs_text(key)||key.z-key.a>80||value.z-value.a>512)return false;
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
static bool nrs_record_finish(HmGraph*g,NrsRecord*r){
    /* A record requires a structural marker plus field(s) or at least two
       consecutive key/value rows. A dialogue speaker label is not a data
       record in isolation. */
    if(r->overflow||!r->n||(!r->subject.a&&r->n<2)){*r=(NrsRecord){0};return true;}
    NrsText subject=r->subject;
    if(!subject.a){
        /* Explicit name/subject label takes precedence; other possible
           entity types only identify the record in first-field position. */
        for(size_t j=0;j<r->n;j++){
            char key[NRS_KEY]={0};const NrsField*f=r->fields+j;
            if(nrs_valid_value(f->value)&&nrs_key(f->key,key)&&NRX_IS(key,"name","full name","official name","subject","record","entity")){subject=f->value;break;}
        }
        if(!subject.a&&nrs_subject_field(r->fields[0].key)&&nrs_valid_value(r->fields[0].value))subject=r->fields[0].value;
    }
    bool ok=true;
    for(size_t j=0;j<r->n&&ok;j++)ok=nrs_observe_field(g,subject,r->fields[j].key,r->fields[j].value,r->proof,false);
    *r=(NrsRecord){0};return ok;
}
static bool nrs_records(const char*body,HmGraph*g,const NrsQuotes*quotes){
    NrsRecord r={0};NrsText l;const char*p=body;
    while(nrs_line(&p,&l)){
        NrsField f;NrsText heading;
        if(nrs_quoted_line(quotes,l)){if(!nrs_record_finish(g,&r))return false;continue;}
        if(nrs_heading(l,&heading)){
            if(!nrs_record_finish(g,&r))return false;
            r.subject=heading;r.proof.a=l.a;r.proof.z=l.z;continue;
        }
        if(!nrs_field(l,&f)){
            if(!nrs_record_finish(g,&r))return false;
            continue;
        }
        /* Repeated primary labels begin another record. Do not attach
           fields from subsequent records to a previous subject. */
        if(r.n&&nrs_subject_field(f.key)){
            char a[NRS_KEY],b[NRS_KEY];
            if(nrs_key(r.fields[0].key,a)&&nrs_key(f.key,b)&&!strcmp(a,b)&&!nrs_record_finish(g,&r))return false;
        }
        if(!r.proof.a)r.proof.a=l.a;
        r.proof.z=l.z;
        if(r.n==NRS_FIELDS)r.overflow=true;else r.fields[r.n++]=f;
    }
    return nrs_record_finish(g,&r);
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
static bool nrs_tables(const char*body,HmGraph*g,const NrsQuotes*quotes){
    const char*p=body;NrsText header;
    while(nrs_line(&p,&header)){
        if(nrs_quoted_line(quotes,header))continue;
        NrsRow h={0};char sep='|';
        if(memchr(header.a,'\t',(size_t)(header.z-header.a)))sep='\t';
        h=nrs_cells(header,sep);
        if(h.n<2||!nrs_subject_field(h.cell[0]))continue;
        /* Duplicate canonical columns are not interchangeable. Keep other
           unambiguous field relations independent. */
        bool allowed[NRS_FIELDS]={0};
        for(size_t j=0;j<h.n;j++){
            char key[NRS_KEY];if(!nrs_key(h.cell[j],key))continue;
            allowed[j]=true;
            for(size_t i=0;i<h.n;i++)if(i!=j&&nrs_match(key,h.cell[i])){allowed[j]=false;break;}
        }
        const char*start=p;NrsText next;
        if(!nrs_line(&p,&next))break;
        NrsRow r=nrs_quoted_line(quotes,next)?(NrsRow){0}:nrs_cells(next,sep);
        if(sep=='|'){
            bool rule=r.n==h.n;
            for(size_t j=0;j<r.n&&rule;j++)if(!nrs_rule(r.cell[j]))rule=false;
            if(!rule){p=start;continue;}
            start=p;
            if(!nrs_line(&p,&next))break;
            r=nrs_quoted_line(quotes,next)?(NrsRow){0}:nrs_cells(next,sep);
        }
        while(r.n==h.n){
            /* Exact source range starts at the header and ends at the
               selected row; field value and subject are taken only from
               that row, not preceding rows inside the proof. */
            for(size_t j=0;j<h.n;j++)if(nrs_valid_value(r.cell[0])&&allowed[j]&&!nrs_observe_field(g,r.cell[0],h.cell[j],r.cell[j],(NrsText){header.a,next.z},true))return false;
            start=p;
            if(!nrs_line(&p,&next)){r.n=0;break;}
            r=nrs_quoted_line(quotes,next)?(NrsRow){0}:nrs_cells(next,sep);
        }
        if(r.n!=h.n)p=start;
    }
    return true;
}
bool hm_observe_structured(const Knowledge*k,const char*body,HmGraph*g){
    (void)k;
    if(!body||!g)return false;
    if(g->body&&strcmp(body,g->body))return false;
    if(!g->body)g->body=body;
    body=g->body;
    if(strlen(body)>CHAT_DOCUMENT_MAX){g->limited=true;return true;}
    if(!strchr(body,'\n'))return true;
    NrsQuotes quotes=nrs_quote_ranges(body);
    if(quotes.limited){g->limited=true;return true;}
    return nrs_records(body,g,&quotes)&&nrs_tables(body,g,&quotes);
}
static bool nrs_request(const char*q,HmRequests*out){
    NrsQuery x={0};if(!nrs_parseq(q,&x))return true;
    HmRequest r={.ask=HM_OBJECT};
    r.frame.predicate=(char*)nrs_canon(x.relation);r.frame.qualifier="structured-request";
    r.frame.role[HM_SUBJECT]=x.subject[0]?x.subject:NULL;
    r.frame.relation=HM_PROPERTY;r.frame.scope=HM_ASSERT;r.frame.tense=HM_TENSE_ANY;
    return hm_request_add(out,&r);
}
static bool nrs_project(const HmGraph*g,const HmRequest*q,Evidence*out){
    const HmFrame*r=&q->frame;NrxPick pick={0};const HmFrame*first=NULL;
    for(size_t j=0;j<g->n&&!pick.conflict&&!pick.failed;j++){
        const HmFrame*f=g->v+j;
        if(f->relation!=HM_PROPERTY||f->scope!=HM_ASSERT||f->negative||f->modal||!f->qualifier||!f->predicate||
           !(chat_equal(f->qualifier,"structured-row")||chat_equal(f->qualifier,"structured-field"))||strcmp(f->predicate,r->predicate)||
           !f->source||!strstr(g->body,f->source))continue;
        if(r->role[HM_SUBJECT]){
            char subject[NRS_KEY];if(!f->role[HM_SUBJECT]||!nrs_key((NrsText){f->role[HM_SUBJECT],f->role[HM_SUBJECT]+strlen(f->role[HM_SUBJECT])},subject)||strcmp(subject,r->role[HM_SUBJECT]))continue;
        }else if(first&&(first->source_offset!=f->source_offset||strcmp(first->source,f->source)||strcmp(first->qualifier,f->qualifier))){
            /* Subjectless requests need one record even when values match. */
            pick.conflict=true;break;
        }
        if(!first)first=f;
        if(f->role[HM_OBJECT]&&strstr(f->source,f->role[HM_OBJECT]))nrx_accept_value(&pick,f->role[HM_OBJECT],f->source,f->source+strlen(f->source));
    }
    return nrx_finish(&pick,out,"reading-structured-record-v1");
}
bool hm_structured_surface_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar){
    (void)k;
    if(!g||!g->body||!q||!out||!polar||out->n)return true;
    *polar=false;
    if(g->limited||strlen(q)>CHAT_QUERY_MAX)return true;
    HmRequests r={0};bool ok=nrs_request(q,&r);
    for(size_t j=0;j<r.n&&ok&&!r.limited;j++)ok=nrs_project(g,r.v+j,out);
    hm_requests_free(&r);return ok;
}
bool reading_next_relation_structured(const Knowledge*k,const char*body,const ReadIndex*idx,const char*q,Evidence*out,bool*polar){
    (void)idx;
    if(!body||!q||!out||!polar||out->n||strlen(body)>CHAT_DOCUMENT_MAX||!strchr(body,'\n'))return true;
    *polar=false;
    NrsQuery request={0};if(!nrs_parseq(q,&request))return true;
    HmGraph g={.body=body};
    bool ok=hm_observe_structured(k,body,&g)&&hm_structured_surface_project(k,&g,q,out,polar);
    hm_graph_free(&g);return ok;
}
