# C++ phonetic engine check (Milestone 2)

The C++ `PhoneticEngine` is portable C++17 (no Windows headers), so
unlike the TSF service it CAN be compiled and run on Linux. This is
how the Milestone 2 fuzzy-parsing fix was verified — it is the only
C++ verification possible on this VM; the TSF service itself still
needs the Windows build in `build/WINDOWS_BUILD.md`.

## Run it

```bash
cd ~/workspace/keyflow/project
g++ -std=c++17 -Wall -Wextra tests/cpp_phonetic_check.cpp \
    src/tsf/PhoneticEngine.cpp -I src/tsf -o /tmp/test_engine
/tmp/test_engine
```

## Result (2026-12-07, Milestone 2)

**25/25 PASS, no compiler warnings.** Core examples (ami, kh, ng,
taim/time, bangla, taim->Time, tiem, teh) plus the fuzzy-only
spellings that Milestone 1's C++ reader could NOT parse
(`tyme`, `kamon`, `skool`, `bazar`, `tme`, `dhakha` — none of these
is in `word_dictionary`, so they pass only through
`ParseStringArrayMap`), plus new dictionary words (`baba`, `bondhu`,
`shundor`, `kotha`, `taka`) and new English corrections
(`accomodate`, `grammer`, `remeber`, `peopel`), plus
`SuggestBengali("time")[0] == টাইম`.

## Result (2026-12-07, Milestone 3, Part A — Avro rule table)

**91/91 PASS, no compiler warnings** (`g++ -std=c++17 -Wall -Wextra`).
All 25 Milestone 2 checks above, plus 66 new checks mirroring
`phonetic.py`: the 36 required words (`kolom` … `lekha`, incl. the
case checks `Taka` -> টাকা and `poRa` -> পড়া), the new conjuncts
(`Sht`, `ShTh`, `ShN`, `Shk`, `Shp`, `hm`, `ddh`), `rri`
(`rriShi` -> ঋষি, `krriShN` -> কৃষ্ণ), `ng` (`rong` -> রং,
`angga` -> আঙ্গা), `y`/`w`/`H` (`biye`, `koy`, `duHkh`, `gOla`),
reph (`srm` -> সর্ম, `drm` -> দর্ম), and the whole-line checks
(`ami 123` -> আমি ১২৩, `ami.` -> আমি।, `dhaka.` -> ঢাকা।).
New C++ entry point for the line checks: `Transliterate()`.

## What this proves — and what it does not

- Proves: the C++ JSON reader now parses `fuzzy_variants`
  (string -> string[]) correctly, and the C++ lookup order matches
  the Python twin (`phonetic.py`, 53/53 PASS at Milestone 2).
- Milestone 3, Part A proves in addition: the C++ character
  fallback mirrors the Python Avro rule table exactly
  (`phonetic.py` 119/119 PASS; this check 91/91 PASS) — same
  case-sensitive tokenisation, inherent-`o` drop, reph/ra-phala,
  `ng`/`y`/`w`/`H`, dari and digit rules, and the same dictionary
  overrides for words the rules get wrong.
- Does NOT prove: anything about TSF, COM, composition, or typing
  in a real Windows app. That still needs the acceptance checklist
  (`tests/acceptance-checklist.md`) on the user's Windows 10 PC.
