/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include <errno.h>
#include <float.h>
#define OPTIONS 16
#define CRITERIA 8
typedef struct {bool active,strict;long double value;char *unit;char *original;} Limit;
typedef struct {char *relation;bool optimize,maximize;Limit lower,upper;} Criterion;
typedef struct {const char *name;const Fact *value[CRITERIA];long double number[CRITERIA];char *unit[CRITERIA];bool conflict[CRITERIA],complete,dominated,rejected;} Alternative;
static bool at(const char *s,const char *p){while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;}
static const char *loc(const char *s,const char *p){for(;*s;s++)if(at(s,p))return s;return NULL;}
static bool same(const char *a,const char *b){return a&&b&&chat_equal(a,b);}
static bool any(const char *s,const char *const *p,size_t n){for(size_t i=0;i<n;i++)if(loc(s,p[i]))return true;return false;}
static bool choice(const char *s,bool en){
    const char *const ja[]={"どちらを選","どっちを選","どの案","どれを選","どちらがいい","どちらが良い","どっちがいい","どれがいい","どちらが適","どれが最適"};
    const char *const english[]={"which option","which should i choose","which would you choose","which alternative","which is better","which plan"};
    return en?any(s,english,sizeof(english)/sizeof(*english)):any(s,ja,sizeof(ja)/sizeof(*ja));
}
/* Criteria are explicit relation names + directions, not a preselected
 * list of cost/time/etc. The same grammar works with fresh dimensions. */
static bool criterion_add(const Knowledge *k,Criterion *c,size_t *n,const char *a,const char *z,bool max,bool *ambiguous){
    if(z<=a||(size_t)(z-a)>180)return true;
    char *raw=chat_slice(a,(size_t)(z-a));if(!raw)return false;
    char *s=chat_trim(raw);free(raw);if(!s)return false;
    if(at(s,"the "))memmove(s,s+4,strlen(s+4)+1);
    if(!*s||strlen(s)>120||strpbrk(s,"?;:")||loc(s,"？")||loc(s,"。")||loc(s,"、")){free(s);return true;}
    const char *r=kb_alias(k,"relation",s);
    for(size_t i=0;i<*n;i++)if(same(c[i].relation,r)){
        *ambiguous|=c[i].optimize&&c[i].maximize!=max;c[i].optimize=true;c[i].maximize=max;free(s);return true;
    }
    if(*n==CRITERIA){*ambiguous=true;free(s);return true;}
    c[*n]=(Criterion){.relation=chat_dup(r),.optimize=true,.maximize=max};free(s);if(!c[*n].relation)return false;(*n)++;return true;
}
static bool criteria_read(const Knowledge *k,const char *s,bool en,Criterion *c,size_t *n,bool *ambiguous){
    if(en){
        const char *const words[]={"minimize ","maximize ","prefer lower ","prefer higher ","prefer smaller ","prefer larger "};
        for(const char *p=s;*p;p++){
            if(p>s&&isalnum((unsigned char)p[-1]))continue;
            for(size_t i=0;i<6;i++)if(at(p,words[i])){
                const char *a=p+strlen(words[i]),*z=a+strlen(a);
                const char *const stop[]={",",";","?","!","\n"," and "," or ",". "," while "};
                for(size_t x=0;x<sizeof(stop)/sizeof(*stop);x++){const char *b=loc(a,stop[x]);if(b&&b<z)z=b;}
                if(z>a&&z[-1]=='.')z--;
                if(!criterion_add(k,c,n,a,z,i%2==1,ambiguous))return false;
                if(z>p)p=z-1;
                break;
            }
        }
    }else{
        const char *const words[]={"を最小化","を最大化","が小さい方","が大きい方","が少ない方","が多い方","が短い方","が長い方","が低い方","が高い方","を小さく","を大きく","を短く","を長く"};
        const char *start=s;
        for(const char *p=s;*p;p++){
            if(at(p,"。")||at(p,"、")||at(p,"？")||at(p,"！")){p+=2;start=p+1;continue;}
            if(*p=='?'||*p==';'||*p==','||*p=='\n'){start=p+1;continue;}
            for(size_t i=0;i<sizeof(words)/sizeof(*words);i++)if(at(p,words[i])){
                if(!criterion_add(k,c,n,start,p,i%2==1,ambiguous))return false;
                p+=strlen(words[i])-1;start=p+1;break;
            }
        }
    }
    return true;
}
static bool quantitative(const char *s,long double *v,char **unit){
    *unit=NULL;char *z=NULL;errno=0;long double x=strtold(s,&z);
    if(z==s||errno==ERANGE||!isfinite(x))return false;
    /* A scalar and simple unit only; no ranges, conditional values,
       percentages embedded in prose, or incompatible units. */
    char *u=chat_trim(z);if(!u)return false;
    const char *const bad[]={"から","まで","以上","以下","程度","くらい","約","～","〜","より","だと","です","である","or ","and "," to ","about ","approximately","estimated"};
    const char *dimension=NULL;long double base=0;bool known=quantity_base(u,x,&dimension,&base);
    if(strlen(u)>24||(!known&&strpbrk(u,"0123456789,?;:"))||any(u,bad,sizeof(bad)/sizeof(*bad))){free(u);return false;}
    *v=x;*unit=u;return true;
}
static void alternative_free(Alternative *a){for(size_t i=0;i<CRITERIA;i++)free(a->unit[i]);}
/* Bind the requested alternatives independently of the measured facts.
 * In particular a named but completely unmeasured option cannot disappear
 * merely because it is absent from the temporary corpus. */
