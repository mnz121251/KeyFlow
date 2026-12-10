# KeyFlow 1.1.0 — Release Notes (2026-12-10)

Voice typing milestone (Milestone 7) + double-click installer
milestone (Milestone 8) + MSVC compile fixes (Milestone 9) +
C# Step 2 syntax fixes (Milestone 10).
This is the complete source release of the KeyFlow native TSF
keyboard for Windows 10 64-bit, with voice typing added on top
of the 1.0.0 release (Milestone 6), the installer automation
added on top of that (Milestone 8), the MSVC build errors
fixed on top of that (Milestone 9), and the C# build errors
fixed on top of that (Milestone 10).

## What is new in Milestone 10 — C# Step 2 syntax fixes

GitHub Actions run #5 (commit 65787c6, 1m32s) passed Step 1 —
the TSF DLL now builds (`KeyFlowTSF.dll`, 28,672 bytes) — and
failed Step 2 (`dotnet publish src/app/KeyFlow.Settings.csproj`)
with 71 C# errors, the first at `AiAssistant.cs(186,13)`
CS1002 `; expected`, repeating at lines 187–191. The root
cause: **`fixed` is a C# reserved keyword** and cannot be a
variable name. `var fixed = ...` (GrammarFix, line 186) made
the parser expect a `fixed (...) { }` statement, and every
later use cascaded. Fixed here:

- **`fixed` renamed to `corrected`** in `GrammarFix`
  (`AiAssistant.cs:186-191`) — same calls, same order, same
  return, behaviour identical.
- **Line 190 rewritten bulletproof:** `char last =
  corrected[corrected.Length - 1]; if (last != '.' && last
  != '!' && last != '?') corrected += ".";` — no
  index-from-end, no pattern combinators.
- **Whole-tree sweep:** every `[^1]` / `[..^1]` in `src/app`
  rewritten (`MainWindow.xaml.cs` x3, `ShortcutValidator.cs`
  x2), and the `is '.' or '!' or '?'` pattern in
  `CapitalizeSentences` rewritten as `==` / `||`. A grep now
  finds zero risky patterns left. `is not null` and switch
  expressions were left alone — they are unambiguous.
- **NU1301 is not a code bug:** no `.csproj` in the tree has
  a `PackageReference`, so `dotnet restore` has nothing to
  fetch from NuGet; the unreachable service index was a
  transient runner network blip. No fake feed was added.
- **Honest limit:** no .NET SDK exists on this Linux VM, so
  the C# fix was NOT compiled here. The fix uses plain C# 8
  syntax only, and the next GitHub run is the proof. Nothing
  is marked COMPLETE.

## What is new in Milestone 9 — MSVC compile fixes

GitHub Actions run #4 (commit 37b6165, SDK 10.0.26100.0, VS 18)
failed Step 1 (msbuild `KeyFlowTSF.vcxproj`) in 55 seconds with
9 errors. All 9 are fixed here; nothing was silenced:

- **Thread-manager sink through `ITfSource`** (2 errors):
  `ITfThreadMgr` has no `AdviseThreadMgrEventSink` /
  `UnadviseThreadMgrEventSink` — the sink is now advised with
  `ITfSource::AdviseSink(IID_ITfThreadMgrEventSink, ...)` and
  unadvised with `UnadviseSink(cookie)`. The sink is passed as
  `static_cast<ITfThreadMgrEventSink*>(this)` (plain `this` is
  an ambiguous `IUnknown` base — the mingw re-run caught that
  as a 10th error).
- **Key-event sink, 3-argument form** (2 errors):
  `AdviseKeyEventSink` takes `(clientId, sink, foreground)` —
  no cookie; `UnadviseKeyEventSink` takes the client id. The
  dead `_keyEventSinkCookie` field was removed, not left lying
  around.
- **Wide-char case functions** (3 errors): `std::towlower` /
  `std::iswupper` / `std::towupper` are not members of `std`.
  `PhoneticEngine.cpp` and `PredictionEngine.cpp` now include
  `<cwctype>` and use the global `::towlower` / `::iswupper` /
  `::towupper`; the same sweep fixed every other `std::` wide
  char call in the tree (`AiAssistant.cpp`, `TextExpansion.cpp`,
  `VoiceTyping.cpp`).
