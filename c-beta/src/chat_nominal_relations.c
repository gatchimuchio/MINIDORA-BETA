/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* 資料中の明示名詞関係を (所有者・関係・値) で保持する。
 * 同格、分類、関係の逆引き、名詞関係連鎖を同じ根拠契約に載せる。
 * 仮定・否定・時点付き状態を無条件の現行事実へ変換しない。 */
#define NR_T 128
#define NR_W 72
#define NR_F 1024
#define NR_DEPTH 5
typedef struct{const char*a,*z;char v[NR_W];bool cap;} NWord;
typedef struct{char*s,*sk,*r,*v,*vk,*p;bool neg,historical;} NFact;
typedef struct{NFact*v;size_t n,cap;bool overflow;} NGraph;
typedef struct{const NFact*f;char*value,*key;ChatBuf proof;} NResult;
static bool ne(const char*a,const char*b){return !strcmp(a,b);}
static bool nin(const char*s,const char*const*v){for(size_t i=0;v[i];i++)if(ne(s,v[i]))return true;return false;}
static bool nsuf(const char*a,const char*b){size_t n=strlen(a),m=strlen(b);return n>=m&&ne(a+n-m,b);}
static bool nnext(const char**pp,NWord*w){
    const char*p=*pp;while(*p&&!isalnum((unsigned char)*p)&&(unsigned char)*p<128)p++;
    if(!*p){*pp=p;return false;}
    memset(w,0,sizeof *w);w->a=p;w->cap=isupper((unsigned char)*p)!=0;size_t n=0;
    while(*p&&(isalnum((unsigned char)*p)||(unsigned char)*p>=128||((*p=='\''||*p=='-')&&isalnum((unsigned char)p[1])))){
        if(n+1<NR_W)w->v[n++]=(char)tolower((unsigned char)*p);
        p++;
    } w->z=p;*pp=p;return true;
}
static size_t ntok(const char*p,NWord*w,size_t cap){size_t n=0;while(n<cap&&nnext(&p,w+n))n++;return n;}
static bool ndet(const char*s){static const char*const a[]={"a","an","the","some","any","each","both","all",NULL};return nin(s,a);}
static bool npron(const char*s){static const char*const a[]={"he","she","it","they","we","i","you","his","her","their","its","this","that","him","them","who","which","what",NULL};return nin(s,a);}
static bool ncop(const char*s){static const char*const a[]={"is","am","are","was","were","be","been","being","became","becomes","become","remains","remained",NULL};return nin(s,a);}
static bool nprep(const char*s){static const char*const a[]={"in","at","on","of","from","to","with","by","for","near","under","over","between","after","before","as","about","during","through","without","beside","into",NULL};return nin(s,a);}
static bool nconj(const char*s){static const char*const a[]={"and","or","but","because","while","when","who","which","that","where","although","if",NULL};return nin(s,a);}
static bool nverb(const Knowledge*k,const NWord*w){
    if(ncop(w->v))return true;
    static const char*const list[]={"has","have","had","owns","own","owned","belongs","belong","belonged","lives","live","lived","works","work","worked","serves","serve","served","wrote","writes","write","written","authored","founded","founds","established","created","invented","designed","directed","painted","composed","built","leads","led","manages","managed","married","marries","born","named","called","known","located","died","died","drove","visited",NULL};
    if(w->cap||ndet(w->v)||nprep(w->v)||npron(w->v))return false;
    if(nin(w->v,list)||nsuf(w->v,"ed")||nsuf(w->v,"ing"))return true;
    return k&&k->lexicon&&lexical_verb_known(k,w->v,LX_BASE|LX_THIRD|LX_PAST|LX_PART|LX_ING);
}
static bool ngap(const NWord*a,const NWord*b,const char*p){for(const char*s=a->z;s<b->a;s++)if(strchr(p,*s))return true;return false;}
static char*nslice(const NWord*w,size_t a,size_t z){return a<z?chat_slice(w[a].a,(size_t)(w[z-1].z-w[a].a)):NULL;}
static char*nkey(const char*s){
    NWord w[NR_T];size_t n=ntok(s,w,NR_T),a=0;while(a<n&&ndet(w[a].v))a++;
    ChatBuf b={0};for(size_t i=a;i<n;i++)if((i>a&&!cb_add(&b," "))||!cb_add(&b,w[i].v)){free(b.s);return NULL;}
    return b.s;
}
static char*nrel(const char*word){
    char*k=nkey(word);if(!k)return NULL;
    /* Lexical role aliases with equivalent explicit relationship direction. */
    const char*canon=NULL;
    static const char*const groups[][9]={
        {"occupation","job","profession",NULL},
        {"name","designation","called",NULL},
        {"mother","mom","mum","mama","female parent",NULL},
        {"father","dad","papa","male parent",NULL},
        {"spouse","marital partner",NULL},
        {"author","writer",NULL},
        {"founder","establisher",NULL},
        {"owner","proprietor","possessor",NULL},
        {"leader","head",NULL},
        {"member",NULL},
        {"location","place","site","located",NULL},
        {"birthplace","place of birth","birth place",NULL},
        {"deathplace","place of death",NULL},
        {"color","colour",NULL},
        {"price","cost",NULL},
        {"height","tallness",NULL},
        {"weight",NULL},
        {"type","kind","class","category","sort",NULL},
        {"employer","place of employment",NULL},
        {"residence","home","place of residence",NULL}
    };
    for(size_t i=0;i<sizeof groups/sizeof *groups;i++)if(nin(k,groups[i]))canon=groups[i][0];
    if(canon){free(k);return chat_slice(canon,strlen(canon));}
    size_t n=strlen(k);if(n>3&&nsuf(k,"s")&&!nsuf(k,"ss")&&!nsuf(k,"is"))k[n-1]=0;
    return k;
}
static bool nknownrole(const char*s){
    static const char*const roles[]={"mother","father","parent","child","daughter","son","sister","brother","sibling","spouse","husband","wife","uncle","aunt","cousin","grandparent","grandmother","grandfather","grandchild","friend","colleague","neighbor","neighbour","teacher","student","pupil","mentor","coach","captain","manager","director","leader","president","prime minister","chief","owner","author","writer","artist","composer","inventor","designer","founder","creator","builder","producer","director","editor","capital","member","citizen","employee","employer","resident","partner","representative","occupation","name","title","color","height","width","size","weight","mass","price","cost","length","temperature","age","type","kind","location","birthplace","deathplace","residence","home","address","nationality","religion","language","material","population","species","breed","gender","status","role","purpose","function",NULL};
    return nin(s,roles);
}
static void nfree_graph(NGraph*g){for(size_t i=0;i<g->n;i++){NFact*f=g->v+i;free(f->s);free(f->sk);free(f->r);free(f->v);free(f->vk);free(f->p);}free(g->v);}
static bool nadd(NGraph*g,const char*s,const char*r,const char*v,const char*p,bool neg,bool historical){
    if(!s||!r||!v||!*s||!*r||!*v)return true;
    char*sk=nkey(s),*vk=nkey(v),*rk=nrel(r);
    if(!sk||!vk||!rk){free(sk);free(vk);free(rk);return true;}
    NWord w[NR_T];size_t sn=ntok(s,w,NR_T);
    if(!sn||npron(w[0].v)||ne(sk,vk)){free(sk);free(vk);free(rk);return true;}
    for(size_t i=0;i<g->n;i++){NFact*f=g->v+i;if(ne(f->sk,sk)&&ne(f->r,rk)&&ne(f->vk,vk)&&f->neg==neg&&f->historical==historical){free(sk);free(vk);free(rk);return true;}}
    if(g->n>=NR_F){g->overflow=true;free(sk);free(vk);free(rk);return true;}
    if(g->n==g->cap){size_t n=g->cap?g->cap*2:64;NFact*f=realloc(g->v,n*sizeof *f);if(!f){free(sk);free(vk);free(rk);return false;}g->v=f;g->cap=n;}
    NFact f={chat_slice(s,strlen(s)),sk,rk,chat_slice(v,strlen(v)),vk,chat_slice(p,strlen(p)),neg,historical};
    if(!f.s||!f.v||!f.p){free(f.s);free(sk);free(rk);free(f.v);free(vk);free(f.p);return false;}
    g->v[g->n++]=f;return true;
}
static bool nrelation_expr(const NWord*w,size_t a,size_t z,char**base,char**role,bool allow_unknown){
    while(a<z&&ndet(w[a].v))a++;
    if(a>=z)return true;
    /* X's relation; multi-token possessors and role phrases. */
    for(size_t j=z-1;j>a;j--){size_t i=j-1;if(nsuf(w[i].v,"'s")){
        char*r=nslice(w,i+1,z),*s=chat_slice(w[a].a,(size_t)(w[i].z-w[a].a)-2);
        if(!r||!s){free(r);free(s);return false;}
        char*k=nrel(r);free(r);
        if(k&&(allow_unknown||nknownrole(k))){*base=s;*role=k;return true;}
        free(k);free(s);
    }}
    for(size_t i=a+1;i+1<z;i++)if(ne(w[i].v,"of")){
        char*r=nslice(w,a,i),*s=nslice(w,i+1,z);if(!r||!s){free(r);free(s);return false;}
        char*k=nrel(r);free(r);if(k&&(allow_unknown||nknownrole(k))){*base=s;*role=k;return true;}
        free(k);free(s);
    }
    return true;
}
static bool nprofession(const Knowledge*k,const char*descriptor){
    NWord w[NR_T];size_t n=ntok(descriptor,w,NR_T);if(!n)return false;
    static const char*const a[]={"teacher","doctor","nurse","engineer","architect","carpenter","mechanic","lawyer","artist","musician","writer","journalist","farmer","gardener","actor","actress","scientist","researcher","professor","pilot","sailor","driver","plumber","cook","chef","baker","painter","dentist","physician","police officer","officer","tailor","merchant","carpenter","electrician","technician","clerk",NULL};
    if(nin(w[n-1].v,a))return true;
    if(k&&k->lexicon&&!w[n-1].cap){LexClassResult r=LEX_UNOBSERVED;if(lexicon_classify(k->lexicon,w[n-1].v,"occupation",&r,NULL)&&r==LEX_CONFIRMED)return true;}
    return false;
}
static bool nproper(const NWord*w,size_t a,size_t z){while(a<z&&ndet(w[a].v))a++;if(a>=z)return false;for(size_t i=a;i<z;i++)if(!w[i].cap&&!(ne(w[i].v,"of")||ne(w[i].v,"the")))return false;return true;}
static bool nstore_role(NGraph*g,const char*base,const char*role,const char*value,const char*p,bool neg,bool hist){
    bool ok=nadd(g,base,role,value,p,neg,hist);
    /* Only logically sound projections of explicitly named roles. */
    if(ok&&(ne(role,"mother")||ne(role,"father")))ok=nadd(g,base,"parent",value,p,neg,hist)&&nadd(g,value,"child",base,p,neg,hist);
    if(ok&&(ne(role,"son")||ne(role,"daughter")))ok=nadd(g,base,"child",value,p,neg,hist)&&nadd(g,value,"parent",base,p,neg,hist);
    if(ok&&(ne(role,"brother")||ne(role,"sister")))ok=nadd(g,base,"sibling",value,p,neg,hist)&&nadd(g,value,"sibling",base,p,neg,hist);
    if(ok&&(ne(role,"spouse")||ne(role,"friend")))ok=nadd(g,value,role,base,p,neg,hist);
    if(ok&&(ne(role,"wife")||ne(role,"husband")))ok=nadd(g,base,"spouse",value,p,neg,hist)&&nadd(g,value,"spouse",base,p,neg,hist);
    return ok;
}
static bool ncop_pair(const Knowledge*k,NGraph*g,const NWord*w,size_t a,size_t z,size_t b,size_t e,const char*p,bool neg,bool hist){
    if(a>=z||b>=e)return true;
    char*s=nslice(w,a,z),*v=nslice(w,b,e);if(!s||!v){free(s);free(v);return false;}
    char*base=NULL,*role=NULL;bool ok=nrelation_expr(w,a,z,&base,&role,true);
    if(ok&&base&&role){ok=nstore_role(g,base,role,v,p,neg,hist);goto done;}
    free(base);free(role);base=role=NULL;
    ok=ok&&nrelation_expr(w,b,e,&base,&role,false);
    if(ok&&base&&role){ok=nstore_role(g,base,role,s,p,neg,hist);goto done;}
    if(ok){
        /* Copular descriptions are useful as explicit attributes, but
         * not an unrestricted equivalence of two different individuals. */
        ok=nadd(g,s,"description",v,p,neg,hist);
        if(ok&&nproper(w,b,e))ok=nadd(g,s,"name",v,p,neg,hist);
        else if(ok&&(ndet(w[b].v)||e-b>1)){
            ok=nadd(g,s,"type",v,p,neg,hist);
            if(ok&&nprofession(k,v))ok=nadd(g,s,"occupation",v,p,neg,hist);
        }
    }
done:free(base);free(role);free(s);free(v);return ok;
}
static size_t nnom_end(const Knowledge*k,const NWord*w,size_t a,size_t n,bool allow_of){
    size_t i=a;for(;i<n&&i-a<30;i++){
        if(i>a&&(ngap(w+i-1,w+i,",;:()")||nconj(w[i].v)||ncop(w[i].v)))break;
        if(i>a&&nprep(w[i].v)&&!(allow_of&&(ne(w[i].v,"of")||ne(w[i].v,"for"))))break;
        if(i>a&&nverb(k,w+i)&&!w[i].cap&&nsuf(w[i].v,"ed")&&!ndet(w[i-1].v)&&!nknownrole(w[i].v))break;
    }return i;
}
static bool nneg(const char*s){return ne(s,"not")||ne(s,"never")||ne(s,"no")||nsuf(s,"n't");}
static bool nmodal(const char*s){static const char*const a[]={"might","may","could","would","perhaps","probably","if","unless","wanted","hoped","planned","supposed",NULL};return nin(s,a);}
static bool nhist(const NWord*w,size_t n){for(size_t i=0;i<n;i++)if(ne(w[i].v,"formerly")||ne(w[i].v,"previously")||ne(w[i].v,"ago")||(i&&ne(w[i-1].v,"in")&&strlen(w[i].v)==4&&isdigit((unsigned char)w[i].v[0])))return true;return false;}
static bool nsentence(const Knowledge*k,NGraph*g,const char*p){
    NWord w[NR_T];size_t n=ntok(p,w,NR_T);if(n<3)return true;
    bool neg=false,modal=false;for(size_t i=0;i<n;i++){if(nneg(w[i].v))neg=true;if(nmodal(w[i].v)&&!(w[i].cap&&ne(w[i].v,"may")))modal=true;}
    if(modal||npron(w[0].v)||nprep(w[0].v))return true;
    bool hist=nhist(w,n),ok=true;
    /* Explicit apposition: "Hana, a marine scientist, ..." and
     * "the director of the school, Hana, ..." */
    for(size_t i=1;i<n&&i<=12;i++)if(ngap(w+i-1,w+i,",(")){
        size_t e=i+1;while(e<n&&e-i<20&&!ngap(w+e-1,w+e,",)")&&!ncop(w[e].v)&&!nconj(w[e].v))e++;
        bool closed=e<n&&ngap(w+e-1,w+e,",)");
        if(closed&&(nproper(w,0,i)||nproper(w,i,e))){
            ok=ncop_pair(k,g,w,0,i,i,e,p,neg,hist);if(!ok)return false;
            if(nproper(w,i,e)&&!nproper(w,0,i)){ok=ncop_pair(k,g,w,i,e,0,i,p,neg,hist);if(!ok)return false;}
        }
        break;
    }
    size_t v=SIZE_MAX;for(size_t i=1;i<n&&i<32;i++)if(ncop(w[i].v)||nverb(k,w+i)){if((ndet(w[i-1].v)||nsuf(w[i-1].v,"'s")||nknownrole(w[i].v))&&!ncop(w[i].v))continue;v=i;break;}
    if(v==SIZE_MAX||v+1>=n)return true;
    for(size_t i=0;i<v;i++)if(nconj(w[i].v)||ngap(w+i,w+i+1,";:"))return true;
    size_t a=v+1;while(a<n&&(nneg(w[a].v)||ne(w[a].v,"formerly")||ne(w[a].v,"previously")))a++;
    if(a>=n)return true;
    char*s=nslice(w,0,v);if(!s)return false;
    if(ncop(w[v].v)){
        const char*r=NULL;size_t b=a;
        if(ne(w[a].v,"named")||ne(w[a].v,"called")){r="name";b++;}
        else if(ne(w[a].v,"known")&&a+1<n&&ne(w[a+1].v,"as")){r="name";b+=2;}
        else if(ne(w[a].v,"located")&&a+1<n&&nprep(w[a+1].v)){r="location";b+=2;}
        else if(ne(w[a].v,"born")&&a+1<n&&ne(w[a+1].v,"in")){r="birthplace";b+=2;}
        else if(ne(w[a].v,"married")&&a+1<n&&ne(w[a+1].v,"to")){r="spouse";b+=2;}
        else if(a+1<n&&ne(w[a+1].v,"by")){if(ne(w[a].v,"founded"))r="founder";else if(ne(w[a].v,"written"))r="author";else if(ne(w[a].v,"designed"))r="designer";else if(ne(w[a].v,"composed"))r="composer";if(r)b+=2;}
        if(r&&b<n){
            size_t e=nnom_end(k,w,b,n,false);char*val=nslice(w,b,e);
            bool naming=ne(r,"name"),direction=!w[b].cap&&(nprep(w[b].v)||ne(w[b].v,"home")||ne(w[b].v,"back")||ne(w[b].v,"inside")||ne(w[b].v,"out")||ne(w[b].v,"away"));
            if(val&&(!naming||!direction))ok=nstore_role(g,s,r,val,p,neg,hist);
            free(val);
        }else if(!r){
            size_t e=nnom_end(k,w,a,n,true);if(e>a)ok=ncop_pair(k,g,w,0,v,a,e,p,neg,hist);
        }
    }else{
        const char*r=NULL;bool inverse=false;size_t b=a;
        const char*verb=w[v].v;
        if(ne(verb,"owns")||ne(verb,"owned")||ne(verb,"own")){r="owner";inverse=true;}
        else if(ne(verb,"has")||ne(verb,"had")||ne(verb,"have")){r="possession";}
        else if((ne(verb,"belongs")||ne(verb,"belong")||ne(verb,"belonged"))&&ne(w[a].v,"to")){r="belongs to";b++;}
        else if((ne(verb,"lives")||ne(verb,"live")||ne(verb,"lived"))&&nprep(w[a].v)){r="residence";b++;}
        else if((ne(verb,"works")||ne(verb,"work")||ne(verb,"worked"))&&ne(w[a].v,"for")){r="employer";b++;}
        else if((ne(verb,"works")||ne(verb,"work")||ne(verb,"worked"))&&ne(w[a].v,"as")){r="occupation";b++;}
        else if(ne(verb,"writes")||ne(verb,"wrote")||ne(verb,"write")||ne(verb,"authored")){r="author";inverse=true;}
        else if(ne(verb,"founded")||ne(verb,"founds")||ne(verb,"established")){r="founder";inverse=true;}
        else if(ne(verb,"invented")||ne(verb,"invents")){r="inventor";inverse=true;}
        else if(ne(verb,"designed")||ne(verb,"designs")){r="designer";inverse=true;}
        else if(ne(verb,"composed")||ne(verb,"composes")){r="composer";inverse=true;}
        else if(ne(verb,"directed")||ne(verb,"directs")){r="director";inverse=true;}
        else if(ne(verb,"married")||ne(verb,"marries")){r="spouse";}
        else if(ne(verb,"named")&&nproper(w,a,n)){r="name";}
        if(r&&b<n){size_t e=nnom_end(k,w,b,n,true);char*val=nslice(w,b,e);if(val)ok=inverse?nstore_role(g,val,r,s,p,neg,hist):nstore_role(g,s,r,val,p,neg,hist);free(val);}
    }
    free(s);return ok;
}
static bool ngraph(const Knowledge*k,const char*body,NGraph*g){
    const char*a=body;for(const char*p=body;;p++)if(!*p||*p=='.'||*p=='!'||*p=='?'||*p=='\n'||*p==';'){
        if(*p=='.'&&p>a&&isdigit((unsigned char)p[-1])&&isdigit((unsigned char)p[1]))continue;
        if(p>a&&*p!='?'&&p-a<=4096){char*s=chat_slice(a,(size_t)(p-a)+(*p?1:0));if(!s)return false;bool ok=nsentence(k,g,s);free(s);if(!ok)return false;}
        if(!*p)break;
        a=p+1;
    }return true;
}
static void nresult_free(NResult*r){free(r->value);free(r->key);free(r->proof.s);memset(r,0,sizeof *r);}
static bool nproof(ChatBuf*p,const char*s){return (p->s&&strstr(p->s,s))||((!p->s||cb_add(p,"\n"))&&cb_add(p,s));}
static bool nlookup(const NGraph*g,const char*s,const char*relation,bool inv,bool present,NResult*out){
    char*key=nkey(s),*r=nrel(relation);if(!key||!r){free(key);free(r);return true;}
    const NFact*found=NULL;bool contested=false;
    for(size_t i=0;i<g->n;i++){
        const NFact*f=g->v+i;if(f->neg||(present&&f->historical)||!ne(f->r,r)||!ne(inv?f->vk:f->sk,key))continue;
        const char*val=inv?f->sk:f->vk;
        if(found&&!ne(val,inv?found->sk:found->vk))contested=true;else found=f;
    }
    if(found)for(size_t i=0;i<g->n;i++){
        const NFact*f=g->v+i;if(f->neg&&ne(f->r,r)&&ne(f->sk,found->sk)&&ne(f->vk,found->vk))contested=true;
    }
    bool ok=true;
    if(found&&!contested){const char*v=inv?found->s:found->v;out->value=chat_slice(v,strlen(v));out->key=nkey(v);out->f=found;ok=out->value&&out->key&&nproof(&out->proof,found->p);}
    free(key);free(r);return ok;
}
/* An expression may itself be a known entity or a bounded sequence of
 * role-of relations. Inner relation's accepted candidate supplies the
 * outer subject, while all proof coordinates are retained. */
