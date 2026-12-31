/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_JA_INSTRUCTION_H
#define MD_CHAT_JA_INSTRUCTION_H
/* 日本語の出力制約を独立した所有・量・測定座標へ変換する。
 * 内容の採否は既存HDS、実現と検証は既存OutContractに委ねる。 */
bool ja_instruction_clause(const char *text, OutContract *out);
bool ja_instruction_count(const char **text, size_t *number);
bool ja_instruction_literal(const char *text, OutScope scope, OutContract *out);
#endif
