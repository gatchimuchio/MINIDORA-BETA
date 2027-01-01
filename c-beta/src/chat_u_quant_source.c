/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_quant.h"
#include "chat_ja_quant.h"

static bool copula(const char*s,const char**tense){
 if(NRX_IS(s,"is","are","am")){*tense="現在";return true;}
 if(NRX_IS(s,"was","were")){*tense="過去";return true;}
 return false;
}
static bool dimension(const UqRelation*r,const UqUnit*u){
 return r&&u&&!strcmp(r->dimension,u->dimension);
}
static bool value_phrase(const NrxTokens*t,size_t a,size_t z,UqFact*f){
 if(a>=z)return false;
 if(a){
    const char*p=t->w[a-1].z,*end=t->w[a].a;
    while(p<end&&isspace((unsigned char)*p))p++;
    bool currency=!strcmp(f->relation->key,"価格")&&
        ((end-p==1&&*p=='$')||(end-p==3&&!memcmp(p,"€",3))||(end-p==2&&!memcmp(p,"¥",2)));
    if(p<end&&!currency)return false;
 }
 if(nrx_eq(t,a,"exactly"))a++;
 if(a+2<z&&nrx_eq(t,a,"a")&&nrx_eq(t,a+1,"total")&&nrx_eq(t,a+2,"of"))a+=3;
 if(z>a+2&&nrx_eq(t,z-2,"in")&&nrx_eq(t,z-1,"total"))z-=2;
 size_t next=0;if(!uq_number(t,a,z,&f->value,&next))return false;
 if(next<z&&!gn_space(t->w[next-1].z,t->w[next].a))return false;
 if(f->relation->count){
    /* An action count without a counted theme is not a quantity fact. */
    return f->value==floorl(f->value)&&uq_item(t,next,z,f->item);
 }
 if(next==z){
    /* Currency signs are retained in the source gap, not in the token key. */
    if(!strcmp(f->relation->key,"価格")){
       const char*raw=t->w[a].a;
       if(a>0&&raw>t->w[a-1].z&&raw[-1]=='$')f->unit=uq_unit("dollars");
       else if(a>0&&raw-t->w[a-1].z>=3&&!memcmp(raw-3,"€",3))f->unit=uq_unit("euros");
       else if(a>0&&raw-t->w[a-1].z>=2&&!memcmp(raw-2,"¥",2))f->unit=uq_unit("yen");
    }
    if(!strcmp(f->relation->key,"年齢"))f->unit=uq_unit("years");
    else if(!strcmp(f->relation->key,"得点"))f->unit=uq_unit("points");
    else if(!strcmp(f->relation->key,"人口"))f->unit=uq_unit("people");
    return f->unit!=NULL;
 }
 if(next>=z)return false;
 f->unit=uq_unit(t->w[next].k);
 if(!dimension(f->relation,f->unit))return false;
 if(next+1==z)return true;
 /* A compound measurement is not a second actor or a second attribute.
    Convert only compatible additive dimensions in descending unit order. */
 if(!NRX_IS(f->unit->dimension,"長さ","時間","質量","体積"))return false;
 size_t p=next+1;long double prev=f->unit->scale;
 while(p<z){
    if(nrx_eq(t,p,"and"))p++;
    if(p>=z||!gn_space(t->w[p-1].z,t->w[p].a))return false;
    long double x=0;size_t end=0;
    if(!uq_number(t,p,z,&x,&end)||end>=z)return false;
    if(!gn_space(t->w[end-1].z,t->w[end].a))return false;
    const UqUnit*smaller=uq_unit(t->w[end].k);
    if(!dimension(f->relation,smaller)||smaller->scale>=prev||x*smaller->scale>=prev)return false;
    f->value+=x*smaller->scale/f->unit->scale;prev=smaller->scale;
    p=end+1;
 }
 return true;
}
static bool subject_property(const NrxTokens*t,size_t v,UqFact*f){
 /* The height of A / A's height. */
 if(v>=4&&nrx_eq(t,0,"the")&&nrx_eq(t,2,"of")){
    f->relation=uq_attribute(t->w[1].k);
    return f->relation&&uq_name(t,3,v,f->actor);
 }
 if(v>=3&&nrx_eq(t,1,"of")){
    f->relation=uq_attribute(t->w[0].k);
    return f->relation&&uq_name(t,2,v,f->actor);
 }
 if(v>=2){
    f->relation=uq_attribute(t->w[v-1].k);
    if(!f->relation)return false;
    const char*key=t->w[v-2].k;size_t n=strlen(key);
    if(n>2&&!strcmp(key+n-2,"'s")){
      NrxTokens tmp=*t;tmp.w[v-2].z-=2;tmp.w[v-2].k[n-2]=0;
      return uq_name(&tmp,0,v-1,f->actor);
    }
 }
 return false;
}
bool uq_source_en(const char*a,const char*z,UqFact*f){
 NrxTokens t=nrx_tokenize(a,z);
 if(t.overflow||t.n<3||uq_risky(&t))return false;
 for(const char*p=a;p<t.w[0].a;p++)if(!isspace((unsigned char)*p))return false;
 for(const char*p=t.w[t.n-1].z;p<z;p++)if(!isspace((unsigned char)*p))return false;
 /* Unparsed punctuation and subordinate clauses cannot become facts. */
 for(const char*p=a;p<z;p++)if(strchr("!?;:[]()\"",*p))return false;
 for(size_t v=1;v+1<t.n;v++){
    const char*tense=NULL;bool cop=copula(t.w[v].k,&tense);
    const UqRelation*r=cop?NULL:uq_verb(t.w[v].k,&tense);
    if(!cop&&!r)continue;
    UqFact candidate={0};candidate.a=a;candidate.z=z;
    candidate.tense=!strcmp(tense,"基本")?"現在":tense;
    if(cop){
       if(subject_property(&t,v,&candidate)&&value_phrase(&t,v+1,t.n,&candidate)){
          *f=candidate;return true;
       }
       if(v+3<t.n&&uq_name(&t,0,v,candidate.actor)){
          candidate.relation=uq_attribute(t.w[t.n-1].k);
          if(candidate.relation&&value_phrase(&t,v+1,t.n-1,&candidate)){
             *f=candidate;return true;
          }
       }
       continue;
    }
    candidate.relation=r;
    if(!uq_name(&t,0,v,candidate.actor))continue;
    if(value_phrase(&t,v+1,t.n,&candidate)){*f=candidate;return true;}
 }
 return false;
}
static bool ja_name(JqSpan x,char out[UQ_NAME]){
 if(!jq_coord(x)||jq_risky(x)||jq_len(x)>=UQ_NAME)return false;
 return jq_copy(x,out,UQ_NAME)&&strcmp(out,"彼")&&strcmp(out,"彼女")&&strcmp(out,"それ")&&strcmp(out,"彼ら");
}
bool uq_source_ja(const char*a,const char*z,UqFact*f){
 JqSpan s=jq_trim((JqSpan){a,z}),actor={0},rest={0},attr={0};
 if(jq_risky(s))return false;
 if(!jq_split(s,"の",&actor,&rest))return false;
 if(!jq_split(rest,"は",&attr,&rest)&&!jq_split(rest,"が",&attr,&rest))return false;
 char property[UQ_NAME],unit[UQ_NAME];
 if(!ja_name(actor,f->actor)||!jq_copy(attr,property,sizeof property))return false;
 f->relation=uq_attribute(property);if(!f->relation)return false;
 f->tense="現在";
 if(jq_cut_suffix(&rest,"でした")||jq_cut_suffix(&rest,"だった"))f->tense="過去";
 else if(!jq_cut_suffix(&rest,"です")&&!jq_cut_suffix(&rest,"である"))(void)jq_cut_suffix(&rest,"だ");
 JqSpan remainder={0};
 if(!jq_number(rest,&f->value,&remainder)||f->value<0||f->value>1e12L)return false;
 if(!jq_copy(jq_trim(remainder),unit,sizeof unit))return false;
 f->unit=uq_unit(unit);
 if(!dimension(f->relation,f->unit))return false;
 f->a=a;f->z=z;return true;
}
bool uq_collect(const char*body,UqTable*out){
 memset(out,0,sizeof *out);
 if(!body||strlen(body)>CHAT_DOCUMENT_MAX){out->limited=true;return true;}
 /* Uniform source segmentation preserves decimal punctuation and UTF-8
    sentence terminators. A quotation is not an asserted fact. */
 const char*a=body,*p=body;bool quote=false,inside_quote=false;
 while(*p){
    size_t stop=0;
    if(*p=='"'||!strncmp(p,"「",3)||!strncmp(p,"」",3)||!strncmp(p,"“",3)||!strncmp(p,"”",3)){quote=true;inside_quote=!inside_quote;p+=*p=='"'?1:3;continue;}
    if(!strncmp(p,"。",3)||!strncmp(p,"！",3)||!strncmp(p,"？",3))stop=3;
    else if(strchr(".!?;\n",*p)&&!(*p=='.'&&p>a&&isdigit((unsigned char)p[-1])&&isdigit((unsigned char)p[1])))stop=1;
    else p++;
    if(!stop&&*p)continue;
    const char*z=p;
    bool question=stop&&(*p=='?'||!strncmp(p,"？",3));
    if(!quote&&!inside_quote&&!question&&z>a&&z-a<2048){
       UqFact row={0};
       if(uq_source_en(a,z,&row)||uq_source_zero(a,z,&row)||uq_source_ja(a,z,&row)){
          if(out->n==UQ_MAX){out->limited=true;return true;}
          out->rows[out->n++]=row;
       }else{
          UqFact rows[16]={0};size_t n=uq_source_parallel(a,z,rows,16);
          if(n>UQ_MAX-out->n){out->limited=true;return true;}
          for(size_t i=0;i<n;i++)out->rows[out->n++]=rows[i];
       }
    }
    p+=stop;a=p;quote=inside_quote;
 }
 return true;
}
