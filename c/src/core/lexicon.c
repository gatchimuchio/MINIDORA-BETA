#include "lexicon.h"

#include <string.h>

typedef struct { uint32_t key, target; } MdLexiconIndex;
typedef struct { uint32_t en, ja, sense_key; } MdLexiconSense;

/* Data is generated from the pinned EDRDG distribution in data/language.
   It lives in read-only program pages and requires no runtime file loading. */
#include "../../data/language/lexicon.inc"

static const char *lexeme(uint32_t offset) {
    return md_lexicon_strings[offset / MD_LEXICON_BLOCK] + offset % MD_LEXICON_BLOCK;
}

const char *md_lexicon_version(void) {
    return MD_LEXICON_EDITION;
}

MdLexiconStatus md_lexicon_lookup(MdLexiconLanguage language, MdLexiconPos pos,
                                 const char *source, size_t bytes, MdLexiconMatch *out) {
    if (!out) return MD_LEXICON_UNSUPPORTED;
    *out = (MdLexiconMatch){0};
    if (!source || !bytes || bytes > MD_LEXICON_MAX_KEY || pos != MD_LEXICON_NOUN ||
        (language != MD_LEXICON_ENGLISH && language != MD_LEXICON_JAPANESE))
        return MD_LEXICON_UNSUPPORTED;
    char key[MD_LEXICON_MAX_KEY+1];
    for (size_t i = 0; i < bytes; ++i) {
        unsigned char ch = (unsigned char)source[i];
        if (ch < ' ' || ch == 0x7fu) return MD_LEXICON_UNSUPPORTED;
        if (language == MD_LEXICON_ENGLISH && ch >= 'A' && ch <= 'Z')
            ch = (unsigned char)(ch+('a'-'A'));
        key[i] = (char)ch;
    }
    key[bytes] = '\0';
    const MdLexiconIndex *index = language == MD_LEXICON_ENGLISH ? md_lexicon_en : md_lexicon_ja;
    size_t left = 0, right = language == MD_LEXICON_ENGLISH ?
        sizeof(md_lexicon_en)/sizeof(*md_lexicon_en) : sizeof(md_lexicon_ja)/sizeof(*md_lexicon_ja);
    while (left < right) {
        const size_t middle = left+(right-left)/2;
        const int order = strcmp(key,lexeme(index[middle].key));
        if (order < 0) right = middle;
        else if (order > 0) left = middle+1;
        else {
            const uint32_t target = index[middle].target;
            if (!target) return MD_LEXICON_AMBIGUOUS;
            if (target == UINT32_MAX) return MD_LEXICON_UNSUPPORTED;
            const MdLexiconSense *sense = &md_lexicon_senses[target-1];
            out->english = lexeme(sense->en);
            out->japanese = lexeme(sense->ja);
            out->entry = sense->sense_key >> 8;
            out->sense = (uint16_t)(sense->sense_key & 0xffu);
            return MD_LEXICON_MATCH;
        }
    }
    return MD_LEXICON_UNKNOWN;
}
