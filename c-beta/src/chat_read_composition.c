/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include "chat_hds_meaning.h"
bool hm_list_role_members(const Knowledge*,const char*,bool,char**,size_t,size_t*);
/* 証拠提供器: 明示された複数条件に対する主体集合の積集合、および
 * 並列対象の属性集合上の共通要素・対応差分。原文根拠を維持し、
 * 候補を確定する判断・履歴更新は既存コアに委ねる。 */
bool reading_broad_extract(const Knowledge*,const char*,const char*,Evidence*);
#define CX_TOKEN 96
#define CX_WORD 64
#define CX_CAP 80
#define CX_COND 6
typedef struct{const char*a,*z;char v[CX_WORD],r[CX_WORD];bool cap;} CWord;
typedef struct{char*value,*key,*proof;} CItem;
typedef struct{CItem v[CX_CAP];size_t n;bool overflow;} CSet;
typedef struct{char *text;CWord w[CX_TOKEN];size_t n,verb,subject_end;} CFact;
typedef struct{CFact*f;size_t n,cap;} CDoc;
static bool ce(const char*a,const char*b){return !strcmp(a,b);}
static bool cin(const char*s,const char*const*a){for(size_t i=0;a[i];i++)if(ce(s,a[i]))return true;return false;}
static bool csuf(const char*a,const char*b){size_t n=strlen(a),m=strlen(b);return n>=m&&ce(a+n-m,b);}
static void croot(const char*w,char*r){
    static const char*const pairs[][2]={{"is","be"},{"are","be"},{"was","be"},{"were","be"},{"am","be"},{"been","be"},{"being","be"},{"did","do"},{"does","do"},{"had","have"},{"has","have"},{"bought","buy"},{"sold","sell"},{"brought","bring"},{"went","go"},{"gone","go"},{"came","come"},{"made","make"},{"gave","give"},{"given","give"},{"saw","see"},{"seen","see"},{"found","find"},{"wrote","write"},{"written","write"},{"read","read"},{"spoke","speak"},{"spoken","speak"},{"ate","eat"},{"drank","drink"},{"drove","drive"},{"drove","drive"},{"ran","run"},{"took","take"},{"taken","take"},{"built","build"},{"worked","work"},{"lives","live"},{"lived","live"},{"held","hold"},{"kept","keep"},{"met","meet"},{"won","win"},{"left","leave"},{"felt","feel"},{"known","know"},{"knew","know"},{"thought","think"},{"children","child"},{"men","man"},{"women","woman"},{"people","person"}};
    strcpy(r,w);for(size_t i=0;i<sizeof pairs/sizeof *pairs;i++)if(ce(w,pairs[i][0])){strcpy(r,pairs[i][1]);return;}
    size_t n=strlen(r);if(n>4&&csuf(r,"ies")){r[n-3]='y';r[n-2]=0;}
    else if(n>5&&csuf(r,"ing")){r[n-3]=0;}
    else if(n>4&&csuf(r,"ed")){r[n-2]=0;}
    else if(n>3&&csuf(r,"s")&&!csuf(r,"ss"))r[n-1]=0;
}
static bool cnext(const char**pp,CWord*w){
    const char*p=*pp;while(*p&&!isalnum((unsigned char)*p)&&((unsigned char)*p<128))p++;
    if(!*p){*pp=p;return false;}
    memset(w,0,sizeof *w);w->a=p;w->cap=isupper((unsigned char)*p)!=0;
    size_t n=0;while(*p&&(isalnum((unsigned char)*p)||(unsigned char)*p>=128||((*p=='-'||*p=='\'')&&isalnum((unsigned char)p[1])))){if(n+1<CX_WORD)w->v[n++]=(char)tolower((unsigned char)*p);p++;}
    w->z=p;*pp=p;croot(w->v,w->r);return true;
}
static size_t ctokens(const char*p,CWord*w,size_t cap){size_t n=0;while(n<cap&&cnext(&p,w+n))n++;return n;}
static bool cdet(const char*s){static const char*const a[]={"a","an","the","both","all","each","some","any",NULL};return cin(s,a);}
static bool cpron(const char*s){static const char*const a[]={"he","she","it","they","we","i","you","him","her","them","his","their","its","this","that","who","which",NULL};return cin(s,a);}
static bool caux(const char*s){return ce(s,"be")||ce(s,"do")||ce(s,"have");}
static bool cprep(const char*s){static const char*const a[]={"in","on","at","to","from","by","with","of","for","under","over","beside","near","into","through","after","before","between","about",NULL};return cin(s,a);}
static bool cskip(const char*s){return cdet(s)||ce(s,"both")||ce(s,"also")||ce(s,"and")||ce(s,"as")||ce(s,"well")||ce(s,"really");}
static bool cblocked(const CWord*w,size_t n){
    static const char*const a[]={"not","never","no","might","may","could","would","if","unless","perhaps","probably","wanted","wants","planned","intended","hoped","or",NULL};
    for(size_t i=0;i<n;i++)if(cin(w[i].v,a)||csuf(w[i].v,"n't"))return true;
    return false;
}
static bool cmatch(const CWord*a,const CWord*b){
    if(ce(a->v,b->v)||ce(a->r,b->r))return true;
    size_t n=strlen(a->r),m=strlen(b->r);return n>=3&&m>=3&&((n==m+1&&a->r[n-1]=='e'&&!strncmp(a->r,b->r,m))||(m==n+1&&b->r[m-1]=='e'&&!strncmp(a->r,b->r,n)));
}
static bool cverb(const Knowledge*k,const CWord*w){
    if(caux(w->r))return true;
    static const char*const a[]={"own","live","work","like","love","prefer","enjoy","play","carry","buy","sell","read","write","run","walk","swim","dance","sing","teach","learn","study","build","make","collect","travel","visit","grow","drive","repair","paint","wear","contain","include","belong","share","join","serve","eat","drink","give","take","bring","produce","create","design","use","cook","bake","speak","meet","find","keep","hold","open","close","turn","stand","sit","start","finish","end","win","lose",NULL};
    if(w->cap||cdet(w->v)||cprep(w->v)||cpron(w->v))return false;
    if(cin(w->r,a)||cin(w->v,a)||csuf(w->v,"ed")||csuf(w->v,"ing"))return true;
    return k&&k->lexicon&&lexical_verb_known(k,w->v,LX_BASE|LX_THIRD|LX_PAST|LX_PART|LX_ING);
}
static char*cslice(const CWord*w,size_t a,size_t z){return a<z?chat_slice(w[a].a,(size_t)(w[z-1].z-w[a].a)):NULL;}
static char*ckey(const char*s){
    CWord w[CX_TOKEN];size_t n=ctokens(s,w,CX_TOKEN),a=0;while(a<n&&cdet(w[a].v))a++;
    ChatBuf b={0};for(size_t i=a;i<n;i++)if((i>a&&!cb_add(&b," "))||!cb_add(&b,w[i].v)){free(b.s);return NULL;}
    return b.s;
}
static void cfree_set(CSet*s){for(size_t i=0;i<s->n;i++){free(s->v[i].value);free(s->v[i].key);free(s->v[i].proof);}memset(s,0,sizeof *s);}
static bool cadd(CSet*s,const char*v,const char*p){
    char*key=ckey(v);if(!key)return true;for(size_t i=0;i<s->n;i++)if(ce(s->v[i].key,key)){free(key);return true;}
    if(s->n>=CX_CAP){s->overflow=true;free(key);return true;}
    CItem x={chat_slice(v,strlen(v)),key,chat_slice(p,strlen(p))};if(!x.value||!x.proof){free(x.value);free(key);free(x.proof);return false;}s->v[s->n++]=x;return true;
}
static const CItem*cfind(const CSet*s,const char*key){for(size_t i=0;i<s->n;i++)if(ce(s->v[i].key,key))return s->v+i;return NULL;}
static void cfree_doc(CDoc*d){for(size_t i=0;i<d->n;i++)free(d->f[i].text);free(d->f);}
static bool cfadd(const Knowledge*k,CDoc*d,const char*a,const char*z){
    while(a<z&&isspace((unsigned char)*a))a++;
    if(z<=a||z-a>4096)return true;
    if(d->n>=768)return true;
    if(d->n==d->cap){size_t n=d->cap?d->cap*2:32;CFact*f=realloc(d->f,n*sizeof *f);if(!f)return false;d->f=f;d->cap=n;}
    CFact f={0};f.text=chat_slice(a,(size_t)(z-a));if(!f.text)return false;
    f.n=ctokens(f.text,f.w,CX_TOKEN);f.verb=f.subject_end=SIZE_MAX;
    /* Only a bounded explicit subject. A pronoun or relative clause is not
     * independently identifying and cannot create a cross-sentence join. */
    size_t st=0;while(st<f.n&&cdet(f.w[st].v))st++;
    if(st<f.n&&!cpron(f.w[st].v)&&!cprep(f.w[st].v)){
        for(size_t i=st+1;i<f.n&&i<=st+10;i++)if(cverb(k,f.w+i)){f.verb=f.subject_end=i;break;}
    }
    if(f.n)d->f[d->n++]=f;else free(f.text);
    return true;
}
static bool cdoc(const Knowledge*k,const char*s,CDoc*d){
    const char*a=s;for(const char*p=s;;p++){if(!*p||*p=='.'||*p=='!'||*p=='?'||*p==';'||*p=='\n'){
        if(*p!='?'&&!(p>a&&*p=='.'&&isdigit((unsigned char)p[-1])&&isdigit((unsigned char)p[1]))){if(!cfadd(k,d,a,*p?p+1:p))return false;a=p+1;}else if(*p=='?')a=p+1;
        if(!*p)break;
    }}return true;
}
static bool csubject(const CFact*f,char**s){
    if(f->subject_end==SIZE_MAX)return true;
    for(size_t j=0;j<f->subject_end;j++)if(ce(f->w[j].v,"and")||ce(f->w[j].v,"or")||cprep(f->w[j].v)||cpron(f->w[j].v))return true;
    *s=cslice(f->w,0,f->subject_end);return *s!=NULL;
}
static size_t cscope_end(const Knowledge*k,const CFact*f){
    if(f->verb==SIZE_MAX)return f->n;
    for(size_t i=f->verb+1;i+1<f->n;i++){
        bool boundary=ce(f->w[i].v,"and")||ce(f->w[i].v,"but")||ce(f->w[i].v,"while")||ce(f->w[i].v,"then");
        for(const char*p=f->w[i-1].z;p<f->w[i].a;p++)if(*p==',')boundary=true;
        if(!boundary)continue;
        size_t a=ce(f->w[i].v,"and")||ce(f->w[i].v,"but")||ce(f->w[i].v,"while")||ce(f->w[i].v,"then")?i+1:i;
        if(a>=f->n||(!f->w[a].cap&&!cdet(f->w[a].v)&&!cpron(f->w[a].v)))continue;
        for(size_t j=a+1;j<f->n&&j<=a+5;j++)if(cverb(k,f->w+j))return i;
    }
    return f->n;
}
static bool cindefinite(const char*s){CWord w[2];size_t n=ctokens(s,w,2);return n&&(ce(w[0].v,"a")||ce(w[0].v,"an")||ce(w[0].v,"some"));}
static bool cordered(const CWord*need,size_t nn,const CWord*have,size_t hn){
    size_t j=0;for(size_t i=0;i<nn;i++){
        if(cskip(need[i].v))continue;
        bool found=false;for(;j<hn;j++)if(cmatch(need+i,have+j)){found=true;j++;break;}
        if(!found)return false;
    }return true;
}
static bool cclass(const Knowledge*k,const char*actor,const char*category){
    if(!category||!*category||ce(category,"person")||ce(category,"people")||ce(category,"thing")||ce(category,"individual"))return true;
    CWord a[CX_TOKEN],b[CX_TOKEN];size_t an=ctokens(actor,a,CX_TOKEN),bn=ctokens(category,b,CX_TOKEN);
    if(!an||!bn)return false;
    if(cmatch(a+an-1,b+bn-1))return true;
    if(k&&k->lexicon&&!a[an-1].cap){LexClassResult r=LEX_UNOBSERVED;if(lexicon_classify(k->lexicon,a[an-1].r,b[bn-1].r,&r,NULL)&&r==LEX_CONFIRMED)return true;}
    return false;
}
/* Collect multiple independently witnessed candidates for a predicate.
 * Existing extraction handles typed roles; the explicit subject/predicate
 * projection supplies the copular/coordinate case without answer guessing. */
