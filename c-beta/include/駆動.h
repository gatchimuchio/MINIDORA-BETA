/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MINIDORA_DRIVE_H
#define MINIDORA_DRIVE_H
#include "状態.h"
/* 信頼済みネイティブ作用の登録境界。データや指示原文から関数を登録しない。
 * callbackは供給した結果を呼出終了後返却値の複製まで生存させる。
 * 状態写しはcallback内だけ有効。非同期の保持を禁止する。
 * MD_INVALID/MD_NOMEM はC境界の失敗。 Pythonの例外名を捏造しない。 */
typedef MdStatus (*MdValueCall)(const MdValue *state,const MdValue *target,void *context,const MdValue **result);
typedef struct {
    const char *id;
    const MdValue *spec;
    MdValueCall opportunity,execute;
    void *context;
} MdNativeAction;
typedef MdStatus (*MdSupplyCall)(const MdValue *state,void *context,const MdNativeAction **actions,size_t *count);
typedef struct {const char *id,*version;MdSupplyCall supply;void *context;} MdNativeSupplier;
/* 結果配列は所有。各登録のID/仕様/関数/文脈は信頼済み登録元の寿命。 */
typedef struct {MdNativeAction *actions;size_t count;bool capacity_exhausted;} MdNativeActions;
void md_native_actions_free(MdNativeActions *actions);
MdStatus md_acquire_actions(const MdValue *state,const MdNativeAction *base,size_t base_count,
    const MdNativeSupplier *suppliers,size_t supplier_count,size_t capacity,MdNativeActions *out);
MdStatus md_acquire_opportunity(const MdValue *state,const MdNativeAction *action,MdOwnedValue *out);
MdStatus md_execute_action(const MdValue *state,const MdNativeAction *action,const MdValue *selected,MdOwnedValue *out);
typedef struct {const char *id,*version;MdValueCall verify;void *context;} MdNativeVerifier;
MdStatus md_verify_group(const MdValue *state,const MdValue *target,const MdNativeVerifier *verifiers,size_t count,MdOwnedValue *out);
/* 射影成功後の通常循環記録:
 * (新状態, 状態差, HDS作用記録, 最良尺度, 更新進展台帳, 作用結果)
 * 契約違反はMD_INVALID。失敗終端・失敗記録は通常循環の未移植境界。 */
MdStatus md_action_record(const MdValue *before,const MdValue *op,const MdValue *action,const MdValue *original_spec,
 const MdValue *contract,const MdValue *necessary,const MdValue *best,const MdValue *ledger,const MdValue *planned,
 const MdValue *future,const MdValue *exploration,size_t number,MdOwnedValue *out);
/* P01を実際のHDS作用仕様・目的経路・計画型へ接続。 */
MdStatus md_route_specs(const MdValue *roots,const MdValue *specs,const MdValue *explicit_deps,MdOwnedValue *out);
MdStatus md_plan_specs(const MdValue *states,const MdValue *residual,const MdValue *required,const MdValue *available,
 const MdValue *required_nodes,const MdValue *specs,const MdValue *constraints,size_t max_depth,size_t max_states,size_t max_cost,MdOwnedValue *out);
/* 不足構成・観測・正本記憶。観測器の取得には状態写しと要求、検証には
 * 要求と観測値を渡す。値・資料のみ返し、採否はC側で決める。 */
typedef struct {
    const char *id,*version,*verification_version,*method;
    size_t cost;
    const char *const *permissions;size_t permission_count;
    MdValueCall get,verify;void *context;
} MdNativeObserver;
MdStatus md_shortage_extract(const MdValue *raw,MdOwnedValue *out);
MdStatus md_shortage_action(const MdValue *s,bool execute,MdOwnedValue *out);
MdStatus md_observation_requests(const MdValue *rec,const MdValue *requested,const MdValue *hypotheses,const MdValue *existing,size_t capacity,MdOwnedValue *out);
MdStatus md_memory_update(const MdValue *mem,const MdValue *docs,MdOwnedValue *out);
MdStatus md_memory_plan(const MdValue *mem,const MdValue *query,const MdValue *words,const MdValue *evidence,size_t count,MdOwnedValue *out);
MdStatus md_memory_consume(const MdValue *plan,const MdValue *mem,const MdValue *query,const MdValue *evidence,MdOwnedValue *out);
MdStatus md_observation_action(const MdValue *s,const MdValue *request,const MdNativeObserver *observer,size_t reuse,bool execute,MdOwnedValue *out);
MdStatus md_draft_action(const MdValue *s,const MdValue *id,const MdNativeVerifier *verifiers,size_t count,bool execute,MdOwnedValue *out);
MdStatus md_final_validation_action(const MdValue *s,const MdNativeVerifier *verifiers,size_t count,bool execute,MdOwnedValue *out);
MdStatus md_compress_document(const MdValue *doc,const MdValue *words,size_t max_chars,MdOwnedValue *out);
MdStatus md_compression_action(const MdValue *s,size_t threshold,size_t max_chars,bool execute,MdOwnedValue *out);
typedef struct {
    const MdNativeObserver *observers; size_t observer_count;
    const MdNativeVerifier *draft_verifiers; size_t draft_verifier_count;
    const MdNativeVerifier *final_verifiers; size_t final_verifier_count;
} MdCycleExtensions;
/* 通常循環: 登録純粋作用、観測・不足構成・草案/最終検証・圧縮、
 * 目的経路、有限予算・権限・未来制約、修復条件、標準選択、適応記憶。
 * 仮説/枝/形成・有効な指示・探索・再開は未統合。未対応の実行はMD_UNSUPPORTED。
 * 戻り (HDS実行結果, 作用経験列, 経路経験列)。経過時間計装は未実装で0。 */
typedef bool (*MdStopCall)(void *context);
MdStatus md_run_cycle(const MdValue *initial,const MdNativeAction *base,size_t base_count,
 const MdNativeSupplier *suppliers,size_t supplier_count,const MdValue *policy,const MdValue *future_constraints,
 const MdValue *local_experiences,const MdValue *path_experiences,size_t experience_capacity,size_t max_actions,
 MdStopCall stop,void *stop_context,MdOwnedValue *out);
MdStatus md_run_cycle_ex(const MdValue *initial,const MdNativeAction *base,size_t base_count,
 const MdNativeSupplier *suppliers,size_t supplier_count,const MdValue *policy,const MdValue *future_constraints,
 const MdValue *local_experiences,const MdValue *path_experiences,size_t experience_capacity,size_t max_actions,
 MdStopCall stop,void *stop_context,const MdCycleExtensions *extensions,MdOwnedValue *out);
MdStatus md_function_opportunity(const MdValue *state,const MdValue *spec,const MdValue *declared,bool predicate,const MdValue *explicit_input,const MdValue *explicit_meaning,MdOwnedValue *out);
#endif
