/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_next_infer_private.h"

/* Explicit count predicates with scope-preserving interval arithmetic.
 * Missing quantities and inconsistent sources never become zero. */
typedef struct{long double lo,hi;bool valid,upper;NiSpan proof;} NqBounds;
typedef struct{NiSpan actor,noun;char verb[80];int tense;bool location;} NqCoord;
typedef enum{NQ_COUNT,NQ_POLAR,NQ_TOTAL,NQ_DIFF,NQ_SELECT,NQ_RATIO,NQ_TIMES,NQ_COMPARE} NqMode;
typedef struct{NqCoord c[8];size_t n;NqMode mode;NqBounds wanted;int dir;bool neg;} NqQuery;
static bool nq_integer(long double x){return isfinite(x)&&x>=0&&x<=1.0e15L&&floorl(x)==x;}
static bool nq_count(const NiText*t,size_t a,size_t z,NqBounds*out,size_t*next){
    if(a>=z)return false;
    int kind=0;size_t p=a;
    if((ni_eq(t->w+p,"no")&&!(p+1<z&&NI_IS(t->w+p+1,"more","less","fewer")))||ni_eq(t->w+p,"zero")){*out=(NqBounds){0,0,true,true,{0}};*next=p+1;return true;}
    if(ni_eq(t->w+p,"any")){*out=(NqBounds){1,0,true,false,{0}};*next=p+1;return true;}
    if(ni_eq(t->w+p,"exactly")||ni_eq(t->w+p,"only"))p++;
    else if(p+1<z&&ni_eq(t->w+p,"at")&&NI_IS(t->w+p+1,"least","most")){kind=ni_eq(t->w+p+1,"least")?1:2;p+=2;}
    else if(p+1<z&&NI_IS(t->w+p,"more","less","fewer")&&ni_eq(t->w+p+1,"than")){kind=ni_eq(t->w+p,"more")?3:4;p+=2;}
    else if(p+1<z&&ni_eq(t->w+p,"up")&&ni_eq(t->w+p+1,"to")){kind=2;p+=2;}
    else if(p+2<z&&ni_eq(t->w+p,"no")&&NI_IS(t->w+p+1,"more","less","fewer")&&ni_eq(t->w+p+2,"than")){kind=ni_eq(t->w+p+1,"more")?2:1;p+=3;}
    else if(ni_eq(t->w+p,"between")){
        size_t end=0;long double x,y;
        if(!ni_read_number(t,p+1,z,&x,&end)||!nq_integer(x)||end>=z||!NI_IS(t->w+end,"and","to"))return false;
        if(!ni_read_number(t,end+1,z,&y,&end)||!nq_integer(y)||x>y)return false;
        *out=(NqBounds){x,y,true,true,{0}};*next=end;return true;
    }
    long double v;size_t end;
    if(!ni_read_number(t,p,z,&v,&end)||!nq_integer(v))return false;
    if(kind==0&&end+1<z&&ni_eq(t->w+end,"or")&&NI_IS(t->w+end+1,"more","fewer","less")){
        kind=ni_eq(t->w+end+1,"more")?1:2;end+=2;
    }
    if(kind==4&&v<1)return false;
    *next=end;*out=(NqBounds){kind==2||kind==4?0:kind==3?v+1:v,kind==4?v-1:v,true,kind!=1&&kind!=3,{0}};
    return true;
}
static bool nq_nominal(NiSpan s){
    NiText t=ni_tokens(s);if(!ni_nominal(s))return false;
    for(size_t j=0;j<t.n;j++)if(NI_IS(t.w+j,"total","many","much","more","less","fewer","first","last","several","only","about","both","number","exactly")||isdigit((unsigned char)t.w[j].key[0]))return false;
    return true;
}
static bool nq_verb(const Knowledge*k,const NiWord*w,unsigned forms,char dest[80]){
    if(NI_IS(w,"have","has","had")){strcpy(dest,"have");return true;}
    return ni_verb(k,w,forms,dest);
}
static bool nq_surface_actor(const Knowledge*k,const NiText*t,size_t a,size_t z,NiSpan noun,NqCoord*out){
    if(z<=a+1)return false;
    const NiWord*w=t->w+z-1;char pa[80],pr[80];int tense=0;char*verb=NULL;
    if(NI_IS(w,"had","has","have")){strcpy(pa,"have");verb=pa;tense=ni_eq(w,"had")?1:2;}
    else{
        bool past=nq_verb(k,w,LX_PAST,pa),present=nq_verb(k,w,LX_BASE|LX_THIRD,pr);
        if(past==present)return false;
        verb=past?pa:pr;tense=past?1:2;
    }
    NiSpan actor=ni_range(t,a,z-1);if(!nq_nominal(actor)||!nq_nominal(noun))return false;
    *out=(NqCoord){actor,noun,"",tense,false};strcpy(out->verb,verb);return true;
}
static bool nq_factor(const NiText*t,size_t a,size_t z,long double*out,size_t*next){
    if(a>=z)return false;
    if(ni_eq(t->w+a,"twice")){*out=2;*next=a+1;return true;}
    if(ni_eq(t->w+a,"half")){*out=0.5L;*next=a+1;return true;}
    long double n;size_t end;
    if(!ni_read_number(t,a,z,&n,&end)||end>=z||!ni_eq(t->w+end,"times")||n<=0||!nq_integer(n*2))return false;
    *out=n;*next=end+1;return true;
}
static bool nq_pair_query(const Knowledge*k,const NiText*t,NqQuery*out){
    const NiWord*w=t->w;size_t n=t->n;
    if(n<7)return false;
    NqQuery r={0};r.n=2;r.dir=1;
    /* Ratio of two independently attributed finite counts, each noun
       and predicate explicit. Do not collapse arbitrary equal units. */
    if(ni_eq(w,"what")&&ni_be(w+1)&&ni_eq(w+2,"the")&&ni_eq(w+3,"ratio")&&ni_eq(w+4,"of")){
        for(size_t sep=8;sep+3<=n;sep++)if(ni_eq(w+sep,"to")){
            for(size_t v=6;v+1<sep;v++)for(size_t y=sep+2;y+1<n;y++){
                NiSpan left=ni_range(t,5,v),right=ni_range(t,sep+1,y);
                if(!nq_nominal(left)||!ni_noun_same(left,right)||!nq_surface_actor(k,t,v,sep,left,r.c)||
                   !nq_surface_actor(k,t,y,n,right,r.c+1))continue;
                if(ni_same(r.c[0].actor,r.c[1].actor)||r.c[0].tense!=r.c[1].tense||strcmp(r.c[0].verb,r.c[1].verb))continue;
                r.mode=NQ_RATIO;*out=r;return true;
            }
        }
        return false;
    }
    if(n>=10&&ni_eq(w,"how")&&ni_eq(w+1,"many")&&ni_eq(w+2,"times")&&ni_eq(w+3,"as")&&ni_eq(w+4,"many")){
        for(size_t a=6;a+4<n;a++)if(NI_IS(w+a,"did","do","does")){
            NiSpan noun=ni_range(t,5,a);if(!nq_nominal(noun))continue;
            for(size_t j=a+3;j+1<n;j++)if(ni_eq(w+j,"as")){
                NiSpan p=ni_range(t,a+1,j-1),q=ni_range(t,j+1,n);char verb[80];
                if(!nq_nominal(p)||!nq_nominal(q)||ni_same(p,q)||!nq_verb(k,w+j-1,LX_BASE,verb))continue;
                r.mode=NQ_TIMES;r.c[0]=(NqCoord){p,noun,"",ni_tense(w+a),false};r.c[1]=(NqCoord){q,noun,"",ni_tense(w+a),false};
                strcpy(r.c[0].verb,verb);strcpy(r.c[1].verb,verb);*out=r;return true;
            }
        }
        return false;
    }
    if(NI_IS(w,"did","do","does")){
        for(size_t v=2;v+4<n;v++){
            NiSpan p=ni_range(t,1,v);char verb[80];
            if(!nq_nominal(p)||!nq_verb(k,w+v,LX_BASE,verb))continue;
            size_t a=v+1,sep=0;long double factor=0;bool times=false;
            int dir=1;
            if(NI_IS(w+a,"more","fewer","less")){dir=ni_eq(w+a,"more")?1:-1;a++;}
            else if(nq_factor(t,a,n,&factor,&a)&&a+2<n&&ni_eq(w+a,"as")&&ni_eq(w+a+1,"many")){a+=2;times=true;}
            else continue;
            for(size_t j=a+1;j+1<n;j++)if(ni_eq(w+j,times?"as":"than")){sep=j;break;}
            if(!sep)continue;
            NiSpan noun=ni_range(t,a,sep),q=ni_range(t,sep+1,n);
            if(!nq_nominal(noun)||!nq_nominal(q)||ni_same(p,q))continue;
            r.mode=NQ_COMPARE;r.dir=dir;r.wanted=(NqBounds){factor,factor,times,times,{0}};
            r.c[0]=(NqCoord){p,noun,"",ni_tense(w),false};r.c[1]=(NqCoord){q,noun,"",ni_tense(w),false};
            strcpy(r.c[0].verb,verb);strcpy(r.c[1].verb,verb);*out=r;return true;
        }
    }
    return false;
}
static bool nq_query(const Knowledge*k,const char*q,NqQuery*out){
    NiText t=ni_tokens(ni_str(q));const NiWord*w=t.w;
    if(t.bad||t.n<4)return false;
    if(nq_pair_query(k,&t,out))return true;
    if(ni_eq(w,"how")&&ni_eq(w+1,"many")){
        size_t a=2;
        bool diff=NI_IS(w+a,"more","fewer","less");int dir=diff&&NI_IS(w+a,"fewer","less")?-1:1;
        if(diff)a++;
        for(size_t ax=a+1;ax<t.n;ax++){
            NiSpan noun=ni_range(&t,a,ax);if(!nq_nominal(noun))continue;
            if(ni_be(w+ax)&&ax+2<t.n&&NI_IS(w+ax+1,"in","at","on")){
                NiSpan loc=ni_range(&t,ax+2,t.n);if(!nq_nominal(loc))continue;
                NqQuery r={0};r.mode=NQ_COUNT;r.n=1;r.c[0]=(NqCoord){loc,noun,"exist",ni_tense(w+ax),true};*out=r;return true;
            }
            if(!NI_IS(w+ax,"did","do","does"))continue;
            size_t end=t.n;bool total=end>=2&&ni_eq(w+end-2,"in")&&ni_eq(w+end-1,"total");if(total)end-=2;
            else if(NI_IS(w+end-1,"altogether","together","combined")){total=true;end--;}
            if(diff){
                size_t sep=ax+3;
                while(sep<end&&!ni_eq(w+sep,"than"))sep++;
                if(sep>=end-1)continue;
                NiSpan left=ni_range(&t,ax+1,sep-1),right=ni_range(&t,sep+1,end);
                char verb[80];
                if(!nq_nominal(left)||!nq_nominal(right)||ni_same(left,right)||!nq_verb(k,w+sep-1,LX_BASE,verb))continue;
                NqQuery r={0};r.mode=NQ_DIFF;r.n=2;r.dir=dir;
                r.c[0]=(NqCoord){left,noun,"",ni_tense(w+ax),false};r.c[1]=(NqCoord){right,noun,"",ni_tense(w+ax),false};
                strcpy(r.c[0].verb,verb);strcpy(r.c[1].verb,verb);*out=r;return true;
            }
            if(end<ax+3)continue;
            char verb[80];if(!nq_verb(k,w+end-1,LX_BASE,verb))continue;
            NqQuery r={0};r.mode=total?NQ_TOTAL:NQ_COUNT;r.dir=1;
            size_t p=ax+1;bool good=true;
            for(size_t z=p;z<=end-1;z++){
                bool cut=z==end-1||ni_eq(w+z,"and")||(z>p&&ni_gap(w+z-1,w+z,','));
                if(!cut)continue;
                NiSpan actor=ni_range(&t,p,z);
                if(!nq_nominal(actor)||r.n==8){good=false;break;}
                for(size_t j=0;j<r.n;j++)if(ni_same(actor,r.c[j].actor))good=false;
                r.c[r.n]=(NqCoord){actor,noun,"",ni_tense(w+ax),false};strcpy(r.c[r.n++].verb,verb);
                if(z<end-1&&ni_eq(w+z,"and"))p=z+1;else p=z;
            }
            if(good&&((total&&r.n>=2)||(!total&&r.n==1))){*out=r;return true;}
        }
    }
    if(NI_IS(w,"did","do","does")){
        for(size_t v=2;v+2<t.n;v++){
            NiSpan actor=ni_range(&t,1,v);char verb[80];
            if(!nq_nominal(actor)||!nq_verb(k,w+v,LX_BASE,verb))continue;
            NqBounds val;size_t next;if(!nq_count(&t,v+1,t.n,&val,&next))continue;
            NiSpan noun=ni_range(&t,next,t.n);if(!nq_nominal(noun))continue;
            NqQuery r={0};r.mode=NQ_POLAR;r.n=1;r.wanted=val;r.c[0]=(NqCoord){actor,noun,"",ni_tense(w),false};strcpy(r.c[0].verb,verb);*out=r;return true;
        }
    }
    if(ni_be(w)&&ni_eq(w+1,"there")){
        NqBounds val;size_t next;if(!nq_count(&t,2,t.n,&val,&next))return false;
        for(size_t j=next+1;j+1<t.n;j++)if(NI_IS(w+j,"in","at","on")){
            NiSpan noun=ni_range(&t,next,j),loc=ni_range(&t,j+1,t.n);
            if(!nq_nominal(noun)||!nq_nominal(loc))continue;
            NqQuery r={0};r.mode=NQ_POLAR;r.n=1;r.wanted=val;r.c[0]=(NqCoord){loc,noun,"exist",ni_tense(w),true};*out=r;return true;
        }
    }
    if(NI_IS(w,"who","which")&&t.n>=6){
        size_t v=ni_eq(w,"who")?1:2;char verb[80];
        if(v+4>=t.n||!nq_verb(k,w+v,LX_PAST|LX_THIRD|LX_BASE,verb)||!NI_IS(w+v+1,"more","fewer","less","most","fewest"))return false;
        int tense=NI_IS(w+v,"had")?1:2;char past[80],present[80];
        if(strcmp(verb,"have")){
            bool pa=ni_verb(k,w+v,LX_PAST,past),pr=ni_verb(k,w+v,LX_THIRD|LX_BASE,present);
            if(pa==pr)return false;
            tense=pa?1:2;
        }
        size_t sep=v+3;while(sep<t.n&&!ni_gap(w+sep-1,w+sep,','))sep++;
        NiSpan noun=ni_range(&t,v+2,sep);if(sep==t.n||!nq_nominal(noun))return false;
        NqQuery r={0};r.mode=NQ_SELECT;r.dir=NI_IS(w+v+1,"fewer","less","fewest")?-1:1;
        size_t a=sep;bool hasor=false;
        for(size_t z=sep;z<=t.n;z++){
            bool cut=z==t.n||ni_eq(w+z,"or")||(z>a&&ni_gap(w+z-1,w+z,','));
            if(!cut)continue;
            NiSpan actor=ni_range(&t,a,z);
            if(r.n==8||!nq_nominal(actor))return false;
            for(size_t j=0;j<r.n;j++)if(ni_same(actor,r.c[j].actor))return false;
            r.c[r.n]=(NqCoord){actor,noun,"",tense,false};strcpy(r.c[r.n++].verb,verb);
            if(z<t.n&&ni_eq(w+z,"or")){hasor=true;a=z+1;}else a=z;
        }
        if(r.n>=2&&hasor){*out=r;return true;}
    }
    return false;
}
static void nq_join(NqBounds*dest,NqBounds v,bool*conflict){
    if(!v.valid)return;
    if(!dest->valid){*dest=v;return;}
    if(v.lo>dest->lo)dest->lo=v.lo;
    if(v.upper&&(!dest->upper||v.hi<dest->hi)){dest->upper=true;dest->hi=v.hi;}
    if(dest->upper&&dest->lo>dest->hi){*conflict=true;return;}
    dest->proof=ni_union(dest->proof,v.proof);
}
static bool nq_source_clean(const NiText*t){
    if(t->bad||!t->n)return false;
    for(size_t j=0;j<t->n;j++){
        if(NI_IS(t->w+j,"any","not","never","neither","maybe","approximately","about","nearly","almost","around"))return false;
        if(ni_eq(t->w+j,"or")&&j+1<t->n&&NI_IS(t->w+j+1,"more","less","fewer"))continue;
        if(ni_prohibited(t->w+j))return false;
    }
    return true;
}
static NqBounds nq_source(const Knowledge*k,const NiText*t,NiSpan proof,const NqCoord*c){
    const NiWord*w=t->w;
    if(!nq_source_clean(t)||t->n<3)return(NqBounds){0};
    if(c->location){
        if(!ni_eq(w,"there")||!ni_be(w+1)||ni_tense(w+1)!=c->tense)return(NqBounds){0};
        NqBounds v;size_t next;
        if(!nq_count(t,2,t->n,&v,&next))return(NqBounds){0};
        for(size_t j=next+1;j+1<t->n;j++)if(NI_IS(w+j,"in","on","at")){
            if(ni_noun_same(c->noun,ni_range(t,next,j))&&ni_same(c->actor,ni_range(t,j+1,t->n))){v.proof=proof;return v;}
        }
        return(NqBounds){0};
    }
    for(size_t j=1;j+2<t->n;j++){
        if(!ni_same(c->actor,ni_range(t,0,j)))continue;
        char verb[80];bool tense_ok=true;
        if(NI_IS(w+j,"has","have","had"))tense_ok=(ni_eq(w+j,"had")?1:2)==c->tense;
        if(!tense_ok||!nq_verb(k,w+j,c->tense==1?LX_PAST:LX_THIRD|LX_BASE,verb)||strcmp(verb,c->verb))continue;
        size_t a=j+1;NqBounds result={0};bool matched=false;
        while(a<t->n){
            NqBounds v;size_t next;
            if(!nq_count(t,a,t->n,&v,&next))break;
            size_t z=next;
            while(z<t->n&&!ni_eq(w+z,"and")&&!(z>next&&ni_gap(w+z-1,w+z,',')))z++;
            NiSpan noun=ni_range(t,next,z);
            if(!nq_nominal(noun))break;
            if(ni_noun_same(c->noun,noun)){
                if(matched)return(NqBounds){0};
                v.proof=proof;result=v;matched=true;
            }
            if(z==t->n)return result;
            a=ni_eq(w+z,"and")?z+1:z;
        }
    }
    return(NqBounds){0};
}
static bool nq_entails(NqBounds have,NqBounds want){
    return have.lo>=want.lo&&(!want.upper||(have.upper&&have.hi<=want.hi));
}
static bool nq_excludes(NqBounds have,NqBounds want){
    return (have.upper&&have.hi<want.lo)||(want.upper&&want.hi<have.lo);
}
/* Compare finite/count intervals in source coordinates. An exact
 * multiplicative claim is true only when both intervals collapse to
 * the claimed value; a disjoint interval is a proof of its negation. */
