/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_table.h"

static char *dup_span(JqSpan s){s=jq_trim(s);return jq_len(s)<JTB_VALUE?chat_slice(s.a,jq_len(s)):NULL;}
static bool nameok(const char*s){return s&&*s&&strlen(s)<JTB_NAME&&!strchr(s,'\n')&&!strchr(s,'\r');}
void jtb_free_table(JtbTable*t){
    for(size_t j=0;j<t->nc;j++){free(t->c[j].name);free(t->c[j].base);free(t->c[j].qual);}
    for(size_t j=0;j<t->nr;j++)for(size_t k=0;k<t->nc;k++)free(t->r[j].v[k].s);
    free(t->r);memset(t,0,sizeof *t);
}
void jtb_free_data(JtbData*d){for(size_t i=0;i<d->n;i++)jtb_free_table(d->t+i);memset(d,0,sizeof *d);}
static bool col_make(JtbTable*t,JtbCell*v){
    if(t->nc==JTB_COLS||!nameok(v->s))return false;
    for(size_t i=0;i<t->nc;i++)if(!strcmp(t->c[i].name,v->s))return false;
    JtbCol*c=t->c+t->nc++;c->name=chat_dup(v->s);c->base=chat_dup(v->s);c->qual=chat_dup(t->name);c->raw=v->raw;
    if(!c->name||!c->base||!c->qual)return false;
    JqSpan s=jq_span(v->s);static const char*const pairs[][2]={{"（","）"},{"(",")"},{"[","]"},{"［","］"}};
    for(size_t i=0;i<sizeof pairs/sizeof *pairs;i++){
        JqSpan x=s;if(!jq_cut_suffix(&x,pairs[i][1]))continue;
        JqSpan a,b;if(!jq_split(x,pairs[i][0],&a,&b))continue;
        const char*u=jq_unit(b);if(!u)continue;
        char*base=dup_span(a);if(!base)return false;free(c->base);c->base=base;c->unit=u;break;
    }
    return true;
}
static void free_cells(JtbCell*v,size_t n){for(size_t i=0;i<n;i++)free(v[i].s);}
static bool row_split(JqSpan line,char delim,bool markdown,JtbCell*v,size_t*n){
    *n=0;JqSpan s=jq_trim(line);if(markdown){if(jq_len(s)<2||*s.a!='|'||s.z[-1]!='|')return false;s.a++;s.z--;}
    else s=line; /* preserve trailing TSV empty fields */
    const char*p=s.a;
    do{
        if(*n==JTB_COLS)return false;
        const char*start=p;char val[JTB_VALUE];size_t len=0;
        bool quoted=false,closed=false;if(!markdown&&p<s.z&&*p=='"'){quoted=true;p++;}
        while(p<s.z){
            if(markdown&&*p=='\\'&&p+1<s.z&&(p[1]=='|'||p[1]=='\\')){if(len==sizeof val-1)return false;val[len++]=p[1];p+=2;continue;}
            if(quoted&&*p=='"'){p++;if(p<s.z&&*p=='"'){if(len==sizeof val-1)return false;val[len++]='"';p++;continue;}closed=true;break;}
            if(!quoted&&*p==delim)break;
            if(!quoted&&!markdown&&*p=='"')return false;
            if(len==sizeof val-1)return false;
            val[len++]=*p++;
        }
        if(quoted&&(!closed||(p<s.z&&*p!=delim)))return false;
        val[len]=0;JqSpan sv=jq_span(val);if(!quoted)sv=jq_trim(sv);
        JtbCell*c=v+(*n)++;c->s=chat_slice(sv.a,jq_len(sv));c->raw=(JqSpan){start,p};if(!c->s)return false;
        if(p==s.z)break;
        p++;
    }while(p<=s.z);
    return true;
}
static bool align_row(JtbCell*v,size_t n){
    for(size_t i=0;i<n;i++){
        const char*p=v[i].s;if(*p==':')p++;size_t k=0;while(*p=='-'){k++;p++;}if(*p==':')p++;if(k<3||*p)return false;
    }
    return true;
}
static bool append_row(JtbTable*t,JtbCell*v,JqSpan raw){
    if(t->nr>=JTB_ROWS)return false;
    if(!t->r){t->r=calloc(JTB_ROWS,sizeof *t->r);if(!t->r)return false;}
    JtbRow*r=t->r+t->nr++;r->raw=raw;
    for(size_t i=0;i<t->nc;i++){r->v[i]=v[i];v[i].s=NULL;}
    t->raw=jq_proof_union(t->raw,raw);return true;
}
static JqSpan next_line(const char**p){const char*a=*p,*z=strchr(a,'\n');if(!z)z=a+strlen(a);*p=*z?z+1:z;if(z>a&&z[-1]=='\r')z--;return (JqSpan){a,z};}
static JqSpan label(JqSpan s,const char*prefix){s=jq_trim(s);if(!jq_starts(s,prefix))return (JqSpan){0};s.a+=strlen(prefix);return jq_trim(s);}
static JqSpan table_label(JqSpan s){JqSpan x=label(s,"表名：");if(!jq_len(x))x=label(s,"表：");if(!jq_len(x))x=label(s,"表名:");if(!jq_len(x))x=label(s,"表:");return x;}
static JqSpan rec_label(JqSpan s){JqSpan x=label(s,"記録：");if(!jq_len(x))x=label(s,"記録:");return x;}
static bool add_table(JtbData*d,JqSpan name,JtbTable**out){
    if(d->n==JTB_TABLES)return false;
    if(jq_len(name)>=JTB_NAME)return false;
    for(size_t i=0;i<d->n;i++)if(jq_is(name,d->t[i].name))return false;
    JtbTable*t=d->t+d->n++;if(!jq_copy(name,t->name,sizeof t->name))return false;*out=t;return true;
}
static bool parse_rows(const char**p,JtbTable*t,JqSpan first){
    JqSpan s=jq_trim(first);bool markdown=jq_len(s)>1&&*s.a=='|'&&s.z[-1]=='|';
    char delim=markdown?'|':jq_find(first,"\t")?'\t':',';
    JtbCell v[JTB_COLS]={0};size_t n=0;bool ok=false;
    if(!row_split(first,delim,markdown,v,&n)||n<2)goto done;
    for(size_t i=0;i<n;i++)if(!col_make(t,v+i))goto done;
    free_cells(v,n);memset(v,0,sizeof v);n=0;t->raw=jq_proof_union(t->raw,first);
    if(markdown){if(!**p)goto done;JqSpan a=next_line(p);if(!row_split(a,delim,true,v,&n)||n!=t->nc||!align_row(v,n))goto done;t->raw=jq_proof_union(t->raw,a);free_cells(v,n);memset(v,0,sizeof v);n=0;}
    while(**p){
        const char*start=*p;JqSpan line=next_line(p);JqSpan trim=jq_trim(line);
        if(!jq_len(trim)||jq_len(table_label(trim))||jq_len(rec_label(trim))){*p=start;break;}
        n=0;if(!row_split(line,delim,markdown,v,&n)||n!=t->nc||(markdown&&align_row(v,n)))goto done;
        if(!append_row(t,v,line))goto done;
        free_cells(v,n);memset(v,0,sizeof v);n=0;
    }
    ok=true;
done: free_cells(v,n);return ok;
}
static bool rec_put(JtbTable*t,JtbRow*r,JqSpan key,JqSpan value,JqSpan raw){
    char*k=dup_span(key),*v=dup_span(value);if(!k||!v){free(k);free(v);return false;}
    size_t i=0;while(i<t->nc&&strcmp(t->c[i].name,k))i++;
    if(i==t->nc){JtbCell h={k,key};if(!col_make(t,&h)){free(k);free(v);return false;}}
    free(k);if(r->v[i].s){free(v);return false;}r->v[i]=(JtbCell){v,raw};r->raw=jq_proof_union(r->raw,raw);return true;
}
static bool parse_records(const char**p,JtbTable*t,JqSpan first){
    if(!t->r){t->r=calloc(JTB_ROWS,sizeof *t->r);if(!t->r)return false;}
    JqSpan line=first;JtbRow*r=NULL;
    for(;;){
        JqSpan s=jq_trim(line),id=rec_label(s);
        if(jq_len(id)){
            if(t->nr==JTB_ROWS)return false;
            r=t->r+t->nr++;if(!rec_put(t,r,jq_span("記録"),id,line))return false;
            /* column label is format metadata, not a raw span in the body */
            t->c[0].raw=line;
        }else{
            const char*sep=jq_find(s,"：");size_t width=3;if(!sep){sep=jq_find(s,":");width=1;}
            if(!r||!sep||sep==s.a||!rec_put(t,r,(JqSpan){s.a,sep},(JqSpan){sep+width,s.z},line))return false;
        }
        t->raw=jq_proof_union(t->raw,line);
        if(!**p)break;
        const char*start=*p;line=next_line(p);
        while(!jq_len(jq_trim(line))&&**p){start=*p;line=next_line(p);}
        if(!jq_len(jq_trim(line)))break;
        if(jq_len(table_label(line))){*p=start;break;}
    }
    return t->nr>0&&t->nc>1;
}
bool jtb_parse(const char*body,JtbData*d){
    memset(d,0,sizeof *d);if(!body||strlen(body)>JQ_INPUT_MAX||!chat_utf8(body))return false;
    const char*p=body;while(*p){
        JqSpan line=next_line(&p);if(!jq_len(jq_trim(line)))continue;
        JqSpan name=table_label(line);JtbTable*t=NULL;
        if(jq_len(name)){
            JqSpan hdr=line;if(!add_table(d,name,&t)||!*p)goto fail;t->raw=hdr;line=next_line(&p);
            if(!jq_len(jq_trim(line)))goto fail;
        }else if(!add_table(d,(JqSpan){0},&t))goto fail;
        if(jq_len(rec_label(line))){if(!parse_records(&p,t,line))goto fail;}
        else if(!parse_rows(&p,t,line))goto fail;
    }
    return d->n!=0;
fail: jtb_free_data(d);return false;
}
int jtb_col(const JtbTable*t,JqSpan s){
    int found=-1;s=jq_trim(s);
    for(size_t i=0;i<t->nc;i++){
        const JtbCol*c=t->c+i;bool match=jq_is(s,c->name)||jq_is(s,c->base);
        JqSpan a,b;if(jq_split(s,".",&a,&b)||jq_split(s,"．",&a,&b))match=c->qual&&jq_is(a,c->qual)&&(jq_is(b,c->name)||jq_is(b,c->base));
        if(match){if(found>=0)return -1;found=(int)i;}
    }
    return found;
}
int jtb_table(const JtbData*d,JqSpan s){if(!jq_len(s))return d->n==1?0:-1;for(size_t i=0;i<d->n;i++)if(jq_is(s,d->t[i].name))return (int)i;return -1;}
bool jtb_missing(const char*s){static const char*const x[]={"","-","—","欠損","N/A","NULL","未記入","不明","未計測","未入力",NULL};if(!s)return true;for(size_t i=0;x[i];i++)if(!strcmp(s,x[i]))return true;return false;}
static bool signed_measure(JqSpan s,JqMeasure*m){
    if(jq_measure(s,m))return true;
    long double v;JqSpan rest;if(!jq_number(s,&v,&rest)||v>=0)return false;
    char tmp[JTB_VALUE+JTB_NAME];char unit[JTB_NAME];if(!jq_copy(rest,unit,sizeof unit))return false;
    int n=snprintf(tmp,sizeof tmp,"%.18Lg%s",-v,unit);if(n<0||(size_t)n>=sizeof tmp||!jq_measure(jq_span(tmp),m))return false;
    if(strcmp(m->dimension,"円")&&strcmp(m->dimension,"割合")&&strcmp(m->dimension,"電圧")&&strcmp(m->dimension,"電流")&&strcmp(m->dimension,"電力")&&strcmp(m->dimension,"無単位"))return false;
    m->value=v;return true;
}
bool jtb_measure(const JtbCol*c,const char*s,JqMeasure*m){
    if(jtb_missing(s)||!signed_measure(jq_span(s),m))return false;
    if(!c->unit)return true;
    if(!*m->unit){char tmp[JTB_VALUE+JTB_NAME];int n=snprintf(tmp,sizeof tmp,"%s%s",s,c->unit);if(n<0||(size_t)n>=sizeof tmp||!signed_measure(jq_span(tmp),m))return false;}
    long double v;return jq_convert(m,c->unit,&v);
}
bool jtb_numeric(const JtbCol*c,const char*s,const char*unit,long double*v){JqMeasure m;if(!jtb_measure(c,s,&m))return false;return jq_convert(&m,unit,v);}
int jtb_bool(const char*s){
    if(!s)return -1;
    const char*const yes[]={"真","はい","true","TRUE","有","あり","可",NULL},*const no[]={"偽","いいえ","false","FALSE","無","なし","不可",NULL};
    for(size_t i=0;yes[i];i++)if(!strcmp(s,yes[i]))return 1;
    for(size_t i=0;no[i];i++)if(!strcmp(s,no[i]))return 0;
    return -1;
}
