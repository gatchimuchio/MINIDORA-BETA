/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
static bool at(const char *s,const char *p){
    while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;
}
static bool end(const char *s,const char *p){size_t n=strlen(s),m=strlen(p);return n>=m&&at(s+n-m,p);}
static bool cut(char *s,const char *p){if(!end(s,p))return false;s[strlen(s)-strlen(p)]=0;return true;}
static void trim(char *s){char *v=chat_trim(s);if(v){memmove(s,v,strlen(v)+1);free(v);}}
static const char *loc(const char *s,const char *p){for(;*s;s++)if(at(s,p))return s;return NULL;}
static bool any(const char *s,const char *const *p,size_t n){for(size_t i=0;i<n;i++)if(chat_ascii_word_match(s,p[i]))return true;return false;}
void ground_question_free(GroundQuestion *q){free(q->target);*q=(GroundQuestion){0};}
bool ground_public_scope(const char *s){
    /* A conservative additional boundary for public explanatory search.
       No conversation reference, first-person problem, quotation, secret,
       supplied passage, or command payload can use this automatic path. */
    const char *const private_words[]={"私","僕","俺","自分","あなた","弊社","社内","秘密","認証","パスワード","個人情報","先ほど","さっき","前の話","これまでの話","その話","この話","i","me","my","mine","our","we","you","your","that","this","password","secret","confidential","private","token","earlier","previous","above","discussion"};
    return strlen(s)<=CHAT_QUERY_MAX&&!strpbrk(s,"\r\n@\"")&&!chat_contains(s,"「")&&!chat_contains(s,"『")&&!chat_contains(s,"資料:")&&!chat_contains(s,"前提:")&&!any(s,private_words,sizeof(private_words)/sizeof(*private_words));
}
bool ground_question(const char *input,GroundQuestion *q){
    *q=(GroundQuestion){0};if(!ground_public_scope(input))return true;
    q->english=chat_is_english(input);char *s=chat_trim(input);if(!s)return false;
    const char *const endmarks[]={"?","？","。","!","."};for(size_t i=0;i<sizeof(endmarks)/sizeof(*endmarks);i++)cut(s,endmarks[i]);
    trim(s);const char *a=s,*z=NULL;
    if(q->english){
        if(at(a,"why ")){q->kind=GROUND_REASON;a+=4;}
        else if(at(a,"how does ")||at(a,"how do ")||at(a,"how can ")||at(a,"how to ")||at(a,"how is ")){q->kind=GROUND_METHOD;a+=4;}
        else if(at(a,"explain ")||at(a,"describe ")){q->kind=GROUND_EXPLAIN;a+=at(a,"explain ")?8:9;}
        if(q->kind==GROUND_REASON||q->kind==GROUND_METHOD){
            const char *const aux[]={"does ","do ","did ","is ","are ","was ","were ","can ","could ","to "};
            for(size_t i=0;i<sizeof(aux)/sizeof(*aux);i++)if(at(a,aux[i])){a+=strlen(aux[i]);break;}
        }
    }else{
        if(at(a,"なぜ")||at(a,"どうして")){q->kind=GROUND_REASON;a+=at(a,"なぜ")?6:12;}
        else if((z=loc(a,"の理由は"))||(z=loc(a,"の原因は"))||(z=loc(a,"のはなぜ")))q->kind=GROUND_REASON;
        else if((z=loc(a,"の仕組みは"))||(z=loc(a,"はどう動く"))||(z=loc(a,"の方法は")))q->kind=GROUND_METHOD;
        else if((z=loc(a,"について説明して"))||(z=loc(a,"について解説して"))||(z=loc(a,"を詳しく教えて")))q->kind=GROUND_EXPLAIN;
        if(q->kind==GROUND_REASON&&!z){
            const char *const tails[]={"のですか","んですか","なのか","のか","なの","の"};
            for(size_t i=0;i<sizeof(tails)/sizeof(*tails);i++)if(end(a,tails[i])){z=a+strlen(a)-strlen(tails[i]);break;}
        }
    }
    if(q->kind!=GROUND_NONE){
        q->target=chat_slice(a,z?(size_t)(z-a):strlen(a));if(!q->target){free(s);return false;}
        trim(q->target);if(!*q->target){ground_question_free(q);}
    }
    free(s);return true;
}
/* Open-vocabulary content units: Latin words, contiguous kanji/katakana
 * runs and numeric literals. Function words do not count as topical
 * evidence. This is a conservative alignment, not a semantic-equivalence
 * proof. Word order is preserved to avoid reversing subject/object. */
