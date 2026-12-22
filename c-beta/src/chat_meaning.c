/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
static bool at(const char *s,const char *p){
    while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}
    return true;
}
static bool end(const char *s,const char *p){size_t n=strlen(s),m=strlen(p);return n>=m&&at(s+n-m,p);}
static bool cut(char *s,const char *p){if(!end(s,p))return false;s[strlen(s)-strlen(p)]=0;return true;}
static const char *loc(const char *s,const char *p){for(;*s;s++)if(at(s,p))return s;return NULL;}
static void trim(char *s){char *v=chat_trim(s);if(v){memmove(s,v,strlen(v)+1);free(v);}}
char *meaning_key(const char *s){
    if(!s)return NULL;
    char *v=chat_trim(s);if(!v)return NULL;
    const char *const punctuation[]={"。","？","！","、",".","?","!",","};
    bool changed=true;
    while(changed){changed=false;for(size_t i=0;i<sizeof(punctuation)/sizeof(*punctuation);i++)if(cut(v,punctuation[i])){trim(v);changed=true;break;}}
    /* Only remove explicitly separable politeness suffixes. In particular
       the final kana of a Japanese verb is never blindly removed. */
    if(end(v,"です")&&!end(v,"のです")&&!end(v,"んです"))cut(v,"です");
    else if(end(v,"である"))cut(v,"である");
    trim(v);
    const char *const suffix[]={"ていませんでした","ていません","ていました","ています","でありません","ではありません","でございます","くありません","なります","あります","できます","すみません"};
    const char *const base[]={"ていなかった","ていない","ていた","ている","でない","ではない","である","くない","なる","ある","できる","すみません"};
    for(size_t i=0;i<sizeof(suffix)/sizeof(*suffix);i++)if(end(v,suffix[i])){
        ChatBuf b={0};cb_addn(&b,v,strlen(v)-strlen(suffix[i]));cb_add(&b,base[i]);char *x=cb_take(&b);
        if(!x){free(v);return NULL;}free(v);v=x;break;
    }
    if(chat_is_english(v)){
        const char *const from[]={"isn't ","aren't ","wasn't ","weren't ","doesn't ","don't ","didn't ","can't ","couldn't ","won't ","shouldn't "};
        const char *const to[]={"is not ","are not ","was not ","were not ","does not ","do not ","did not ","cannot ","could not ","will not ","should not "};
        /* A quoted utterance is not rewritten. */
        if(!strchr(v,'"')&&!chat_contains(v,"“"))for(size_t i=0;i<sizeof(from)/sizeof(*from);i++)if(chat_contains(v,from[i])){
            char *x=chat_replace(v,from[i],to[i]);if(!x){free(v);return NULL;}free(v);v=x;
        }
    }
    return v;
}
static void record_free(MeaningRecord *r){free(r->left);free(r->right);free(r->source);free(r->literal);*r=(MeaningRecord){0};}
void meaning_graph_free(MeaningGraph *g){
    if(!g)return;
    for(size_t i=0;i<g->count;i++)record_free(&g->records[i]);
    free(g->focus);*g=(MeaningGraph){0};
}
void meaning_answer_free(MeaningAnswer *a){
    for(size_t i=0;i<a->count;i++){free(a->items[i].text);free(a->items[i].document);}
    *a=(MeaningAnswer){0};
}
static bool active(const MeaningRecord *r,bool en){return !r->withdrawn&&r->english==en;}
static bool same(const char *a,const char *b){return a&&b&&chat_equal(a,b);}
static bool store(MeaningGraph *g,MeaningRelation rel,const char *left,const char *right,const char *source,const char *literal,bool neg,bool en){
    char *a=meaning_key(left),*b=right?meaning_key(right):NULL,*doc=chat_dup(source);
    if(!a||!doc||(right&&!b)){free(a);free(b);free(doc);return false;}
    if(!*a||(b&&!*b)||(b&&same(a,b))){free(a);free(b);free(doc);return true;}
    for(size_t i=0;i<g->count;i++){
        const MeaningRecord *r=&g->records[i];
        if(active(r,en)&&r->relation==rel&&r->negative==neg&&same(a,r->left)&&
           ((!b&&!r->right)||same(b,r->right))&&same(doc,r->source)){
            free(a);free(b);free(doc);return true;
        }
    }
    if(g->count==MEAN_MAX){
        record_free(&g->records[0]);memmove(g->records,g->records+1,(MEAN_MAX-1)*sizeof(g->records[0]));g->count--;
    }
    char *raw=literal?chat_dup(literal):NULL;
    if(literal&&!raw){free(a);free(b);free(doc);return false;}
    g->records[g->count++]=(MeaningRecord){a,b,doc,raw,rel,g->turn,neg,en,false};return true;
}
/* Normalize explicit opposite copulas for discourse audit only. This is not
 * verb lemmatization, nor a licence to merge positive and negative condition
 * operands. Preserve all other syntax, including subject and time. */
