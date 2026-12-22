/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#define SYN_MAX 48
typedef struct {char *a,*b,*doc;const char *url;} Link;
typedef struct {Fact f;const char *url;} Property;
static bool same(const char *a,const char *b){return a&&b&&chat_equal(a,b);}
static bool exact(const Knowledge *k,const char *a,const char *b,bool en){
    char *x=meaning_key(a),*y=meaning_key(b);bool yes=same(x,y);free(x);free(y);
    if(yes)return true;
    Concept left={0},right={0};MeaningGraph empty={0};
    yes=concept_parse(k,&empty,a,en,&left)&&concept_parse(k,&empty,b,en,&right)&&left.structured&&right.structured&&!left.ambiguous&&!right.ambiguous&&concept_equal(&left,&right);
    concept_free(&left);concept_free(&right);return yes;
}
static bool source_bound(const char *s){
    const char *const words[]={"it","its","they","their","this","that","these","those","he","she","his","her","それ","これ","その","この","彼","同物"};
    for(size_t i=0;i<sizeof(words)/sizeof(*words);i++)if(chat_ascii_word_match(s,words[i]))return true;
    return false;
}
static bool safe_statement(const char *s){
    const char *const invalid[]={"...","…","?","？"," may "," might "," could "," possibly ","かもしれ","可能性が","だろう","例えば","for example"};
    for(size_t i=0;i<sizeof(invalid)/sizeof(*invalid);i++)if(chat_contains(s,invalid[i]))return false;
    return true;
}
static void link_free(Link *p){free(p->a);free(p->b);free(p->doc);}
static void property_free(Property *p){free(p->f.subject);free(p->f.relation);free(p->f.value);free(p->f.document);}
static bool replace(GroundAnswer *a,ChatBuf *text,ChatBuf *doc,const char *url,bool complete){
    char *v=cb_take(text),*d=cb_take(doc),*u=chat_dup(url);
    if(!v||!d||!u){free(v);free(d);free(u);return false;}
    if(strlen(v)>CHAT_TEXT_MAX||strlen(d)>CHAT_TEXT_MAX){free(v);free(d);free(u);return true;}
    ground_answer_free(a);a->items[0]=(GroundItem){v,u,d,1000,true};a->count=1;a->complete=complete;return true;
}
static bool cite(ChatBuf *b,ChatBuf *doc,const char *source,const char *url,bool en){
    return cb_fmt(b,en?" [%s]":"（出典: %s）",url)&&cb_fmt(doc,"%s\n%s\n",url,source);
}
static bool chain(const Knowledge *k,const GroundQuestion *q,Link *links,size_t n,GroundAnswer *a){
    /* Start from the directly aligned source selected by the existing
       grounding module. Never infer direction from topical overlap. */
    if(a->count!=1)return true;
    size_t path[8],len=0;
    for(size_t i=0;i<n;i++)if(same(links[i].doc,a->items[0].document)&&same(links[i].url,a->items[0].origin)){
        path[len++]=i;break;
    }
    if(!len)return true;
    while(len<sizeof(path)/sizeof(*path)){
        size_t next=n;
        for(size_t i=0;i<n;i++){
            bool used=false;for(size_t j=0;j<len;j++)if(path[j]==i||exact(k,links[path[j]].b,links[i].a,q->english))used=true;
            if(used||source_bound(links[i].b)||source_bound(links[path[len-1]].a)||!exact(k,links[i].b,links[path[len-1]].a,q->english))continue;
            if(next!=n&&!exact(k,links[next].a,links[i].a,q->english)){next=n;break;}
            next=i;
        }
        if(next==n)break;
        path[len++]=next;
    }
    if(len<2)return true;
    ChatBuf b={0},d={0};bool ok=true;
    for(size_t j=len;j>0&&ok;j--){
        Link *l=&links[path[j-1]];TextPlan p={0};p.english=q->english;
        if(j!=len)ok=cb_add(&b,q->english?"\nThis links to the next statement: ":"\nこの説明と接続する次の記述は、");
        if(ok)ok=textplan_push(&p,TP_CAUSE,l->a,l->b,false)&&textplan_render(&p,&b)&&cite(&b,&d,l->doc,l->url,q->english);
    }
    if(ok)ok=cb_add(&b,q->english?"\nThe links form an explanatory chain in the source statements, not an independently established causal proof.":"\nこれらは資料が述べる因果関係を接続した説明であり、因果関係を独立に実証したものではありません。");
    if(ok)ok=replace(a,&b,&d,links[path[0]].url,true);
    free(b.s);free(d.s);return ok;
}
/* Direct subject-bound descriptions complement possessive properties.
   The grammatical subject must be the requested entity, not merely a
   related term. Untrusted statements remain attributed observations. */