static int nq_compare_pair(NqBounds a,NqBounds b,const NqBounds*wanted,int dir){
    if(wanted->valid){
        long double factor=wanted->lo,lo=b.lo*factor,hi=b.hi*factor;
        if(a.upper&&b.upper&&a.lo==a.hi&&b.lo==b.hi&&a.lo==lo)return 1;
        if((a.upper&&a.hi<lo)||(b.upper&&a.lo>hi))return -1;
        return 0;
    }
    if(dir<0){NqBounds temp=a;a=b;b=temp;}
    if(b.upper&&a.lo>b.hi)return 1;
    if(a.upper&&a.hi<=b.lo)return -1;
    return 0;
}
static unsigned long long nq_gcd(unsigned long long a,unsigned long long b){
    while(b){unsigned long long r=a%b;a=b;b=r;}
    return a;
}
static bool nq_ratio_answer(long double a,long double b,NqMode mode,char*raw,size_t cap){
    if(!nq_integer(a)||!nq_integer(b)||b==0)return false;
    unsigned long long x=(unsigned long long)a,y=(unsigned long long)b,d=nq_gcd(x,y);
    x/=d;y/=d;
    int n;
    if(mode==NQ_RATIO)n=snprintf(raw,cap,"%llu:%llu",x,y);
    else if(y==1)n=snprintf(raw,cap,"%llu",x);
    else{
        /* Emit finite decimals without approximation when reasonably
         * short; otherwise preserve the exact rational coordinate. */
        unsigned long long v=y;
        while(v%2==0)v/=2;
        while(v%5==0)v/=5;
        if(v==1&&y<=1000000ULL&&x<=100000000ULL)n=snprintf(raw,cap,"%.15Lg",(long double)x/y);
        else n=snprintf(raw,cap,"%llu/%llu",x,y);
    }
    return n>0&&(size_t)n<cap;
}
bool reading_next_infer_quantities(const Knowledge*k,const char*body,const ReadIndex*idx,const char*q,Evidence*out,bool*polar){
    (void)idx;*polar=false;
    if(!ni_safe_source(body,q))return true;
    NqQuery query={0};if(!nq_query(k,q,&query))return true;
    NqBounds values[8]={0};bool conflict[8]={0};
    const char*p=body;NiSpan s;
    while(ni_next(&p,&s)){
        if(ni_empty(s)||ni_quoted(s))continue;
        NiText t=ni_tokens(s);
        for(size_t j=0;j<query.n;j++)nq_join(values+j,nq_source(k,&t,s,query.c+j),conflict+j);
    }
    NiSpan proof={0};
    for(size_t j=0;j<query.n;j++){
        if(!values[j].valid||conflict[j])return true;
        proof=ni_union(proof,values[j].proof);
    }
    const char*label="提示資料（明示数量・範囲）",*version="reading-next-quantities-v1";
    if(query.mode==NQ_POLAR){
        int v=nq_entails(values[0],query.wanted)?1:nq_excludes(values[0],query.wanted)?-1:0;
        return ni_polar(out,v,proof,label,version,polar);
    }
    if(query.mode==NQ_COMPARE){
        return ni_polar(out,nq_compare_pair(values[0],values[1],&query.wanted,query.dir),proof,label,version,polar);
    }
    if(query.mode==NQ_SELECT){
        size_t winner=SIZE_MAX;
        for(size_t j=0;j<query.n;j++){
            bool all=true;
            for(size_t l=0;l<query.n;l++)if(l!=j){
                NqBounds a=query.dir>0?values[j]:values[l],b=query.dir>0?values[l]:values[j];
                if(!b.upper||a.lo<=b.hi){all=false;break;}
            }
            if(all){if(winner!=SIZE_MAX)return true;winner=j;}
        }
        if(winner!=SIZE_MAX)return ni_answer_span(out,query.c[winner].actor,proof,label,version);
        return true;
    }
    for(size_t j=0;j<query.n;j++)if(!values[j].upper||values[j].lo!=values[j].hi)return true;
    if(query.mode==NQ_RATIO||query.mode==NQ_TIMES){
        char raw[160];
        if(!nq_ratio_answer(values[0].lo,values[1].lo,query.mode,raw,sizeof raw))return true;
        char*doc=chat_slice(proof.a,(size_t)(proof.z-proof.a));if(!doc)return false;
        bool ok=evidence_add(out,raw,label,doc,version);free(doc);return ok;
    }
    long double value=values[0].lo;
    if(query.mode==NQ_TOTAL){for(size_t j=1;j<query.n;j++)value+=values[j].lo;}
    else if(query.mode==NQ_DIFF){value=(values[0].lo-values[1].lo)*query.dir;if(value<0)return true;}
    return ni_answer_number(out,value,NULL,proof,label,version);
}

