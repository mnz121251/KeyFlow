"""KeyFlow prediction + auto-correction engine — portable reference
implementation (Python).

This is the portable logic twin of src/tsf/PredictionEngine.cpp.
It adds prediction on top of the phonetic engine
(src/common/phonetic/phonetic.py), which already does single-word
correction; this module adds:

  1. Completion: roman prefix -> ranked candidate words
     (Bengali results transliterated to Bengali script).
  2. Next-word prediction: previous word -> bigram list, with a
     top-frequency fallback when no bigram is known.
  3. Personal dictionary: words the user approves are learned,
     persisted to personal_dictionary.json, and ranked above all
     other words afterwards.
  4. Auto-correction: English mode uses the existing
     english_corrections table; Bengali mode transliterates.
     Corrections are undoable (undo_last) and are NEVER applied in
     a sensitive field (passwords, code, URLs, email addresses —
     spec section 2).

Data files (all flat maps, so the minimal C++ JSON reader can parse
them — see src/tsf/PredictionEngine.cpp):
  word_frequency.json     bn_words / en_words (word -> frequency),
                          bn_bigrams / en_bigrams (word -> [words])
  personal_dictionary.json  bn / en (word -> times learned)

Ranking (same in Python and C++):
  1. Personal-dictionary words first, by times learned (desc),
     then base frequency (desc), then alphabetically.
  2. All other words by frequency (desc), then alphabetically.
Bigram results keep their stored order (the list itself is ranked).

Run:  python3 prediction.py   (runs the built-in self-check)
"""
import importlib.util
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
FREQ_PATH = os.path.join(HERE, "word_frequency.json")
PERSONAL_PATH = os.path.join(HERE, "personal_dictionary.json")
PHONETIC_DIR = os.path.join(HERE, "..", "phonetic")
PHONETIC_PY = os.path.join(PHONETIC_DIR, "phonetic.py")
PHONETIC_JSON = os.path.join(PHONETIC_DIR, "bengali_phonetic.json")


def _load_phonetic_engine():
    """Import src/common/phonetic/phonetic.py by path (it is not a
    package) and return a PhoneticEngine instance. Transliteration
    lives there and is NOT duplicated here."""
    spec = importlib.util.spec_from_file_location(
        "keyflow_phonetic", PHONETIC_PY)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module.PhoneticEngine()


def _load_json(path, default):
    try:
        with open(path, encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError):
        return default


