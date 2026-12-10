# KeyFlow

A real, system-wide Windows keyboard (TSF IME) for Bengali + English —
Avro-style phonetic typing, fuzzy-tolerant, Gboard-like and in some
ways more advanced. Target: **Windows 10 64-bit** (also Windows 11, no
Windows 11-only APIs).

> **Honest status (2026-12-10, Milestone 9 — MSVC compile fixes, v1.1.0):**
> GitHub Actions run #4 failed the MSVC build in 55s with 9 errors;
> all 9 are fixed in this milestone (thread-manager sink through
> `ITfSource::AdviseSink`, 3-argument `AdviseKeyEventSink`, global
> `::towlower`/`::towupper`/`::isw*`, SAPI token enumeration without
> ATL/`sphelper.h`, the `L'\u0964'` wide-char fix, plus `/utf-8` in
> the project so the Bengali tables decode correctly). The 3 errors
> Milestones 3–8 called "mingw header gaps" were real code bugs —
> MSVC failed on the same calls, and the fixed service now compiles
> under mingw too (rc=0, all 14 TSF sources). On top of Milestone 8
> (double-click installer: audited `keyflow.iss`, one-command
> `build/build-installer.ps1`, GitHub Actions workflow, and
> `docs/INSTALLER.md` for the user) and Milestone 7 (voice typing:
> Windows built-in speech recognition (SAPI) behind a portable pipeline,
> push-to-talk on Ctrl+Shift+D, sensitive-field guard, spoken punctuation,
> cloud speech prepared but not sending), Milestone 6 (live clipboard
> monitoring, exact suggestion-bar caret positioning, the settings watcher,
> the AI HTTP client with a global-shortcut assistant panel, and DPAPI
> encryption of the clipboard store) and Milestone 5 (full Avro rule table,
> offline prediction + correction wired into typing, clipboard core, AI
> abstraction, on-screen suggestion bar, snippets/emoji, statistics, 15-page
> settings app, privacy/security pass). No Setup exe has been built yet —
> the first Windows build (GitHub runner or a Windows PC) is still
> outstanding. What IS verified on Linux:
> phonetic — Python 119/119 PASS, C++ 91/91 PASS; prediction —
> Python 38/38 PASS, C++ 26/26 PASS; clipboard — Python 44/44 PASS
> (incl. SQLite schema), C++ 29/29 PASS, monitor rules +
> encrypted-store hook 17/17 PASS; clipboard encryption — Python
> 10/10 PASS; AI — Python 29/29 PASS, C++ 29/29 PASS; AI HTTP —
> Python 21/21 PASS; suggestion bar — Python 18/18 PASS, C++ 18/18
> PASS; expansion — Python 28/28 PASS, C++ 28/28 PASS; statistics —
> Python 11/11 PASS, C++ 11/11 PASS; voice typing — Python 56/56
> PASS, C++ 37/37 PASS; WPF XAML/name validation PASS (15 pages,
> 127 x:Names, 41 handlers). What IS verified for Windows: all 14
> TSF sources compile under mingw-w64 for Windows x64 (rc=0, see
> `build/CROSS_COMPILE.md`) — that attempt also found and fixed
> 8 real bugs in the TSF service in Milestone 3, 2 more in Milestone
> 4, 2 more in Milestone 5, 1 more in Milestone 6 (the
> `std::ifstream` wide-path bug), and the ambiguous-`IUnknown`
> base in Milestone 9. What is NOT verified: the MSVC build
> itself (the Milestone 9 fixes are unproven until the next
> GitHub run passes) and the WPF app (no .NET SDK here),
> nothing has been typed in a real Windows app yet, and no live
> microphone has ever been run against the voice backend. See
> `PROJECT_STATUS.md` for the per-feature status and
> `RELEASE_NOTES.md` for the 1.1.0 release. Nothing here is marked
> "complete" without a Windows test.

## The core idea

Type `taim` or `time` and get **টাইম** in Bengali mode, **Time** in
English mode. Strict Avro would give you টিমে for `time` — KeyFlow
looks the whole word up first (dictionary, then fuzzy variants) before
falling back to character-by-character transliteration.

## Project layout

