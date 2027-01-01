/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_U_DISCOURSE_H
#define MD_CHAT_U_DISCOURSE_H
#include "chat_internal.h"
/* 言語別表層から談話座標へ射影する。判断コアの採否・記憶を変更しない。
 * recognized: 完全な多文根拠候補、または実証された競合が成立した。
 * conflict: 異なる根拠値が成立。候補は返さない。 */
bool reading_u_discourse_status(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool*,bool*);
/* Conditional scope is distinct from proved evidence. An owned but empty
 * result must not be replaced by a literal participant extraction. */
bool reading_u_condition_status(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool*,bool*);
bool reading_u_named_graph_status(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool*,bool*);
#endif
