# MINIDORA C17 user guide

Version: `0.1.0-dev.C90` (`MINIDORA C 0.1.0-dev.C90 (JSONL 1)`). This is an in-progress C17 snapshot, not a claim that every inherited BETA capability is complete. Python and Rust remain separate frozen lines.

## Install and start on Windows

Build the installer from a Windows developer prompt with Visual Studio 2022 Build Tools and NSIS 3.13 available:

```bat
c\package\windows\build.cmd
```

The installer is written to `c\dist\MINIDORA-C-0.1.0-dev.C90-<SOURCE_SHORT>-Setup.exe`, where `SOURCE_SHORT` is the first 12 characters of the committed source SHA. It installs the executable under `bin`, the bundled knowledge JSONL and index under `data\knowledge`, the source notices, and these guides. Its Start-menu shortcut is the normal entry point. The default actor and conversation use `%LOCALAPPDATA%\MINIDORA-C-BETA\state\local\default.jsonl`; the shortcut and a default command-line launch resume the same conversation.

The finish page can start the CLI with that same state file immediately after installation.

For a source build, install Visual Studio 2022 Build Tools with the C++ workload and Windows SDK, then run `c\build.cmd`. The executable is `c\build\minidora.exe`.

## Start and resume from the command line

From the repository root:

```powershell
.\c\build\minidora.exe
```

Exit with Ctrl+C or end standard input. The default conversation is stored at `%LOCALAPPDATA%\MINIDORA-C-BETA\state\local\default.jsonl` and resumes when you run the same command again. Pass `--state` to choose a different path. Use `--lang en` for English output or `--lang ja` for Japanese output. `--help` lists supported entry options. A supported legacy Rust SQLite file or state root containing `state.sqlite3` is opened read-only as inherited history. New C turns use an adjacent JSONL sidecar; the original database and blobs are not modified. Unsupported or damaged stores are refused without modification, and no in-place migration is performed.

On the interactive Windows CLI, pass `--asr-assets DIR` at startup to enable `/listen WAV_PATH`. `/record [seconds]` captures 1–10 seconds (5 by default) from the default microphone and stages the buffer in memory; `/record send` passes it through the existing voice-recognition and conversation path, and `/record off` discards it.

## Local browser entry

For one local user, start:

```powershell
.\c\build\minidora.exe --browser --state "$env:LOCALAPPDATA\MINIDORA-C-BETA\state\local\default.jsonl"
```

Open the printed loopback URL. This mode binds only to `127.0.0.1`, uses the same saved conversation as the CLI, and stops with the process. The page accepts up to eight UTF-8 text, CSV, PDF, XLSX, PNG, or JPEG attachments with 2 MiB total raw input. Attachments use the same C document reader and session core as the CLI. Image OCR requires `--ocr-assets` at startup. Hosted preview does not accept attachments, and remote connections are not provided.

## Hosted preview candidate

`package\huggingface\stage.ps1` stages a C-only Docker Space candidate in `c\dist\huggingface-preview`. Build and run that directory with Docker, mapping port `7860`. Its entry is `minidora --preview 7860 --lang en`, which calls the same C session core as the CLI.

Preview sessions use separate random HttpOnly cookies and separate temporary JSONL journals. The candidate allows at most 16 visitors and 4 KiB per input. API requests open journals up to 1 MiB; one accepted turn may cross that ceiling, after which later API requests are refused. Visitors are no longer accepted after 30 minutes idle; expired files are removed during the next visitor admission or graceful shutdown. The preview does not grant web hosts or expose local file, document upload, or outbox actions. These preview restrictions do not change the desktop product. This repository snapshot contains a local candidate only; it has not been published or deployed.

## Embed the C API

Build first, then include `c\include\minidora.h` and link `c\build\minidora.lib` from a C17 application. The main session entry points are `md_session_open`, `md_session_open_configured`, `md_session_step`, `md_session_history`, `md_session_cancel`, `md_result_release`, and `md_session_close`. Input text is UTF-8. Release each `MdResult` with `md_result_release`; result strings do not borrow the input buffer. The static library and executable are built from the same C source set.

For voice input, pass a pinned Julius asset directory and a WAV path to `md_voice_recognize`, or caller-owned WAV bytes to `md_voice_recognize_bytes`. The returned `MdUtterance` contains the transcript, source SHA-256, and frame count. `md_session_submit_voice` and `md_session_submit_voice_keyed` send it through the same conversation core as text. To render an adopted answer, resolve its judgment ID with `md_session_answer_text`, then pass the returned text to `md_speech_wave`. Release both returned buffers with `md_memory_release`, which uses the library allocator. These APIs do not write WAV files; on Windows the local renderer uses an installed desktop voice.

## Network and local data

Ordinary startup does not open a listener or grant an external host. A Windows CLI caller can explicitly grant a host with `--allow-web HOST`; the existing per-request core authorization still decides whether acquisition is allowed. Knowledge assets are bundled under `data\knowledge`. C conversation state is a local JSONL journal. Legacy Rust SQLite state is an optional read-only history source with a separate C sidecar; the frozen Rust store itself remains unchanged.

Optional Windows PDFium/OCR assets are not downloaded by the application and are not required for ordinary chat. See the main [C17 README](../README.md), [knowledge pack notes](../data/knowledge/README.md), and [NOTICE](../NOTICE) for exact behavior and third-party sources/licenses.

## Result and error states

The C API returns `MD_OK`, `MD_REJECTED`, or `MD_ERROR` for the call. Read the returned decision, state, and effect JSONL for the core result; a rejected or held judgment is not a successful answer. The browser adapter returns HTTP 4xx for invalid, unsupported, or exhausted preview inputs and 5xx for an internal or journal failure. It does not convert those failures into a normal chat answer.

## Build-time and runtime dependencies

The Windows CLI build uses C17 with MSVC, the Windows SDK, system WinHTTP, and the Windows ICU libraries. The installer build additionally uses NSIS 3.13; NSIS is a build-time dependency, not a runtime dependency of MINIDORA. The POSIX CLI uses a C17 compiler, system ICU, and (when available) libcurl 8.5 or later for HTTPS acquisition. The Docker candidate builds on Ubuntu 24.04 and installs only the corresponding runtime libraries in its final image. Neither product path requires Python, Rust, or an LLM runtime.