```
project/
  README.md                  — this file
  PROJECT_STATUS.md          — honest status per feature (read this first)
  docs/ARCHITECTURE.md       — architecture, decisions, risks
  docs/PRIVACY.md            — privacy data inventory (Milestone 5, updated M7)
  docs/VOICE_TYPING.md       — voice typing design, backends, limits (M7)
  docs/SECURITY_REVIEW_M5.md — Phase 9 privacy/security review (M5)
  src/tsf/                   — C++ TSF text service (the real IME)
    KeyFlowTextService.h/.cpp — prediction wired in (Milestone 4);
                               suggestion bar, snippets, statistics (M5)
    PhoneticEngine.h/.cpp    — portable phonetic engine (C++ twin)
    PredictionEngine.h/.cpp  — portable prediction + correction engine
    ClipboardManager.h/.cpp  — portable clipboard history core (M4)
    AiAssistant.h/.cpp       — portable AI abstraction, offline only (M4)
    SuggestionBarModel.h/.cpp — portable candidate-list model (M5)
    SuggestionBar.h/.cpp    — on-screen candidate window, Win32 (M5);
                               exact caret position via GetTextExt (M6)
    TextExpansion.h/.cpp     — snippets / phrases / emoji lookup (M5)
    Statistics.h/.cpp        — typing counters, JSON persistence (M5)
    ClipboardMonitor.h/.cpp  — live clipboard listener, Win32 (M6)
    DpapiCrypto.h/.cpp       — DPAPI encrypt/decrypt for the store (M6)
    VoiceTyping.h/.cpp       — portable voice pipeline, C++ twin (M7)
    VoiceTypingWin.h/.cpp    — Windows SAPI speech backend, Win32 (M7)
    DllMain.cpp              — COM + TSF registration
    KeyFlowTSF.vcxproj       — Visual Studio project (MSVC, x64)
  src/common/phonetic/       — phonetic data + portable logic
    bengali_phonetic.json    — mapping table v1.2.0: 341 Bengali words,
                               143 English corrections, 31 fuzzy variants
    phonetic.py              — Python twin of the C++ engine (119 checks)
    avro_rules.md            — the full Avro rule table, in full
    fuzzy_rules.md           — the taim/time rules, in full
  src/common/prediction/     — offline prediction data + logic
    word_frequency.json      — 85 Bengali + 76 English words, 37 bigrams
    personal_dictionary.json — learned words (ships empty)
    prediction.py            — Python twin of the C++ engine (38 checks)
    README.md                — ranking rules
  src/common/clipboard/      — clipboard core (Milestone 4)
    clipboard.py             — Python twin (44 checks, incl. SQLite schema
                               + monitor rules: classify / should_store)
    clipboard_encryption.py  — encrypted-store format + migration twin (M6, 11 checks)
    schema.sql               — SQLite schema (Phase 6 migration target)
  src/common/ai/             — AI assistant (Milestone 4)
    ai_assistant.py          — Python twin (30 checks)
    ai_http.py               — HTTP client twin: payloads, redaction,
                               approval gate (M6, 22 checks)
  src/common/suggestion/     — suggestion-bar model (Milestone 5)
    suggestion_bar.py        — Python twin (18 checks)
  src/common/expansion/     — text expansion data + logic (Milestone 5)
    expansion.py             — Python twin (28 checks)
    emoji.json               — 24 emoji + 16 symbols + 11 Unicode entries
    snippets.json            — 8 snippets, 6 phrases
  src/common/statistics/     — statistics engine (Milestone 5)
    statistics.py            — Python twin (11 checks)
  src/common/voice/          — voice typing pipeline (Milestone 7)
    voice_typing.py          — Python twin (56 checks)
  src/app/                   — C# WPF settings app (.NET 8), 15 pages
    KeyFlow.Settings.csproj
    App.xaml(.cs), MainWindow.xaml(.cs), Settings.cs, ThemeManager.cs
    Dpapi.cs                 — DPAPI wrapper for the AI API key
    ClipboardStore.cs        — clipboard history store, wired to UI (M4);
                               DPAPI-encrypted file, plain-file migration (M6)
    AiAssistant.cs           — offline AI service + external gate (M4);
                               approved-send via AiHttpClient (M6)
    AiHttpClient.cs          — provider HTTP client, approval gate,
                               30 s timeout, key never logged (M6)
    AiAssistantPanel.xaml(.cs) — global-shortcut assistant panel (M6)
    SnippetsStore.cs         — snippets / phrases store (M5)
    EmojiData.cs             — emoji / symbol / Unicode data (M5)
    StatisticsStore.cs       — statistics store + clear-data (M5)
    ShortcutValidator.cs     — shortcut format + duplicate checks (M5)
    VoiceService.cs          — voice backend text + real SAPI token check (M7)
    validate.py, VALIDATION.md — XAML/name validation (PASS)
  installer/keyflow.iss      — Inno Setup 6 installer script (v1.1.0,
                               audited M8: Desktop shortcut, .NET 8
                               check, registration verification)
  .github/workflows/windows-build.yml — GitHub Actions: builds the
                               Setup exe on a Windows runner (M8)
  docs/INSTALLER.md          — double-click install guide for the
                               user, no coding (M8)
  RELEASE_NOTES.md           — 1.1.0 release notes (what is / is not verified)
  tests/acceptance-checklist.md — the 5-point v1 acceptance test (+ voice items, M7)
  tests/cpp_phonetic_check.cpp/.md — C++ phonetic check (91/91 on Linux)
  tests/cpp_prediction_check.cpp — C++ prediction check (26/26 on Linux)
  tests/cpp_clipboard_check.cpp/.md — C++ clipboard check (29/29, M4)
  tests/cpp_clipboard_monitor_check.cpp — monitor rules + encrypted-store
                               hook check (17/17, M6)
  tests/cpp_ai_check.cpp/.md — C++ AI check (29/29, M4)
  tests/cpp_suggestion_check.cpp — C++ suggestion-bar check (18/18, M5)
  tests/cpp_expansion_check.cpp — C++ expansion check (28/28, M5)
  tests/cpp_statistics_check.cpp — C++ statistics check (11/11, M5)
  tests/cpp_voice_check.cpp  — C++ voice typing check (37/37, M7)
  tests/prediction_check.md  — prediction results log
  build/WINDOWS_BUILD.md     — exact build steps for the Windows 10 PC
  build/build-installer.ps1  — one-command installer build (M8)
  build/CROSS_COMPILE.md     — mingw-w64 Windows cross-compile results
```

