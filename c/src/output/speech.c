#include "speech.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

bool md_speech_text_supported(const char *text)
{
    size_t bytes=text ? strlen(text) : 0;
    if (!bytes || bytes>1024u) return false;
    unsigned chars=0;
    for (size_t i=0;i<bytes;++i) if (((unsigned char)text[i]&0xc0u)!=0x80u) ++chars;
    return chars<=300u;
}

#ifdef _WIN32
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <sapi.h>

#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"oleaut32.lib")
#pragma comment(lib,"sapi.lib")
#pragma comment(lib,"uuid.lib")

static void le32(unsigned char *data, uint32_t value)
{
    for (unsigned i=0; i<4; ++i) data[i]=(unsigned char)(value>>(8u*i));
}

/* The stream's format is set explicitly and renegotiation is disabled. */
static MdStatus pack_wave(VARIANT *samples,unsigned char **wave,size_t *length)
{
    LONG lo,hi;
    if (samples->vt != (VT_ARRAY | VT_UI1) || !samples->parray ||
        SafeArrayGetDim(samples->parray)!=1 ||
        FAILED(SafeArrayGetLBound(samples->parray,1,&lo)) ||
        FAILED(SafeArrayGetUBound(samples->parray,1,&hi)) || hi<lo) return MD_ERROR;
    int64_t size=(int64_t)hi-lo+1;
    if (size<=0 || size>2*48000*15 || size%2) return MD_REJECTED;
    unsigned char *pcm=NULL;
    if (FAILED(SafeArrayAccessData(samples->parray,(void **)&pcm))) return MD_ERROR;
    size_t n=(size_t)size;
    unsigned char *out=malloc(n+44u);
    if (out) {
        memcpy(out,"RIFF",4);
        le32(out+4,(uint32_t)n+36u);
        memcpy(out+8,"WAVEfmt \x10\0\0\0\1\0\1\0",16);
        le32(out+24,48000);
        le32(out+28,96000);
        memcpy(out+32,"\2\0\x10\0" "data",8);
        le32(out+40,(uint32_t)n);
        memcpy(out+44,pcm,n);
    }
    if (FAILED(SafeArrayUnaccessData(samples->parray)) || !out) {free(out);return MD_ERROR;}
    *wave=out; *length=n+44u;
    return MD_OK;
}

MdStatus md_speech_wave(const char *text,bool english,unsigned char **wave,size_t *length,
                        char voice_id[256])
{
    if (!wave || !length || !voice_id) return MD_ERROR;
    *wave=NULL; *length=0; voice_id[0]='\0';
    if (!md_speech_text_supported(text)) return MD_REJECTED;
    wchar_t utterance[601];
    if (!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,-1,utterance,601)) return MD_REJECTED;
    HRESULT init=CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);
    if (FAILED(init) && init!=RPC_E_CHANGED_MODE) return MD_ERROR;
    ISpeechVoice *speaker=NULL; ISpeechMemoryStream *stream=NULL;
    ISpeechAudioFormat *format=NULL; ISpeechObjectTokens *tokens=NULL; ISpeechObjectToken *token=NULL;
    BSTR filter=SysAllocString(english ? L"Language=409;Vendor=Microsoft" : L"Language=411;Vendor=Microsoft");
    BSTR utter=SysAllocString(utterance), id=NULL;
    VARIANT data; VariantInit(&data);
    VARIANT_BOOL done=VARIANT_FALSE;
    long sequence=0,count=0;
    MdStatus status=MD_REJECTED;
    if (!filter || !utter ||
        FAILED(CoCreateInstance(&CLSID_SpVoice,NULL,CLSCTX_INPROC_SERVER,&IID_ISpeechVoice,(void **)&speaker)) ||
        FAILED(ISpeechVoice_GetVoices(speaker,filter,NULL,&tokens)) ||
        FAILED(ISpeechObjectTokens_get_Count(tokens,&count)) || count<1 ||
        FAILED(ISpeechObjectTokens_Item(tokens,0,&token)) ||
        FAILED(ISpeechObjectToken_get_Id(token,&id)) || !id ||
        FAILED(ISpeechVoice_putref_Voice(speaker,token)) ||
        FAILED(CoCreateInstance(&CLSID_SpMemoryStream,NULL,CLSCTX_INPROC_SERVER,&IID_ISpeechMemoryStream,(void **)&stream)) ||
        FAILED(ISpeechMemoryStream_get_Format(stream,&format)) ||
        FAILED(ISpeechAudioFormat_put_Type(format,SAFT48kHz16BitMono)) ||
        FAILED(ISpeechMemoryStream_putref_Format(stream,format)) ||
        FAILED(ISpeechVoice_put_AllowAudioOutputFormatChangesOnNextSet(speaker,VARIANT_FALSE)) ||
        FAILED(ISpeechVoice_putref_AudioOutputStream(speaker,(ISpeechBaseStream *)stream))) goto finish;
    const wchar_t *token_name=wcsrchr(id,L'\\');
    token_name=token_name ? token_name+1 : id;
    if (!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,token_name,-1,voice_id,256,NULL,NULL)) goto finish;
    if (FAILED(ISpeechVoice_Speak(speaker,utter,SVSFlagsAsync|SVSFIsNotXML,&sequence))) goto finish;
    if (FAILED(ISpeechVoice_WaitUntilDone(speaker,15000,&done)) || done!=VARIANT_TRUE) {
        ISpeechVoice_Speak(speaker,NULL,SVSFPurgeBeforeSpeak|SVSFlagsAsync,&sequence);
        goto finish;
    }
    if (SUCCEEDED(ISpeechMemoryStream_GetData(stream,&data))) status=pack_wave(&data,wave,length);
finish:
    VariantClear(&data); SysFreeString(id); SysFreeString(utter); SysFreeString(filter);
    if (speaker) ISpeechVoice_Release(speaker);
    if (token) ISpeechObjectToken_Release(token);
    if (tokens) ISpeechObjectTokens_Release(tokens);
    if (format) ISpeechAudioFormat_Release(format);
    if (stream) ISpeechMemoryStream_Release(stream);
    if (SUCCEEDED(init)) CoUninitialize();
    return status;
}
#else
MdStatus md_speech_wave(const char *text,bool english,unsigned char **wave,size_t *length,char voice_id[256])
{
    (void)text; (void)english;
    if (!wave || !length || !voice_id) return MD_ERROR;
    *wave=NULL; *length=0; voice_id[0]='\0';
    return MD_REJECTED;
}
#endif
