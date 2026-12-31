/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_JA_STORY_H
#define MD_CHAT_JA_STORY_H
#include "chat_ja_transform.h"
typedef enum {JS_PROSE,JS_SCRIPT,JS_DIARY,JS_FABLE} JsMode;
typedef enum {JS_NORMAL,JS_FIRST,JS_THIRD} JsVoice;
typedef enum {JS_GOOD,JS_OPEN,JS_BITTER} JsEnd;
typedef enum {JS_TITLE,JS_THEME,JS_HERO,JS_FRIEND,JS_RIVAL,JS_PLACE,JS_TIME,JS_GOAL,JS_OBSTACLE,JS_OBJECT,JS_FIELD_COUNT} JsField;
typedef struct {const char*name,*alias,*landscape,*clue,*turn,*response,*resolution,*memory;} JsGenre;
typedef struct {const JsGenre*g;char *v[JS_FIELD_COUNT];JsMode mode;JsVoice voice;JsEnd end;size_t scenes,variant;bool recognized,valid;const char*source;} JsPlan;
typedef struct {char*text,*proof;bool recognized,complete;} JsAnswer;
const JsGenre*js_genre(const char*);
size_t js_genre_count(void);
const JsGenre*js_genre_at(size_t);
bool js_parse(const char*,JsPlan*);
void js_free(JsPlan*);
bool js_fill(JsPlan*);
bool js_render(const JsPlan*,ChatBuf*);
bool js_scene(const JsPlan*,size_t,ChatBuf*);
bool js_dialogue(const JsPlan*,size_t,ChatBuf*);
bool js_journal(const JsPlan*,size_t,ChatBuf*);
bool ja_story_construct(const char*,JsAnswer*);
void ja_story_free(JsAnswer*);
#endif
