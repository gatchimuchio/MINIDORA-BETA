/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include <errno.h>
#define OPTIONS 16
#define CRITERIA 8
typedef struct {char *relation;bool maximize;} Criterion;
typedef struct {const char *name;const Fact *value[CRITERIA];double number[CRITERIA];char *unit[CRITERIA];bool conflict[CRITERIA],complete,dominated;} Alternative;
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
        *ambiguous|=c[i].maximize!=max;free(s);return true;
    }
    if(*n==CRITERIA){*ambiguous=true;free(s);return true;}
    c[*n]=(Criterion){chat_dup(r),max};free(s);if(!c[*n].relation)return false;(*n)++;return true;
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
static bool quantitative(const char *s,double *v,char **unit){
    *unit=NULL;char *z=NULL;errno=0;double x=strtod(s,&z);
    if(z==s||errno==ERANGE||!isfinite(x))return false;
    /* A scalar and simple unit only; no ranges, conditional values,
       percentages embedded in prose, or incompatible units. */
    char *u=chat_trim(z);if(!u)return false;
    const char *const bad[]={"から","まで","以上","以下","程度","くらい","約","～","〜","より","だと","です","である","or ","and "," to ","about ","approximately","estimated"};
    if(strlen(u)>24||strpbrk(u,"0123456789,?;:")||any(u,bad,sizeof(bad)/sizeof(*bad))){free(u);return false;}
    *v=x;*unit=u;return true;
}
static void alternative_free(Alternative *a){for(size_t i=0;i<CRITERIA;i++)free(a->unit[i]);}
static size_t index_of(const char *name,Alternative *a,size_t n){for(size_t i=0;i<n;i++)if(same(a[i].name,name))return i;return n;}
static bool doc_add(ChatBuf *d,const char *s){return (!d->n||cb_add(d,"\n"))&&cb_add(d,s);}
static bool dominates(const Alternative *a,const Alternative *b,const Criterion *c,size_t n){
    bool strict=false;for(size_t i=0;i<n;i++){
        if(strcmp(a->unit[i],b->unit[i]))return false;
        double x=a->number[i],y=b->number[i];
        if(c[i].maximize?x<y:x>y)return false;
        strict|=x!=y;
    }return strict;
}
bool deliberate_query(const Knowledge *k,const MeaningGraph *g,const char *input,MeaningAnswer *out){
    *out=(MeaningAnswer){0};bool en=chat_is_english(input);out->english=en;
    if(!choice(input,en)||strpbrk(input,"\"")||loc(input,"「")||loc(input,"『"))return true;
    Criterion c[CRITERIA]={0};size_t nc=0;bool ambiguous=false;
    bool ok=criteria_read(k,input,en,c,&nc,&ambiguous);
    /* Only explicit criteria in this request or recent active statements. */
    for(size_t i=g->count;i>0&&ok&&!nc;i--){
        const MeaningRecord *r=&g->records[i-1];
        if(r->withdrawn||r->english!=en||g->turn-r->turn>8)continue;
        ok=criteria_read(k,r->source,en,c,&nc,&ambiguous);
    }
    if(!ok||!nc){for(size_t i=0;i<nc;i++)free(c[i].relation);return ok;}
    Knowledge f={0};Alternative a[OPTIONS]={0};size_t na=0;bool truncated=false;
    ChatBuf result={0},doc={0};
    for(size_t i=0;i<g->count;i++){
        const MeaningRecord *r=&g->records[i];
        if(r->withdrawn||r->english!=en||r->negative||r->relation!=ME_ASSERT||g->turn-r->turn>20)continue;
        (void)passage_fact(k,&f,r->source);
    }
    char *parts[64]={0};size_t np=lang_sentences(input,parts,64);
    for(size_t i=0;i<np;i++){if(!choice(parts[i],en)&&!loc(parts[i],"?")&&!loc(parts[i],"？"))(void)passage_fact(k,&f,parts[i]);free(parts[i]);}
    bool named=false;size_t named_count=0;
    /* If the prompt explicitly identifies alternatives, exclude others. */
    for(size_t i=0;i<f.count;i++){
        Fact *x=&f.facts[i];if(chat_ascii_word_match(input,kb_label(k,"entity",x->subject,en))){
            bool seen=false;for(size_t j=0;j<i;j++)if(same(f.facts[j].subject,x->subject))seen=true;
            if(!seen)named_count++;
        }
    }
    named=named_count>=2;
    for(size_t j=0;j<f.count;j++){
        const Fact *x=&f.facts[j];if(named&&!chat_ascii_word_match(input,kb_label(k,"entity",x->subject,en)))continue;
        size_t ci=0;while(ci<nc&&!same(c[ci].relation,x->relation))ci++;
        if(ci==nc&&!named)continue;
        size_t ai=index_of(x->subject,a,na);
        if(ai==na){if(na==OPTIONS){truncated=true;continue;}a[na++].name=x->subject;}
        if(ci==nc)continue;
        Alternative *v=&a[ai];
        double number;char *unit=NULL;bool quant=quantitative(x->value,&number,&unit);
        if(v->value[ci]){
            if(!quant||!v->unit[ci]||strcmp(v->unit[ci],unit)||v->number[ci]!=number)v->conflict[ci]=true;
            free(unit);
        }else{v->value[ci]=x;v->unit[ci]=unit;if(quant)v->number[ci]=number;}
    }
    if(na<2)goto done; /* let ordinary dialogue ask for missing alternatives */
    out->handled=true;
    size_t complete=0;
    for(size_t i=0;i<na;i++){
        a[i].complete=true;for(size_t j=0;j<nc;j++)if(!a[i].value[j]||!a[i].unit[j]||a[i].conflict[j])a[i].complete=false;
        if(a[i].complete)complete++;
    }
    bool units=true;
    for(size_t i=1;i<na;i++)for(size_t j=0;j<nc;j++)if(a[i].unit[j]&&a[0].unit[j]&&strcmp(a[i].unit[j],a[0].unit[j]))units=false;
    if(!ambiguous&&!truncated&&units&&complete==na)
        for(size_t i=0;i<na;i++)for(size_t j=0;j<na;j++)if(i!=j&&dominates(&a[j],&a[i],c,nc))a[i].dominated=true;
    size_t survivors=0,winner=0;for(size_t i=0;i<na;i++)if(!a[i].dominated){survivors++;winner=i;}
    bool definite=!ambiguous&&!truncated&&units&&complete==na&&survivors==1;
    if(definite)for(size_t i=0;i<na;i++)if(i!=winner&&!dominates(&a[winner],&a[i],c,nc))definite=false;
    if(definite)ok=cb_fmt(&result,en?"I would choose %s under the criteria you specified.":"指定された判断基準なら、%sを選ぶのが合理的です。",kb_label(k,"entity",a[winner].name,en));
    else if(ambiguous||truncated||!units||complete<na)ok=cb_add(&result,en?"I cannot choose reliably yet: a criterion or a comparable value is missing, inconsistent or expressed in incompatible units.":"判断基準または比較値に不足・競合・単位の不一致があるので、まだ一つには決められません。");
    else ok=cb_add(&result,en?"There is no uniquely better alternative across the stated criteria.":"挙げられた判断基準すべてで一方が優れるとは限りません。");
    for(size_t j=0;j<nc&&ok;j++){
        const char *label=kb_label(k,"relation",c[j].relation,en);
        ok=cb_fmt(&result,en?"\n\nFor %s (%s), ":"\n\n%s（%s方を優先）では、",label,c[j].maximize?(en?"higher is better":"大きい"):(en?"lower is better":"小さい"));
        for(size_t i=0;i<na&&ok;i++){
            Alternative *v=&a[i];const char *name=kb_label(k,"entity",v->name,en);
            ok=cb_fmt(&result,en?"%s%s: %s":"%s%sは%s",i?(en?"; ":"、"):"",name,v->conflict[j]?(en?"conflicting values":"値が競合"):v->value[j]?v->value[j]->value:(en?"unknown":"未確認"));
            for(size_t x=0;x<f.count&&ok;x++)if(same(f.facts[x].subject,v->name)&&same(f.facts[x].relation,c[j].relation))ok=doc_add(&doc,f.facts[x].document);
        }
        if(ok)ok=cb_add(&result,en?".":"。");
    }
    if(ok&&definite)ok=cb_add(&result,en?"\n\nThe selected option is no worse on any stated criterion and strictly improves at least one over every remaining option. This is conditional on the supplied values; other criteria may change the choice.":"\n\nこの案は提示された全基準で他案以上であり、各他案に対して少なくとも一つの基準で優れています。ここにない条件が加われば、選択は変わります。");
    else if(ok&&complete==na&&units&&!ambiguous&&!truncated)ok=cb_add(&result,en?"\n\nTo narrow the choice, tell me which criterion takes precedence or what trade-off you can accept. I have not assigned your priorities for you.":"\n\n選択を絞るには、どの基準を優先するか、またはどこまでの不利を許容できるかを決める必要があります。勝手に優先度を設定していません。");
    for(size_t i=g->count;i>0&&ok;i--){
        const MeaningRecord *r=&g->records[i-1];
        if(!r->withdrawn&&r->english==en&&g->turn-r->turn<=8)
            for(size_t j=0;j<nc;j++)if(chat_contains(r->source,kb_label(k,"relation",c[j].relation,en))){ok=doc_add(&doc,r->source);break;}
    }
    if(ok)ok=doc_add(&doc,input)&&meaning_answer_add(out,&result,&doc);
    out->complete=definite&&out->count>0&&!out->truncated;
done:
    free(result.s);free(doc.s);
    for(size_t i=0;i<na;i++)alternative_free(&a[i]);
    for(size_t i=0;i<nc;i++)free(c[i].relation);
    kb_close(&f);if(!ok)meaning_answer_free(out);return ok;
}
