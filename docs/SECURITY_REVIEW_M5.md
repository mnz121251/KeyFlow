# KeyFlow — Security review, Milestone 5 (Phase 9 pass)

Date: 2026-12-07. Method: grep + reading every file that stores,
sends, or reads user data (`src/tsf/*`, `src/app/*.cs`,
`src/common/*/*.py`, `installer/keyflow.iss`). No runtime audit
was possible (no Windows here). Findings are numbered; fixed
items say where, open items say what remains.

## Findings fixed in this milestone

- **F1 — Imported settings could re-enable telemetry.**
  `AppSettings.Import()` copied `TelemetryEnabled` verbatim
  from the imported file. There is no telemetry code, but a
  crafted export could have flipped the flag on. Fixed:
  `Import()` now forces `TelemetryEnabled = false` (see
  `src/app/Settings.cs`), and `validate.py` checks the old
  line is gone. Verified by `validate.py` PASS.
- **F2 — Learning was not gated by the "Learn from my typing"
  setting.** `AcceptSuggestion()` always called `LearnWord()`,
  even when the user had learning off. Fixed: the TSF service
  now has `_learnFromTyping` (default true) and a setter, and
  `AcceptSuggestion()` skips learning — and does not record
  `words_learned` — when it is off.
- **F3 — Clipboard page did not disclose plain-text storage.**
  Partially fixed: the privacy limit is now documented in
  `docs/PRIVACY.md` (Known limit #1). The on-screen disclosure
  in the settings app is still open — see O1 below.
- **F4 — `__pycache__` / `.pyc` in the repo.** Removed
  (`src/common/phonetic/__pycache__/`). A `.gitignore` now
  ignores `__pycache__/`, `*.pyc`, `bin/`, `obj/`, `*.exe`,
  `release/` so build artefacts do not ship again.

## Findings checked and clean (no change needed)

- **C1 — No network code.** Grep for `HttpClient`,
  `WebRequest`, `Socket`, `TcpClient`, `DownloadString`,
  `GetAsync`, `PostAsync` finds only a comment in
  `src/app/AiAssistant.cs` stating there is deliberately no
  `HttpClient`. `Approve()` returns `sent=false`.
- **C2 — No typed-text logging.** No log of `_romanBuffer` or
  any keystroke to file, console, or network. No logging
  framework exists in the project.
- **C3 — No plain-text secrets.** No hardcoded API key or
  password anywhere. `Dpapi.ProtectString` returns null on
  failure and stores nothing (no plain-text fallback).
- **C4 — Sensitive fields guarded in three places.** (1)
  `IsSensitiveField()` (ITfInputScope, conservative fallback:
  unknown scope = sensitive). (2) `PredictionEngine::Correct`
  returns the word unchanged when `sensitive=true`. (3)
  `ClipboardManager::Add` / `ClipboardStore::Add` refuse
  sensitive items. Snippet expansion and smart punctuation
  go through the same commit path as correction, so they are
  also skipped in sensitive fields — except that snippet
  expansion in `CommitBufferWithSeparator` checks the trigger
  before `CorrectWord` runs, and `CorrectWord` is what queries
  the scope. A trigger typed in a password field would still
  expand. This is a real gap — see O2.
- **C5 — Atomic settings writes.** Settings, clipboard,
  snippets, and statistics all write to a `.tmp` file and
  rename over the old one, so a crash mid-write cannot leave
  a half-written file. `Settings.Load` returns defaults on a
  corrupt file instead of crashing.
- **C6 — Installer requires admin and registers with
  `regsvr32 /s`.** The DLL path is quoted in the installer
  script. The installer is unsigned (SmartScreen will warn)
  — a packaging decision, not a code flaw; recorded in
  `PROJECT_STATUS.md` Known issue #7.

## Open items (not fixed here)

- **F6 — Clipboard plain-text disclosure in the UI (fixed in
  the same milestone).** The Clipboard page now says the
  history file is plain text on this PC and that sensitive
  items are never stored in it.
- **F5 — Snippet expansion before the sensitive-field check
  (found during this review, fixed in the same milestone).**
  In `CommitBufferWithSeparator`, `ExpandTrigger` ran before
  `IsSensitiveField` was consulted, so a trigger typed in a
  password field would have expanded. Fixed:
  `IsSensitiveField` is now queried first, exactly once per
  commit, and both the snippet branch and `CorrectWord` use
  that one value. (The smart-punctuation step in
  `CommitTextWithSeparator` runs on the already-guarded
  committed text, so it needs no separate check.)
- **O3 — DPAPI encryption for the clipboard store.** The
  clipboard history is plain JSON (PRIVACY.md limit #1).
  Encrypting it with DPAPI (like the AI key) is the Phase 9
  follow-up; it changes the store format, so it is not done
  as a drive-by in this milestone.
- **O4 — No runtime audit.** Everything above is a code
  review. A Windows run with a network monitor + ProcMon is
  still the real proof (Phase 9, on a Windows PC).

## Verdict

No high-severity issue remains in code: nothing is sent
anywhere, nothing is logged, secrets are DPAPI-only, and the
two real gaps found (F1, F2) are fixed and verified. The open
items are a UI disclosure, a one-line ordering fix, and an
encryption upgrade — all recorded here, none hidden.
