/* SPDX-License-Identifier: Apache-2.0 */
/* Python Beta 1 の局所契約を移植するためのC17入口。完成した判断器ではない。 */
#ifndef MINIDORA_PORT_H
#define MINIDORA_PORT_H
#include <stdbool.h>
#include <stddef.h>

typedef enum { MD_OK, MD_INVALID, MD_NOMEM, MD_UNSUPPORTED } MdStatus;
typedef struct { const char *const *items; size_t count; } MdStrings;
typedef struct { const char *parent, *child; } MdEdge;
typedef struct { const char **items; size_t count; } MdSet;
/* 結果の文字列は入力と同じ寿命。配列だけ呼出側が解放する。 */
void md_set_free(MdSet *set);
bool md_edge_valid(MdEdge edge);
MdStatus md_reachable(MdStrings roots, const MdEdge *edges, size_t n,
                      bool upstream, MdSet *result);
/* 指定した目標と全上流の有効性・非循環性の照合。 */
typedef bool (*MdNodeValid)(const char *node, void *context);
MdStatus md_graph_closed(MdStrings goals, const MdEdge *edges, size_t n,
                         MdNodeValid valid, void *context, bool *closed);

typedef enum {
    MD_CONFIRMED, MD_PROVISIONAL, MD_WEAK, MD_CONFLICT, MD_CONDITIONAL,
    MD_UNOBSERVED, MD_SUSPENDED, MD_REJECTED, MD_EXPIRED
} MdRecognitionKind;
typedef struct { const char *id, *version, *signature; } MdDocument;
typedef struct { const char *document_id, *version, *signature; } MdSource;
typedef struct {
    const char *id;
    MdRecognitionKind kind;
    const MdSource *evidence; size_t evidence_count;
    size_t condition_count, counterevidence_count;
    MdStrings dependencies;
    const char *verification_contract;
} MdRecognition;
typedef struct {
    const MdRecognition *recognitions; size_t recognition_count;
    const MdDocument *documents; size_t document_count;
    MdStrings reevaluation; /* 正式な「認識:ID」ノード */
} MdRecognitionState;
/* 有効認識の原本照合・依存再帰。値の型契約/署名生成は後続移植。 */
MdStatus md_recognition_valid(const MdRecognitionState *state, const char *id, bool *valid);

typedef enum { MD_ALLOWED, MD_POLICY_RESTRICTION, MD_PERMISSION_RESTRICTION } MdPermission;
MdPermission md_permission(const char *action, MdStrings forbidden, MdStrings required, MdStrings allowed);

typedef bool (*MdApproval)(const void *, void *);
typedef bool (*MdProof)(const void *, const void *, void *);
typedef const void *(*MdExtension)(void *);
typedef struct {
    const void *output, *baseline, *extension;
    bool baseline_locked, extension_adopted;
    const char *reasons[3]; size_t reason_count;
} MdEnvelope;
MdStatus md_nonregression(const void *baseline, MdApproval baseline_approval,
                          MdExtension extension, MdApproval extension_approval,
                          MdProof proof, void *ctx, MdEnvelope *result);
MdStatus md_superior_evidence(const void *baseline, const void *extension,
                              MdApproval baseline_approval, MdApproval extension_approval,
                              MdProof proof, void *ctx, MdEnvelope *result);
/* 計画.py の型付き入出力集合を射影した契約。状態/残差効果は別欄。 */
typedef struct {
    const char *id;
    MdStrings inputs, outputs, purpose_dependencies, explicit_dependencies;
    MdStrings exploration_targets, exploration_acquires;
    MdStrings delete_states, add_residuals; /* 修飾済み「状態:」「残差:」 */
    bool complete_contract, exploration;
    size_t cost;
} MdActionSpec;
typedef enum { MD_GENERATE, MD_CONSUME, MD_PREPROCESS, MD_EXPLORE, MD_EXPECTED_ACQUISITION } MdConnectionKind;
typedef struct { const char *action, *node; MdConnectionKind kind; } MdConnection;
typedef struct {
    MdSet necessary, related, unconstructed, unrelated;
    MdConnection *connections; size_t connection_count;
} MdPurposeRoute;
void md_purpose_route_free(MdPurposeRoute *route);
MdStatus md_purpose_route(MdStrings roots,const MdActionSpec *specs,size_t n,MdPurposeRoute *result);
typedef struct { MdSet actions; size_t explored, cost; bool truncated; } MdPlan;
typedef bool (*MdPlanConstraint)(MdStrings established,void *ctx);
void md_plan_free(MdPlan *plan);
/* states/residualsは修飾済み。availableには残差/状態を混ぜても正本へ反映しない。 */
MdStatus md_plan(MdStrings states,MdStrings residuals,MdStrings required_states,
    MdStrings available,MdStrings required_nodes,const MdActionSpec *specs,size_t count,
    size_t max_depth,size_t max_states,size_t max_cost,MdPlanConstraint constraint,void *ctx,MdPlan *out);
#endif