class PredictionEngine:
    def __init__(self, freq_path=FREQ_PATH, personal_path=PERSONAL_PATH,
                 phonetic=None):
        self.freq_path = freq_path
        self.personal_path = personal_path
        self.phonetic = phonetic or _load_phonetic_engine()
        freq = _load_json(freq_path, {})
        self.bn_words = freq.get("bn_words", {})
        self.en_words = freq.get("en_words", {})
        self.bn_bigrams = freq.get("bn_bigrams", {})
        self.en_bigrams = freq.get("en_bigrams", {})
        personal = _load_json(personal_path,
                              {"bn": {}, "en": {}})
        self.personal = {
            "bn": dict(personal.get("bn", {})),
            "en": dict(personal.get("en", {})),
        }
        # (original, corrected) of the last correction that changed
        # something; None when there is nothing to undo.
        self._last_correction = None

    # -- ranking ----------------------------------------------------
    def _rank_key(self, roman, freq_map, personal_map):
        """Sort key implementing the ranking rules in the module
        docstring. Lower sorts first."""
        if roman in personal_map:
            return (0, -personal_map[roman], -freq_map.get(roman, 0), roman)
        return (1, 0, -freq_map.get(roman, 0), roman)

    def _ranked(self, romans, mode):
        freq_map = self.bn_words if mode == "bn" else self.en_words
        personal_map = self.personal[mode]
        return sorted(romans,
                      key=lambda r: self._rank_key(r, freq_map, personal_map))

    def _display(self, roman, mode):
        """Roman word -> suggestion-bar text for the mode."""
        if mode == "bn":
            return self.phonetic.transliterate_word(roman)
        return roman

    # -- completion -------------------------------------------------
    def suggest_completion(self, prefix, mode, limit=5):
        """Words starting with `prefix` (roman, case-insensitive),
        best first. Bengali results are transliterated."""
        if mode not in ("bn", "en"):
            raise ValueError("mode must be 'bn' or 'en'")
        p = (prefix or "").lower()
        freq_map = self.bn_words if mode == "bn" else self.en_words
        personal_map = self.personal[mode]
        candidates = {r for r in freq_map if r.startswith(p)}
        candidates |= {r for r in personal_map if r.startswith(p)}
        ranked = self._ranked(candidates, mode)[:limit]
        return [self._display(r, mode) for r in ranked]

    # -- next word --------------------------------------------------
    def suggest_next(self, prev_words, mode, limit=5):
        """Next-word candidates after the last word in `prev_words`
        (a list of roman words, or one space-separated string).
        Falls back to the top-frequency words when no bigram is
        known for the last word."""
        if mode not in ("bn", "en"):
            raise ValueError("mode must be 'bn' or 'en'")
        if isinstance(prev_words, str):
            words = prev_words.split()
        else:
            words = list(prev_words)
        words = [w.strip(".,!?;:\"'()").lower() for w in words if w.strip()]
        bigrams = self.bn_bigrams if mode == "bn" else self.en_bigrams
        if words:
            nxt = bigrams.get(words[-1])
            if nxt:
                return [self._display(r, mode) for r in nxt[:limit]]
        # Fallback: top-frequency words (personal boost applies).
        freq_map = self.bn_words if mode == "bn" else self.en_words
        ranked = self._ranked(freq_map.keys(), mode)[:limit]
        return [self._display(r, mode) for r in ranked]

    # -- personal dictionary ---------------------------------------
    def learn_word(self, roman, mode):
        """Record `roman` as a user-approved word for `mode` and
        persist personal_dictionary.json. Returns the new count."""
        if mode not in ("bn", "en"):
            raise ValueError("mode must be 'bn' or 'en'")
        word = (roman or "").strip().lower()
        if not word:
            raise ValueError("cannot learn an empty word")
        self.personal[mode][word] = self.personal[mode].get(word, 0) + 1
        self._save_personal()
        return self.personal[mode][word]

    def _save_personal(self):
        data = {"bn": dict(sorted(self.personal["bn"].items())),
                "en": dict(sorted(self.personal["en"].items()))}
        with open(self.personal_path, "w", encoding="utf-8") as f:
            json.dump(data, f, ensure_ascii=False, indent=2, sort_keys=True)
            f.write("\n")

    # -- auto-correction -------------------------------------------
    def correct(self, word, mode, sensitive=False):
        """Auto-correct one word.

        Returns (output, changed, original). In a sensitive field
        (password, code, URL, email) the word is returned unchanged
        and nothing is recorded for undo. English mode uses the
        existing english_corrections table; Bengali mode
        transliterates the word.
        """
        if mode not in ("bn", "en"):
            raise ValueError("mode must be 'bn' or 'en'")
        if sensitive:
            return (word, False, word)
        if mode == "en":
            fixed = self.phonetic.correct_english(word)
        else:
            fixed = self.phonetic.transliterate_word(word)
        changed = fixed != word
        if changed:
            self._last_correction = (word, fixed)
        return (fixed, changed, word)

    def undo_last(self):
        """Return the original text of the last correction, or None
        if there is nothing to undo. Clears after use."""
        if self._last_correction is None:
            return None
        original = self._last_correction[0]
        self._last_correction = None
        return original


