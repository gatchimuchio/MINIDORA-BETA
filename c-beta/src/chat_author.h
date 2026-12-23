/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_AUTHOR_H
#define MD_CHAT_AUTHOR_H
/* A communicative artifact is a speaker's ordered set of intended acts.
 * It is not a factual source, external message submission, or a genre-specific
 * fact database. The same meaning can be rendered in multiple registers. */
typedef enum {
    AU_REQUEST,AU_REQUEST_NOUN,AU_INFORM,AU_THANK,AU_APOLOGIZE,
    AU_INVITE,AU_CONFIRM,AU_REMIND,AU_CONGRATULATE,AU_OFFER,AU_PROPOSE,
    AU_DECLINE,AU_ACCEPT
} AuthorKind;
typedef enum {AU_MESSAGE,AU_EMAIL,AU_NOTICE,AU_SPEECH} AuthorGenre;
typedef enum {AU_NEUTRAL,AU_FORMAL,AU_FRIENDLY,AU_BRIEF} AuthorTone;
#define AUTHOR_ACTS 24
typedef struct {
    AuthorKind kind;
    char *content; /* opaque, exact scoped action/proposition/object */
    char *reason;  /* explicitly supplied causal complement */
    bool negative; /* explicitly excluded recipient action */
    bool proposition; /* reminder / proposal: proposition vs action */
} AuthorAct;
typedef struct AuthorPlan {
    AuthorAct acts[AUTHOR_ACTS];
    char *recipient,*subject;
    size_t count;
    AuthorGenre genre;
    AuthorTone tone;
    OutContract format;
    bool english,handled,valid,editing,brief;
} AuthorPlan;
void author_free(AuthorPlan *p);
bool author_clone(const AuthorPlan *p,AuthorPlan *out);
bool author_parse(const char *input,AuthorPlan *p);
bool author_edit(const char *input,const AuthorPlan *prior,AuthorPlan *p);
bool author_render(const AuthorPlan *p,char **candidate,char **proof);
bool author_satisfy(const AuthorPlan *p,char **candidate,char **proof,char **observation,bool *fulfilled,char **base);
#endif
