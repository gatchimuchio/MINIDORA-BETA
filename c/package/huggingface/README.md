---
title: MINIDORA C17 Preview Candidate
emoji: 💬
colorFrom: blue
colorTo: indigo
sdk: docker
app_port: 7860
short_description: C17 conversation preview using the MINIDORA session core
---

# MINIDORA C17 preview candidate

This staged candidate builds and runs the repository's C17 executable and bundled knowledge pack. Its preview entry uses the same C session core as the local CLI.

Each browser receives a random HttpOnly session cookie and a separate temporary JSONL journal. The service allows up to 16 visitors and 4 KiB per input. API requests open journals up to 1 MiB; one accepted turn may cross that ceiling, after which later API requests are refused. Visitors are no longer accepted after 30 minutes idle; expired files are removed during the next visitor admission or graceful shutdown. No web host, local file, document upload, or local outbox action is exposed here.

This is a local candidate generated from the C source snapshot. It has not been published or deployed. The desktop product retains its separate local capabilities and data boundary.
