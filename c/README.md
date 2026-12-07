Warning: truncated output (original token count: 16189)
Total output lines: 647

# MINIDORA C17

Development snapshot 0.1.0-dev.C90 (input contract C70.r82). The C17 implementation has its own build, CLI, public C API, and conversation state.

Acceptance of the full set of C70 inherited capabilities remains open.

The C70.O03 handoff index is [C70_C80_HANDOFF.jsonl](docs/C70_C80_HANDOFF.jsonl). It points to the 19 lineage entries whose route names C80; the lineage file remains the sole source of capability details. This index does not mark C80 complete.

The [lineage register](docs/C70_LINEAGE.jsonl) contains 93 historical records across several stages. Its overall C-status totals (4 connected, 86 partially connected, 2 not implemented in C, 1 historical non-success) are not C70 acceptance totals. The recorded routes place 64 records in C70's direct execution scope, one schema-migration record in the C70-to-C80 handoff, and 28 in other stages. Only 45 of the 64 direct records currently carry a C70-specific confirmation reference; the other 19 have no such reference. C70 remains open, and its C50 and C60 prerequisites also remain open.

Specialized registrations obtain historical IDs from one shared many-to-many link table in the C core. These links describe the registered processing path; they do not close unconfirmed or otherwise unresolved lineage records.

Question-based role rewrites parse the replacement in the question language and match unedited participants through the shared nominal-description rules, preserving the original predicate and other roles.

## Windows

Use Visual Studio 2022 Build Tools with MSVC and the Windows SDK. From this directory in PowerShell:

```powershell
.\build.cmd
.\build\minidora.exe --version
'13 * 17' | .\build\minidora.exe
```

Run the executable without arguments for the interactive CLI. Input and JSONL use UTF-8. The bundled source-linked knowledge pack loads from the executable's ../data/knowledge directory; --knowledge DIR selects another pack. Use --lang en for English output and --output jsonl for decision records. Pass --state conversation.jsonl to save and resume a conversation.

## POSIX

Run `sh build.sh` from this directory with a C17 compiler. The executable is `build/minidora`. Linux HTTPS uses libcurl 8.5 or later and the system CA store. Install the development package for the system C compiler before building. Windows uses WinHTTP and the system ICU library. On Linux, the online build also needs ICU development files (`pkg-config icu-i18n`) for Unicode normalization and checking user-declared private values before transmission. Offline sessions can read saved receipts.

## Embedding

The public C17 interface is `include/minidora.h` (`MINIDORA_C_API_VERSION`). Both build entries produce a static library alongside the CLI: `build/minidora.lib` on Windows and `build/libminidora.a` on POSIX. Link an application against that library and call `md_session_open`, `md_session_step`, `md_session_history`, `md_session_cancel`, `md_result_release`, and `md_session_close` to use the same session core as the CLI. A normal session loads the bundled knowledge pack from the host executable's `../data/knowledge` directory; `md_session_open_configured` accepts an explicit pack directory. Input text is UTF-8 and `md_session_step` reads the supplied byte span during the call. Release each `MdResult` with `md_result_release`; its returned strings do not borrow the input buffer. Session-owned binary results remain valid until the session closes. `md_session_cancel` records cancellation through the core for the selected result and its dependent results; it does not interrupt a C call that is already running. `md_state_file_is_sqlite` checks an existing state file's SQLite signature without modifying it.

The local browser listener also accepts text-only `RequestEnvelope` input at `POST /v1/execute` and `POST /v1/execute/stream`, using the configured actor, conversation and locale. `GET /health` identifies the C API. Set `MINIDORA_API_TOKEN` to a 64-character hexadecimal token to let a local API caller use `Authorization: Bearer TOKEN`; otherwise the process generates a token for the bundled browser client. Requests use the default resource budget and empty permissions. Attachments, speech, purpose, per-request path grants and non-default budgets are rejected explicitly. The response uses the versioned C result envelope (`minidora-c/v1`); the stream route emits `minidora-stream/v1` provisional, invalidation and final events, retaining the full C decision wire as `c_wire`. Both routes call the same keyed session operation as the CLI. The listener still binds only to IPv4 loopback and checks the request host. Case-branch and other Rust-specific HTTP response schemas are not part of this C endpoint.

