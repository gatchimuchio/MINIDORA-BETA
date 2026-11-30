#include "senses.h"

#include <string.h>

typedef struct {
    uint32_t key;
    uint32_t first;
    uint32_t count;
    uint32_t incomplete_types;
} MdSenseIndex;

typedef struct {
    uint32_t key;
    uint32_t unique_form;
    uint32_t count;
} MdNounFormIndex;

#include "../../data/language/senses.inc"
#include "../../data/language/senses-roles.inc"
#include "../../data/language/senses-morphology.inc"
#include "../../data/language/senses-alignment.inc"

#define ELEMENTS(array) (sizeof(array) / sizeof((array)[0]))

_Static_assert(ELEMENTS(md_sense_role_proof) == (ELEMENTS(md_sense_rows) + 31u) / 32u,
               "role proof must match the frozen sense row layout");
_Static_assert(ELEMENTS(md_sense_alignment) == (ELEMENTS(md_sense_rows) + 31u) / 32u,
               "reviewed alignment must match the frozen sense row layout");
_Static_assert(ELEMENTS(md_sense_alignment_role_proof) == ELEMENTS(md_sense_alignment),
               "reviewed role proof must match the frozen sense row layout");

static const char *lexeme(uint32_t offset) {
    return md_sense_text[offset / MD_SENSE_BLOCK] + offset % MD_SENSE_BLOCK;
}

const char *md_senses_version(void) {
    return MD_SENSE_EDITION;
}

const char *md_senses_role_version(void) {
    return MD_SENSE_ROLE_EDITION;
}

uint32_t md_senses_role_types(const MdSense *reading) {
    if (!reading) return 0;
    if (reading->flags & MD_SENSE_EXACT) return reading->types;

    const size_t i = (size_t)(reading - md_sense_rows);
    return (md_sense_role_proof[i / 32u] >> (i % 32u)) & UINT32_C(1) ? reading->types : 0;
}

bool md_senses_aligned(const MdSense *reading) {
    if (!reading) return false;
    const size_t i = (size_t)(reading - md_sense_rows);
    return ((md_sense_alignment[i / 32u] >> (i % 32u)) & UINT32_C(1)) != 0;
}

uint32_t md_senses_alignment_role_types(const MdSense *reading) {
    if (!reading) return 0;
    const size_t i = (size_t)(reading - md_sense_rows);
    return (md_sense_alignment_role_proof[i / 32u] >> (i % 32u)) & UINT32_C(1) ? reading->types : 0;
}

const char *md_senses_alignment_version(void) {
    return MD_SENSE_ALIGNMENT_EDITION;
}

static bool lookup_key(char key[MD_SENSE_MAX_KEY + 1u], bool english, const char *text, size_t bytes) {
    if (!text || !bytes || bytes > MD_SENSE_MAX_KEY) return false;
    for (size_t i = 0; i < bytes; ++i) {
        unsigned char ch = (unsigned char)text[i];
        if (ch < ' ' || ch == 0x7fu) return false;
        if (english && ch >= 'A' && ch <= 'Z') ch = (unsigned char)(ch + ('a' - 'A'));
        key[i] = (char)ch;
    }
    key[bytes] = '\0';
    return true;
}

MdSenseSet md_senses_lookup(bool english, const char *text, size_t bytes) {
    MdSenseSet result = {0};
    char key[MD_SENSE_MAX_KEY + 1u];
    if (!lookup_key(key, english, text, bytes)) return result;

    const MdSenseIndex *index = english ? md_sense_en : md_sense_ja;
    size_t first = 0;
    size_t end = english ? ELEMENTS(md_sense_en) : ELEMENTS(md_sense_ja);
    while (first < end) {
        const size_t middle = first + (end - first) / 2;
        const MdSenseIndex *row = &index[middle];
        const int order = strcmp(key, lexeme(row->key));
        if (order < 0) end = middle;
        else if (order > 0) first = middle + 1;
        else {
            result.items = row->count ? &md_sense_rows[row->first] : NULL;
            result.count = row->count;
            result.incomplete_types = row->incomplete_types;
            result.incomplete = row->incomplete_types != 0;
            break;
        }
    }
    return result;
}

static const char *noun_form(uint32_t offset) {
    return md_noun_form_text[offset / MD_NOUN_FORM_BLOCK] + offset % MD_NOUN_FORM_BLOCK;
}

static size_t noun_form_lookup(const MdNounFormIndex *index, size_t count,
                               const char *text, size_t bytes, const char **unique) {
    if (unique) *unique = NULL;
    char key[MD_SENSE_MAX_KEY + 1u];
    if (!lookup_key(key, true, text, bytes)) return 0;
    size_t first = 0;
    while (first < count) {
        size_t middle = first + (count - first) / 2;
        const MdNounFormIndex *row = &index[middle];
        int order = strcmp(key, noun_form(row->key));
        if (order < 0) count = middle;
        else if (order > 0) first = middle + 1;
        else {
            if (unique && row->count == 1u) *unique = noun_form(row->unique_form);
            return row->count;
        }
    }
    return 0;
}

size_t md_senses_english_bases(const char *surface, size_t bytes, const char **base) {
    return noun_form_lookup(md_noun_form_analysis, ELEMENTS(md_noun_form_analysis),
                            surface, bytes, base);
}

size_t md_senses_english_plurals(const char *base, size_t bytes, const char **surface) {
    return noun_form_lookup(md_noun_form_generation, ELEMENTS(md_noun_form_generation),
                            base, bytes, surface);
}

const char *md_senses_morphology_version(void) {
    return MD_SENSE_MORPHOLOGY_EDITION;
}
