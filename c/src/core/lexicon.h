#ifndef MD_LEXICON_H
#define MD_LEXICON_H

#include <stddef.h>
#include <stdint.h>

typedef enum {
    MD_LEXICON_ENGLISH, MD_LEXICON_JAPANESE
} MdLexiconLanguage;

typedef enum { MD_LEXICON_NOUN } MdLexiconPos;

typedef enum {
    MD_LEXICON_MATCH, MD_LEXICON_UNKNOWN, MD_LEXICON_AMBIGUOUS,
    MD_LEXICON_UNSUPPORTED
} MdLexiconStatus;

typedef struct {
    const char *english, *japanese;
    uint32_t entry;
    uint16_t sense;
} MdLexiconMatch;

/* A match is a noun sense in this immutable JMdict projection. Its straight
   spelling, reading and gloss do not resolve discourse roles or authorize
   any operation. String pointers remain valid for the process lifetime. */
MdLexiconStatus md_lexicon_lookup(MdLexiconLanguage language, MdLexiconPos pos,
                                 const char *source, size_t bytes, MdLexiconMatch *out);
const char *md_lexicon_version(void);

#endif