#define TERMS_MAX 48
typedef struct {char *v[TERMS_MAX];unsigned role[TERMS_MAX];size_t n;} Terms;
static void terms_free(Terms *t){for(size_t i=0;i<t->n;i++)free(t->v[i]);*t=(Terms){0};}
static uint32_t cp(const unsigned char **p){
    const unsigned char *s=*p;uint32_t c=*s++;size_t n=0;
    if(c>=0xc2&&c<0xe0){c&=31;n=1;}else if(c>=0xe0&&c<0xf0){c&=15;n=2;}else if(c>=0xf0){c&=7;n=3;}
    for(size_t i=0;i<n&&*s;i++)c=(c<<6)|(*s++&63u);
    *p=s;return c;
}
static int kind(uint32_t c){
    if(c<128&&isalnum((unsigned char)c))return 1;
    if((c>=0x3400&&c<=0x9fff)||c==0x3005)return 2;
    if((c>=0x30a0&&c<=0x30ff)||c==0xff70)return 3;
    return 0;
}
static bool stop(const char *s){
    const char *const words[]={"a","an","the","is","are","was","were","be","been","being","do","does","did","of","to","in","on","at","for","and","or","as","by","from","how","why","what","which","who","can","could","would","should","will","it","they","that","this","with","about","please","explain","describe"};
    for(size_t i=0;i<sizeof(words)/sizeof(*words);i++)if(chat_equal(s,words[i]))return true;
    return false;
}
static bool terms(const char *s,Terms *t){
    *t=(Terms){0};const unsigned char *p=(const unsigned char*)s;
    while(*p&&t->n<TERMS_MAX){
        const unsigned char *a=p;uint32_t c=cp(&p);int k=kind(c);if(!k)continue;
        while(*p){const unsigned char *next=p;uint32_t z=cp(&next);if(kind(z)!=k)break;p=next;}
        char *v=chat_slice((const char*)a,(size_t)(p-a));if(!v){terms_free(t);return false;}
        if(stop(v)){free(v);continue;}
        t->v[t->n]=v;
        /* Preserve overt Japanese case particles following a content unit:
           matching the same nouns in the opposite roles cannot establish
           the requested relation. は and が are grouped for this limited
           topic/subject alignment, but を/に/から stay distinct. */
        const char *tail=(const char*)p;
        t->role[t->n]=at(tail,"は")||at(tail,"が")?1u:at(tail,"を")?2u:at(tail,"に")?3u:at(tail,"から")?4u:at(tail,"まで")?5u:0u;
        t->n++;
    }return true;
}
static bool term_match(const char *a,const char *b){
    if(chat_equal(a,b))return true;
    size_t n=strlen(a),m=strlen(b);
    if((unsigned char)*a>=128||(unsigned char)*b>=128)return false;
    if(n>=3&&m==n+1&&b[m-1]=='s'&&at(b,a))return true;
    if(m>=3&&n==m+1&&a[n-1]=='s'&&at(a,b))return true;
    if(n>=3&&m==n+2&&end(b,"es")&&at(b,a))return true;
    if(m>=3&&n==m+2&&end(a,"es")&&at(a,b))return true;
    return false;
}
static bool negated(const char *s,bool en){
    const char *const ja[]={"ない","ません","なく","ずに"},*const english[]={"not","never","without","cannot","n't"};
    return en?(any(s,english,sizeof(english)/sizeof(*english))||chat_contains(s,"n't")):any(s,ja,sizeof(ja)/sizeof(*ja));
}
/* Full ordered matches (at least two units or equal surface text) support
 * a scoped answer candidate. Mere lexical overlap can select an excerpt,
 * but is not used to assert a causal or procedural relation. */
