# Prediction + auto-correction — test results log

Phase 3, Milestone 3, Part B. Offline prediction + auto-correction
engine (Python twin + C++ mirror). Date: 2026-12-07. Machine: Linux
VM, g++ 13.3.0, python3. All runs below were made from
`~/workspace/keyflow/project/`.

## Data files (validated)

- `src/common/prediction/word_frequency.json` — valid JSON.
  `bn_words` 85, `en_words` 76, `bn_bigrams` 20, `en_bigrams` 17
  (spec required ≥60 / ≥60 / ≥15 / ≥15).
- `src/common/prediction/personal_dictionary.json` — valid JSON,
  `{"bn": {}, "en": {}}` (starts empty; the shipped file was verified
  still empty after the test runs — the self-checks learn into temp
  copies only).

## Python self-check — 38/38 PASS

Command:

```
python3 src/common/prediction/prediction.py
```

Result: `ALL PASS` (exit 0). Coverage:

- Completion by prefix, Bengali: `a` → আমি first, contains আমার;
  `bh` → ভালো first; `dh` → ঢাকা first; `ba` contains বাংলা;
  limit=3 returns exactly 3.
- Completion by prefix, English: `th` → the first; `go` → good
  first; `t` contains time and thank; `TH` (uppercase) → the first.
- Next word from bigrams: `ami` → [ভালো, তোমাকে];
  `kemon` → [আছো]; `thank` → [you]; `i` → am first;
  `good` → morning first; plain-string input `"thank you"` uses the
  last word → [are, have, can].
- Fallback when no bigram: `zzzz` → the (en) / আমি (bn); empty
  history → the.
- Personal-dictionary boost: before learning, `s` (bn) top is সালাম
  (freq 70) and `t` (en) top is the (freq 120); after
  `learn_word("shokal", "bn")` the `s` top is সকাল, and after
  `learn_word("tomorrow", "en")` the `t` top is tomorrow — a learned
  rare word outranks a frequent word. A learned word outside the
  frequency table (`keyflow`) is still suggested for prefix `key`.
- English correction: `taim` → (Time, changed), `tiem` → (time,
  changed), `teh` → (the, changed), `hello` → unchanged.
- Bengali correction: `ami` → (আমি, changed).
- Sensitive-field guard: `correct("taim", "en", sensitive=True)` →
  (taim, unchanged); `correct("ami", "bn", sensitive=True)` →
  (ami, unchanged).
- Undo: fresh engine → None; after correcting `taim`, `undo_last()`
  → `taim`; second call → None (clears after use); after a no-change
  correction → None.
- Persistence: a new engine reloaded from the same temp personal
  file still boosts tomorrow and shokal; the file on disk holds
  `en.tomorrow = 1`, `bn.shokal = 1`.

## C++ driver — 26/26 PASS, no warnings

Command:

```
g++ -std=c++17 -Wall -Wextra tests/cpp_prediction_check.cpp \
    src/tsf/PredictionEngine.cpp src/tsf/PhoneticEngine.cpp \
    -I src/tsf -o /tmp/cpp_prediction_check
/tmp/cpp_prediction_check
```

Compile: exit 0, **zero warnings**. Run: `ALL PASS (26 checks)`,
exit 0. The driver deletes its temp personal file
(`/tmp/cpp_prediction_personal.json`) first, so the shipped
`personal_dictionary.json` is never touched. Coverage mirrors the
Python checks: bn/en completion (`a` → আমি, `bh` → ভালো,
`th` → the, `go` → good, `t` contains time + thank), bigrams
(`ami` → [ভালো, তোমাকে], `thank` → [you], `i` → am), fallback
(`zzzz` → the / আমি), boost (`tomorrow` and `shokal` outrank `the`
and `সালাম` after learning; `keyflow` suggested), correction
(`taim` → Time, `tiem` → time, `ami` → আমি, `hello` unchanged),
sensitive guard (both modes unchanged), undo (none → `taim` →
none), persistence across a reload (tomorrow + shokal still boosted).
The persisted temp file after the run is valid JSON:
`{"bn": {"shokal": 1}, "en": {"keyflow": 1, "tomorrow": 1}}`.

## What was NOT changed

`PROJECT_STATUS.md`, `README.md`, `src/common/phonetic/*` and
`src/app/*` were not edited (verified by mtime). The phonetic engine
was only imported (Python) / included (C++) for transliteration and
English correction. A `__pycache__` created in `src/common/phonetic/`
by the Python import was removed.

## Known issues found (not prediction bugs)

Transliteration quality comes from the phonetic engine's character
fallback: `bhalobasha` → ভালোবাশা (should be ভালোবাসা),
`shobai` → শোবাই (should be সবাই), `achen` → অছেন (should be
আছেন). These words are suggested correctly as roman keys, but their
displayed Bengali form is wrong until the phonetic word dictionary
gains them. No prediction test asserts those spellings.

## What remains untested on Windows

- The TSF service wiring: feeding `PredictionEngine` from the live
  text service, showing results in the suggestion bar, keyboard
  navigation/acceptance of a suggestion.
- Hooking `Correct`/`UndoLast` to real typing and Ctrl+Z /
  Backspace behaviour in Notepad, Word and Chrome.
- Sensitive-field detection from the actual edit control (password
  fields, code editors, URL bars, email fields) — the guard itself
  is tested, but the caller that decides `sensitive=true` does not
  exist yet.
- Loading the JSON files from their installed location next to the
  DLL (Linux tests use absolute paths); path handling on Windows.
- Real typing tests on the user's Windows 10 PC (spec section 6
  acceptance tests) and the Phase 3 Windows typing tests for the
  expanded word lists.
