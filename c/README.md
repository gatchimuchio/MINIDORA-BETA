# MINIDORA C17

Development snapshot `0.1.0-dev.C50-C60.28` (`C50.r28`). The C17 implementation has its own build, CLI, and conversation state.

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

The Windows CLI handles local arithmetic, grounded knowledge, and supported Japanese and English conversation, translation, and drafting. Translation can return supported passages with the original text of unresolved passages. Predicate argument constraints help distinguish passenger transport from other objects and recover a unique, supported participant from earlier sentences. Drafts can ask for missing content, resume from the question ID, and reapply style to a completed draft. Extraction can select passages by an explicit focus, with source positions included in JSON output. A compound request can translate the selected summary of an earlier part while retaining its source reference. The CLI can answer supported everyday statements about how someone is doing and solve supported totals of quantities with a common unit. Comparison labels follow the output language while source passages retain their original wording. Supported translation can preserve one level of nominal attachment and carry a unique referent across sentences. A natural correction can update a named quantity group when the original group and unit are supported by the saved conversation. Supported drafting requests can combine an audience, source text, exact body sentence count, tone, and a literal exclusion. Style revisions can retain the original draft and its source positions. Supported conversations can respond to a check-in, acknowledge a reported activity, and follow a recent report within the same saved conversation. Supported translation requests preserve the difference between a state, a change, a continuing state, and a location. They can take a target language before a single quoted passage or after it. A request for more detail can use an accepted result from the preceding turn and show its original passage, calculation, or recorded explanation evidence. A reused passage retains its source positions. Supported count questions can add up to eight independently identified groups of the same item and unit. A correction can update a named group, keeping the original and revised source ranges. Comparison can align supported statements by content and preserve polarity and both source ranges. Unsupported passages are marked separately when a meaning comparison is available. Summaries can consolidate statements with the same established meaning and retain equivalent source ranges. Translating a summary can carry those references into the transformation. Within a compound result, transformations refer to the evidence ranges in the original result. Equivalent ranges are serialized as pairs of UTF-8 byte offsets. An oversized part stops at the resource boundary and smaller independent results can still be returned. Within a compound result, transformations refer to the evidence ranges in the original result. Equivalent ranges are serialized as pairs of UTF-8 byte offsets. An oversized part stops at the resource boundary and smaller independent results can still be returned. Within a compound result, transformations refer to the evidence ranges in the original result. Equivalent ranges are serialized as pairs of UTF-8 byte offsets. An oversized part stops at the resource boundary and smaller independent results can still be returned. Within a compound result, transformations refer to the evidence ranges in the original result. Equivalent ranges are serialized as pairs of UTF-8 byte offsets. An oversized part stops at the resource boundary and smaller independent results can still be returned. Within a compound result, transformations refer to the evidence ranges in the original result. Equivalent ranges are serialized as pairs of UTF-8 byte offsets. An oversized part stops at the resource boundary and smaller independent results can still be returned. General conversation work (C50) is in progress. Unsupported syntax and ambiguous meanings can be left unresolved.

The normal CLI runs without an external language model. See the [repository license](../LICENSE), [C data notices](NOTICE), and [bundled language data](data/language/README.md).

日本語の入力にも対応しています。たとえば `「先生が本を読んだら、学生は手紙を書く。」を英語に翻訳して` を通常のCLIで試せます。