static bool named_options(const Knowledge *k,const char *input,bool en,char **names,size_t *n,bool *ambiguous){
    char *parts[64]={0};size_t np=lang_sentences(input,parts,64);bool ok=true;
    for(size_t i=0;i<np&&ok&&!*n;i++){
        const char *p=parts[i],*a=p,*z=NULL;
        if(!choice(p,en))continue;
        if(en){
            const char *comma=strchr(p,',');
            if(!comma||!loc(comma+1," or "))continue;
            a=comma+1;z=strchr(a,'?');if(!z)z=a+strlen(a);
        }else{
            z=loc(p,"のどちら");if(!z)z=loc(p,"のどっち");
            if(!z||!loc(p,"と")||loc(p,"と")>=z)continue;
        }
        const char *sep=en?" or ":"と";
        while(a<z){
            const char *next=loc(a,sep);if(!next||next>z)next=z;
            char *raw=chat_slice(a,(size_t)(next-a)),*name=raw?chat_trim(raw):NULL;free(raw);
            if(!name){ok=false;break;}
            if(!*name||strlen(name)>120||strpbrk(name,",;?:!\r\n")||loc(name,"？")||loc(name,"。")){
                *ambiguous=true;free(name);break;
            }
            const char *canonical=kb_alias(k,"entity",name);bool duplicate=false;
            for(size_t j=0;j<*n;j++)if(same(names[j],canonical))duplicate=true;
            if(!duplicate){
                if(*n==OPTIONS){*ambiguous=true;free(name);break;}
                names[*n]=chat_dup(canonical);if(!names[*n])ok=false;else (*n)++;
            }
            free(name);if(next==z)break;a=next+strlen(sep);
        }
    }
    for(size_t i=0;i<np;i++)free(parts[i]);
    if(*n==1)*ambiguous=true;
    return ok;
}
static size_t index_of(const char *name,Alternative *a,size_t n){for(size_t i=0;i<n;i++)if(same(a[i].name,name))return i;return n;}
static bool doc_add(ChatBuf *d,const char *s){return (!d->n||cb_add(d,"\n"))&&cb_add(d,s);}
static bool compare_quantity(long double a,const char *au,long double b,const char *bu,int *order){
    if(!au||!bu)return false;
    if(strcmp(au,bu)){
        const char *ad=NULL,*bd=NULL;long double av=0,bv=0;
        if(!quantity_base(au,a,&ad,&av)||!quantity_base(bu,b,&bd,&bv)||strcmp(ad,bd))return false;
        a=av;b=bv;
        /* Small representation differences from conversion are not evidence
           of a strict improvement. Treat only rounding-scale deltas as equal. */
        long double tolerance=8*LDBL_EPSILON*fmaxl(fabsl(a),fabsl(b));
        if(fabsl(a-b)<=tolerance){*order=0;return true;}
    }
    *order=(a>b)-(a<b);return true;
}
static void limit_free(Limit *l){free(l->unit);free(l->original);}
static void criterion_free(Criterion *c){free(c->relation);limit_free(&c->lower);limit_free(&c->upper);}
static bool limit_add(const Knowledge *k,Criterion *c,size_t *nc,const char *r,const char *raw,bool lower,bool strict,bool *ambiguous){
    long double number=0;char *unit=NULL;
    if(!quantitative(raw,&number,&unit)){*ambiguous=true;return true;}
    const char *relation=kb_alias(k,"relation",r);size_t i=0;
    for(;i<*nc;i++)if(same(c[i].relation,relation))break;
    if(i==*nc){
        if(*nc==CRITERIA){*ambiguous=true;free(unit);return true;}
        c[i].relation=chat_dup(relation);if(!c[i].relation){free(unit);return false;}(*nc)++;
    }
    Limit *l=lower?&c[i].lower:&c[i].upper;
    if(l->active){
        int order=0;
        if(!compare_quantity(number,unit,l->value,l->unit,&order)){*ambiguous=true;free(unit);return true;}
        bool stronger=(lower?order>0:order<0)||(!order&&strict&&!l->strict);
        if(!stronger){free(unit);return true;}
    }
    char *original=chat_dup(raw);if(!original){free(unit);return false;}
    limit_free(l);*l=(Limit){true,strict,number,unit,original};
    if(c[i].lower.active&&c[i].upper.active){
        int order=0;
        Limit *a=&c[i].lower,*b=&c[i].upper;
        if(!compare_quantity(a->value,a->unit,b->value,b->unit,&order)||order>0||(!order&&(a->strict||b->strict)))*ambiguous=true;
    }
    return true;
}
/* Mandatory thresholds are separate from preference directions. The
 * accepted syntax requires an explicit bound, never infers a numeric goal
 * from an ordinary property statement. */
