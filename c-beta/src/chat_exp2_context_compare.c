/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp2_context_private.h"

/* Recover an omitted comparison baseline, not a missing measurement. The
   source comparison engine supplies order, equality/negation and quantity
   differences, including its own contradiction and unit checks. */
enum { ECC_AGE=1u<<0,ECC_HEIGHT=1u<<1,ECC_LENGTH=1u<<2,ECC_WIDTH=1u<<3,
 ECC_DEPTH=1u<<4,ECC_WEIGHT=1u<<5,ECC_SPEED=1u<<6,ECC_SIZE=1u<<7,
 ECC_COST=1u<<8,ECC_DIST=1u<<9,ECC_TEMP=1u<<10,ECC_POWER=1u<<11,
 ECC_RICH=1u<<12,ECC_TIME=1u<<13,ECC_BRIGHT=1u<<14,ECC_VOLUME=1u<<15,
 ECC_DIFFICULTY=1u<<16,ECC_SCORE=1u<<17,ECC_HEALTH=1u<<18,
 ECC_QUALITY=1u<<19,ECC_POP=1u<<20 };
typedef struct {unsigned axis;const char*cmp;bool invert;} ECCAdj;
static unsigned ecc_plain(const char*s){
    if(ND_IS(s,"old","age","young"))return ECC_AGE;
    if(ND_IS(s,"tall","height"))return ECC_HEIGHT;
    if(ND_IS(s,"long","length"))return ECC_LENGTH;
    if(ND_IS(s,"wide","width"))return ECC_WIDTH;
    if(ND_IS(s,"deep","depth"))return ECC_DEPTH;
    if(ND_IS(s,"heavy","weight","light"))return ECC_WEIGHT;
    if(ND_IS(s,"fast","speed","slow"))return ECC_SPEED;
    if(ND_IS(s,"large","big","small","size","spacious"))return ECC_SIZE;
    if(ND_IS(s,"expensive","price","cost","cheap"))return ECC_COST;
    if(ND_IS(s,"far","distance","near","distant"))return ECC_DIST;
    if(ND_IS(s,"warm","cool","hot","cold","temperature"))return ECC_TEMP;
    if(ND_IS(s,"strong","weak","strength","powerful"))return ECC_POWER;
    if(ND_IS(s,"rich","poor","wealth"))return ECC_RICH;
    if(ND_IS(s,"early","late","earliness"))return ECC_TIME;
    if(ND_IS(s,"bright","dark","brightness"))return ECC_BRIGHT;
    if(ND_IS(s,"loud","quiet","volume"))return ECC_VOLUME;
    if(ND_IS(s,"hard","easy","difficult","difficulty"))return ECC_DIFFICULTY;
    if(ND_IS(s,"high","low","score"))return ECC_SCORE;
    if(ND_IS(s,"healthy","sick","health"))return ECC_HEALTH;
    if(ND_IS(s,"good","bad","quality"))return ECC_QUALITY;
    if(ND_IS(s,"populous","population"))return ECC_POP;
    if(!strcmp(s,"short"))return ECC_LENGTH|ECC_HEIGHT;
    return 0;
}
static ECCAdj ecc_adjective(const NDWord*w,size_t n){
    if(n==2&&ND_IS(w[0].key,"more","less")){
        unsigned a=ecc_plain(w[1].key);
        if(ND_IS(w[1].key,"expensive","populous","difficult","powerful","distant","spacious","healthy"))
            return(ECCAdj){a,NULL,false};
    }
    if(n!=1)return(ECCAdj){0};
    const char*s=w[0].key;unsigned a=0;
    if(ND_IS(s,"older","younger"))a=ECC_AGE;
    else if(!strcmp(s,"taller"))a=ECC_HEIGHT;
    else if(!strcmp(s,"longer"))a=ECC_LENGTH;
    else if(!strcmp(s,"shorter"))a=ECC_HEIGHT|ECC_LENGTH;
    else if(ND_IS(s,"wider","narrower"))a=ECC_WIDTH;
    else if(ND_IS(s,"deeper","shallower"))a=ECC_DEPTH;
    else if(ND_IS(s,"heavier","lighter"))a=ECC_WEIGHT;
    else if(ND_IS(s,"faster","slower","quicker"))a=ECC_SPEED;
    else if(ND_IS(s,"larger","bigger","smaller"))a=ECC_SIZE;
    else if(ND_IS(s,"pricier","cheaper"))a=ECC_COST;
    else if(ND_IS(s,"farther","further","nearer"))a=ECC_DIST;
    else if(ND_IS(s,"warmer","cooler","hotter","colder"))a=ECC_TEMP;
    else if(ND_IS(s,"stronger","weaker"))a=ECC_POWER;
    else if(ND_IS(s,"richer","poorer"))a=ECC_RICH;
    else if(ND_IS(s,"later","earlier"))a=ECC_TIME;
    else if(ND_IS(s,"brighter","darker"))a=ECC_BRIGHT;
    else if(ND_IS(s,"louder","quieter"))a=ECC_VOLUME;
    else if(ND_IS(s,"harder","easier"))a=ECC_DIFFICULTY;
    else if(ND_IS(s,"higher","lower"))a=ECC_SCORE;
    else if(ND_IS(s,"healthier","sicker"))a=ECC_HEALTH;
    else if(ND_IS(s,"better","worse"))a=ECC_QUALITY;
    return(ECCAdj){a,s,false};
}
static int ecc_tense(const char*s){return ND_IS(s,"was","were")?1:ND_IS(s,"is","are","am")?2:0;}
static ECEntity ecc_prior_entity(const Knowledge*k,const char*b,const ECPrior*p,unsigned axis,int tense){
    NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(p->question)),w,EC_LIMIT);
    ECEntity e={0};
    /* A measurement question has exactly one syntactically identified
       target and matching dimension. No prior answer is required to
       identify the target; the new answer still needs source evidence. */
    if(n>=4&&!strcmp(w[0].key,"how")&&ecc_tense(w[2].key)==tense&&(ecc_plain(w[1].key)&axis))
        return ec_entity(k,b,ec_words_span(w,3,n),false);
    if(n>=5&&!strcmp(w[0].key,"what")&&ecc_tense(w[1].key)==tense&&
       ec_det(w[2].key)&&!strcmp(w[4].key,"of")&&(ecc_plain(w[3].key)&axis)&&n>5)
        return ec_entity(k,b,ec_words_span(w,5,n),false);
    if(n>=5&&axis==ECC_WEIGHT&&ND_IS(w[0].key,"how")&&ND_IS(w[1].key,"much")&&
       ec_do(w[2].key)&&!strcmp(w[n-1].key,"weigh")&&(!strcmp(w[2].key,"did")?1:2)==tense)
        return ec_entity(k,b,ec_words_span(w,3,n-1),false);
    /* A literally answered selection introduces a specific focus, but
       only when the prior question itself posed the comparison. */
    if(n>=5&&ND_IS(w[0].key,"which","who","what")&&p->accepted&&ec_accepted_entity(p,k,b,&e)){
        size_t v=ec_qaux(w,n);
        if(v<n&&ecc_tense(w[v].key)==tense)
            for(size_t m=1;m<=2&&v+m+3<n;m++){
                ECCAdj a=ecc_adjective(w+v+1,m);
                if(!(a.axis&axis))continue;
                size_t j=v+m+1;
                for(;j<n;j++)if(!strcmp(w[j].key,"or")){
                    size_t a0=v+m+1;
                    if(j>a0&&j+1<n&&(ec2_nominal_same(e.text,ec_words_span(w,a0,j))||
                       ec2_nominal_same(e.text,ec_words_span(w,j+1,n))))return e;
                }
            }
    }
    return(ECEntity){0};
}
typedef struct {size_t a,z,j,m;const char*aux;unsigned ref;bool delta;ECCAdj adj;} ECCQuery;
static ECCQuery ecc_query(const NDWord*w,size_t n){
    ECCQuery r={0};size_t a=0,z=n;
    if(n&&ND_IS(w[0].key,"and","but","also"))a++;
    if(n>a+1&&ND_IS(w[n-1].key,"too","also"))z--;
    if(z<=a+2)return r;
    unsigned ref=0;
    if(z>=a+5&&!strcmp(w[z-2].key,"than")&&(ref=ec_ref(w[z-1].key))!=0){
        if(ref>4)return r;
        z-=2;
    }
    if(ecc_tense(w[a].key)){
        for(size_t m=1;m<=2&&z>a+m+1;m++){
            ECCAdj c=ecc_adjective(w+z-m,m);if(!c.axis)continue;
            return(ECCQuery){a+1,z-m,z-m,m,w[a].key,ref,false,c};
        }
    }
    if(z>a+4&&!strcmp(w[a].key,"how")&&!strcmp(w[a+1].key,"much")){
        for(size_t m=1;m<=2&&z>a+3+m;m++){
            ECCAdj c=ecc_adjective(w+a+2,m);
            if(c.axis&&ecc_tense(w[a+2+m].key))return(ECCQuery){a+3+m,z,a+2,m,w[a+2+m].key,ref,true,c};
        }
    }
    return r;
}
bool reading_exp2_context_compare(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!ec_valid(k,b,i,q,out,p))return true;
    *p=false;NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT);
    ECCQuery r=ecc_query(w,n);if(!r.adj.axis||r.a>=r.z||!ec_np(k,w,r.a,r.z))return true;
    ECEntity now=ec_entity(k,b,ec_words_span(w,r.a,r.z),false);if(!now.valid)return true;
    ECPrior prior=ec_prior(i,b);if(prior.ambiguous)return true;
    int tense=ecc_tense(r.aux);
    unsigned match=0;ECEntity baseline={0};
    for(unsigned axis=1;axis&&axis<=ECC_POP;axis<<=1)if(r.adj.axis&axis){
        ECEntity candidate=ecc_prior_entity(k,b,&prior,axis,tense);
        if(candidate.valid){if(match)return true;baseline=candidate;match=axis;}
    }
    if(!baseline.valid||ec2_nominal_same(now.text,baseline.text)||(r.ref&&!ec2_compatible(baseline.type,r.ref)))return true;
    /* The lexical comparative "shorter" spans two independent axes.
       Height remains shorter; length is exactly the inverse of longer. */
    if(match==ECC_LENGTH&&r.adj.axis==(ECC_HEIGHT|ECC_LENGTH)){r.adj.cmp="longer";r.adj.invert=true;}
    ECEntity first=r.adj.invert?baseline:now,second=r.adj.invert?now:baseline;
    const char *aux=r.aux;
    if(tense==1)aux=first.type==EC_PLURAL?"were":"was";
    else aux=first.type==EC_PLURAL?"are":"is";
    ChatBuf expanded={0},proof={0};bool ok=true;
    if(r.delta)ok=cb_add(&expanded,"How much ")&&(r.adj.cmp?cb_add(&expanded,r.adj.cmp):ec2_append_span(&expanded,w,r.j,r.j+r.m))&&cb_add(&expanded," ");
    if(ok)ok=cb_add(&expanded,aux)&&cb_add(&expanded," ")&&ec_add_name(&expanded,first.text);
    if(ok&&!r.delta)ok=cb_add(&expanded," ")&&(r.adj.cmp?cb_add(&expanded,r.adj.cmp):ec2_append_span(&expanded,w,r.j,r.j+r.m));
    if(ok)ok=cb_add(&expanded," than ")&&ec_add_name(&expanded,second.text)&&cb_add(&expanded,"?")&&ec_proof_append(&proof,baseline.proof);
    if(ok&&prior.accepted&&!strstr(proof.s,prior.proof))ok=ec_proof_append(&proof,nd_text(prior.proof));
    if(ok)ok=ec_take_read(k,b,expanded.s,nd_text(proof.s),out,p);
    free(expanded.s);free(proof.s);return ok;
}
