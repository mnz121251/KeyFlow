# Voice typing (Milestone 7, v1.1.0)

Hold a shortcut and speak; KeyFlow types what you said. This page is
the whole design: the backends, the pipeline, the guards, and — most
importantly — what has **not** been tested.

## Honest status

**CODE-COMPLETE, NOT TESTED ON WINDOWS.** The portable pipeline is
verified on Linux (Python twin + C++ twin, both ALL PASS — see below).
The SAPI backend is real, complete source that cross-compiles under
mingw (see `build/CROSS_COMPILE.md`), but **no microphone has ever
been run against it**: there is no microphone, no Windows, and no
speech language pack in this Linux VM. A live dictation test on a
real Windows 10 PC is still required — see
`tests/acceptance-checklist.md`, section "Voice typing (Milestone 7)".
Nothing in this document claims otherwise, and the settings app's
Voice page says the same thing on screen.

## How it works

```
microphone ──> SAPI in-process recogniser (CLSID_SpInprocRecognizer)
                   │ dictation grammar (SPLO_STATIC)
                   │ SPEI_RECOGNITION (final) / SPEI_HYPOTHESIS (partial)
                   ▼
            VoiceTypingWin (src/tsf/VoiceTypingWin.h/.cpp, Windows-only)
                   │ text + confidence (0..1) + interim flag
                   ▼
            VoiceTypingEngine (src/tsf/VoiceTyping.{h,cpp}, portable)
                   │ guards → spoken punctuation → transliterate/correct
                   ▼
            TSF service: InsertCommittedText (async edit session)
                   ▼
            text appears at the caret in the focused app
```

### 1. The backend — Windows built-in speech recognition (SAPI)

`VoiceTypingWin` creates an in-process SAPI recogniser with the
default audio input and a dictation grammar. Recognition events are
drained from SAPI's own notify callback
(`SetNotifyCallbackFunction`) — SAPI calls the callback on a thread
it owns, and draining `ISpEventSource::GetEvents` from inside that
callback is the documented pattern. There is deliberately **no
worker thread of our own**: draining from another thread would risk
cross-thread COM calls on a reco context created on the TSF thread.

* **Language.** Bengali needs a recogniser token with the
  `Language=445` attribute, English (US) needs `Language=409`.
  `SetLanguage()` enumerates installed tokens (`SpEnumTokens`) and
  returns false when none matches. On Windows 10 the Bengali pack is
  an optional "Speech" language feature (Settings → Time & Language
  → Language → Bengali → Options → Speech). Without it, Bengali
  dictation is unavailable and `Start()` refuses to run — it never
  silently recognises in the wrong language and never sends audio
  anywhere as a fallback.
* **"Auto" language** follows the current typing language at the
  moment listening starts (Bengali typing → Bengali recogniser).
* **Confidence.** The average `SREngineConfidence` of the phrase's
  elements (0..1), from `ISpRecoResult::GetPhrase`. Hypotheses
  report 0 — the portable engine rejects them as interim anyway.
* **Threading.** The callback only drains and forwards; it never
  calls TSF directly. The service's `OnVoiceResult` inserts through
  an `TF_ES_ASYNCDONTCARE` edit session (`InsertCommittedText`),
  which is the safe call from a non-TSF thread. It never touches
  `_stats`, the suggestion bar or the composition buffer from that
  thread. `Stop()` sets the grammar inactive, clears the notify
  callback and sets the stopping flag before releasing anything, so
  no callback can deliver after teardown begins. The focused context
  is tracked via `OnPushContext` / `OnPopContext` and guarded by a
  critical section (`_voiceLock`), because the callback has no
  context of its own.

### 2. The portable pipeline — `VoiceTypingEngine`

Portable C++17 (`src/tsf/VoiceTyping.{h,cpp}`) with an exact Python
twin (`src/common/voice/voice_typing.py`). Same guards, same spoken-
punctuation tables, same transliteration / correction, same cloud
gate. Any change must be made in both files and re-verified with
`python3 voice_typing.py` plus `tests/cpp_voice_check.cpp`.

Guards, in order — a result is dropped (not inserted) when:

1. voice typing is disabled in settings;
2. the focused field is sensitive (`IsSensitiveField` — password,
   private, URL, e-mail, login, file path, telephone). **Dictation
   into a password field is impossible by design**, not by policy;
3. the result is interim (a hypothesis that may still change);
4. the text is empty;
5. confidence is below the configured threshold (default 0.60).

Then, in order:

* **Spoken punctuation** becomes the symbol before anything else:
  Bengali — `dari` → ।, `comma` → `,`, `proshno` → `?`,
  `notun line` → newline, `notun onuchhed` → blank line;
  English — `full stop` / `period` → `.`, `question mark` → `?`,
  `comma`, `colon`, `semicolon`, `new line`, `new paragraph`.
  Matching is whole-phrase only, so "comma" inside "command" is
  untouched.
* **Bengali mode:** text already in Bengali script passes through
  unchanged; roman text is transliterated word by word through the
  same `PhoneticEngine` typing uses — so `taim` → টাইম, `ami` →
  আমি, `time` → টাইম (the fuzzy variant, not টিমে).
* **English mode:** each word goes through the English correction
  table (`taim` → Time, `teh` → the), then sentence starts are
  capitalised.

The result is the text to insert, plus a word count. Dictated
words are **not** counted in Statistics and are **not** learned
from (the learning gate is typing-only by design) — an honest
limit, stated here and on the Voice page.

### 3. The cloud backend — prepared, gated, NOT sending