```c
#include <stdio.h>
#include <string.h>
#include "minidora.h"

int main(void) {
    MdSession *session = md_session_open("example-user", "example-case", "ja");
    if (!session) return 1;
    const char *input = "13 * 17";
    MdResult result = {0};
    MdStatus status = md_session_step(session, input, strlen(input), false, &result);
    if (result.text) fputs(result.text, stdout);
    md_result_release(&result);
    md_session_close(session);
    return status == MD_ERROR;
}
```

Build the CLI and library first. For MSVC, compile the embedding program with `/std:c17 /MT /Iinclude` and link `build\minidora.lib`. On POSIX, use `-std=c17 -Iinclude` and link `build/libminidora.a` with the same optional system libraries enabled for the CLI build. `MdStatus` reports the API call outcome; inspect the returned wire/state fields for the core's specific decision or hold reason.

The public C API and local text request endpoint are connected to the same session core. The endpoint accepts the text-only subset documented above. Windows end-to-end use and old SQLite state conversion remain outside this implementation scope; a SQLite file passed as `--state` is detected and left unchanged. C80 acceptance remains open pending the remaining legacy entry and state paths.

## Local browser interface

The browser interface is an explicit mode on the same executable and session core. On Windows, run `build\minidora.exe --browser --state conversation.jsonl`. It prints `http://127.0.0.1:17770/`; open that address in a browser. Choose another loopback port with `--browser PORT`. The server binds only to IPv4 loopback, checks the request host and per-process token, and stops when the process is interrupted. Normal CLI startup does not open a listener. The state file is required so request IDs and results survive a retry or process restart. Use `--lang en` for English labels and responses. A SQLite file passed as `--state` is identified and refused without changing the original; SQLite-to-C JSONL migration is not implemented.

The page submits each turn through the existing keyed session operation, so retrying an uncertain network response reuses the same request ID. It reads the saved case history and renders returned text as text content. File uploads, browsing from other devices, and remote access are not provided by this local interface.

## Hosted preview candidate

`package/huggingface/stage.ps1` creates a C-only Docker Space candidate under `dist/huggingface-preview`. The candidate builds and runs this same C core on port 7860; its explicit `--preview` entry binds to the container interface. Each browser gets a random HttpOnly cookie and a separate temporary JSONL journal. The preview allows up to 16 visitors and 4 KiB per input. API requests open journals up to 1 MiB; one accepted turn may cross that ceiling, after which later API requests are refused. Visitors are no longer accepted after 30 minutes idle; expired files are removed during the next visitor admission or graceful shutdown. It exposes no document upload, local outbox, arbitrary local path, or granted web host. Those preview limits do not apply to the desktop CLI. The candidate is not published or deployed.

See the [Japanese user guide](docs/USER_GUIDE_JA.md) and [English user guide](docs/USER_GUIDE_EN.md) for installation, restart, embedding, errors, and limits. The Windows installer source and build entry are in `package/windows/`; the installer itself is generated locally in `dist/`.

## Conversation history and short texts

- Name a previously discussed topic to revisit it, even after unrelated calculations. For example, `さっきの虫の声の話に戻るけど、今朝は聞こえませんでした。` links the new remark to an earlier matching report in the same conversation. If multiple reports fit, the response asks which one you mean.
- A repeated activity remains one shared topic across time modifiers; a topic-only follow-up asks for clarification when several records fit, while a more specific quoted utterance selects its own source.
- Common English and Japanese greetings retain their time-of-day meaning when translated.
- Concise rewrites keep English determiners and can join adjacent clauses when the source explicitly links them and their subjects match.
- In a supported English event sequence introduced by `Then`, an omitted subject carries forward from the last asserted clause; explicit commands stay commands.
- Japanese draft requests keep recognized audience, purpose, and deadline as metadata; when content is missing, the CLI asks for that content.
- Verb-specific argument frames use one shared subject, object, and recipient path; `tell` and `say` accept content arguments rather than physical artifacts.
- The same clause parser also consumes pinned JMdict/WordNet verb and JMdict adjective/adverb projections; ambiguous mappings and unsafe English verb inflections remain unsupported, and the versioned modifier index is shared by ordinary noun phrases, predicates, and verb modifiers.
- `短い童話を書いて。主人公は澪。舞台は岬。小道具は鈴。読者は幼児。本文は三文。` composes a labeled fictional narrative from the specified brief. `その物語を二文にして` …11189 tokens truncated…des input references, row counts and an exact total when numeric cells are present.