char *meaning_assertion_key(const char *s,bool en,bool *neg){
    char *v=meaning_key(s);if(!v)return NULL;
    *neg=false;
    if(en){
        const char *ops[]={" is not "," are not "," was not "," were not "," does not "," do not "," did not "};
        const char *positive[]={" is "," are "," was "," were "," does "," do "," did "};
        for(size_t i=0;i<sizeof(ops)/sizeof(*ops);i++)if(loc(v,ops[i])){
            if(loc(v," not only ")||loc(v," not just "))return v;
            char *p=chat_replace(v,ops[i],positive[i]);free(v);*neg=true;return p;
        }
    }else{
        const char *const nforms[]={"ていなかった","ていない","できない","しない"};
        const char *const pforms[]={"ていた","ている","できる","する"};
        for(size_t i=0;i<sizeof(nforms)/sizeof(*nforms);i++)if(end(v,nforms[i])){
            ChatBuf b={0};cb_addn(&b,v,strlen(v)-strlen(nforms[i]));cb_add(&b,pforms[i]);char *x=cb_take(&b);free(v);*neg=true;return x;
        }
        const char *ends[]={"ではありません","ではない","じゃない","でない"};
        for(size_t i=0;i<sizeof(ends)/sizeof(*ends);i++)if(cut(v,ends[i])){trim(v);*neg=true;return v;}
        /* A final copular だ may be part of a past verb, e.g. 読んだ.
           Remove it only in a simple explicit nominal copula. */
        if(end(v,"だ")&&loc(v,"は")&&!end(v,"んだ")&&!end(v,"いだ"))cut(v,"だ");
    }
    return v;
}
static bool assertion_store(MeaningGraph *g,const ConvFrame *f){
    bool negative=false;char *p=infer_has_connective(f->left,f->english)?meaning_key(f->left):meaning_assertion_key(f->left,f->english,&negative);if(!p)return false;
    bool ok=store(g,ME_ASSERT,p,NULL,f->document,f->left,negative,f->english);free(p);return ok;
}
static bool classify(ConvRelation r,MeaningRelation *out){
    switch(r){
    case CV_REASON:*out=ME_CAUSE;return true;
    case CV_CONDITION:*out=ME_IF;return true;
    case CV_PRIORITY:*out=ME_PRIORITY;return true;
    case CV_DISTINCTION:*out=ME_DISTINCT;return true;
    case CV_PURPOSE:*out=ME_PURPOSE;return true;
    case CV_CONTRAST:*out=ME_CONTRAST;return true;
    case CV_RESTATE:*out=ME_RESTATE;return true;
    case CV_REFERENCE:*out=ME_REFERENCE;return true;
    case CV_EQUIVALENCE:*out=ME_EQUIVALENT;return true;
    case CV_SEQUENCE:*out=ME_SEQUENCE;return true;
    case CV_SCOPE:*out=ME_SCOPE;return true;
    case CV_NORM:*out=ME_NORM;return true;
    case CV_ATTITUDE:case CV_PREFERENCE:case CV_INTENTION:case CV_FEELING:*out=ME_POSITION;return true;
    default:return false;
    }
}
/* Accept only the relations whose interpretation was accepted by the
 * original decision interface. Derived edges are computed afresh rather
 * than being inserted as independent observations. */
bool meaning_accept(MeaningGraph *g,const ConvPlan *p,const char *input){
    (void)input;
    if(p->act==CV_STOP||p->act==CV_SWITCH){meaning_graph_free(g);if(p->contextual||!p->count)return true;}
    if(p->act==CV_CORRECT){
        for(size_t i=0;i<g->count;i++)if(g->records[i].turn==g->turn)g->records[i].withdrawn=true;
        free(g->focus);g->focus=NULL;
    }
    if(p->contextual||p->ambiguous)return true;
    if(g->turn==SIZE_MAX){meaning_graph_free(g);}
    g->turn++;
    for(size_t i=0;i<p->count;i++){
        const ConvFrame *f=&p->frames[i];MeaningRelation r;
        if(f->relation==CV_REPORT){if(!assertion_store(g,f))return false;}
        else if(classify(f->relation,&r)){
            if(!store(g,r,f->left,f->right,f->document,NULL,f->negative,f->english))return false;
        }else continue;
        const char *focus=f->right?f->right:f->left;
        char *v=meaning_key(focus);if(!v)return false;
        free(g->focus);g->focus=v;g->focus_english=f->english;
    }
    return true;
}
bool meaning_answer_add(MeaningAnswer *a,ChatBuf *out,ChatBuf *doc){
    char *s=cb_take(out),*d=cb_take(doc);
    if(!s||!d){free(s);free(d);return false;}
    if(!*s||!*d||strlen(s)>CHAT_TEXT_MAX||strlen(d)>CHAT_TEXT_MAX||a->count==MEAN_RESULTS){a->truncated=true;free(s);free(d);return true;}
    for(size_t i=0;i<a->count;i++){
        if(same(a->items[i].text,s)){free(s);free(d);return true;}
        /* Two conclusions can depend on the identical provenance bundle.
           Keep them in one evidence coordinate; the HDS document identity
           must not assign different target vocabularies to the same ID. */
        if(same(a->items[i].document,d)){
            if(strlen(a->items[i].text)+strlen(s)+2>CHAT_TEXT_MAX){a->truncated=true;free(s);free(d);return true;}
            ChatBuf b={0};cb_fmt(&b,"%s\n\n%s",a->items[i].text,s);char *joined=cb_take(&b);
            free(s);free(d);if(!joined)return false;
            free(a->items[i].text);a->items[i].text=joined;return true;
        }
    }
    a->items[a->count++]=(MeaningItem){s,d};return true;
}
/* Directed path search. A node is an exact normalized operand, and cycles
 * are visited once. Only a homogeneous chain of conditions is treated as
 * a conditional implication; mixed paths and causal sequences are reported
 * as the user's stated relationships. */
