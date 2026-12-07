# KeyFlow phonetic — Avro rule table (Milestone 3, Part A, 2026-12-07)

Source of truth for the rules: `bengali_phonetic.json` in this folder.
Portable implementation: `phonetic.py` (Python, verified on Linux).
Native implementation: `../../tsf/PhoneticEngine.cpp` (C++, same lookup
order and same rules — any change must be made in both and re-verified
with `python3 phonetic.py` plus `tests/cpp_phonetic_check.cpp`).

This is the full Avro-style rule table for the character fallback —
the path taken only when a word is in neither `word_dictionary` nor
`fuzzy_variants`. It is case-sensitive: this is the Avro convention,
and it is what the Milestone 2 fallback lacked (it lowercased
everything, so T=ট vs t=ত, S=ষ vs s=স and R=ড় vs r=র were lost).

## Lookup order (unchanged)

1. **Word dictionary** — exact common words, lowercased lookup.
2. **Fuzzy variants** — near-spellings, lowercased lookup.
3. **Single-token map** — `kh` -> খ, `ng` -> ং (word-end form),
   `kkh` -> ক্ষ, `Sht` -> ষ্ট … (case-sensitive).
4. **Character fallback below** — case-sensitive, longest match.

## The rules

### 1. Case-sensitive tokenisation

Longest match over conjuncts + consonants + vowels + digits, case
preserved. Dictionary/fuzzy lookup stays lowercased, but the
character fallback sees the original case: `Taka` -> টাকা (T=ট),
`poRa` -> পড়া (R=ড়), `Sht` -> ষ্ট. New table entries that make
this work: consonant `Sh` = ষ (Avro: capital `Sh` is ষ, matching
`S` = ষ) and the vowels/signs `O` = ও/ো, `rri` = ঋ/ৃ.

### 2. Initial 'a' = আ

A bare `a` with no pending consonant is আ, not অ. The table's
independent `a` = অ is never emitted on this path; it exists only
as a fallback value. `alo` -> আলো, `amar` -> আমার.
After a consonant, `a` is the sign া as before (`ka` -> কা).

### 3. Lowercase 'o' = inherent vowel; capital 'O' = ো

After a pending consonant, a written lowercase `o` is the inherent
অ: it is **dropped** when the next token is a consonant, conjunct
or digit, and emitted as ো only when the next token is a vowel,
punctuation, or end of word. Capital `O` always takes the sign ো.
`kagoj` -> কাগজ (o dropped before j), `sagor` -> সাগর,
`kalo` -> কালো (final o -> ো), `gOla` -> গোলা (capital O).
Dropping the `o` clears the pending consonant: the next consonant
is written with no hasanta (`bortoman` -> বর্তমান, not বর্ত্মান),
and the র + ্ sequence that results renders as reph
(`sorkar` -> সরকার, encoded স + র + ্ + ক + া + র).

### 4. Reph and ra-phala ('r')

Token `r` while a consonant is pending:

- next token is a consonant/conjunct -> **reph**: emit র + ্
  (U+09B0 U+09CD) after the pending consonant, then the next
  consonant is emitted normally (pending=False, so no hasanta
  before it). `srm` -> সর্ম, `drm` -> দর্ম.
- next token is a vowel, punctuation or end -> **ra-phala**:
  hasanta + র (্র), pending stays True. `kra` -> ক্রা,
  `kriya` -> ক্রিয়া, `priya` -> প্রিয়া.

If no consonant is pending, `r` is a plain র.
In practice the reph rendering usually arises without this branch:
a dropped `o` leaves `r` as a plain consonant and the following
consonant takes the hasanta (`sorkar`, `bortoman` — same encoding,
same rendering). The explicit branch covers bare `CrC` clusters.

### 5. 'ng'

- Before `k`/`kh`/`g`/`gh`, or before a vowel -> ঙ, pending=True.
  `angga` -> আঙ্গা (`ngg` conjunct = ঙ্গ).
- Otherwise (end of word, or before another consonant) -> ং,
  pending=False. `rong` -> রং, word-end `ng` alone -> ং (as before).
- The `ngk` (ঙ্ক) and `ngg` (ঙ্গ) conjuncts still win by longest
  match where they apply.

### 6. 'y'

- Pending consonant -> ্য (hasanta + য), pending stays True.
  `bidyaloy` -> বিদ্যালয়.
- Previous token was a vowel -> য় (U+09DF). `biye` -> বিয়ে,
  `koy` -> কয়, `hoy` -> হয়.
