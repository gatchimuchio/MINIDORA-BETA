#!/bin/sh
set -eu

CDPATH='' cd "$(dirname "$0")"
mkdir -p build/obj
icu_flags=
icu_libs=
if command -v pkg-config >/dev/null 2>&1 && pkg-config --exists icu-i18n; then
    icu_flags="-DMD_USE_ICU $(pkg-config --cflags icu-i18n)"
    icu_libs=$(pkg-config --libs icu-i18n)
fi
jpeg_flags=
jpeg_libs=
if command -v pkg-config >/dev/null 2>&1 && pkg-config --exists libjpeg; then
    jpeg_flags="-DMD_USE_LIBJPEG $(pkg-config --cflags libjpeg)"
    jpeg_libs=$(pkg-config --libs libjpeg)
fi
web_source=
web_cflags=
web_libs=
if [ "$(uname -s)" = Linux ]; then
    if command -v pkg-config >/dev/null 2>&1 && pkg-config --atleast-version=8.5.0 libcurl; then
        web_cflags=$(pkg-config --cflags libcurl)
        web_libs=$(pkg-config --libs libcurl)
    elif [ -f build/deps/libcurl/include/curl/curl.h ]; then
        web_cflags=-Ibuild/deps/libcurl/include
        web_libs=-l:libcurl.so.4
    fi
    if [ -n "$web_libs" ]; then
        web_source=src/input/web_posix.c
        web_cflags="-DMD_USE_LIBCURL -pthread $web_cflags"
        web_libs="$web_libs -pthread"
    else
        echo 'libcurl development files unavailable: building with offline web receipt replay.' >&2
    fi
fi

common_flags="-std=c17 -Wall -Wextra -Wpedantic -Werror -Wno-overlength-strings -O2 -Isrc -Iinclude $icu_flags $jpeg_flags $web_cflags"
sources="
src/session.c src/common/json.c src/common/artifact.c src/common/choice.c
src/input/input.c src/input/document_media.c src/input/document_pdf_win.c src/input/document_ocr_win.c src/input/surface.c src/input/fiction_request.c src/core/fiction.c src/input/spanish_request.c src/core/spanish.c src/core/notice_time.c src/input/web.c src/input/web_catalog.c src/core/core.c src/core/meaning_quantity.c src/core/condition.c src/core/relation.c src/core/relation_document.c src/core/journal.c src/core/legacy_state.c src/core/purpose.c src/core/effect.c src/core/knowledge.c src/core/grounding.c src/core/special_math.c src/core/special_csv.c src/core/special_json_diff.c src/core/special_code.c src/core/special_int.c src/core/special_science.c src/core/special_decision.c src/core/goal.c src/core/actor_memory.c src/core/special_graphics.c src/core/graphics_codec.c src/core/special_chart.c src/core/special_wasm.c src/core/document.c src/core/web_receipt.c src/core/web_query.c src/core/web_privacy.c src/input/web_content.c src/core/chat.c src/core/language.c src/core/lexicon.c src/core/senses.c src/core/composition.c src/output/output.c src/output/speech.c src/input/voice.c src/input/voice_record.c"
if [ -n "$web_source" ]; then
    sources="$sources $web_source"
fi

for source in $sources; do
    name=${source##*/}
    object="build/obj/${name%.c}.o"
    # The bundled dictionaries use string blocks above the ISO translation minimum.
    "${CC:-cc}" $common_flags -c "$source" -o "$object"
done
"${CC:-cc}" $common_flags -c src/input/http_browser.c -o build/obj/http_browser.o
"${AR:-ar}" rcs build/libminidora.a build/obj/*.o
"${CC:-cc}" $common_flags -c src/main.c -o build/obj/main.o
"${CC:-cc}" build/obj/main.o -Lbuild -lminidora $web_libs $jpeg_libs $icu_libs -lsqlite3 -lm -o build/minidora