typedef struct {const char *node;int prev,edge;size_t depth;} Visit;
typedef struct {Visit vertices[MEAN_MAX*2+1];size_t n;} Walk;
static bool traversable(const MeaningRecord *r,int relation,bool en){
    return active(r,en)&&r->right&&(relation<0||(int)r->relation==relation);
}
static int find_visit(const Walk *w,const char *s){
    for(size_t i=0;i<w->n;i++)if(same(w->vertices[i].node,s))return (int)i;
    return -1;
}
static void walk(const MeaningGraph *g,const char *start,int relation,bool reverse,bool en,Walk *w){
    *w=(Walk){0};if(!start||!*start)return;
    w->vertices[w->n++]=(Visit){start,-1,-1,0};
    for(size_t i=0;i<w->n;i++)for(size_t j=0;j<g->count;j++){
        const MeaningRecord *r=&g->records[j];if(!traversable(r,relation,en))continue;
        const char *a=reverse?r->right:r->left,*b=reverse?r->left:r->right;
        if(same(a,w->vertices[i].node)&&find_visit(w,b)<0&&w->n<sizeof(w->vertices)/sizeof(*w->vertices)){
            w->vertices[w->n++]=(Visit){b,(int)i,(int)j,w->vertices[i].depth+1};
        }
    }
}
static bool terminal(const MeaningGraph *g,const Walk *w,size_t i,int relation,bool reverse,bool en){
    const char *s=w->vertices[i].node;
    for(size_t j=0;j<g->count;j++){
        const MeaningRecord *r=&g->records[j];if(!traversable(r,relation,en))continue;
        const char *a=reverse?r->right:r->left,*b=reverse?r->left:r->right;
        if(same(a,s)&&!same(a,b)){
            int dest=find_visit(w,b);if(dest<0||w->vertices[(size_t)dest].depth>w->vertices[i].depth)return false;
        }
    }return true;
}
static bool render_link(ChatBuf *b,const MeaningRecord *r,bool en){
    const char *x=r->left,*y=r->right;
    if(!y){
        if(r->relation==ME_ASSERT&&r->negative)return cb_fmt(b,en?"You denied that \"%s\".":"「%s」を否定する発言がありました。",x);
        if(r->relation==ME_SCOPE)return cb_fmt(b,en?"You limited the requirement to %s.":"要求を「%s」に限定しています。",x);
        if(r->relation==ME_NORM)return cb_fmt(b,r->negative?(en?"You did not require \"%s\".":"「%s」を必須とはしていません。"):(en?"You required \"%s\".":"「%s」を必要条件として挙げています。"),x);
        if(r->relation==ME_POSITION)return cb_fmt(b,en?"You expressed the position \"%s\".":"「%s」という立場・希望を示しています。",x);
        return cb_fmt(b,en?"You said \"%s\".":"「%s」という発言がありました。",x);
    }
    switch(r->relation){
    case ME_IF:return cb_fmt(b,en?"If \"%s\", then \"%s\".":"「%s」なら「%s」という条件でした。",x,y);
    case ME_CAUSE:return cb_fmt(b,en?"You gave \"%s\" as the reason for \"%s\".":"「%s」が「%s」の理由として挙げられました。",x,y);
    case ME_PRIORITY:return cb_fmt(b,en?"You put %s below %s in priority.":"「%s」より「%s」を優先する基準でした。",x,y);
    case ME_DISTINCT:return cb_fmt(b,en?"You distinguished %s from %s.":"「%s」と「%s」を区別しています。",x,y);
    case ME_PURPOSE:return cb_fmt(b,en?"The stated goal was %s, and the means was %s.":"目的は「%s」、対応する手段は「%s」です。",x,y);
    case ME_CONTRAST:return cb_fmt(b,en?"You presented %s in contrast to %s.":"「%s」と対比して「%s」を示しています。",x,y);
    case ME_EQUIVALENT:return cb_fmt(b,en?"In this discussion, %s is a name for %s.":"この会話では「%s」は「%s」の別名です。",x,y);
    case ME_RESTATE:return cb_fmt(b,en?"You restated \"%s\" as \"%s\".":"「%s」という話を「%s」と整理し直しました。",x,y);
    case ME_REFERENCE:return cb_fmt(b,en?"You referred to \"%s\" as \"%s\".":"「%s」を指して「%s」と位置付けました。",x,y);
    case ME_SEQUENCE:return cb_fmt(b,en?"You described \"%s\" followed by \"%s\".":"「%s」の後に「%s」という経過を述べました。",x,y);
    case ME_NORM:return cb_fmt(b,en?"You required %s, rather than %s.":"「%s」を求め、「%s」は求めていません。",x,y);
    default:return cb_fmt(b,en?"You linked %s and %s.":"「%s」と「%s」の関係を示しました。",x,y);
    }
}
static bool path_result(const MeaningGraph *g,const Walk *w,size_t point,int relation,bool reverse,MeaningAnswer *a){
    size_t edges[MEAN_MAX],n=0;int i=(int)point;
    while(i>=0&&w->vertices[(size_t)i].prev>=0&&n<MEAN_MAX){
        edges[n++]=(size_t)w->vertices[(size_t)i].edge;i=w->vertices[(size_t)i].prev;
    }
    if(!n)return true;
    if(n>12){a->truncated=true;return true;}
    ChatBuf b={0},doc={0};
    const char *first=reverse?w->vertices[point].node:w->vertices[0].node,*last=reverse?w->vertices[0].node:w->vertices[point].node;
    bool en=a->english;
    if(relation<0){
        int uniform=(int)g->records[edges[0]].relation;
        for(size_t j=1;j<n;j++)if((int)g->records[edges[j]].relation!=uniform){uniform=-1;break;}
        if(uniform==ME_IF||uniform==ME_CAUSE||uniform==ME_PRIORITY)relation=uniform;
    }
    if(relation==ME_IF&&a->application)cb_fmt(&b,en?"Applying the earlier conditions to your new statement \"%s\", the stated premises yield \"%s\".":"今の発言「%s」に、以前の条件を適用すると、「%s」が導かれます。",first,last);
    else if(relation==ME_IF)cb_fmt(&b,en?"Under the conditions you stated, if \"%s\", then \"%s\".":"あなたが示した条件を連結すると、「%s」なら「%s」が導かれます。",first,last);
    else if(relation==ME_CAUSE)cb_fmt(&b,en?"The explanation given in our discussion leads from \"%s\" to \"%s\".":"これまでの発言で示された説明は、「%s」から「%s」に至る関係です。",first,last);
    else if(relation==ME_PRIORITY)cb_fmt(&b,en?"Your stated priorities put \"%s\" ahead of \"%s\".":"会話内で示された優先関係では、「%s」より「%s」が上位です。",en?last:first,en?first:last);
    else cb_fmt(&b,en?"The recorded relationship from \"%s\" to \"%s\" is:":"「%s」と「%s」は、会話内では次の関係で接続しています。",first,last);
    for(size_t j=0;j<n;j++){
        size_t k=reverse?edges[j]:edges[n-1-j];const MeaningRecord *r=&g->records[k];
        if(j==0)cb_add(&b,en?"\nThe supporting statements are: ":"\n根拠となる発言は次のとおりです。");
        else cb_add(&b,en?" Then, ":"さらに、");
        render_link(&b,r,en);
        if(j)cb_add(&doc,"\n");
        cb_add(&doc,r->source);
    }
    if(relation==ME_CAUSE)cb_add(&b,en?"\nThis reconstructs the stated explanation, not an independently verified causal law.":"\nこれは発言に含まれる説明の再構成であり、実際の因果関係を独立に証明するものではありません。");
    else if(relation==ME_IF)cb_add(&b,en?"\nThe conclusion holds only within the stated premises.":"\nこの結論は提示された前提の範囲に限ります。");
    else if(relation<0)cb_add(&b,en?"\nThese links do not by themselves establish a direct causal or logical implication.":"\nこれらの接続から、直接の因果関係や含意まで確定したわけではありません。");
    return meaning_answer_add(a,&b,&doc);
}
static bool audit(const MeaningGraph *g,MeaningAnswer *a);
static bool path_doc(const MeaningGraph *g,const Walk *w,size_t point,ChatBuf *doc){
    int i=(int)point;
    while(i>0){
        const MeaningRecord *r=&g->records[(size_t)w->vertices[(size_t)i].edge];
        if(!cb_fmt(doc,"%s\n",r->source))return false;
        i=w->vertices[(size_t)i].prev;
    }return true;
}
/* No unconditional response may be generated from contradictory
   consequences of the same supplied antecedent. This detects explicit
   polarity conflicts without equating other merely different outcomes. */
