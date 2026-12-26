/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_next_infer_private.h"

/* Explicit count predicates with scope-preserving interval arithmetic.
 * Missing quantities and inconsistent sources never become zero. */
typedef struct{long double lo,hi;bool valid,upper;NiSpan proof;} NqBounds;
typedef struct{NiSpan actor,noun;char verb[80];int tense;bool location;} NqCoord;
typedef enum{NQ_COUNT,NQ_POLAR,NQ_TOTAL,NQ_DIFF,NQ_SELECT} NqMode;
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
static bool nq_query(const Knowledge*k,const char*q,NqQuery*out){
    NiText t=ni_tokens(ni_str(q));const NiWord*w=t.w;
    if(t.bad||t.n<4)return false;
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
    long double value=values[0].lo;
    if(query.mode==NQ_TOTAL){for(size_t j=1;j<query.n;j++)value+=values[j].lo;}
    else if(query.mode==NQ_DIFF){value=(values[0].lo-values[1].lo)*query.dir;if(value<0)return true;}
    return ni_answer_number(out,value,NULL,proof,label,version);
}
