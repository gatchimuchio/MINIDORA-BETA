/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MINIDORA_STATE_H
#define MINIDORA_STATE_H
#include "値.h"
#include <stdint.h>
/*
 * P03: 固定Python型の明示的MdValue射影を消費する状態更新境界。
 * 正本の値・型名・フィールドを保持する。Python実行時オブジェクトには依存しない。
 * 入力は有効な型の射影。ID/ノード名にNULを含めない。
 * updateは入力を複製し、結果の値木は専用ownerに所有される。
 */
typedef struct {
    const MdValue *state, *difference;
    void *owner;
} MdStateUpdate;
void md_state_update_free(MdStateUpdate *result);
MdStatus md_state_signature(const MdValue *state,char hex[65]);
MdStatus md_state_node_signature(const MdValue *state,const char *node,char hex[65]);
MdStatus md_state_recognition_signature(const MdValue *recognition,char hex[65]);
MdStatus md_state_node_valid(const MdValue *state,const char *node,bool *valid);
/* 依存の非循環・有効性と、明示指示の達成・維持・返却条件の閉包。 */
MdStatus md_state_closed(const MdValue *state,bool *closed);
MdStatus md_state_update(const MdValue *before,const MdValue *action,MdStateUpdate *result);
/* 目的契約・目的接続ノード（残差・認識座標・観測要求・指示条件を含む）。 */
MdStatus md_purpose_contract_signature(const MdValue *state,char hex[65]);
MdStatus md_purpose_node_signature(const MdValue *state,const char *node,char hex[65]);
MdStatus md_purpose_node_valid(const MdValue *state,const char *node,bool *valid);
/* 固定版標準作用選択。経験は既存の経路経験の射影。候補無しはSIZE_MAX。 */
MdStatus md_state_select(const MdValue *state,const MdValue *opportunities,const MdValue *history,const MdValue *path_experiences,size_t *selected);
/* 汎用所有値。結果と入力の寿命は独立。 */
typedef struct { const MdValue *value; void *owner; } MdOwnedValue;
void md_owned_value_free(MdOwnedValue *value);
MdStatus md_purpose_observe(const MdValue *state,const MdValue *contract,const MdValue *necessary,MdOwnedValue *out);
MdStatus md_purpose_unsatisfied(const MdValue *state,const MdValue *required_rec,const MdValue *repair_state,const MdValue *repair_rec,const MdValue *necessary,MdOwnedValue *out);
MdStatus md_purpose_action_related(const MdValue *state,const MdValue *op,const MdValue *spec,const MdValue *related,const MdValue *required_rec,const MdValue *repair_state,const MdValue *repair_rec,const MdValue *necessary,bool *result);
MdStatus md_purpose_effect_observed(const MdValue *delta,const MdValue *spec,bool *result);
MdStatus md_purpose_unfulfilled_signature(const MdValue *observation,char hex[65]);
/* (新規進展有無, 最良尺度, 新規ノード, 更新台帳) */
MdStatus md_purpose_progress(const MdValue *before,const MdValue *after,const MdValue *best,const MdValue *ledger,MdOwnedValue *out);
/* 指示境界。verifier_contracts は稼働検証器の (ID,版) タプル列。 */
MdStatus md_instruction_observe(const MdValue *state,MdOwnedValue *out);
MdStatus md_instruction_targets(const MdValue *state,MdOwnedValue *out);
MdStatus md_instruction_start(const MdValue *state,const MdValue *verifier_contracts,bool start_conditions,MdOwnedValue *out);
MdStatus md_instruction_maintain(const MdValue *state,MdOwnedValue *out);
MdStatus md_instruction_correspondence(const MdValue *state,const MdValue *action_id,const MdValue *spec,MdOwnedValue *out);
MdStatus md_instruction_action(const MdValue *state,const MdValue *action_id,const MdValue *spec,MdOwnedValue *out);
MdStatus md_instruction_connect_spec(const MdValue *state,const MdValue *spec,MdOwnedValue *out);
MdStatus md_instruction_condition_sources(const MdValue *state,const MdValue *nodes,MdOwnedValue *out);
MdStatus md_instruction_feedback(const MdValue *state,bool accepted,const MdValue *maintenance,MdOwnedValue *out);
MdStatus md_instruction_read_feedback(const MdValue *result,MdOwnedValue *out);
/* 射影結果: (新状態,状態差,証明・依存を補完した作用結果) */
MdStatus md_action_project(const MdValue *before,const MdValue *action,const MdValue *read,const MdValue *produced,MdOwnedValue *out);
/* (新状態,状態差,作用結果,前目的観測,後目的観測,進展組,読取,産出) */
MdStatus md_action_feedback(const MdValue *before,const MdValue *op,const MdValue *action,const MdValue *contract,const MdValue *necessary,const MdValue *best,const MdValue *ledger,MdOwnedValue *out);
MdStatus md_future_trace(const MdValue *established,const MdValue *residual,const MdValue *actions,const MdValue *specs,const MdValue *constraints,MdOwnedValue *out);
MdStatus md_opportunity_spec(const MdValue *original,const MdValue *op,MdOwnedValue *out);
MdStatus md_spec_nodes(const MdValue *spec,MdOwnedValue *out);
MdStatus md_expected_spec(const MdValue *spec,const MdValue *op,MdOwnedValue *out);
/* (補完機会, 入力準備済み)。探索回数は探索契約がある時のみ必須。 */
MdStatus md_opportunity_prepare(const MdValue *state,const MdValue *op,const MdValue *spec,const MdValue *repair_states,const MdValue *repair_rec,const MdValue *semantic_sig,const MdValue *exploration_count,MdOwnedValue *out);
MdStatus md_function_meaning_signature(const MdValue *state,const MdValue *spec,const MdValue *definition,const MdValue *version,const MdValue *explicit_meaning,const MdValue *explicit_input,MdOwnedValue *out);
/* 適応記憶。2種の経験列の所有は循環側。capacity は Python の deque 境界。 */
MdStatus md_experience_record(const MdValue *experiences,size_t capacity,const MdValue *op,const MdValue *result,const MdValue *delta,const MdValue *before,MdOwnedValue *out);
MdStatus md_experience_correct(const MdValue *experiences,const MdValue *op,MdOwnedValue *out);
MdStatus md_experience_record_run(const MdValue *experiences,size_t capacity,const MdValue *run,MdOwnedValue *out);
MdStatus md_experience_signature(const MdValue *local,const MdValue *paths,char out[65]);
MdStatus md_experience_path_evaluate(const MdValue *state,const MdValue *op,const MdValue *paths,int64_t *score,unsigned long long *length);
#endif