- **SAPI without ATL** (1 error): `sphelper.h` pulls in
  `atlbase.h`, which is not installed on the GitHub runner.
  Token enumeration now uses only `sapi.h`
  (`CoCreateInstance(CLSID_SpObjectTokenCategory)` →
  `SetId(SPCAT_RECOGNIZERS)` → `EnumTokens`). No ATL install
  step; `sapi.lib` stays in the project.
- **Wide-char constant** (1 warning): the dari in
  `VoiceTyping.cpp:49` was a raw Bengali character in a wide
  character literal (`L'।'`), which MSVC reads as a
  multi-character constant. It is now `L'\u0964'`.
- **`/utf-8` in the project** (runtime correctness, new): all
  source files are UTF-8 and the phonetic engine's Bengali
  tables are wide-string literals — without `/utf-8` MSVC
  would decode them in the system code page and the tables
  would come out as mojibake at runtime even though they
  compile. Added to both Debug and Release in
  `KeyFlowTSF.vcxproj`.
- **Honest correction:** the 3 errors Milestones 3–8 called
  "mingw header gaps" were real code bugs — MSVC failed on the
  exact same calls, and the fixed service now compiles under
  mingw too (rc=0, all 14 TSF sources). The next GitHub run is
  the real proof; nothing here is marked COMPLETE.

## What is new in Milestone 8 — double-click installer

- **Installer audited against the real v1.1.0 outputs**
  (`installer/keyflow.iss`): DLL path, settings-app publish
  path and all 5 data JSON files verified against the actual
  build outputs. No GUID changed.
- **Desktop shortcut**: the installer now creates a "KeyFlow
  Settings" icon on the Desktop (on by default) as well as in
  the Start Menu.
- **Two honest checks instead of silent success**: the
  installer warns if the .NET 8 Desktop Runtime is missing
  (the settings window needs it; the keyboard does not), and
  verifies after install that the keyboard registration key
  exists — if regsvr32 failed, it says so instead of finishing
  with a green tick. Uninstall warns if the registration is
  still present afterwards.
- **One-command build** (`build/build-installer.ps1`): builds
  the DLL, publishes the settings app, runs Inno Setup, and
  verifies `KeyFlow-Setup-1.1.0.exe` exists — failing loudly
  on any step, never pretending success.
- **GitHub Actions workflow**
  (`.github/workflows/windows-build.yml`): builds the same
  Setup exe on a `windows-latest` runner and uploads it as an
  artifact. No secrets, no credentials, no code signing.
- **Install guide for the user** (`docs/INSTALLER.md`):
  double-click, Yes, "More info" → "Run anyway" (SmartScreen,
  unsigned), Next / Install / Finish — no coding, no commands.
- **Audit finding (honest correction):** the shipped JSON data
  files are NOT loaded by the TSF DLL at runtime in v1.1.0 —
  the DLL uses its built-in tables. Editing a shipped JSON
  file will not change typing behaviour. See
  `PROJECT_STATUS.md`, Known issue #24.
- **No Setup exe is included in this release.** The exe is
  produced by the first Windows build (GitHub runner or a
  Windows PC) — it was not built on the Linux VM, which has
  no Windows, MSVC, or .NET.

## What is new in 1.1.0 — voice typing

- **Voice typing through the Windows built-in speech recogniser
  (SAPI)**: hold the voice shortcut (default **Ctrl+Shift+D**) and
  speak; recognised text is inserted at the caret through the same
  transliteration / correction pipeline as typing (`taim` spoken in
  Bengali mode becomes টাইম; spoken punctuation — `dari`, `comma`,
  `full stop`, `new line` — becomes the symbol). Push-to-talk by
  default (listening only while the shortcut is held); with
  push-to-talk off, the same shortcut toggles listening.
- **The microphone never starts on its own**: not when the settings
  app opens, not when the IME activates, not when settings are
  reloaded. Turning voice on in the settings app only arms it.
