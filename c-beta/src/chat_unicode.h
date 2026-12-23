/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_UNICODE_H
#define MD_CHAT_UNICODE_H
/* Deterministic Unicode scalar properties and default case mapping.
 * The generated data is not a model and requires no runtime dependency. */
enum {
    UC_LETTER=1,UC_MARK=2,UC_DECIMAL=4,UC_NUMBER=8,
    UC_UPPER=16,UC_LOWER=32,UC_TITLE=64,UC_SPACE=128
};
typedef enum { UC_TO_UPPER,UC_TO_LOWER,UC_TO_FOLD } UcMapping;
uint32_t chat_uc_next(const char **p,const char *end);
unsigned chat_uc_flags(uint32_t cp);
bool chat_uc_needs_word_segmentation(uint32_t cp);
char *chat_uc_map(const char *s,size_t n,UcMapping mapping);
#endif
