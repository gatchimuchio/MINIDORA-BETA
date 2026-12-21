/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MINIDORA_STATE_H
#define MINIDORA_STATE_H
#include "値.h"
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
#endif
