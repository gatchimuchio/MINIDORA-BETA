/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_WRITEPLAN_H
#define MD_CHAT_WRITEPLAN_H
#define WRITE_AXES 8
#define WRITE_SUBJECTS 4
typedef enum {WP_NONE,WP_EXPOSITION,WP_POEM,WP_DIALOGUE,WP_PLAN,WP_PROSE} WriteKind;
typedef struct {
    WriteKind kind;
    char *topic,*audience;
    char *others[WRITE_SUBJECTS-1];size_t other_count;
    char *axes[WRITE_AXES];
    size_t count;
    size_t prose_units;int prose_unit;bool prose_count_explicit;
    unsigned prose_locale; /* 0 existing JP/EN; 1 FR 2 ES 3 IT 4 PT 5 RU 6 ZH 7 HI */
    bool handled,valid,english,document,session_scope,automatic,auto_axes,brief;
} WritePlan;
/* Original example/prose construction: content is intentionally
 * invented; no candidate becomes a factual proposition. */
bool prose_parse(const char *input,WritePlan *p);
bool prose_generate(const Knowledge *k,const WritePlan *p,const OutContract *format,ChatBuf *out,ChatBuf *proof,bool *complete);
bool writeplan_parse(const char *input,WritePlan *p);
void writeplan_free(WritePlan *p);
bool writeplan_clone(const WritePlan *p,WritePlan *out);
const char *writeplan_subject(const WritePlan *p,size_t i);
/* The adopted task is an immutable semantic plan plus its original
 * evidence coordinates. Its lifecycle follows the answer/draft owner. */
typedef struct {char *subject,*relation,*selected,*origin;Evidence evidence;bool external,session;} WriteCoordinate;
typedef struct {WritePlan plan;WriteCoordinate coords[WRITE_AXES];size_t n,scene_units;bool visible_origins;} WriterState;
void writer_state_free(WriterState *s);
bool writer_state_clone(const WriterState *s,WriterState **out);
bool writer_coordinate_set(WriteCoordinate *c,const char *subject,const char *relation,const Evidence *e,const char *selected,const char *origin,bool external,bool session);
typedef enum { WF_NONE,WF_NEW_SUBJECT,WF_ADD_AXES,WF_REMOVE_AXES,WF_REPLACE_AXIS,WF_AUDIENCE } WriteFollowKind;
typedef struct {WriteFollowKind kind;bool draft,valid,english;char *operand,*replacement;} WriteFollow;
bool writefollow_parse(const char *input,WriteFollow *f);
void writefollow_free(WriteFollow *f);
bool writefollow_apply(const Knowledge *k,const WriteFollow *f,const WritePlan *old,WritePlan *p);
/* The relation name is normalized, but the original requested axis survives. */
const char *writeplan_relation(const Knowledge *k,const char *axis);
/* Select a bounded ordered subset of observed properties when the user
 * delegates which facets to cover. Never invent a property value. */
bool writeplan_auto_axes(const Knowledge *k,WritePlan *p);
const char *writeplan_subject_key(const Knowledge *k,const char *topic);
/* Immutable adopted meaning coordinates. The caller owns values and
 * provenance and has already selected them through HDS. A surface
 * construction must cover every coordinate, even in compact layouts. */
typedef struct {const char *subject,*axis,*relation,*value,*origin;bool external,session;} WriteFact;
bool writeplan_fact_surface(const WritePlan *p,const WriteFact *facts,size_t n,const OutContract *format,bool visible_origin,char **base,bool *fulfilled,ChatBuf *proof);
size_t writeplan_creative_count(const OutContract *format,size_t minimum);
bool writeplan_generate(const Knowledge *k,const WritePlan *p,const OutContract *format,size_t minimum,ChatBuf *out,ChatBuf *proof,bool *complete);
#endif