static bool cnegative_on(const CWord*w,size_t n){for(size_t i=0;i<n;i++)if(ce(w[i].v,"not")||ce(w[i].v,"never")||ce(w[i].v,"no")||csuf(w[i].v,"n't"))return true;return false;}
static bool cconflict(const Knowledge*k,const CDoc*d,const CWord*need,size_t nn,const char*key){
    for(size_t i=0;i<d->n;i++){
        const CFact*f=d->f+i;if(f->verb==SIZE_MAX||!cnegative_on(f->w,f->n))continue;
        char*n=NULL;if(!csubject(f,&n))return true;
        char*a=n?ckey(n):NULL;bool same=a&&ce(a,key);free(a);free(n);
        if(same&&cordered(need,nn,f->w+f->verb,cscope_end(k,f)-f->verb))return true;
    }return false;
}
static bool ccollect_subject(const Knowledge*k,const CDoc*d,const char*query,const char*condition,const char*category,CSet*s){
    CWord need[CX_TOKEN];size_t nn=ctokens(condition,need,CX_TOKEN);
    if(!nn)return true;
    for(size_t i=0;i<d->n;i++){
        const CFact*f=d->f+i;if(cblocked(f->w,f->n))continue;
        bool ok=true;Evidence ev={0};
        if(!reading_broad_extract(k,f->text,query,&ev)){evidence_free(&ev);return false;}
        for(size_t j=0;j<ev.n;j++)if(cclass(k,ev.e[j].value,category)){
            CWord v[CX_TOKEN];size_t vn=ctokens(ev.e[j].value,v,CX_TOKEN);
            if(vn&&!cpron(v[0].v)&&cordered(need,nn,f->w,f->n))ok=ok&&cadd(s,ev.e[j].value,f->text);
        }
        evidence_free(&ev);
        if(f->verb!=SIZE_MAX&&cordered(need,nn,f->w+f->verb,cscope_end(k,f)-f->verb)){
            char*actor=NULL;if(!csubject(f,&actor))return false;
            if(actor&&cclass(k,actor,category))ok=ok&&cadd(s,actor,f->text);
            free(actor);
        }
        if(!ok)return false;
    }
    for(size_t i=0;i<s->n;){
        if(cconflict(k,d,need,nn,s->v[i].key)){
            free(s->v[i].key);free(s->v[i].value);free(s->v[i].proof);s->v[i]=s->v[--s->n];
        }else i++;
    }
    return true;
}
static bool cappend_proof(ChatBuf*p,const char*s){if(p->s&&strstr(p->s,s))return true;return (!p->s||cb_add(p,"\n"))&&cb_add(p,s);}
static bool cresult(Evidence*e,const char*v,const char*p){return evidence_add(e,v,"提示資料の複数意味条件の照合",p,"reading-composition-v1");}
static bool cquery(const char*prefix,const char*cond,ChatBuf*b){return cb_add(b,prefix)&&cb_add(b," ")&&cb_add(b,cond)&&cb_add(b,"?");}
/* Recover repeated finite relation for coordinated complements ("who owns
 * a car and a boat") or copular attributes ("who is tall and kind"). */
