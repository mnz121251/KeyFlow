# KeyFlow — Privacy (Milestone 5, Phase 9 pass; updated Milestone 7)

Date: 2026-12-07. This is the Phase 9 privacy review of the whole
codebase, done by reading every file that stores, sends, or reads
user data. It is a code review, not a runtime audit — nothing has
run on Windows yet, so the statements below are about what the
code does, verified by grep + reading, not by watching traffic.
Milestone 7 (voice typing) is covered below in the same way.

## Principles (from the spec)

- Local-first, offline by default. No telemetry by default.
- No hidden collection of typed text. No automatic upload of
  personal typing data. Never record passwords or sensitive input.
- Controls for learning and data deletion. Encrypt sensitive local
  data. AI data sharing transparent and user-controlled.

## Data inventory — what is stored, where, and why

| Data | Where (Windows) | Why | Encrypted? |
|---|---|---|---|
| Settings (language, theme, toggles, shortcuts) | `%AppData%\KeyFlow\settings.json` | The settings app and the TSF service share one file | No — plain JSON, no secrets in it |
| Personal dictionary (learned words) | `%AppData%\KeyFlow\personal_dictionary.json` (via the prediction engine) and inside `settings.json` (the settings app's list) | Words the user approved, so they rank higher | No — single words, not sentences |
| Clipboard history | `%AppData%\KeyFlow\clipboard.json` | History the user asked to keep | **Yes — Windows DPAPI** (`dpapi-v1` format; plain pre-1.0 files still load and migrate on save) |
| Snippets + phrases | `%AppData%\KeyFlow\snippets.json` | The user's own shortcuts | No — user-authored text |
| Statistics counters | `%AppData%\KeyFlow\statistics.json` | Counts only (words typed, corrections made, …) — no text | No — numbers only |
| AI API key | `%AppData%\KeyFlow\ai_key.bin` | The user's own provider key | **Yes — Windows DPAPI** (`src/app/Dpapi.cs`) |
| Typed text (the words being typed) | **Nowhere on disk.** The roman buffer lives in RAM in the TSF service and is cleared on commit / cancel / language switch. | — | n/a |
| Voice audio + recognised text (Milestone 7) | **Nowhere on disk.** Audio goes to the Windows built-in recogniser (SAPI) in memory only; recognised text lives in RAM until it is inserted (or dropped) and is never written to a file. No audio is stored by KeyFlow at all. | Dictation | n/a — nothing stored |
| Voice settings (enabled, language, backend, confidence, push-to-talk, shortcut) | `%AppData%\KeyFlow\settings.json` (same file as the other settings) | Shared by the settings app and the TSF service | No — plain JSON, no secrets in it |

## What never happens

- **No network calls unless the user explicitly approves one.**
  Milestone 6 (Phase 7) added the HTTP client
  (`src/app/AiHttpClient.cs`, 30-second timeout, key only in the
  Authorization header, key never logged or displayed). It is
  reachable ONLY from `AiService.SendApprovedAsync`, which itself
  requires an approved `PendingExternalRequest` — and the panel
  requires the user to tick the approval checkbox and press Send
  after seeing the full disclosure (provider, endpoint, exact
  text). No other code path calls it: grep for `HttpClient`,
  `WebRequest`, `Socket`, `TcpClient`, `DownloadString`,
  `GetAsync`, `PostAsync` across all `.cpp` / `.h` / `.cs` files
  finds it only in `AiHttpClient.cs` and in the comments that
  describe the gate. Offline mode, prediction, correction,
  clipboard, and statistics make no network calls at all.
- **No telemetry.** There is no telemetry code anywhere. The
  `TelemetryEnabled` setting exists only as a flag (default
  `false`) and is never read by any sending code. Milestone 5
  fix: `AppSettings.Import()` used to copy the flag from an
  imported file — it now forces it to `false`, so a crafted
  export cannot silently re-enable it.
- **No typed-text logging.** Grep finds no logging of
  `_romanBuffer` or any keystroke to a file, console, or
  network. There is no logging framework in the project at all.
- **No plain-text secrets.** Grep finds no hardcoded API key or
  password. The AI key is written only as a DPAPI blob, and
  `Dpapi.ProtectString` returns null (stores nothing) on any
  failure instead of falling back to plain text.
- **No password / sensitive correction or learning.**
  `IsSensitiveField()` queries `ITfInputScope` and treats an
  unknown scope as sensitive (conservative fallback). Correction,
  learning, and snippet expansion are all skipped in sensitive
  fields. The clipboard store refuses sensitive items
  (`Add(..., sensitive=true)` returns -1, stores nothing).
  Milestone 7: **dictation is blocked the same way** — the voice
  pipeline checks `IsSensitiveField` before inserting anything,
  so speech can never be dictated into a password field.
- **No voice audio leaves the machine.** The working voice backend
  is the Windows built-in recogniser (SAPI), which runs on the PC.
  The cloud speech backend is prepared behind the same approval
  gate as the AI HTTP client, but its audio-upload path is not
  implemented in this build — even an approved cloud request sends
  nothing (see `docs/VOICE_TYPING.md`). No audio is recorded or
  stored by KeyFlow anywhere.
- **The microphone never starts on its own.** Voice listening
  starts only when the user holds (or toggles) the voice shortcut
  in the focused app. It never starts when the settings app opens,
  when the IME activates, or when settings are reloaded.
- **Update checks are manual only.** "Check for updates" only
  writes the current time into settings; it makes no network
  request. There is no automatic update check.

## User controls (all wired, no fake buttons)

- Prediction / correction on-off, per language, per feature.
- "Learn from my typing" on-off — when off, accepting a
  suggestion still works but nothing is learned
  (`TextService::_learnFromTyping`, Milestone 5).
- Personal dictionary: add / remove / clear / export / import.
- Clipboard: pin / delete / clear all, retention days, max items,
  "exclude sensitive fields" toggle.
- Statistics: "Reset statistics" zeroes the counters;
  "Clear all my data" deletes the statistics file AND the
  personal dictionary (Milestone 5). Clipboard history has its
  own Clear button; settings are not touched by it.
- AI: disabled by default; provider choice; API key saved only
  through DPAPI; external requests need explicit approval of
  the exact request (checkbox + Send in the assistant panel),
  and the UI discloses the provider, endpoint, and exact text
  before anything is sent. On any failure the panel falls back
  to the offline result.
- Voice (Milestone 7): enable/disable, language (Bengali /
  English / Auto), backend (Windows built-in / Cloud — cloud is
  not implemented and says so), minimum confidence, push-to-talk,
  shortcut. "Check speech pack" really asks SAPI which recogniser
  tokens are installed. There is no live microphone meter and no
  test recording — the page says live microphone recognition has
  not been tested in this build.

## Known limits (not hidden)

1. **Clipboard history is DPAPI-encrypted (fixed in Milestone
   6).** The store file is `{"format": "dpapi-v1", "data": ...}`
   and readable only by the same Windows user on the same
   machine. Plain pre-1.0 files still load and are encrypted on
   the next save. REMAINING LIMIT: a clipboard listener is not
   told which field a copy came from, so a copy made in a
   password field in ANOTHER app cannot be detected and excluded
   — the exclusion only applies when KeyFlow itself has focus in
   a sensitive field. The Clipboard page now states this plainly.
   If DPAPI fails, the store falls back to plain JSON rather
   than losing history, and reports Encrypted=false.
2. **Personal dictionary is plain JSON.** It holds single
   learned words, not sentences, so the exposure is small —
   but it is not encrypted either.
3. **Statistics are counts only, but they are plain JSON.**
   They reveal how much was typed, not what was typed.
4. **Settings re-read (fixed in Milestone 6).** The TSF
   service now re-reads `settings.json` on Activate and whenever
   its timestamp changes (checked on focus), so a change in the
   app applies without restarting the IME. This was Known issue
   #19 in `PROJECT_STATUS.md`.
5. **No runtime audit exists yet.** Everything above is a code
   review on Linux. A Windows run with a network monitor is
   still the real proof, and is part of Phase 9 on a Windows
   PC.
6. **Voice typing has never run with a live microphone.**
   The SAPI backend, the speech packs, real confidence values
   and dictation into real apps are all untested until the
   Windows acceptance test (see `docs/VOICE_TYPING.md` and
   `tests/acceptance-checklist.md`). The privacy claims above
   (no audio stored, no audio sent, mic never automatic) are
   about what the code does, verified by reading — the same
   caveat as everything else in this file.
7. **Dictated words are not counted in Statistics.** The SAPI
   callback thread must not touch the statistics counters, so
   dictation is deliberately excluded from the counts rather
   than counted unsafely.
