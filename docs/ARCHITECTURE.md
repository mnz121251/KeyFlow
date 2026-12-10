# KeyFlow — Architecture (Phase 1, Milestone 1)

Date: 2026-12-07. Target: Windows 10 64-bit (also Windows 11, no
Windows 11-only APIs). Decision: native TSF-first (user chose TSF over
Keyman on 2026-12-07). Status: architecture decided, code written,
**nothing tested on Windows yet** — see `PROJECT_STATUS.md`.

## 1. The system in one picture

```
Physical keyboard
      |
      v
Windows TSF (Text Services Framework)  <-- the OS input pipeline
      |
      v
KeyFlowTSF.dll  (C++, COM, in-process)  -- ITfTextInputProcessor
  - KeyEventSink: eats roman keystrokes, keeps a roman buffer
  - Composition: shows live Bengali text while typing
  - PhoneticEngine: roman -> Bengali / English correction (offline)
      |
      |  reads/writes the same JSON config
      v
KeyFlow.Settings.exe  (C# WPF, .NET 8)  -- settings app (separate process)
  - language, prediction on/off, correction on/off, theme
      |
      v
%AppData%\KeyFlow\settings.json   (local only, never uploaded)
bengali_phonetic.json             (shipped next to the DLL)
```

There is no fake textbox IME anywhere in this design. If TSF does
not deliver a keystroke, nothing is typed. That is the whole point.

## 2. Component decisions

| Component | Choice | Why |
|---|---|---|
| Input engine | C++ + Windows TSF (`ITfTextInputProcessor`) | The only genuine system-wide route on Windows. A keyboard-layout DLL (MSKLC) cannot do multi-letter phonetic rules (`taim` -> টাইম); a global keyboard hook can inject text but cannot do composition, cursor-aware editing, or per-field input scopes correctly. |
| Settings app | C# + .NET 8 + WPF | Best for Windows 10. WinUI 3 was rejected for v1: its packaging (MSIX / Windows App SDK runtime) is riskier on Windows 10, needs a newer runtime, and makes side-loading harder for a first test install. WPF runs on the shared .NET 8 desktop runtime and starts fast on low-spec PCs. |
| Local data | SQLite (v2) | Dictionary, personal words, clipboard history, statistics. v1 does not need a database yet — the phonetic table is JSON and settings are JSON — so SQLite is introduced in Phase 5/6, not now. Introducing it early would add a dependency with no user. |
| Config | JSON (`settings.json`) | Human-readable, exportable/importable, and readable by both the C++ service and the C# app without a shared binary format. |
| Secrets | Windows DPAPI | API keys (v2 AI assistant) are encrypted with the user's Windows login. No hardcoded keys, ever. Nothing in v1 stores a secret. |
| Installer | Inno Setup 6 | Free, professional, Windows 10 friendly, admin install, `regsvr32` registration in `[Run]`. MSIX was rejected for v1: it cannot easily register a TSF TIP. |
| Phonetic data | `bengali_phonetic.json` | One table, two implementations (C++ + Python twin) with the same lookup order, so the logic can be verified on Linux even though TSF cannot. |

## 3. Why WPF over WinUI 3 (recorded decision)

- Windows 10 is the target. WinUI 3 apps need the Windows App SDK
  runtime; on a fresh Windows 10 machine that is an extra install
  that can fail, and unpackaged WinUI 3 deployment is still fiddly.
- WPF on .NET 8 is a single shared-runtime install, well understood,
  and the settings app is a simple window — it does not need WinUI 3's
  newer controls.
- This can be revisited in Phase 4 if the premium UI needs controls
  WPF cannot do well. It is a UI decision, not an engine decision,
  and changing it later does not touch the TSF DLL.

## 4. How Bengali typing actually works (the hard part)

1. TSF calls `OnKeyDown` for each keystroke while KeyFlow is active.
2. Printable letters are appended to a **roman buffer** (`taim`),
   not sent to the app. The buffer is the unit of editing.
3. The buffer is transliterated by `PhoneticEngine` and shown as a
   live **composition** (`ITfComposition`) in the focused app.
4. Space / Enter / punctuation ends the composition and commits.
5. **Backspace deletes one roman keystroke and re-transliterates.**
   This is the key correctness decision: deleting one UTF-16 code
   unit of Bengali text would leave half a combining character
   (e.g. a bare `া` or a broken juktakkhor). Deleting from the roman
   buffer and re-rendering cannot do that.
6. **Cursor / selection:** TSF owns the caret. The service only edits
   through `ITfEditSession` with a valid `TfEditCookie`, on TSF's
   edit thread. Direct document writes outside an edit session are
   forbidden by TSF and are not done anywhere in this codebase.
