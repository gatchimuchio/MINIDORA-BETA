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

typedef struct {
    uint32_t key;
    uint32_t value;
} MdEntryRecord;

#include "../../data/language/senses.inc"
#include "../../data/language/senses-roles.inc"
#include "../../data/language/senses-morphology.inc"
#include "../../data/language/senses-alignment.inc"
#include "../../data/language/senses-fine-roles.inc"
#include "../../data/language/senses-entry-roles.inc"
#include "../../data/language/senses-equivalence.inc"
#include "../../data/language/senses-taxonomy.inc"

#define ELEMENTS(array) (sizeof(array) / sizeof((array)[0]))

_Static_assert(ELEMENTS(md_sense_role_proof) == (ELEMENTS(md_sense_rows) + 31u) / 32u,
               "role proof must match the frozen sense row layout");
_Static_assert(ELEMENTS(md_sense_alignment) == (ELEMENTS(md_sense_rows) + 31u) / 32u,
               "reviewed alignment must match the frozen sense row layout");
_Static_assert(ELEMENTS(md_sense_alignment_role_proof) == ELEMENTS(md_sense_alignment),
               "reviewed role proof must match the frozen sense row layout");
_Static_assert(ELEMENTS(md_sense_equivalence_grounded) == ELEMENTS(md_sense_alignment),
               "equivalence evidence must match the frozen sense row layout");
_Static_assert(ELEMENTS(md_sense_en) <= UINT16_MAX, "English heading index must fit MdSenseSet");
_Static_assert(ELEMENTS(md_fine_synsets) == MD_SENSE_TAXONOMY_KEYS,
               "noun taxonomy must match the frozen synset key layout");
_Static_assert(ELEMENTS(md_sense_rows) == MD_SENSE_TAXONOMY_ROWS,
               "grouped noun taxonomy must match the frozen sense row layout");

static const char *lexeme(uint32_t offset) {
    return md_sense_text[offset / MD_SENSE_BLOCK] + offset % MD_SENSE_BLOCK;
}

