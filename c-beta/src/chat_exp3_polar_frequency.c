/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_polar_private.h"
#include "chat_hds_meaning.h"
/* Frequency is independent from a particular occurrence. Preserve the
   recurrence domain and distinguish an existential frequency from universal. */
enum {F3_EVER=1,F3_NEVER,F3_ALWAYS,F3_OFTEN,F3_USUALLY,F3_SOMETIMES,F3_RARE,F3_ONLY_SOME,F3_COUNT};
typedef struct {int kind,unit,lo,hi;size_t a,z;bool neg;} F3Freq;
typedef struct {EpRange actor,object;char lemma[80];int tense;bool copula;F3Freq freq;} F3Frame;
static int f3_kind(const char*s){
 if(EP_IS(s,"ever"))return F3_EVER;
 if(EP_IS(s,"never"))return F3_NEVER;
 if(EP_IS(s,"always"))return F3_ALWAYS;
 if(EP_IS(s,"often","frequently"))return F3_OFTEN;
 if(EP_IS(s,"usually","normally","typically","generally"))return F3_USUALLY;
 if(EP_IS(s,"sometimes","occasionally"))return F3_SOMETIMES;
 if(EP_IS(s,"rarely","seldom"))return F3_RARE;
 return 0;
}
static int f3_unit(const char*s){if(EP_IS(s,"day","days","daily"))return 1;if(EP_IS(s,"week","weeks","weekly"))return 2;if(EP_IS(s,"month","months","monthly"))return 3;if(EP_IS(s,"year","years","yearly","annually"))return 4;return 0;}
static int f3_num(const char*s){
 static const char*const n[]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty"};
 for(size_t i=0;i<sizeof n/sizeof*n;i++)if(!strcmp(s,n[i]))return(int)i;
 if(!*s)return -1;
 int v=0;for(const char*p=s;*p;p++){if(!isdigit((unsigned char)*p))return -1;v=v*10+*p-'0';if(v>10000)return -1;}return v;
}
static bool f3_marker(const EpTokens*t,size_t a,F3Freq*f){
 size_t j=a;bool not=false;if(ep_eq(t,j,"not")){not=true;j++;}if(j>=t->n)return false;
 int kind=f3_kind(t->w[j].k);if(kind){*f=(F3Freq){kind,0,0,0,a,j+1,not};return true;}
 if(ep_eq(t,j,"only")&&ep_eq(t,j+1,"sometimes")){*f=(F3Freq){F3_ONLY_SOME,0,0,0,a,j+2,not};return true;}
 int unit=f3_unit(t->w[j].k);
 if(unit&&EP_IS(t->w[j].k,"daily","weekly","monthly","yearly","annually")&&j+1==t->n){*f=(F3Freq){F3_COUNT,unit,1,10001,a,j+1,not};return true;}
 if(ep_eq(t,j,"every")&&j+1<t->n&&f3_unit(t->w[j+1].k)){*f=(F3Freq){F3_COUNT,f3_unit(t->w[j+1].k),1,10001,a,j+2,not};return true;}
 int mode=0;
 if(ep_eq(t,j,"exactly"))j++;
 else if(ep_eq(t,j,"at")&&(ep_eq(t,j+1,"least")||ep_eq(t,j+1,"most"))){mode=ep_eq(t,j+1,"least")?1:-1;j+=2;}
 else if((ep_eq(t,j,"more")||ep_eq(t,j,"less")||ep_eq(t,j,"fewer"))&&ep_eq(t,j+1,"than")){mode=ep_eq(t,j,"more")?2:-2;j+=2;}
 if(j>=t->n)return false;
 int n=ep_eq(t,j,"once")?1:ep_eq(t,j,"twice")?2:f3_num(t->w[j].k);
 if(n<0)return false;
 if(!EP_IS(t->w[j].k,"once","twice")){j++;if(!ep_eq(t,j,"times")&&!ep_eq(t,j,"time"))return false;}
 j++;
 if(!ep_eq(t,j,"a")&&!ep_eq(t,j,"per")&&!ep_eq(t,j,"each"))return false;
 j++;
 if(j>=t->n||!(unit=f3_unit(t->w[j].k)))return false;
 int lo=n,hi=n;if(mode>0){hi=10001;if(mode==2)lo++;}else if(mode<0){lo=0;if(mode==-2)hi--;}
 if(hi<lo)return false;
 *f=(F3Freq){F3_COUNT,unit,lo,hi,a,j+1,not};return true;
}
static bool f3_strip(const EpTokens*t,EpTokens*x,F3Freq*f){
 if(t->bad)return false;
 size_t found=0;
 for(size_t j=0;j<t->n;j++){
  F3Freq y={0};if(f3_marker(t,j,&y)){if(found++)return false;*f=y;j=y.z-1;}
 }
 if(found!=1)return false;
 *x=(EpTokens){0};
 for(size_t j=0;j<t->n;j++)if(j<f->a||j>=f->z)x->w[x->n++]=t->w[j];
 return true;
}
static int f3_time(const char*s){return EP_IS(s,"do","does","is","are","am")?2:EP_IS(s,"did","was","were")?1:0;}
static bool f3_parse(const Knowledge*k,const EpTokens*t,bool q,int tense,F3Frame*f){
 if(t->n<2)return false;
 size_t start=q?1:0;
 if(q&&!f3_time(t->w[0].k))return false;
 if(q)tense=f3_time(t->w[0].k);
 if(q&&ep_eq(t,start,"not")){f->freq.neg=!f->freq.neg;start++;}
 for(size_t j=start+1;j<t->n;j++){
  F3Frame a=*f;a.tense=tense;a.actor=(EpRange){start,j};
  if(!ep_np(t,a.actor,false))continue;
  size_t p=j;bool cop=false;unsigned forms=q?LX_BASE:tense==1?LX_PAST:LX_BASE|LX_THIRD;
  if(q)cop=ep_be(t->w[0].k);
  else if(ep_do(t->w[p].k)||ep_be(t->w[p].k)){if(f3_time(t->w[p].k)!=tense)continue;cop=ep_be(t->w[p].k);forms=LX_BASE;p++;}
  if(p>=t->n)continue;
  if(ep_eq(t,p,"not")){a.freq.neg=!a.freq.neg;p++;if(p>=t->n)continue;}
  if(cop){a.copula=true;a.object=(EpRange){p,t->n};if(!ep_np(t,a.object,false))continue;strcpy(a.lemma,"be");}
  else{if(ep_det(t->w[p].k)||ep_prep(t->w[p].k)||t->w[p].name||!ep_lemma(k,t->w[p].k,forms,NULL,a.lemma))continue;p++;a.object=(EpRange){p,t->n};if(p<t->n&&!ep_np(t,a.object,false))continue;}
  *f=a;return true;
 }
 return false;
}
static int f3_compare(F3Freq source,F3Freq q){
 int v=0;
 if(source.kind==F3_COUNT&&q.kind==F3_COUNT&&source.unit==q.unit&&!source.neg){
  if(source.lo>=q.lo&&source.hi<=q.hi)v=1;
  else if(source.lo>q.hi||source.hi<q.lo)v=-1;
 }else if(q.kind!=F3_COUNT&&source.kind!=F3_COUNT){
  if(source.kind==q.kind)v=source.neg?-1:1;
  else if(!source.neg){
   if(source.kind==F3_NEVER)v=q.kind==F3_NEVER?1:-1;
   else if(source.kind==F3_ALWAYS)v=(q.kind==F3_NEVER||q.kind==F3_RARE||q.kind==F3_ONLY_SOME)?-1:1;
   else if(source.kind==F3_RARE){if(q.kind==F3_NEVER||q.kind==F3_ALWAYS)v=-1;else if(q.kind==F3_EVER||q.kind==F3_SOMETIMES)v=1;}
   else if(source.kind==F3_ONLY_SOME){if(q.kind==F3_NEVER||q.kind==F3_ALWAYS)v=-1;else if(q.kind==F3_EVER||q.kind==F3_SOMETIMES)v=1;}
   else if(q.kind==F3_EVER||q.kind==F3_SOMETIMES)v=1;
   else if(q.kind==F3_NEVER)v=-1;
   else if(source.kind==F3_USUALLY&&q.kind==F3_OFTEN)v=1;
  }else if(source.kind==F3_NEVER&&(q.kind==F3_EVER||q.kind==F3_SOMETIMES))v=1;
  else if(source.kind==F3_EVER&&q.kind==F3_NEVER)v=1;
 }else if(!source.neg&&source.kind==F3_COUNT){
   if(q.kind==F3_EVER||q.kind==F3_SOMETIMES)v=source.lo>0?1:source.hi==0?-1:0;
   if(q.kind==F3_NEVER)v=source.lo>0?-1:source.hi==0?1:0;
 }
 return q.neg?-v:v;
}
static bool f3_safe(const EpTokens*t){
 for(size_t j=0;j<t->n;j++)if(ep_uncertain(t->w[j].k)||ep_report(t->w[j].k)||ep_conj(t->w[j].k)||t->w[j].comma)return false;
 return true;
}
bool reading_exp3_polar_frequency(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
 (void)i;if(!k||!body||!q||!out||!polar||out->n||strlen(body)>65536||strlen(q)>4096)return true;
 *polar=false;
 EpTokens qt=ep_tokens((EpSpan){q,q+strlen(q)}),u={0};F3Frame want={0};
 if(!f3_strip(&qt,&u,&want.freq)||!f3_safe(&u)||!f3_parse(k,&u,true,0,&want))return true;
 EpPick pick={0};const char*p=body;EpSpan s;size_t n=0;
 while(ep_sentence(&p,&s)&&++n<=1024){
  if(!ep_clean(s))continue;
  EpTokens st=ep_tokens(s),v={0};F3Frame x={0};
  if(!f3_strip(&st,&v,&x.freq)||!f3_safe(&v)||!f3_parse(k,&v,false,want.tense,&x))continue;
  if(want.copula!=x.copula||strcmp(want.lemma,x.lemma)||!ep_same(&u,want.actor,&v,x.actor,false))continue;
  bool a=want.object.a<want.object.z,b=x.object.a<x.object.z;if(a!=b||(a&&!ep_same(&u,want.object,&v,x.object,true)))continue;
  ep_pick(&pick,f3_compare(x.freq,want.freq),s,(EpSpan){0});
 }
 return ep_finish(&pick,out,polar,"提示資料（頻度・反復領域）","reading-exp3-polar-frequency-v1");
}