7. **Language switch (Ctrl+Space):** clears the buffer and flips the
   mode flag. No restart, no re-registration.

### Milestone 2 composition review (2026-12-07) — three real bugs found by re-reading the code

1. **Space/Enter committed in two async edit sessions.** The old
   path called `EndComposition(commit)` and then
   `InsertCommittedText(" ")` — two `TF_ES_ASYNCDONTCARE` sessions
   whose execution order is not guaranteed, so the space could land
   before the word. Fixed: `CommitBufferWithSeparator` commits
   word + separator in ONE session.
2. **OnTestKeyDown contradicted OnKeyDown.** It ate Backspace /
   Space / Return / Escape unconditionally, while OnKeyDown only
   ate them with a non-empty buffer — so with an empty buffer
   Backspace would not delete the host's previous character.
   Fixed: the test now eats those keys only while a composition is
   in progress.
3. **Context reference leak.** `StartComposition` adopted
   `_pContext` but nothing released it, leaking one reference per
   word. Fixed: `EndComposition`, `CommitBufferWithSeparator`, and
   `OnCompositionTerminated` (null-checked safety net) release it.
4. **Inherent-vowel words.** The character fallback renders a
   written `o` as the vowel sign ো, but in words like `shokti`
   (শক্তি, not শোক্তি) that `o` is inherent. Fixed for common words
   by dictionary entries (16 added in Milestone 2); a full Avro
   rule table for arbitrary words is still Phase 3 work, and the
   fallback is still approximate for unseen words.

## 5. Fuzzy phonetic — why it is not just Avro

Strict Avro transliteration of `time` is টি + মে = টিমে. The user
wants টাইম. So lookup is word-first, not character-first:

1. word dictionary (`ami` -> আমি)  2. fuzzy variants (`time` -> টাইম)
3. single-token map (`kh` -> খ)   4. longest-match characters (fallback)

Full rules: `src/common/phonetic/fuzzy_rules.md`.
English correction uses a separate table and only applies on commit,
only when enabled, and never in sensitive fields.

## 6. Technical risks (honest list)

1. **TSF integration is the biggest risk.** TSF's COM surface is
   large and unforgiving: wrong threading (must be STA/apartment),
   wrong edit-session usage, or a missed `Release()` will crash the
   host app (Word, Chrome) or leak the composition. Mitigation: the
   service is small, edits only happen inside `ITfEditSession`, and
   Milestone 2 is a minimal proof that types in Notepad before any
   feature is added.
2. **Composition in browsers.** Chrome and Edge use TSF differently
   from Notepad/Word (they implement their own `ITfContext` handling
   and sometimes reject compositions in the address bar). The
   acceptance test explicitly covers Chrome; if Chrome rejects the
   composition, the fallback is commit-on-each-keystroke for that
   context — tracked as a known risk, not assumed away.
3. **Input-scope detection — implemented in Milestone 2, not yet
   tested on Windows.** `IsSensitiveField` now queries `ITfInputScope`
   on the context (no edit cookie is needed for that query — the
   Milestone 1 comment claiming otherwise was wrong) and treats
   password / private / URL / e-mail / file-path / telephone scopes
   as sensitive. Conservative fallback: if the scope cannot be
   determined, the field is treated as sensitive and correction is
   skipped. Consequence: hosts that do not expose an input scope
   (plain Notepad) will not get English auto-correction in v1 — the
   safe trade-off, to be revisited in Phase 3 after Windows tests
   show which hosts report which scopes.
4. **GUIDs are real since Milestone 2.** Class GUID, both profile
   GUIDs, the project GUID, and the installer AppId were generated
   with uuid4 on 2026-12-07 and are recorded in
   `build/WINDOWS_BUILD.md` step 2. Do NOT regenerate them per
   rebuild — that would create a second registration.
5. **No code-signing certificate (v1).** SmartScreen will warn on
   first install. Expected; documented in the installer script and
   in `build/WINDOWS_BUILD.md`.
6. **.NET 8 desktop runtime.** The settings app needs it. The
   installer does not bundle it in v1; the build guide lists it as
   a prerequisite. Offline installs need the runtime installer
   bundled — Phase 10 work.
7. **64-bit only.** The DLL is x64. It will not load in 32-bit apps
   on 64-bit Windows (TSF loads the matching-bitness TIP; 32-bit apps
   get the 32-bit TIP, which does not exist in v1). This is a known
   limitation: a 32-bit build is a later packaging step if needed.

## 7. Privacy and security (v1)

- All processing is local and offline. There is no network call in
  the TSF DLL or the settings app.
