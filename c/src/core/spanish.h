#ifndef MD_SPANISH_H
#define MD_SPANISH_H
#include "../internal.h"
bool md_spanish_translate(const char *source, size_t bytes, const char *from, const char *to,
                          const char *style, bool extended, bool strict, bool extended10, char *out, size_t cap,
                          MdWriter *basis);
#endif