static bool condition_conflict(const MeaningGraph *g,const Walk *w,MeaningAnswer *a){
    for(size_t i=1;i<w->n;i++){
        if(infer_has_connective(w->vertices[i].node,a->english))continue;
        bool an=false;char *x=meaning_assertion_key(w->vertices[i].node,a->english,&an);if(!x)return false;
        for(size_t j=i+1;j<w->n;j++){
            if(infer_has_connective(w->vertices[j].node,a->english))continue;
            bool bn=false;char *y=meaning_assertion_key(w->vertices[j].node,a->english,&bn);if(!y){free(x);return false;}
            bool conflict=an!=bn&&same(x,y);free(y);
            if(conflict){
                ChatBuf b={0},d={0};cb_fmt(&b,a->english?"The stated premises produce incompatible consequences: \"%s\" and \"%s\". I cannot adopt either as an unqualified conclusion.":"同じ前提から競合する帰結「%s」と「%s」が導かれます。条件を整理するまでは、どちらかを無条件に採用できません。",w->vertices[i].node,w->vertices[j].node);
                bool ok=path_doc(g,w,i,&d)&&path_doc(g,w,j,&d);free(x);a->conflict=true;if(!ok){free(b.s);free(d.s);return false;}return meaning_answer_add(a,&b,&d);
            }
        }free(x);
    }return true;
}
static bool path_answers(const MeaningGraph *g,const char *start,int rel,bool reverse,MeaningAnswer *a,size_t min_depth){
    Walk w;walk(g,start,rel,reverse,a->english,&w);
    if(rel==ME_IF&&!reverse){if(!condition_conflict(g,&w,a))return false;if(a->conflict)return true;}
    if(rel==ME_PRIORITY&&!reverse)for(size_t i=0;i<g->count;i++){
        const MeaningRecord *r=&g->records[i];
        if(!traversable(r,ME_PRIORITY,a->english)||find_visit(&w,r->left)<0)continue;
        Walk sub;walk(g,r->right,ME_PRIORITY,false,a->english,&sub);
        if(find_visit(&sub,r->left)>0){a->conflict=true;return audit(g,a);}
    }
    for(size_t i=1;i<w.n;i++)if(w.vertices[i].depth>=min_depth&&terminal(g,&w,i,rel,reverse,a->english)){
        if(a->count==MEAN_RESULTS){a->truncated=true;break;}
        if(!path_result(g,&w,i,rel,reverse,a))return false;
    }
    return true;
}
static bool single(const MeaningRecord *r,MeaningAnswer *a){
    ChatBuf b={0},doc={0};render_link(&b,r,a->english);cb_add(&doc,r->source);return meaning_answer_add(a,&b,&doc);
}
static bool known(const MeaningGraph *g,const char *target,bool en){
    if(!target||!*target)return false;
    for(size_t i=0;i<g->count;i++){const MeaningRecord *r=&g->records[i];if(active(r,en)&&(same(r->left,target)||same(r->right,target)))return true;}
    return false;
}
static bool summary(const MeaningGraph *g,MeaningAnswer *a){
    /* Compose consequences before enumerating observations. Only roots of
       homogeneous observed chains are used, preventing arbitrary path
       combinations from unrelated propositions. */
    const MeaningRelation types[]={ME_IF,ME_CAUSE,ME_PRIORITY};
    for(size_t t=0;t<sizeof(types)/sizeof(*types)&&a->count<MEAN_RESULTS;t++){
        for(size_t i=0;i<g->count&&a->count<MEAN_RESULTS;i++){
            const MeaningRecord *r=&g->records[i];if(!active(r,a->english)||r->relation!=types[t]||!r->right)continue;
            bool root=true;for(size_t j=0;j<g->count;j++){const MeaningRecord *q=&g->records[j];if(active(q,a->english)&&q->relation==types[t]&&same(q->right,r->left)){root=false;break;}}
            if(root&&!path_answers(g,r->left,(int)types[t],false,a,2))return false;
        }
    }
    /* Select current explicit relations, then standalone propositions, by
       recency. Deduplicate repeated source statements, not different claims. */
    for(size_t pass=0;pass<2;pass++)for(size_t i=g->count;i>0&&a->count<MEAN_RESULTS;i--){
        const MeaningRecord *r=&g->records[i-1];if(!active(r,a->english)||((r->right!=NULL)!=(pass==0)))continue;
        if(!single(r,a))return false;
    }return true;
}
static bool priority(const MeaningGraph *g,MeaningAnswer *a){
    for(size_t i=g->count;i>0;i--){
        const MeaningRecord *r=&g->records[i-1];if(!active(r,a->english))continue;
        if(r->relation==ME_PRIORITY){
            Walk w;walk(g,r->right,ME_PRIORITY,false,a->english,&w);
            if(find_visit(&w,r->left)>0){a->conflict=true;return audit(g,a);}
            return path_answers(g,r->left,ME_PRIORITY,false,a,1);
        }
        if(r->relation==ME_SCOPE){
            ChatBuf b={0},d={0};cb_fmt(&b,a->english?"Your stated scope is %s; additional functions are not requirements by themselves.":"あなたが限定した要求は「%s」です。それ以外は独立した要求ではありません。",r->left);cb_add(&d,r->source);return meaning_answer_add(a,&b,&d);
        }
    }return true;
}
static bool audit(const MeaningGraph *g,MeaningAnswer *a){
    size_t assertions=0;
    for(size_t i=0;i<g->count;i++){
        const MeaningRecord *r=&g->records[i];if(!active(r,a->english)||r->relation!=ME_ASSERT||infer_has_connective(r->literal,a->english))continue;assertions++;
        for(size_t j=i+1;j<g->count&&a->count<MEAN_RESULTS;j++){
            const MeaningRecord *q=&g->records[j];if(!active(q,a->english)||q->relation!=ME_ASSERT||infer_has_connective(q->literal,a->english)||r->negative==q->negative||!same(r->left,q->left))continue;
            ChatBuf b={0},d={0};
            cb_fmt(&b,a->english?"The discussion contains both an affirmation and a denial of \"%s\". Did the situation change, or should one statement be corrected?":"「%s」について肯定と否定の両方が記録されています。状態が変化したのか、発言を訂正するのかを区別する必要があります。",r->left);
            cb_fmt(&d,"%s\n%s",r->source,q->source);if(!meaning_answer_add(a,&b,&d))return false;
        }
    }
    for(size_t i=0;i<g->count&&a->count<MEAN_RESULTS;i++){
        const MeaningRecord *r=&g->records[i];if(!active(r,a->english)||r->relation!=ME_PRIORITY||!r->right)continue;
        Walk w;walk(g,r->right,ME_PRIORITY,false,a->english,&w);int p=find_visit(&w,r->left);
        if(p>0){
            ChatBuf b={0},d={0};cb_fmt(&b,a->english?"The stated priority ordering contains a cycle: %s is below %s, but the other stated priorities lead back to %s. A single strict ordering cannot satisfy both.":"優先関係に循環があります。「%s」より「%s」を優先しながら、別の優先関係をたどると「%s」に戻ります。単一の厳密な優先順位としては両立しません。",r->left,r->right,r->left);
            cb_add(&d,r->source);
            int v=p;while(v>0){const MeaningRecord *q=&g->records[(size_t)w.vertices[(size_t)v].edge];cb_fmt(&d,"\n%s",q->source);v=w.vertices[(size_t)v].prev;}
            if(!meaning_answer_add(a,&b,&d))return false;
        }
    }
    if(!a->count&&assertions>=2){
        ChatBuf b={0},d={0};cb_add(&b,a->english?"No explicit matching affirmation/denial was found among the recorded statements. This limited comparison does not prove the whole discussion is consistent.":"記録した発言のうち、同一命題の明示的な肯定・否定の競合は見つかりませんでした。ただし、会話全体の整合性を証明したわけではありません。");
        for(size_t i=0;i<g->count;i++)if(active(&g->records[i],a->english)&&g->records[i].relation==ME_ASSERT){
            if(d.n+strlen(g->records[i].source)>CHAT_TEXT_MAX)break;
            cb_fmt(&d,"%s\n",g->records[i].source);
        }return meaning_answer_add(a,&b,&d);
    }return true;
}
typedef enum {MQ_NONE,MQ_SUMMARY,MQ_CAUSE,MQ_IF,MQ_PATH,MQ_PRIORITY,MQ_AUDIT,MQ_POSITION} QueryKind;
typedef struct {QueryKind kind;char *a,*b;bool scoped;} MeaningQuery;
static void query_drop(MeaningQuery *q){free(q->a);free(q->b);*q=(MeaningQuery){0};}
static char *piece(const char *s,const char *endp){
    if(endp&&endp<s)return NULL;
    char *x=chat_slice(s,endp?(size_t)(endp-s):strlen(s));if(!x)return NULL;
    char *v=meaning_key(x);free(x);return v;
}
static bool exact_any(const char *s,const char *const *words,size_t n){for(size_t i=0;i<n;i++)if(same(s,words[i]))return true;return false;}
static bool parse_query(const char *input,bool en,MeaningQuery *q){
    *q=(MeaningQuery){0};char *s=meaning_key(input);if(!s)return false;
    /* Remove a conversational scope qualifier only when explicitly present.
       It does not authorize sending the user's previous turns to a network. */
    const char *const ja_scope[]={"これまでの話で","これまでの話から","これまでの会話で","前の話で","前の話から","さっきの話で","今までの話で","会話の中で","この話で","この話から"};
    const char *const en_scope[]={"in our discussion, ","in this discussion, ","based on what i said, ","based on our discussion, ","from our discussion, ","earlier, "};
    const char *p=s;
    if(en){for(size_t i=0;i<sizeof(en_scope)/sizeof(*en_scope);i++)if(at(p,en_scope[i])){p+=strlen(en_scope[i]);q->scoped=true;break;}}
    else for(size_t i=0;i<sizeof(ja_scope)/sizeof(*ja_scope);i++)if(at(p,ja_scope[i])){p+=strlen(ja_scope[i]);q->scoped=true;break;}
    while(at(p,"、")||*p==','||*p==' ')p+=at(p,"、")?3:1;
    if(en){
        const char *sum[]={"summarize our discussion","what have we discussed","what have i said so far","what can we conclude","what is the main point"};
        const char *check[]={"are my statements consistent","is there a contradiction","are there contradictions","what contradicts what"};
        const char *pr[]={"what should we prioritize","what is the priority","what should come first"};
        if(exact_any(p,sum,sizeof(sum)/sizeof(*sum))){q->kind=MQ_SUMMARY;q->scoped=q->scoped||chat_contains(p,"discussion")||chat_contains(p,"said so far");}
        else if(exact_any(p,check,sizeof(check)/sizeof(*check))){q->kind=MQ_AUDIT;q->scoped=true;}
        else if(exact_any(p,pr,sizeof(pr)/sizeof(*pr))){q->kind=MQ_PRIORITY;}
        else if(at(p,"what follows if ")){q->kind=MQ_IF;q->a=piece(p+16,NULL);}
        else if(at(p,"what follows from ")){q->kind=MQ_IF;q->a=piece(p+18,NULL);}
        else if(at(p,"why ")){q->kind=MQ_CAUSE;q->a=piece(p+4,NULL);}
        else if(at(p,"how are ")&&end(p," connected")){
            const char *z=loc(p+8," and ");if(z){q->kind=MQ_PATH;q->a=piece(p+8,z);q->b=piece(z+5,p+strlen(p)-10);}
        }else if(at(p,"what did i say about ")){q->kind=MQ_POSITION;q->scoped=true;q->a=piece(p+21,NULL);}
    }else{
        const char *sum[]={"何が言える","何が分かる","何がわかる","要点は何","要点は","まとめて","話を整理して","これまでの話をまとめて","今までの話を整理して"};
        const char *check[]={"矛盾してる","矛盾している","矛盾はある","矛盾はない","矛盾してない","整合している","矛盾点は何"};
        const char *pr[]={"何を優先すべき","何を優先する","何が優先","何を重視すべき","優先事項は何"};
        if(exact_any(p,sum,sizeof(sum)/sizeof(*sum))){q->kind=MQ_SUMMARY;q->scoped=q->scoped||chat_contains(p,"話");}
        else if(exact_any(p,check,sizeof(check)/sizeof(*check))){q->kind=MQ_AUDIT;q->scoped=true;}
        else if(exact_any(p,pr,sizeof(pr)/sizeof(*pr)))q->kind=MQ_PRIORITY;
        else if(end(p,"ならどうなる")||end(p,"なら何が言える")||end(p,"ならどうなるの")){
            const char *z=loc(p,"なら");if(z){q->kind=MQ_IF;q->a=piece(at(p,"もし")?p+6:p,z);}
        }else if(end(p,"の理由は")||end(p,"の理由は何")||end(p,"の根拠は")||end(p,"の根拠は何")){
            const char *z=loc(p,"の理由は");if(!z)z=loc(p,"の根拠は");if(z){q->kind=MQ_CAUSE;q->a=piece(p,z);}
        }else if(end(p,"のはなぜ")||end(p,"のはなぜか")||end(p,"のはどうして")){
            const char *z=loc(p,"のはなぜ");if(!z)z=loc(p,"のはどうして");if(z){q->kind=MQ_CAUSE;q->a=piece(p,z);}
        }else if((at(p,"なぜ")&&strlen(p)>6)||(at(p,"どうして")&&strlen(p)>12)){
            const char *z=p+(at(p,"なぜ")?6:12);size_t n=strlen(z);q->kind=MQ_CAUSE;
            const char *const suffix[]={"のですか","んですか","なのか","なの","のか","の"};
            for(size_t i=0;i<sizeof(suffix)/sizeof(*suffix);i++)if(end(z,suffix[i])){n-=strlen(suffix[i]);break;}
            q->a=piece(z,z+n);
        }else if(end(p,"はどうつながっている")||end(p,"はどういう関係")||end(p,"はどんな関係")){
            const char *z=loc(p,"と"),*e=z?loc(z+3,"は"):NULL;if(z&&e){q->kind=MQ_PATH;q->a=piece(p,z);q->b=piece(z+3,e);}
        }else if(end(p,"について何と言った")||end(p,"について何を話した")){
            const char *z=loc(p,"について");if(z){q->kind=MQ_POSITION;q->scoped=true;q->a=piece(p,z);}
        }
    }
    /* Explicitly contextual 'why that' and 'what follows from that' select
       the active discourse focus; never silently select an unknown term. */
    if(q->a&&(same(q->a,"それ")||same(q->a,"そのこと")||same(q->a,"そうなる")||same(q->a,"that")||same(q->a,"that happens")||same(q->a,"this"))){free(q->a);q->a=NULL;q->scoped=true;}
    free(s);return true;
}
static bool inverse_question(const char *claim,const char *question){
    const char *const verbs[]={" is "," are "," was "," were "," has "," have "," can "," should "," will "," could "};
    for(size_t i=0;i<sizeof(verbs)/sizeof(*verbs);i++){
        const char *p=loc(claim,verbs[i]);if(!p||p==claim)continue;
        ChatBuf b={0};cb_addn(&b,verbs[i]+1,strlen(verbs[i])-1);cb_addn(&b,claim,(size_t)(p-claim));cb_add(&b,p+strlen(verbs[i])-1);
        char *v=cb_take(&b);bool match=v&&same(v,question);free(v);if(match)return true;
    }
    return false;
}
/* Question inversion is resolved against existing propositions. Ambiguous
 * matches are not picked by recency or dictionary order. */
