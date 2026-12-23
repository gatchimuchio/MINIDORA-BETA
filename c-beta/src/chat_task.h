/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_TASK_H
#define MD_CHAT_TASK_H
/* A user request is an ordered set of actions over explicit owners.
 * Existing capability modules continue to supply observations/candidates.
 * No source text is returned to the instruction parser. */
#define TASK_MAX 24
typedef uint32_t TaskMask;
typedef struct {TaskMask mask;bool all,handled,valid;} TaskSelection;
typedef enum {TASK_DONE,TASK_UNRESOLVED,TASK_BLOCKED,TASK_NOT_APPLICABLE} TaskState;
typedef struct {size_t index;TaskState state;bool active,negative,alternative;} TaskGuard;
typedef struct {char *request;TaskMask requires,optional_requires;TaskGuard guard;bool source_payload;} TaskStep;
/* Parse an exact, explicitly owned step-result selection, never prose. */
bool task_selection(const char *scope,TaskSelection *out);
bool task_selection_mask(const TaskSelection *s,size_t available,TaskMask *out);
typedef struct {TaskStep steps[TASK_MAX];size_t n;bool handled,valid,english,query_group;OutContract aggregate,each;} TaskPlan;
/* Compile the outer speech act without changing its literal operands.
 * A NULL surface means no licensed transformation; no execution here. */
bool request_surface_compile(const Knowledge *k,const char *input,char **surface);
bool task_plan(const char *input,TaskPlan *p);
void task_free(TaskPlan *p);
typedef enum {ART_NONE,ART_REPHRASE,ART_WRITE,ART_SUMMARY,ART_FORMAT} ArtifactOp;
typedef enum {ART_NO_SOURCE,ART_INLINE,ART_PREVIOUS,ART_DRAFT,ART_REFERENCE,ART_TOPIC,ART_TASK,ART_PASSAGE_ANSWERS,ART_REFERENCE_ANSWERS,ART_NAMED_REFERENCE,ART_NAMED_REFERENCE_ANSWERS,ART_NAMED_DRAFT} ArtifactSource;
/* Bit 1: accepted passage answers; bit 2: accepted retained-reference answers. */
unsigned task_answer_sources(const char *scope,bool exact);
typedef struct {
    ArtifactOp op;ArtifactSource owner;RequestLayout layout;
    char *genre,*topic,*control,*source_name;
    size_t source_revision;
    const char *literal,*source_label; /* label borrowed at realization */
    TaskSelection selection;
    bool handled,valid,english;
} ArtifactPlan;
bool artifact_plan(const char *input,ArtifactPlan *p);
void artifact_free(ArtifactPlan *p);
/* Semantic realization: transform only full recognized relations, retain
 * unrecognized source spans as literal. Count verified substitutions. */
typedef struct ContentMaterial ContentMaterial;
bool artifact_realize(const Knowledge *k,const ArtifactPlan *p,const char *source,char **candidate,size_t *changed,size_t *units,const ContentMaterial *source_material,ContentMaterial **material,const OutContract *contract,bool *semantic_complete);
/* The preceding response's accepted coordinates are a separate owner
 * from its visible prose. No generated candidate becomes a world fact. */
#define RESULT_MAX 32
typedef enum { RESULT_FACT,RESULT_CALC,RESULT_SOURCE,RESULT_ANALYSIS,RESULT_SOURCE_ANSWER } ResultKind;
typedef struct {ResultKind kind;char *subject,*relation,*value,*origin;bool supplied;char *document;} ResultItem;
typedef struct {ResultItem items[RESULT_MAX];size_t n;bool complete;} ResultSet;
void result_free(ResultSet *r);
bool result_add(ResultSet *r,ResultKind kind,const char *subject,const char *relation,const char *value,const char *origin,bool supplied);
bool result_add_source_answer(ResultSet *r,const char *question,const char *answer,const char *origin,const char *document);
bool result_material(const ResultSet *r,bool english,char **source);
bool result_copy(ResultSet *dest,const ResultSet *src);
bool result_append_closed(ResultSet *dest,const ResultSet *src);
typedef struct {
    TaskState state;bool available,document;
    char *text;
    ResultSet result;
    ContentMaterial *material;
} TaskRecord;
typedef struct {TaskRecord records[TASK_MAX];size_t n,bytes;} TaskArchive;
void task_archive_free(TaskArchive *a);
bool task_archive_record(TaskArchive *a,TaskState state,const char *text,const ResultSet *result,const ContentMaterial *material,bool document);
bool task_archive_mask(const TaskArchive *a,const TaskSelection *selection,TaskMask *mask);
bool task_archive_material(const TaskArchive *a,const TaskSelection *selection,bool english,char **source,const ContentMaterial **material);
/* Session-owned, explicitly named document objects. Versions are immutable
 * snapshots within a bounded history; no document is a factual memory. */
#define NAMED_DRAFT_MAX 16
#define NAMED_DRAFT_VERSIONS 8
typedef struct {char *name,*versions[NAMED_DRAFT_VERSIONS];ContentMaterial *materials[NAMED_DRAFT_VERSIONS];size_t n,revision;} NamedDraft;
typedef struct {NamedDraft items[NAMED_DRAFT_MAX];size_t n,active;bool active_valid;} NamedDrafts;
typedef enum {ND_NONE,ND_SAVE,ND_SELECT,ND_SHOW,ND_LIST,ND_RESTORE,ND_DELETE} NamedDraftOp;
typedef struct {NamedDraftOp op;char *name;size_t revision;bool english,valid;} NamedDraftRequest;
bool named_draft_parse(const char *input,NamedDraftRequest *r);
void named_draft_request_free(NamedDraftRequest *r);
void named_drafts_free(NamedDrafts *d);
size_t named_draft_find(const NamedDrafts *d,const char *name);
const char *named_draft_version(const NamedDraft *d,size_t revision);
const ContentMaterial *named_draft_material(const NamedDraft *d,size_t revision);
bool named_draft_save(NamedDrafts *d,const char *name,const char *text,const ContentMaterial *material);
bool named_draft_commit(NamedDrafts *d,char **working,ContentMaterial **working_material,const char *text,bool update,ContentMaterial **pending);
void named_draft_delete(NamedDrafts *d,size_t index);
#endif
