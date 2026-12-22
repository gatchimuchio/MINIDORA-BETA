/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_CONCEPT_H
#define MD_CHAT_CONCEPT_H
/* Shared concept layer. A typed coordinate contains subject, state,
 * temporal frame and polarity; unknown words retain their own identity.
 * Local explicit names are derived from active conversation records. */
#define CONCEPT_PROVENANCE 16
typedef struct {
    char *subject,*predicate,*object,*time;
    const char *sources[CONCEPT_PROVENANCE];size_t source_count;
    bool negative,english,structured,ambiguous;
} Concept;
void concept_free(Concept *c);
/* Extract only explicitly declared naming equivalence, not taxonomic
 * membership or a claim that two objects happen to share a property. */
bool concept_definition(const char *text,bool en,char **name,char **referent);
bool concept_parse(const Knowledge *k,const MeaningGraph *g,const char *text,bool en,Concept *out);
char *concept_key(const Concept *c);
bool concept_equal(const Concept *a,const Concept *b);
/* Relatedness is for topic selection only, never an entailment test. */
size_t concept_overlap(const Knowledge *k,const char *a,const char *b);
#endif
