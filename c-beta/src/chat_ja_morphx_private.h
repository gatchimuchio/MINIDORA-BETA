/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_JA_MORPHX_PRIVATE_H
#define MD_CHAT_JA_MORPHX_PRIVATE_H
#include "chat_ja_read_private.h"

/* 日本語の活用・態・格を保持する。原文にない関与者は補完しない。 */
#define MX_FORM_MAX 192u
#define MX_MORPH_MAX 24u
#define MX_ROLE_MAX 12u
#define MX_VISIT_MAX 8192u
#define MX_SOURCE_MAX 512u

typedef enum { MX_GU, MX_GKU, MX_GGU, MX_GSU, MX_GTU, MX_GNU, MX_GBU, MX_GMU, MX_GRU,
    MX_ICHIDAN, MX_SURU, MX_KURU, MX_IKU } MxClass;
enum { MX_TRANS=1u, MX_INTRANS=2u, MX_TO=4u, MX_FROM=8u, MX_GIVE=16u, MX_RECEIVE=32u,
    MX_STATIC=64u, MX_PATH=128u, MX_COMITATIVE=256u, MX_NO_PASSIVE=512u };
typedef struct {const char *lemma; MxClass cls; unsigned frame; const char *canonical;} MxLex;
typedef enum { MX_ACTIVE,MX_PASSIVE,MX_CAUSATIVE,MX_CAUSATIVE_PASSIVE,MX_POTENTIAL } MxVoice;
typedef enum { MX_BARE,MX_ONGOING,MX_FINISHED,MX_PREPARED,MX_RESULTATIVE,MX_TRY,
    MX_CONTINUE,MX_START,MX_END,MX_DIRECTION_OUT,MX_DIRECTION_IN,MX_ABILITY,
    MX_BENEFIT_GIVE,MX_BENEFIT_RECEIVE,MX_BENEFIT_KURU } MxAspect;
typedef enum { MX_ASSERT,MX_IF,MX_WILL,MX_REQUEST,MX_DESIRE,MX_OBLIGATION,MX_PERMISSION } MxMood;
typedef struct {
    const MxLex *lex; MxVoice voice; MxAspect aspect; MxMood mood; EvTense tense;
    bool negative,ambiguous_rareru,explicit_ability;
} MxMorph;
typedef struct {MxMorph v[MX_MORPH_MAX];size_t n;bool limited;} MxMorphs;
typedef enum { MX_ACTOR,MX_THEME,MX_CAUSER,MX_RECIPIENT,MX_ORIGIN,MX_DESTINATION,
    MX_LOCATION,MX_TOOL,MX_TIME,MX_MANNER,MX_COMPANION,MX_BENEFICIARY } MxRole;
enum { MX_NO_ASK=-2,MX_POLAR=-1,MX_GAP_WHO=-3,MX_GAP_WHAT=-4,MX_GAP_WHERE=-5,MX_GAP_RELATIVE=-6 };
typedef struct {MxMorph m; JaReadSpan role[MX_ROLE_MAX],proof,verb; int ask;bool cleft,relative;} MxFrame;
typedef enum { MX_NOM,MX_TOP,MX_ACC,MX_DAT,MX_AGENT,MX_FROM_CASE,MX_TO_CASE,
    MX_DE,MX_WITH,MX_TOOL_CASE,MX_BARE_TIME,MX_BARE_MANNER,MX_CASE_COUNT } MxCase;
typedef struct {JaReadSpan role[MX_CASE_COUNT];bool cleft; int missing; JaReadSpan gap;} MxSurface;

const MxLex *mx_lexicon(size_t *n);
const char *mx_predicate(const MxMorph*m);
bool mx_conjugate(JaReadSpan text,MxMorphs*out);
bool mx_generate(const MxLex*lex,MxVoice voice,MxAspect aspect,MxMood mood,EvTense tense,bool negative,bool polite,char out[MX_FORM_MAX]);
bool mx_frame_parse(const Knowledge*k,JaReadSpan text,bool query,MxFrame*out);
bool mx_frame_from_surface(const Knowledge*k,const MxSurface*s,const MxMorph*m,bool query,bool polar,MxFrame*out);
bool mx_parse_surface(const Knowledge*,JaReadSpan,bool,bool,int,JaReadSpan,MxFrame*);
bool mx_clean_sentence(JaReadSpan*,bool,bool*);
bool mx_relative_frame(const Knowledge*k,JaReadSpan text,bool query,MxFrame*out);
bool mx_semantic_equal(const MxFrame*a,const MxFrame*b,bool ignore_negative);
bool mx_matching(const MxFrame*q,const MxFrame*f);
bool mx_query_strict(const MxFrame*q);
bool mx_nonactual(const MxMorph*m);
int mx_wh(JaReadSpan s,MxRole r);
bool reading_ja_morphx_status(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool*,bool*);
bool reading_ja_morphx_scope(const Knowledge*,const char*);
#endif
