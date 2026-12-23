/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_CONTENT_H
#define MD_CHAT_CONTENT_H
/* Shared source-to-content plan. Parsed source values are observations
 * scoped to their owner, not global facts or executable requests. */
#define CONTENT_SOURCES 8
#define CONTENT_TARGETS 16
typedef enum {CONTENT_NONE,CONTENT_COMPARE,CONTENT_ANALYZE,CONTENT_SYNTHESIZE,CONTENT_READ_EACH,CONTENT_READ_COMMON} ContentMode;
typedef enum {CS_INLINE,CS_REFERENCE,CS_DRAFT,CS_PREVIOUS,CS_NAMED,CS_TASK,CS_PASSAGE_ANSWERS,CS_REFERENCE_ANSWERS,CS_NAMED_REFERENCE,CS_NAMED_REFERENCE_ANSWERS} ContentOwner;
typedef struct {ContentOwner owner;char *name;size_t revision;TaskSelection selection;} ContentRef;
typedef struct {
    ContentMode mode;ContentRef sources[CONTENT_SOURCES];size_t count;
    char *targets[CONTENT_TARGETS];size_t target_count;
    char *control,*genre;const char *literal;
    bool handled,valid,english,document;
    RequestLayout layout;
    const OutContract *format; /* optional joint composition constraint */
} ContentRequest;
typedef struct {
    const char *label,*text;
    const ContentMaterial *material;
    const ResultSet *result; /* authoritative only within its original scope */
} ContentSource;
typedef struct {
    char *text,*provenance,*base; /* base only for a compact verified realization */
    ContentMaterial *material;
    size_t units,derived,uninterpreted;
    bool complete,conflict,limited;
} ContentOutput;
/* Parse exactly one explicit named source operand using the same
 * ownership grammar as integrated compositions. Caller owns out->name. */
bool content_named_source(const char *scope,ContentRef *out,bool *recognized,bool *valid);
/* A local multi-source question owns its entire question operand. */
ContentMode content_question_mode(const char *input,const char **scope,const char **end,const char **question);
bool content_request(const char *input,ContentRequest *p);
void content_request_free(ContentRequest *p);
bool content_compose(const Knowledge *k,const ContentRequest *request,const ContentSource *sources,size_t count,ContentOutput *out);
const WriterState *content_material_writer(const ContentMaterial *m);
bool content_material_set_writer(ContentMaterial **m,const WriterState *writer);
const AuthorPlan *content_material_author(const ContentMaterial *m);
const FormSnapshot *content_material_form(const ContentMaterial *m);
bool content_material_set_form(ContentMaterial **m,const FormSnapshot *form);
bool content_material_from_author(const AuthorPlan *p,ContentMaterial **m);
void content_material_free(ContentMaterial *m);
bool content_material_clone(const ContentMaterial *m,ContentMaterial **copy);
void content_output_free(ContentOutput *out);
#endif
