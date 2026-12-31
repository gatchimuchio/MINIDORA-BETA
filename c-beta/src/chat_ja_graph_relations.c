/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_graph.h"

typedef enum {RF_DIRECT,RF_INFERRED,RF_GRANDPARENT,RF_GRANDFATHER,RF_GRANDMOTHER,RF_SIBLING,RF_ANCESTOR,RF_MANAGER_CHAIN} FamilyMode;
typedef struct{const char*word;JgRel rel;bool inverse;FamilyMode mode;} Role;
static const Role roles[]={
    {"の父親",JG_FATHER,false,RF_DIRECT},{"の父",JG_FATHER,false,RF_DIRECT},
    {"の母親",JG_MOTHER,false,RF_DIRECT},{"の母",JG_MOTHER,false,RF_DIRECT},
    {"の親",JG_PARENT,false,RF_DIRECT},{"の子供",JG_PARENT,true,RF_DIRECT},{"の子ども",JG_PARENT,true,RF_DIRECT},
    {"の子",JG_PARENT,true,RF_DIRECT},{"の息子",JG_SON,true,RF_DIRECT},{"の娘",JG_DAUGHTER,true,RF_DIRECT},
    {"の兄弟姉妹",JG_SIBLING,false,RF_SIBLING},{"のきょうだい",JG_SIBLING,false,RF_SIBLING},{"の兄弟",JG_BROTHER,false,RF_DIRECT},{"の姉妹",JG_SISTER,false,RF_DIRECT},
    {"の配偶者",JG_SPOUSE,false,RF_DIRECT},{"の夫",JG_HUSBAND,false,RF_DIRECT},{"の妻",JG_WIFE,false,RF_DIRECT},
    {"の祖父母",JG_GRANDPARENT,false,RF_GRANDPARENT},{"の祖父",JG_GRANDFATHER,false,RF_GRANDFATHER},{"の祖母",JG_GRANDMOTHER,false,RF_GRANDMOTHER},
    {"の孫",JG_GRANDPARENT,true,RF_GRANDPARENT},
    {"の祖先",JG_ANCESTOR,false,RF_ANCESTOR},{"の子孫",JG_ANCESTOR,true,RF_ANCESTOR},
    {"の所有者",JG_OWNS,false,RF_DIRECT},{"の持ち主",JG_OWNS,false,RF_DIRECT},{"の所有物",JG_OWNS,true,RF_DIRECT},
    {"の構成要素",JG_PART,false,RF_INFERRED},{"の構成部品",JG_PART,false,RF_INFERRED},{"の一部",JG_PART,false,RF_INFERRED},
    {"の全体",JG_PART,true,RF_INFERRED},{"の一員",JG_MEMBER,false,RF_DIRECT},{"の構成員",JG_MEMBER,false,RF_DIRECT},{"の所属先",JG_MEMBER,true,RF_DIRECT},
    {"の直属の上司",JG_BOSS,false,RF_DIRECT},{"の上司",JG_BOSS,false,RF_DIRECT},{"の部下",JG_BOSS,true,RF_DIRECT},
    {"の管理者",JG_MANAGES,false,RF_DIRECT},{"の管理対象",JG_MANAGES,true,RF_DIRECT},
    {"の原因",JG_CAUSE,false,RF_DIRECT},{"の直接の原因",JG_CAUSE,false,RF_DIRECT},{"の結果",JG_CAUSE,true,RF_DIRECT},
    {"に直接依存",JG_DEPENDS,false,RF_DIRECT},{"に間接的に依存",JG_INDIRECT_DEPENDS,false,RF_INFERRED},{"に依存",JG_DEPENDS,false,RF_DIRECT},
    {"に所属",JG_MEMBER,false,RF_DIRECT},{"に属",JG_MEMBER,false,RF_DIRECT},
    {"を所有",JG_OWNS,false,RF_DIRECT},{"を管理",JG_MANAGES,false,RF_DIRECT},
    {"を構成",JG_PART,false,RF_INFERRED},{"に管理",JG_MANAGES,true,RF_DIRECT},
    {"を引き起こ",JG_CAUSE,false,RF_DIRECT}
};
typedef struct{JgStatement s;FamilyMode mode;} Relation;
typedef enum{RQ_POLAR,RQ_WHO,RQ_COMMON_PARENT,RQ_PATH,RQ_CHAIN_COUNT} RelationOp;
typedef struct{RelationOp op;Relation rel;bool target_a;} RelationQuery;

