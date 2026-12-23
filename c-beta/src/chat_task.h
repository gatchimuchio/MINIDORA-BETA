/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_TASK_H
#define MD_CHAT_TASK_H
/* A user request is an ordered set of actions over explicit owners.
 * Existing capability modules continue to supply observations/candidates.
 * No source text is returned to the instruction parser. */
#define TASK_MAX 24
typedef struct {char *request;bool dependent;} TaskStep;
typedef struct {TaskStep steps[TASK_MAX];size_t n;bool handled,valid,english;} TaskPlan;
bool task_plan(const char *input,TaskPlan *p);
void task_free(TaskPlan *p);
typedef enum {ART_NONE,ART_REPHRASE,ART_WRITE,ART_SUMMARY,ART_FORMAT} ArtifactOp;
typedef enum {ART_NO_SOURCE,ART_INLINE,ART_PREVIOUS,ART_DRAFT,ART_REFERENCE,ART_TOPIC} ArtifactSource;
typedef struct {
    ArtifactOp op;ArtifactSource owner;RequestLayout layout;
    char *genre,*topic,*control;
    const char *literal;
    bool handled,valid,english;
} ArtifactPlan;
bool artifact_plan(const char *input,ArtifactPlan *p);
void artifact_free(ArtifactPlan *p);
/* Semantic realization: transform only full recognized relations, retain
 * unrecognized source spans as literal. Count verified substitutions. */
bool artifact_realize(const Knowledge *k,const ArtifactPlan *p,const char *source,char **candidate,size_t *changed,size_t *units);
/* The preceding response's accepted coordinates are a separate owner
 * from its visible prose. No generated candidate becomes a world fact. */
#define RESULT_MAX 32
typedef enum { RESULT_FACT,RESULT_CALC,RESULT_SOURCE } ResultKind;
typedef struct {ResultKind kind;char *subject,*relation,*value,*origin;bool supplied;} ResultItem;
typedef struct {ResultItem items[RESULT_MAX];size_t n;bool complete;} ResultSet;
void result_free(ResultSet *r);
bool result_add(ResultSet *r,ResultKind kind,const char *subject,const char *relation,const char *value,const char *origin,bool supplied);
bool result_material(const ResultSet *r,bool english,char **source);
#endif
