# KeyFlow phonetic — fuzzy-matching rules

Source of truth for the rules: `bengali_phonetic.json` in this folder.
Portable implementation: `phonetic.py` (Python, verified on Linux).
Native implementation: `../../tsf/PhoneticEngine.cpp` (C++, Windows-only
build, same lookup order — see that file's comments).

## Lookup order (never skip a step)

1. **Word dictionary** (`word_dictionary`) — exact common words.
   `ami` -> আমি, `bangla` -> বাংলা, `kemon` -> কেমন.
   This is what makes Bengali vowel behaviour correct for common words
   (the `o` in `kemon` is inherent, not `ো` — a character-only rule
   would produce `কেমোন`, which is wrong).
2. **Fuzzy variants** (`fuzzy_variants`) — near-spellings.
   `time` -> টাইম, `taim` -> টাইম, `tyme` -> টাইম, `kamon` -> কেমন.
   The user must NOT have to memorise one exact Avro spelling.
3. **Single-token map** — `kh` -> খ, `ng` -> ং (word-end) / ঙ (mid-word).
4. **Character-by-character longest-match transliteration** — fallback
   for unseen words only: conjuncts (3 chars) > consonants/vowels
   (2 chars) > single letters. A consonant followed by a vowel emits
   the vowel sign; a consonant followed by a consonant inserts `্`
   (hasanta) to form a juktakkhor. The full rule table (case-sensitive
   tokenisation, inherent-`o` drop, reph/ra-phala, `ng`, `y`, `w`,
   `H`, dari) is `avro_rules.md` in this folder (Milestone 3, Part A).

## The `taim` / `time` rule (the core requirement, 2026-12-07)

| Input | Bengali mode | English mode |
|---|---|---|
| `taim` | টাইম | Time (auto-correct) |
| `time` | টাইম (first suggestion; never টিমে) | time (unchanged) |
| `tiem` | — | time (auto-correct) |
| `teh` | — | the (auto-correct) |

Why `time` must not become টিমে in Bengali mode: a strict Avro
transliteration of `ti` + `me` gives টি + মে. KeyFlow intercepts the
whole word first (steps 1–2) and offers the intended word টাইম.
In English mode the same keystrokes are an English word, so no
Bengali conversion happens at all. The current language mode decides
which table is consulted — the suggestion bar shows the other
language's candidate as a secondary option.

## English auto-correction rules

- Table: `english_corrections` in the JSON (taim, tiem, teh, recieve…).
- Correction is undoable instantly: Ctrl+Z or Backspace restores the
  typed text. This behaviour is required, not optional.
- Correction NEVER runs in password fields, code, URLs, or email
  addresses. The TSF service must check the input scope / field type
  before applying any correction (see `docs/ARCHITECTURE.md`, §Privacy).
- Correction can be turned off completely in the settings app.

## What is NOT done yet (Phase 3)

- Full Avro rule table for arbitrary unseen words — **DONE in
  Milestone 3, Part A (2026-12-07)**: see `avro_rules.md` in this
  folder. Case-sensitive tokenisation, inherent-`o` drop rule,
  reph/ra-phala, `ng`, `y`, `w`, `H`, dari, and the new conjuncts
  (`Sht`, `ShTh`, `ShN`, `Shk`, `Shp`, `hm`, `ddh`) plus `rri`.
  Verified: `python3 phonetic.py` 117/117 PASS and the C++ twin
  (`../../../tests/cpp_phonetic_check.md`). Known limits are listed
  in `avro_rules.md` ("Known limits of this table") — the dictionary
  stays the fix for words the rules get wrong (`kormo`, `shona`,
  `shobai`, `prithibi`, `hawa`).
- Personal dictionary learning (user-approved words ranked higher).
- Context-aware next-word prediction (v2, not MVP v1).
- All of the above must be validated by typing real Bengali in
  Notepad / Word / Chrome on Windows 10 — see
  `../../../tests/acceptance-checklist.md`.
