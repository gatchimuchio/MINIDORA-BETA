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
/* 通常循環の最初の実行可能領域: Cの登録純粋作用、状態/残差/成果の目的経路、
 * 有限予算・権限・未来制約、標準選択、適応記憶。
 * 未移植の内部作用・指示・最終検証・再開はMD_UNSUPPORTED。成功を捏造しない。
 * 戻り (HDS実行結果, 作用経験列, 経路経験列)。経過時間計装は未実装で0。 */
typedef bool (*MdStopCall)(void *context);
MdStatus md_run_cycle(const MdValue *initial,const MdNativeAction *base,size_t base_count,
 const MdNativeSupplier *suppliers,size_t supplier_count,const MdValue *policy,const MdValue *future_constraints,
 const MdValue *local_experiences,const MdValue *path_experiences,size_t experience_capacity,size_t max_actions,
 MdStopCall stop,void *stop_context,MdOwnedValue *out);
MdStatus md_function_opportunity(const MdValue *state,const MdValue *spec,const MdValue *declared,bool predicate,const MdValue *explicit_input,const MdValue *explicit_meaning,MdOwnedValue *out);
#endif