- **Sensitive-field guard**: dictation is blocked in password /
  private / URL / e-mail / login / file-path / telephone fields
  (`IsSensitiveField`), exactly like correction. Low-confidence
  results (below the configured threshold, default 60%) are
  dropped, not inserted. Interim (partial) results are never
  inserted.
- **Bengali + English, auto mode**: Bengali needs the Bengali
  speech language pack installed on Windows, English needs the
  en-US pack. "Auto" follows the current typing language. A missing
  pack is reported — dictation stays off instead of recognising in
  the wrong language or sending audio anywhere.
- **Cloud speech is prepared but does NOT send**: a cloud
  speech-to-text provider sits behind the same approval gate as
  the AI HTTP client, but the audio-upload path is not implemented
  in this build — even an approved request sends nothing, and says
  so. The working path is the Windows built-in backend.
- **Settings app, 15th page (Voice Typing)**: enable, language,
  backend, minimum confidence, push-to-talk, shortcut (validated
  against all other shortcuts), and a "Check speech pack" button
  that really asks SAPI which recogniser tokens are installed.
  No fake microphone meter, no test recording — the page states
  plainly that live microphone recognition has not been tested.
- **No new files to ship**: the pipeline reuses the phonetic table,
  SAPI is part of Windows, and the speech packs are Windows
  optional features. `sapi.lib` was added to the TSF project link
  line. Full design, tests and limits: `docs/VOICE_TYPING.md`.

## What is included (from 1.0.0)

- **Genuine system-wide TSF IME** (`src/tsf/`): Bengali Avro-style
  phonetic typing with a full rule table for unseen words,
  fuzzy-tolerant lookup (`taim` / `time` -> টাইম in Bengali mode,
  `taim` -> Time in English mode), English typing, Ctrl+Space
  language switching, correct Unicode / combining characters /
  backspace / cursor / selection handling.
- **Offline prediction + auto-correction**, wired into typing:
  live suggestions, Tab / Ctrl+1..5 accept, Ctrl+Z undo,
  next-word candidates, personal-dictionary learning (gated by
  "Learn from my typing"), sensitive-field guard
  (`ITfInputScope`, conservative fallback).
- **On-screen suggestion bar**: candidate window with arrow-key
  navigation and Enter accept; positioned from the exact caret
  rectangle (`ITfContextView::GetTextExt`, Milestone 6) with a
  `GetCaretPos` fallback.
- **Live clipboard manager**: `AddClipboardFormatListener`
  monitoring (Milestone 6), searchable history, pin / delete /
  clear, retention + max-items rules, sensitive/empty exclusion,
  DPAPI-encrypted store (`dpapi-v1` format, plain pre-1.0 files
  migrate on save).
- **AI writing assistant**: offline transforms (grammar, rewrite,
  summarise, expand, translate, draft, explain) plus the
  provider-independent HTTP client (OpenAI / Gemini / Claude,
  user-owned DPAPI key, 30-second timeout) behind a double
  approval gate, in a global-shortcut panel (default
  Ctrl+Shift+A) with offline fallback on failure.
