/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_REVISION_H
#define MD_CHAT_REVISION_H
/* Explicit document revision. Literal edits are scoped to a document and
 * evaluated as one candidate; they never change knowledge or execute text. */
typedef enum {REV_NONE,REV_LITERAL,REV_SHOW,REV_TRANSFORM} RevisionScope;
RevisionScope revision_scope(const char *input,bool *previous);
bool revision_recognize(const char *input);
bool revision_document(const char *input,const char *draft,const char *previous,bool *handled,const char **failure,char **result,const char **source);
#endif