static bool cinherit(const Knowledge*k,const char*first,const char*part,ChatBuf*b){
    CWord p[CX_TOKEN],w[CX_TOKEN];size_t pn=ctokens(part,p,CX_TOKEN),wn=ctokens(first,w,CX_TOKEN);
    if(!pn||!wn)return false;
    if(cverb(k,p)||caux(p[0].r))return cb_add(b,part);
    if(cverb(k,w)||caux(w[0].r))return cb_addn(b,w[0].a,(size_t)(w[0].z-w[0].a))&&cb_add(b," ")&&cb_add(b,part);
    return false;
}
static bool hcx_collect_subject(const Knowledge*,const HmGraph*,const char*,CSet*);
static bool cintersection(const Knowledge*k,const CDoc*d,const HmGraph*g,const CWord*w,size_t n,Evidence*e){
    if(n<4||(!ce(w[0].v,"who")&&!ce(w[0].v,"which")&&!ce(w[0].v,"what")))return true;
    size_t start=1;char*category=NULL;
    if(ce(w[0].v,"which")){
        start=2;while(start<n&&!cverb(k,w+start)&&start<4)start++;
        if(start>=n||!cverb(k,w+start))return true;
        category=cslice(w,1,start);if(!category)return false;
    }else if(!cverb(k,w+start))return true;
    if(ce(w[start].r,"do")){free(category);return true;}
    size_t bounds[CX_COND+1]={start};size_t nc=1;
    for(size_t j=start+1;j<n;j++)if(ce(w[j].v,"and")){
        if(nc<CX_COND)bounds[nc++]=j+1;
        else if(g){free(category);return true;} /* never truncate a requested conjunction */
    }
    if(nc<2){free(category);return true;}bounds[nc]=n+1;
    char*prefix=cslice(w,0,start);if(!prefix){free(category);return false;}
    CSet sets[CX_COND]={0};char*first=NULL;bool ok=true;
    for(size_t j=0;j<nc&&ok;j++){
        size_t a=bounds[j],z=bounds[j+1]-1;
        while(a<z&&(ce(w[a].v,"both")||ce(w[a].v,"also")))a++;
        if(a>=z){ok=true;goto done;}
        char*part=cslice(w,a,z);if(!part){ok=false;break;}
        ChatBuf cond={0},q={0};
        if(j==0){
            first=chat_slice(part,strlen(part));ok=first&&cb_add(&cond,part);
            /* Two transitive verbs may share the final direct object:
             * "Who wrote and directed the film?" requires that film for
             * both relations, not an unrelated work for the first verb. */
            static const char*const transitive[]={"write","direct","buy","sell","build","repair","design","create","produce","paint","open","close","own","carry","invent","make",NULL};
            if(ok&&z-a==1&&cin(w[a].r,transitive)&&nc==2){
                size_t x=bounds[1];while(x<n&&(ce(w[x].v,"both")||ce(w[x].v,"also")))x++;
                if(x+1<n&&cverb(k,w+x)&&!cprep(w[x+1].v)){
                    char*obj=cslice(w,x+1,n);ok=obj&&cb_add(&cond," ")&&cb_add(&cond,obj);free(obj);
                }
            }
        }else ok=cinherit(k,first,part,&cond);
        free(part);if(!ok){free(cond.s);break;}
        ok=cquery(prefix,cond.s,&q)&&(g?hcx_collect_subject(k,g,q.s,sets+j):ccollect_subject(k,d,q.s,cond.s,category,sets+j));
        free(cond.s);free(q.s);
        if(!sets[j].n||sets[j].overflow)goto done;
    }
    if(ok){const CItem*best=NULL;ChatBuf proof={0};size_t count=0;
        for(size_t i=0;i<sets[0].n;i++){
            const CItem*a=sets[0].v+i;bool all=true;
            for(size_t j=1;j<nc;j++){const CItem*b=cfind(sets+j,a->key);if(!b)all=false;else if(cindefinite(a->value)&&cindefinite(b->value)&&!ce(a->proof,b->proof))all=false;}
            if(all){best=a;count++;}
        }
        if(count==1&&best){ok=cappend_proof(&proof,best->proof);for(size_t j=1;j<nc&&ok;j++)ok=cappend_proof(&proof,cfind(sets+j,best->key)->proof);if(ok)ok=cresult(e,best->value,proof.s);}
        free(proof.s);
    }
done:free(first);free(prefix);free(category);for(size_t j=0;j<nc;j++)cfree_set(sets+j);return ok;
}
static bool cvalue_parts(CSet*s,const char*value,const char*proof){
    CWord w[CX_TOKEN];size_t n=ctokens(value,w,CX_TOKEN),a=0;bool split=false;
    for(size_t i=1;i+1<n;i++)if(ce(w[i].v,"and"))split=true;
    if(!split)return cadd(s,value,proof);
    for(size_t i=1;i<=n;i++)if(i==n||ce(w[i].v,"and")){
        if(i<=a)return true;
        char*v=cslice(w,a,i);bool ok=v&&cadd(s,v,proof);free(v);if(!ok)return false;a=i+1;
    }
    return true;
}
static bool cvalues(const Knowledge*k,const CDoc*d,const char*q,const char*actor,CSet*s){
    for(size_t i=0;i<d->n;i++){
        const CFact*f=d->f+i;if(cblocked(f->w,f->n))continue;
        char*name=NULL;if(!csubject(f,&name))return false;
        char*a=name?ckey(name):NULL,*b=ckey(actor);
        bool match=a&&b&&ce(a,b);free(a);free(b);free(name);
        if(!match)continue;
        Evidence ev={0};if(!reading_broad_extract(k,f->text,q,&ev)){evidence_free(&ev);return false;}
        bool ok=true;for(size_t j=0;j<ev.n;j++)ok=ok&&cvalue_parts(s,ev.e[j].value,f->text);
        evidence_free(&ev);if(!ok)return false;
    }return true;
}
static bool cadd_attr(CSet*s,const char*v,const char*proof,const char*relation){
    char*key=ckey(v);if(!key)return true;ChatBuf b={0};bool ok=cb_add(&b,relation)&&cb_add(&b,":")&&cb_add(&b,key);free(key);if(!ok){free(b.s);return false;}
    for(size_t i=0;i<s->n;i++)if(ce(s->v[i].key,b.s)){free(b.s);return true;}
    if(s->n>=CX_CAP){s->overflow=true;free(b.s);return true;}
    CItem x={chat_slice(v,strlen(v)),b.s,chat_slice(proof,strlen(proof))};
    if(!x.value||!x.proof){free(x.value);free(x.key);free(x.proof);return false;}
    s->v[s->n++]=x;return true;
}
static bool cattributes(const CDoc*d,const char*actor,CSet*s){
    char*key=ckey(actor);if(!key)return true;
    bool ok=true;for(size_t i=0;i<d->n&&ok;i++){
        const CFact*f=d->f+i;if(f->verb==SIZE_MAX||cblocked(f->w,f->n))continue;
        char*n=NULL;if(!csubject(f,&n)){ok=false;break;}
        char*nk=n?ckey(n):NULL;bool match=nk&&ce(key,nk);free(nk);free(n);
        if(!match||f->n<=f->verb+1)continue;
        if(!caux(f->w[f->verb].r))continue; /* explicit property/possession only */
        char*v=cslice(f->w,f->verb+1,f->n);if(!v){ok=false;break;}
        ok=cadd_attr(s,v,f->text,f->w[f->verb].r);free(v);
    }free(key);return ok;
}
static bool ccommon(Evidence*e,const CSet*a,const CSet*b){
    if(a->overflow||b->overflow)return true;
    ChatBuf v={0},proof={0};bool ok=true;
    for(size_t i=0;i<a->n&&ok;i++){const CItem*y=cfind(b,a->v[i].key);if(!y)continue;
        ok=(!v.s||cb_add(&v,", "))&&cb_add(&v,a->v[i].value)&&cappend_proof(&proof,a->v[i].proof)&&cappend_proof(&proof,y->proof);
    }
    if(ok&&v.s)ok=cresult(e,v.s,proof.s);
    free(v.s);free(proof.s);return ok;
}
static int cattr_kind(const char*s){
    static const char*const color[]={"red","green","blue","yellow","black","white","orange","purple","gray","grey","pink","brown","violet","silver","gold",NULL};
    static const char*const size[]={"large","small","big","little","tiny","huge","enormous","medium",NULL};
    static const char*const shape[]={"round","square","triangular","oval","rectangular","circular","flat",NULL};
    static const char*const height[]={"tall","short","high","low",NULL};
    CWord w[CX_TOKEN];size_t n=ctokens(s,w,CX_TOKEN);
    for(size_t i=0;i<n;i++){if(cin(w[i].v,color))return 1;if(cin(w[i].v,size))return 2;if(cin(w[i].v,shape))return 3;if(cin(w[i].v,height))return 4;}
    return 0;
}
static bool ccomparable(const CItem*a,const CItem*b){
    const char*p=strchr(a->key,':'),*q=strchr(b->key,':');
    if(!p||!q||p-a->key!=q-b->key||strncmp(a->key,b->key,(size_t)(p-a->key)))return false;
    int x=cattr_kind(a->value),y=cattr_kind(b->value);if(x&&x==y)return true;
    CWord aw[CX_TOKEN],bw[CX_TOKEN];size_t an=ctokens(a->value,aw,CX_TOKEN),bn=ctokens(b->value,bw,CX_TOKEN);
    if(an>=2&&bn>=2&&isdigit((unsigned char)aw[0].v[0])&&isdigit((unsigned char)bw[0].v[0])&&cmatch(aw+an-1,bw+bn-1))return true;
    return false;
}
static bool hcx_values(const Knowledge*,const HmGraph*,const char*,const char*,CSet*);
static bool hcx_attributes(const Knowledge*,const HmGraph*,const char*,CSet*);
static bool ccompare(const Knowledge*k,const CDoc*d,const HmGraph*g,const CWord*w,size_t n,Evidence*e){
    if(n<5||!ce(w[0].v,"what"))return true;
    size_t conj=SIZE_MAX;for(size_t j=1;j<n;j++)if(ce(w[j].v,"and")){conj=j;break;}
    if(conj==SIZE_MAX||conj<2||conj+1>=n)return true;
    bool different=false,common=false;size_t left=2,right_end=n,pred=SIZE_MAX;
    for(size_t i=1;i<n;i++){
        if(ce(w[i].r,"difference")||ce(w[i].r,"different"))different=true;
        if(ce(w[i].v,"common")||ce(w[i].v,"both")||ce(w[i].r,"share"))common=true;
        if(ce(w[i].v,"between")&&i<conj)left=i+1;
    }
    if(!different&&!common)return true;
    if(left>=conj)return true;
    for(size_t j=conj+2;j<n;j++)if(cverb(k,w+j)||ce(w[j].v,"both")||ce(w[j].v,"in")){right_end=j;pred=j;break;}
    if(right_end<=conj+1)return true;
    char*a=cslice(w,left,conj),*b=cslice(w,conj+1,right_end);if(!a||!b){free(a);free(b);return false;}
    CSet s={0},t={0};bool ok=true;
    if(!different&&pred!=SIZE_MAX&&ce(w[pred].v,"both"))pred++;
    bool generic=pred==SIZE_MAX||pred>=n||ce(w[pred].r,"share")||(ce(w[pred].r,"have")&&pred+2<n&&ce(w[pred+1].v,"in")&&ce(w[pred+2].v,"common"));
    if(!different&&!generic){
        size_t end=n;for(size_t j=pred+1;j<n;j++)if(ce(w[j].v,"in")&&j+1<n&&ce(w[j+1].v,"common")){end=j;break;}
        char*verb=cslice(w,pred,end);ChatBuf q={0},r={0};
        ok=verb&&cb_addn(&q,w[0].a,(size_t)(w[1].z-w[0].a))&&cb_add(&q," ")&&cb_add(&q,a)&&cb_add(&q," ")&&cb_add(&q,verb)&&cb_add(&q,"?")&&cb_addn(&r,w[0].a,(size_t)(w[1].z-w[0].a))&&cb_add(&r," ")&&cb_add(&r,b)&&cb_add(&r," ")&&cb_add(&r,verb)&&cb_add(&r,"?")&&(g?(hcx_values(k,g,q.s,a,&s)&&hcx_values(k,g,r.s,b,&t)):(cvalues(k,d,q.s,a,&s)&&cvalues(k,d,r.s,b,&t)));
        free(verb);free(q.s);free(r.s);
    }else ok=g?(hcx_attributes(k,g,a,&s)&&hcx_attributes(k,g,b,&t)):(cattributes(d,a,&s)&&cattributes(d,b,&t));
    if(ok&&!different)ok=ccommon(e,&s,&t);
    /* Difference is only explicit paired values of a single attribute.
     * Do not claim that an omitted property is exclusive to one subject. */
    if(ok&&different&&s.n==1&&t.n==1&&!s.overflow&&!t.overflow&&!ce(s.v[0].key,t.v[0].key)&&ccomparable(s.v,t.v)){
        ChatBuf v={0},p={0};ok=cb_add(&v,a)&&cb_add(&v,": ")&&cb_add(&v,s.v[0].value)&&cb_add(&v,"; ")&&cb_add(&v,b)&&cb_add(&v,": ")&&cb_add(&v,t.v[0].value)&&cappend_proof(&p,s.v[0].proof)&&cappend_proof(&p,t.v[0].proof);
        if(ok)ok=cresult(e,v.s,p.s);
        free(v.s);free(p.s);
    }
    cfree_set(&s);cfree_set(&t);free(a);free(b);return ok;
}
bool reading_composition_query(const Knowledge*k,const char*body,const char*question,Evidence*e){
    if(!body||!question||!e||!chat_is_english(question))return true;
    CWord w[CX_TOKEN];size_t n=ctokens(question,w,CX_TOKEN);bool conjunction=false;
    for(size_t j=0;j<n;j++)if(ce(w[j].v,"and"))conjunction=true;
    if(!conjunction||cblocked(w,n))return true;
    CDoc d={0};if(!cdoc(k,body,&d)){cfree_doc(&d);return false;}
    bool ok=ccompare(k,&d,NULL,w,n,e);if(ok&&!e->n)ok=cintersection(k,&d,NULL,w,n,e);
    cfree_doc(&d);return ok;
}