- No typing data is stored in v1. The phonetic engine keeps no log.
- No telemetry. `TelemetryEnabled` defaults to `false` and there is
  no telemetry code to enable — the setting exists so the choice is
  explicit in the UI later.
- Password / sensitive fields: correction and (in v2) learning are
  skipped there. The scope check is implemented (Milestone 2, risk 3)
  but not yet tested on Windows.

## 8. Performance budget (v1)

- Idle CPU: ~0% (the DLL does nothing until a keystroke arrives).
- Typing latency: transliteration is a dictionary lookup + a short
  longest-match scan — microseconds, not milliseconds.
- No background threads in the TSF DLL in v1. No local AI models.
- Settings app startup: a single WPF window, no heavy controls.

## 10. Milestone 4 (2026-12-07) — prediction wired in, clipboard + AI cores

The v1/v2 order above was kept, but the three engines that v2 needs
were built now as portable, Linux-testable cores, because their
logic does not need Windows to be verified — only their Windows
wiring does (and that wiring is what stays untested).

- **Prediction wired into the TSF service.** The service now owns a
  `PredictionEngine` and maintains a live suggestion list for the
  current composition buffer: the transliteration candidate first,
  then prediction completions (personal dictionary first, then
  frequency), de-duplicated, at most 5. Tab accepts the top
  suggestion, Ctrl+1..5 accept a numbered one (plain digit keys
  still type digits — using them for accept would break numbers).
  Accepting a suggestion learns the word, because accepting is the
  user's explicit approval. Commits now go through
  `PredictionEngine::Correct` (English corrections table, Bengali
  transliteration) with exactly one `IsSensitiveField` query per
  commit; a correction that changed a word records undo state, and
  Ctrl+Z replaces the last committed word with the original via a
  new `ReplaceLastWord` edit session (range shifted back over the
  separator + word). The suggestion bar UI itself does not exist
  yet — the service exposes the list; the bar is a Phase 5
  follow-up. Next-word context (`_prevWords`, last 2 committed
  roman words) is kept for Phase 5.
- **Clipboard manager core.** One semantics, three twins: Python
  (`src/common/clipboard/clipboard.py`, 34/34 incl. SQLite schema
  checks), portable C++ (`src/tsf/ClipboardManager.h/.cpp`,
  29/29), C# (`src/app/ClipboardStore.cs`, wired to the settings
  app's Clipboard page: search box, history list, pin/delete/clear/
  refresh — all acting on the real store). Rules: sensitive and
  empty items are never stored; pinned first, then newest; purge
  and max-items eviction never touch pinned items; persistence is
  a JSON file in the same format in all three; the SQLite schema
  (`src/common/clipboard/schema.sql`) is the Phase 6 migration
  target and is validated against a real in-memory SQLite database
  by the Python self-check. Live clipboard monitoring
  (`AddClipboardFormatListener`) is NOT in this milestone — the
  store is built, the watcher is the Phase 6 follow-up, and the UI
  says so.
- **AI writing assistant abstraction.** Provider-independent in
  all three twins (Python 30/30, C++ 29/29, C# `AiAssistant.cs`
  with an offline test panel in the settings app). Offline mode is
  the only mode that runs: rule-based grammar fix, tone rewrites,
  extractive summarise, mechanical expand, word-by-word
  translation from a small dictionary, template replies,
  dictionary explanations. External mode is prepared, never sent:
  `PrepareExternal` builds the request (endpoint, disclosure, key
  redacted) and returns it pending; `Approve` returns sent=false
  in this milestone because the HTTP client is Phase 7 — and says
  so in its disclosure. There is deliberately no `HttpClient`
  anywhere in the C# file. API keys are never embedded, logged or
  passed around: the settings app stores them only as a DPAPI blob
  (`Dpapi.cs`, already built in Milestone 3).
- **Project-file fix found by this milestone.** `PredictionEngine.cpp`
  was never listed in `KeyFlowTSF.vcxproj` — the MSVC build would
  have linked without the prediction engine even though the service
  calls it. It, `ClipboardManager.cpp` and `AiAssistant.cpp` are
  now listed. Two more real bugs were found by the AI driver (both
  would have failed on MSVC too): a missing `<cwctype>` include for
  `std::towlower`/`std::towupper`, and a capitalisation check that
  tested "is a letter" instead of "is uppercase", so every rewrite
  replacement came out capitalised.

## 11. Milestone 7 (2026-12-07) — voice typing

The last unstarted prompt feature. Same pattern as the earlier
engines: a portable pipeline verified on Linux (Python twin +
C++ twin, same logic, same tests), a Windows-only backend, and
service wiring — with the Windows runtime test still outstanding.