## MVP v1 scope (what counts as "done" first)

1. Genuine system-wide TSF IME: Bengali phonetic + English, language
   switching (Ctrl+Space), correct Unicode / combining characters /
   backspace / cursor / selection.
2. Small settings app: language, prediction on/off, correction on/off,
   light/dark theme.
3. Installer + uninstaller that cleanly register and remove the IME.

Prediction, clipboard manager, AI writing assistant, and voice typing
are **v2** — their cores are built and Linux-verified in Milestone 4
(prediction wired into typing; clipboard store + settings UI; AI
abstraction with an offline test panel), Milestone 5 added the
on-screen suggestion bar, snippets/emoji, statistics and the
privacy pass, and Milestone 6 added live clipboard monitoring,
exact caret positioning, the settings watcher, the AI HTTP client
with the assistant panel, and DPAPI clipboard encryption. What
still needs Windows-side work: nothing in this codebase has been
run in a real Windows app yet — the suggestion bar has never been
shown, the clipboard listener has never received a real copy, no
AI request has ever been sent, and v1 cannot pass its acceptance
test until it is built and typed in on a Windows 10 PC.

## Build it (on Windows 10 — not on Linux)

**Preferred (Milestone 8):** let a Windows runner build the
installer — put this `project/` folder at the root of a GitHub
repository, run the Actions workflow
`.github/workflows/windows-build.yml`, and download the
`KeyFlow-Setup-1.1.0` artifact. Or, on a Windows PC, run
`build/build-installer.ps1` once (PowerShell) — it builds the
DLL, publishes the settings app, runs Inno Setup, and verifies
the exe exists. The user then installs by double-clicking the
exe; see `docs/INSTALLER.md`.

Manual fallback: see `build/WINDOWS_BUILD.md` for the exact steps:
Visual Studio 2022 + Windows SDK 10.0.19041.0, .NET 8 SDK,
`msbuild`, then `dotnet publish`, then `regsvr32`, then the
acceptance checklist. GUIDs are already in the code (generated
Milestone 2) — verify them against the table in Step 2, do NOT
regenerate them.

