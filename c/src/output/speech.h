#ifndef MD_SPEECH_H
#define MD_SPEECH_H

#include "minidora.h"

/* Match the retained text envelope before calling a platform voice. */
bool md_speech_text_supported(const char *text);

/* Render a confirmed answer to little-endian 48 kHz PCM RIFF in memory.
   The caller owns wave on success. No sound device or file is opened. */
MdStatus md_speech_wave(const char *text, bool english, unsigned char **wave,
                        size_t *length, char voice_id[256]);

#endif