static bool nresolve(const NGraph*g,const char*expression,bool present,unsigned depth,NResult*out){
    if(depth>NR_DEPTH)return true;
    NWord w[NR_T];size_t n=ntok(expression,w,NR_T);char*base=NULL,*r=NULL;
    if(!nrelation_expr(w,0,n,&base,&r,true))return false;
    if(!base||!r){free(base);free(r);out->value=chat_slice(expression,strlen(expression));out->key=nkey(expression);return out->value&&out->key;}
    NResult inner={0};bool ok=nresolve(g,base,present,depth+1,&inner);
    if(ok&&inner.value)ok=nlookup(g,inner.value,r,false,present,out);
    if(ok&&out->value&&inner.proof.s)ok=nproof(&out->proof,inner.proof.s);
    nresult_free(&inner);free(base);free(r);return ok;
}
static bool nemit(Evidence*e,NResult*r){return !r->value||!r->proof.s||evidence_add(e,r->value,"提示資料の名詞関係と意味連鎖",r->proof.s,"reading-nominal-relations-v1");}
static bool nquery_lookup(const NGraph*g,const char*s,const char*r,bool inv,bool present,Evidence*e){
    NResult inner={0},out={0};bool ok=nresolve(g,s,present,0,&inner);
    if(ok&&inner.value)ok=nlookup(g,inner.value,r,inv,present,&out);
    if(ok&&out.value&&inner.proof.s)ok=nproof(&out.proof,inner.proof.s);
    if(ok)ok=nemit(e,&out);
    nresult_free(&inner);nresult_free(&out);return ok;
}
static bool nquestion(const NGraph*g,const NWord*w,size_t n,Evidence*e){
    if(n<3)return true;
    const char*wh=w[0].v;bool whose=ne(wh,"whose"),who=ne(wh,"who"),what=ne(wh,"what"),where=ne(wh,"where"),which=ne(wh,"which");
    if(!(whose||who||what||where||which))return true;
    for(size_t i=0;i<n;i++)if(nneg(w[i].v)||nmodal(w[i].v)||ne(w[i].v,"and")||ne(w[i].v,"or"))return true;
    size_t aux=1;
    if(which||what||whose)while(aux<n&&!ncop(w[aux].v)&&!ne(w[aux].v,"did")&&!ne(w[aux].v,"does")&&!ne(w[aux].v,"do")&&aux<7)aux++;
    if(aux>=n)return true;
    bool present=ne(w[aux].v,"is")||ne(w[aux].v,"are")||ne(w[aux].v,"does")||ne(w[aux].v,"do");
    if(whose&&aux>1&&ncop(w[aux].v)&&aux+1<n){
        char*r=nslice(w,1,aux),*s=nslice(w,aux+1,n);bool ok=r&&s&&nquery_lookup(g,s,r,true,present,e);free(r);free(s);return ok;
    }
    /* Copular nominal inquiries: "who is the author of X", "what is X's
     * role", including nested relation-of expressions. */
    if(ncop(w[aux].v)&&aux+1<n){
        const char*role=NULL;size_t end=n;
        if(n>aux+2){
            if(ne(w[n-1].v,"called")||ne(w[n-1].v,"named")){role="name";end=n-1;}
            else if(where&&ne(w[n-1].v,"born")){role="birthplace";end=n-1;}
            else if(where&&ne(w[n-1].v,"located")){role="location";end=n-1;}
            else if(n>aux+3&&ne(w[n-1].v,"by")){
                if(ne(w[n-2].v,"founded"))role="founder";
                else if(ne(w[n-2].v,"written"))role="author";
                else if(ne(w[n-2].v,"designed"))role="designer";
                else if(ne(w[n-2].v,"composed"))role="composer";
                if(role)end=n-2;
            }
        }
        if(role){char*s=nslice(w,aux+1,end);bool ok=s&&nquery_lookup(g,s,role,false,present,e);free(s);return ok;}
        char*s=nslice(w,aux+1,n);if(!s)return false;
        NResult result={0};bool ok=nresolve(g,s,present,0,&result);
        if(ok&&result.proof.s)ok=nemit(e,&result);
        if(ok&&!e->n&&result.value&&!result.proof.s){
            if(where)ok=nquery_lookup(g,s,"location",false,present,e);
            else if(aux==1)ok=nquery_lookup(g,s,"description",false,present,e);
        }
        nresult_free(&result);free(s);return ok;
    }
    /* Subject or object question via explicit lexical relation verbs. */
    size_t v=1;
    if(aux<n&&(ne(w[aux].v,"did")||ne(w[aux].v,"does")||ne(w[aux].v,"do")))v=aux+1;
    bool explicit_subject=v>1;
    if(explicit_subject){while(v<n&&!(ne(w[v].v,"own")||ne(w[v].v,"have")||ne(w[v].v,"belong")||ne(w[v].v,"live")||ne(w[v].v,"work")||ne(w[v].v,"write")||ne(w[v].v,"found")||ne(w[v].v,"invent")||ne(w[v].v,"design")||ne(w[v].v,"compose")||ne(w[v].v,"marry")))v++;}
    if(v>=n)return true;
    const char*verb=w[v].v,*r=NULL;bool inverse=false;
    if(ne(verb,"owns")||ne(verb,"owned")||ne(verb,"own")){r="owner";inverse=explicit_subject;}
    else if(ne(verb,"has")||ne(verb,"had")||ne(verb,"have")){r="possession";inverse=!explicit_subject;}
    else if(ne(verb,"belongs")||ne(verb,"belong")||ne(verb,"belonged")){r="belongs to";inverse=!explicit_subject;}
    else if(ne(verb,"lives")||ne(verb,"live")||ne(verb,"lived")){r="residence";inverse=!explicit_subject;}
    else if(ne(verb,"work")||ne(verb,"works")||ne(verb,"worked")){if(n>v+1&&ne(w[n-1].v,"for"))r="employer";else if(n>v+1&&ne(w[n-1].v,"as"))r="occupation";inverse=!explicit_subject;}
    else if(ne(verb,"writes")||ne(verb,"wrote")||ne(verb,"write")){r="author";inverse=explicit_subject;}
    else if(ne(verb,"founded")||ne(verb,"found")){r="founder";inverse=explicit_subject;}
    else if(ne(verb,"invented")||ne(verb,"invent")){r="inventor";inverse=explicit_subject;}
    else if(ne(verb,"designed")||ne(verb,"design")){r="designer";inverse=explicit_subject;}
    else if(ne(verb,"composed")||ne(verb,"compose")){r="composer";inverse=explicit_subject;}
    else if(ne(verb,"married")||ne(verb,"marry")){r="spouse";}
    if(!r)return true;
    size_t a=explicit_subject?aux+1:v+1,z=explicit_subject?v:n;
    while(a<z&&nprep(w[a].v))a++;
    if(a>=z)return true;
    char*s=nslice(w,a,z);if(!s)return false;
    bool ok=nquery_lookup(g,s,r,inverse,present,e);free(s);return ok;
}
bool reading_nominal_relations(const Knowledge*k,const char*body,const char*question,Evidence*e){
    if(!body||!question||!e||!chat_is_english(question))return true;
    NWord w[NR_T];size_t n=ntok(question,w,NR_T);
    if(n<3||!(ne(w[0].v,"who")||ne(w[0].v,"what")||ne(w[0].v,"where")||ne(w[0].v,"which")||ne(w[0].v,"whose")))return true;
    NGraph g={0};if(!ngraph(k,body,&g)){nfree_graph(&g);return false;}
    bool ok=!g.overflow?nquestion(&g,w,n,e):true;nfree_graph(&g);return ok;
}