if __name__ == "__main__":
    import tempfile

    # Run the self-check against COPIES in a temp dir so the shipped
    # personal_dictionary.json is never polluted by learn_word tests.
    tmp = tempfile.mkdtemp(prefix="keyflow_pred_")
    import shutil
    shutil.copy(FREQ_PATH, os.path.join(tmp, "word_frequency.json"))
    personal_tmp = os.path.join(tmp, "personal_dictionary.json")
    with open(personal_tmp, "w", encoding="utf-8") as f:
        json.dump({"bn": {}, "en": {}}, f)

    eng = PredictionEngine(freq_path=os.path.join(tmp, "word_frequency.json"),
                           personal_path=personal_tmp)
    failures = []

    def check(name, got, expected):
        ok = got == expected
        if not ok:
            failures.append(name)
        print(f"{'PASS' if ok else 'FAIL'}: {name}: got {got!r} "
              f"(expected {expected!r})")

    def check_first(name, got_list, expected_first):
        got = got_list[0] if got_list else None
        check(name, got, expected_first)

    # --- completion by prefix (Bengali) ---
    check_first("bn completion 'a' -> ami first",
                eng.suggest_completion("a", "bn"), "আমি")
    check("bn completion 'a' contains amar",
          "আমার" in eng.suggest_completion("a", "bn"), True)
    check_first("bn completion 'bh' -> bhalo first",
                eng.suggest_completion("bh", "bn"), "ভালো")
    check_first("bn completion 'dh' -> dhaka first",
                eng.suggest_completion("dh", "bn"), "ঢাকা")
    check("bn completion 'ba' contains bangla",
          "বাংলা" in eng.suggest_completion("ba", "bn"), True)
    check("limit respected (bn, limit=3)",
          len(eng.suggest_completion("a", "bn", limit=3)), 3)

    # --- completion by prefix (English) ---
    check_first("en completion 'th' -> the first",
                eng.suggest_completion("th", "en"), "the")
    check_first("en completion 'go' -> good first",
                eng.suggest_completion("go", "en"), "good")
    check("en completion 't' contains time and thank",
          ("time" in eng.suggest_completion("t", "en")
           and "thank" in eng.suggest_completion("t", "en")), True)
    check("en completion case-insensitive 'TH'",
          eng.suggest_completion("TH", "en")[0], "the")

    # --- next word from bigrams ---
    check("bn next after 'ami'",
          eng.suggest_next(["ami"], "bn"), ["ভালো", "তোমাকে"])
    check("bn next after 'kemon'",
          eng.suggest_next(["kemon"], "bn"), ["আছো"])
    check("en next after 'thank'",
          eng.suggest_next(["thank"], "en"), ["you"])
    check_first("en next after 'i' -> am first",
                eng.suggest_next(["i"], "en"), "am")
    check_first("en next after 'good' -> morning first",
                eng.suggest_next(["good"], "en"), "morning")
    check("next accepts a plain string, uses last word",
          eng.suggest_next("thank you", "en"),
          ["are", "have", "can"])

    # --- fallback when no bigram ---
    check_first("en fallback (no bigram) -> the first",
                eng.suggest_next(["zzzz"], "en"), "the")
    check_first("bn fallback (no bigram) -> ami first",
                eng.suggest_next(["zzzz"], "bn"), "আমি")
    check("en fallback with empty history -> the first",
          eng.suggest_next([], "en")[0], "the")

    # --- personal-dictionary boost ---
    check("before learning, bn 's' top is salam (freq 70)",
          eng.suggest_completion("s", "bn")[0], "সালাম")
    eng.learn_word("shokal", "bn")
    check("after learning shokal, bn 's' top is shokal (boost beats freq)",
          eng.suggest_completion("s", "bn")[0], "সকাল")
    check("before learning, en 't' top is the (freq 120)",
          eng.suggest_completion("t", "en")[0], "the")
    eng.learn_word("tomorrow", "en")
    check("after learning tomorrow, en 't' top is tomorrow (rare beats frequent)",
          eng.suggest_completion("t", "en")[0], "tomorrow")
    eng.learn_word("keyflow", "en")
    check("learned word outside freq table is still suggested",
          eng.suggest_completion("key", "en"), ["keyflow"])

    # --- English correction ---
    check("en correct taim -> Time",
          eng.correct("taim", "en"), ("Time", True, "taim"))
    check("en correct tiem -> time",
          eng.correct("tiem", "en"), ("time", True, "tiem"))
    check("en correct teh -> the",
          eng.correct("teh", "en"), ("the", True, "teh"))
    check("en correct hello unchanged",
          eng.correct("hello", "en"), ("hello", False, "hello"))

    # --- Bengali correction = transliteration ---
    check("bn correct ami -> আমি",
          eng.correct("ami", "bn"), ("আমি", True, "ami"))

    # --- sensitive-field guard: never correct ---
    check("sensitive en: taim unchanged",
          eng.correct("taim", "en", sensitive=True),
          ("taim", False, "taim"))
    check("sensitive bn: ami unchanged",
          eng.correct("ami", "bn", sensitive=True),
          ("ami", False, "ami"))

    # --- undo ---
    eng2 = PredictionEngine(
        freq_path=os.path.join(tmp, "word_frequency.json"),
        personal_path=personal_tmp)
    check("undo with no correction -> None", eng2.undo_last(), None)
    eng2.correct("taim", "en")
    check("undo restores original", eng2.undo_last(), "taim")
    check("undo clears after use", eng2.undo_last(), None)
    eng2.correct("hello", "en")  # unchanged: nothing to undo
    check("undo after a no-change correction -> None",
          eng2.undo_last(), None)

    # --- persistence: learn, reload from disk, still boosted ---
    eng3 = PredictionEngine(
        freq_path=os.path.join(tmp, "word_frequency.json"),
        personal_path=personal_tmp)
    check("persistence: reloaded engine still boosts tomorrow",
          eng3.suggest_completion("t", "en")[0], "tomorrow")
    check("persistence: reloaded engine still boosts shokal",
          eng3.suggest_completion("s", "bn")[0], "সকাল")
    on_disk = json.load(open(personal_tmp, encoding="utf-8"))
    check("persistence: personal file holds learned counts",
          (on_disk["en"].get("tomorrow"), on_disk["bn"].get("shokal")),
          (1, 1))

    print()
    if failures:
        print(f"SOME FAILED ({len(failures)}): {failures}")
        sys.exit(1)
    print("ALL PASS")
    sys.exit(0)
