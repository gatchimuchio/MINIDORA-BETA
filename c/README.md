# MINIDORA C17

Development snapshot `0.1.0-dev.C70.4` (`C70.r4`). The C17 implementation has its own build, CLI, and conversation state.

## Windows

Use Visual Studio 2022 Build Tools with MSVC and the Windows SDK. From this directory in PowerShell:

```powershell
.\build.cmd
.\build\minidora.exe --version
'13 * 17' | .\build\minidora.exe
```

Run the executable without arguments for the interactive CLI. Input and JSONL use UTF-8. Use `--lang en` for English output and `--output jsonl` for decision records. Pass `--state conversation.jsonl` to save and resume a conversation. Use `--knowledge .\data\knowledge` for the bundled source-linked knowledge pack.

## POSIX

Run `sh build.sh` from this directory with a C17 compiler. The executable is `build/minidora`. This snapshot was verified on Windows.

## Development status

The Windows CLI handles local arithmetic, grounded knowledge, and supported Japanese and English conversation, translation, and drafting. Translation can return supported passages with the original text of unresolved passages. Predicate argument constraints help distinguish passenger transport from other objects and recover a unique, supported participant from earlier sentences. Drafts can ask for missing content, resume from the question ID, and reapply style to a completed draft. Extraction can select passages by an explicit focus, with source positions included in JSON output. A compound request can translate the selected summary of an earlier part while retaining its source reference. The CLI can answer supported everyday statements about how someone is doing and solve supported totals of quantities with a common unit. Comparison labels follow the output language while source passages retain their original wording. Supported translation can preserve one level of nominal attachment and carry a unique referent across sentences. A natural correction can update a named quantity group when the original group and unit are supported by the saved conversation. Supported drafting requests can combine an audience, source text, exact body sentence count, tone, and a literal exclusion. Style revisions can retain the original draft and its source positions. Supported conversations can respond to a check-in, acknowledge a reported activity, and follow a recent report within the same saved conversation. Supported translation requests preserve the difference between a state, a change, a continuing state, and a location. They can take a target language before a single quoted passage or after it. A request for more detail can use an accepted result from the preceding turn and show its original passage, calculation, or recorded explanation evidence. A reused passage retains its source positions. Supported count questions can add up to eight independently identified groups of the same item and unit. A correction can update a named group, keeping the original and revised source ranges. Comparison can align supported statements by content and preserve polarity and both source ranges. Unsupported passages are marked separately when a meaning comparison is available. Summaries can consolidate statements with the same established meaning and retain equivalent source ranges. Translating a summary can carry those references into the transformation. Within a compound result, transformations retain their original evidence ranges. In new compound requests, if the combined results exceed the storage limit, the engine checks which completed parts fit together while preserving their dependencies. Affected parts are reported separately. Partial translations can keep an unresolved noun in the original language along with its role and source position. Supported Japanese and English requests can subtract quantities with the same unit and retain the source position of each operand. Supported counting questions can derive a remainder or an inclusive total when the source establishes a shared whole and its subset or removal. The conversation retains unresolved counting goals so a later request for the total uses the current question. Translation checks the WordNet ancestry of supported noun senses when a verb requires an animate participant. When linked conversation judgments need to be re-evaluated and their full results exceed a journal record limit, the journal keeps bounded replay references and a consistency check. Reopening reconstructs the affected results from the original scoped requests. In supported Japanese requests for English translation, completed actions can use a passive construction when the source leaves the agent unexpressed. Unresolved counting questions retain their scope for later turns. The native Windows build covers the C50 general conversation milestone. Meaning comparisons can report a shared predicate and roles while retaining unspecified number or reference. When a configured knowledge pack supports a scoped counting question, the answer retains its value, unit and sources on follow-up. Japanese drafting distinguishes a supported reader, deadline and topic. Open-domain or ambiguous inputs may retain unresolved parts with their original text. Unsupported syntax and ambiguous meanings can be left unresolved.


## Specialized operations

The Windows CLI supports exact rational arithmetic, averages of up to eight explicit values, and unit conversion with the bundled knowledge pack. Conversions use compatible, applicable unit ratios and retain their sources. A request such as `Convert 599 m from the document to km.` also checks for one occurrence in the selected material and keeps its source range.

An explicit request such as `Fetch "https://host/path".` uses the existing HTTPS authorization and journal. Use `--state FILE --allow-web HOST` to permit that host. Fetched material can be reused across processes. `Convert the CSV in the document to JSON.` preserves cell values, order, and UTF-8 source ranges. `Show the CSV in the document as a table.` uses the first row as the header.

`Save judgment-N.` writes an accepted result as UTF-8 JSON in the configured local outbox when started with `--state FILE --effect-outbox DIR`. The save has its own recorded receipt and uses a generated filename in that directory. Bounded inputs and results can be declined when a required source, unit relation, or capacity is unavailable.