## Verify the phonetic logic (on Linux — this one works here)

The Python twin of the phonetic engine runs on Linux and is the only
part verified so far:

```bash
cd src/common/phonetic
python3 phonetic.py
```

Expected: 119/119 PASS — `ami` -> আমি, `kh` -> খ, `ng` -> ং,
`taim`/`time` -> টাইম (Bengali), `taim` -> Time (English), plus the
full Avro rule table for unseen words (`kolom` -> কলম,
`sorkar` -> সরকার, `shomoy` -> সময়, `Taka` -> টাকা, …).

The C++ engine can also be checked on Linux (it is portable C++17):

```bash
g++ -std=c++17 -Wall -Wextra tests/cpp_phonetic_check.cpp \
    src/tsf/PhoneticEngine.cpp -I src/tsf -o /tmp/test_engine
/tmp/test_engine
```

Expected: 91/91 PASS, no warnings. Details:
`tests/cpp_phonetic_check.md`.

The prediction engine is checked the same way:

```bash
python3 src/common/prediction/prediction.py   # expected: 38/38 PASS
g++ -std=c++17 -Wall -Wextra tests/cpp_prediction_check.cpp \
    src/tsf/PredictionEngine.cpp src/tsf/PhoneticEngine.cpp \
    -I src/tsf -o /tmp/test_prediction
/tmp/test_prediction                            # expected: 26/26 PASS
```

The clipboard and AI cores are checked the same way:

```bash
python3 src/common/clipboard/clipboard.py  # expected: 44/44 PASS (incl. SQLite schema + monitor rules)
python3 src/common/ai/ai_assistant.py      # expected: 29/29 PASS
g++ -std=c++17 -Wall -Wextra tests/cpp_clipboard_check.cpp \
    src/tsf/ClipboardManager.cpp -I src/tsf -o /tmp/test_clipboard
/tmp/test_clipboard                          # expected: 29/29 PASS
g++ -std=c++17 -Wall -Wextra tests/cpp_ai_check.cpp \
    src/tsf/AiAssistant.cpp src/tsf/PhoneticEngine.cpp \
    -I src/tsf -o /tmp/test_ai
/tmp/test_ai                                 # expected: 29/29 PASS
```

The Milestone 5 engines (suggestion bar, expansion, statistics)
are checked the same way:

```bash
python3 src/common/suggestion/suggestion_bar.py  # expected: 18/18 PASS
python3 src/common/expansion/expansion.py        # expected: 28/28 PASS
python3 src/common/statistics/statistics.py      # expected: 10/10 PASS
g++ -std=c++17 -Wall -Wextra tests/cpp_suggestion_check.cpp \
    src/tsf/SuggestionBarModel.cpp -I src/tsf -o /tmp/test_suggestion
/tmp/test_suggestion                             # expected: 18/18 PASS
g++ -std=c++17 -Wall -Wextra tests/cpp_expansion_check.cpp \
    src/tsf/TextExpansion.cpp -I src/tsf -o /tmp/test_expansion
/tmp/test_expansion                              # expected: 28/28 PASS
g++ -std=c++17 -Wall -Wextra tests/cpp_statistics_check.cpp \
    src/tsf/Statistics.cpp -I src/tsf -o /tmp/test_statistics
/tmp/test_statistics                             # expected: 10/10 PASS
```

The Milestone 6 engines are checked the same way:

```bash
python3 src/common/clipboard/clipboard.py        # expected: 44/44 PASS
python3 src/common/clipboard/clipboard_encryption.py  # expected: 10/10 PASS
python3 src/common/ai/ai_http.py                  # expected: 21/21 PASS
g++ -std=c++17 -Wall -Wextra tests/cpp_clipboard_monitor_check.cpp \
    src/tsf/ClipboardManager.cpp -I src/tsf -o /tmp/test_clip_monitor
/tmp/test_clip_monitor                             # expected: 17/17 PASS
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra -c src/tsf/ClipboardMonitor.cpp -I src/tsf -o /tmp/ClipboardMonitor.o
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra -c src/tsf/DpapiCrypto.cpp -I src/tsf -o /tmp/DpapiCrypto.o
```

