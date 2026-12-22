/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
static bool at(const char *s,const char *p){while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;}
static const char *find_ci(const char *s,const char *p){for(;*s;s++)if(at(s,p))return s;return NULL;}
static bool suffix(char *s,const char *p){size_t n=strlen(s),m=strlen(p);if(n<m||!at(s+n-m,p))return false;s[n-m]=0;return true;}
static void trim(char *s){char *x=chat_trim(s);if(x){memmove(s,x,strlen(x)+1);free(x);}}
static void strip(char *s,const char *const *a,size_t n){for(size_t i=0;i<n;i++)if(suffix(s,a[i])){trim(s);return;}}
void logic_term_free(LogicTerm *t){free(t->subject);free(t->predicate);free(t->source);*t=(LogicTerm){0};}
void logic_free(LogicTask *t){for(size_t i=0;i<t->n;i++)logic_term_free(&t->premises[i]);logic_term_free(&t->question);*t=(LogicTask){0};}
static char *noun(const Knowledge *k,const char *raw,bool en,bool category){
    char *s=chat_trim(raw);if(!s)return NULL;
    if(en){const char *const a[]={"a ","an ","the "};for(size_t i=0;i<3;i++)if(at(s,a[i])){memmove(s,s+strlen(a[i]),strlen(s+strlen(a[i]))+1);break;}}
    const char *alias=kb_alias(k,"entity",s);char *r=chat_dup(alias);
    /* A simple regular plural is normalized only in category positions.
       Proper names in instance positions keep their identity. */
    if(r&&en&&category&&alias==s){
        size_t n=strlen(r);if(n>3&&r[n-1]=='s'&&r[n-2]!='s'&&r[n-2]!='u'&&r[n-2]!='i'&&!strchr(r,' ')){
            if(n>4&&!strcmp(r+n-3,"ies")){r[n-3]='y';r[n-2]=0;}else r[n-1]=0;
        }
    }
    free(s);if(r&&(!*r||strlen(r)>256)){free(r);return NULL;}return r;
}
bool logic_term_parse(const Knowledge *k,const char *raw,bool en,bool question,LogicTerm *out){
    char *s=chat_trim(raw);if(!s)return false;
    const char *const punctuation[]={"。","？","?","."};strip(s,punctuation,4);
    bool universal=false,negative=false,no_quantifier=false,explicit_question=chat_contains(raw,"?")||chat_contains(raw,"？");
    char *subject=NULL,*predicate=NULL;
    if(en){
        if(at(s,"all ")){universal=true;memmove(s,s+4,strlen(s+4)+1);}
        else if(at(s,"no ")){universal=true;negative=true;no_quantifier=true;memmove(s,s+3,strlen(s+3)+1);}
        else if(question&&at(s,"are all ")){universal=true;explicit_question=true;memmove(s,s+8,strlen(s+8)+1);}
        else if(question&&at(s,"is ")){
            memmove(s,s+3,strlen(s+3)+1);explicit_question=true;
            const char *a=find_ci(s," a "),*an=find_ci(s," an "),*notp=find_ci(s," not ");
            const char *z=notp?notp:a?a:an;
            if(z){subject=chat_slice(s,(size_t)(z-s));predicate=chat_dup(z+(notp?5:a?3:4));negative=notp!=NULL;}
        }
        if(!subject){
            const char *z=find_ci(s," are ");size_t w=5;if(!z){z=find_ci(s," is ");w=4;}
            if(z){subject=chat_slice(s,(size_t)(z-s));predicate=chat_dup(z+w);}
        }
        if(predicate&&at(predicate,"not ")){negative=true;memmove(predicate,predicate+4,strlen(predicate+4)+1);}
    }else{
        if(at(s,"すべての")){universal=true;memmove(s,s+strlen("すべての"),strlen(s+strlen("すべての"))+1);}
        else if(at(s,"全ての")){universal=true;memmove(s,s+strlen("全ての"),strlen(s+strlen("全ての"))+1);}
        else if(at(s,"どの")){universal=true;no_quantifier=true;memmove(s,s+strlen("どの"),strlen(s+strlen("どの"))+1);}
        const char *z=no_quantifier?strstr(s,"も"):strstr(s,"は");size_t w=3;
        if(z&&z!=s&&z[w]){
            subject=chat_slice(s,(size_t)(z-s));predicate=chat_dup(z+w);
            if(predicate){
                const char *const neg[]={"ではありませんか","ではないですか","ではないか","でないか","ではない","でない","ではありません","じゃないか","じゃない"};
                for(size_t i=0;i<sizeof(neg)/sizeof(*neg);i++)if(suffix(predicate,neg[i])){negative=true;break;}
                if(!negative){
                    const char *const cop[]={"の一種ですか","の一種であるか","の一種である","の一種です","に属しますか","に属するか","に属する","であるか","ですか","でしょうか","なのか","です","である","か"};
                    strip(predicate,cop,sizeof(cop)/sizeof(*cop));
                }
                if(question&&(suffix(s,"か")||explicit_question))explicit_question=true;
            }
        }
    }
    bool ok=subject&&predicate&&(!question||explicit_question);
    if(ok){out->subject=noun(k,subject,en,universal);out->predicate=noun(k,predicate,en,true);out->source=chat_dup(raw);out->universal=universal;out->negative=negative;
        ok=out->subject&&out->predicate&&out->source;
        /* Prevent ambiguous "not all" from being silently rewritten to
         * "none"; Japanese all+negation needs the explicit どの…も form. */
        if(universal&&negative&&!no_quantifier)ok=false;
    }
    free(subject);free(predicate);free(s);
    if(!ok)logic_term_free(out);
    return ok;
}
bool logic_parse(const Knowledge *k,const char *input,const LogicTask *prior,LogicTask *t){
    *t=(LogicTask){0};t->english=chat_is_english(input);const char *s=input;
    const char *const continuations[]={"この前提で、","同じ前提で、","この前提で:","同じ前提で:","Under the same premises, "};
    for(size_t i=0;i<sizeof(continuations)/sizeof(*continuations);i++)if(at(input,continuations[i])){
        t->handled=true;if(!prior||!prior->valid||prior->english!=t->english)return true;
        for(size_t j=0;j<prior->n;j++){
            const LogicTerm *r=&prior->premises[j];
            LogicTerm x={chat_dup(r->subject),chat_dup(r->predicate),chat_dup(r->source),r->universal,r->negative};
            if(!x.subject||!x.predicate||!x.source){logic_term_free(&x);logic_free(t);return false;}
            t->premises[t->n++]=x;
        }
        t->valid=logic_term_parse(k,input+strlen(continuations[i]),t->english,true,&t->question);return true;
    }
    const char *const prefixes[]={"前提:","前提：","仮定:","仮定：","Premises:","Assume:"};
    bool explicit_scope=false;
    for(size_t i=0;i<sizeof(prefixes)/sizeof(*prefixes);i++)if(at(s,prefixes[i])){explicit_scope=true;s+=strlen(prefixes[i]);break;}
    char *parts[LOGIC_MAX+1]={0};size_t n=lang_sentences(s,parts,LOGIC_MAX+1);
    if(!n){t->handled=explicit_scope;return true;}
    if(n<2){free(parts[0]);t->handled=explicit_scope;return true;}
    bool universal=false,ok=true;
    for(size_t i=0;i+1<n;i++){
        if(!logic_term_parse(k,parts[i],t->english,false,&t->premises[t->n])){ok=false;break;}
        universal|=t->premises[t->n].universal;t->n++;
    }
    /* In unmarked text, activate only an explicit quantified premise followed
     * by a structurally parsed yes/no question. Plain read requests remain
     * in the ordinary language module. */
    t->handled=explicit_scope||universal;
    const char *q=parts[n-1];if(at(q,"質問:")||at(q,"質問："))q+=strlen("質問")+((q[strlen("質問")]==':')?1:3);
    else if(at(q,"Question:"))q+=9;
    while(*q==' ')q++;
    t->valid=t->handled&&ok&&logic_term_parse(k,q,t->english,true,&t->question);
    for(size_t i=0;i<n;i++)free(parts[i]);
    if(!t->handled)logic_free(t);
    return true;
}
typedef struct {const char *term;int parent,rule;bool negative;} Node;
static bool enqueue(Node *nodes,size_t *n,const char *term,bool neg,int parent,int rule){
    for(size_t i=0;i<*n;i++)if(nodes[i].negative==neg&&chat_equal(nodes[i].term,term))return true;
    if(*n>=2*LOGIC_MAX+1)return false;
    nodes[(*n)++]=(Node){term,parent,rule,neg};return true;
}
static bool proof(const LogicTask *t,const Node *nodes,size_t index,Evidence *e){
    const Node *node=&nodes[index];int chain[LOGIC_MAX+1];size_t n=0;
    for(int i=(int)index;i>=0&&nodes[i].rule>=0;i=nodes[i].parent){if(n==LOGIC_MAX+1)return false;chain[n++]=nodes[i].rule;}
    if(!n)return true;
    ChatBuf b={0};
    for(size_t i=n;i>0;i--){if(i<n)cb_add(&b," → ");cb_add(&b,t->premises[chain[i-1]].source);}
    char *doc=cb_take(&b);bool ok=doc&&strlen(doc)<=CHAT_TEXT_MAX&&evidence_add(e,node->negative==t->question.negative?"成立":"反証","提示前提の論理導出（外部事実を主張しない）",doc,"unary-inference-v1");free(doc);return ok;
}
bool logic_evidence(const LogicTask *t,Evidence *e){
    if(!t->valid)return true;
    Node nodes[2*LOGIC_MAX+1];size_t n=0,head=0;bool ok=true;const LogicTerm *q=&t->question;
    if(q->universal)ok=enqueue(nodes,&n,q->subject,false,-1,-1);
    else for(size_t i=0;i<t->n&&ok;i++){const LogicTerm *r=&t->premises[i];if(!r->universal&&chat_equal(r->subject,q->subject))ok=enqueue(nodes,&n,r->predicate,r->negative,-1,(int)i);}
    bool yes=false,no=false;
    while(head<n&&ok){
        size_t j=head++;Node *node=&nodes[j];
        if(node->rule>=0&&chat_equal(node->term,q->predicate)){
            bool match=node->negative==q->negative;
            if((match&&!yes)||(!match&&!no)){ok=proof(t,nodes,j,e);if(match)yes=true;else no=true;}
        }
        /* Only positive membership entails a universal rule's consequence.
           Negative membership is not converted into a positive premise. */
        if(node->negative)continue;
        for(size_t i=0;i<t->n&&ok;i++){
            const LogicTerm *r=&t->premises[i];
            if(r->universal&&chat_equal(r->subject,node->term))ok=enqueue(nodes,&n,r->predicate,r->negative,(int)j,(int)i);
        }
    }
    return ok;
}
bool logic_render(ChatBuf *b,const LogicTask *t,const Evidence *e,const MdDecisionItem *it){
    bool en=t->english;
    if(!t->valid)return cb_add(b,en?"The premises or question could not be parsed unambiguously.":"前提または結論の意味を一意に構成できません。");
    if(it->kind==MD_DECISION_UNKNOWN)return cb_add(b,en?"The conclusion does not follow from the supplied premises. Absence of a proof is not a disproof.":"提示前提からは結論を導けません。証明できないことは反証ではありません。");
    if(it->kind==MD_DECISION_CONFLICT)cb_add(b,en?"The premises entail both the proposition and its negation.":"前提が競合しています。命題とその否定の両方が導出されます。");
    else if(it->value_count&&chat_equal(it->values[0],"成立"))cb_add(b,en?"The proposition follows from the supplied premises.":"提示前提から結論が成立します。");
    else cb_add(b,en?"The supplied premises entail the negation.":"提示前提から結論の否定が成立します。");
    for(size_t i=0;i<it->value_count;i++)for(size_t j=0;j<e->n;j++)if(chat_equal(it->values[i],e->e[j].value))cb_fmt(b,"\n%s: %s",it->values[i],e->e[j].document);
    return !b->failed;
}
