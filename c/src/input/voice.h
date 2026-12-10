#ifndef MD_INPUT_VOICE_H
#define MD_INPUT_VOICE_H

#include "minidora.h"

#define MD_ASR_MODEL "julius.dictation-kit.gmm-hmm.1ceb4dec245ef482918ca33c55c71d383dce145e"
#define MD_ASR_MAX_FRAMES 160000u
#define MD_ASR_WAVE_LIMIT (2u * MD_ASR_MAX_FRAMES + 4096u)

typedef struct {
    char sha256[65];
    unsigned frames;
} MdVoiceOrigin;

typedef struct {
    MdVoiceOrigin origin;
    char text[1025];
} MdUtterance;

MdStatus md_voice_recognize(const char *assets,const char *wave_path,MdUtterance *utterance);
MdStatus md_voice_recognize_bytes(const char *assets,const void *wave,size_t bytes,MdUtterance *utterance);
MdStatus md_session_submit_voice(MdSession *s,const MdUtterance *utterance,MdResult *result);
MdStatus md_session_submit_voice_keyed(MdSession *s,const MdUtterance *utterance,const char *input_id,
                                       unsigned input_version,size_t expected_turn,MdResult *result);
#endif