static bool prefix(const char *s,const char *p){
    while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}
    return true;
}
static int description_role(const Knowledge *k,const GroundQuestion *q,const char *sentence){
    const char *s=sentence;const char *target=q->target;size_t n=strlen(target);
    if(q->english&&prefix(s,"the "))s+=4;
    if(!prefix(s,target))return 0;
    const char *tail=s+n;
    if(q->english){
        const char *const define[]={" is "," are "," refers to "," means "};
        const char *const describe[]={" consists of "," contains "," uses "," provides "," produces "," operates "," works "," functions "," allows "," includes "," supports "," requires "," helps "," enables "," converts "," measures "," stores "," connects "," reduces "," increases "};
        for(size_t i=0;i<sizeof(define)/sizeof(*define);i++)if(prefix(tail,define[i])&&tail[strlen(define[i])])return 2;
        for(size_t i=0;i<sizeof(describe)/sizeof(*describe);i++)if(prefix(tail,describe[i])&&tail[strlen(describe[i])])return 1;
    }else{
        if(prefix(tail,"とは")&&tail[strlen("とは")])return 2;
        if(prefix(tail,"は")&&tail[3]&&!chat_contains(tail,"してください")&&!chat_contains(tail,"しなさい")){
            if(chat_contains(tail,"である")||chat_contains(tail,"です"))return 2;
            return 1;
        }
    }
    EventFrame f={0};int role=0;
    if(event_parse(k,sentence,&f)&&f.ask==-2&&!f.modal&&f.role[EV_AGENT]&&same(kb_alias(k,"entity",q->target),f.role[EV_AGENT]))role=1;
    event_frame_free(&f);return role;
}
static bool add_description(const Knowledge *k,const GroundQuestion *q,const SearchHit *h,const char *sentence,Property *p,bool *added){
    *added=false;int role=description_role(k,q,sentence);if(!role)return true;
    p->f=(Fact){chat_dup(kb_alias(k,"entity",q->target)),chat_dup(role==2?"@description-definition":"@description-detail"),chat_dup(sentence),NULL,chat_dup(sentence),false};p->url=h->url;*added=true;
    return p->f.subject&&p->f.relation&&p->f.value&&p->f.document;
}
static bool describes(const Fact *f){return prefix(f->relation,"@description-");}
static bool opposite_description(const Fact *a,const Fact *b,bool en){
    bool an=false,bn=false;char *x=meaning_assertion_key(a->value,en,&an),*y=meaning_assertion_key(b->value,en,&bn);
    bool opposite=an!=bn&&same(x,y);free(x);free(y);return opposite;
}
static bool properties(const Knowledge *k,const GroundQuestion *q,Property *props,size_t n,GroundAnswer *a){
    size_t indices[12],count=0;bool conflict=false;
    const char *subject=kb_alias(k,"entity",q->target);
    for(size_t i=0;i<n&&count<12;i++){
        Fact *f=&props[i].f;if(!same(subject,f->subject))continue;
        bool duplicate=false;
        for(size_t j=0;j<count;j++){
            Fact *v=&props[indices[j]].f;
            if(!same(v->relation,f->relation))continue;
            if(same(v->value,f->value)){duplicate=true;break;}
            if(!describes(f)||opposite_description(v,f,q->english))conflict=true;
        }
        if(!duplicate)indices[count++]=i;
    }
    if(!count)return true;
    ChatBuf b={0},d={0};bool ok=cb_fmt(&b,q->english?"The retrieved sources describe %s as follows.":"取得資料から%sについて説明します。",q->target);
    size_t description_count=0;bool definition=false;
    /* Definition, behavior and measured attributes are independent
       discourse roles. Group them irrespective of result order. */
    for(int phase=0;phase<3&&ok;phase++)for(size_t j=0;j<count&&ok;j++){
        Property *p=&props[indices[j]];Fact *f=&p->f;
        int role=same(f->relation,"@description-definition")?0:same(f->relation,"@description-detail")?1:2;
        if(role!=phase)continue;
        if(role<2){
            definition|=role==0;description_count++;
            ok=cb_fmt(&b,"\n%s",f->value)&&cite(&b,&d,f->document,p->url,q->english);
        }else{
            const char *relation=kb_label(k,"relation",f->relation,q->english);
            ok=cb_fmt(&b,q->english?"\n%s: %s.":"\n%sは%s。",relation,f->value)&&cite(&b,&d,f->document,p->url,q->english);
        }
    }
    if(ok&&conflict)ok=cb_add(&b,q->english?"\nThe sources give different values or opposing descriptions of the same property. Their scope and conditions need to be checked before selecting an answer.":"\n同じ属性に異なる値または相反する記述が示されています。条件と適用範囲を確認するまでは一つに確定できません。");
    if(ok)ok=replace(a,&b,&d,props[indices[0]].url,!conflict&&definition&&count>=2&&description_count>0); /* supported overview, not exhaustive knowledge */
    free(b.s);free(d.s);return ok;
}
bool synthesis_expand(const Knowledge *k,const GroundQuestion *q,const SearchResults *hits,GroundAnswer *a){
    if(q->kind!=GROUND_REASON&&q->kind!=GROUND_EXPLAIN)return true;
    Link links[SYN_MAX]={0};Property props[SYN_MAX]={0};size_t nl=0,np=0;bool ok=true;ConvContext empty={0};
    for(size_t i=0;i<hits->count&&ok;i++){
        const SearchHit *h=&hits->hits[i];if(!h->snippet||!h->url||!*h->url)continue;
        char *parts[64]={0};size_t n=lang_sentences(h->snippet,parts,64);
        for(size_t j=0;j<n&&ok;j++){
            if(!safe_statement(parts[j])||chat_is_english(parts[j])!=q->english)continue;
            if(q->kind==GROUND_REASON&&nl<SYN_MAX){
                ConvPlan p={0};ok=conv_parse(k,parts[j],&empty,&p);
                if(ok&&p.handled&&!p.ambiguous&&p.act==CV_RESPOND)for(size_t z=0;z<p.count&&nl<SYN_MAX;z++){
                    const ConvFrame *f=&p.frames[z];if(f->relation!=CV_REASON||!f->left||!f->right||f->negative)continue;
                    Link *l=&links[nl++];l->a=chat_dup(f->left);l->b=chat_dup(f->right);l->doc=chat_dup(f->document);l->url=h->url;
                    if(!l->a||!l->b||!l->doc){ok=false;break;}
                }
                conv_free(&p);
            }else if(q->kind==GROUND_EXPLAIN&&np<SYN_MAX){
                Knowledge supplied={0};
                if(passage_fact(k,&supplied,parts[j]))for(size_t z=0;z<supplied.count&&np<SYN_MAX;z++){
                    Fact *f=&supplied.facts[z];Property *p=&props[np++];
                    p->f=(Fact){chat_dup(f->subject),chat_dup(f->relation),chat_dup(f->value),NULL,chat_dup(f->document),false};p->url=h->url;
                    if(!p->f.subject||!p->f.relation||!p->f.value||!p->f.document){ok=false;break;}
                }
                bool property=supplied.count>0;kb_close(&supplied);
                if(ok&&!property&&np<SYN_MAX){
                    bool added=false;ok=add_description(k,q,h,parts[j],&props[np],&added);if(added)np++;
                }
            }
        }
        for(size_t j=0;j<n;j++)free(parts[j]);
    }
    if(ok)ok=q->kind==GROUND_REASON?chain(k,q,links,nl,a):properties(k,q,props,np,a);
    for(size_t i=0;i<nl;i++)link_free(&links[i]);
    for(size_t i=0;i<np;i++)property_free(&props[i]);
    return ok;
}
