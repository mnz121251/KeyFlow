# KeyFlow — PROJECT_STATUS.md

Last updated: 2026-12-10 (Milestone 12 — explicit usings in all C# files, v1.1.0).
User decision: TSF-first, not Keyman-first (2026-12-07 07:17 Dhaka).
Target: Windows 10 64-bit.

> **User constraint (2026-12-07, updated 11:36):** Minhaz vai does
> not know coding and will NOT build anything himself. He WILL
> final-test by installing: "সব কাজ হয়ে গেলে আমায় ইনস্টলার
> অপশন লাগিয়ে দিও। ডাবল ক্লিকে ইনস্টল করবো" — give him an
> installer option; he will install by double-click. So the
> Windows build must be done *for* him (GitHub Actions runner
> or a Windows PC with Visual Studio — Milestone 8), and he is
> only handed a Setup exe + `docs/INSTALLER.md`. Work continues
> autonomously; ask only for special permission.

## Status key

- **COMPLETE** — passed the acceptance checklist on a real Windows 10
  PC. Nothing in this file is COMPLETE yet.
- **CODE-COMPLETE, NOT TESTED ON WINDOWS** — source written on Linux,
  not compiled, not run on Windows. This is the honest status of most
  of Milestone 1.
- **VERIFIED ON LINUX** — actually run and checked on this Linux VM.
- **NOT STARTED** — no code yet.

## Milestone 1 — what was done (2026-12-07)

| Item | Status | Evidence |
|---|---|---|
| Environment inspection | VERIFIED ON LINUX | Linux 7.0.0-44-generic, x86_64. g++ 13.3.0, gcc, cmake, make, Python 3.12.3 present. clang, dotnet, wine, MSVC, Windows SDK, windows.h all ABSENT. Conclusion: TSF/C#/WPF code cannot be compiled or tested here. |
| Architecture decision record | CODE-COMPLETE, NOT TESTED ON WINDOWS | `docs/ARCHITECTURE.md` — C++ TSF + C# WPF, SQLite (v2), JSON, DPAPI, Inno Setup; WPF-over-WinUI 3 rationale; 7 technical risks listed. |
| Bengali phonetic table (JSON) | VERIFIED ON LINUX | `src/common/phonetic/bengali_phonetic.json` v1.1.0 (Milestone 2): **334 Bengali words** (was ~60), **143 English corrections** (was 19), 31 fuzzy variants, consonants, conjuncts, vowels, digits. |
| Phonetic engine (Python twin) | VERIFIED ON LINUX | `src/common/phonetic/phonetic.py` — **53/53 self-checks PASS** on 2026-12-07 (Milestone 2; was 9/9 in Milestone 1): original examples ami->আমি, kh->খ, ng->ং, taim->টাইম, time->টাইম (bn), taim->Time, tiem->time, teh->the (en), bangla->বাংলা, plus 40 Milestone 2 examples and 4 inherent-vowel checks (`shokti`->শক্তি, `kosto`->কষ্ট, `mon`->মন, `koto`->কত). Also verified: `kemon acho` -> কেমন আছো, `ami tumi` -> আমি তুমি. |
| Fuzzy rules documented | VERIFIED ON LINUX | `src/common/phonetic/fuzzy_rules.md` — lookup order, taim/time table, English correction rules. |
| TSF text service (C++) | CODE-COMPLETE, NOT TESTED ON WINDOWS | `src/tsf/KeyFlowTextService.h/.cpp`, `DllMain.cpp`, `KeyFlowTSF.vcxproj`. Real COM/TSF surface: activation, key sink, composition, edit sessions, Ctrl+Space switch, roman-buffer backspace. Not compiled (no MSVC here). |
| Phonetic engine (C++) | CODE-COMPLETE, NOT TESTED ON WINDOWS | `src/tsf/PhoneticEngine.h/.cpp` — mirrors the Python twin. Note (Milestone 1): the C++ JSON reader parsed flat string maps only; `fuzzy_variants` (string->array) was NOT parsed in C++ v1. **Fixed in Milestone 2** (`ParseStringArrayMap`, verified 25/25 on Linux — see Milestone 2 table). |
| Settings app (C# WPF) | CODE-COMPLETE, NOT TESTED ON WINDOWS | `src/app/` — .csproj, App, MainWindow (language, prediction, correction, theme, Save), Settings.cs (JSON, atomic save), ThemeManager.cs. Not compiled (no .NET SDK here). |
| Installer (Inno Setup) | CODE-COMPLETE, NOT TESTED ON WINDOWS | `installer/keyflow.iss` — registers/unregisters the IME with regsvr32, installs DLL + JSON + settings app. Unsigned (see Known issues). |
| Acceptance checklist | CODE-COMPLETE, NOT TESTED ON WINDOWS | `tests/acceptance-checklist.md` — 5-point test, results log empty (NOT TESTED). |
| Windows build guide | CODE-COMPLETE, NOT TESTED ON WINDOWS | `build/WINDOWS_BUILD.md` — exact VS/SDK/.NET versions, GUID step, msbuild/dotnet commands, regsvr32 steps, troubleshooting table. |

## Milestone 2 — what was done (2026-12-07)

| Item | Status | Evidence |
|---|---|---|
| GUIDs replaced with real ones | CODE-COMPLETE, NOT TESTED ON WINDOWS | Class `03C06D6B-BD4E-4DE3-81FA-12EAFF0CAFDE`, profile Bn `8CA7C845-5A59-4817-AD15-79EA84BD5F8F`, profile En `03A154BC-D331-4A08-8517-A672CC05AC03`, project `CAD7005C-1A43-45A6-9387-534BB1F33CF8`, installer AppId `B12183D5-5F6C-40A1-AD18-8967293DA984`. Recorded in `build/WINDOWS_BUILD.md` step 2; do NOT regenerate per rebuild. No old placeholder GUID remains in code or installer (verified by grep). |
| Input-scope check (`IsSensitiveField`) | CODE-COMPLETE, NOT TESTED ON WINDOWS | `src/tsf/KeyFlowTextService.cpp` now queries `ITfInputScope` on the context (no edit cookie needed — the Milestone 1 claim otherwise was wrong). Sensitive scopes: password, private, URL, e-mail username/SNN, file path/pattern, telephone. Conservative fallback: scope unknown → treat as sensitive, skip correction. Trade-off recorded: hosts without an input scope (plain Notepad) get no English correction in v1. |
| C++ fuzzy-array JSON parsing | VERIFIED ON LINUX | `PhoneticEngine.cpp`: new `ParseStringArrayMap` parses `fuzzy_variants` (string -> string[]). Verified by compiling the engine on Linux: `tests/cpp_phonetic_check.cpp` → **25/25 PASS** (see `tests/cpp_phonetic_check.md`), including fuzzy-only spellings (`tyme`, `kamon`, `skool`, `bazar`, `tme`, `dhakha`) that Milestone 1's C++ reader could not parse. No compiler warnings (`-Wall -Wextra`). |
| Phonetic dictionary expansion | VERIFIED ON LINUX | `bengali_phonetic.json` v1.1.0: **334 Bengali words** (was 59), **143 English corrections** (was 19), **31 fuzzy variants** (was 15). JSON valid. Python twin: **53/53 PASS** (9 original + 40 Milestone 2 + 4 inherent-vowel checks). |
| Composition / backspace review | CODE-COMPLETE, NOT TESTED ON WINDOWS | 3 real bugs fixed in `KeyFlowTextService.cpp` (see `docs/ARCHITECTURE.md` §4, Milestone 2 review): (1) space/enter now commits word + separator in ONE edit session via new `CommitBufferWithSeparator` (old two-session path could reorder); (2) `OnTestKeyDown` now eats Backspace/Space/Return/Escape only while a composition is in progress; (3) `_pContext` reference leak fixed (released in `EndComposition`, `CommitBufferWithSeparator`, `OnCompositionTerminated`). Conjuncts verified via twin: `kkh`→ক্ষ, `kk`→ক্ক, `kt`→ক্ত, `tr`→ত্র, `st`→স্ত. Inherent-vowel finding: `shokti`→শোক্তি was wrong — fixed with 16 dictionary entries (`shokti`→শক্তি, `kosto`→কষ্ট, `mon`→মন, `koto`→কত, …). Full Avro rule table for arbitrary unseen words is still Phase 3 work. |

## Milestone 3 — what was done (2026-12-07)

### Part A — full Avro rule table (phonetic engine)

| Item | Status | Evidence |
|---|---|---|
| Avro rule table (Python + C++ twins) | VERIFIED ON LINUX | `src/common/phonetic/phonetic.py` **119/119 PASS** (was 53/53); C++ check **91/91 PASS, no warnings** (was 25/25). Case-sensitive tokenisation (`Taka`→টাকা, `poRa`→পড়া), initial `a`=আ, inherent-`o` drop (lowercase `o` before a consonant, `ো` only before a vowel/end; capital `O` always ো), reph vs ra-phala, `ng` → ঙ/ং by following token, `y` → ্য/য়/য, `w` → ্ব/ও, `H` → ঃ, trailing `.` → ।, Bengali digits. Documented in `src/common/phonetic/avro_rules.md`. |
| Dictionary overrides for অ/ও ambiguity | VERIFIED ON LINUX | `bengali_phonetic.json` v1.2.0: **341 Bengali words** (was 334). Added in this milestone: `bhalobasha`→ভালোবাসা, `dowa`→দোয়া (rules give ভালবাশা / দওা — no rule can resolve অ vs ও from roman spelling alone, so the dictionary is the mechanism, as in real Avro). Earlier overrides kept: `chokh`, `dokan`, `kormo`, `shona`, `shobai`, `prithibi`, `hawa`. |
| Bugs found in verification | VERIFIED ON LINUX | 2 fixed: `suggest()` lowercased before the character fallback (destroying case info); after `y`→য় / `w`→ও the pending state must stay True so a following vowel takes its sign (`biye`→বিয়ে). Documented ambiguity: `kri` (ক্রিয়া vs কৃষ্ণ) — table takes ra-phala; কৃ-words use `rri` (`krriShN`→কৃষ্ণ) or dictionary. |

### Part B — offline prediction + auto-correction engine

| Item | Status | Evidence |
|---|---|---|
| Prediction engine (Python + C++ twins) | VERIFIED ON LINUX | `src/common/prediction/prediction.py` **38/38 PASS**; C++ driver `tests/cpp_prediction_check.cpp` **26/26 PASS, no warnings**. Data: `word_frequency.json` (85 Bengali + 76 English words, 20 Bengali + 17 English bigrams). Ranking: personal-dictionary words first (by times learned), then frequency, then alphabetical; bigrams keep stored order; no-bigram falls back to top-frequency words. |
| Personal dictionary learning | VERIFIED ON LINUX | `learn_word` persists to `personal_dictionary.json` (shipped file still empty; tests learn into temp copies only). A learned rare word outranks a frequent word (verified: learned `tomorrow` outranks `the`; learned `shokal` outranks `সালাম`). |
| Correction + undo + sensitive guard | VERIFIED ON LINUX | English corrections (`taim`→`Time`, `tiem`→`time`), Bengali transliteration, `sensitive=True` returns input unchanged in both modes, `undo_last()` restores the original and clears. No external AI involved — fully offline. |
| TSF wiring | NOT STARTED | The engine exists and is tested, but nothing calls it from the live text service yet: no suggestion-bar display, no keyboard accept, no `Correct`/`UndoLast` hook into real typing, and no caller decides `sensitive=true` from a real edit control. That wiring is the next milestone after the Windows build. |

### Part C — WPF settings app, all 13 pages

| Item | Status | Evidence |
|---|---|---|
| Settings app (13 pages) | CODE-COMPLETE, NOT TESTED ON WINDOWS | Home, Keyboard, Language, Theme, Prediction, Correction, Clipboard, AI Assistant, Dictionary, Shortcuts, Statistics, Update, About. Every control loads from / saves to `AppSettings` (29 properties, atomic JSON save, Export/Import). Validation: `src/app/validate.py` **PASS** — both XAML files parse, 67 `x:Name`s, zero unreferenced, zero missing, 15/15 event handlers defined. Details: `src/app/VALIDATION.md`. |
| API key storage (DPAPI) | CODE-COMPLETE, NOT TESTED ON WINDOWS | New `Dpapi.cs` (`CryptProtectData`/`CryptUnprotectData` P/Invoke, all failure paths return null, never throws); "Save API key" writes `%AppData%\KeyFlow\ai_key.bin` and sets `AiApiKeySet`; on failure it stores nothing and shows an error. |
| Honest v2 banners | CODE-COMPLETE, NOT TESTED ON WINDOWS | Clipboard and AI pages say plainly the feature arrives in v2 and only its settings are saved now. Statistics show "0 so far" (no fake numbers). |
| Icon-line fix | CODE-COMPLETE, NOT TESTED ON WINDOWS | `.csproj` referenced `Assets\keyflow.ico` but no `Assets` folder exists — the line was removed so the first Windows build does not fail on a missing file. |

### Cross-compile verification (mingw-w64) — the milestone's biggest find

| Item | Status | Evidence |
|---|---|---|
| mingw-w64 installed | VERIFIED ON LINUX | `sudo apt-get update` (72.4 MB) + `apt-get install -y mingw-w64` → g++-mingw-w64 13.2.0, `x86_64-w64-mingw32-g++ (GCC) 13-win32`, `windows.h` present. Full log: `build/CROSS_COMPILE.md`. |
| Portable engines compile for Windows | VERIFIED ON LINUX | `PhoneticEngine.cpp` rc=0, `PredictionEngine.cpp` rc=0, both phonetic (91-check) and prediction (26-check) drivers LINK to Windows `.exe` files, rc=0, no warnings. The `.exe`s were not run (no Wine here) — linking proves the code builds for Windows, not that it runs correctly. |
| DllMain.cpp compiles for Windows | VERIFIED ON LINUX | rc=0 after the missing `#endif` fix (below). |
| 8 real bugs found and fixed | VERIFIED ON LINUX | All would also have failed on MSVC: (1) duplicate `Suggestion` struct (deleted from `KeyFlowTextService.h`); (2) `TF_CLIENTID_NULL` undeclared (guarded define added); (3) EditSession destructor `override` (ITfEditSession has no virtual dtor); (4) `ITfContext::StartComposition` does not exist — now via `ITfContextComposition` QueryInterface; (5) `DllMain.cpp` unterminated `#ifdef _WIN32`; (6) `RegisterProfile` called with 11 args, takes 12 (added `dwFlags`, and `bEnabledByDefault` 0→TRUE so the profile is usable after install); (7) wrong `InputScope` names (`IS_EMAIL_SNN`, `IS_FILE_FULL_PATH`, `IS_FILE_PATTERN`, `IS_TELEPHONE` do not exist in the current enum — replaced with current names); (8) ClassFactory non-virtual destructor. |
| TSF service still does not compile | CODE-COMPLETE, NOT TESTED ON WINDOWS | `KeyFlowTextService.cpp` fails under mingw with exactly 3 errors, all mingw header gaps (see Known issues #9): `AdviseThreadMgrEventSink` / `UnadviseThreadMgrEventSink` missing from mingw's `msctf.h`, and mingw's `AdviseKeyEventSink` takes 3 args vs MSVC's 4. The code keeps the documented MSVC forms. Only a VS2022 + Windows SDK build settles it. |

## Milestone 4 — what was done (2026-12-07)

### Part A — prediction wired into the TSF service

| Item | Status | Evidence |
|---|---|---|
| Suggestion list in the composition path | CODE-COMPLETE, NOT TESTED ON WINDOWS | `KeyFlowTextService.h/.cpp`: `RefreshSuggestions()` rebuilds `_suggestions` after every buffer change — transliteration candidate first, then prediction completions (personal first, then frequency), de-duplicated, max 5. Exposed read-only via `GetCurrentSuggestions()` for the future suggestion bar (no bar UI yet — Phase 5). |
| Keyboard accept (Tab / Ctrl+1..5) | CODE-COMPLETE, NOT TESTED ON WINDOWS | Tab accepts the top suggestion; Ctrl+1..5 accept a numbered one. Plain digit keys still type digits (using them for accept would break numbers). `OnTestKeyDown` eats Tab only while a suggestion list is showing, so Tab otherwise reaches the host untouched. Accepting learns the word (explicit user approval). |
| Correct / UndoLast on commit | CODE-COMPLETE, NOT TESTED ON WINDOWS | Commits now go through `PredictionEngine::Correct` via new `CorrectWord()` (one `IsSensitiveField` query per commit; English corrections table, Bengali transliteration). A changed word records undo state; Ctrl+Z runs a new `ReplaceLastWord` edit session (range shifted back over separator + word, original text restored). `EndComposition` and `CommitBufferWithSeparator` share one commit path (`CommitTextWithSeparator`) so word commits and suggestion accepts cannot reorder. |
| Next-word context kept | CODE-COMPLETE, NOT TESTED ON WINDOWS | `_prevWords` (last 2 committed roman words) is maintained on every commit for Phase 5 next-word candidates; not yet displayed. |
| No new mingw errors from the wiring | VERIFIED ON LINUX | `KeyFlowTextService.cpp` under mingw fails with exactly the same 3 header-gap errors as Milestone 3 (counted: 3 `error:` lines) — the wiring added none. |

### Part B — clipboard manager core

| Item | Status | Evidence |
|---|---|---|
| Clipboard core (3 twins, same semantics) | VERIFIED ON LINUX | Python `src/common/clipboard/clipboard.py` **34/34 PASS** (incl. 3 SQLite schema checks); C++ `src/tsf/ClipboardManager.h/.cpp` **29/29 PASS, no warnings** (`tests/cpp_clipboard_check.cpp`); C# `src/app/ClipboardStore.cs` (JSON persistence, same format). Rules: sensitive/empty never stored; pinned first then newest; search case-insensitive; filter by kind/pinned/category; purge + max-items eviction never touch pinned items. |
| SQLite schema | VERIFIED ON LINUX | `src/common/clipboard/schema.sql` — created in a real in-memory SQLite database by the Python self-check; insert/search/pin/update all verified. It is the Phase 6 migration target for the Windows store; v1 uses the JSON format so the logic is testable on Linux. |
| Settings-app wiring | CODE-COMPLETE, NOT TESTED ON WINDOWS | Clipboard page now has a real history list: search box, list, Pin/Delete/Clear/Refresh buttons, status text — all acting on the `ClipboardStore` (`MainWindow.xaml.cs`). Home page shows the real stored-item count. No fake buttons. |
| Live clipboard monitoring | NOT STARTED | Watching the Windows clipboard (`AddClipboardFormatListener`) is the Phase 6 follow-up. The UI says so plainly; the store is built, the watcher is not. |

### Part C — AI writing assistant abstraction

| Item | Status | Evidence |
|---|---|---|
| AI abstraction (3 twins, same behaviour) | VERIFIED ON LINUX | Python `src/common/ai/ai_assistant.py` **30/30 PASS**; C++ `src/tsf/AiAssistant.h/.cpp` **29/29 PASS, no warnings** (`tests/cpp_ai_check.cpp`); C# `src/app/AiAssistant.cs` with an offline test panel in the settings app (input, action picker, Run offline, result + disclosure). Offline only: grammar fix, tone rewrites, extractive summarise, mechanical expand, word-by-word translation (untranslated words listed), template replies, dictionary explanations. |
| External-request gate | VERIFIED ON LINUX | `PrepareExternal` builds the request (endpoint, disclosure, key redacted) and returns it pending, never sent; `Approve` returns sent=false in this milestone (HTTP client is Phase 7) and says so in its disclosure. No-provider / no-key raise. No `HttpClient` usage anywhere in the C# file (the word appears only in a comment saying there is deliberately none). No API key is embedded, logged or passed around — DPAPI only (`Dpapi.cs`). |
| Bugs found by the AI driver | VERIFIED ON LINUX | 2 real bugs, both would have failed on MSVC too: (1) missing `<cwctype>` include for `std::towlower`/`std::towupper` (compile error); (2) `ReplaceWords` capitalised EVERY replacement — the check was "is a letter" instead of "is uppercase" ("don't" became "Do not"). Both fixed in the phrase and single-word paths. The same bug class was checked in the Python twin (its check is `isupper()` — correct). |
| Project-file fix | CODE-COMPLETE, NOT TESTED ON WINDOWS | `PredictionEngine.cpp` was never listed in `KeyFlowTSF.vcxproj` — the MSVC build would have linked without the prediction engine even though the service calls it. It, `ClipboardManager.cpp` and `AiAssistant.cpp` are now listed. |

### Cross-compile verification (Milestone 4)

| Item | Status | Evidence |
|---|---|---|
| New portable engines compile for Windows | VERIFIED ON LINUX | mingw-w64: `ClipboardManager.cpp` rc=0, `AiAssistant.cpp` rc=0, both check drivers LINK to Windows `.exe` files, rc=0, no warnings. `.exe`s not run (no Wine) — linking proves the code builds for Windows, not that it runs correctly. Full log appended to `build/CROSS_COMPILE.md`. |
| TSF service still does not compile under mingw | CODE-COMPLETE, NOT TESTED ON WINDOWS | Same 3 header gaps as Milestone 3 (see Known issues #9). The Milestone 4 wiring added no new mingw errors. Only a VS2022 + Windows SDK build settles it. |

## Milestone 5 — what was done (2026-12-07, Phase 5/8/9)

### Part A — suggestion bar (on-screen candidate window)

| Item | Status | Evidence |
|---|---|---|
| Suggestion-bar model (portable) | VERIFIED ON LINUX | `src/tsf/SuggestionBarModel.h/.cpp` + Python twin `src/common/suggestion/suggestion_bar.py` — **18/18 PASS** both (`tests/cpp_suggestion_check.cpp`). Completions + next-word merge, de-dup, cap 5, wrap-around Up/Down, accept, hide. |
| Suggestion-bar window (Windows-only) | CODE-COMPLETE, NOT TESTED ON WINDOWS | `src/tsf/SuggestionBar.h/.cpp` — `WS_POPUP`, topmost, tool-window, `NOACTIVATE`, GDI paint, numbered candidates, highlight. Positioned via `GetCaretPos` — exact-extent positioning needs an edit cookie `OnKeyDown` does not have, so it is a Phase 6 improvement. Compiles under mingw (rc=0) after fixing the `IDC_ARROW` bug (see cross-compile table); never created or shown on Windows. |
| TSF wiring | CODE-COMPLETE, NOT TESTED ON WINDOWS | Arrow keys move the highlight (eaten only while the bar is visible — ordering fixed so the check precedes the Backspace/Space/Return branch, since the next-word bar can be visible with an empty buffer), Enter accepts the highlighted suggestion while the bar is visible, Tab / Ctrl+1..5 as before, Escape / language-toggle / Deactivate hide the bar. Next-word candidates after a commit via `RefreshNextWordSuggestions` from `_prevWords` (`SuggestNext`). |
| Cross-compile catch | VERIFIED ON LINUX | The Milestone 5 cross-compile found a missing `}` in `OnTestKeyDown` (the `VK_TAB` branch) that made the service fail with 36 errors; fixed, back to exactly the 3 known header gaps. Also fixed `LoadCursorW`/`IDC_ARROW` in the bar. See `build/CROSS_COMPILE.md` (bugs #9–#10). |

### Part B — Phase 8 personalisation (WPF settings app, now 14 pages)

| Item | Status | Evidence |
|---|---|---|
| Themes & personalisation | CODE-COMPLETE, NOT TESTED ON WINDOWS | Light/dark, accent colours, fonts, adjustable suggestion-bar opacity — `ThemeManager` gained `FontFamilies` and `EffectiveAccent()`; `Settings.cs` gained 15 Phase 8 / statistics properties (incl. `FontFamily`, `CustomAccentHex`, `SuggestionBarOpacity`, `BengaliSmartPunctuation`). Every control loads from / saves to `AppSettings` (44/44 properties). |
| Custom shortcuts manager | CODE-COMPLETE, NOT TESTED ON WINDOWS | `ShortcutValidator.cs` (modifier + key format, duplicate rejection); Shortcuts page controls wired to settings. |
| Text expansion / snippets | VERIFIED ON LINUX (logic); UI CODE-COMPLETE, NOT TESTED ON WINDOWS | Portable engine + Python twin **28/28 PASS** both (`tests/cpp_expansion_check.cpp`); data `src/common/expansion/emoji.json` (24 emoji + 16 symbols + 11 Unicode entries), `snippets.json` (8 snippets, 6 phrases). C# `SnippetsStore.cs`, `EmojiData.cs` wired to the new Snippets page (14th page, between Shortcuts and Statistics). TSF snippet expansion is gated by `_learnFromTyping` / sensitive-field check. |
| Emoji / symbol / Unicode picker | CODE-COMPLETE, NOT TESTED ON WINDOWS | Emoji picker shortcut + Unicode picker toggle in settings; picker data shipped (`emoji.json`); picker UI is the Snippets page controls — no separate floating picker window yet. |
| Smart punctuation | CODE-COMPLETE, NOT TESTED ON WINDOWS | Bengali smart punctuation applied on commit when enabled (`BengaliSmartPunctuation`); trailing `.` → । already in the Avro table. |
| Settings validation | VERIFIED ON LINUX | `src/app/validate.py` **PASS** — 14 pages, 113 `x:Name`s, 37 event handlers, 44/44 settings properties. Details: `src/app/VALIDATION.md` (Milestone 5 addendum). |

### Part C — statistics and typing insights

| Item | Status | Evidence |
|---|---|---|
| Statistics engine (portable) | VERIFIED ON LINUX | `src/tsf/Statistics.h/.cpp` + Python twin `src/common/statistics/statistics.py` — **11/11 PASS** both (`tests/cpp_statistics_check.cpp`). 8 counters, JSON persistence, corrupt/negative/unknown-field handling. |
| Wired to real events | CODE-COMPLETE, NOT TESTED ON WINDOWS | Counters increment only on real events in the TSF service: words typed (on commit), corrections made (only when a word actually changed), predictions accepted, words learned, suggestions shown (only on newly-visible lists), snippets expanded. No fake numbers anywhere. |
| Clear-data control | CODE-COMPLETE, NOT TESTED ON WINDOWS | `StatisticsStore.cs` wired to the Statistics page; clear-data control resets the counters. Statistics can be disabled entirely (`StatisticsEnabled`). |

### Part D — Phase 9 privacy / security pass

| Item | Status | Evidence |
|---|---|---|
| Privacy inventory + review | VERIFIED ON LINUX (review) | `docs/PRIVACY.md` (data inventory table) and `docs/SECURITY_REVIEW_M5.md` written. Clean checks: no network code anywhere (only a comment in `AiAssistant.cs` saying there is deliberately no `HttpClient`), no typed-text logging, no plain-text secrets, DPAPI-only API key, atomic settings writes. |
| Findings fixed in this milestone | VERIFIED ON LINUX (review) | F1 — `Settings.Import()` now forces `TelemetryEnabled=false` (an imported settings file could previously re-enable telemetry); F2 — learning is now gated by "Learn from my typing" (`_learnFromTyping`); F5 — snippet expansion ran before the sensitive-field check (fixed — `IsSensitiveField` is now queried once per commit and both branches use it); F6 — clipboard plain-text disclosure added to the Clipboard page; F4 — `__pycache__` removed, `.gitignore` added. |
| Open privacy items | CODE-COMPLETE, NOT TESTED ON WINDOWS | O3 — clipboard history is plain JSON, not DPAPI-encrypted (PRIVACY.md limit #1; encryption is a follow-up, sensitive items are excluded by rule); O4 — no runtime audit yet (needs a Windows run with a network monitor to prove nothing leaves the machine). |
| Telemetry | CODE-COMPLETE, NOT TESTED ON WINDOWS | Telemetry defaults OFF; no telemetry code exists in the TSF DLL or the settings app — the setting is a switch with nothing behind it yet, and Import() cannot turn it on (F1). |

### Part E — packaging prep (0.5.0)

| Item | Status | Evidence |
|---|---|---|
| Installer | CODE-COMPLETE, NOT TESTED ON WINDOWS | `installer/keyflow.iss` bumped to **0.5.0**; now ships `word_frequency.json`, `personal_dictionary.json`, `emoji.json`, `snippets.json` alongside the existing files. Unsigned (Known issue #7). |
| Project file | CODE-COMPLETE, NOT TESTED ON WINDOWS | `KeyFlowTSF.vcxproj` lists all new files (`SuggestionBarModel`, `SuggestionBar`, `TextExpansion`, `Statistics`, plus Milestone 4's engines). |
| Build docs | VERIFIED ON LINUX | `build/WINDOWS_BUILD.md` updated to 0.5.0; `build/CROSS_COMPILE.md` updated with the full Milestone 5 re-run (all engines compile + link, service back to exactly 3 header gaps, bugs #9–#10 fixed). About text updated to "KeyFlow 0.5.0 (Phase 5/8/9, Milestone 5)". |

### Full test re-run (Milestone 5, 2026-12-07)

| Suite | Result |
|---|---|
| Python phonetic | **119/119 PASS** |
| Python prediction | **38/38 PASS** |
| Python clipboard | **34/34 PASS** (incl. SQLite schema) |
| Python AI | **30/30 PASS** |
| Python suggestion bar | **18/18 PASS** |
| Python text expansion | **28/28 PASS** |
| Python statistics | **11/11 PASS** |
| WPF `validate.py` | **PASS** (14 pages, 113 x:Names, 37 handlers) |
| C++ phonetic (Linux) | **91/91 PASS**, no warnings |
| C++ prediction (Linux) | **26/26 PASS**, no warnings |
| C++ clipboard (Linux) | **29/29 PASS**, no warnings |
| C++ AI (Linux) | **29/29 PASS**, no warnings |
| C++ suggestion bar (Linux) | **18/18 PASS**, no warnings |
| C++ text expansion (Linux) | **28/28 PASS**, no warnings |
| C++ statistics (Linux) | **11/11 PASS**, no warnings |
| mingw cross-compile | All 10 TSF sources rc=0 except the service (exactly 3 known header gaps); 3 new check drivers LINK to Windows `.exe` files |

## Milestone 6 — what was done (2026-12-07, FINAL code milestone, v1.0.0)

### Part A — Phase 6: live clipboard monitoring + exact caret positioning + settings watcher

| Item | Status | Evidence |
|---|---|---|
| Live clipboard monitoring | CODE-COMPLETE, NOT TESTED ON WINDOWS | `src/tsf/ClipboardMonitor.h/.cpp` — message-only window, `AddClipboardFormatListener`, `WM_CLIPBOARDUPDATE`, CF_UNICODETEXT (CF_TEXT fallback), UTF-8 conversion, de-duplication of repeat notifications, images not captured in v1. Wired into the service: `Activate` starts it (failure is not fatal), `Deactivate` stops it, copies go through `OnClipboardText` -> `ClipboardManager::Add` with the store's pin/retention/max rules. Compiles under mingw (rc=0, no warnings). Never received a real copy on Windows. |
| Monitor rules (shared) | VERIFIED ON LINUX | `ClipboardManager::ClassifyKind` / `ShouldStore` + Python twin (`classify_kind` / `should_store`): URL -> "link", else "text"; sensitive/empty/unknown-kind never stored. Python `clipboard.py` **44/44 PASS**; C++ driver `tests/cpp_clipboard_monitor_check.cpp` **17/17 PASS, no warnings**. |
| Exact caret positioning | CODE-COMPLETE, NOT TESTED ON WINDOWS | `SuggestionBar::ShowAtPosition` (new) + service `RequestCaretRect` / `DoEdit` op 4 (`ITfContextView::GetTextExt` in a read-only edit session). The bar uses the exact rectangle when available; `GetCaretPos` remains the fallback for the first show and hosts with no extent. Compiles under mingw (rc=0). Never shown on Windows. |
| Settings watcher (Known issue #19 — FIXED) | CODE-COMPLETE, NOT TESTED ON WINDOWS | `TextService::ReloadSettings` / `ReloadSettingsIfChanged` — re-reads `%AppData%\KeyFlow\settings.json` on Activate and on focus (timestamp check, not per keystroke). Minimal focused readers for the 10 keys the service honours; missing/corrupt file keeps current values. Compiles under mingw (rc=0). |

### Part B — Phase 7: AI HTTP client + global-shortcut assistant panel

| Item | Status | Evidence |
|---|---|---|
| AI HTTP client (C#) | CODE-COMPLETE, NOT TESTED ON WINDOWS | `src/app/AiHttpClient.cs` — provider-independent (OpenAI / Gemini / Claude), key only in the Authorization header, `Describe()` redacts it (`Bearer ***`), 30-second timeout, network/timeout/non-2xx returned as failed results, never thrown. No network call in any test. Never compiled (no .NET SDK here) and never sent a real request. |
| Approval gate (three layers) | VERIFIED ON LINUX (logic) | Panel requires the approval checkbox AND Send; `AiService.SendApprovedAsync` refuses unapproved requests; `AiHttpClient.SendAsync` refuses when `approved` is false. Python twin `src/common/ai/ai_http.py` **21/21 PASS** (payloads, redaction, extract, gate incl. "send without approval sends nothing"). |
| Assistant panel + global shortcut | CODE-COMPLETE, NOT TESTED ON WINDOWS | `src/app/AiAssistantPanel.xaml(.cs)` — input, action picker, offline run, prepare + disclosure, approval checkbox, Send (async, offline fallback on failure), Copy result. Starts with the clipboard text (disclosed in the panel). Opens from the global shortcut (default Ctrl+Shift+A, `RegisterHotKey` in `MainWindow.xaml.cs`, parse via `ShortcutValidator` rules) or the AI page button. Never opened on Windows. |
| API key handling | CODE-COMPLETE, NOT TESTED ON WINDOWS | `AiService.GetApiKey` reads `%AppData%\KeyFlow\ai_key.bin` via DPAPI only; the key is never logged, displayed, or put in a result object. Grep for `sk-` / `api_key = "` finds nothing. |

### Part C — Phase 9 follow-up: DPAPI clipboard encryption + security review

| Item | Status | Evidence |
|---|---|---|
| Clipboard store encryption (Known issue #17 / O3 — FIXED) | VERIFIED ON LINUX (format + migration) | C# `ClipboardStore` writes `{"format": "dpapi-v1", "data": "<base64>"}` by default (DPAPI, current user); plain pre-1.0 files load and migrate on the next save; DPAPI failure falls back to plain JSON and reports `Encrypted=false`. C++ store has the same format via the encryptor hook (`SetEncryptor`, wired to `DpapiCrypto` in the service constructor — installed before `SetPath` loads, so encrypted stores decrypt). Python twin `src/common/clipboard/clipboard_encryption.py` **10/10 PASS** (round-trip, migration, wrong-transform -> None, not garbage — the validation check caught a real bug in the twin's first draft). C++ hook verified in the 17/17 monitor driver. |
| Security review | VERIFIED ON LINUX (review) | `docs/SECURITY_REVIEW_M6.md` written: 10 checks (network surface, single send chain, triple approval gate, key handling, timeout/failure, encryption, monitor privacy, settings watcher, no typed-text logging, no placeholders). Findings fixed: F7 (clipboard plain JSON), F8 (settings not re-read), F9 (`Approve()` wording). Open: O4 (no runtime audit), O5 (dictionary/statistics still plain JSON), O6 (listener cannot know the source field), O7 (panel starts with clipboard text — deliberate, disclosed). |
| `docs/PRIVACY.md` updated | VERIFIED ON LINUX (review) | "No network calls" is now "no network calls unless the user explicitly approves one"; clipboard row is DPAPI; limit #1 rewritten (encryption fixed, source-field limit remains); limit #4 (settings re-read) marked fixed. |

### Part D — Phase 10: packaging + release (1.0.0)

| Item | Status | Evidence |
|---|---|---|
| Version bump | CODE-COMPLETE, NOT TESTED ON WINDOWS | `keyflow.iss` 1.0.0, settings-app About text 1.0.0, `build/WINDOWS_BUILD.md` 1.0.0 (incl. expected output `KeyFlow-Setup-1.0.0.exe`). |
| Installer finalised | CODE-COMPLETE, NOT TESTED ON WINDOWS | `installer/keyflow.iss` ships all data files (phonetic, prediction, personal dictionary, emoji, snippets) + the published settings app; registers/unregisters the DLL with regsvr32. Unsigned (Known issue #7 — SmartScreen will warn). `iscc` has never been run (no Windows/Inno Setup here). |
| Release notes | VERIFIED ON LINUX | `RELEASE_NOTES.md` — what is included, what was verified on Linux, and the honest untested-on-Windows list. |
| Release zip | VERIFIED ON LINUX | `~/workspace/keyflow/KeyFlow-1.0.0-source.zip` — full `project/` tree (85 files, `__pycache__` / `.pyc` excluded), verified with `unzip -l`. |
| `KeyFlowTSF.vcxproj` | CODE-COMPLETE, NOT TESTED ON WINDOWS | Now lists `ClipboardMonitor.h/.cpp` and `DpapiCrypto.h/.cpp`. |

### Full test re-run (Milestone 6, 2026-12-07)

| Suite | Result |
|---|---|
| Python phonetic | **119/119 PASS** |
| Python prediction | **38/38 PASS** |
| Python clipboard | **44/44 PASS** (was recorded as 34/34 in Milestone 4; +11 monitor-rule checks in Milestone 6 — see recount note below) |
| Python clipboard encryption | **10/10 PASS** (new) |
| Python AI | **29/29 PASS** |
| Python AI HTTP | **21/21 PASS** (new) |
| Python suggestion bar | **18/18 PASS** |
| Python text expansion | **28/28 PASS** |
| Python statistics | **11/11 PASS** |
| WPF `validate.py` | **PASS** (14 pages, 115 x:Names, 38 handlers, 44/44 settings properties + new `ClipboardEncrypted`) |
| C++ phonetic (Linux) | **91/91 PASS**, no warnings |
| C++ prediction (Linux) | **26/26 PASS**, no warnings |
| C++ clipboard (Linux) | **29/29 PASS**, no warnings |
| C++ clipboard monitor (Linux) | **17/17 PASS**, no warnings (new) |
| C++ AI (Linux) | **29/29 PASS**, no warnings |
| C++ suggestion bar (Linux) | **18/18 PASS**, no warnings |
| C++ text expansion (Linux) | **28/28 PASS**, no warnings |
| C++ statistics (Linux) | **11/11 PASS**, no warnings |
| mingw cross-compile | All 12 TSF sources rc=0 (incl. new `ClipboardMonitor.cpp`, `DpapiCrypto.cpp`); service back to exactly 3 known header gaps after fixing 1 real bug (see below) |
| mingw link (Windows .exe drivers) | `test_phonetic.exe`, `test_clip_monitor.exe` link, rc=0 |

**Recount note (honest correction):** the Milestone 6 sweep
re-counted the Python twins by their printed PASS lines
(0 FAIL in every suite). Two earlier tallies were off by one:
`ai_assistant.py` prints **29** PASS lines (Milestones 4–5
recorded 30) and `clipboard.py` prints **44** (34 + 11 new
would be 45). No check was removed and nothing failed — the
old tallies double-counted one check each. The numbers in
this table are the ones actually measured in Milestone 6, and
`README.md` / `RELEASE_NOTES.md` were corrected to match.

**Cross-compile bug found in Milestone 6 (fixed):**
`std::ifstream` has no `std::wstring` constructor in mingw's
libstdc++ — `ReloadSettings` opened `settings.json` with a wide
path, which compiles on MSVC but failed under mingw with 2
errors (service went from 3 to 5 error lines). Fixed with a
UTF-8 narrow path conversion (`NarrowUtf8`), which compiles on
both. Full log: `build/CROSS_COMPILE.md` (bug #11).

## Milestone 7 — what was done (2026-12-07, voice typing, v1.1.0)

The last unstarted prompt feature. Same pattern as the earlier
engines: portable pipeline verified on Linux, Windows-only
backend, service wiring, settings page — Windows runtime test
still outstanding.

### Part A — portable voice pipeline (Python twin + C++ twin)

| Item | Status | Evidence |
|---|---|---|
| Voice pipeline, Python twin | VERIFIED ON LINUX | `src/common/voice/voice_typing.py` — **56/56 PASS**, 0 FAIL. Guards (disabled → sensitive → interim → empty → low confidence), Bengali roman transliteration (`taim`/`time` → টাইম), Bengali script passthrough, spoken punctuation (`dari`, `comma`, `new line`, `new paragraph`), English correction + capitalisation, auto language resolution, cloud gate (prepared, never sends), config validation. |
| Voice pipeline, C++ twin | VERIFIED ON LINUX | `src/tsf/VoiceTyping.{h,cpp}` + `tests/cpp_voice_check.cpp` — **37 checks, 0 failures, ALL PASS** (g++ `-Wall -Wextra`, no warnings). Mirrors the Python twin check-for-check. |
| Newline bug found by the self-check (fixed) | VERIFIED ON LINUX | First Python run: 1 failure — `hello new line world` lost the newline (`str.split()` splits on the `\n` tokens spoken punctuation had just produced). Both twins now split on spaces only; regression checks for `new line` and `new paragraph` in both. |

### Part B — Windows SAPI backend + service wiring

| Item | Status | Evidence |
|---|---|---|
| SAPI backend (`VoiceTypingWin`) | CODE-COMPLETE, NOT TESTED ON WINDOWS | In-process recogniser, default audio input, dictation grammar, events drained from SAPI's own notify callback (no worker thread of our own). Language by token attribute (`Language=445` bn, `Language=409` en-US); missing pack reported, never worked around. Confidence = average `SREngineConfidence`. Cross-compiles under mingw (see below) — **after fixing 4 real errors the cross-compile caught** (GetEvent/GetText/SPPHRASEELEMENT/reinterpret_cast; bugs #12–#15). **No live microphone ever run against it.** |
| SAPI design flaws caught on re-read (fixed before compiling) | CODE-COMPLETE, NOT TESTED ON WINDOWS | First draft (1) waited on an event SAPI owns — the notify handle comes from `GetNotifyEventHandle()`, not from us — and (2) `CoTaskMemFree`'d an `ISpRecoResult*` interface pointer, which must be `Release()`d. File rewritten on the callback design. Both would have been real bugs on Windows. |
| TSF service wiring | CODE-COMPLETE, NOT TESTED ON WINDOWS | Shortcut Ctrl+Shift+D (push-to-talk default, toggle when off; eaten in `OnTestKeyDown`, never reaches the host). Mic never starts on Activate / settings reload — only on the shortcut. `OnVoiceResult` (SAPI thread) inserts via async `InsertCommittedText` only; never touches stats / suggestion bar / composition buffer. Focused context tracked via `OnPushContext` / `OnPopContext` under `_voiceLock`. Stop on `Deactivate`. Settings re-read in `ReloadSettings` (restart on language change, stop when disabled). `sapi.lib` added to the vcxproj link line. |
| Cloud speech backend | PREPARED, NOT SENDING | `PrepareCloud` builds the request (key redacted); `ApproveCloud` returns sent=false even when approved — audio upload not implemented. Same gate as the AI HTTP client. |

### Part C — settings app (15th page) + docs

| Item | Status | Evidence |
|---|---|---|
| Voice Typing page | CODE-COMPLETE, NOT TESTED ON WINDOWS | 15th page: enable, language (bn/en/auto), backend (Windows built-in / Cloud — cloud labelled not implemented), minimum confidence, push-to-talk, shortcut (mirrored on the Shortcuts page, validated against all others), "Check speech pack" button (`VoiceService.CheckSpeechPack` — real SAPI token enumeration via late-bound COM), honest "not tested live" text. No fake microphone meter, no test recording. |
| `VoiceService.cs` + settings | VERIFIED ON LINUX (validate.py) | 6 new settings properties (`VoiceEnabled`, `VoiceLanguage`, `VoiceBackend`, `VoiceMinConfidencePercent`, `VoicePushToTalk`, `VoiceShortcut`); `Import()` validates/clamps them. `validate.py` PASS — 15 pages, 127 x:Names, 41 handlers. |
| Docs | DONE | New `docs/VOICE_TYPING.md` (design, backends, limits); `docs/PRIVACY.md` updated (voice/audio row, mic-never-automatic, cloud-not-sending, limits #6–#7); `docs/ARCHITECTURE.md` section 11; `README.md`, `RELEASE_NOTES.md` (1.1.0), installer 1.1.0. |
| Release zip | VERIFIED ON LINUX | `~/workspace/keyflow/KeyFlow-1.1.0-source.zip` — full `project/` tree (93 files, `__pycache__` / `.pyc` excluded), verified with `unzip -l`. |

### Full test re-run (Milestone 7, 2026-12-07)

All suites from Milestone 6 re-run, plus the new voice suites.
Counts are the printed PASS lines (0 FAIL in every suite).

| Suite | Result |
|---|---|
| Python phonetic | **119/119 PASS** |
| Python prediction | **38/38 PASS** |
| Python clipboard | **44/44 PASS** |
| Python clipboard encryption | **10/10 PASS** |
| Python AI | **29/29 PASS** |
| Python AI HTTP | **21/21 PASS** |
| Python suggestion bar | **18/18 PASS** |
| Python text expansion | **28/28 PASS** |
| Python statistics | **11/11 PASS** |
| Python voice typing | **56/56 PASS** (new) |
| WPF `validate.py` | **PASS** (15 pages, 127 x:Names, 41 handlers, 50 settings properties checked) |
| C++ phonetic (Linux) | **91/91 PASS**, no warnings |
| C++ prediction (Linux) | **26/26 PASS**, no warnings |
| C++ clipboard (Linux) | **29/29 PASS**, no warnings |
| C++ clipboard monitor (Linux) | **17/17 PASS**, no warnings |
| C++ AI (Linux) | **29/29 PASS**, no warnings |
| C++ suggestion bar (Linux) | **18/18 PASS**, no warnings |
| C++ text expansion (Linux) | **28/28 PASS**, no warnings |
| C++ statistics (Linux) | **11/11 PASS**, no warnings |
| C++ voice typing (Linux) | **37/37 PASS**, no warnings (new) |
| mingw cross-compile | All TSF sources rc=0 (incl. new `VoiceTyping.cpp`, `VoiceTypingWin.cpp`); service still exactly 3 known header gaps — **after fixing 4 real errors in the first SAPI draft** (bugs #12–#15, see `build/CROSS_COMPILE.md`) |

## Milestone 8 — what was done (2026-12-07, double-click installer)

The user asked for an installer option so he can install by
double-click (11:36). No prompt feature was left to build — this
milestone is packaging automation only: the shortest possible
path from source to a single Setup exe, with nothing left for
him to type or build.

### Part A — installer audit (`installer/keyflow.iss`)

| Item | Status | Evidence |
|---|---|---|
| Audit vs actual v1.1.0 outputs | DONE | DLL path `src/tsf/x64/Release/KeyFlowTSF.dll`, settings publish path `src/app/bin/Release/net8.0-windows/win-x64/publish/*`, all 5 data JSON files — all exist and all paths in the script match the real build outputs (checked by listing the tree + the vcxproj/csproj). Version 1.1.0, AppId `B12183D5-...` unchanged. **No GUID changed.** |
| Desktop shortcut — ADDED | CODE-COMPLETE, NOT TESTED ON WINDOWS | New `[Tasks] desktopicon` (checked by default, `checkedonce`) + `{autodesktop}\KeyFlow Settings` icon entry. Start Menu icons were already there. |
| .NET 8 runtime check — ADDED | CODE-COMPLETE, NOT TESTED ON WINDOWS | New `[Code] InitializeSetup`: checks `HKLM\SOFTWARE\dotnet\Setup\InstalledVersions\x64\sharedfx\Microsoft.WindowsDesktop.App` for an `8.*` subkey; if missing, warns and lets the user cancel instead of silently installing a settings app that cannot open. |
| Registration verification — ADDED | CODE-COMPLETE, NOT TESTED ON WINDOWS | New `[Code] CurStepChanged(ssPostInstall)`: checks the CLSID key `HKCR\CLSID\{03C06D6B-...}` exists after regsvr32; warns loudly if missing. `CurUninstallStepChanged(usPostUninstall)` warns if the key is still present after uninstall. Uninstall still runs `regsvr32 /u` first, then deletes `{app}`; user data in `%AppData%\KeyFlow` is deliberately kept (reinstall keeps learned words/settings). |
| Audit finding #24 — JSON files NOT loaded at runtime (fixed comment, code unchanged) | DONE | The old script comment claimed "the DLL loads it at runtime". That is wrong: the service constructs `PhoneticEngine` / `PredictionEngine` / `TextExpansion` with their default constructors, which use built-in tables only — no JSON path is ever passed (`KeyFlowTextService.cpp:223-225`; the settings app likewise seeds its defaults from code, `SnippetsStore.cs`). The JSON files are still shipped (data sources for the Python twins + reference copies), but the comment now says so honestly. Changing the DLL to load the files would be a behaviour change needing a Windows test — out of scope for this milestone. See Known issue #24. |

### Part B — one-command build script + GitHub Actions

| Item | Status | Evidence |
|---|---|---|
| `build/build-installer.ps1` | CODE-COMPLETE, NOT TESTED ON WINDOWS | One command, in order: GUID verify-only check (fails if the class GUID is missing from both files — never regenerates), find msbuild (PATH, else vswhere) / dotnet / iscc, `msbuild` DLL Release x64, `dotnet publish` settings app, `iscc keyflow.iss`, verify `release\KeyFlow-Setup-1.1.0.exe` exists and print its size. `$ErrorActionPreference='Stop'`; every step throws with the exact failing command on a non-zero exit code; success is printed only if the exe exists. No network, no secrets, no signing. Cannot run here (no Windows/MSVC/.NET on this Linux VM). |
| `.github/workflows/windows-build.yml` | CODE-COMPLETE, NOT TESTED ON WINDOWS | `windows-latest` runner; triggers `workflow_dispatch` + push of `v*` tags; `actions/checkout@v4`, `microsoft/setup-msbuild@v2`, `actions/setup-dotnet@v4` (8.0.x), `choco install innosetup`, Inno Setup added to PATH, runs the same `build-installer.ps1`, uploads `KeyFlow-Setup-1.1.0.exe` via `actions/upload-artifact@v4` (`if-no-files-found: error`). Header comment explains the whole flow + the unsigned/SmartScreen limit + that no GitHub account/repo was created in this milestone (creating the repo is a user-side step). No secrets, no credentials. |
| `docs/INSTALLER.md` | DONE | Simple language, no commands for the user: double-click, Yes, "More info" → "Run anyway" (SmartScreen, unsigned), Next/Install/Finish, check Settings > Time & Language > Keyboard, Win+Space / Ctrl+Space, uninstall steps, .NET runtime note, voice speech-pack note. States plainly the exe comes from the GitHub Actions Windows runner (or the PS1 script on a Windows PC) and was NOT built on this Linux VM; no exe is in this milestone's zip. |

### Full test re-run (Milestone 8, 2026-12-07)

Nothing in the engines changed in this milestone (installer
automation only), so this is a regression re-run. Counts are the
printed PASS lines / check summaries (0 failures in every suite).

| Suite | Result |
|---|---|
| Python phonetic | **119/119 PASS** |
| Python prediction | **38/38 PASS** |
| Python clipboard | **44/44 PASS** |
| Python clipboard encryption | **10/10 PASS** |
| Python AI | **29/29 PASS** |
| Python AI HTTP | **21/21 PASS** |
| Python suggestion bar | **18/18 PASS** |
| Python text expansion | **28/28 PASS** |
| Python statistics | **11/11 PASS** |
| Python voice typing | **56/56 PASS** |
| WPF `validate.py` | **PASS** (15 pages, 127 x:Names, 41 handlers) |
| C++ phonetic (Linux) | **91/91 PASS**, no warnings |
| C++ prediction (Linux) | **26/26 PASS**, no warnings |
| C++ clipboard (Linux) | **29/29 PASS**, no warnings |
| C++ clipboard monitor (Linux) | **17/17 PASS**, no warnings |
| C++ AI (Linux) | **29/29 PASS**, no warnings |
| C++ suggestion bar (Linux) | **18/18 PASS**, no warnings |
| C++ text expansion (Linux) | **28/28 PASS**, no warnings |
| C++ statistics (Linux) | **11/11 PASS**, no warnings |
| C++ voice typing (Linux) | **37/37 PASS**, no warnings |
| mingw cross-compile | All 13 TSF sources rc=0 except the service (exactly the same 3 known header gaps — verified same error lines as Milestones 3–7); DpapiCrypto: the 1 known mingw-only `#pragma comment` warning. No new errors, no new bugs. |
| Release zip | VERIFIED ON LINUX | `~/workspace/keyflow/KeyFlow-1.1.0-installer-ready.zip` — 305K, 115 entries, full `project/` tree (96 files, `__pycache__` / `.pyc` excluded, 0 such entries in the listing), including the new installer automation, verified with `unzip -l`. The older `KeyFlow-1.1.0-source.zip` was NOT overwritten. |

## Milestone 9 — what was done (2026-12-10, MSVC compile fixes)

GitHub Actions run #4 (commit 37b6165, SDK 10.0.26100.0, VS 18)
failed Step 1 (msbuild `KeyFlowTSF.vcxproj`) in 55 seconds with
9 errors. Every one of them was a real code bug — including the
3 the project had called "mingw header gaps" since Milestone 3.
MSVC proved they were never mingw gaps: the same calls fail on
the real SDK. All fixed in this milestone; nothing was silenced
and no warning was suppressed.

| Item | Status | Evidence |
|---|---|---|
| Thread-manager sink via ITfSource (errors 1–2) | CODE-COMPLETE, NOT TESTED ON WINDOWS | `KeyFlowTextService.cpp` Activate/Deactivate: `ITfThreadMgr` has no `AdviseThreadMgrEventSink` / `UnadviseThreadMgrEventSink` (C2039). The documented pattern is `QueryInterface(IID_ITfSource)` → `AdviseSink(IID_ITfThreadMgrEventSink, sink, &cookie)` / `UnadviseSink(cookie)`. The sink is passed as `static_cast<ITfThreadMgrEventSink*>(this)` — plain `this` is an ambiguous `IUnknown` base (four TSF interfaces), which mingw caught as a 10th error on re-run (fixed the same way). |
| Key-event sink, 3-arg form (errors 3–4) | CODE-COMPLETE, NOT TESTED ON WINDOWS | `AdviseKeyEventSink` takes 3 args in the current SDK (`TfClientId`, sink, `BOOL fForeground`) — no cookie; `UnadviseKeyEventSink` takes the client id. Fixed in Activate AND Deactivate; the now-dead `_keyEventSinkCookie` field was removed from `KeyFlowTextService.h` (with a comment explaining why there is no cookie), not left as dead code that looks live. |
| Wide-char case functions (errors 5–7) | VERIFIED ON LINUX | `std::towlower` / `std::iswupper` / `std::towupper` are not members of `std` (C2039) in `PhoneticEngine.cpp:58,452-453` and `PredictionEngine.cpp:61`. Both files now `#include <cwctype>` and use the global `::towlower` / `::iswupper` / `::towupper`. The same sweep fixed every other `std::` wide-char call in the tree the same way (`AiAssistant.cpp`, `TextExpansion.cpp`, `VoiceTyping.cpp` — 16 call sites total); a grep now finds zero `std::towlower` / `std::towupper` / `std::isw*` in `src/` or `tests/`. |
| SAPI without ATL (error 8) | CODE-COMPLETE, NOT TESTED ON WINDOWS | `VoiceTypingWin.cpp` included `sphelper.h`, which pulls in `atlbase.h` (C1083 — ATL is not installed on the GitHub runner). Removed: token enumeration now uses the pure `sapi.h` route — `CoCreateInstance(CLSID_SpObjectTokenCategory)` → `SetId(SPCAT_RECOGNIZERS, FALSE)` → `EnumTokens(attr, nullptr, &pEnum)`. No ATL install step was added; the code compiles without ATL. `sapi.lib` stays in the vcxproj. |
| Wide-char constant C4066 (warning) | VERIFIED ON LINUX | `VoiceTyping.cpp:49` compared a `wchar_t` against a raw Bengali danda in a wide character literal (`L'।'`), which MSVC reads as a multi-character constant because the file is UTF-8 without a BOM. Fixed with the universal-character-name escape `L'\u0964'` (U+0964, the same idiom `TextExpansion.cpp` already uses). No warning is silenced. |
| `/utf-8` in the vcxproj (new, runtime correctness) | CODE-COMPLETE, NOT TESTED ON WINDOWS | Every source file is UTF-8, and the phonetic engine's Bengali tables are wide-string literals. Without `/utf-8` MSVC reads them in the system code page and the tables come out as mojibake at runtime even though they compile. Added `<AdditionalOptions>/utf-8</AdditionalOptions>` to both the Debug and Release `ClCompile` blocks of `KeyFlowTSF.vcxproj`. |
| "mingw header gaps" corrected (Known issue #9) | DONE | The 3 errors Milestones 3–8 recorded as mingw header gaps were real code bugs: MSVC failed on the exact same 3 calls, and the fixed code now compiles under mingw too. The service went from 3 errors (M3–M8) → 1 error (the ambiguous-`IUnknown` base, caught by the mingw re-run) → **rc=0, 0 errors, 0 warnings** for all 14 TSF sources. The old "do NOT fix to match mingw" note was wrong for these calls and is withdrawn for them. |
| Release zip | VERIFIED ON LINUX | `~/workspace/keyflow/KeyFlow-1.1.0-m9-fixed.zip` — full `project/` tree (96 files, `__pycache__` / `.pyc` excluded), verified with `unzip -l`. Earlier zips NOT overwritten. |

### Full test re-run (Milestone 9, 2026-12-10)

All suites re-run; counts are the printed PASS lines (0 failures
in every suite). No engine logic changed except the five fixes
above, so this is a regression re-run plus the cross-compile.

| Suite | Result |
|---|---|
| Python phonetic | **119/119 PASS** |
| Python prediction | **38/38 PASS** |
| Python clipboard | **44/44 PASS** |
| Python clipboard encryption | **10/10 PASS** |
| Python AI | **29/29 PASS** |
| Python AI HTTP | **21/21 PASS** |
| Python suggestion bar | **18/18 PASS** |
| Python text expansion | **28/28 PASS** |
| Python statistics | **11/11 PASS** |
| Python voice typing | **56/56 PASS** |
| WPF `validate.py` | **PASS** (15 pages, 127 x:Names, 41 handlers) |
| C++ phonetic (Linux) | **91/91 PASS**, no warnings |
| C++ prediction (Linux) | **26/26 PASS**, no warnings |
| C++ clipboard (Linux) | **29/29 PASS**, no warnings |
| C++ clipboard monitor (Linux) | **17/17 PASS**, no warnings |
| C++ AI (Linux) | **29/29 PASS**, no warnings |
| C++ suggestion bar (Linux) | **18/18 PASS**, no warnings |
| C++ text expansion (Linux) | **28/28 PASS**, no warnings |
| C++ statistics (Linux) | **11/11 PASS**, no warnings |
| C++ voice typing (Linux) | **37/37 PASS**, no warnings |
| mingw cross-compile | **All 14 TSF sources rc=0, 0 errors** (DpapiCrypto: the 1 known mingw-only `#pragma comment` warning); 3 check drivers LINK to Windows `.exe` files (phonetic, voice, clipboard monitor). The service now compiles under mingw — the "3 known header gaps" no longer exist. |
| ASCII check | `build/build-installer.ps1` is pure ASCII (7,089 bytes, 0 non-ASCII bytes, no em-dash) — the Dec 10 parse failure cannot recur from this file. |

## Milestone 10 — what was done (2026-12-10, C# Step 2 syntax fixes)

GitHub Actions run #5 (commit 65787c6, 1m32s) passed Step 1 — the
TSF DLL now builds (`KeyFlowTSF.dll`, 28,672 bytes) — and failed
Step 2 (`dotnet publish src/app/KeyFlow.Settings.csproj`) with 71
C# errors, the first at `src/app/AiAssistant.cs(186,13)` CS1002
`; expected` / CS1003 / CS1031, repeating at lines 187–191 with
CS1525 at (190,13) and (190,43). The root cause was NOT the
pattern on line 190 and NOT a hidden character: **`fixed` is a
C# reserved keyword** (the `fixed` statement for unsafe pointer
pinning) and cannot be used as a variable name. `var fixed = ...`
at line 186 made the parser expect a `fixed (...) { }`
statement, and every later use of `fixed` (lines 187–191)
cascaded. Evidence, all checked locally in this milestone:
only one keyword-as-identifier in the whole `src/app` tree
(`var fixed`, AiAssistant.cs:186); braces and parentheses
balanced in every `.cs` file (AiAssistant.cs 63/63, 198/198);
all `.cs` files decode as valid UTF-8 with no zero-width/BOM/
control characters — the non-ASCII bytes are legitimate Bengali
strings in dictionaries and em-dashes in comments only.

| Item | Status | Evidence |
|---|---|---|
| Reserved-keyword variable (errors 1–71) | CODE-COMPLETE, NOT TESTED ON WINDOWS | `AiAssistant.cs` GrammarFix: `fixed` renamed to `corrected` (all 6 uses, lines 186–191). Behaviour identical — same calls, same order, same return. |
| Line 190 pattern rewritten (suspect, rewritten anyway) | CODE-COMPLETE, NOT TESTED ON WINDOWS | `fixed[^1] is not '.' and not '!' and not '?'` replaced with the bulletproof form: `char last = corrected[corrected.Length - 1]; if (last != '.' && last != '!' && last != '?') corrected += ".";` — plain C# 8 syntax, no index-from-end, no pattern combinators. |
| Index-from-end / range sweep, whole `src/app` tree | CODE-COMPLETE, NOT TESTED ON WINDOWS | All `[^1]` / `[..^1]` rewritten the same way: `MainWindow.xaml.cs:129` (`parts[parts.Length - 1]`), `:118` (`parts.Take(parts.Length - 1)`), `:298` (`values[values.Length - 1]`), `ShortcutValidator.cs:34-35` (`parts[parts.Length - 1]`, `parts.Take(parts.Length - 1).ToArray()`). `CapitalizeSentences` (`chars[i] is '.' or '!' or '?'`) rewritten as `==` / `||` comparisons. A grep now finds zero `[^1]`, `[..^1]`, `is not ... and not`, `is ... or ...`, or `var fixed` in `src/app/*.cs`. `is not null` / `is not string` single patterns and switch expressions were left alone — they are unambiguous, standard C# 9+ and cannot produce this cascade. |
| NU1301 (NuGet service index unreachable) | NOT A CODE BUG — transient runner network | No `.csproj` in the tree has any `PackageReference` (grep: zero hits); `KeyFlow.Settings.csproj` targets `net8.0-windows` with WPF framework references only, so `dotnet restore` has nothing to fetch from NuGet. NU1301 cannot break this restore and was most likely a transient runner network blip. No fake package source and no `--ignore-failed-sources` hack was added — that would hide a real restore failure later. |
| C# never compiled on Linux | HONEST LIMIT | No .NET SDK exists on this Linux VM, so the C# fix cannot be compiled here. The fix is deliberately conservative (plain C# 8-compatible syntax only, keyword rename + `Length - 1` indexing + `==`/`&&` comparisons), so the next GitHub run is the proof. Nothing is marked COMPLETE. |

### Full test re-run (Milestone 10, 2026-12-10)

All suites re-run; counts are the printed PASS lines (0 failures
in every suite). No engine logic changed — only the C# syntax
fixes above — so this is a regression re-run.

| Suite | Result |
|---|---|
| Python phonetic | **119/119 PASS** |
| Python prediction | **38/38 PASS** |
| Python clipboard | **44/44 PASS** |
| Python clipboard encryption | **10/10 PASS** |
| Python AI | **29/29 PASS** |
| Python AI HTTP | **21/21 PASS** |
| Python suggestion bar | **18/18 PASS** |
| Python text expansion | **28/28 PASS** |
| Python statistics | **11/11 PASS** |
| Python voice typing | **56/56 PASS** |
| WPF `validate.py` | **PASS** (15 pages, 127 x:Names, 41 handlers) |
| C++ phonetic (Linux) | **91/91 PASS**, no warnings |
| C++ prediction (Linux) | **26/26 PASS**, no warnings |
| C++ clipboard (Linux) | **29/29 PASS**, no warnings |
| C++ clipboard monitor (Linux) | **17/17 PASS**, no warnings |
| C++ AI (Linux) | **29/29 PASS**, no warnings |
| C++ suggestion bar (Linux) | **18/18 PASS**, no warnings |
| C++ text expansion (Linux) | **28/28 PASS**, no warnings |
| C++ statistics (Linux) | **11/11 PASS**, no warnings |
| C++ voice typing (Linux) | **37/37 PASS**, no warnings |
| mingw cross-compile | **All 14 TSF sources rc=0, 0 errors** (DpapiCrypto: the 1 known mingw-only `#pragma comment` warning) |
| ASCII check | `build/build-installer.ps1` still pure ASCII (0 non-ASCII bytes). The `.cs` non-ASCII bytes are valid UTF-8 Bengali strings / comment em-dashes only — no hidden characters found. |

## Features — overall status

| Feature | Status |
|---|---|
| TSF IME proof (types in Notepad/Word/Chrome) | CODE-COMPLETE, NOT TESTED ON WINDOWS (service now compiles under mingw rc=0 after Milestone 9 fixed the 9 MSVC errors from GitHub run #4 — but the MSVC build itself and any typing test are still outstanding; see Known issues #9) |
| Bengali Avro-style phonetic input | CODE-COMPLETE, NOT TESTED ON WINDOWS (logic VERIFIED ON LINUX: Python 119/119, C++ 91/91, and both compile+link for Windows under mingw) |
| Full Avro rule table (unseen words) | VERIFIED ON LINUX (Python 119/119, C++ 91/91); Windows runtime NOT TESTED |
| Fuzzy taim/time handling | VERIFIED ON LINUX (Python twin + C++ driver); Windows runtime NOT TESTED |
| English typing + auto-correction | CODE-COMPLETE, NOT TESTED ON WINDOWS (correction engine logic VERIFIED ON LINUX; TSF commit path now wired via `CorrectWord`, Ctrl+Z undo via `ReplaceLastWord` — both untested on Windows) |
| Language switching (Ctrl+Space, mid-sentence) | CODE-COMPLETE, NOT TESTED ON WINDOWS |
| Settings app (15 pages) | CODE-COMPLETE, NOT TESTED ON WINDOWS (XAML/name validation PASS on Linux; never compiled — no .NET SDK here) |
| Installer / uninstaller | CODE-COMPLETE, NOT TESTED ON WINDOWS — Milestone 8 added the double-click path: audited `keyflow.iss` (Desktop shortcut, .NET 8 check, registration verification), one-command `build/build-installer.ps1`, GitHub Actions workflow (`.github/workflows/windows-build.yml`), and `docs/INSTALLER.md`. No Setup exe has been built yet — the first Windows run (runner or PC) is still outstanding. |
| Word prediction (suggestions while typing) | ENGINE VERIFIED ON LINUX (Python 38/38, C++ 26/26, compiles+links for Windows); TSF wiring DONE in Milestone 4 (live list, Tab / Ctrl+1..5 accept, learn-on-accept) — CODE-COMPLETE, NOT TESTED ON WINDOWS; **on-screen suggestion bar ADDED in Milestone 5** (window + arrow-key navigation + Enter accept + next-word candidates) — CODE-COMPLETE, NOT TESTED ON WINDOWS (bar never shown on Windows yet) |
| Personal dictionary learning | VERIFIED ON LINUX (persisted, boosts ranking); wired to suggestion accept in Milestone 4 — CODE-COMPLETE, NOT TESTED ON WINDOWS |
| Clipboard manager | CORE VERIFIED ON LINUX (Python 44/44, C++ 29/29, monitor rules 17/17, C# store wired to settings UI); live clipboard monitoring BUILT in Milestone 6 (`ClipboardMonitor`, AddClipboardFormatListener, wired into the service) — CODE-COMPLETE, NOT TESTED ON WINDOWS (never received a real copy) |
| AI writing assistant | ABSTRACTION VERIFIED ON LINUX (Python 29/29, C++ 29/29, C# offline test panel wired); HTTP client BUILT in Milestone 6 (`AiHttpClient`, Python twin 21/21, triple approval gate) + global-shortcut panel — CODE-COMPLETE, NOT TESTED ON WINDOWS (never sent a real request, never compiled) |
| Voice typing | PIPELINE VERIFIED ON LINUX (Python 56/56, C++ 37/37); SAPI backend + TSF wiring + 15th settings page BUILT in Milestone 7 — CODE-COMPLETE, NOT TESTED ON WINDOWS (no live microphone ever run; see Known issue #23) |
| Statistics / typing insights | ENGINE VERIFIED ON LINUX (Python 11/11, C++ 11/11); counters wired to real typing/correction events in the TSF service in Milestone 5; Statistics page (15-page app) with clear-data control — CODE-COMPLETE, NOT TESTED ON WINDOWS |
| Emoji / symbol picker, snippets | ENGINE VERIFIED ON LINUX (Python 28/28, C++ 28/28; emoji.json 24 emoji + 16 symbols + 11 Unicode, snippets.json 8 snippets + 6 phrases); TSF snippet expansion gated by learning/sensitive checks; settings UI wired (Snippets page) — CODE-COMPLETE, NOT TESTED ON WINDOWS |
| Themes & personalisation | CODE-COMPLETE, NOT TESTED ON WINDOWS (light/dark, accent colours, fonts, suggestion-bar opacity; 15-page settings app, validate.py PASS) |
| Custom shortcuts manager | CODE-COMPLETE, NOT TESTED ON WINDOWS (validator: format + duplicate rejection) |
| Smart punctuation | CODE-COMPLETE, NOT TESTED ON WINDOWS (Bengali smart punctuation on commit when enabled) |
| Privacy / security pass | REVIEW DONE (docs/PRIVACY.md, docs/SECURITY_REVIEW_M5.md); findings F1/F2/F5/F6 fixed, F4 cleaned; open items O3 (clipboard store not DPAPI-encrypted) and O4 (no runtime audit yet) — see Known issues #17–#18 |

## Known issues (do not hide these)

1. **Nothing compiled on Windows yet with MSVC.** The portable
   engines and `DllMain.cpp` now compile+link for Windows under
   mingw (see Milestone 3), but the TSF service and the WPF app
   have never been built with MSVC/.NET. Expect first-build errors
   on the Windows PC; the build guide says to report the exact
   error text rather than guess.
2. **GUIDs — FIXED in Milestone 2.** Real GUIDs are now in the code
   (see Milestone 2 table above) and recorded in the build guide.
   Do NOT regenerate them per rebuild.
3. **Input-scope check — IMPLEMENTED in Milestone 2, names FIXED in
   Milestone 3.** `IsSensitiveField()` now queries `ITfInputScope`
   properly, with a conservative fallback (unknown → sensitive).
   The old `InputScope` constant names did not exist in the current
   enum and were replaced (see Milestone 3 cross-compile table).
   Consequence: hosts that do not expose an input scope (plain
   Notepad) will not get English auto-correction in v1. Correction
   is undoable (Ctrl+Z) and can be turned off; that remains the
   mitigation until Windows tests show which hosts report scopes.
4. **C++ fuzzy-array parsing — FIXED in Milestone 2.** The C++ JSON
   reader now parses `fuzzy_variants` (string->array); verified
   25/25 on Linux via `tests/cpp_phonetic_check.cpp` (now 91/91).
5. **Chrome composition risk.** Chrome/Edge may reject TSF compositions
   in the address bar. The acceptance test covers this explicitly; if
   it fails, the fallback is commit-on-each-keystroke for that context.
6. **64-bit only.** No 32-bit DLL in v1; 32-bit apps will not see the TIP.
7. **Installer is unsigned.** SmartScreen will warn on first install
   until a code-signing certificate is bought (Phase 10).
8. **.NET 8 desktop runtime is a prerequisite**, not bundled in v1.
9. **"mingw header gaps" — CORRECTED in Milestone 9: they were
   real code bugs.** `KeyFlowTextService.cpp` failed under mingw
   with 3 errors, recorded since Milestone 3 as mingw header
   gaps (`AdviseThreadMgrEventSink` / `UnadviseThreadMgrEventSink`
   absent from mingw's `msctf.h`; mingw's `AdviseKeyEventSink`
   takes 3 args vs MSVC's 4). GitHub Actions run #4 proved the
   opposite: MSVC failed on the exact same 3 calls (C2039/C2660).
   The calls never existed in that form on `ITfThreadMgr` /
   `ITfKeystrokeMgr` in the current SDK — the correct forms are
   `ITfSource::AdviseSink` / `UnadviseSink` and the 3-argument
   `AdviseKeyEventSink`. Fixed in Milestone 9; the service now
   compiles under mingw too (rc=0, all 14 TSF sources). The old
   "do NOT fix to match mingw" note is withdrawn for these calls.
   What the mingw build still cannot prove is the MSVC build
   itself or any runtime behaviour — only the next GitHub run
   settles that. Details: `build/CROSS_COMPILE.md` (Milestone 9).
10. **The অ/ও ambiguity has no pure rule solution.** Roman `o` can
    be inherent অ or ো, and no lookahead rule distinguishes
    `kolom` (কলম) from `dokan` (দোকান) in all cases. The rule
    drops medial `o`; the dictionary overrides the common
    exceptions (`bhalobasha`, `dowa`, `chokh`, `dokan`, `kormo`,
    `shona`, `shobai`, `prithibi`, `hawa`). New words found wrong
    in real typing tests must be added to the dictionary the same
    way. `kri` is ambiguous (ক্রিয়া vs কৃষ্ণ) — the table takes
    ra-phala; কৃ-words use `rri` or dictionary.
11. **Prediction engine is not wired to the TSF service yet.**
    The engine is tested on Linux, but no suggestion bar displays
    it and no typing path calls `Correct`/`UndoLast`. Wiring it
    is the next code milestone after the Windows build.
12. **WPF app never compiled.** XAML parses and all control names
    cross-check against the code-behind (`validate.py` PASS — 81
    `x:Name`s after the Milestone 4 clipboard/AI controls, was
    67), but no .NET SDK exists on Linux, so C#/WPF errors
    (binding, resource, DPAPI P/Invoke, the new `ClipboardStore`
    / `AiAssistant` classes) can only surface on the Windows build.
    GitHub Actions run #5 did surface one: `var fixed` in
    `AiAssistant.cs:186` used the reserved keyword `fixed` as a
    variable name (71 cascading errors) — fixed in Milestone 10
    (renamed to `corrected`, pattern/index syntax simplified).
    The next GitHub run is the proof; until it passes green, the
    app is still uncompiled.
13. **Suggestion-bar positioning — exact-extent path ADDED in
    Milestone 6.** The bar now positions from
    `ITfContextView::GetTextExt` (via an edit session) when
    available, with `GetCaretPos` as the fallback. It compiles
    under mingw but has never been shown on Windows.
14. **Live clipboard monitoring and external AI calls —
    IMPLEMENTED in Milestone 6 (Phases 6–7).** The monitor
    (`ClipboardMonitor`) and the HTTP client (`AiHttpClient` +
    assistant panel) are built and wired. Both are code-complete
    and NOT tested on Windows: the monitor has never received a
    real copy, and no AI request has ever been sent.
15. **Project-file gap found and fixed in Milestone 4.**
    `PredictionEngine.cpp` was never listed in
    `KeyFlowTSF.vcxproj`. It is listed now, along with the two new
    engines. Any new `.cpp` file must be added to the `.vcxproj`
    (and its header to the `ClInclude` list) or the MSVC build
    will silently link without it.
16. **Milestone 5 cross-compile found 2 more real bugs (fixed).**
    (9) A missing `}` in `OnTestKeyDown` (the `VK_TAB` branch,
    added in Milestone 5) made the service fail under mingw with
    36 cascading errors — fixed with one brace, back to exactly
    the 3 header gaps. (10) `LoadCursorW(nullptr, IDC_ARROW)` does
    not compile (`IDC_ARROW` is an ANSI macro) — fixed with
    `reinterpret_cast<LPCWSTR>(IDC_ARROW)`. Both would also have
    failed on MSVC. Full log: `build/CROSS_COMPILE.md`.
17. **Clipboard history encryption — FIXED in Milestone 6 (O3
    closed).** Both stores now write DPAPI-encrypted files
    (`dpapi-v1` format; plain pre-1.0 files still load and
    migrate on save; DPAPI failure falls back to plain JSON and
    reports Encrypted=false). The personal dictionary is still
    plain JSON (single words only) — see open item O5 in
    `docs/SECURITY_REVIEW_M6.md`.
18. **No runtime privacy audit yet (O4).** No network code exists
    anywhere in the codebase (verified by review in Milestone 5),
    but the claim "nothing leaves the machine" has not been proven
    with a Windows run under a network monitor. That audit needs
    the Windows test PC.
19. **Settings re-read — FIXED in Milestone 6.** The service
    now re-reads `settings.json` on Activate and on focus
    (timestamp check). See Milestone 6, Part A.
20. **Suggestion-bar positioning — exact-extent path ADDED in
    Milestone 6 (see #13).** First show still uses `GetCaretPos`
    (the exact rectangle arrives via an async edit session and
    is used from the next show); hosts that report no text
    extent keep the fallback.

21. **Clipboard listener source-field limit (new, Milestone 6).**
    A Windows clipboard listener is not told which field a copy
    came from, so a copy made in a password field in ANOTHER app
    cannot be detected or excluded. The exclusion applies when
    KeyFlow itself has focus in a sensitive field. Disclosed on
    the Clipboard page and in `docs/PRIVACY.md` (limit #1) and
    `docs/SECURITY_REVIEW_M6.md` (O6). This is a Windows API
    limit, not a code bug.
22. **Milestone 6 recount (tally correction, not a code change).**
    The Python twins print 29 PASS lines for `ai_assistant.py`
    (earlier milestones recorded 30) and 44 for `clipboard.py`
    (34 + 11 new would be 45). No check was removed and nothing
    failed — the old tallies double-counted one check each. See
    the Milestone 6 sweep table.

23. **Voice typing — live microphone never run (new, Milestone 7).**
    The pipeline is verified on Linux (Python 56/56, C++ 37/37)
    and the SAPI backend cross-compiles, but no microphone has
    ever been run against it: SAPI start-up, the Bengali speech
    pack, real confidence values, dictation into Notepad/Word/
    Chrome, push-to-talk hold/release, and the sensitive-field
    block are all untested until the Windows acceptance test
    (new voice section in `tests/acceptance-checklist.md`).
    Dictated words are deliberately NOT counted in Statistics
    (the SAPI callback thread must not touch the counters), and
    cloud speech does not send (audio upload not implemented).
    See `docs/VOICE_TYPING.md` for the full limit list.

24. **Shipped JSON data files are NOT loaded by the DLL at
    runtime (new, Milestone 8 audit).** The service builds
    `PhoneticEngine` / `PredictionEngine` / `TextExpansion`
    with their default constructors, which load built-in
    tables only — no JSON path is passed
    (`KeyFlowTextService.cpp:223-225`). The settings app
    likewise seeds snippets/emoji defaults from code
    (`SnippetsStore.cs`, `EmojiData.cs`). So
    `bengali_phonetic.json`, `word_frequency.json`,
    `personal_dictionary.json`, `emoji.json` and
    `snippets.json` are shipped as data sources / reference
    copies (the Python twins do load them), not as runtime
    files the DLL reads. The old installer comment claiming
    otherwise was corrected in Milestone 8; the code was
    deliberately NOT changed — wiring file loading into the
    DLL is a behaviour change that needs a Windows test
    first. Consequence to remember: editing a shipped JSON
    file after install will NOT change typing behaviour in
    v1.1.0; the built-in tables are the ones that run.

## Next steps

**Next step for the parent agent, not for the user:** the Windows
build route is now prepared (Milestone 8) but not yet run. The
user only installs the finished Setup exe by double-click
(`docs/INSTALLER.md`) — he does not build anything.

1. **Produce the first Setup exe.** Preferred: put this
   `project/` folder at the root of a GitHub repository and
   run the Actions workflow `.github/workflows/windows-build.yml`
   (manual trigger), then download the `KeyFlow-Setup-1.1.0`
   artifact. Fallback: on a Windows 10 PC run
   `build/build-installer.ps1` once (see `build/WINDOWS_BUILD.md`
   Step 7). GUIDs are already in the code — Step 2 is
   verify-only, do NOT regenerate. All 14 TSF sources now
   compile for Windows under mingw (`build/CROSS_COMPILE.md`,
   Milestone 9) and Step 1 (the TSF DLL) already passed on
   GitHub run #5; the open question is Step 2 (the WPF app
   under .NET on the runner) — the Milestone 10 fixes are
   unproven until that run passes.
2. Hand the user the Setup exe + `docs/INSTALLER.md` only.
   He installs by double-click and runs the acceptance checklist
   (`tests/acceptance-checklist.md`, Tests 1–6).
3. Record results in the checklist's results log and update this file:
   move items to COMPLETE only for tests that actually passed.
4. **Milestones 7–10 are DONE — the code is complete for final
   delivery apart from the Windows runtime test.** Milestone 9
   fixed the 9 MSVC errors from GitHub Actions run #4 (and the
   service now compiles under mingw, rc=0), and Milestone 10
   fixed the 71 C# errors from run #5 (the reserved-keyword
   `fixed` variable in `AiAssistant.cs` plus the pattern/index
   sweep). All of the
   prompt's features are now built: the TSF IME, prediction,
   clipboard (live monitoring + DPAPI encryption), AI assistant
   (offline + approved HTTP + panel), and voice typing (Milestone
   7, v1.1.0); the double-click installer path is now built too
   (Milestone 8 — installer-ready zip
   `~/workspace/keyflow/KeyFlow-1.1.0-installer-ready.zip`).
   What remains is ONLY Windows-side work: (a) the first
   Windows build (runner or PC) producing the Setup exe — the
   next GitHub run is the real proof for Milestone 10's fixes;
   (b) the 5-point acceptance test (Tests 1–5) plus the new
   voice items (Test 6); (c) the installer run (install /
   uninstall on Windows 10); (d) the runtime privacy audit
   under a network monitor (O4); (e) a code-signing certificate
   to silence SmartScreen. No prompt feature is still unstarted.


## Milestone 11 — what was done (2026-12-10, missing using directive)

GitHub Actions run #6 (commit 9246f31, 1m24s) passed Step 0 and Step 1
(TSF DLL 28,672 bytes) and NuGet restore now succeeds (no NU1301),
but Step 2 failed with only 3 errors, all CS0246 in
`src/app/AiHttpClient.cs`: `HttpClient`, `HttpMethod`,
`HttpRequestMessage` could not be found. Root cause: the file had
`using System.Net.Http.Headers;` but not `using System.Net.Http;`,
and `System.Net.Http` is NOT in the default ImplicitUsings set.
Fix: one line added at the top of `AiHttpClient.cs` —
`using System.Net.Http;`. No other file uses System.Net.Http types
in code (AiAssistant.cs mentions HttpClient only in comments and
uses the project's own AiHttpClient class). Behaviour unchanged.
C# still not compiled on this Linux VM (no .NET SDK); the next
GitHub run is the proof. Nothing marked COMPLETE.


## Milestone 12 — what was done (2026-12-10, explicit usings)

GitHub Actions run #7 (commit 612e70e, 1m39s) passed Step 0, Step 1
(TSF DLL 28,672 bytes) and restore, but Step 2 failed with CS0103
in 5 files: `Path` / `File` / `Directory` not found
(`AiAssistant.cs`, `StatisticsStore.cs`, `ClipboardStore.cs`,
`SnippetsStore.cs`, `Settings.cs`). The csproj has
`<ImplicitUsings>enable</ImplicitUsings>`, and `System.IO` is in
the default implicit set — yet the runner build did not resolve
those types, so the code no longer relies on ImplicitUsings at
all. Fix: every one of the 14 `.cs` files in `src/app` now carries
explicit usings (`System`, `System.Collections.Generic`,
`System.IO`, `System.Linq`, `System.Threading`,
`System.Threading.Tasks`, plus each file's own specific usings),
alphabetically sorted. No logic changed. C# still not compiled
on this Linux VM (no .NET SDK); the next GitHub run is the proof.
Nothing marked COMPLETE.