- Otherwise -> য. `ya` -> যা.
- After য় the pending state is True (য় is a consonant letter),
  so a following vowel takes its sign (`biye` -> বিয়ে, not বিয়এ).

### 7. 'w' and 'H'

- `w` after a pending consonant -> ্ব (hasanta + ব), pending
  stays True. `shwa` -> শ্বা.
- `w` otherwise -> ও. After it the pending state is True, so a
  following vowel takes its sign (`wa` -> ওয়া).
- `H` is always ঃ (visarga, `special_signs` in the JSON).
  `duHkh` -> দুঃখ.

### 8. Punctuation and digits

- A trailing `.` on a word is the dari `।`: `ami.` -> আমি।,
  `dhaka.` -> ঢাকা।. Other punctuation (`?` `,` `!` `:` `;`) is
  kept as-is.
- Digits map to Bengali digits (`ami 123` -> আমি ১২৩).

### 9. New table entries (Milestone 3, Part A)

- `independent_vowels` / `vowel_signs`: `rri` = ঋ / ৃ,
  `O` = ও / ো.
- `conjuncts`: `Sht` = ষ্ট, `ShTh` = ষ্ঠ, `ShN` = ষ্ণ,
  `Shk` = ষ্ক, `Shp` = ষ্প, `hm` = হ্ম, `ddh` = দ্ধ.
- `consonants`: `Sh` = ষ (needed so the `Sh…` conjuncts and
  capital-S words tokenise; not in the original task list, added
  because without it `Sh` fell apart into `S` + `h`).
- `word_dictionary`: `kormo` = কর্ম, `shona` = শোনা,
  `shobai` = সবাই — see "Why the dictionary still matters".

## The `rri` overlap rule (found while verifying)

When a conjunct ending in `r` (`kr`, `tr`, `pr`, `str` …) overlaps
the 3-letter vowel `rri`, the vowel wins: the split is `k` + `rri`,
not `kr` + `ri`. `krriShN` -> কৃষ্ণ, `rriShi` -> ঋষি, `rriN` -> ঋণ.
The 2-letter vowel `ri` does **not** win: `kriya` -> ক্রিয়া and
`priya` -> প্রিয়া must keep the ra-phala reading, so a bare `kri`
is read as ক্রি and `prithibi` lives in the dictionary as পৃথিবী.

## Why the dictionary still matters

No rule can be 100% right for written `o`, because the same
spelling is অ in one word and ও in another. The dictionary is the
Avro way to resolve that — it is not a workaround, it is the design:

| Word | Rule alone gives | Correct | Why |
|---|---|---|---|
| `kormo` | কর্মো (final o -> ো) | কর্ম | final o is inherent here |
| `shona` | শনা (o dropped) | শোনা | o is ও here |
| `chokh` | ছখ্ / চখ | চোখ | o is ও here |
| `dokan` | দকান | দোকান | o is ও here |
| `shobai` | শবাই (sh = শ) | সবাই | sh = স in this word |
| `prithibi` | প্রিথিবি (pri = প্রি) | পৃথিবী | pri = পৃ here, see §9 |
| `hawa` | হাওা (w = ও) | হাওয়া | w between vowels is ওয় |

Rule for maintainers: if a common word comes out wrong, add a
dictionary override and note it here — do not bend the rule to fit
one word, and do not change the expected Bengali to a wrong
spelling.

## Known limits of this table

- `kri` is genuinely ambiguous (কৃ in কৃষ্ণ/পৃথিবী, ক্রি in
  ক্রিয়া/প্রিয়া). The table takes the ra-phala reading; write
  কৃ-words with `rri` (`krriShN`) or add a dictionary override.
- `w` between vowels should be ওয় in correct Bengali
  (হাওয়া, দোয়া, খাওয়া) but the table emits ও; common words are
  dictionary overrides (`hawa`).
- A written `o` before `w` is dropped by rule 3, so `dowa` alone
  gives দওয়া; it needs a dictionary override if it is ever added.
- Unseen words outside the dictionary are best-effort. Real
  Windows typing tests (see `../../../tests/acceptance-checklist.md`)
  are still the way to grow the dictionary.

## Verification

`python3 phonetic.py` — 117 checks, all PASS (2026-12-07):
53 pre-existing (Milestone 1–2) + 64 new (36 required words incl.
`Taka`/`poRa` case checks, plus `Sh…` conjuncts, `rri`, `ng`,
`y`, `w`, `H`, reph, dari and digit checks). The C++ twin passes
the same checks — see `../../../tests/cpp_phonetic_check.md`.
