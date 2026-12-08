#ifndef MD_SENSES_H
#define MD_SENSES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    MD_SEM_PERSON       = 1u << 0,
    MD_SEM_ANIMAL       = 1u << 1,
    MD_SEM_ARTIFACT     = 1u << 2,
    MD_SEM_LOCATION     = 1u << 3,
    MD_SEM_SUBSTANCE    = 1u << 4,
    MD_SEM_ABSTRACT     = 1u << 5,
    MD_SEM_OTHER        = 1u << 6,
    MD_SEM_ORGANIZATION = 1u << 7,
    MD_SEM_FOOD         = 1u << 8,
    MD_SEM_EVENT        = 1u << 9,
    MD_SEM_BODY         = 1u << 10,
    MD_SEM_PLANT        = 1u << 11
};

enum { MD_SENSE_EXACT = 1u << 0 };

enum {
    MD_FINE_CONVEYANCE = 1u << 0,
    MD_FINE_BOARDABLE = 1u << 1,
    MD_FINE_ENTERABLE = 1u << 2,
    MD_FINE_MOUNTABLE = 1u << 3
};

typedef struct {
    uint32_t english_offset;
    uint32_t japanese_offset;
    uint32_t types;
    uint32_t entry;
    uint32_t synset; /* Single WordNet 3.0 noun offset, or zero while alternatives remain. */
    uint16_t sense;
    uint16_t flags;
} MdSense;

typedef struct {
    const MdSense *items;
    size_t count;
    uint32_t incomplete_types; /* Classes of withheld alternatives. OTHER means unclassified. */
    bool incomplete;
    uint16_t english_heading; /* Frozen English index position plus one, or zero. */
} MdSenseSet;

/* Returned readings and strings are shared immutable data with static lifetime. */
MdSenseSet md_senses_lookup(bool english, const char *text, size_t bytes);
/* Return the label in the selected language for a row from md_senses_lookup. */
const char *md_senses_label(const MdSense *reading, bool english);
const char *md_senses_version(void);
/* Return the immutable public noun heading, excluding known person and
   organization readings. No user text is retained or returned. */
const char *md_senses_common_heading(bool english,const char *text,size_t bytes);

/* The reading must come from md_senses_lookup. Returns the full backed type
   set, or zero when the row cannot independently prove an argument role. */
uint32_t md_senses_role_types(const MdSense *reading);
const char *md_senses_role_version(void);

/* The reading must come from md_senses_lookup. A reviewed Japanese WordNet
   link corroborates this row's existing synset and Japanese spelling. */
bool md_senses_aligned(const MdSense *reading);
/* An aligned row proves its complete type set only through explicit
   WordNet ancestry. Returns zero when the type evidence is unavailable. */
uint32_t md_senses_alignment_role_types(const MdSense *reading);
const char *md_senses_alignment_version(void);

/* Supported and excluded masks are disjoint. An unset bit in both is unknown.
   The reading must come from md_senses_lookup. A synset must use WordNet 3.0
   noun offsets, and the caller must establish its identity independently. */
uint32_t md_senses_fine_roles(const MdSense *reading, uint32_t *excluded);
uint32_t md_senses_synset_fine_roles(uint32_t synset, uint32_t *excluded);
const char *md_senses_fine_version(void);

/* Return the p7 classes and entry complement evidence from p8. Bits absent
   from both masks are unknown. The same identity requirements apply. */
uint32_t md_senses_entry_roles(const MdSense *reading, uint32_t *excluded);
/* Resolve additional entry roles within the supplied allowed roles when
   every remaining alternative has that evidence. Exclusions stay universal. */
uint32_t md_senses_entry_roles_for(const MdSense *reading, uint32_t allowed, uint32_t *excluded);
/* Return a reviewed concept for a grouped row only when it is the sole
   supported alternative in the supplied frame. The row stays immutable. */
uint32_t md_senses_entry_concept_for(const MdSense *reading, uint32_t allowed);
uint32_t md_senses_synset_entry_roles(uint32_t synset, uint32_t *excluded);
const char *md_senses_entry_version(void);

/* Choose an existing target label whose complete concept set equals the
   source's under the same coarse role. Use only the label and matched_types
   from the result. This does not establish the identity of a referent. */
const MdSense *md_senses_equivalent_label(MdSenseSet source, bool english, uint32_t allowed_types,
                                         bool strict_role_proof, uint32_t *matched_types);
const char *md_senses_equivalence_version(void);

/* Independently attested WordNet ancestry for a verified noun synset.
   Zero provides no classification, including for an unknown synset. */
uint32_t md_senses_synset_role_types(uint32_t synset);
uint32_t md_senses_reading_taxonomy(const MdSense *reading);
uint32_t md_senses_reconcile_role_types(uint32_t coarse, uint32_t taxonomy);
bool md_senses_role_needs_taxonomy(uint32_t coarse, uint32_t allowed);
const char *md_senses_taxonomy_version(void);

/* Look up a documented English noun form or its reverse. Returns the
   number of distinct attested alternatives. A unique result points to
   immutable data. A surface equal to its base does not establish number. */
size_t md_senses_english_bases(const char *surface, size_t bytes, const char **base);
size_t md_senses_english_plurals(const char *base, size_t bytes, const char **surface);
const char *md_senses_morphology_version(void);

#endif