/* Shared HDS role collection. Existing conjunction grammar above preserves
 * each requested relation, including inherited object or predicate. The
 * former CDoc token search is not used on this path. */
static bool hcx_plain(const HmFrame*f){
    return !f->japanese&&f->scope==HM_ASSERT&&!f->modal&&!f->qualifier&&!f->speech&&
        !f->aspect&&!f->complement&&!f->multiple_roles&&f->relation==HM_PREDICATE;
}
static bool hcx_distributive(const char*p){
    static const char*const verbs[]={"be","have","own","like","love","prefer","collect","buy","sell","read","write","carry","use","grow",NULL};
    return p&&cin(p,verbs);
}
static bool hcx_expanded(const Knowledge*k,const HmGraph*g,HmGraph*view){
    view->body=g->body;
    bool ok=true;
    for(size_t j=0;j<g->n&&ok;j++)ok=hm_graph_add(view,g->v+j);
    for(size_t j=0;j<g->n&&ok&&!view->limited;j++){
        const HmFrame*f=g->v+j;if(!hcx_plain(f)||f->negative||!f->role[HM_OBJECT])continue;
        /* Collective action (meet, marry, introduce etc.) is not in
         * general distributive over every named object. Restrict the
         * member view to explicitly distributive property/possession. */
        if(!hcx_distributive(f->predicate))continue;
        char*members[32]={0};size_t n=0;
        ok=hm_list_role_members(k,f->role[HM_OBJECT],chat_equal(f->predicate,"be"),members,32,&n);
        for(size_t z=0;z<n;z++){
            /* This is an operation-local view, not a new observation or
             * event. Never change the original graph or premise. */
            HmFrame member=*f;member.role[HM_OBJECT]=members[z];
            if(ok&&strstr(f->source,members[z]))ok=hm_graph_add(view,&member);
            free(members[z]);
        }
    }
    return ok;
}
static bool hcx_questions(const Knowledge*k,const char*q,int role,const char*actor,HmRequests*r){
    HmRequests raw={0};bool ok=hm_request_docgraph(k,NULL,q,&raw);
    CWord w[CX_TOKEN];size_t n=ctokens(q,w,CX_TOKEN);
    for(size_t j=0;j<raw.n&&ok;j++){
        HmRequest x=raw.v[j];
        if(x.polar||x.open||x.edge_query||x.count||x.measure||x.frame.negative||x.frame.scope!=HM_ASSERT)continue;
        /* Existing parser reads "Who is tall?" as an identity inversion.
         * Here the compound grammar fixes the shared interrogative subject;
         * interchange the copular operands without losing its complement. */
        bool subject_cop=n>=3&&(ce(w[0].v,"who")||ce(w[0].v,"what"))&&ce(w[1].r,"be");
        if(n>=4&&ce(w[0].v,"which")&&x.class_name){
            for(size_t z=2;z<n&&z<=4;z++)if(ce(w[z].r,"be"))subject_cop=true;
        }
        if(role==HM_SUBJECT&&x.ask==HM_OBJECT&&subject_cop&&
            chat_equal(x.frame.predicate,"be")&&x.frame.role[HM_SUBJECT]&&!x.frame.role[HM_OBJECT]){
            x.frame.role[HM_OBJECT]=x.frame.role[HM_SUBJECT];x.frame.role[HM_SUBJECT]=NULL;x.ask=HM_SUBJECT;
        }
        if(x.ask!=role)continue;
        if(actor&&!hm_same(actor,x.frame.role[HM_SUBJECT]))continue;
        ok=hm_request_add(r,&x);
    }
    if(raw.limited)r->limited=true;
    hm_requests_free(&raw);return ok;
}
static bool hcx_opposed(const Knowledge*k,const HmGraph*g,const HmRequests*r,int role,const char*v,bool*opposed){
    *opposed=false;
    for(size_t j=0;j<r->n&&!*opposed;j++){
        HmRequest x=r->v[j];x.ask=-1;x.polar=true;x.person=false;x.class_name=NULL;x.frame.role[role]=(char*)v;
        HmRequests probe={0};Evidence e={0};bool p=false,c=false;
        bool ok=hm_request_add(&probe,&x)&&hm_project_requests(k,g,&probe,&e,&p,&c);
        for(size_t z=0;z<e.n;z++)if(chat_equal(e.e[z].value,"反証"))*opposed=true;
        hm_requests_free(&probe);evidence_free(&e);
        if(!ok)return false;
    }
    return true;
}
static bool hcx_collect(const Knowledge*k,const HmGraph*g,const char*q,int role,const char*actor,CSet*s){
    HmRequests r={0};Evidence e={0};bool p=false,c=false;
    bool ok=hcx_questions(k,q,role,actor,&r)&&hm_project_requests(k,g,&r,&e,&p,&c);
    for(size_t j=0;ok&&!p&&j<e.n;j++){
        const char*v=e.e[j].value,*proof=e.e[j].document;bool opposed=false;
        if(!hm_source_valid(g->body,proof))continue;
        ok=hcx_opposed(k,g,&r,role,v,&opposed);
        if(ok&&!opposed){
            if(role==HM_SUBJECT)ok=cadd(s,v,proof);
            else{
                char*members[32]={0};size_t n=0;
                bool distributive=r.n!=0;
                for(size_t x=0;x<r.n;x++)if(!hcx_distributive(r.v[x].frame.predicate))distributive=false;
                if(distributive)ok=hm_list_role_members(k,v,false,members,32,&n);
                if(ok&&!n)ok=cadd(s,v,proof);
                for(size_t z=0;z<n;z++){if(ok)ok=cadd(s,members[z],proof);free(members[z]);}
            }
        }
    }
    hm_requests_free(&r);evidence_free(&e);return ok;
}
static bool hcx_collect_subject(const Knowledge*k,const HmGraph*g,const char*q,CSet*s){
    return hcx_collect(k,g,q,HM_SUBJECT,NULL,s);
}
static bool hcx_values(const Knowledge*k,const HmGraph*g,const char*q,const char*actor,CSet*s){
    return hcx_collect(k,g,q,HM_OBJECT,actor,s);
}
static bool hcx_attributes(const Knowledge*k,const HmGraph*g,const char*actor,CSet*s){
    for(size_t j=0;j<g->n;j++){
        const HmFrame*f=g->v+j;const char*v=f->role[HM_OBJECT];
        if(!hcx_plain(f)||f->negative||!v||!hm_same(f->role[HM_SUBJECT],actor)||
            (!chat_equal(f->predicate,"be")&&!chat_equal(f->predicate,"have"))||
            !hm_source_valid(g->body,f->source))continue;
        bool opposite=false;
        for(size_t z=0;z<g->n;z++){
            const HmFrame*x=g->v+z;
            if(hcx_plain(x)&&x->negative&&x->tense==f->tense&&chat_equal(x->predicate,f->predicate)&&
                hm_same(x->role[HM_SUBJECT],actor)&&hm_same(x->role[HM_OBJECT],v))opposite=true;
        }
        if(opposite)continue;
        char relation[40];snprintf(relation,sizeof relation,"%s/%d",f->predicate,(int)f->tense);
        char*members[32]={0};size_t n=0;
        bool ok=hm_list_role_members(k,v,chat_equal(f->predicate,"be"),members,32,&n);
        if(ok&&!n)ok=cadd_attr(s,v,f->source,relation);
        /* Expanded member views are already available; do not publish the
           same combined bundle as an additional independent attribute. */
        for(size_t z=0;z<n;z++)free(members[z]);
        if(!ok)return false;
    }
    return true;
}
bool hm_composition_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar){
    if(!k||!g||!g->body||!q||!out||!polar||out->n)return false;
    *polar=false;if(g->limited||!chat_is_english(q))return true;
    CWord w[CX_TOKEN];size_t n=ctokens(q,w,CX_TOKEN);bool conjunction=false;
    if(n==CX_TOKEN)return true;
    for(size_t j=0;j<n;j++)if(ce(w[j].v,"and"))conjunction=true;
    if(!conjunction||cblocked(w,n)||(!ce(w[0].v,"who")&&!ce(w[0].v,"which")&&!ce(w[0].v,"what")))return true;
    HmGraph view={0};bool ok=hcx_expanded(k,g,&view);
    Evidence e={0};
    if(ok&&!view.limited){
        ok=ccompare(k,NULL,&view,w,n,&e);
        if(ok&&!e.n)ok=cintersection(k,NULL,&view,w,n,&e);
    }
    if(ok&&e.n==1&&hm_source_valid(g->body,e.e[0].document))
        ok=evidence_add(out,e.e[0].value,"提示資料（同一主体・関係座標の集合演算）",e.e[0].document,"hds-composition-v1");
    evidence_free(&e);hm_graph_free(&view);return ok;
}