const char *md_senses_label(const MdSense *reading, bool english) {
    return lexeme(english ? reading->english_offset : reading->japanese_offset);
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

static size_t fine_position(const uint32_t *index, size_t count, uint32_t key, unsigned shift) {
    size_t first = 0, end = count;
    while (first < end) {
        const size_t middle = first + (end - first) / 2;
        const uint32_t current = index[middle] >> shift;
        if (key < current) end = middle;
        else if (key > current) first = middle + 1;
        else return middle;
    }
    return count;
}

static uint32_t fine_lookup(const uint32_t *index, size_t count, uint32_t key, unsigned shift) {
    const size_t position = fine_position(index,count,key,shift);
    return position < count ? index[position] : 0u;
}

uint32_t md_senses_synset_role_types(uint32_t synset) {
    const size_t count = ELEMENTS(md_fine_synsets);
    const size_t position = fine_position(md_fine_synsets,count,synset,2u);
    if (position == count) return 0u;
    size_t first = 0, end = ELEMENTS(md_taxonomy_runs);
    while (first < end) {
        const size_t middle = first + (end - first) / 2u;
        if ((md_taxonomy_runs[middle] >> 12u) <= position) first = middle + 1u;
        else end = middle;
    }
    return first ? md_taxonomy_runs[first - 1u] & 0xfffu : 0u;
}

uint32_t md_senses_reading_taxonomy(const MdSense *reading) {
    if (reading->synset) return md_senses_synset_role_types(reading->synset);
    const uint32_t row = (uint32_t)(reading - md_sense_rows);
    return fine_lookup(md_taxonomy_grouped,ELEMENTS(md_taxonomy_grouped),row,12u) & 0xfffu;
}

uint32_t md_senses_reconcile_role_types(uint32_t coarse, uint32_t taxonomy) {
    const uint32_t agreed = coarse & taxonomy;
    if (agreed) return agreed;
    return taxonomy ? taxonomy : coarse;
}

bool md_senses_role_needs_taxonomy(uint32_t coarse, uint32_t allowed) {
    /* The lexical filing for animals also covers body parts. The filing
       alone cannot fill a role that accepts just one side of that distinction. */
    const uint32_t undecided = MD_SEM_ANIMAL | MD_SEM_BODY;
    const uint32_t required = allowed & undecided;
    return required && required != undecided && (coarse & MD_SEM_ANIMAL) &&
           !(coarse & allowed & ~MD_SEM_ANIMAL);
}

uint32_t md_senses_synset_fine_roles(uint32_t synset, uint32_t *excluded) {
    const uint32_t roles = MD_FINE_CONVEYANCE | MD_FINE_BOARDABLE;
    const uint32_t row = fine_lookup(md_fine_synsets, ELEMENTS(md_fine_synsets), synset, 2u);
    const uint32_t supported = row & roles;
    if (excluded) *excluded = row ? roles & ~supported : 0;
    return supported;
}

uint32_t md_senses_fine_roles(const MdSense *reading, uint32_t *excluded) {
    if (excluded) *excluded = 0;
    if (!reading) return 0;
    if (reading->synset) {
        if ((reading->flags & MD_SENSE_EXACT) || md_senses_aligned(reading))
            return md_senses_synset_fine_roles(reading->synset, excluded);
        return 0;
    }
    const uint32_t roles = MD_FINE_CONVEYANCE | MD_FINE_BOARDABLE;
    const uint32_t at = (uint32_t)(reading - md_sense_rows);
    const uint32_t row = fine_lookup(md_fine_groups, ELEMENTS(md_fine_groups), at, 4u);
    if (excluded) *excluded = (row >> 2u) & roles;
    return row & roles;
}

const char *md_senses_fine_version(void) {
    return MD_SENSE_FINE_EDITION;
}

uint32_t md_senses_synset_entry_roles(uint32_t synset, uint32_t *excluded) {
    const uint32_t entries = MD_FINE_ENTERABLE | MD_FINE_MOUNTABLE;
    uint32_t fine_excluded;
    const uint32_t fine = md_senses_synset_fine_roles(synset, &fine_excluded);
    if (excluded) *excluded = fine_excluded;
    if (!fine && !fine_excluded) return 0;
    const uint32_t row = fine_lookup(md_entry_synsets, ELEMENTS(md_entry_synsets), synset, 4u);
    if (excluded) *excluded |= row ? row & entries : entries;
    return fine | ((row << 2u) & entries);
}

uint32_t md_senses_entry_roles(const MdSense *reading, uint32_t *excluded) {
    if (excluded) *excluded = 0;
    if (!reading) return 0;
    if (reading->synset) {
        if ((reading->flags & MD_SENSE_EXACT) || md_senses_aligned(reading))
            return md_senses_synset_entry_roles(reading->synset, excluded);
        return 0;
    }
    const uint32_t entries = MD_FINE_ENTERABLE | MD_FINE_MOUNTABLE;
    uint32_t fine_excluded;
    const uint32_t fine = md_senses_fine_roles(reading, &fine_excluded);
    const uint32_t at = (uint32_t)(reading - md_sense_rows);
    const uint32_t row = fine_lookup(md_entry_groups, ELEMENTS(md_entry_groups), at, 4u);
    if (excluded) *excluded = fine_excluded | (row & entries);
    return fine | ((row << 2u) & entries);
}

static uint32_t entry_lookup(const MdEntryRecord *records, size_t end, uint32_t key) {
    size_t first = 0;
    while (first < end) {
        const size_t middle = first + (end - first) / 2;
        const MdEntryRecord *row = &records[middle];
        if (key < row->key) end = middle;
        else if (key > row->key) first = middle + 1;
        else return row->value;
    }
    return 0;
}

uint32_t md_senses_entry_roles_for(const MdSense *reading, uint32_t allowed, uint32_t *excluded) {
    const uint32_t entries = MD_FINE_BOARDABLE | MD_FINE_ENTERABLE | MD_FINE_MOUNTABLE;
    const uint32_t choice = (allowed & entries) >> 1u;
    const uint32_t supported = md_senses_entry_roles(reading, excluded);
    if (!choice || !reading || reading->synset) return supported;

    const uint32_t index = (uint32_t)(reading - md_sense_rows);
    const uint32_t options = entry_lookup(md_entry_conditions, ELEMENTS(md_entry_conditions), index);
    return supported | (((options >> ((choice - 1u) * 3u)) << 1u) & entries);
}

uint32_t md_senses_entry_concept_for(const MdSense *reading, uint32_t allowed) {
    const uint32_t entries = MD_FINE_BOARDABLE | MD_FINE_ENTERABLE | MD_FINE_MOUNTABLE;
    const uint32_t choice = (allowed & entries) >> 1u;
    if (!choice || !reading || reading->synset) return 0;

    const uint32_t index = (uint32_t)(reading - md_sense_rows);
    return entry_lookup(md_entry_concepts, ELEMENTS(md_entry_concepts), (index << 3u) | choice);
}

const char *md_senses_entry_version(void) {
    return MD_SENSE_ENTRY_EDITION;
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

static MdSenseSet lookup_heading(bool english,const char *text,size_t bytes,const char **heading) {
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
            if (heading) *heading=lexeme(row->key);
            result.count = row->count;
            result.incomplete_types = row->incomplete_types;
            result.incomplete = row->incomplete_types != 0;
            if (english) result.english_heading = (uint16_t)(middle + 1u);
            break;
        }
    }
    return result;
}

MdSenseSet md_senses_lookup(bool english,const char *text,size_t bytes) {
    return lookup_heading(english,text,bytes,NULL);
}

