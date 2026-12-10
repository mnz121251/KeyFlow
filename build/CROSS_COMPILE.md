# KeyFlow — Windows cross-compile verification (mingw-w64)

Date: 2026-12-07 (Phase 3, Milestone 3). This is the first time any
KeyFlow code was compiled for the Windows target at all. It found
real bugs (below) that no amount of reading had caught.

## How mingw was obtained

The VM had no Windows compiler. First attempt failed:
`sudo apt-get install -y mingw-w64` → `E: Unable to locate package
mingw-w64` (stale package lists). After `sudo apt-get update`
(72.4 MB fetched, ~14.5 min at this VM's network speed) the install
succeeded:

- `mingw-w64` 11.0.1, `g++-mingw-w64` 13.2.0
- `x86_64-w64-mingw32-g++ (GCC) 13-win32`
- `/usr/share/mingw-w64/include/windows.h` present

## Results

All commands run from `project/` with
`x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra`.

| File | Result |
|---|---|
| `src/tsf/PhoneticEngine.cpp` (compile-only) | PASS, rc=0, no warnings |
| `src/tsf/PredictionEngine.cpp` (compile-only) | PASS, rc=0, no warnings |
| `tests/cpp_phonetic_check.cpp` + engine → `test_phonetic.exe` | LINKS, rc=0 (91-check driver) |
| `tests/cpp_prediction_check.cpp` + engines → `test_prediction.exe` | LINKS, rc=0 (26-check driver) |
| `src/tsf/DllMain.cpp` (compile-only) | PASS, rc=0 — after the `#endif` fix below |
| `src/tsf/KeyFlowTextService.cpp` (compile-only) | FAILS, rc=1 — 3 errors, all mingw header gaps (see below) |

The `.exe` files were NOT run here (no Wine in this VM), so they
prove the code links for Windows, not that it runs correctly.

## Real bugs found and fixed by this attempt

Every one of these would also have failed on MSVC — they are code
bugs, not mingw quirks. Fixed in the same milestone:

1. **Duplicate `Suggestion` struct** — defined in both
   `PhoneticEngine.h` and `KeyFlowTextService.h` (redefinition
   error). The copy in `KeyFlowTextService.h` was deleted; its
   `display` field was never used anywhere.
2. **`TF_CLIENTID_NULL` undeclared** — missing from mingw's
   `msctf.h`. Added a guarded `#ifndef` define in
   `KeyFlowTextService.h` (harmless on MSVC, where it is defined).
3. **EditSession destructor `override`** — `ITfEditSession` /
   `IUnknown` declare no virtual destructor, so `override` is a
   compile error. Changed to plain `virtual ~EditSession()`.
   (Also silences the `-Wdelete-non-virtual-dtor` warning.)
4. **`ITfContext::StartComposition` does not exist** — compositions
   are started through `ITfContextComposition`, obtained by
   `QueryInterface` on the context. Fixed in `DoEdit`.
5. **DllMain.cpp: unterminated `#ifdef _WIN32`** — the file had no
   closing `#endif`. Added.
6. **`RegisterProfile` called with 11 arguments, takes 12** —
   missing `dwFlags`. Fixed, and `bEnabledByDefault` changed from
   `0` to `TRUE` so the profile is usable right after install
   (the old value would have installed it disabled by default).
7. **Wrong `InputScope` names** — the code used `IS_EMAIL_SNN`,
   `IS_FILE_FULL_PATH`, `IS_FILE_PATTERN`, `IS_TELEPHONE`, which do
   not exist in the current `InputScope` enum (retired names).
   Replaced with `IS_EMAIL_SMTPEMAILADDRESS`,
   `IS_EMAILNAME_OR_ADDRESS`, `IS_FILE_FULLFILEPATH`,
   `IS_FILE_FILENAME`, `IS_TELEPHONE_FULLTELEPHONENUMBER`,
   `IS_TELEPHONE_COUNTRYCODE`, `IS_TELEPHONE_AREACODE`,
   `IS_TELEPHONE_LOCALNUMBER`, plus `IS_LOGINNAME`.
   `IS_FILE_PATTERN` has no equivalent and was dropped.
8. **ClassFactory non-virtual destructor** — added
   `virtual ~ClassFactory() = default;` (same
   `-Wdelete-non-virtual-dtor` warning as #3).

## Remaining errors — mingw header gaps, NOT code bugs

After the fixes above, `KeyFlowTextService.cpp` still fails under
mingw with exactly 3 errors. Each was checked against mingw's own
headers and against the documented MSVC signatures:

1. `ITfThreadMgr` has no member `AdviseThreadMgrEventSink` (and no
   `UnadviseThreadMgrEventSink`) in mingw's `msctf.h`.
   These methods exist in the MSVC Windows SDK
   (`ITfThreadMgr::AdviseThreadMgrEventSink(ITfThreadMgrEventSink*,
   DWORD*)` — documented on MSDN). mingw-w64's `msctf.h` is
   generated from older IDL and is missing them.
2. `ITfKeystrokeMgr::AdviseKeyEventSink` in mingw takes 3 arguments
   `(TfClientId, ITfKeyEventSink*, WINBOOL)`. The MSVC SDK signature
   takes 4: `(TfClientId, ITfKeyEventSink*, BOOL, DWORD* pdwCookie)`.
   The code keeps the 4-argument MSVC form.
3. Same as (1) for `UnadviseThreadMgrEventSink` in `Deactivate()`.

Consequence: mingw can compile the portable engines and the
registration DLL, but it **cannot compile the TSF service itself**.
The service still needs a real MSVC + Windows SDK build. Do NOT
"fix" the code to match mingw's headers — that would break the
real Windows build.

## What mingw cannot verify (still open)

- Running any `.exe` (no Wine here) or the TSF service in a real
  app — the acceptance checklist in `tests/acceptance-checklist.md`
  is still NOT TESTED.
- The C# WPF settings app (no .NET SDK on Linux) and the Inno
  Setup installer.
- Whether the 3 mingw-gap calls above actually compile under MSVC
  — they are documented SDK methods, but only a VS2022 build
  proves it. That build is the next milestone's blocker (see
  `PROJECT_STATUS.md` — the user cannot run it himself).

## Reproduce

```bash
sudo apt-get update && sudo apt-get install -y mingw-w64
cd project
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra -c src/tsf/PhoneticEngine.cpp -I src/tsf -o /tmp/PhoneticEngine.o
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra -c src/tsf/PredictionEngine.cpp -I src/tsf -o /tmp/PredictionEngine.o
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra tests/cpp_phonetic_check.cpp src/tsf/PhoneticEngine.cpp -I src/tsf -o /tmp/test_phonetic.exe
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra -c src/tsf/DllMain.cpp -I src/tsf -o /tmp/DllMain.o
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra -c src/tsf/KeyFlowTextService.cpp -I src/tsf -o /tmp/KeyFlowTextService.o
# ^ expected: fails with the 3 mingw header-gap errors above.
```

## Milestone 4 (2026-12-07) — new portable engines cross-compile

| File | Result |
|---|---|
| `src/tsf/ClipboardManager.cpp` (compile-only) | PASS, rc=0, no warnings |
| `src/tsf/AiAssistant.cpp` (compile-only) | PASS, rc=0, no warnings |
| `tests/cpp_clipboard_check.cpp` + engine → `test_clipboard.exe` | LINKS, rc=0 (29-check driver) |
| `tests/cpp_ai_check.cpp` + engines → `test_ai.exe` | LINKS, rc=0 (29-check driver) |
| `src/tsf/KeyFlowTextService.cpp` (compile-only) | FAILS, rc=1 — exactly the same 3 mingw header-gap errors as Milestone 3 (verified by counting `error:` lines: 3). The Milestone 4 wiring added no new mingw errors. |

The `.exe` files were NOT run here (no Wine in this VM) — they prove
the code links for Windows, not that it runs correctly. The TSF
service still needs a real MSVC + Windows SDK build, and the WPF app
still needs .NET. The two bugs the AI driver found in this milestone
(missing `<cwctype>`, capitalisation check) were fixed on Linux
before the cross-compile, so they never reached the Windows build.

## Milestone 5 (2026-12-07) — suggestion bar, expansion, statistics

Full re-run of every portable engine + driver, plus the new modules,
after the Milestone 5 wiring. All commands run from `project/` with
`x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra`.

| File | Result |
|---|---|
| `src/tsf/SuggestionBarModel.cpp` (compile-only) | PASS, rc=0, no warnings |
| `src/tsf/TextExpansion.cpp` (compile-only) | PASS, rc=0, no warnings |
| `src/tsf/Statistics.cpp` (compile-only) | PASS, rc=0, no warnings |
| `src/tsf/SuggestionBar.cpp` (compile-only, Windows-only UI) | PASS, rc=0 — **after fixing 2 real bugs** (below) |
| `src/tsf/DllMain.cpp` (compile-only) | PASS, rc=0, no warnings |
| `src/tsf/AiAssistant.cpp`, `ClipboardManager.cpp`, `PhoneticEngine.cpp`, `PredictionEngine.cpp` (compile-only) | PASS, rc=0, no warnings (re-run) |
| `tests/cpp_suggestion_check.cpp` + model → `test_suggestion.exe` | LINKS, rc=0 (18-check driver) |
| `tests/cpp_expansion_check.cpp` + engine → `test_expansion.exe` | LINKS, rc=0 (28-check driver) |
| `tests/cpp_statistics_check.cpp` + engine → `test_statistics.exe` | LINKS, rc=0 (11-check driver) |
| `src/tsf/KeyFlowTextService.cpp` (compile-only) | FAILS, rc=1 — **exactly the same 3 mingw header-gap errors** as Milestones 3–4 (counted: 3 `error:` lines). Before the brace fix below it failed with 36 errors — all of them a cascade from the one real bug. |

The `.exe` files were NOT run here (no Wine in this VM) — they prove
the code links for Windows, not that it runs correctly.

### Real bugs found and fixed by this attempt

Both would also have failed on MSVC — they are code bugs, not
mingw quirks. Fixed in this milestone:

9. **Missing closing brace in `OnTestKeyDown`** — the `else if
   (wParam == VK_TAB)` branch in `KeyFlowTextService.cpp` (added in
   Milestone 5 when the arrow/Enter-before-Backspace ordering was
   reworked) never closed its block, so the compiler saw every
   following `TextService::` method definition as a qualified-id
   inside a function body: 36 `error:` lines, ending in
   `expected '}' at end of input`. Adding the one `}` brought the
   file back to exactly the 3 known header-gap errors. This is the
   single most important find of this milestone: without the
   cross-compile, the service would have shipped uncompilable.
10. **`LoadCursorW(nullptr, IDC_ARROW)` does not compile** — in
    `SuggestionBar.cpp`, `IDC_ARROW` is an ANSI resource macro
    (`LPSTR`), not a wide string, so `LoadCursorW` rejects it; the
    first fix attempt (`MAKEINTRESOURCEW(IDC_ARROW)`) also fails
    because the macro is already a pointer. Fixed with the standard
    Win32 idiom `reinterpret_cast<LPCWSTR>(IDC_ARROW)`, which
    compiles on MSVC and mingw alike.

No new mingw errors were introduced by the Milestone 5 wiring
(arrow-key navigation, Enter accept, next-word bar, snippet
expansion, smart punctuation, statistics recording) once the brace
was fixed. The suggestion-bar window itself (`SuggestionBar.cpp`)
compiles under mingw — it is still **untested at runtime** (no
Windows here): window creation, painting, caret positioning and
`NOACTIVATE` behaviour are Windows-only and unverified.


## Milestone 6 (2026-12-07) — final code milestone

Full re-run of every portable engine + driver, plus the new modules.
All commands run from `project/` with
`x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra`.

| File | Result |
|---|---|
| `src/tsf/ClipboardMonitor.cpp` (compile-only) | PASS, rc=0, no warnings |
| `src/tsf/DpapiCrypto.cpp` (compile-only) | PASS, rc=0 (one mingw-only `#pragma comment` warning — MSVC consumes that pragma; not a code problem) |
| `src/tsf/SuggestionBar.cpp` (compile-only) | PASS, rc=0, no warnings |
| `src/tsf/ClipboardManager.cpp` (compile-only) | PASS, rc=0, no warnings |
| `src/tsf/KeyFlowTextService.cpp` (compile-only) | FAILS, rc=1 — **exactly the same 3 mingw header-gap errors** as Milestones 3–5 (counted: 3 `error:` lines) — **after fixing 1 real bug** (below) |
| `tests/cpp_clipboard_monitor_check.cpp` + ClipboardManager → `test_clip_monitor.exe` | LINKS, rc=0 (17-check driver) |
| `tests/cpp_phonetic_check.cpp` + PhoneticEngine → `test_phonetic.exe` | LINKS, rc=0 (re-run) |

The `.exe` files were NOT run here (no Wine in this VM) — they prove
the code links for Windows, not that it runs correctly.

### Real bug found and fixed by this attempt

11. **`std::ifstream` has no `std::wstring` constructor in mingw's
    libstdc++.** `TextService::ReloadSettings` opened
    `settings.json` with `std::ifstream in(_settingsPath)` where
    `_settingsPath` is a `std::wstring` — that compiles on MSVC
    (which has the wide overload) but fails under mingw with 2
    errors, taking the service from 3 to 5 error lines. Fixed by
    converting the path to UTF-8 narrow first
    (`NarrowUtf8(_settingsPath)`), which compiles on both. The
    service is back to exactly the 3 known header gaps. This is
    the kind of bug the cross-compile exists to catch before the
    Windows build.

## Milestone 7 (2026-12-07) — voice typing

Full re-run of every portable engine + driver, plus the new voice
modules. All commands run from `project/` with
`x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra`.

| File | Result |
|---|---|
| `src/tsf/VoiceTyping.cpp` (compile-only, portable pipeline) | PASS, rc=0, no warnings |
| `src/tsf/VoiceTypingWin.cpp` (compile-only, SAPI backend) | PASS, rc=0, no warnings — **after fixing 4 real errors** (below) |
| `tests/cpp_voice_check.cpp` + VoiceTyping + PhoneticEngine → `test_voice.exe` | LINKS, rc=0 (37-check driver) |
| `src/tsf/KeyFlowTextService.cpp` (compile-only) | FAILS, rc=1 — **exactly the same 3 mingw header-gap errors** as Milestones 3–6 (counted: 3 `error:` lines). The Milestone 7 wiring (voice shortcut, `OnVoiceResult`, settings reload, `Deactivate` stop) added no new mingw errors. |
| `src/tsf/DllMain.cpp`, `ClipboardMonitor.cpp`, `DpapiCrypto.cpp`, `SuggestionBar.cpp` (compile-only, re-run) | PASS, rc=0 (DpapiCrypto: the one mingw-only `#pragma comment` warning as before) |

The `.exe` files were NOT run here (no Wine in this VM) — they prove
the code links for Windows, not that it runs correctly. The SAPI
wrapper itself was never executed: no microphone, no speech pack,
no Windows here. A live dictation test is Test 6 in
`tests/acceptance-checklist.md`.

### Real bugs found and fixed by this attempt

All four are in the first draft of `VoiceTypingWin.cpp`, all four
would also have failed on MSVC — they are SAPI API mistakes, not
mingw quirks. The cross-compile is the only check that could have
caught them here (the Linux g++ build skips the whole file behind
`#ifdef _WIN32`).

12. **`ISpRecoContext` has no `GetEvent`.** The event source
    interface offers only the batched `GetEvents(ULONG, SPEVENT*,
    ULONG*)`. `DrainEvents` now fetches up to 16 events per call
    and loops until `fetched == 0`. Verified against mingw's
    `sapi53.h` (line 3787) before fixing.
13. **An LPARAM→pointer cast needs `reinterpret_cast`.**
    `static_cast<ISpRecoResult*>(event.lParam)` is a compile
    error in C++ (integer-to-pointer); `reinterpret_cast` is the
    correct cast for the `lParam` interface pointer.
14. **`ISpPhrase::GetText` takes five arguments.**
    The call `GetText(SP_GETDISPLAYATTRIBUTES, &pszText, nullptr)`
    does not exist — `SP_GETDISPLAYATTRIBUTES` is not a constant
    at all. The whole phrase is
    `GetText(SP_GETWHOLEPHRASE, SP_GETWHOLEPHRASE, TRUE, &pszText,
    nullptr)` (`SP_GETWHOLEPHRASE` = `SPPR_ALL_ELEMENTS` = -1,
    `sapi.h` line 84).
15. **The element type is `SPPHRASEELEMENT`, not
    `SPPHRASELEMENT`.** One missing E — `sapi53.h` line 5641.

## Milestone 8 (2026-12-07) — double-click installer (regression re-run)

No engine code changed in this milestone (installer automation
only), so this is a re-run of the full cross-compile to prove
nothing regressed. All commands run from `project/` with
`x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra`.

| File | Result |
|---|---|
| `src/tsf/PhoneticEngine.cpp`, `PredictionEngine.cpp`, `ClipboardManager.cpp`, `AiAssistant.cpp`, `SuggestionBarModel.cpp`, `SuggestionBar.cpp`, `TextExpansion.cpp`, `Statistics.cpp`, `ClipboardMonitor.cpp`, `VoiceTyping.cpp`, `VoiceTypingWin.cpp`, `DllMain.cpp` (compile-only) | PASS, rc=0, no warnings — except `DpapiCrypto.cpp`: rc=0 with the 1 known mingw-only `#pragma comment` warning |
| `src/tsf/KeyFlowTextService.cpp` (compile-only) | FAILS, rc=1 — **exactly the same 3 mingw header-gap errors** as Milestones 3–7 (verified same lines: `AdviseThreadMgrEventSink`, `AdviseKeyEventSink` 3-vs-4 args, `UnadviseThreadMgrEventSink`). No new errors, no new bugs. |
| Linux C++ drivers (g++, `-Wall -Wextra`, no warnings) | phonetic 91/91, prediction 26/26, clipboard 29/29, clipboard monitor 17/17, AI 29/29, suggestion 18/18, expansion 28/28, statistics 11/11, voice 37/37 — all 0 failures |

The `.exe` files were NOT run here (no Wine in this VM) — they prove
the code links for Windows, not that it runs correctly.

## Milestone 9 (2026-12-10) — MSVC errors fixed; the "header gaps" were real bugs

GitHub Actions run #4 (commit 37b6165, SDK 10.0.26100.0, VS 18)
failed Step 1 (msbuild `KeyFlowTSF.vcxproj`) in 55 seconds with
9 errors. Every one of them was a real code bug — including the
3 this file had called "mingw header gaps" since Milestone 3.
MSVC failed on the exact same 3 calls, which proves they were
never mingw gaps: the calls never existed in that form on
`ITfThreadMgr` / `ITfKeystrokeMgr` in the current SDK.

Full re-run of every TSF source, all commands from `project/`
with `x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra`:

| File | Result |
|---|---|
| `src/tsf/PhoneticEngine.cpp`, `PredictionEngine.cpp`, `ClipboardManager.cpp`, `AiAssistant.cpp`, `SuggestionBarModel.cpp`, `SuggestionBar.cpp`, `TextExpansion.cpp`, `Statistics.cpp`, `ClipboardMonitor.cpp`, `VoiceTyping.cpp`, `VoiceTypingWin.cpp`, `DllMain.cpp` (compile-only) | PASS, rc=0, no warnings — except `DpapiCrypto.cpp`: rc=0 with the 1 known mingw-only `#pragma comment` warning |
| `src/tsf/KeyFlowTextService.cpp` (compile-only) | **PASS, rc=0, no warnings** — first time the service has ever compiled for Windows anywhere. It went from 3 errors (M3–M8) → 1 error (the ambiguous-`IUnknown` base below) → rc=0. |
| `tests/cpp_phonetic_check.cpp` + engine → `test_phonetic.exe` | LINKS, rc=0 (91-check driver) |
| `tests/cpp_voice_check.cpp` + VoiceTyping + PhoneticEngine → `test_voice.exe` | LINKS, rc=0 (37-check driver) |
| `tests/cpp_clipboard_monitor_check.cpp` + ClipboardManager → `test_clip_monitor.exe` | LINKS, rc=0 (17-check driver) |

The `.exe` files were NOT run here (no Wine in this VM) — they
prove the code links for Windows, not that it runs correctly.
The MSVC build itself is still unproven: only the next GitHub
run settles that.

### Real bugs found and fixed by this attempt

16. **Thread-manager sink via `ITfSource` (MSVC C2039 x2).**
    `ITfThreadMgr::AdviseThreadMgrEventSink` /
    `UnadviseThreadMgrEventSink` do not exist. The documented
    pattern is `QueryInterface(IID_ITfSource)` then
    `AdviseSink(IID_ITfThreadMgrEventSink, sink, &cookie)` and
    `UnadviseSink(cookie)` in `Deactivate`. This was the first
    of the "3 mingw header gaps" — it was a code bug all along.
17. **Key-event sink takes 3 arguments (MSVC C2660 x2).**
    `AdviseKeyEventSink(TfClientId, ITfKeyEventSink*, BOOL)` —
    no cookie; `UnadviseKeyEventSink` takes the client id.
    Fixed in `Activate` and `Deactivate`; the dead
    `_keyEventSinkCookie` field was removed from the header.
    This was the second "mingw header gap".
18. **`std::towlower` / `std::iswupper` / `std::towupper` are
    not members of `std` (MSVC C2039 x3).** `PhoneticEngine.cpp`
    and `PredictionEngine.cpp` had no `<cwctype>` include at
    all. Both now include it and use the global `::towlower` /
    `::iswupper` / `::towupper`. The same sweep converted every
    other `std::` wide-char call in the tree
    (`AiAssistant.cpp`, `TextExpansion.cpp`, `VoiceTyping.cpp` —
    16 call sites total); a grep now finds zero `std::towlower`
    / `std::towupper` / `std::isw*` in `src/` or `tests/`.
19. **`sphelper.h` pulls in ATL (MSVC C1083).** `VoiceTypingWin.cpp`
    included it for `SpEnumTokens`; ATL (`atlbase.h`) is not
    installed on the GitHub runner. Token enumeration now uses
    only `sapi.h`: `CoCreateInstance(CLSID_SpObjectTokenCategory)`
    → `SetId(SPCAT_RECOGNIZERS, FALSE)` →
    `EnumTokens(attr, nullptr, &pEnum)`. No ATL install step.
    `sapi.lib` stays in the vcxproj.
20. **Wide-character constant C4066.** `VoiceTyping.cpp:49`
    compared a `wchar_t` against a raw Bengali danda in a wide
    character literal (`L'।'`), which MSVC reads as a
    multi-character constant (the file is UTF-8 without a BOM).
    Fixed with `L'\u0964'`, the same idiom `TextExpansion.cpp`
    already uses. No warning silenced.
21. **Ambiguous `IUnknown` base (found by the mingw re-run).**
    After fix #16, mingw failed with one new error: `this` is
    ambiguous because `TextService` inherits `IUnknown`
    through four TSF interfaces. The sink is now passed as
    `static_cast<ITfThreadMgrEventSink*>(this)`. This is the
    kind of error the cross-compile exists to catch before the
    Windows build — it would also have failed on MSVC.
22. **`/utf-8` added to the vcxproj (runtime correctness).**
    Every source file is UTF-8 and the phonetic engine's
    Bengali tables are wide-string literals; without `/utf-8`
    MSVC reads them in the system code page and the tables
    come out as mojibake at runtime even though they compile.
    Added to both the Debug and Release `ClCompile` blocks.

### Correction to the Milestone 3–8 record

The "Remaining errors — mingw header gaps, NOT code bugs"
section above is wrong for the 3 service errors and is
withdrawn for them: MSVC failed on the identical calls, and
the fixed code compiles under mingw too. The lesson recorded
here: a call missing from mingw's headers is not proof the
call exists in the SDK — check the documented interface
(`ITfSource`, the 3-arg key-event sink) instead of assuming
the SDK has the method. The service now compiles under mingw
(rc=0); the WPF app still needs .NET, and no Windows runtime
test has happened yet.

## Milestone 10 (2026-12-10) — C# fixes, no C++ change

No C++ code changed in this milestone (C# syntax fixes only),
so this is a re-run of the full cross-compile to prove nothing
regressed. All commands run from `project/` with
`x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra`.

| File | Result |
|---|---|
| All 14 TSF sources (compile-only) | PASS, rc=0, 0 errors — except `DpapiCrypto.cpp`: rc=0 with the 1 known mingw-only `#pragma comment` warning |
| Linux C++ drivers (g++, `-Wall -Wextra`, no warnings) | phonetic 91/91, prediction 26/26, clipboard 29/29, clipboard monitor 17/17, AI 29/29, suggestion 18/18, expansion 28/28, statistics 11/11, voice 37/37 — all 0 failures |
