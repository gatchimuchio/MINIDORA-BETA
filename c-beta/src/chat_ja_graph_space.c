/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_graph.h"

typedef struct{JgRel rel;bool inverse;} Axis;
typedef struct{JqSpan a,b;Axis axis[2];size_t n;bool neg;} SpaceRelation;
typedef enum{SP_POLAR,SP_DIRECTION,SP_LOCATE,SP_ROUTE,SP_HOPS,SP_REACH,SP_DIRECT,SP_MOVE_DEST,SP_MOVE_DIRECTION} SpaceOp;
typedef struct{SpaceOp op;SpaceRelation rel;bool unique;} SpaceQuery;

static const struct{const char*surface;JgRel rel;bool inverse;JgRel second;bool inverse2;bool diagonal;} spatial[]={
    {"の北東側",JG_NORTH,false,JG_EAST,false,true},{"の北西側",JG_NORTH,false,JG_EAST,true,true},
    {"の南東側",JG_NORTH,true,JG_EAST,false,true},{"の南西側",JG_NORTH,true,JG_EAST,true,true},
    {"の北東",JG_NORTH,false,JG_EAST,false,true},{"の北西",JG_NORTH,false,JG_EAST,true,true},
    {"の南東",JG_NORTH,true,JG_EAST,false,true},{"の南西",JG_NORTH,true,JG_EAST,true,true},
    {"の北側",JG_NORTH,false,0,false,false},{"の北",JG_NORTH,false,0,false,false},{"より北",JG_NORTH,false,0,false,false},{"より北側",JG_NORTH,false,0,false,false},
    {"の南側",JG_NORTH,true,0,false,false},{"の南",JG_NORTH,true,0,false,false},{"より南",JG_NORTH,true,0,false,false},{"より南側",JG_NORTH,true,0,false,false},
    {"の東側",JG_EAST,false,0,false,false},{"の東",JG_EAST,false,0,false,false},{"より東",JG_EAST,false,0,false,false},{"より東側",JG_EAST,false,0,false,false},
    {"の西側",JG_EAST,true,0,false,false},{"の西",JG_EAST,true,0,false,false},{"より西",JG_EAST,true,0,false,false},{"より西側",JG_EAST,true,0,false,false},
    {"の上方",JG_ABOVE,false,0,false,false},{"の上側",JG_ABOVE,false,0,false,false},{"の上",JG_ABOVE,false,0,false,false},{"より上",JG_ABOVE,false,0,false,false},
    {"の下方",JG_ABOVE,true,0,false,false},{"の下側",JG_ABOVE,true,0,false,false},{"の下",JG_ABOVE,true,0,false,false},{"より下",JG_ABOVE,true,0,false,false},
    {"の左側",JG_LEFT,false,0,false,false},{"の左",JG_LEFT,false,0,false,false},{"より左",JG_LEFT,false,0,false,false},
    {"の右側",JG_LEFT,true,0,false,false},{"の右",JG_LEFT,true,0,false,false},{"より右",JG_LEFT,true,0,false,false},
    {"の前方",JG_FRONT,false,0,false,false},{"の前側",JG_FRONT,false,0,false,false},
    {"の後方",JG_FRONT,true,0,false,false},{"の後ろ側",JG_FRONT,true,0,false,false},{"の後ろ",JG_FRONT,true,0,false,false},
    {"の内部",JG_INSIDE,false,0,false,false},{"の内側",JG_INSIDE,false,0,false,false},{"の中",JG_INSIDE,false,0,false,false},
    {"の隣",JG_ADJACENT,false,0,false,false},{"に隣接",JG_ADJACENT,false,0,false,false},{"と隣接",JG_ADJACENT,false,0,false,false},
    {"の近く",JG_NEAR,false,0,false,false},{"に近接",JG_NEAR,false,0,false,false}
};
static bool pair_valid(JqSpan a,JqSpan b){return jg_atom(a)&&jg_atom(b);}
static bool spatial_suffix(JqSpan s,SpaceRelation*r){
    for(size_t i=0;i<sizeof spatial/sizeof*spatial;i++){
        JqSpan name=s;if(!jq_cut_suffix(&name,spatial[i].surface)||!jg_atom(name))continue;
        r->b=name;r->n=spatial[i].diagonal?2:1;
        r->axis[0]=(Axis){spatial[i].rel,spatial[i].inverse};
        if(r->n==2)r->axis[1]=(Axis){spatial[i].second,spatial[i].inverse2};
        return true;
    }
    return false;
}
static bool space_relation(JqSpan s,SpaceRelation*r){
    bool neg=false;
    static const char*const nforms[]={"に位置していない","に位置していません","に位置しない","にはない","にない","にいない","に存在しない","していない","していません","しない","しません",NULL};
    static const char*const pforms[]={"に位置している","に位置しています","に位置する","に位置します","に存在する","に存在します","にあります","にある","にいます","にいる","している","しています","する","します",NULL};
    if(jg_end(&s,nforms))neg=true;
    else if(!jg_end(&s,pforms)){bool n=false;if(jg_copula(&s,&n))neg=n;}
    JqSpan a,b;if(!jg_topic(s,&a,&b)||!jg_atom(a))return false;
    if(spatial_suffix(b,r)){
        r->a=a;r->neg=neg;return true;
    }
    /* 明示的な物理的包含。集合の抽象所属とは区別する。 */
    JqSpan t=b;
    if(jq_cut_suffix(&t,"に収納されている")||jq_cut_suffix(&t,"に入っている")||jq_cut_suffix(&t,"に収められている")){
        if(!jg_atom(t))return false;
        *r=(SpaceRelation){a,t,{{JG_INSIDE,false},{0}},1,neg};return true;
    }
    if(jq_cut_suffix(&t,"を内包している")||jq_cut_suffix(&t,"を内部に含む")){
        if(!jg_atom(t))return false;
        *r=(SpaceRelation){a,t,{{JG_INSIDE,true},{0}},1,neg};return true;
    }
    return false;
}
static bool route_pair(JqSpan s,JqSpan*a,JqSpan*b){
    /* 起点・終点を別々に束縛する。逆向きの推測はしない。 */
    if(jq_split(s,"から",&*a,&*b)){
        if(!(jq_cut_suffix(b,"へ")||jq_cut_suffix(b,"に")||jq_cut_suffix(b,"まで")))return false;
        return pair_valid(*a,*b);
    }
    return false;
}
static const struct{const char*name;Axis axis[2];size_t n;JgRel movement,diagonal;} movement[]={
    {"北東",{{JG_NORTH,false},{JG_EAST,false}},2,JG_MOVE_NE,JG_NE},
    {"北西",{{JG_NORTH,false},{JG_EAST,true}},2,JG_MOVE_NW,JG_NW},
    {"南東",{{JG_NORTH,true},{JG_EAST,false}},2,JG_MOVE_SE,JG_SE},
    {"南西",{{JG_NORTH,true},{JG_EAST,true}},2,JG_MOVE_SW,JG_SW},
    {"北",{{JG_NORTH,false},{0}},1,JG_MOVE_N,JG_REL_COUNT},
    {"南",{{JG_NORTH,true},{0}},1,JG_MOVE_S,JG_REL_COUNT},
    {"東",{{JG_EAST,false},{0}},1,JG_MOVE_E,JG_REL_COUNT},
    {"西",{{JG_EAST,true},{0}},1,JG_MOVE_W,JG_REL_COUNT},
};
static size_t move_prefix(JqSpan*s){
    for(size_t j=0;j<sizeof movement/sizeof*movement;j++){
        if(jq_starts(*s,movement[j].name)){
            JqSpan x={s->a+strlen(movement[j].name),s->z};
            const char*markers[]={"へ進むと","に進むと","へ移動すると","に移動すると","へ進めば","へ移動すれば",NULL};
            for(size_t k=0;markers[k];k++)if(jq_starts(x,markers[k])){
                x.a+=strlen(markers[k]);*s=x;return j;
            }
        }
    }
    return sizeof movement/sizeof*movement;
}
static JgRel diagonal_for(const SpaceRelation*r){
    if(r->n!=2)return JG_REL_COUNT;
    return r->axis[0].inverse?(r->axis[1].inverse?JG_SW:JG_SE):(r->axis[1].inverse?JG_NW:JG_NE);
}
static bool motion_statement(JqSpan s,JgGraph*g,JqSpan proof){
    JqSpan a,tail;
    if(!jq_split(s,"から",&a,&tail)||!jg_atom(a))return false;
    size_t m=move_prefix(&tail);
    if(m>=sizeof movement/sizeof*movement)return false;
    if(!jg_end(&tail,(const char*const[]){"に着く","に到着する","に到着します","に到達する","に到達します","に行ける","に行けます",NULL})||!jg_atom(tail))return false;
    (void)jg_add(g,(JgStatement){a,tail,JG_ROAD,false,false},proof);
    (void)jg_add(g,(JgStatement){a,tail,movement[m].movement,false,false},proof);
    for(size_t j=0;j<movement[m].n;j++)(void)jg_add(g,(JgStatement){tail,a,movement[m].axis[j].rel,false,movement[m].axis[j].inverse},proof);
    return true;
}
static bool route_statement(JqSpan s,JgGraph*g,JqSpan proof){
    JqSpan a,b;
    static const char*const positive[]={"へ移動できる","へ行ける","へ通行できる","へ直通する","へ進める","へ通じている","に移動できる","に行ける","に通行できる","まで移動できる","まで行ける","への道がある","への道路がある","への直通路がある","への一方通行路がある",NULL};
    static const char*const negative[]={"へ移動できない","へ行けない","へ通行できない","へ直通できない","へ進めない","に移動できない","に行けない","への道がない","への道路がない","への直通路がない",NULL};
    JqSpan x=s;bool neg=false;
    if(jg_end(&x,negative))neg=true;
    else if(!jg_end(&x,positive)){
        if(jg_end(&x,(const char*const[]){"は道路でつながっている","は道路で結ばれている","は道で結ばれている","は相互に通行できる","は双方向に移動できる","は行き来できる",NULL})){
            if(!jq_split(x,"と",&a,&b)||!pair_valid(a,b))return false;
            (void)jg_add(g,(JgStatement){a,b,JG_ROAD,false,false},proof);
            (void)jg_add(g,(JgStatement){b,a,JG_ROAD,false,false},proof);return true;
        }
        return false;
    }
    if(!jq_split(x,"から",&a,&b)||!pair_valid(a,b))return false;
    (void)jg_add(g,(JgStatement){a,b,JG_ROAD,neg,false},proof);return true;
}
bool jg_space_observe(JqSpan s,JgGraph*g,JqSpan proof){
    if(jg_modal(s)||jg_has(s,"なら")||jg_has(s,"場合")||jg_has(s,"もし"))return false;
    if(motion_statement(s,g,proof)||route_statement(s,g,proof))return true;
    SpaceRelation r={0};if(!space_relation(s,&r))return false;
    /* 対角方向は複合型としても保持。否定を一軸ずつに配分しない。 */
    if(r.n==2)(void)jg_add(g,(JgStatement){r.a,r.b,diagonal_for(&r),r.neg,false},proof);
    if(r.n==2&&r.neg)return true;
    for(size_t j=0;j<r.n;j++)(void)jg_add(g,(JgStatement){r.a,r.b,r.axis[j].rel,r.neg,r.axis[j].inverse},proof);
    return true;
}
static bool space_query_parse(JqSpan s,SpaceQuery*q){
    JqSpan a,b,x=s,y;
    if(jg_modal(s))return false;
    JqSpan origin,move;
    if(jq_split(s,"から",&origin,&move)&&jg_atom(origin)){
        size_t m=move_prefix(&move);
        if(m<sizeof movement/sizeof*movement){
            if(jg_end(&move,(const char*const[]){"に着く","に到着する","に到着します","に到達する","に到達します","に行ける","に行けます",NULL})&&jg_unknown(move)){
                q->op=SP_MOVE_DEST;q->rel.a=origin;q->rel.axis[0].rel=movement[m].movement;return true;
            }
        }
    }
    /* 経路指定、最小区間数、明示到達可能性。距離最短とは区別する。 */
    if(jg_topic(s,&a,&b)){
        x=a;
        if(jq_cut_suffix(&x,"の最少区間数")||jq_cut_suffix(&x,"の最小区間数")||jq_cut_suffix(&x,"の最少移動回数")||jq_cut_suffix(&x,"の最小移動回数")){
            if(!route_pair(x,&q->rel.a,&q->rel.b))return false;
            q->op=SP_HOPS;return jq_is(b,"何区間")||jq_is(b,"何回")||jq_is(b,"いくつ")||jq_is(b,"何");
        }
        if(jq_cut_suffix(&x,"の経路")||jq_cut_suffix(&x,"の最少区間経路")||jq_cut_suffix(&x,"の移動経路")){
            if(!route_pair(x,&q->rel.a,&q->rel.b))return false;
            q->op=SP_ROUTE;q->unique=true;
            return jg_unknown(b)||jq_is(b,"どうなる");
        }
        if(jq_cut_suffix(&x,"の経路の一例")){
            if(!route_pair(x,&q->rel.a,&q->rel.b))return false;
            q->op=SP_ROUTE;q->unique=false;return jg_unknown(b);
        }
        if(jq_is(b,"どの方向")||jq_is(b,"何方向")||jq_is(b,"どちらの方向")){
            if(route_pair(a,&q->rel.b,&q->rel.a)){q->op=SP_DIRECTION;return true;}
        }
        if(jg_atom(a)){
            y=b;
            (void)jg_end(&y,(const char*const[]){"にあります","にある","にいます","にいる","に位置している","に位置する","に位置します",NULL});
            if(jq_cut_suffix(&y,"のどちら側")||jq_cut_suffix(&y,"のどちら")||jq_cut_suffix(&y,"から見てどの方向")||jq_cut_suffix(&y,"から見てどちら")||jq_cut_suffix(&y,"のどこ")){
                if(!jg_atom(y))return false;
                q->op=SP_DIRECTION;q->rel.a=a;q->rel.b=y;return true;
            }
        }
        if(jg_unknown(b)){
            x=a;
            if(jq_cut_suffix(&x,"にあるもの")||jq_cut_suffix(&x,"にあるの")||jq_cut_suffix(&x,"にある施設")||jq_cut_suffix(&x,"にある場所")||jq_cut_suffix(&x,"にいるの")){
                if(!spatial_suffix(x,&q->rel))return false;
                q->op=SP_LOCATE;return true;
            }
        }
    }
    x=s;
    bool n=false,direct=false;
    if(jg_end(&x,(const char*const[]){"へ直接行けない","に直接行けない","への直通路がない","への道がない",NULL})){n=true;direct=true;}
    else if(jg_end(&x,(const char*const[]){"へ直接行ける","へ直接行けます","に直接行ける","に直接行けます","への直通路がある","への道路がある","への道がある","へ直通できます","へ直通できる",NULL}))direct=true;
    else if(jg_end(&x,(const char*const[]){"へ行けない","に行けない","へ到達できない","に到達できない","へ移動できない",NULL}))n=true;
    else if(!jg_end(&x,(const char*const[]){"へ行ける","へ行けます","に行ける","に行けます","まで行ける","まで行けます","へ到達できる","へ到達できます","に到達できる","に到達できます","へ移動できる","へ移動できます",NULL})){
        if(space_relation(s,&q->rel)){q->op=SP_POLAR;return true;}
        return false;
    }
    if(!jq_split(x,"から",&q->rel.a,&q->rel.b)||!pair_valid(q->rel.a,q->rel.b))return false;
    q->rel.neg=n;q->op=direct?SP_DIRECT:SP_REACH;return true;
}
JgScope jg_space_scope(JqSpan s){
    SpaceQuery q={0};if(!space_query_parse(s,&q))return JG_SCOPE_NONE;
    return q.op==SP_POLAR?JG_SCOPE_PROJECTION:JG_SCOPE_EXPLICIT;
}
static JgTruth spatial_truth(const JgGraph*g,const SpaceRelation*r){
    JgTruth result={0};bool all=true,neg=false;
    for(size_t i=0;i<r->n;i++){
        Axis a=r->axis[i];JqSpan x=r->a,y=r->b;if(a.inverse){JqSpan p=x;x=y;y=p;}
        JgTruth t=jg_relate(g,a.rel,x,y,jg_transitive(a.rel),false);
        if(t.conflict){result.conflict=true;return result;}
        if(!t.pos)all=false;
        if(t.neg){neg=true;result.proof=jq_proof_union(result.proof,t.proof);}
        else if(t.pos)result.proof=jq_proof_union(result.proof,t.proof);
    }
    result.pos=all;result.neg=neg;
    if(r->n==2){
        JgTruth compound=jg_relate(g,diagonal_for(r),r->a,r->b,false,false);
        result.pos=result.pos||compound.pos;result.neg=result.neg||compound.neg;
        result.conflict=compound.conflict||(result.pos&&result.neg);
        result.proof=jq_proof_union(result.proof,compound.proof);
    }
    return result;
}
static bool direction(const JgGraph*g,JqSpan a,JqSpan b,char out[CHAT_TEXT_MAX],JqSpan*proof){
    JgRel modes[]={JG_NORTH,JG_EAST,JG_ABOVE,JG_LEFT,JG_FRONT,JG_INSIDE};
    static const char*const pos[]={"北","東","上","左","前方","中"};
    static const char*const neg[]={"南","西","下","右","後方","外"};
    int dirs[6]={0};JqSpan pr[6]={0};
    for(size_t j=0;j<6;j++){
        JgTruth p=jg_relate(g,modes[j],a,b,jg_transitive(modes[j]),false),n=jg_relate(g,modes[j],b,a,jg_transitive(modes[j]),false);
        if(p.conflict||n.conflict||(p.pos&&n.pos))return false;
        if(p.pos){dirs[j]=1;pr[j]=p.proof;}else if(n.pos&&j!=5){dirs[j]=-1;pr[j]=n.proof;}
        else if(j==5&&p.neg){dirs[j]=-1;pr[j]=p.proof;}
    }
    if(dirs[0]||dirs[1]){
        out[0]=0;for(size_t j=0;j<2;j++)if(dirs[j]){
            strcat(out,dirs[j]>0?pos[j]:neg[j]);*proof=jq_proof_union(*proof,pr[j]);
        }
        return true;
    }
    size_t count=0;for(size_t j=2;j<6;j++)if(dirs[j]){count++;strcpy(out,dirs[j]>0?pos[j]:neg[j]);*proof=jq_proof_union(*proof,pr[j]);}
    return count==1;
}
bool jg_space_query(const char*b,const char*q,Evidence*out,bool*polar){
    *polar=false;SpaceQuery r={0};if(!space_query_parse(jg_query(q),&r))return true;
    JgGraph*g=calloc(1,sizeof*g);if(!g)return false;
    JqScan scan={b,NULL,0,false};JqClause c;
    while(jq_next(&scan,&c))(void)jg_space_observe(c.text,g,c.proof);
    if(g->invalid||scan.invalid){free(g);return true;}
    bool ok=true;const char*source="提示資料（日本語の空間・方向・経路）";
    char answer[CHAT_TEXT_MAX]={0};JqSpan proof={0};
    if(r.op==SP_POLAR)ok=jg_emit_truth(out,spatial_truth(g,&r.rel),r.rel.neg,source,polar);
    else if(r.op==SP_DIRECTION){
        if(direction(g,r.rel.a,r.rel.b,answer,&proof))ok=jq_evidence(out,answer,proof,source,"reading-ja-space-v1",polar,false);
    }else if(r.op==SP_MOVE_DEST){
        size_t count=0;for(size_t j=0;j<g->n;j++){
            JqSpan name=g->name[j];if(jq_eq(r.rel.a,name))continue;
            JgTruth t=jg_relate(g,r.rel.axis[0].rel,r.rel.a,name,false,false);
            if(t.conflict){count=2;break;}
            if(t.pos){count++;if(count==1){(void)jq_copy(name,answer,sizeof answer);proof=t.proof;}}
        }
        if(count==1)ok=jq_evidence(out,answer,proof,source,"reading-ja-movement-v1",polar,false);
    }else if(r.op==SP_LOCATE){
        size_t count=0;
        for(size_t i=0;i<g->n;i++)if(!jq_eq(g->name[i],r.rel.b)){
            r.rel.a=g->name[i];JgTruth t=spatial_truth(g,&r.rel);
            if(t.conflict){count=2;break;}
            if(t.pos){count++;if(count==1){(void)jq_copy(g->name[i],answer,sizeof answer);proof=t.proof;}}
        }
        if(count==1)ok=jq_evidence(out,answer,proof,source,"reading-ja-space-v1",polar,false);
    }else if(r.op==SP_DIRECT){
        ok=jg_emit_truth(out,jg_relate(g,JG_ROAD,r.rel.a,r.rel.b,false,false),r.rel.neg,source,polar);
    }else{
        size_t path[JG_NODES],n=0;
        if(jg_path(g,JG_ROAD,r.rel.a,r.rel.b,r.unique,path,&n,&proof)){
            if(r.op==SP_REACH){
                ok=jq_evidence(out,r.rel.neg?"反証":"一致",proof,source,"reading-ja-route-v1",polar,true);
            }else if(r.op==SP_HOPS){int len=snprintf(answer,sizeof answer,"%zu",n-1);if(len>0&&(size_t)len<sizeof answer)ok=jq_evidence(out,answer,proof,source,"reading-ja-route-v1",polar,false);}
            else if(jg_path_text(g,path,n,answer))ok=jq_evidence(out,answer,proof,source,"reading-ja-route-v1",polar,false);
        }
        /* 閉世界を仮定しない。未知の辺の欠落は到達不能の証明ではない。 */
    }
    free(g);return ok;
}
