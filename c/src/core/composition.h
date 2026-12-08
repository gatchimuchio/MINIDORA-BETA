#ifndef MD_COMPOSITION_H
#define MD_COMPOSITION_H

#include "language.h"

#define MD_COMPOSITION_CAP 2048

typedef enum {
    MD_COMPOSE_EMAIL, MD_COMPOSE_NOTE, MD_COMPOSE_NOTICE
} MdCompositionFormat;

typedef enum {
    MD_COMPOSE_COMPLETE, MD_COMPOSE_NEEDS_CONTENT, MD_COMPOSE_LIMIT, MD_COMPOSE_INVALID,
    MD_COMPOSE_CONSTRAINT, MD_COMPOSE_UNSUPPORTED_CONTENT
} MdCompositionStatus;

typedef struct {
    bool english, polite, concise, friendly, preview;
    MdCompositionFormat format;
    const char *audience, *purpose, *deadline, *deadline_kind, *action, *message;
    size_t sentences;
    bool analyze_message;
    const MdLanguageOptions *grammar;
} MdCompositionInput;

/* These fields come from explicit user input or a resolved reply. An action
   is the literal wording of a recipient request. A message is a proposition
   to communicate. The supplied deadline has its own field in the document. */
MdCompositionStatus md_composition_render(const MdCompositionInput *input,
                                           char out[MD_COMPOSITION_CAP]);

#endif
