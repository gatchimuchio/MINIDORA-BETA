/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_SCENE_H
#define MD_CHAT_SCENE_H
/* Narrative scene planner: participant roles, topic, event, dialogue
 * and scene closure form independent coordinates. */
bool scene_text(const Knowledge *k,const char *input,bool *handled,bool *unsupported,Evidence *e);
#endif