static bool alignment(const char *target,const char *value,bool en,size_t *score,bool *direct){
    *score=0;*direct=false;if(!target||!value)return true;
    if(negated(target,en)!=negated(value,en))return true;
    if(chat_equal(target,value)){*score=1000;*direct=true;return true;}
    Terms a={0},b={0};if(!terms(target,&a)||!terms(value,&b)){terms_free(&a);terms_free(&b);return false;}
    size_t n=0,begin=0;
    for(size_t i=0;i<a.n;i++){
        for(size_t j=begin;j<b.n;j++)if(term_match(a.v[i],b.v[j])&&(!a.role[i]||!b.role[j]||a.role[i]==b.role[j])){n++;begin=j+1;break;}
    }
    *score=n*10;
    /* Exact sequence or an aligned complete focus with a small number of
       additional context units. This must not be confused with proof. */
    *direct=a.n>=2&&n==a.n&&b.n<=a.n+2;
    if(*direct)*score+=100;
    terms_free(&a);terms_free(&b);return true;
}
static void item_free(GroundItem *i){free(i->text);free(i->origin);free(i->document);*i=(GroundItem){0};}
void ground_answer_free(GroundAnswer *a){for(size_t i=0;i<a->count;i++)item_free(&a->items[i]);*a=(GroundAnswer){0};}
static bool candidate(const GroundQuestion *q,const ConvFrame *f,const SearchHit *hit,GroundItem *best){
    if(f->english!=q->english)return true;
    const char *focus=NULL;
    if(q->kind==GROUND_REASON&&f->relation==CV_REASON)focus=f->right;
    else if(q->kind==GROUND_METHOD&&f->relation==CV_PURPOSE)focus=f->left;
    else if(q->kind==GROUND_METHOD&&f->relation==CV_CONDITION)focus=f->right;
    else if(q->kind==GROUND_EXPLAIN&&f->relation==CV_REPORT)focus=f->left;
    else if(q->kind==GROUND_EXPLAIN&&f->right)focus=f->right;
    if(!focus)return true;
    size_t score=0;bool direct=false;if(!alignment(q->target,focus,q->english,&score,&direct))return false;
    /* An explanatory relation is reported only if its focus has an
       aligned content sequence. Unrelated causes in the same search result
       do not qualify. */
    if(!direct||score<=best->score)return true;
    ChatBuf b={0};bool en=q->english;
    if(f->relation==CV_REASON)cb_fmt(&b,en?"The source explains \"%s\" as a result of \"%s\".":"取得資料では「%s」の理由として「%s」が示されています。",f->right,f->left);
    else if(f->relation==CV_PURPOSE)cb_fmt(&b,en?"The source describes \"%s\" as a way to achieve \"%s\".":"取得資料では「%s」という目的に対する手段として「%s」が示されています。",en?f->right:f->left,en?f->left:f->right);
    else if(f->relation==CV_CONDITION)cb_fmt(&b,en?"The source states the condition \"%s\" for \"%s\".":"取得資料では「%s」の条件として「%s」が示されています。",en?f->left:f->right,en?f->right:f->left);
    else cb_fmt(&b,en?"The source states: %s":"取得資料の説明では、%s",f->document);
    GroundItem i={cb_take(&b),chat_dup(hit->url),chat_dup(f->document),score,direct};
    if(!i.text||!i.origin||!i.document){item_free(&i);return false;}
    if(strlen(i.text)>CHAT_TEXT_MAX||strlen(i.document)>CHAT_TEXT_MAX){item_free(&i);return true;}
    item_free(best);*best=i;return true;
}
bool ground_collect(const Knowledge *k,const GroundQuestion *q,const SearchResults *hits,GroundAnswer *a){
    *a=(GroundAnswer){0};ConvContext empty={0};
    for(size_t i=0;i<hits->count&&a->count<GROUND_MAX;i++){
        const SearchHit *h=&hits->hits[i];if(!h->snippet||!h->url||!*h->url)continue;
        char *parts[64]={0};size_t n=lang_sentences(h->snippet,parts,64);GroundItem best={0};bool ok=true;
        for(size_t j=0;j<n&&ok;j++){
            if(chat_contains(parts[j],"...")||chat_contains(parts[j],"…")||chat_contains(parts[j],"?")||chat_contains(parts[j],"？"))continue;
            ConvPlan p={0};ok=conv_parse(k,parts[j],&empty,&p);
            if(ok&&p.handled&&p.act==CV_RESPOND&&!p.ambiguous)for(size_t z=0;z<p.count&&ok;z++)ok=candidate(q,&p.frames[z],h,&best);
            conv_free(&p);
        }
        for(size_t j=0;j<n;j++)free(parts[j]);
        if(!ok){item_free(&best);ground_answer_free(a);return false;}
        if(best.text)a->items[a->count++]=best;
    }
    /* Source descriptions are presented as observations; completeness
       here is an answer relation being found, not independent truth. */
    a->complete=a->count>0&&q->kind!=GROUND_EXPLAIN;
    if(!synthesis_expand(k,q,hits,a)){ground_answer_free(a);return false;}
    return true;
}

bool ground_local(const Knowledge *k,const ConvPlan *p,SemPlan *checks){
    *checks=(SemPlan){0};checks->english=p->english;
    if(p->contextual||p->ambiguous)return true;
    for(size_t i=0;i<p->count&&checks->count<SEM_MAX;i++){
        const ConvFrame *f=&p->frames[i];
        if(f->relation!=CV_REPORT&&f->relation!=CV_ATTITUDE)continue;
        Knowledge supplied={0};
        if(!passage_fact(k,&supplied,f->left)){kb_close(&supplied);continue;}
        for(size_t j=0;j<supplied.count&&checks->count<SEM_MAX;j++){
            const Fact *claim=&supplied.facts[j];bool have=false;
            for(size_t z=0;z<k->count;z++){
                const Fact *v=&k->facts[z];if(v->user||!chat_equal(v->subject,claim->subject))continue;
                if(chat_equal(v->relation,claim->relation)){have=true;break;}
                size_t n=strlen(claim->relation);
                if(p->english&&at(v->relation,claim->relation)&&chat_equal(v->relation+n,"・英語表現")){have=true;break;}
            }
            if(!have)continue;
            SemFrame *fr=&checks->frames[checks->count];fr->op=SEM_VERIFY;
            fr->subject=chat_dup(claim->subject);fr->relation=chat_dup(claim->relation);fr->expected=chat_dup(claim->value);
            if(!fr->subject||!fr->relation||!fr->expected){checks->count++;kb_close(&supplied);sem_plan_free(checks);return false;}
            if(!p->english&&!end(fr->expected,"んだ")&&!end(fr->expected,"いだ"))cut(fr->expected,"だ");
            checks->count++;
        }
        kb_close(&supplied);
    }
    checks->handled=checks->count>0;return true;
}