/* 共通意味座標上の数量作用。上記の数詞・区間・比較演算は共有するが、
 * 旧資料走査プロバイダを呼ばない。各区間は観測済みの役割に結合し、
 * 原文への複数ポインタを ni_union で混同せず、根拠断片を個別に保持。 */
#include "chat_hds_meaning.h"
typedef struct{
    NqCoord coord;
    const HmRequest *typed;
    HmRole value_role;
} HnOperand;
typedef struct{
    HnOperand op[8];size_t n;NqMode mode;NqBounds wanted;int dir;bool negative;
} HnOperation;
typedef struct{
    NqBounds bounds;HmTime tense;ChatBuf proof;bool conflict;
} HnResult;

static bool hn_prefix(const char *s,const char *prefix){
    if(!s)return false;
    while(*prefix)if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*prefix++))return false;
    return true;
}
static NiSpan hn_location(const char *s){
    if(hn_prefix(s,"in ")||hn_prefix(s,"on ")||hn_prefix(s,"at "))return ni_str(s+3);
    return ni_str(s);
}
static bool hn_quantity_role(const char *s,NqBounds *v,NiSpan *noun){
    if(!s)return false;
    NiText t=ni_tokens(ni_str(s));size_t next=0;
    if(t.bad||!nq_count(&t,0,t.n,v,&next)||next>=t.n)return false;
    *noun=ni_range(&t,next,t.n);return nq_nominal(*noun);
}
static bool hn_pseudo_object(const HmFrame *f){
    /* "at least three birds" is sometimes assigned to PLACE by the
       generic parser. It is a count phrase, not a spatial constraint,
       only if the entire coordinate is parsed by the existing grammar. */
    NqBounds dummy={0};NiSpan noun={0};const char *v=f->role[HM_PLACE];
    return !f->role[HM_OBJECT]&&v&&(hn_prefix(v,"at least ")||hn_prefix(v,"at most "))&&
           hn_quantity_role(v,&dummy,&noun);
}
static bool hn_safe_frame(const HmFrame *f){
    return f->relation==HM_PREDICATE&&f->scope==HM_ASSERT&&!f->japanese&&!f->speech&&
           !f->modal&&!f->qualifier&&!f->relative_full&&!f->complement;
}
static bool hn_typed(const HmRequest *q,HnOperation *o){
    if(!q||!q->frame.predicate||q->edge_query||q->measure||q->open||q->person||
       !hn_safe_frame(&q->frame))return false;
    HnOperand a={0};a.typed=q;a.value_role=q->ask==HM_SUBJECT?HM_SUBJECT:HM_OBJECT;
    const HmFrame *f=&q->frame;
    a.coord.tense=f->tense==HM_PAST?1:f->tense==HM_PRESENT?2:f->tense==HM_FUTURE?3:0;
    if(strlen(f->predicate)>=sizeof a.coord.verb)return false;
    strcpy(a.coord.verb,f->predicate);
    if(q->count&&!q->polar&&!f->negative&&(q->ask==HM_OBJECT||q->ask==HM_SUBJECT)&&q->class_name){
        if(f->role[q->ask]||!nq_nominal(ni_str(q->class_name)))return false;
        a.coord.noun=ni_str(q->class_name);
        if(q->ask==HM_OBJECT){
            a.coord.actor=ni_str(f->role[HM_SUBJECT]);
            if(hm_same(f->predicate,"be")&&f->role[HM_SUBJECT]&&
               (hn_prefix(f->role[HM_SUBJECT],"in ")||hn_prefix(f->role[HM_SUBJECT],"on ")||
                hn_prefix(f->role[HM_SUBJECT],"at "))){
                if(f->role[HM_PLACE]&&!hm_same(f->role[HM_SUBJECT],f->role[HM_PLACE]))return false;
                a.coord.location=true;a.coord.actor=hn_location(f->role[HM_SUBJECT]);strcpy(a.coord.verb,"exist");
            }
            if(!nq_nominal(a.coord.actor))return false;
        }
        o->mode=NQ_COUNT;
    }else if(q->polar){
        NiSpan noun={0};
        const char *v=f->role[HM_OBJECT];
        if(!v&&hn_pseudo_object(f))v=f->role[HM_PLACE];
        if(v&&hn_quantity_role(v,&o->wanted,&noun)){
            a.coord.actor=ni_str(f->role[HM_SUBJECT]);a.coord.noun=noun;
            if(hm_same(f->predicate,"be")&&hm_same(f->role[HM_SUBJECT],"there")&&f->role[HM_PLACE]){
                a.coord.location=true;a.coord.actor=hn_location(f->role[HM_PLACE]);strcpy(a.coord.verb,"exist");
            }
            if(!nq_nominal(a.coord.actor))return false;
        }else if(f->role[HM_SUBJECT]&&hn_quantity_role(f->role[HM_SUBJECT],&o->wanted,&noun)){
            a.value_role=HM_SUBJECT;a.coord.noun=noun;
        }else return false;
        o->mode=NQ_POLAR;o->negative=f->negative;
    }else return false;
    o->op[0]=a;o->n=1;return true;
}
static bool hn_surface(const Knowledge *k,const char *original,HnOperation *o){
    NqQuery q={0};if(!nq_query(k,original,&q))return false;
    o->n=q.n;o->mode=q.mode;o->wanted=q.wanted;o->dir=q.dir;o->negative=q.neg;
    for(size_t j=0;j<q.n;j++){o->op[j].coord=q.c[j];o->op[j].value_role=HM_OBJECT;}
    return true;
}
static bool hn_append(ChatBuf *b,const HmGraph *g,const char *proof){
    if(!proof||!hm_source_valid(g->body,proof))return true;
    if(b->s&&strstr(b->s,proof))return true;
    return (!b->n||cb_add(b,"\n"))&&cb_add(b,proof);
}
static bool hn_clause(const HmFrame *f,const HnOperand *o,const Knowledge *k){
    const NqCoord *c=&o->coord;const HmRequest *q=o->typed;
    if(!hn_safe_frame(f))return false;
    if((c->tense==1&&f->tense!=HM_PAST)||(c->tense==2&&f->tense!=HM_PRESENT)||
       (c->tense==3&&f->tense!=HM_FUTURE))return false;
    if(c->location){
        if(!hm_same(f->predicate,"be")||!hm_same(f->role[HM_SUBJECT],"there")||
           !ni_same(hn_location(f->role[HM_PLACE]),c->actor))return false;
    }else{
        if(!hm_predicate_same(k,f->predicate,c->verb))return false;
        if(o->value_role!=HM_SUBJECT&&!ni_same(ni_str(f->role[HM_SUBJECT]),c->actor))return false;
    }
    /* Retain scope qualifiers and every non-count role. The surface
       multi-operand grammar has no conditional/time/location operands,
       so observations with such restrictions cannot satisfy it. */
    if(q&&f->aspect!=q->frame.aspect)return false;
    if(!q&&f->aspect)return false;
    bool pseudo=hn_pseudo_object(f),query_pseudo=q&&hn_pseudo_object(&q->frame);
    if(pseudo&&q&&q->frame.role[HM_PLACE]&&!query_pseudo)return false;
    for(size_t j=0;j<HM_ROLES;j++){
        if(j==(size_t)o->value_role||(j==HM_SUBJECT&&o->value_role!=HM_SUBJECT)||
           (j==HM_PLACE&&(c->location||pseudo)))continue;
        const char *wanted=q?q->frame.role[j]:NULL;
        if(j==HM_PLACE&&query_pseudo)wanted=NULL;
        if((wanted||f->role[j])&&!hm_same(wanted,f->role[j]))return false;
    }
    return true;
}
static NqBounds hn_slot(const HmFrame *f,const HnOperand *o){
    const char *v=f->role[o->value_role];
    if(!v&&o->value_role==HM_OBJECT&&hn_pseudo_object(f))v=f->role[HM_PLACE];
    if(!v)return(NqBounds){0};
    NiText t=ni_tokens(ni_str(v));if(!nq_source_clean(&t))return(NqBounds){0};
    NqBounds hit={0};size_t a=0;bool matched=false;
    while(a<t.n){
        NqBounds b={0};size_t next=0,z;
        if(!nq_count(&t,a,t.n,&b,&next)||next>=t.n)return(NqBounds){0};
        z=next;
        while(z<t.n&&!ni_eq(t.w+z,"and")&&!(z>next&&ni_gap(t.w+z-1,t.w+z,',')))z++;
        NiSpan unit=ni_range(&t,next,z);
        if(!nq_nominal(unit))return(NqBounds){0};
        if(ni_noun_same(o->coord.noun,unit)){
            if(matched)return(NqBounds){0};
            hit=b;matched=true;
        }
        if(z==t.n)return hit;
        a=ni_eq(t.w+z,"and")?z+1:z;if(a>=t.n)return(NqBounds){0};
    }
    return(NqBounds){0};
}
static bool hn_evaluate(const Knowledge *k,const HmGraph *g,const HnOperation *o,Evidence *out,bool *polar){
    if(!o->n||o->n>8||g->limited)return true;
    HnResult v[8]={0};bool ok=true;
    const char *value=NULL;char raw[160]={0};bool output_polar=false;
    for(size_t j=0;j<o->n&&ok;j++){
        if(o->op[j].typed&&o->op[j].typed->context_proof&&
           !hm_source_valid(g->body,o->op[j].typed->context_proof))goto done;
        HnResult *r=v+j;
        for(size_t i=0;i<g->n&&ok;i++){
            const HmFrame *f=g->v+i;
            if(!f->source||!hm_source_valid(g->body,f->source)||!hn_clause(f,o->op+j,k))continue;
            NqBounds b=hn_slot(f,o->op+j);if(!b.valid)continue;
            /* Negated quantity is not zero, and an opposed interval is
               not silently ignored in favor of a positive observation. */
            if(f->negative){r->conflict=true;continue;}
            if(r->bounds.valid&&r->tense!=f->tense){r->conflict=true;continue;}
            r->tense=f->tense;nq_join(&r->bounds,b,&r->conflict);
            ok=hn_append(&r->proof,g,f->source);
        }
        if(ok&&o->op[j].typed)ok=hn_append(&r->proof,g,o->op[j].typed->context_proof);
    }
    if(!ok)goto done;
    for(size_t j=0;j<o->n;j++)if(!v[j].bounds.valid||v[j].conflict)goto done;
    if(o->mode==NQ_POLAR){
        int truth=nq_entails(v[0].bounds,o->wanted)?1:nq_excludes(v[0].bounds,o->wanted)?-1:0;
        if(o->negative)truth=-truth;
        if(truth){value=truth>0?"一致":"反証";output_polar=true;}
    }else if(o->mode==NQ_COMPARE){
        int truth=nq_compare_pair(v[0].bounds,v[1].bounds,&o->wanted,o->dir);
        if(truth){value=truth>0?"一致":"反証";output_polar=true;}
    }else if(o->mode==NQ_SELECT){
        size_t winner=SIZE_MAX;
        for(size_t j=0;j<o->n;j++){
            bool all=true;
            for(size_t l=0;l<o->n;l++)if(l!=j){
                NqBounds a=o->dir>0?v[j].bounds:v[l].bounds,b=o->dir>0?v[l].bounds:v[j].bounds;
                if(!b.upper||a.lo<=b.hi){all=false;break;}
            }
            if(all){if(winner!=SIZE_MAX)goto done;winner=j;}
        }
        if(winner!=SIZE_MAX){
            NiSpan actor=o->op[winner].coord.actor;
            /* Return the original entity coordinate, not a normalized
               label invented by the comparison engine. */
            size_t n=(size_t)(actor.z-actor.a);
            if(n<sizeof raw){memcpy(raw,actor.a,n);raw[n]=0;value=raw;}
        }
    }else{
        for(size_t j=0;j<o->n;j++)if(!v[j].bounds.upper||v[j].bounds.lo!=v[j].bounds.hi)goto done;
        long double n=v[0].bounds.lo;
        if(o->mode==NQ_RATIO||o->mode==NQ_TIMES){
            if(nq_ratio_answer(n,v[1].bounds.lo,o->mode,raw,sizeof raw))value=raw;
            goto emit;
        }
        if(o->mode==NQ_TOTAL)for(size_t j=1;j<o->n;j++)n+=v[j].bounds.lo;
        if(o->mode==NQ_DIFF)n=(n-v[1].bounds.lo)*o->dir;
        if(nq_integer(n)){snprintf(raw,sizeof raw,"%.0Lf",n);value=raw;}
    }
emit:
    if(value){
        ChatBuf proof={0};
        for(size_t j=0;j<o->n&&ok;j++)ok=hn_append(&proof,g,v[j].proof.s);
        if(ok&&proof.s&&hm_source_valid(g->body,proof.s)){
            ok=evidence_add(out,value,"提示資料（共通意味数量・区間作用）",proof.s,"hds-meaning-quantity-v1");
            if(ok&&output_polar)*polar=true;
        }
        free(proof.s);
    }
done:
    for(size_t j=0;j<o->n;j++)free(v[j].proof.s);
    return ok;
}
bool hm_quantity_applicable(const HmRequest *q){
    HnOperation o={0};return hn_typed(q,&o);
}
bool hm_quantity_project(const Knowledge *k,const HmGraph *g,const HmRequest *q,Evidence *out,bool *polar){
    if(!k||!g||!g->body||!q||!out||!polar)return false;
    HnOperation o={0};return !hn_typed(q,&o)||hn_evaluate(k,g,&o,out,polar);
}
bool hm_quantity_surface_project(const Knowledge *k,const HmGraph *g,const char *original,Evidence *out,bool *polar){
    if(!k||!g||!g->body||!original||!out||!polar)return false;
    HnOperation o={0};
    if(!ni_safe_source(g->body,original)||!hn_surface(k,original,&o))return true;
    return hn_evaluate(k,g,&o,out,polar);
}