static bool rel_suffix(JqSpan s,Relation*r){
    for(size_t j=0;j<sizeof roles/sizeof*roles;j++){
        JqSpan rest=s;
        if(!jq_cut_suffix(&rest,roles[j].word)||!jg_atom(rest))continue;
        r->s.b=rest;r->s.rel=roles[j].rel;r->s.reverse=roles[j].inverse;r->mode=roles[j].mode;return true;
    }
    return false;
}
static bool named_role(JqSpan s,Relation*r){
    static const char*const nominal[]={"の父親","の父","の母親","の母","の親","の子供","の子ども","の子","の息子","の娘","の兄弟姉妹","のきょうだい","の兄弟","の姉妹","の配偶者","の夫","の妻","の祖父母","の祖父","の祖母","の孫","の祖先","の子孫","の所有者","の持ち主","の所有物","の構成要素","の構成部品","の一部","の全体","の一員","の構成員","の所属先","の上司","の直属の上司","の部下","の管理者","の管理対象","の原因","の直接の原因","の結果",NULL};
    for(size_t j=0;nominal[j];j++){
        if(jq_ends(s,nominal[j]))return rel_suffix(s,r);
    }
    return false;
}
static bool jrel_parse(JqSpan s,Relation*r){
    if(jg_modal(s)||jg_has(s,"なら")||jg_has(s,"場合")||jg_has(s,"もし"))return false;
    bool neg=false,verb=false;
    static const char*const nforms[]={"していません","していない","しません","しない","されていません","されていない","しません","しない","さない","さなく",NULL};
    static const char*const pforms[]={"しています","している","します","する","されている","されています","しています","している","す",NULL};
    if(jg_end(&s,nforms)){neg=true;verb=true;}
    else if(jg_end(&s,pforms)){verb=true;}
    else (void)jg_copula(&s,&neg);
    JqSpan a,b;
    if(!jg_topic(s,&a,&b))return false;
    if(!verb&&named_role(a,r)&&jg_atom(b)){
        /* 「Bの父はA」は「AはBの父」と同一の役割座標。 */
        r->s.a=b;r->s.neg=neg;return true;
    }
    if(!jg_atom(a)||!rel_suffix(b,r))return false;
    r->s.a=a;r->s.neg=neg;return true;
}
bool jg_rel_observe(JqSpan s,JgGraph*g,JqSpan proof){
    Relation r={0};if(!jrel_parse(s,&r))return false;
    /* 明示された間接関係は直接辺とは別の型で保持する。 */
    (void)jg_add(g,r.s,proof);
    return true;
}
static bool query_parse(JqSpan s,RelationQuery*q){
    JqSpan a,b;
    if(jg_topic(s,&a,&b)&&jg_unknown(b)){
        JqSpan x=a;
        if(jq_cut_suffix(&x,"の共通の親")||jq_cut_suffix(&x,"の共通する親")){
            if(!jq_split(x,"と",&q->rel.s.a,&q->rel.s.b)||!jg_atom(q->rel.s.a)||!jg_atom(q->rel.s.b))return false;
            q->op=RQ_COMMON_PARENT;return true;
        }
        if(jq_cut_suffix(&x,"の上司の上司")){
            if(!jg_atom(x))return false;
            q->op=RQ_WHO;q->target_a=true;q->rel.s.b=x;q->rel.s.rel=JG_BOSS;q->rel.mode=RF_MANAGER_CHAIN;return true;
        }
        if(named_role(a,&q->rel)){q->op=RQ_WHO;q->target_a=true;return true;}
        if(jq_cut_suffix(&x,"から")||jq_cut_suffix(&x,"の依存先"))return false;
    }
    if(jg_topic(s,&a,&b)&&jg_unknown(a)){
        if(rel_suffix(b,&q->rel)){q->op=RQ_WHO;q->target_a=true;return true;}
    }
    /* 連鎖経路は明示要求された依存関係に限定する。 */
    if(jg_topic(s,&a,&b)){
        JqSpan x=a;
        bool count=jq_cut_suffix(&x,"の最少依存段数")||jq_cut_suffix(&x,"の最小依存段数");
        if(count||jq_cut_suffix(&x,"の依存経路")){
            if(!jq_split(x,"から",&q->rel.s.a,&q->rel.s.b)||!jq_cut_suffix(&q->rel.s.b,"まで")||!jg_atom(q->rel.s.a)||!jg_atom(q->rel.s.b))return false;
            q->rel.s.rel=JG_DEPENDS;q->rel.mode=RF_INFERRED;
            if(count){q->op=RQ_CHAIN_COUNT;return jq_is(b,"何段")||jq_is(b,"いくつ")||jq_is(b,"何");}
            q->op=RQ_PATH;return jg_unknown(b);
        }
    }
    if(!jrel_parse(s,&q->rel))return false;
    q->op=RQ_POLAR;return true;
}
JgScope jg_rel_scope(JqSpan s){
    RelationQuery q={0};if(!query_parse(s,&q))return JG_SCOPE_NONE;
    if(q.op==RQ_PATH||q.op==RQ_CHAIN_COUNT||q.op==RQ_COMMON_PARENT||q.rel.mode==RF_MANAGER_CHAIN||
       (q.rel.s.rel==JG_INDIRECT_DEPENDS&&q.rel.mode==RF_INFERRED))return JG_SCOPE_EXPLICIT;
    return JG_SCOPE_PROJECTION;
}
static JgTruth combine(JgTruth a,JgTruth b){
    JgTruth c={a.pos||b.pos,a.neg||b.neg,a.conflict||b.conflict,jq_proof_union(a.proof,b.proof)};
    if(c.pos&&c.neg)c.conflict=true;
    return c;
}
static JgTruth through_two(const JgGraph*g,JgRel first,JgRel second,JqSpan a,JqSpan b){
    JgTruth res={0};if(jq_eq(a,b))return res;
    /* 二世代・二段を親一般の閉包と混同しない。適用成分の閉路は棄権。 */
    if(first==JG_PARENT||first==JG_FATHER||first==JG_MOTHER){
        JgTruth integrity=jg_relate(g,JG_PARENT,a,b,true,true);
        if(integrity.conflict){res.conflict=true;return res;}
    }
    for(size_t i=0;i<g->n;i++){
        JqSpan mid=g->name[i];if(jq_eq(mid,a)||jq_eq(mid,b))continue;
        JgTruth x=jg_relate(g,first,a,mid,false,true),y=jg_relate(g,second,mid,b,false,true);
        if((x.conflict&&(y.pos||y.conflict))||(y.conflict&&x.pos)){res.conflict=true;return res;}
        if(x.pos&&y.pos){res.pos=true;res.proof=jq_proof_union(x.proof,y.proof);return res;}
    }
    return res;
}
static JgTruth shared_parent(const JgGraph*g,JqSpan a,JqSpan b){
    JgTruth r={0};if(jq_eq(a,b))return r;
    for(size_t j=0;j<g->n;j++){
        JqSpan parent=g->name[j];
        if(jq_eq(parent,a)||jq_eq(parent,b))continue;
        JgTruth x=jg_relate(g,JG_PARENT,parent,a,false,true),y=jg_relate(g,JG_PARENT,parent,b,false,true);
        if((x.conflict&&(y.pos||y.conflict))||(y.conflict&&x.pos)){r.conflict=true;return r;}
        if(x.pos&&y.pos){r.pos=true;r.proof=jq_proof_union(x.proof,y.proof);return r;}
    }
    return r;
}
static JgTruth indirect_depends(const JgGraph*g,JqSpan a,JqSpan b){
    JgTruth t=jg_relate(g,JG_INDIRECT_DEPENDS,a,b,false,false);
    if(t.conflict||jq_eq(a,b))return t;
    for(size_t j=0;j<g->n;j++){
        JqSpan mid=g->name[j];if(jq_eq(mid,a)||jq_eq(mid,b))continue;
        JgTruth first=jg_relate(g,JG_DEPENDS,a,mid,false,false);
        JgTruth rest=jg_relate(g,JG_DEPENDS,mid,b,true,false);
        if((first.conflict&&(rest.pos||rest.conflict))||(rest.conflict&&first.pos)){t.conflict=true;return t;}
        if(first.pos&&rest.pos){
            JgTruth derived={true,false,false,jq_proof_union(first.proof,rest.proof)};
            return combine(t,derived);
        }
    }
    return t;
}
static JgTruth rel_truth(const JgGraph*g,Relation r){
    JqSpan a=r.s.a,b=r.s.b;if(r.s.reverse){JqSpan z=a;a=b;b=z;}
    if(r.s.rel==JG_INDIRECT_DEPENDS)return indirect_depends(g,a,b);
    JgTruth explicit=jg_relate(g,r.s.rel,a,b,r.mode==RF_INFERRED&&jg_transitive(r.s.rel),true);
    switch(r.mode){
    case RF_GRANDPARENT:return combine(explicit,through_two(g,JG_PARENT,JG_PARENT,a,b));
    case RF_GRANDFATHER:return combine(explicit,through_two(g,JG_FATHER,JG_PARENT,a,b));
    case RF_GRANDMOTHER:return combine(explicit,through_two(g,JG_MOTHER,JG_PARENT,a,b));
    case RF_SIBLING:return combine(explicit,shared_parent(g,a,b));
    case RF_ANCESTOR:return jg_relate(g,JG_ANCESTOR,a,b,true,true);
    case RF_MANAGER_CHAIN:return through_two(g,JG_BOSS,JG_BOSS,a,b);
    default:return explicit;
    }
}
bool jg_rel_query(const char*b,const char*q,Evidence*out,bool*polar){
    *polar=false;RelationQuery r={0};if(!query_parse(jg_query(q),&r))return true;
    JgGraph*g=calloc(1,sizeof*g);if(!g)return false;
    JqScan scan={b,NULL,0,false};JqClause c;
    while(jq_next(&scan,&c))(void)jg_rel_observe(c.text,g,c.proof);
    if(scan.invalid||g->invalid){free(g);return true;}
    const char*source="提示資料（日本語の明示関係・親族・所有・依存）";bool ok=true;JqSpan proof={0};char answer[CHAT_TEXT_MAX]={0};
    if(r.op==RQ_POLAR)ok=jg_emit_truth(out,rel_truth(g,r.rel),r.rel.s.neg,source,polar);
    else if(r.op==RQ_PATH||r.op==RQ_CHAIN_COUNT){
        size_t path[JG_NODES],n=0;
        if(jg_path(g,JG_DEPENDS,r.rel.s.a,r.rel.s.b,r.op==RQ_PATH,path,&n,&proof)){
            if(r.op==RQ_CHAIN_COUNT){int k=snprintf(answer,sizeof answer,"%zu",n-1);if(k>0&&(size_t)k<sizeof answer)ok=jq_evidence(out,answer,proof,source,"reading-ja-relation-v1",polar,false);}
            else if(jg_path_text(g,path,n,answer))ok=jq_evidence(out,answer,proof,source,"reading-ja-relation-v1",polar,false);
        }
    }else{
        size_t count=0;
        for(size_t j=0;j<g->n;j++){
            JgTruth t={0};JqSpan name=g->name[j];
            if(r.op==RQ_COMMON_PARENT){
                JgTruth x=jg_relate(g,JG_PARENT,name,r.rel.s.a,false,true),y=jg_relate(g,JG_PARENT,name,r.rel.s.b,false,true);
                if(x.conflict||y.conflict)t.conflict=true;
                else if(x.pos&&y.pos){t.pos=true;t.proof=jq_proof_union(x.proof,y.proof);}
            }else{
                Relation rel=r.rel;rel.s.a=name;t=rel_truth(g,rel);
            }
            if(t.conflict){count=2;break;}
            if(t.pos){count++;if(count==1){(void)jq_copy(name,answer,sizeof answer);proof=t.proof;}}
        }
        if(count==1)ok=jq_evidence(out,answer,proof,source,"reading-ja-relation-v1",polar,false);
    }
    free(g);return ok;
}