/* Recurrence is a qualified observation over an event coordinate. The
 * existing grammar is reused; the operation evaluates the graph's time
 * slot, not the article anew. */
static char*f3_role(const EpTokens*t,EpRange r){
    if(r.a>=r.z)return NULL;
    ChatBuf b={0};if(!ep_range_add(&b,t,r)){free(b.s);return NULL;}
    return cb_take(&b);
}
static bool f3_observe_frame(HmGraph*g,const EpTokens*st,const EpTokens*v,const F3Frame*x,EpSpan s){
    HmFrame f={0};f.scope=HM_ASSERT;f.relation=HM_RECURRENCE;
    f.tense=x->tense==1?HM_PAST:HM_PRESENT;f.negative=x->freq.neg;
    f.qualifier=chat_dup("frequency");f.predicate=chat_dup(x->lemma);
    f.source=chat_slice(s.a,(size_t)(s.z-s.a));
    f.role[HM_SUBJECT]=f3_role(v,x->actor);f.role[HM_OBJECT]=f3_role(v,x->object);
    f.role[HM_TIME]=f3_role(st,(EpRange){x->freq.a,x->freq.z});
    bool ok=f.qualifier&&f.predicate&&f.source&&f.role[HM_SUBJECT]&&f.role[HM_TIME]&&
       (x->object.a==x->object.z||f.role[HM_OBJECT])&&hm_graph_add(g,&f);
    hm_frame_free(&f);return ok;
}
bool hm_observe_frequency(const Knowledge*k,const char*body,HmGraph*g){
    if(!k||!body||!g)return false;
    if(strlen(body)>CHAT_DOCUMENT_MAX)return true;
    const char*p=body;EpSpan s;bool ok=true;
    while(ok&&ep_sentence(&p,&s)){
        if(!ep_clean(s))continue;
        EpTokens st=ep_tokens(s),v={0};F3Frame x={0},y={0};
        if(!f3_strip(&st,&v,&x.freq)||!f3_safe(&v))continue;
        y.freq=x.freq;
        bool past=f3_parse(k,&v,false,1,&x),present=f3_parse(k,&v,false,2,&y);
        /* Ambiguous temporal homographs do not establish an exact tense. */
        if(past==present)continue;
        ok=f3_observe_frame(g,&st,&v,past?&x:&y,s);
    }
    return ok;
}
static EpSpan f3_str(const char*s){return(EpSpan){s,s?s+strlen(s):NULL};}
static bool f3_np_match(const EpTokens*u,EpRange r,const char*s,bool noun){
    if(r.a==r.z)return !s;
    if(!s)return false;
    EpTokens t=ep_tokens(f3_str(s));return !t.bad&&ep_same(u,r,&t,(EpRange){0,t.n},noun);
}
static bool f3_matches(const HmFrame*f,const EpTokens*u,const F3Frame*want){
    return f->relation==HM_RECURRENCE&&f->scope==HM_ASSERT&&
       !f->speech&&!f->japanese&&!f->modal&&!f->aspect&&!f->derived&&
       f->qualifier&&!strcmp(f->qualifier,"frequency")&&f->predicate&&
       f->tense==(want->tense==1?HM_PAST:HM_PRESENT)&&
       want->copula==!strcmp(f->predicate,"be")&&!strcmp(want->lemma,f->predicate)&&
       f3_np_match(u,want->actor,f->role[HM_SUBJECT],false)&&
       f3_np_match(u,want->object,f->role[HM_OBJECT],true);
}
typedef struct {F3Freq freq;EpSpan proof;const char*surface;} F3Observed;
#define F3_OBSERVED_CAP 128u
typedef struct {int lo,hi,unit;bool found;EpSpan lo_proof,hi_proof;} F3Bounds;
static void f3_bounds_add(F3Bounds*b,F3Observed x){
    if(x.freq.kind!=F3_COUNT||x.freq.neg||x.freq.unit!=b->unit)return;
    if(!b->found){
        b->lo=x.freq.lo;b->hi=x.freq.hi;b->lo_proof=b->hi_proof=x.proof;b->found=true;return;
    }
    if(x.freq.lo>b->lo){b->lo=x.freq.lo;b->lo_proof=x.proof;}
    if(x.freq.hi<b->hi){b->hi=x.freq.hi;b->hi_proof=x.proof;}
}
static bool f3_same_freq(F3Freq a,F3Freq b){
    return a.kind==b.kind&&a.neg==b.neg&&a.unit==b.unit&&a.lo==b.lo&&a.hi==b.hi;
}
static bool f3_graph_answer(const HmGraph*g,const char*v,EpSpan a,EpSpan b,Evidence*out){
    ChatBuf proof={0};bool ok=cb_addn(&proof,a.a,(size_t)(a.z-a.a));
    if(ok&&b.a&&b.a!=a.a)ok=cb_add(&proof,"\n")&&cb_addn(&proof,b.a,(size_t)(b.z-b.a));
    if(ok&&hm_source_valid(g->body,proof.s))ok=evidence_add(out,v,
        "提示資料（頻度・反復領域・根拠継承）",proof.s,"hds-frequency-v1");
    free(proof.s);return ok;
}
bool hm_frequency_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar){
    if(!k||!g||!q||!out||!polar)return false;
    if(out->n||!g->body||strlen(q)>CHAT_TEXT_MAX)return true;
    *polar=false;if(g->limited)return true;
    EpTokens qt=ep_tokens(f3_str(q)),u={0};F3Frame want={0};bool wh=false;
    if(!qt.bad&&qt.n>=5&&ep_eq(&qt,0,"how")&&ep_eq(&qt,1,"often")){
        wh=true;for(size_t j=2;j<qt.n;j++)u.w[u.n++]=qt.w[j];
    }else if(!f3_strip(&qt,&u,&want.freq))return true;
    if(!f3_safe(&u)||!f3_parse(k,&u,true,0,&want)||(wh&&want.freq.neg))return true;
    F3Observed a[F3_OBSERVED_CAP]={0};size_t n=0;
    F3Bounds bounds[4]={{.unit=1},{.unit=2},{.unit=3},{.unit=4}};
    for(size_t j=0;j<g->n;j++){
        const HmFrame*f=g->v+j;
        if(!f3_matches(f,&u,&want)||!f->role[HM_TIME]||!f->source)continue;
        const char*p=strstr(g->body,f->source);if(!p||!*p||!*f->source)continue;
        EpTokens t=ep_tokens(f3_str(f->role[HM_TIME]));F3Freq observed={0};
        if(t.bad||!f3_marker(&t,0,&observed)||observed.z!=t.n)continue;
        observed.neg=f->negative;
        F3Observed r={observed,{p,p+strlen(f->source)},f->role[HM_TIME]};
        for(size_t x=0;x<n;x++)if(f3_compare(r.freq,a[x].freq)<0||f3_compare(a[x].freq,r.freq)<0)return true;
        if(n==F3_OBSERVED_CAP)return true;
        a[n++]=r;
        if(observed.unit>=1&&observed.unit<=4)f3_bounds_add(bounds+observed.unit-1,r);
    }
    for(size_t j=0;j<4;j++)if(bounds[j].found&&bounds[j].lo>bounds[j].hi)return true;
    if(!n)return true;
    if(wh){
        if(a[0].freq.neg)return true;
        bool same=true,all_count=a[0].freq.kind==F3_COUNT;
        for(size_t j=1;j<n;j++){
            if(!f3_same_freq(a[0].freq,a[j].freq))same=false;
            if(a[j].freq.kind!=F3_COUNT||a[j].freq.unit!=a[0].freq.unit||a[j].freq.neg)all_count=false;
        }
        if(same)return f3_graph_answer(g,a[0].surface,a[0].proof,(EpSpan){0},out);
        if(all_count&&a[0].freq.unit>=1&&a[0].freq.unit<=4){
            F3Bounds b=bounds[a[0].freq.unit-1];
            if(b.found&&b.lo==b.hi){
                static const char*const unit[]={"day","week","month","year"};
                char value[96];snprintf(value,sizeof value,"%d %s per %s",b.lo,b.lo==1?"time":"times",unit[b.unit-1]);
                return f3_graph_answer(g,value,b.lo_proof,b.hi_proof,out);
            }
        }
        return true;
    }
    EpPick pick={0};
    for(size_t j=0;j<n;j++)ep_pick(&pick,f3_compare(a[j].freq,want.freq),a[j].proof,(EpSpan){0});
    for(size_t j=0;j<4;j++)if(bounds[j].found){
        F3Bounds b=bounds[j];F3Freq f={.kind=F3_COUNT,.unit=b.unit,.lo=b.lo,.hi=b.hi};
        ep_pick(&pick,f3_compare(f,want.freq),b.lo_proof,b.hi_proof);
    }
    return ep_finish(&pick,out,polar,"提示資料（頻度・反復領域・根拠継承）","hds-frequency-v1");
}