static bool limits_read(const Knowledge *k,const char *input,bool en,Criterion *c,size_t *n,bool *ambiguous){
    char *parts[64]={0};size_t count=lang_sentences(input,parts,64);bool ok=true;
    for(size_t i=0;i<count&&ok;i++){
        char *s=parts[i];size_t len=strlen(s);
        if(len&&s[len-1]=='.')s[--len]=0;
        if(len>=3&&!strcmp(s+len-3,"。"))s[len-=3]=0;
        const char *a=s,*mid=NULL,*end=NULL,*value=NULL;bool lower=false,strict=false;
        if(en){
            if(!at(a,"require "))continue;
            a+=8;
            const char *const cmp[]={"<=",">=","<",">"};
            for(size_t j=0;j<4;j++)if((mid=loc(a,cmp[j]))){lower=j%2==1;strict=j>=2;value=mid+strlen(cmp[j]);break;}
            end=s+len;
            if(!mid||loc(value," and ")||loc(value," or ")){*ambiguous=true;continue;}
        }else{
            if(at(a,"必須条件は"))a+=strlen("必須条件は");
            else if(at(a,"条件は"))a+=strlen("条件は");
            else continue;
            mid=loc(a,"が");if(!mid)mid=loc(a,"は");
            if(!mid){*ambiguous=true;continue;}value=mid+3;
            const char *const tails[]={"以下","以上","未満"};
            for(size_t j=0;j<3;j++){size_t w=strlen(tails[j]);if(len>=w&&!strcmp(s+len-w,tails[j])){end=s+len-w;lower=j==1;strict=j==2;break;}}
            if(!end||end<=value){*ambiguous=true;continue;}
        }
        char *r0=chat_slice(a,(size_t)(mid-a)),*v0=chat_slice(value,(size_t)(end-value));
        char *r=r0?chat_trim(r0):NULL,*v=v0?chat_trim(v0):NULL;free(r0);free(v0);
        if(!r||!v)ok=false;
        else if(!*r||strlen(r)>120||!*v||strpbrk(r,";:,?")||strpbrk(v,"<>="))*ambiguous=true;
        else ok=limit_add(k,c,n,r,v,lower,strict,ambiguous);
        free(r);free(v);
    }
    for(size_t i=0;i<count;i++)free(parts[i]);
    return ok;
}
static bool limit_pass(const Limit *l,long double value,const char *unit,bool lower,bool *comparable){
    if(!l->active)return true;
    int order=0;
    if(!compare_quantity(value,unit,l->value,l->unit,&order)){*comparable=false;return false;}
    return lower?(l->strict?order>0:order>=0):(l->strict?order<0:order<=0);
}
static bool dominates(const Alternative *a,const Alternative *b,const Criterion *c,size_t n){
    bool strict=false;for(size_t i=0;i<n;i++){
        if(!c[i].optimize)continue;
        int order=0;if(!compare_quantity(a->number[i],a->unit[i],b->number[i],b->unit[i],&order))return false;
        if(c[i].maximize?order<0:order>0)return false;
        strict|=order!=0;
    }return strict;
}
bool deliberate_query(const Knowledge *k,const MeaningGraph *g,const char *input,MeaningAnswer *out){
    *out=(MeaningAnswer){0};bool en=chat_is_english(input);out->english=en;
    if(!choice(input,en)||strpbrk(input,"\"")||loc(input,"「")||loc(input,"『"))return true;
    Criterion c[CRITERIA]={0};size_t nc=0;bool ambiguous=false;
    bool ok=criteria_read(k,input,en,c,&nc,&ambiguous);
    if(ok)ok=limits_read(k,input,en,c,&nc,&ambiguous);
    /* Only explicit criteria in this request or recent active statements. */
    for(size_t i=g->count;i>0&&ok&&!nc;i--){
        const MeaningRecord *r=&g->records[i-1];
        if(r->withdrawn||r->english!=en||g->turn-r->turn>8)continue;
        ok=criteria_read(k,r->source,en,c,&nc,&ambiguous);
    }
    if(!ok||!nc){for(size_t i=0;i<nc;i++)criterion_free(&c[i]);return ok;}
    Knowledge f={0};Alternative a[OPTIONS]={0};size_t na=0;bool truncated=false;char *explicit_names[OPTIONS]={0};size_t explicit_count=0;
    ChatBuf result={0},doc={0};
    for(size_t i=0;i<g->count;i++){
        const MeaningRecord *r=&g->records[i];
        if(r->withdrawn||r->english!=en||r->negative||r->relation!=ME_ASSERT||g->turn-r->turn>20)continue;
        (void)passage_fact(k,&f,r->source);
    }
    char *parts[64]={0};size_t np=lang_sentences(input,parts,64);
    for(size_t i=0;i<np;i++){if(!choice(parts[i],en)&&!loc(parts[i],"?")&&!loc(parts[i],"？"))(void)passage_fact(k,&f,parts[i]);free(parts[i]);}
    bool named=false;size_t named_count=0;
    ok=named_options(k,input,en,explicit_names,&explicit_count,&ambiguous);
    if(!ok)goto done;
    if(explicit_count>=2){
        for(size_t i=0;i<explicit_count;i++)a[na++].name=explicit_names[i];
    }
    /* If the prompt explicitly identifies alternatives, exclude others. */
    for(size_t i=0;i<f.count;i++){
        Fact *x=&f.facts[i];if(chat_ascii_word_match(input,kb_label(k,"entity",x->subject,en))){
            bool seen=false;for(size_t j=0;j<i;j++)if(same(f.facts[j].subject,x->subject))seen=true;
            if(!seen)named_count++;
        }
    }
    named=explicit_count>=2||named_count>=2;
    for(size_t j=0;j<f.count;j++){
        const Fact *x=&f.facts[j];if(explicit_count>=2){if(index_of(x->subject,a,na)==na)continue;}else if(named&&!chat_ascii_word_match(input,kb_label(k,"entity",x->subject,en)))continue;
        size_t ci=0;while(ci<nc&&!same(c[ci].relation,x->relation))ci++;
        if(ci==nc&&!named)continue;
        size_t ai=index_of(x->subject,a,na);
        if(ai==na){if(na==OPTIONS){truncated=true;continue;}a[na++].name=x->subject;}
        if(ci==nc)continue;
        Alternative *v=&a[ai];
        long double number;char *unit=NULL;bool quant=quantitative(x->value,&number,&unit);
        if(v->value[ci]){
            int order=0;if(!quant||!compare_quantity(v->number[ci],v->unit[ci],number,unit,&order)||order)v->conflict[ci]=true;
            free(unit);
        }else{v->value[ci]=x;v->unit[ci]=unit;if(quant)v->number[ci]=number;}
    }
    if(na<2)goto done; /* let ordinary dialogue ask for missing alternatives */
    out->handled=true;
    size_t complete=0;bool has_limits=false;
    for(size_t j=0;j<nc;j++)has_limits|=c[j].lower.active||c[j].upper.active;
    for(size_t i=0;i<na;i++){
        a[i].complete=true;for(size_t j=0;j<nc;j++){
            if(!a[i].value[j]||!a[i].unit[j]||a[i].conflict[j]){a[i].complete=false;continue;}
            bool comparable=true;
            bool lower=limit_pass(&c[j].lower,a[i].number[j],a[i].unit[j],true,&comparable);
            bool upper=limit_pass(&c[j].upper,a[i].number[j],a[i].unit[j],false,&comparable);
            if(!comparable)a[i].complete=false;
            else if(!lower||!upper)a[i].rejected=true;
        }
        if(a[i].complete)complete++;
    }
    bool units=true;
    for(size_t i=1;i<na;i++)for(size_t x=0;x<i;x++)for(size_t j=0;j<nc;j++){int order=0;if(c[j].optimize&&!a[i].rejected&&!a[x].rejected&&a[i].unit[j]&&a[x].unit[j]&&!compare_quantity(a[i].number[j],a[i].unit[j],a[x].number[j],a[x].unit[j],&order))units=false;}
    if(!ambiguous&&!truncated&&units&&complete==na)
        for(size_t i=0;i<na;i++)for(size_t j=0;j<na;j++)if(i!=j&&!a[i].rejected&&!a[j].rejected&&dominates(&a[j],&a[i],c,nc))a[i].dominated=true;
    size_t survivors=0,winner=0;for(size_t i=0;i<na;i++)if(!a[i].dominated&&!a[i].rejected){survivors++;winner=i;}
    bool definite=!ambiguous&&!truncated&&units&&complete==na&&survivors==1;
    if(definite)for(size_t i=0;i<na;i++)if(i!=winner&&!a[i].rejected&&!dominates(&a[winner],&a[i],c,nc))definite=false;
    bool none=has_limits&&!ambiguous&&!truncated&&complete==na&&survivors==0;
    if(definite)ok=cb_fmt(&result,en?"I would choose %s under the criteria you specified.":"指定された判断基準なら、%sを選ぶのが合理的です。",kb_label(k,"entity",a[winner].name,en));
    else if(none)ok=cb_add(&result,en?"None of the stated alternatives meets all mandatory limits.":"提示された選択肢は、いずれも必須条件をすべて満たしていません。");
    else if(ambiguous||truncated||!units||complete<na)ok=cb_add(&result,en?"I cannot choose reliably yet: a criterion or a comparable value is missing, inconsistent or expressed in incompatible units.":"判断基準または比較値に不足・競合・単位の不一致があるので、まだ一つには決められません。");
    else ok=cb_add(&result,en?"There is no uniquely better alternative across the stated criteria.":"挙げられた判断基準すべてで一方が優れるとは限りません。");
    for(size_t j=0;j<nc&&ok;j++){
        const char *label=kb_label(k,"relation",c[j].relation,en);
        ok=cb_fmt(&result,"\n\n%s",label);
        if(ok&&c[j].optimize)ok=cb_fmt(&result,en?" (%s)":"（%s方を優先）",c[j].maximize?(en?"higher is better":"大きい"):(en?"lower is better":"小さい"));
        if(ok&&c[j].lower.active)ok=cb_fmt(&result," [%s %s]",c[j].lower.strict?">":">=",c[j].lower.original);
        if(ok&&c[j].upper.active)ok=cb_fmt(&result," [%s %s]",c[j].upper.strict?"<":"<=",c[j].upper.original);
        if(ok)ok=cb_add(&result,en?": ":"では、");
        for(size_t i=0;i<na&&ok;i++){
            Alternative *v=&a[i];const char *name=kb_label(k,"entity",v->name,en);
            ok=cb_fmt(&result,en?"%s%s: %s":"%s%sは%s",i?(en?"; ":"、"):"",name,v->conflict[j]?(en?"conflicting values":"値が競合"):v->value[j]?v->value[j]->value:(en?"unknown":"未確認"));
            for(size_t x=0;x<f.count&&ok;x++)if(same(f.facts[x].subject,v->name)&&same(f.facts[x].relation,c[j].relation))ok=doc_add(&doc,f.facts[x].document);
        }
        if(ok)ok=cb_add(&result,en?".":"。");
    }
    if(ok&&has_limits){
        for(size_t i=0;i<na&&ok;i++)if(a[i].rejected)ok=cb_fmt(&result,en?"\n%s: excluded by a mandatory limit.":"\n%s：必須条件を満たさないため除外。",kb_label(k,"entity",a[i].name,en));
    }
    if(ok&&definite&&has_limits)ok=cb_add(&result,en?"\n\nThe selection first respects mandatory limits, then compares the remaining alternatives on the stated preferences.":"\n\nまず必須条件で候補を絞り、残った候補を指定された優先基準で比較した結果です。");
    else if(ok&&definite)ok=cb_add(&result,en?"\n\nThe selected option is no worse on any stated criterion and strictly improves at least one over every remaining option. This is conditional on the supplied values; other criteria may change the choice.":"\n\nこの案は提示された全基準で他案以上であり、各他案に対して少なくとも一つの基準で優れています。ここにない条件が加われば、選択は変わります。");
    else if(ok&&!none&&complete==na&&units&&!ambiguous&&!truncated)ok=cb_add(&result,en?"\n\nTo narrow the choice, tell me which criterion takes precedence or what trade-off you can accept. I have not assigned your priorities for you.":"\n\n選択を絞るには、どの基準を優先するか、またはどこまでの不利を許容できるかを決める必要があります。勝手に優先度を設定していません。");
    for(size_t i=g->count;i>0&&ok;i--){
        const MeaningRecord *r=&g->records[i-1];
        if(!r->withdrawn&&r->english==en&&g->turn-r->turn<=8)
            for(size_t j=0;j<nc;j++)if(chat_contains(r->source,kb_label(k,"relation",c[j].relation,en))){ok=doc_add(&doc,r->source);break;}
    }
    if(ok)ok=doc_add(&doc,input)&&meaning_answer_add(out,&result,&doc);
    out->complete=(definite||none)&&out->count>0&&!out->truncated;
done:
    free(result.s);free(doc.s);
    for(size_t i=0;i<na;i++)alternative_free(&a[i]);
    for(size_t i=0;i<nc;i++)criterion_free(&c[i]);
    for(size_t i=0;i<explicit_count;i++)free(explicit_names[i]);
    kb_close(&f);if(!ok)meaning_answer_free(out);return ok;
}
