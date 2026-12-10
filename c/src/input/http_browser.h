#ifndef MD_HTTP_BROWSER_H
#define MD_HTTP_BROWSER_H

#include "../../include/minidora.h"

MdStatus md_http_browser_serve(MdSession *session, unsigned port, const char *locale,
                              const char *actor, const char *conversation,
                              const char *state, const char *knowledge,
                              const char *ocr_assets, const char *asr_assets);
MdStatus md_http_browser_serve_preview(unsigned port, const char *locale, const char *knowledge);

#endif
