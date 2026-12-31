/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_discourse_private.h"

static bool proof_in_body(const char*b,const char*proof){
    if(!b||!proof||!*proof)return false;
    if(strstr(b,proof))return true;
    const char*p=proof;size_t n=0;
    while(*p){
        const char*z=strchr(p,'\n');if(!z)z=p+strlen(p);
        JaReadSpan s=jr_trim((JaReadSpan){p,(size_t)(z-p)});
        if(s.n){
            char*t=chat_slice(s.s,s.n);if(!t)return false;
            bool found=strstr(b,t)!=NULL;free(t);if(!found)return false;n++;
        }
        p=*z?z+1:z;
    }
    return n>0;
}
static bool accepted_proof_agrees(const JdAtom*a,const char*proof){
    for(size_t h=0;h<a->proof.n;h++){
        JaReadSpan s=a->proof.v[h];
        char*t=chat_slice(s.s,s.n);if(!t)return false;
        bool seen=strstr(proof,t)!=NULL||strstr(t,proof)!=NULL;
        free(t);if(seen)return true;
    }
    return false;
}
static const ResultItem*prior_item(const JdGraph*g,const ReadIndex*i){
    if(!i||i->hard_limited||!i->recent_question||!i->recent_answer||!i->accepted.complete)return NULL;
    const ResultItem*pick=NULL;
    for(size_t j=0;j<i->accepted.n;j++){
        const ResultItem*r=i->accepted.items+j;
        if(r->kind!=RESULT_SOURCE_ANSWER||!r->supplied||!r->subject||!r->value||!r->document||
           strcmp(r->subject,i->recent_question))continue;
        if(!proof_in_body(g->body,r->document))return NULL;
        if(pick&&strcmp(r->value,pick->value))return NULL;
        if(!pick)pick=r;
    }
    /* 未採用の先行質問・未確定応答を参照先にしない。 */
    if(!pick)return NULL;
    if(strcmp(pick->value,i->recent_answer)&&!(
        (!strcmp(i->recent_answer,"はい")&&!strcmp(pick->value,"一致"))||
        (!strcmp(i->recent_answer,"いいえ")&&!strcmp(pick->value,"反証"))))return NULL;
    return pick;
}
static const JdAtom*prior_atom(const JdGraph*g,const ReadIndex*i){
    const ResultItem*r=prior_item(g,i);
    if(!r)return NULL;
    JaReadFrame q={0};
    if(!jd_parse_frame(g->k,jr_cspan(i->recent_question),true,&q))return NULL;
    const JdAtom*pick=NULL;
    for(size_t j=0;j<g->n;j++){
        const JdAtom*x=g->atoms+j;
        if(x->conflict||(!x->direct&&!x->derived)||!jd_match(&q,&x->f,false)||!accepted_proof_agrees(x,r->document))continue;
        bool agree=false;
        if(q.ask>=0&&q.ask<JR_ROLE_COUNT&&q.negative==x->f.negative)agree=jr_is(x->f.role[q.ask],r->value);
        else if(q.ask==JR_POLAR){
            const char*v=q.negative==x->f.negative?"はい":"いいえ",*w=q.negative==x->f.negative?"一致":"反証";
            agree=!strcmp(r->value,v)||!strcmp(r->value,w);
        }
        if(!agree)continue;
        if(pick&&!jd_same(&pick->f,&x->f,true))return NULL;
        pick=x;
    }
    return pick;
}
static int role_request(JaReadSpan q){
    jr_cut_tail(&q,"？");jr_cut_tail(&q,"?");
    if(jr_cut_tail(&q,"か"))jr_cut_tail(&q,"です");
    static const struct{const char*w;JaReadRole r;} asks[]={
        {"場所は",JR_PLACE},{"場所はどこ",JR_PLACE},{"場所は何処",JR_PLACE},{"実施場所は",JR_PLACE},
        {"時刻は",JR_TIME},{"日時は",JR_TIME},{"時間は",JR_TIME},{"いつ",JR_TIME},{"いつです",JR_TIME},
        {"方法は",JR_MANNER},{"様子は",JR_MANNER},{"どのように",JR_MANNER},
        {"手段は",JR_INSTRUMENT},{"道具は",JR_INSTRUMENT},{"工具は",JR_INSTRUMENT},{"使用工具は",JR_INSTRUMENT},
        {"担当者は",JR_SUBJECT},{"主体は",JR_SUBJECT},{"主語は",JR_SUBJECT},{"実行者は",JR_SUBJECT},
        {"対象は",JR_OBJECT},{"目的語は",JR_OBJECT},{"行先は",JR_DESTINATION},{"送り先は",JR_DESTINATION},
        {"出発地は",JR_ORIGIN},{"出発地点は",JR_ORIGIN},{"同行者は",JR_COMPANION},
        {"理由は",JR_CAUSE},{"原因は",JR_CAUSE}
    };
    for(size_t j=0;j<sizeof asks/sizeof*asks;j++)if(jr_is(q,asks[j].w))return asks[j].r;
    return JR_NO_ASK;
}
static bool ambiguous_pronoun(const JdAtom*a){
    return a->f.role[JR_DESTINATION].n||a->f.role[JR_COMPANION].n||a->f.role[JR_ORIGIN].n;
}
static bool bound_query(const JdGraph*g,const JdAtom*anchor,JaReadSpan q,JdAnswer*a){
    const struct{const char*w;JaReadRole role;} prefixes[]={
        {"その担当者",JR_SUBJECT},{"その作業者",JR_SUBJECT},{"同じ人",JR_SUBJECT},{"同じ主体",JR_SUBJECT},
        {"その人",JR_SUBJECT},{"同人",JR_SUBJECT},{"その装置",JR_OBJECT},{"同じ装置",JR_OBJECT},
        {"同装置",JR_OBJECT},{"同じ対象",JR_OBJECT},{"その物品",JR_OBJECT},{"同じ物品",JR_OBJECT}
    };
    ChatBuf buf={0};bool explicit=false,continuation=false;
    if(jr_cut_head(&q,"では、")||jr_cut_head(&q,"それでは、"))continuation=true;
    bool starts_wh=jr_prefix(q,"何を")||jr_prefix(q,"いつ")||jr_prefix(q,"どこで")||jr_prefix(q,"どのように")||jr_prefix(q,"何で")||jr_prefix(q,"なぜ");
    for(size_t j=0;j<sizeof prefixes/sizeof*prefixes;j++){
        JaReadSpan tail=q;
        if(!jr_cut_head(&tail,prefixes[j].w))continue;
        if(!jr_prefix(tail,"は")&&!jr_prefix(tail,"が")&&!jr_prefix(tail,"の"))return true;
        JaReadSpan v=anchor->f.role[prefixes[j].role];
        a->recognized=true;
        if(!v.n||(prefixes[j].role==JR_SUBJECT&&ambiguous_pronoun(anchor)))return true;
        cb_addn(&buf,v.s,v.n);cb_addn(&buf,tail.s,tail.n);
        explicit=true;break;
    }
    if(!explicit){
        if(!starts_wh&&!continuation)return true;
        JaReadSpan actor=jd_head(&anchor->f);
        if(!actor.n||ambiguous_pronoun(anchor))return true;
        cb_addn(&buf,actor.s,actor.n);cb_add(&buf,"は");cb_addn(&buf,q.s,q.n);
    }
    char*t=cb_take(&buf);
    if(!t)return false;
    JaReadFrame bound={0};
    bool valid=jd_parse_frame(g->k,jr_cspan(t),true,&bound);
    if(!valid){free(t);return true;}
    bool same=bound.kind==anchor->f.kind&&!strcmp(bound.predicate,anchor->f.predicate)&&bound.aspect==anchor->f.aspect;
    if(!explicit&&!continuation&&!same){free(t);return true;}
    /* 同じ事象への追加質問では、確定済みの他の格を捨てない。
       異なる作用を問い合わせる場合は同一主体だけを継ぐ。 */
    if(same){
        for(int j=0;j<JR_ROLE_COUNT;j++)
            if(j!=bound.ask&&!bound.role[j].n)bound.role[j]=anchor->f.role[j];
        if(bound.tense==EV_UNSPEC)bound.tense=anchor->f.tense;
    }
    a->recognized=true;
    bool ok=jd_query_fact(g,&bound,a);
    if(ok&&a->have&&!jd_proof_merge(&a->proof,&anchor->proof))a->have=false;
    free(t);
    return ok;
}
bool jd_reference_scope(JaReadSpan s){
    int role=role_request(s);
    bool pronoun=jr_prefix(s,"その人")||jr_prefix(s,"その担当者")||jr_prefix(s,"その作業者")||
        jr_prefix(s,"同人")||jr_prefix(s,"同じ主体")||jr_prefix(s,"同じ人")||jr_prefix(s,"その装置")||
        jr_prefix(s,"同じ装置")||jr_prefix(s,"同装置")||jr_prefix(s,"同じ対象")||jr_prefix(s,"その物品");
    return role>=0||pronoun;
}
bool jd_query_reference(const JdGraph*g,const ReadIndex*i,const char*q,JdAnswer*a){
    if(!i||!i->recent_question||!i->recent_answer)return true;
    JaReadSpan s=jr_trim(jr_cspan(q));
    int role=role_request(s);
    if(jd_reference_scope(s))a->recognized=true;
    const JdAtom*anchor=prior_atom(g,i);
    if(!anchor)return true;
    if(role>=0){
        JaReadSpan value=anchor->f.role[role];
        if(value.n)jd_answer_offer(a,value,false,&anchor->proof);
        else if(role==JR_CAUSE){
            for(size_t j=0;j<g->e;j++){
                const JdEdge*e=g->edges+j;
                if(e->type!=JD_CAUSE||g->atoms+e->right!=anchor)continue;
                JdAtom const*x=g->atoms+e->left;
                if(x->conflict){a->contrary=true;a->have=false;return true;}
                JdProof p=anchor->proof;
                if(jd_proof_add(&p,e->source)&&jd_proof_merge(&p,&x->proof))jd_answer_offer(a,jr_cspan(x->storage),false,&p);
            }
        }
        return true;
    }
    return bound_query(g,anchor,s,a);
}
