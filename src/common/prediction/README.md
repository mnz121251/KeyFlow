# KeyFlow prediction + auto-correction — API and ranking rules

Offline prediction and auto-correction for KeyFlow (Phase 3,
Milestone 3, Part B). Portable twins with identical behaviour:

- Python: `src/common/prediction/prediction.py`
  (run `python3 prediction.py` for the built-in self-check)
- C++17: `src/tsf/PredictionEngine.h` / `src/tsf/PredictionEngine.cpp`
  (no Windows headers; tested on Linux with
  `tests/cpp_prediction_check.cpp`)

Both use the phonetic engine for Bengali transliteration and English
correction — transliteration is **not** reimplemented here. The
phonetic engine lives in `src/common/phonetic/phonetic.py` and
`src/tsf/PhoneticEngine.{h,cpp}`.

## Data files

All flat maps only, so the minimal C++ JSON reader can parse them
(no nesting beyond one level of string → string arrays).

| File | Contents |
| --- | --- |
| `word_frequency.json` | `bn_words` / `en_words`: roman word → frequency (85 Bengali, 76 English). `bn_bigrams` / `en_bigrams`: word → [next words] (20 Bengali, 17 English). |
| `personal_dictionary.json` | `bn` / `en`: learned word → times learned. Starts empty (`{}` per language); written by `learn_word` / `LearnWord`. |

## API

Modes: `"bn"` (Python) / `bengaliMode=true` (C++), `"en"` / `false`.

| Python | C++ | Behaviour |
| --- | --- | --- |
| `suggest_completion(prefix, mode, limit=5)` | `SuggestCompletion(prefix, bengaliMode, limit=5)` | Words whose roman form starts with `prefix` (case-insensitive), best first. Bengali results are transliterated to Bengali script; English results are plain words. A learned word not in the frequency table is still suggested. |
| `suggest_next(prev_words, mode, limit=5)` | `SuggestNext(prevWords, bengaliMode, limit=5)` | Next-word candidates after the last word of `prev_words` (a list, or one space-separated string in Python). Bengali results transliterated. If no bigram is known for the last word, falls back to the top-frequency words. |
| `learn_word(roman, mode)` → count | `LearnWord(roman, bengaliMode)` | Adds the word to the personal dictionary (or increments its count) and persists `personal_dictionary.json` immediately. |
| `correct(word, mode, sensitive=False)` → `(output, changed, original)` | `Correct(word, bengaliMode, sensitive=false)` → `Correction{output, changed, original}` | English: the existing `english_corrections` table (`taim`→`Time`, `tiem`→`time`, `teh`→`the`, …). Bengali: transliteration (`ami`→`আমি`). With `sensitive=True` the word is returned unchanged and nothing is recorded for undo. Only a correction that actually changes the word is recorded. |
| `undo_last()` → original or `None` | `UndoLast()` → `std::optional<std::wstring>` | Original text of the last correction that changed something. Clears after use; returns `None` / `nullopt` when there is nothing to undo. |

## Ranking rules

1. **Personal-dictionary words first**, ordered by times learned
   (descending), then base frequency (descending), then
   alphabetically. A learned rare word therefore outranks a frequent
   unlearned word — e.g. after learning `tomorrow` (freq 68),
   completion for `t` in English returns `tomorrow` ahead of `the`
   (freq 120).
2. **All other words by frequency** (descending), then alphabetically
   (ties are deterministic, never insertion-order dependent).
3. **Bigram results keep their stored order** — the list in
   `word_frequency.json` is the ranking (e.g. `ami` →
   `bhalo, tomake`; `i` → `am, will, have, like, need`).
4. The no-bigram fallback uses rule 1–2 over the whole frequency
   table (personal boost applies there too).

## Sensitive fields — never correct

`correct(..., sensitive=True)` returns the input unchanged in both
modes and records nothing for undo. The TSF service must pass
`sensitive=True` for password fields, code editors, URLs and email
addresses (spec section 2). Prediction suggestions are unaffected —
only auto-correction is suppressed.

## Known limits

- Transliteration quality is whatever the phonetic engine produces:
  a few roman spellings transliterate imperfectly through its
  character fallback (e.g. `bhalobasha` → ভালোবাশা, `shobai` →
  শোবাই, `achen` → অছেন). Those words are in the frequency table so
  they can still be suggested, but their displayed Bengali form is
  wrong until the phonetic word dictionary gains them. This is a
  phonetic-engine limit, not a prediction bug — see
  `src/common/phonetic/phonetic.py` (Phase 3 work).
- The C++ JSON reader is minimal by design (flat maps only). If a
  data file is malformed, the affected section is skipped and the
  built-in tables are used instead; typing never breaks.
- Nothing here is tested on Windows yet: the TSF wiring
  (suggestion bar, Ctrl+Z undo hookup, sensitive-field detection
  from the actual edit control) and real typing tests on the user's
  Windows 10 PC are still open — see `tests/prediction_check.md`.
