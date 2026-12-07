# KeyFlow v1 — Acceptance Checklist (5-point test + voice)

Run on the user's Windows 10 64-bit PC, after building and installing
(see `build/WINDOWS_BUILD.md`). One row per test app. A feature that
has not passed here is marked **not tested**, never "complete".

Mark each cell: PASS / FAIL / NOT TESTED. Write the app version and
Windows build next to the result (e.g. "Notepad 11.2405, Win 10
22H2 19045.4412").

## Test 1 — Bengali phonetic typing (Notepad, Word, Chrome)

In each app, switch KeyFlow to Bengali and type:

| Typed | Expected | Notepad | Word | Chrome (address bar) | Chrome (web form) |
|---|---|---|---|---|---|
| `ami` | আমি | | | | |
| `kh` | খ | | | | |
| `ng` | ং | | | | |
| `taim` | টাইম | | | | |
| `time` | টাইম (suggestion; must NOT become টিমে) | | | | |
| `bangla` | বাংলা | | | | |
| `kemon acho` | কেমন আছো | | | | |

Pass condition: every cell shows the expected text, with correct
joining and combining characters, in all four columns.

## Test 2 — Backspace, cursor, selection

| Action | Expected |
|---|---|
| Type `ami`, press Backspace once | `আম` (one logical character removed, no half-letter) |
| Type `kemon`, press Left arrow twice, type `a` | Cursor moves inside the composed text; text is not corrupted |
| Select `আমি`, type `tumi` | Selection is replaced by `তুমি` |
| Type `taim`, press Esc | Composition is cancelled; nothing is committed |

## Test 3 — Mid-sentence language switch

1. In Bengali mode type `ami ` (commits আমি + space).
2. Press Ctrl+Space (switch to English), type `time `.
3. Expected: `আমি time ` — no restart, no re-registration, no crash.
4. Press Ctrl+Space again, type `bhalo`.
5. Expected: `আমি time ভালো`.

## Test 4 — Reopen apps without crash

1. Close Notepad, Word, and Chrome completely.
2. Reopen each one, type `ami` in Bengali mode.
3. Expected: typing works in every app, no crash, no leftover
   composition window, no "ghost" text from the previous session.

## Test 5 — Clean uninstall

1. Uninstall KeyFlow from Settings > Apps (or run the uninstaller).
2. Open Windows Settings > Time & Language > Language > Keyboard.
3. Expected: KeyFlow is gone from the keyboard list entirely.
4. Run `regedit` and confirm there is no leftover
   `HKLM\SOFTWARE\Microsoft\CTF\TIP\{KeyFlow CLSID}` key.
5. Reboot, open Notepad, type normally.
6. Expected: normal typing works; no error, no missing-DLL popup.

## Test 6 — Voice typing (Milestone 7, v1.1.0)

Prerequisites: a working microphone, and the speech packs from
`build/WINDOWS_BUILD.md` Step 0 (Bengali pack for Bengali
dictation, English (US) pack for English dictation). In the
settings app, open the Voice page and press **Check speech pack**
first — it must say the pack is installed before any dictation
test. If it says the pack is missing, install it and re-check;
do not mark the test FAIL for a missing pack.

Setup: enable voice typing on the Voice page, press Save, and
leave push-to-talk ON (default) with the shortcut Ctrl+Shift+D.

| # | Action | Expected |
|---|---|---|
| 6.1 | In Notepad (Bengali mode), hold Ctrl+Shift+D and say "আমি ভালো আছি" | `আমি ভালো আছি` appears at the caret |
| 6.2 | Hold Ctrl+Shift+D and say "ami bhalo achi" (roman) | `আমি ভালো আছি` appears (roman is transliterated like typing) |
| 6.3 | Hold Ctrl+Shift+D and say "ami bhalo achi dari" | `আমি ভালো আছি।` — spoken `dari` becomes । |
| 6.4 | Switch to English mode, hold Ctrl+Shift+D and say "hello full stop" | `Hello.` appears |
| 6.5 | Hold Ctrl+Shift+D, say "hello", release the shortcut mid-sentence, keep speaking | Nothing more is inserted after release (push-to-talk stops listening) |
| 6.6 | Focus a password field (any app's login box), hold Ctrl+Shift+D and speak | **Nothing** is inserted anywhere |
| 6.7 | Mumble / whisper a word deliberately unclear, at the default 60% confidence | The result is dropped, not inserted as a wrong word |
| 6.8 | Turn voice OFF in the settings app, press Save, hold Ctrl+Shift+D and speak | Nothing happens (the shortcut is inert while disabled) |
| 6.9 | With push-to-talk OFF, press Ctrl+Shift+D once, speak, press it again | First press starts listening, second press stops it (toggle) |
| 6.10 | While a word is half-typed (composition showing), hold Ctrl+Shift+D and speak | The typed word is not clobbered; the result is skipped |

Pass condition: 6.1–6.4 insert the expected text, 6.5–6.10
behave as described. Note the confidence value is not shown
anywhere in this build — 6.7 is judged by the outcome only
(dropped vs inserted). Record the speech-pack versions and
microphone used in the results log.

---

## Results log (fill in on Windows — do NOT fill in on Linux)

| Date | Windows build | Tester | Test 1 | Test 2 | Test 3 | Test 4 | Test 5 | Test 6 (voice) | Notes |
|---|---|---|---|---|---|---|---|---|---|
| _not run yet_ | | | NOT TESTED | NOT TESTED | NOT TESTED | NOT TESTED | NOT TESTED | NOT TESTED | Phase 1, Milestone 1: code written on Linux, no Windows test yet. |
