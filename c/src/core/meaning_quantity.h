#ifndef MD_MEANING_QUANTITY_H
#define MD_MEANING_QUANTITY_H

#include "language.h"
#include "knowledge.h"

#include <stdbool.h>
#include <stddef.h>

/* Collect exact quantities from one UTF-8 passage and bind each to the
   nearest shared language role. Source offsets address that passage. */
bool md_meaning_collect_quantities(MdKnowledge *knowledge, const char *text, size_t bytes,
                                  MdLanguageMeaning *meaning);

/* Shared quantity token boundaries used by conversion and meaning parsing. */
bool md_meaning_source_quantity_start(const char *text, size_t begin, size_t offset);
bool md_meaning_source_quantity_end(MdKnowledge *knowledge, const char *text,
                                    size_t offset, size_t end);
bool md_meaning_measure_unit_character(unsigned char c);
bool md_meaning_metric_operator(const char *text, size_t available);

#endif