static const char *resolve_target(const MeaningGraph *g,const char *s,bool en){
    if(!s||known(g,s,en))return s;
    if(!en)return s;
    const char *found=NULL;
    for(size_t i=0;i<g->count;i++){
        const MeaningRecord *r=&g->records[i];if(!active(r,en))continue;
        const char *nodes[]={r->left,r->right};
        for(size_t j=0;j<2;j++)if(nodes[j]&&inverse_question(nodes[j],s)){
            if(found&&!same(found,nodes[j]))return NULL;
            found=nodes[j];
        }
    }return found?found:s;
}
static bool position(const MeaningGraph *g,const char *target,MeaningAnswer *a){
    for(size_t i=g->count;i>0&&a->count<MEAN_RESULTS;i--){
        const MeaningRecord *r=&g->records[i-1];if(!active(r,a->english))continue;
        if(same(r->left,target)||same(r->right,target)||
           (target&&strlen(target)>=3&&chat_ascii_word_match(r->source,target)))if(!single(r,a))return false;
    }return true;
}
bool meaning_query(const MeaningGraph *g,const char *input,MeaningAnswer *a){
    *a=(MeaningAnswer){0};a->english=chat_is_english(input);MeaningQuery q={0};
    if(!parse_query(input,a->english,&q))return false;
    if(q.kind==MQ_NONE){query_drop(&q);return true;}
    const char *target=q.a?resolve_target(g,q.a,a->english):(g->focus_english==a->english?g->focus:NULL);
    /* Unscoped questions may use discourse only on an exact operand match;
       otherwise the existing public fact question path owns the request. */
    if(!q.scoped&&((q.kind==MQ_PRIORITY)||!q.a||!known(g,target,a->english))){query_drop(&q);return true;}
    if(q.kind==MQ_PATH&&!q.scoped&&!known(g,q.b,a->english)){query_drop(&q);return true;}
    a->handled=true;a->missing_ja="会話内の記録だけでは、その関係を特定できません。前提や対象をもう少し示してください。";a->missing_en="The recorded discussion does not establish that relationship. Please specify the premise or subject.";
    bool ok=true;
    switch(q.kind){
    case MQ_SUMMARY:ok=summary(g,a);break;
    case MQ_AUDIT:ok=audit(g,a);break;
    case MQ_PRIORITY:ok=priority(g,a);break;
    case MQ_CAUSE:if(target)ok=path_answers(g,target,ME_CAUSE,true,a,1);break;
    case MQ_IF:if(target)ok=path_answers(g,target,ME_IF,false,a,1);break;
    case MQ_POSITION:if(target)ok=position(g,target,a);break;
    case MQ_PATH:if(target&&q.b){Walk w;walk(g,target,-1,false,a->english,&w);int i=find_visit(&w,q.b);if(i>0)ok=path_result(g,&w,(size_t)i,-1,false,a);else{walk(g,q.b,-1,false,a->english,&w);i=find_visit(&w,target);if(i>0)ok=path_result(g,&w,(size_t)i,-1,false,a);}}break;
    default:break;
    }
    a->complete=a->count>0&&!a->conflict&&!a->truncated;query_drop(&q);if(!ok)meaning_answer_free(a);
    return ok;
}
bool meaning_continue(const MeaningGraph *g,const ConvPlan *p,MeaningAnswer *a){
    *a=(MeaningAnswer){0};a->english=p->english;
    if(p->contextual||p->ambiguous||p->act!=CV_RESPOND||!p->count||p->frames[0].relation!=CV_REPORT)return true;
    bool adjacent=p->count==2&&p->frames[1].relation==CV_CONDITION_APPLIED;
    if(p->count!=1&&!adjacent)return true;
    const ConvFrame *f=&p->frames[0];
    bool negative=false;char *claim=meaning_assertion_key(f->left,p->english,&negative);if(!claim)return false;
    for(size_t i=g->count;i>0;i--){
        const MeaningRecord *r=&g->records[i-1];
        if(!active(r,a->english)||r->relation!=ME_ASSERT||infer_has_connective(r->literal,a->english)||infer_has_connective(f->left,a->english)||r->negative==negative||!same(r->left,claim))continue;
        ChatBuf b={0},d={0};
        cb_fmt(&b,a->english?"This differs from the earlier statement \"%s\". Now you said \"%s\". Did the situation change, or is this a correction?":"以前の発言「%s」と、今の発言「%s」は同じ命題について肯否が異なります。状態が変わったのか、それとも訂正なのかを確認したいです。",r->source,f->document);
        cb_fmt(&d,"%s\n%s",r->source,f->document);
        bool ok=meaning_answer_add(a,&b,&d);free(claim);
        if(ok&&a->count){a->handled=true;a->complete=false;}else if(!ok)meaning_answer_free(a);
        return ok;
    }free(claim);
    char *s=meaning_key(f->left);if(!s)return false;
    a->application=true;bool ok=path_answers(g,s,ME_IF,false,a,1);free(s);
    /* Retain the established immediate-turn realization when it remains
       sufficient, but inspect the full graph for competing consequences. */
    if(ok&&adjacent&&!a->conflict&&a->count<=1){meaning_answer_free(a);a->english=p->english;return true;}
    if(ok&&a->count){a->handled=true;a->complete=!a->conflict&&!a->truncated;}
    if(!ok)meaning_answer_free(a);
    return ok;
}