Expected: all rc=0, no warnings (the DpapiCrypto `#pragma comment`
warning is mingw-only noise — MSVC consumes that pragma). The
TSF service still fails under mingw with exactly the 3 known
header gaps; Milestone 6 fixed 1 real bug it caught (the
`std::ifstream` wide-path constructor).

The Milestone 7 voice engine is checked the same way:

```bash
python3 src/common/voice/voice_typing.py        # expected: ALL PASS (56 checks)
g++ -std=c++17 -Wall -Wextra tests/cpp_voice_check.cpp \
    src/tsf/VoiceTyping.cpp src/tsf/PhoneticEngine.cpp -I src/tsf -o /tmp/test_voice
/tmp/test_voice                                  # expected: 37/37 PASS
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra -c src/tsf/VoiceTyping.cpp -I src/tsf -o /tmp/VoiceTyping.o
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra -c src/tsf/VoiceTypingWin.cpp -I src/tsf -o /tmp/VoiceTypingWin.o
```

Expected: all rc=0, no warnings. The SAPI wrapper (`VoiceTypingWin`)
cross-compiles under mingw (its `#ifdef _WIN32` guard means the Linux
g++ build skips it entirely). Two design flaws in its first draft
were caught on re-read before compiling (waiting on an event SAPI
owns; `CoTaskMemFree` on an `ISpRecoResult*` — see
`docs/VOICE_TYPING.md`); the cross-compile then caught 4 more errors
in it (bugs #12–#15 in `build/CROSS_COMPILE.md`). No live microphone
has been run against it — that needs the Windows acceptance test.

And the settings app's XAML is validated on Linux:

```bash
cd src/app && python3 validate.py   # expected: RESULT: PASS
```

And the portable engines cross-compile for Windows with mingw-w64
(see `build/CROSS_COMPILE.md` for the full log, including the 8 real
bugs this caught in the TSF service in Milestone 3, 2 more in
Milestone 4, and 2 more in Milestone 5):

```bash
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra -c src/tsf/PhoneticEngine.cpp -I src/tsf -o /tmp/PhoneticEngine.o
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra -c src/tsf/PredictionEngine.cpp -I src/tsf -o /tmp/PredictionEngine.o
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra -c src/tsf/ClipboardManager.cpp -I src/tsf -o /tmp/ClipboardManager.o
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra -c src/tsf/AiAssistant.cpp -I src/tsf -o /tmp/AiAssistant.o
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra -c src/tsf/SuggestionBarModel.cpp -I src/tsf -o /tmp/SuggestionBarModel.o
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra -c src/tsf/SuggestionBar.cpp -I src/tsf -o /tmp/SuggestionBar.o
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra -c src/tsf/TextExpansion.cpp -I src/tsf -o /tmp/TextExpansion.o
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra -c src/tsf/Statistics.cpp -I src/tsf -o /tmp/Statistics.o
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra tests/cpp_phonetic_check.cpp src/tsf/PhoneticEngine.cpp -I src/tsf -o /tmp/test_phonetic.exe
```

Expected: all rc=0, no warnings. The `.exe` files are not run here
(no Wine) — they prove the code links for Windows, not that it runs
correctly. The TSF service itself does NOT compile under mingw
(3 header gaps — see `build/CROSS_COMPILE.md`); it needs MSVC.

## Privacy

Local-first, offline by default. No network calls in the TSF DLL.
The settings app makes a network call only through
`AiHttpClient`, only for a request the user explicitly approved
in the assistant panel (checkbox + Send, after seeing the
provider, endpoint, and exact text), with a 30-second timeout
and offline fallback. No telemetry by default (and no telemetry
code exists yet — the setting is a switch with nothing behind
it; importing a settings file cannot turn it on). No hardcoded
API keys. Secrets (AI key, clipboard history) go through
Windows DPAPI. Auto-correction never runs in password or
sensitive fields, and snippet expansion and learning are gated
the same way. Full inventory and the Phase 9 reviews:
`docs/PRIVACY.md`, `docs/SECURITY_REVIEW_M5.md`, and
`docs/SECURITY_REVIEW_M6.md`. Known limits, stated plainly: a
clipboard listener cannot tell which field a copy came from
(see `docs/PRIVACY.md` limit #1), and no runtime audit with a
network monitor has been done yet (needs a Windows run).