Use `Read JSON pointer "/items/0/amount" from the document and multiply it by 2.` to select a JSON value and calculate with it. The result retains the original number spelling and byte range. For an HTTPS source with an unchanged text body, it also gives the corresponding original response range and content hash.

`Group the CSV in the document by "team" and summarize "score".` computes exact count, sum, average, median, min, max and variances. It uses applicable unit ratios for mixed lengths. `Join the CSV in evidence-1 with evidence-3 on "id".` matches decoded keys, retains source locations and lists unmatched rows. Duplicate join keys are held for clarification.

The same CLI handles exact statistics over a JSON numeric array and finite distributions or linear systems from structured source data. `Generate a function from 「{"specification":{"name":"step","parameters":["x"],"expression":"x * 2 + 1"}}」.` generates a function with a bounded expression. `Evaluate the function judgment-1 with 「{"arguments":{"x":3}}」.` refers to that result. The C runtime reads and evaluates this subset of Python syntax locally. Generation reports verification as pending. Verification tests only the specified cases.

Historical compatibility remains in progress. The default finite code grammar evaluates signed magnitudes up to 256 bits, typed collections, bounded statements, and function verification. Earlier saved conversations retain their recorded evaluation grammar.


## Sources, documents and scientific models

`Search Wikipedia for Earth.` and `Open candidate 1.` use separate authorized requests. A candidate receipt does not contain article text. On the Wikipedia route the second request retrieves a bounded introduction. Use `--state FILE --allow-web en.wikipedia.org` for this example. Typed Crossref and Europe PMC metadata requests use the same per-host acquisition boundary and return candidates when the service is reachable. Dated news requests filter previously acquired HTML by its recorded publication timestamp in Japan time. Selection and follow-up do not issue another request.

Repeat `--document FILE` to register up to eight documents with individual evidence IDs. On Windows an XLSX input may use `--document-sheet NAME` and is projected into the shared table operations with worksheet coordinates. A text-layer PDF may use `--document-page N` and provides its page number and source digest. Use `Find "term" in the document.` for exact source ranges. Unsupported PDF layouts, scans without text, encrypted inputs, and formula cells return a bounded refusal.

Optional Windows x64 PDF support requires the file `runtimes/win-x64/native/pdfium.dll` from NuGet `bblanchon.PDFium.Win32` version `160.0.8165` alongside the executable. The binary digest is `31d249b8535dd5f351ae7f4b714dc4bb1d76b6069b321a309bc99271dd65f566`. The application does not download the dependency and checks the pinned file before a bounded worker loads it. XLSX uses Windows system libraries.

`Classify the complex matrix in`, `Calculate the spectral probability from`, and `Apply the scientific model in` select pure C operations on a referenced structured document. Scientific outputs retain exact terms, declared assumptions, and applicable unit evidence. The finite code grammar supports generation and verification of typed expressions or supported statement sequences without a Python runtime.

## Exact result reuse, planning, images and WASM

`1/3 + 1/3. Then multiply the result by 3.` uses the exact previously accepted value. Name an earlier judgment or select a typed scalar with `Multiply the result at 「/結果/平均」 by 6.` when the prior result is a descriptive statistics result.

`Plan work 「{"工程":[{"識別":"a","所要分":10}],"期限分":20,"人数":1}」` checks a bounded plan. `Revise work plan 「{"期限分":8}」` applies an update to the previous plan. `Compare options` uses a definition with explicit candidates, prerequisites and ordered criteria.

`Draw image 「{"幅":8,"高さ":6,"背景":"#112233ff","図形":[]}」` produces a PNG. `Edit image evidence-1 with 「{"x":1,"y":1,"幅":3,"高さ":2,"色":"#ff0000ff"}」` fills a rectangle on a registered PNG or a JPEG on Windows. `Chart CSV evidence-1 with 「{"群列":"region","値列":"score","題名":"Scores"}」` creates an SVG of group means.

`Inspect wasm evidence-1` and `Run wasm evidence-1` use a registered `.wasm` file. The bounded C interpreter has virtual input, output and declared files. Execution observes guest exits and traps. `Compile CSV to WASM evidence-1 with 「{"群列":"region","実行":true}」` runs a grouped count. Omit `実行` to generate a module, then run the result in the same conversation to reconstruct and verify its input from the saved source.

`Save judgment-N.` writes an accepted PNG, SVG, WASM or CSV artifact only when the session has `--state FILE --effect-outbox DIR`. The effect receipt gives the byte count and SHA-256. Artifacts in judgment records are bounded to 4096 bytes. Local binary attachments must fit the smaller document record limit.

The normal CLI runs without an external language model. See the [repository license](../LICENSE), [C data notices](NOTICE), and [bundled language data](data/language/README.md).

日本語の入力にも対応しています。たとえば `「先生が本を読んだら、学生は手紙を書く。」を英語に翻訳して` を通常のCLIで試せます。