- **Portable pipeline (`VoiceTypingEngine`).** Guards in order
  (disabled → sensitive field → interim → empty → below the
  confidence threshold), then spoken punctuation, then the same
  transliteration / correction typing uses (roman Bengali through
  `PhoneticEngine`, English through the correction table, sentence
  capitalisation). Python twin `src/common/voice/voice_typing.py`
  and C++ `src/tsf/VoiceTyping.{h,cpp}` must be changed together.
  One real bug found by the Python self-check and fixed in both:
  `str.split()` dropped the `\n` tokens spoken punctuation had
  just produced, so "new line" vanished — both twins now split on
  spaces only.
- **Windows backend (`VoiceTypingWin`, SAPI).** In-process
  recogniser, default audio input, dictation grammar, events
  drained from SAPI's own notify callback (no worker thread of our
  own — cross-thread COM on a context created on the TSF thread
  would be unsafe). Language by token attribute (`Language=445`
  Bengali, `Language=409` en-US); a missing pack is reported, never
  worked around. Two design fixes made while writing it: the first
  draft waited on an event SAPI owns (the handle comes from
  `GetNotifyEventHandle()`, not from us) and `CoTaskMemFree`'d an
  `ISpRecoResult*` interface pointer (it must be `Release()`d) —
  both were caught on re-read before any compile, and the file was
  rewritten on the callback design. The mingw cross-compile then
  caught 4 more errors in the first SAPI draft (bugs #12–#15 in
  `build/CROSS_COMPILE.md`): `GetEvent` does not exist (it is
  `GetEvents`, batched); an LPARAM→pointer cast needs
  `reinterpret_cast`, not `static_cast`; `GetText` takes
  `(start, count, useTextReplacements)` — the whole phrase is
  `GetText(SP_GETWHOLEPHRASE, SP_GETWHOLEPHRASE, TRUE, ...)`; and
  the element type is `SPPHRASEELEMENT`. All four would also have
  failed on MSVC.
- **Service wiring.** The microphone starts only on the voice
  shortcut (Ctrl+Shift+D): push-to-talk by default, toggle when
  push-to-talk is off. Never on Activate, never on a settings
  reload. `OnVoiceResult` runs on a SAPI thread and inserts only
  through the async `InsertCommittedText` path; it never touches
  statistics, the suggestion bar or the composition buffer, so
  dictated words are not counted (stated, not hidden). The focused
  context is tracked via `OnPushContext` / `OnPopContext` under a
  critical section. `sapi.lib` was added to the vcxproj link line.
- **Settings app.** 15th page (Voice Typing): enable, language,
  backend, minimum confidence, push-to-talk, shortcut (validated
  against all others, mirrored on the Shortcuts page like the
  language switch), and a "Check speech pack" button that really
  enumerates SAPI recogniser tokens (`VoiceService.cs`, late-bound
  COM). No fake microphone meter, no test recording.
- **Cloud speech** is prepared behind the same approval gate as
  the AI HTTP client, but the audio-upload path is not
  implemented — even an approved request sends nothing, and says
  so. Full design, tests and limits: `docs/VOICE_TYPING.md`.

## 12. Milestone 9 (2026-12-10) — TSF sink registration, corrected

GitHub Actions run #4 proved the 3 errors Milestones 3–8 had
recorded as "mingw header gaps" were real code bugs: MSVC
failed on the exact same calls. The correct sink pattern,
now in `KeyFlowTextService.cpp`:

- Thread-manager events: `QueryInterface(IID_ITfSource)` on
  the thread manager, then `AdviseSink(IID_ITfThreadMgrEventSink,
  static_cast<ITfThreadMgrEventSink*>(this), &cookie)` on
  Activate and `UnadviseSink(cookie)` on Deactivate. There is
  no `AdviseThreadMgrEventSink` method on `ITfThreadMgr`.
  (Plain `this` does not compile here — the service inherits
  `IUnknown` through four TSF interfaces, so the sink must be
  passed as the `ITfThreadMgrEventSink` subobject.)
- Key events: `AdviseKeyEventSink(clientId, sink, TRUE)` —
  three arguments, no cookie — and `UnadviseKeyEventSink
  (clientId)` on Deactivate. No cookie field is kept.

Two more Milestone 9 rules recorded here because they will
bite again otherwise: wide-char case functions are the
*global* `::towlower` / `::towupper` / `::isw*` from
`<cwctype>`, never `std::`; and SAPI token enumeration must
not use `sphelper.h` (it drags in ATL, which the GitHub
runner does not install) — use `ISpObjectTokenCategory`
from `sapi.h` only. The project also now builds with
`/utf-8`, because every source file is UTF-8 and the Bengali
tables are wide-string literals: without it MSVC would
decode them in the system code page at runtime.
