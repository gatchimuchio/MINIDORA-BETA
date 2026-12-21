/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MINIDORA_CHAT_H
#define MINIDORA_CHAT_H
#include <stdbool.h>
#include <stddef.h>
typedef struct MdChat MdChat;
typedef struct {
    const char *knowledge_path; /* UTF-8 typed TSV (required) */
    const char *vocabulary_path;
    const char *memory_path;    /* NULL = session-only facts */
    bool web_enabled;          /* true = automatic factual retrieval and explicit search over HTTPS */
    const char *search_endpoint; /* optional SearXNG HTTPS /search endpoint */
} MdChatConfig;
typedef struct {
    char *text;
    bool resolved;
    size_t decision_actions;
    size_t web_searches,web_sources,web_failures; /* per-turn observations; no query text */
} MdChatReply;
MdChat *md_chat_open(const MdChatConfig *config);
void md_chat_close(MdChat *chat);
bool md_chat_turn(MdChat *chat,const char *utf8_input,MdChatReply *reply);
void md_chat_reply_free(MdChatReply *reply);
#endif
