/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_JA_GRAMMAR_H
#define MD_CHAT_JA_GRAMMAR_H
#include "chat_ja_morphx_private.h"
#include "chat_ja_quant.h"
typedef struct {char *text,*proof;bool recognized,complete;} JgrAnswer;
typedef enum {JGR_AUTO,JGR_VERB,JGR_ADJ,JGR_NA,JGR_NOUN} JgrKind;
typedef enum {JGR_FINITE,JGR_TE,JGR_STEM,JGR_RENYO,JGR_ATTR,JGR_IMPERATIVE,JGR_PROHIBIT,JGR_MIZEN,JGR_ADVERB,JGR_NOMINAL,JGR_TYPE,JGR_WORDCLASS,JGR_HONOR,JGR_HUMBLE,JGR_HUMBLE_I,JGR_DEFERENCE,JGR_AMBIG_HONOR} JgrSpecial;
typedef struct {JqSpan lemma;JgrKind kind;JgrSpecial special;MxVoice voice;MxAspect aspect;MxMood mood;EvTense tense;bool negative,polite;unsigned seen; } JgrRequest;
bool jgr_parse(const char*,JgrRequest*,bool*);
bool jgr_verb(const JgrRequest*,char[MX_FORM_MAX]);
bool jgr_adjective(const JgrRequest*,char[MX_FORM_MAX]);
bool jgr_honor(const JgrRequest*,char[MX_FORM_MAX]);
bool ja_grammar_construct(const char*,JgrAnswer*);
void ja_grammar_free(JgrAnswer*);
#endif