- **Settings app** (C# WPF, .NET 8, 15 pages): language, themes,
  fonts, accents, prediction, correction, clipboard, AI, voice
  typing, dictionary, shortcuts, snippets, emoji/Unicode,
  statistics, update, about. Every control is wired to
  `settings.json`; the TSF service re-reads it on Activate /
  focus (Milestone 6).
- **Text expansion / snippets, emoji + symbol + Unicode data,
  smart punctuation, typing statistics** wired to real events.
- **Privacy/security**: local-first, no telemetry by default, no
  typed-text logging, DPAPI-only secrets, import cannot enable
  telemetry. Reviews: `docs/PRIVACY.md` (updated for voice),
  `docs/SECURITY_REVIEW_M5.md`, `docs/SECURITY_REVIEW_M6.md`.
- **Installer**: Inno Setup 6 script (`installer/keyflow.iss`,
  unsigned — see below) and the exact Windows build guide
  (`build/WINDOWS_BUILD.md`).

## What was verified on Linux (this VM)

All portable logic was actually run here; exact counts are in
`PROJECT_STATUS.md` (Milestone 7 full sweep):

- Python twins: phonetic 119/119, prediction 38/38, clipboard
  44/44, clipboard encryption 10/10, AI 29/29, AI HTTP 21/21,
  suggestion bar 18/18, text expansion 28/28, statistics 11/11,
  **voice typing 56/56**.
- C++ engines on Linux (g++, `-Wall -Wextra`, no warnings):
  phonetic 91/91, prediction 26/26, clipboard 29/29, clipboard
  monitor rules + encrypted-store hook 17/17, AI 29/29,
  suggestion bar 18/18, expansion 28/28, statistics 11/11,
  **voice typing 37/37**.
- WPF validation (`src/app/validate.py`): PASS — 15 pages,
  127 `x:Name`s, 41 event handlers, 50 settings properties
  checked (44 from 1.0.0 + the 6 new voice properties).
- mingw-w64 cross-compile (Milestone 9): **all 14 TSF sources
  compile for Windows x64 (rc=0, no warnings)** — including the
  service, which Milestones 3–8 recorded as failing with 3
  "mingw header gaps". Those were real code bugs; the Milestone
  9 fixes compile under mingw too. The voice SAPI wrapper
  cross-compiles too; two design flaws in its first draft were
  caught on re-read before compiling (see
  `docs/VOICE_TYPING.md`).

## What remains UNTESTED on Windows (honest list)

Nothing in this release is marked COMPLETE — that status
requires the 5-point acceptance test on a real Windows 10 PC
(`tests/acceptance-checklist.md`):

1. **MSVC build**: the TSF service and the WPF app have never
   been compiled with MSVC / .NET. GitHub run #4 failed the
   MSVC build with 9 errors; Milestone 9 fixed all 9, and the
   fixed service now compiles under mingw (rc=0) — but only
   the next GitHub run proves the MSVC build passes.
2. **Acceptance test in Notepad / Word / Chrome**: typing,
   backspace, cursor, selection, mid-sentence language switch,
   reopen-apps stability, clean uninstall.
3. **Installer run**: `iscc keyflow.iss` + install/uninstall
   on Windows 10 (unsigned — see below).
4. **Runtime privacy audit**: a Windows run under a network
   monitor to prove nothing leaves the machine except an
   approved AI request (open item O4).
5. **Chrome address-bar composition** may reject TSF
   compositions (Known issue #5); the fallback is
   commit-on-each-keystroke for that context.
6. **Voice typing — live microphone never run.** SAPI start-up,
   the Bengali speech pack, real confidence values, dictation
   into Notepad/Word/Chrome, push-to-talk hold/release, and the
   sensitive-field block are all untested until the Windows
   acceptance test (new section in
   `tests/acceptance-checklist.md`). Dictated words are not
   counted in Statistics (deliberate — see
   `docs/VOICE_TYPING.md`).

## Installer warning (do not hide)

The installer is **unsigned**: Windows SmartScreen will warn on
first install until a code-signing certificate is bought and
added with SignTool. That is a packaging purchase, not a code
problem. `.NET 8 desktop runtime` is a prerequisite, not
bundled. 64-bit only.

## Source zip

`KeyFlow-1.1.0-installer-ready.zip` (next to this project)
contains this whole `project/` tree, including the Milestone 8
installer automation, excluding `__pycache__` and `.pyc` files.
Verify it with `unzip -l KeyFlow-1.1.0-installer-ready.zip`.
The earlier `KeyFlow-1.1.0-source.zip` (Milestone 7, same code
minus the installer automation) is kept unchanged.


## Milestone 11 (2026-12-10) — missing using directive

Run #6 failed Step 2 with 3x CS0246 in `src/app/AiHttpClient.cs`
(`HttpClient` / `HttpMethod` / `HttpRequestMessage` not found):
the file had `using System.Net.Http.Headers;` but not
`using System.Net.Http;`. One line added. Step 1 DLL, Step 0 and
NuGet restore all pass on run #6.


## Milestone 12 (2026-12-10) — explicit usings

Run #7 failed Step 2 with CS0103 (`Path`/`File`/`Directory` not
found) in 5 files despite `<ImplicitUsings>enable</ImplicitUsings>`
in the csproj. All 14 `.cs` files in `src/app` now carry explicit
usings, so the build no longer depends on implicit usings.
