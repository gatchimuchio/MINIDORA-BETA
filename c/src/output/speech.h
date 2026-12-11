#ifndef MD_SPEECH_H
#define MD_SPEECH_H

#include "minidora.h"

/* Match the retained text envelope before calling a platform voice. */
bool md_speech_text_supported(const char *text);

#endif
