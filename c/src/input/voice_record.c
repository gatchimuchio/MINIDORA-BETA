#include "voice_record.h"
#include "voice.h"

#include <stdint.h>
#include <stdlib.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>

static void store_u16(unsigned char *target, unsigned value)
{
    target[0] = (unsigned char)value;
    target[1] = (unsigned char)(value >> 8);
}

static void store_u32(unsigned char *target, uint32_t value)
{
    target[0] = (unsigned char)value;
    target[1] = (unsigned char)(value >> 8);
    target[2] = (unsigned char)(value >> 16);
    target[3] = (unsigned char)(value >> 24);
}

MdStatus md_voice_record_wav(unsigned seconds, unsigned char **wave, size_t *bytes)
{
    if (!wave || !bytes) return MD_ERROR;
    *wave = NULL;
    *bytes = 0;
    if (seconds < 1u || seconds > 10u) return MD_REJECTED;

    size_t sample_bytes = (size_t)seconds * 32000u;
    if (sample_bytes > MD_ASR_WAVE_LIMIT - 44u) return MD_REJECTED;
    unsigned char *recording = malloc(44u + sample_bytes);
    if (!recording) return MD_ERROR;

    HANDLE completed = CreateEventW(NULL, FALSE, FALSE, NULL);
    HWAVEIN input = NULL;
    WAVEHDR buffer = {0};
    bool prepared = false;
    bool queued = false;
    bool started = false;
    MdStatus status = MD_ERROR;
    if (!completed) goto finish;

    WAVEFORMATEX format = {0};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 1u;
    format.nSamplesPerSec = 16000u;
    format.wBitsPerSample = 16u;
    format.nBlockAlign = 2u;
    format.nAvgBytesPerSec = 32000u;
    if (waveInOpen(&input, WAVE_MAPPER, &format, (DWORD_PTR)completed, 0,
                   CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        status = MD_REJECTED;
        goto finish;
    }

    buffer.lpData = (LPSTR)(recording + 44u);
    buffer.dwBufferLength = (DWORD)sample_bytes;
    if (waveInPrepareHeader(input, &buffer, sizeof buffer) != MMSYSERR_NOERROR) goto finish;
    prepared = true;
    if (waveInAddBuffer(input, &buffer, sizeof buffer) != MMSYSERR_NOERROR) goto finish;
    queued = true;
    if (waveInStart(input) != MMSYSERR_NOERROR) goto finish;
    started = true;
    if (WaitForSingleObject(completed, seconds * 1000u + 5000u) != WAIT_OBJECT_0 ||
        !(buffer.dwFlags & WHDR_DONE) || buffer.dwBytesRecorded != (DWORD)sample_bytes) {
        status = MD_REJECTED;
        goto finish;
    }
    queued = false;
    started = false;
    status = MD_OK;

finish:
    if (input) {
        if (started) (void)waveInStop(input);
        if (queued) (void)waveInReset(input);
        if (prepared && waveInUnprepareHeader(input, &buffer, sizeof buffer) != MMSYSERR_NOERROR)
            status = MD_ERROR;
        if (waveInClose(input) != MMSYSERR_NOERROR) status = MD_ERROR;
    }
    if (completed) CloseHandle(completed);
    if (status != MD_OK) {
        free(recording);
        return status;
    }

    recording[0] = 'R'; recording[1] = 'I'; recording[2] = 'F'; recording[3] = 'F';
    store_u32(recording + 4u, (uint32_t)(36u + sample_bytes));
    recording[8] = 'W'; recording[9] = 'A'; recording[10] = 'V'; recording[11] = 'E';
    recording[12] = 'f'; recording[13] = 'm'; recording[14] = 't'; recording[15] = ' ';
    store_u32(recording + 16u, 16u);
    store_u16(recording + 20u, WAVE_FORMAT_PCM);
    store_u16(recording + 22u, 1u);
    store_u32(recording + 24u, 16000u);
    store_u32(recording + 28u, 32000u);
    store_u16(recording + 32u, 2u);
    store_u16(recording + 34u, 16u);
    recording[36] = 'd'; recording[37] = 'a'; recording[38] = 't'; recording[39] = 'a';
    store_u32(recording + 40u, (uint32_t)sample_bytes);
    *wave = recording;
    *bytes = 44u + sample_bytes;
    return MD_OK;
}

#else

MdStatus md_voice_record_wav(unsigned seconds, unsigned char **wave, size_t *bytes)
{
    (void)seconds;
    if (!wave || !bytes) return MD_ERROR;
    *wave = NULL;
    *bytes = 0;
    return MD_REJECTED;
}

#endif