A cloud speech-to-text provider (OpenAI / Gemini / Claude) is
prepared behind the same approval gate as the AI HTTP client
(`src/common/ai/ai_http.py`, `AiHttpClient.cs`):

* `PrepareCloud` builds the request (provider, endpoint, audio
  length, disclosure, key redacted to `Bearer ***`) and it is sent
  only after explicit user approval.
* **In this build `ApproveCloud` returns sent=false even for an
  approved request: the audio-upload path is not implemented.**
  The gate exists, but nothing can leave the machine through it,
  and the error says so plainly. The working path is the Windows
  built-in backend.

### 4. Starting and stopping — the microphone is never automatic

The microphone starts **only** when the user presses the voice
shortcut in the focused app (default **Ctrl+Shift+D** — validated
against all other shortcuts, no duplicates allowed):

* **Push-to-talk (default):** listening starts on key-down and
  stops on key-up. Releasing the shortcut stops the recogniser.
* **Continuous mode (push-to-talk off):** the same shortcut toggles
  listening on and off.

It does **not** start when the settings app opens, when the IME
activates, or when settings are reloaded. Turning voice on in the
settings app only arms it. If voice is turned off while listening,
the recogniser stops; if the language changes while listening, it
restarts with the new language.

While a composition is in progress (the user is mid-word typing),
a recognition result is skipped rather than clobbering the typed
word. Dictation resumes on the next result.

## Settings

| Setting (settings.json) | Default | Notes |
|---|---|---|
| `VoiceEnabled` | `false` | Arms voice typing; does not start the mic |
| `VoiceLanguage` | `"bn"` | `"bn"` \| `"en"` \| `"auto"` (follows typing) |
| `VoiceBackend` | `"windows"` | `"windows"` \| `"cloud"` (cloud not implemented) |
| `VoiceMinConfidencePercent` | `60` | Integer percent — the service's minimal JSON reader parses integers only |
| `VoicePushToTalk` | `true` | Hold to dictate; off = toggle |
| `VoiceShortcut` | `"Ctrl+Shift+D"` | Validated like every other shortcut; the service parses it from settings.json, so a changed shortcut actually works (an unparsable value keeps the previous one) |

The settings app's Voice page (15th page) edits all of these, shows
the backend description honestly, and has a **Check speech pack**
button that really asks SAPI which recogniser tokens are installed
(`VoiceService.CheckSpeechPack`, late-bound COM — no fake meter, no
test recording). The page also states plainly that live microphone
recognition has not been tested in this build.

## Files

| File | What it is |
|---|---|
| `src/common/voice/voice_typing.py` | Python twin of the pipeline + self-check |
| `src/tsf/VoiceTyping.h` / `.cpp` | Portable C++17 pipeline (same logic) |
| `src/tsf/VoiceTypingWin.h` / `.cpp` | Windows-only SAPI backend (`#ifdef _WIN32`) |
| `src/app/VoiceService.cs` | Settings-app side: backend text + real SAPI token check |
| `tests/cpp_voice_check.cpp` | C++ driver (mirrors the Python checks) |
| `src/tsf/KeyFlowTextService.{h,cpp}` | Wiring: shortcut, `OnVoiceResult`, settings reload, `Deactivate` stop |
| `src/app/Settings.cs`, `MainWindow.xaml(.cs)` | Voice settings + 15th settings page |

## Tests (Linux, this VM)

| Check | Result |
|---|---|
| Python twin `voice_typing.py` | ALL PASS (guards, Bengali roman/script, spoken punctuation, English correction, auto-resolution, cloud gate, config validation) |
| C++ driver `cpp_voice_check.cpp` (`-Wall -Wextra`, no warnings) | **37 checks, 0 failures — ALL PASS** |
| WPF `validate.py` | PASS (15 pages, 127 x:Names, 41 handlers, none missing) |
| mingw cross-compile | See `build/CROSS_COMPILE.md` — the SAPI wrapper is included; the TSF service error count stays at the 3 known header gaps |

The one bug the self-check caught, fixed in this milestone: the
Python twin's first run lost "new line" — `str.split()` splits on
the `\n` tokens spoken punctuation had just produced. Both twins
now split on spaces only, and both have a regression check for
`hello new line world` → `Hello\nWorld` (and `new paragraph` →
blank line). The mingw cross-compile caught 4 more errors in the
first SAPI draft (bugs #12–#15 in `build/CROSS_COMPILE.md`):
`GetEvent` does not exist (it is `GetEvents`, batched); an
LPARAM→pointer cast needs `reinterpret_cast`; `GetText` takes
`(start, count, useTextReplacements)`; the element type is
`SPPHRASEELEMENT`. All four would also have failed on MSVC.

## Known limits (stated, not hidden)

1. **Live microphone recognition never run here.** SAPI start-up,
   the Bengali speech pack, real confidence values, and dictation
   into Notepad/Word/Chrome are all untested until the Windows
   acceptance test.
2. **Dictated words are not counted in Statistics** (the SAPI
   callback thread must not touch the statistics counters).
3. **No live microphone meter** in the settings app — the Voice
   page can only check which speech packs are installed, not
   whether the microphone hears you.
4. **Cloud speech is prepared but does not send** (audio upload
   not implemented); the settings page says so.
5. **"Auto" language resolves at start time** — switching the
   typing language mid-dictation does not switch the recogniser
   until listening restarts.
6. **A result arriving mid-composition is skipped**, not queued.
7. **Chrome address-bar composition risk** (see `PROJECT_STATUS.md`
   Known issues) applies to dictation too: if composition fails
   there, the fallback is the same commit path typing uses.