### Find original lines across attached documents

Ask `Find lines containing "registration fee" in the attached documents.` The answer records the matching source lines, their UTF-8 byte ranges and the source SHA-256. For a registered PDF page it gives the page number and locates each line in the retained text. Each original can display up to four matching lines of at most 2,048 UTF-8 bytes each. Longer lines still count toward matches. Read gaps are reported separately. With `--state FILE --effect-outbox DIR`, use `Save judgment-N.` to save the adopted result.

### Save an adopted response as WAV

On Windows, use a compatible installed speech voice. With `--state FILE --effect-outbox DIR`, ask `Save judgment-N as WAV.` For a recorded Japanese follow-up, use the same session and the existing `--asr-assets DIR --listen WAV` input with `前の回答を音声ファイルにして。` The result identifies the spoken response and records a 48 kHz, 16-bit mono PCM WAV of up to 15 seconds. Local output requires the outbox grant. A recovered session checks recorded bytes without synthesizing or sending them again.

### Scientific choices with incomplete premises

Load the bundled local knowledge pack with `--knowledge data/knowledge`. For supported scientific models, a question can retain its observed values and conditions needed to compute a choice. Conditional candidates remain distinct from an adopted result. Exact expression comparison can distinguish a constant from a variable-dependent option within the supported polynomial and monomial-denominator scope.

### Acquire and calculate in one request

Use `--multiline` to submit a UTF-8 bullet list through standard input. A source acquisition, JSON Pointer selection, and exact calculation can share one request. The selected result retains the document ID, source URL, digest, and original byte position. HTTPS acquisition uses the selected host grant, the public-peer check, and the data budget. A failed acquisition holds its dependent parts while independent work can complete. Reading saved history does not repeat acquisition. The ordinary output size limit still applies to exports.

### Retry-After observations and list output

HTTP 429 and responses carrying Retry-After with HTTP 503 retain a typed observation in the acquisition receipt. Pending deadlines defer acquisition from the same currently authorized host in the same conversation. A deferral names the earlier receipt and uses no network operation. An explicit authorized request can acquire again after the deadline. Other authorized hosts and independent local work use their existing paths. A final save-all instruction in a multiline bullet list uses the same permission, completion and size checks as other compound requests.

### Continuing a direct acquisition

`Fetch URL1 URL2` acquires public HTTPS sources in order. `--web-max-starts N` bounds new acquisitions started by each request, including any source steps it starts. After a verified acquisition, a new request such as `前回の取得で未接続の次のURLを取得して` continues the first pending source in the same conversation with the current host grant and budget. It advances once on verified receipt. An unknown outcome or a failed acquisition stops the sequence. The decision retains the original plan and the preceding judgment.

### Bounded HTTPS redirection

Public HTTPS acquisition can follow 301, 302, 303, 307 and 308 within the same deadline and start budget. Each target requires its own current host grant and public TLS endpoint. The overall limit is five attempted requests. Receipts retain the ordered attempted URLs and HTTP status when redirection occurs. Sources are cited by their final observed URL. An unapproved destination, cycle or exhausted budget stops the acquisition. Reopening a saved receipt does not issue another request.

### Recorded redirect waits

When a prior 429 or 503 in the same conversation prevents a currently granted redirect target from being requested, the receipt identifies the prior receipt and records the target, evaluation time and deadline when known. The attempted path ends at the observed redirect. A Retry-After on the 3xx response itself applies to that redirect. Reopening a receipt or repeating its input ID does not contact either source. Use a new request with current grants to acquire after the deadline.

### Comparing fields in two attachments

Attach two documents and ask `Compare the attached documents.` to compare labeled fields found in their text. Labels are considered in first appearance order, starting with the first document. The result distinguishes equal values, changes, one-sided values and unresolved evidence. Each observation links to its document and byte range. Up to 16 distinct labels can be discovered. If there are more, specify the fields to compare. Large comparisons retain the complete findings as a digest-bound JSONL result, which can be read with `--read-binary-result judgment-N` or viewed as text with `--result judgment-N`.