const char *md_senses_common_heading(bool english,const char *text,size_t bytes) {
    const char *heading=NULL;
    MdSenseSet set=lookup_heading(english,text,bytes,&heading);
    uint32_t types=set.incomplete_types;
    for (size_t i=0;i<set.count;++i) types|=set.items[i].types;
    return (types&(MD_SEM_PERSON|MD_SEM_ORGANIZATION)) ? NULL : heading;
}

typedef struct {
    uint32_t ids[MD_SENSE_SET_MAX_CONCEPTS];
    size_t count;
    uint32_t types;
} MdConceptList;

static bool remember_concept(MdConceptList *list, uint32_t synset, uint32_t types, uint32_t allowed,
                             bool strict) {
    if (strict) {
        uint32_t taxonomy = md_senses_synset_role_types(synset);
        if (!taxonomy && md_senses_role_needs_taxonomy(types,allowed)) return false;
        types = md_senses_reconcile_role_types(types,taxonomy);
    }
    if (allowed && !(types & allowed)) return true;
    size_t at = 0;
    while (at < list->count && list->ids[at] < synset) ++at;
    if (at < list->count && list->ids[at] == synset) return true;
    if (list->count == ELEMENTS(list->ids)) return false;
    memmove(list->ids + at + 1u, list->ids + at, (list->count - at) * sizeof(list->ids[0]));
    list->ids[at] = synset;
    ++list->count;
    list->types |= types;
    return true;
}

static bool gap_relevant(uint32_t missing_types, uint32_t allowed) {
    return missing_types && (!allowed || (missing_types & (allowed | MD_SEM_OTHER)));
}

static bool closed_concepts(MdSenseSet set, uint32_t allowed, bool strict, MdConceptList *list) {
    if (set.incomplete || !set.count) return false;
    if (set.english_heading) {
        const uint32_t key = set.english_heading - 1u;
        const uint32_t gap = fine_lookup(md_sense_english_gaps, ELEMENTS(md_sense_english_gaps), key, 12u);
        if (gap_relevant(gap & UINT32_C(0xfff), allowed)) return false;
    }
    list->count = 0;
    list->types = 0;
    for (size_t i = 0; i < set.count; ++i) {
        const MdSense *reading = &set.items[i];
        const uint32_t at = (uint32_t)(reading - md_sense_rows);
        const bool grounded = (md_sense_equivalence_grounded[at / 32u] >> (at % 32u)) & 1u;
        if (!grounded) return false;
        if (reading->synset && ((reading->flags & MD_SENSE_EXACT) || md_senses_aligned(reading))) {
            if (!remember_concept(list, reading->synset, reading->types, allowed, strict)) return false;
            continue;
        }
        const uint32_t group = reading->synset ? 0u : entry_lookup(
            md_sense_equivalence_groups, ELEMENTS(md_sense_equivalence_groups), at);
        if (!group) {
            if (gap_relevant(reading->types, allowed) ||
                (strict && md_senses_role_needs_taxonomy(reading->types,allowed))) return false;
            continue;
        }
        const uint32_t start = group >> 8u, end = start + (group & UINT32_C(0xff));
        for (uint32_t item = start; item < end; ++item) {
            const uint32_t packed = md_sense_equivalence_members[item];
            const uint32_t types = UINT32_C(1) << (packed & UINT32_C(0xf));
            if (!remember_concept(list, packed >> 4u, types, allowed, strict)) return false;
        }
    }
    return list->count != 0;
}

const MdSense *md_senses_equivalent_label(MdSenseSet source, bool english, uint32_t allowed_types,
                                         bool strict_role_proof, uint32_t *matched_types) {
    if (matched_types) *matched_types = 0;
    MdConceptList meaning;
    if (english != (source.english_heading != 0) ||
        !closed_concepts(source,allowed_types,strict_role_proof,&meaning))
        return NULL;
    for (size_t i = 0; i < source.count; ++i) {
        const MdSense *reading = &source.items[i];
        uint32_t taxonomy = strict_role_proof ? md_senses_reading_taxonomy(reading) : 0u;
        if (allowed_types && !(md_senses_reconcile_role_types(reading->types,taxonomy) & allowed_types)) continue;
        const char *label = md_senses_label(reading, !english);
        const MdSenseSet target = md_senses_lookup(!english, label, strlen(label));
        MdConceptList inverse;
        if (!closed_concepts(target,allowed_types,strict_role_proof,&inverse) || meaning.count != inverse.count ||
            memcmp(meaning.ids, inverse.ids, meaning.count * sizeof(meaning.ids[0])) != 0) continue;
        if (matched_types) *matched_types = meaning.types;
        return reading;
    }
    return NULL;
}

const char *md_senses_equivalence_version(void) {
    return MD_SENSE_EQUIVALENCE_EDITION;
}

const char *md_senses_taxonomy_version(void) {
    return MD_SENSE_TAXONOMY_EDITION;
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
