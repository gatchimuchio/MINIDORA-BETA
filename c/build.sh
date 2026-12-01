#!/bin/sh
set -eu

CDPATH='' cd "$(dirname "$0")"
mkdir -p build
# The bundled dictionaries use string blocks above the ISO translation minimum.
"${CC:-cc}" -std=c17 -Wall -Wextra -Wpedantic -Werror -Wno-overlength-strings -O2 -Isrc \
    src/main.c src/session.c src/common/json.c src/common/artifact.c \
    src/input/input.c src/input/document_media.c src/input/document_pdf_win.c src/input/document_ocr_win.c src/input/surface.c src/input/web.c src/input/web_catalog.c src/core/core.c src/core/condition.c src/core/relation.c src/core/journal.c src/core/purpose.c src/core/effect.c src/core/knowledge.c src/core/grounding.c src/core/special_math.c src/core/special_csv.c src/core/special_code.c src/core/special_int.c src/core/special_science.c src/core/special_decision.c src/core/special_graphics.c src/core/graphics_codec.c src/core/special_chart.c src/core/special_wasm.c src/core/document.c src/core/web_receipt.c src/core/web_query.c src/input/web_content.c src/core/chat.c src/core/language.c src/core/lexicon.c src/core/senses.c src/core/composition.c src/output/output.c src/output/speech.c src/input/voice.c \
    -o build/minidora
