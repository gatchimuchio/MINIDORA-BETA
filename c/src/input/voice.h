#ifndef MD_INPUT_VOICE_H
#define MD_INPUT_VOICE_H

#include "minidora.h"

#define MD_ASR_MODEL "julius.dictation-kit.gmm-hmm.1ceb4dec245ef482918ca33c55c71d383dce145e"
#define MD_ASR_MAX_FRAMES 160000u
#define MD_ASR_WAVE_LIMIT (2u * MD_ASR_MAX_FRAMES + 4096u)
#endif