Where a pinned PDF reader is available, a PDF attachment uses its available pages in order. Use `--document-page N` to select just one page. The comparison counts a whole PDF as one source and gives the page, retained evidence ID and UTF-8 byte range for each cited passage. Unreadable pages and pages with only OCR make field comparisons unresolved. Previously recorded results can be reopened without reading the original PDF. PDF acquisition is unavailable in builds without that reader. Each PDF can retain up to 64 pages with a shared 256,000-byte budget for extracted UTF-8 text.

Full-PDF attachment accepts source snapshots of up to 256,000 bytes. A confirmed invalid or encrypted PDF or a PDF over the page-count limit is recorded with its source digest and why it is unreadable. In a field comparison with a readable document, that document's observations remain available and the comparison is unresolved. Explicit page selection requires a readable selected page. File access, unretained oversized input, adapter availability and execution budget failures are reported at attachment time.

A standalone field comparison counts all explicit observations across both sources. Each source and field retains up to 16 values and 16 unresolved line positions independently. The first contradictory value is retained even when it occurs after the first 16 values. For large comparisons, the complete report uses the same digest-checked result and remains accessible through `--result` and `--read-binary-result` after restarting. An unresolved line longer than 2,048 bytes is shown with its exact location.

When a bounded web acquisition produces a receipt longer than 8,192 bytes, the journal stores it in verified fragments alongside any retained entity. The CLI continues to return the complete receipt as one logical result. Reopening or repeating the same input ID verifies and reuses the saved receipt without another request. The recorded route, response and waiting information remain available.

Compound requests retain large field comparisons with the same evidence as a standalone comparison. Each report is bound to its own part judgment. Use `--read-binary-result` with that full judgment ID to retrieve the exact report, including after reopening the session. The parent ID selects a report only when exactly one part has a current report. Individual results still appear together in the ordinary answer.

### PDF text on Linux x86-64

The Linux x86-64 build with glibc 2.34 or later can read the text layer of a PDF
using the same PDFium 160.0.8165 page reader as Windows. The optional engine
loads only in the bounded MiniDora PDF worker. Use the ordinary `--document`,
`--document-page N` and `--document-page all` options. Text-layer support does
not include OCR on Linux. Sessions that already contain extracted evidence can
be reopened without the PDF engine or the original file.

Download `pdfium-linux-x64.tgz` for the fixed `chromium/8165` release. Verify the
archive before extracting `lib/libpdfium.so` and keep the accompanying licenses.
Place `libpdfium.so` beside the executable. The worker validates its size and
SHA-256 before opening it. Use the normal `sh build.sh` to create `build/`.

```sh
curl -fLO https://github.com/bblanchon/pdfium-binaries/releases/download/chromium/8165/pdfium-linux-x64.tgz
printf '%s  %s\n' ba7865e16c0271daab75256790be06c26272190afe6e2a70eae0bb39bb99089c pdfium-linux-x64.tgz | sha256sum -c -
mkdir -p build/pdfium-linux-x64
tar -xzf pdfium-linux-x64.tgz -C build/pdfium-linux-x64 LICENSE licenses lib/libpdfium.so
cp build/pdfium-linux-x64/lib/libpdfium.so build/libpdfium.so
```

### Saved PDF originals

A PDF attachment stores the original bytes and its selected page projections
in one evidence record. Searches and field comparisons use the selected pages
and report page numbers and byte ranges. Joining a conversation again uses the
saved projections without reopening the file. Older journals keep their original
page evidence IDs and can still be opened. Use the evidence ID reported when
registering a PDF to read its original bytes from the same actor and case.

```sh
minidora --state case.jsonl --read-document-original evidence-1 > original.pdf
```

This command reads a currently active attachment and returns its original bytes
on standard output. Recording a PDF with `--state` retains those bytes in the
local journal.

### Longer PDF page text

The selected pages share a 256,000-byte extracted UTF-8 budget per PDF. Search
and comparison read the complete retained page text and report byte ranges in
that text. If a whole-PDF attachment cannot retain a page within the remaining
budget, it records a page limit and can still use other pages that fit. An
explicit page selection must fit the budget. Original file size, OCR and inline
output limits apply independently.

