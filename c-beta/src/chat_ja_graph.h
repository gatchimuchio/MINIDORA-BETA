/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_JA_GRAPH_H
#define MD_CHAT_JA_GRAPH_H
#include "chat_ja_quant.h"

/* 語彙の一致ではなく型付けされた原文関係。採否は呼出側HDSに留める。
   未観測・未解決・矛盾・有限上限は空のEvidenceを返す。 */
#define JG_NODES 96u
#define JG_EDGES 1024u
typedef enum {
    JG_NORTH,JG_EAST,JG_ABOVE,JG_LEFT,JG_FRONT,JG_INSIDE,JG_ADJACENT,JG_NEAR,
    JG_ROAD,JG_MOVE_N,JG_MOVE_S,JG_MOVE_E,JG_MOVE_W,JG_MOVE_NE,JG_MOVE_NW,JG_MOVE_SE,JG_MOVE_SW,JG_NE,JG_NW,JG_SE,JG_SW,JG_DEPENDS,JG_INDIRECT_DEPENDS,JG_OWNS,JG_PART,JG_PARENT,JG_FATHER,JG_MOTHER,JG_SON,JG_DAUGHTER,
    JG_SIBLING,JG_BROTHER,JG_SISTER,JG_SPOUSE,JG_HUSBAND,JG_WIFE,JG_GRANDPARENT,JG_GRANDFATHER,JG_GRANDMOTHER,JG_ANCESTOR,JG_BOSS,JG_MEMBER,JG_MANAGES,JG_CAUSE,
    JG_REL_COUNT
} JgRel;
typedef struct {size_t a,b;JgRel rel;bool neg;JqSpan proof;} JgEdge;
typedef struct {JqSpan name[JG_NODES];size_t n;JgEdge edge[JG_EDGES];size_t count;bool invalid;} JgGraph;
typedef struct {bool pos,neg,conflict;JqSpan proof;} JgTruth;
typedef struct {JqSpan a,b;JgRel rel;bool neg,reverse;} JgStatement;
typedef enum {JG_SCOPE_NONE,JG_SCOPE_EXPLICIT,JG_SCOPE_PROJECTION} JgScope;

JqSpan jg_query(const char*);
bool jg_atom(JqSpan);
bool jg_modal(JqSpan);
bool jg_topic(JqSpan,JqSpan*,JqSpan*);
bool jg_end(JqSpan*,const char*const*);
bool jg_copula(JqSpan*,bool*);
bool jg_unknown(JqSpan);
bool jg_has(JqSpan,const char*);
size_t jg_node(JgGraph*,JqSpan,bool);
bool jg_add(JgGraph*,JgStatement,JqSpan);
bool jg_symmetric(JgRel);
bool jg_transitive(JgRel);
bool jg_irreflexive(JgRel);
JgTruth jg_relate(const JgGraph*,JgRel,JqSpan,JqSpan,bool,bool);
bool jg_path(const JgGraph*,JgRel,JqSpan,JqSpan,bool, size_t[JG_NODES],size_t*,JqSpan*);
bool jg_path_text(const JgGraph*,const size_t*,size_t,char[CHAT_TEXT_MAX]);
bool jg_emit_truth(Evidence*,JgTruth,bool,const char*,bool*);
bool jg_space_observe(JqSpan,JgGraph*,JqSpan);
bool jg_rel_observe(JqSpan,JgGraph*,JqSpan);
JgScope jg_space_scope(JqSpan);
JgScope jg_rel_scope(JqSpan);
JgScope jg_logic_scope(JqSpan);
bool jg_space_query(const char*,const char*,Evidence*,bool*);
bool jg_rel_query(const char*,const char*,Evidence*,bool*);
bool jg_logic_query(const char*,const char*,Evidence*,bool*);
bool reading_ja_graph_scope(const char*);
bool reading_ja_graph_coordinates(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
#endif
