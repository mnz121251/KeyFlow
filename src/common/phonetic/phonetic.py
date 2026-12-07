"""KeyFlow phonetic engine — portable reference implementation (Python).

This is the portable logic twin of src/tsf/PhoneticEngine.cpp.
It loads src/common/phonetic/bengali_phonetic.json and implements:

  1. Word-level lookup first (word_dictionary) — exact common words.
  2. Fuzzy-variant lookup (fuzzy_variants) — near-spellings such as
     "time" -> "টাইম" in Bengali mode, "taim" -> "Time" in English mode.
  3. Character-by-character longest-match transliteration as a fallback
     for unseen words (consonants, vowel signs, conjuncts, digits).

Milestone 3, Part A (2026-12-07): the character fallback is now a
full Avro rule table — see avro_rules.md in this folder. It is
case-sensitive (T=ট vs t=ত, S=ষ vs s=স, R=ড় vs r=র), treats a
written lowercase 'o' after a consonant as the inherent vowel (drops
it before a consonant, ো only before a vowel/punctuation/end), and
handles reph, 'ng', 'y', 'w' and 'H' per the Avro convention.
Dictionary/fuzzy lookup stays lowercased. The dictionary is still
the Avro way to resolve the অ/ও ambiguity no rule can settle
('kormo' -> কর্ম, 'shona' -> শোনা, 'chokh' -> চোখ, 'dokan' ->
দোকান) — see avro_rules.md, "Why the dictionary still matters".

Run:  python3 phonetic.py          (runs the built-in self-check)
      python3 test_phonetic.py     (runs the acceptance examples)
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
JSON_PATH = os.path.join(HERE, "bengali_phonetic.json")


def load_table(path=JSON_PATH):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


class PhoneticEngine:
    def __init__(self, table=None):
        self.table = table or load_table()
        self.words = self.table.get("word_dictionary", {})
        self.fuzzy = self.table.get("fuzzy_variants", {})
        self.corrections = self.table.get("english_corrections", {})
        self.consonants = self.table.get("consonants", {})
        self.conjuncts = self.table.get("conjuncts", {})
        self.vowels = self.table.get("independent_vowels", {})
        self.signs = self.table.get("vowel_signs", {})
        self.digits = self.table.get("digits", {})
        self.special = self.table.get("special_signs", {})
        # Longest-match keys, longest first. Case-sensitive: 'T' (ট)
        # and 't' (ত) are different keys. 'w' and 'H' are not in any
        # map — they are handled by special rules in
        # _transliterate_chars — but they must still tokenise.
        self._keys = sorted(
            set(self.conjuncts) | set(self.consonants) | set(self.vowels)
            | set(self.digits) | {"w", "H"},
            key=len, reverse=True,
        )

    # -- Bengali mode -------------------------------------------------
    def transliterate_word(self, word):
        """Transliterate one roman word to Bengali script.

        Dictionary/fuzzy lookup is lowercased; the character fallback
        is case-sensitive (Avro: T=ট vs t=ত, S=ষ vs s=স, R=ড় vs r=র).
        A trailing '.' is the Bengali dari '।' (see avro_rules.md).
        """
        if word.endswith("."):
            return self.transliterate_word(word[:-1]) + "।"
        w = word.lower()
        if w in self.words:
            return self.words[w]
        if w in self.fuzzy:
            return self.fuzzy[w][0]
        # Single-token fast path: "kh" -> "খ", "ng" -> "ং" (word-end form).
        if w == "ng":
            return "ং"
        if word in self.consonants:
            return self.consonants[word]
        if word in self.conjuncts:
            return self.conjuncts[word]
        return self._transliterate_chars(word)

    def _tokenize(self, w):
        """Longest-match split of a case-sensitive roman string."""
        tokens = []
        i = 0
        while i < len(w):
            matched = None
            for key in self._keys:
                if w.startswith(key, i):
                    matched = key
                    break
            if matched is None:
                tokens.append(w[i])  # unknown char: its own token
                i += 1
            else:
                # "krri": the 3-letter vowel "rri" (ৃ) wins over a
                # conjunct ending in 'r' ("kr") when they overlap —
                # the split is k + rri, not kr + ri. Single-'r' "ri"
                # does NOT win: "kriya" stays kr + i + ya = ক্রিয়া,
                # and "prithibi" stays প্রিথিবি (dictionary override).
                if (
                    matched in self.conjuncts
                    and matched.endswith("r")
                    and w.startswith("rri", i + len(matched) - 1)
                ):
                    matched = matched[:-1]
                tokens.append(matched)
                i += len(matched)
        return tokens

    def _is_cons_like(self, tok):
        """True for a token that behaves as a consonant for lookahead:
        consonants, conjuncts, digits and 'w' (ব-ফলা). 'H' (ঃ) is a
        sign, not a consonant, so it does not count here."""
        return (
            tok in self.consonants
            or tok in self.conjuncts
            or tok in self.digits
            or tok == "w"
        )

    def _transliterate_chars(self, w):
        """Avro rule table for unseen words (see avro_rules.md).

        Tokenises first so rules 3–5 can look at the next token:
        lowercase 'o' drops before a consonant, 'r' becomes reph
        before a consonant, and 'ng' becomes ঙ/ং by what follows it.
        """
        tokens = self._tokenize(w)
        out = []
        # True when the last emitted unit was a bare consonant waiting
        # for a vowel sign (or a hasanta + next consonant).
        pending_consonant = False
        prev_token = None
        for idx, tok in enumerate(tokens):
            nxt = tokens[idx + 1] if idx + 1 < len(tokens) else None
            if tok in self.digits:
                out.append(self.digits[tok])
                pending_consonant = False
            elif tok == "ng":
                # Rule 5: ঙ before k/kh/g/gh or a vowel, else ং.
                if nxt is not None and (
                    nxt in ("k", "kh", "g", "gh") or nxt in self.vowels
                ):
                    out.append("ঙ")
                    pending_consonant = True
                else:
                    out.append("ং")
                    pending_consonant = False
            elif tok == "r":
                # Rule 4: reph before a consonant, ra-phala otherwise.
                if pending_consonant:
                    if nxt is not None and self._is_cons_like(nxt):
                        out.append("র্")  # reph; pending=False below
                        pending_consonant = False
                    else:
                        out.append("্র")  # ra-phala; pending stays True
                else:
                    out.append("র")
                    pending_consonant = True
            elif tok == "y":
                # Rule 6: ্য after a consonant, য় after a vowel,
                # otherwise য.
                if pending_consonant:
                    out.append("্য")  # ya-phala; pending stays True
                elif prev_token is not None and prev_token in self.vowels:
                    out.append("য়")
                    # য় is a consonant letter: a following vowel
                    # takes its sign (biye -> বিয়ে, not বিয়এ).
                    pending_consonant = True
                else:
                    out.append("য")
                    pending_consonant = True
            elif tok == "w":
                # Rule 7: ্ব after a consonant, otherwise ও.
                if pending_consonant:
                    out.append("্ব")  # wa-phala; pending stays True
                else:
                    out.append("ও")
                    # As with য়, a following vowel takes its sign
                    # (hawa -> হাওয়া, not হাওআ; wa -> ওয়া).
                    pending_consonant = True
            elif tok == "H":
                # Rule 7: 'H' is always the visarga ঃ.
                out.append(self.special.get("H", "ঃ"))
                pending_consonant = False
            elif tok in self.conjuncts:
                if pending_consonant:
                    out.append("্")
                out.append(self.conjuncts[tok])
                pending_consonant = True
            elif tok in self.consonants:
                if pending_consonant:
                    out.append("্")
                out.append(self.consonants[tok])
                pending_consonant = True
            elif tok in self.vowels:
                if tok == "a" and not pending_consonant:
                    # Rule 2: a bare 'a' (no pending consonant) is আ,
                    # not অ — the table's independent 'a' is only a
                    # fallback and is never emitted here.
                    out.append("আ")
                elif tok == "o" and pending_consonant:
                    # Rule 3: lowercase 'o' after a consonant is the
                    # inherent vowel — drop it before a consonant/
                    # conjunct/digit, emit ো only before a vowel,
                    # punctuation or end of word. Capital 'O' never
                    # reaches this branch: it always takes the sign.
                    if nxt is not None and self._is_cons_like(nxt):
                        pass  # dropped; inherent vowel, no sign
                    else:
                        out.append("ো")
                    pending_consonant = False
                elif pending_consonant:
                    out.append(self.signs.get(tok, self.vowels[tok]))
                    pending_consonant = False
                else:
                    out.append(self.vowels[tok])
                    pending_consonant = False
            else:
                # Unknown character (punctuation etc.): keep it as-is
                # so nothing is lost.
                out.append(tok)
                pending_consonant = False
            prev_token = tok
        return "".join(out)

    def transliterate(self, text):
        """Transliterate a whole line, word by word, preserving spaces."""
        return " ".join(self.transliterate_word(w) for w in text.split(" "))

    def suggest_bengali(self, word):
        """Candidate list for the suggestion bar (Bengali mode)."""
        w = word.lower()
        candidates = []
        if w in self.words:
            candidates.append(self.words[w])
        if w in self.fuzzy:
            for c in self.fuzzy[w]:
                if c not in candidates:
                    candidates.append(c)
        t = self.transliterate_word(word)
        if t and t not in candidates:
            candidates.append(t)
        return candidates

    # -- English mode -------------------------------------------------
    def correct_english(self, word):
        """Return the corrected English word, or the word unchanged."""
        w = word.lower()
        if w in self.corrections:
            fixed = self.corrections[w]
            # Preserve leading capitalisation: "Taim" -> "Time".
            if word and word[0].isupper():
                fixed = fixed[0].upper() + fixed[1:]
            return fixed
        return word

    def suggest(self, word, mode):
        """Unified suggestion entry point used by the TSF suggestion bar.

        mode: "bn" or "en".  In Bengali mode an ambiguous roman word
        such as "time" offers টাইম first; in English mode the same
        input offers the corrected English word.
        """
        if mode == "en":
            return [self.correct_english(word)]
        return self.suggest_bengali(word)


if __name__ == "__main__":
    eng = PhoneticEngine()
    # Original 9 acceptance examples (must never regress) + 40 new
    # examples from the Milestone 2 dictionary expansion (2026-12-07):
    # 20 Bengali words / fuzzy spellings and 20 English corrections.
    checks = [
        ("bn", "ami", "আমি"),
        ("bn", "kh", "খ"),
        ("bn", "ng", "ং"),
        ("bn", "taim", "টাইম"),
        ("bn", "time", "টাইম"),
        ("en", "taim", "Time"),
        ("en", "tiem", "time"),
        ("en", "teh", "the"),
        ("bn", "bangla", "বাংলা"),
        # New Bengali (Milestone 2): dictionary words
        ("bn", "baba", "বাবা"),
        ("bn", "ma", "মা"),
        ("bn", "bondhu", "বন্ধু"),
        ("bn", "dupur", "দুপুর"),
        ("bn", "mach", "মাছ"),
        ("bn", "shundor", "সুন্দর"),
        ("bn", "kotha", "কথা"),
        ("bn", "boi", "বই"),
        ("bn", "taka", "টাকা"),
        ("bn", "ek", "এক"),
        ("bn", "dosh", "দশ"),
        ("bn", "shorir", "শরীর"),
        ("bn", "salam", "সালাম"),
        ("bn", "amake", "আমাকে"),
        ("bn", "tomake", "তোমাকে"),
        ("bn", "khelchi", "খেলছি"),
        # New Bengali (Milestone 2): fuzzy-only spellings (not in the
        # word dictionary — these prove the fuzzy path works)
        ("bn", "tyme", "টাইম"),
        ("bn", "kamon", "কেমন"),
        ("bn", "skool", "স্কুল"),
        ("bn", "bazar", "বাজার"),
        # New English corrections (Milestone 2)
        ("en", "accomodate", "accommodate"),
        ("en", "definately", "definitely"),
        ("en", "beleive", "believe"),
        ("en", "grammer", "grammar"),
        ("en", "reccomend", "recommend"),
        ("en", "remeber", "remember"),
        ("en", "sucess", "success"),
        ("en", "vaccum", "vacuum"),
        ("en", "jsut", "just"),
        ("en", "thsi", "this"),
        ("en", "whta", "what"),
        ("en", "peopel", "people"),
        ("en", "tomorow", "tomorrow"),
        ("en", "liek", "like"),
        ("en", "mroe", "more"),
        ("en", "abotu", "about"),
        ("en", "beacuse", "because"),
        ("en", "calender", "calendar"),
        ("en", "neccessary", "necessary"),
        ("en", "truely", "truly"),
        # Inherent-vowel words (Milestone 2 review finding): the
        # character fallback would render these with ো (শোক্তি),
        # so they live in the word dictionary instead.
        ("bn", "shokti", "শক্তি"),
        ("bn", "kosto", "কষ্ট"),
        ("bn", "mon", "মন"),
        ("bn", "koto", "কত"),
        # Milestone 3, Part A (2026-12-07): Avro rule-table checks.
        # Most of these go through the word dictionary; the ones
        # marked RULE are unseen words that must pass on the
        # character fallback alone (bikash, alo, sorkar, bortoman,
        # kalo, bidyaloy, shikkha, kagoj, sagor, Taka, poRa) or on
        # the new dictionary overrides (shobai).
        ("bn", "kolom", "কলম"),
        ("bn", "shokal", "সকাল"),
        ("bn", "bikash", "বিকাশ"),       # RULE: i-sign, a-sign, sh
        ("bn", "bari", "বাড়ি"),
        ("bn", "pani", "পানি"),
        ("bn", "khabar", "খাবার"),
        ("bn", "notun", "নতুন"),
        ("bn", "chokh", "চোখ"),
        ("bn", "mukh", "মুখ"),
        ("bn", "alo", "আলো"),           # RULE: initial a=আ, final o=ো
        ("bn", "amar", "আমার"),
        ("bn", "gram", "গ্রাম"),
        ("bn", "prem", "প্রেম"),
        ("bn", "sorkar", "সর্কার"),      # RULE: dropped o + র্+ক = reph
        ("bn", "bortoman", "বর্তমান"),  # RULE: dropped o, reph, া
        ("bn", "shomoy", "সময়"),
        ("bn", "hoy", "হয়"),
        ("bn", "shob", "সব"),
        ("bn", "shobai", "সবাই"),       # OVERRIDE: rules give শবাই
        ("bn", "kalo", "কালো"),         # RULE: a-sign, final o=ো
        ("bn", "purono", "পুরনো"),
        ("bn", "bhalo", "ভালো"),
        ("bn", "shundor", "সুন্দর"),
        ("bn", "ekhon", "এখন"),
        ("bn", "kotha", "কথা"),
        ("bn", "bidyaloy", "বিদ্যালয়"),  # RULE: ্য + য়
        ("bn", "shikkha", "শিক্ষা"),    # RULE: kkh conjunct = ক্ষ
        ("bn", "porikkha", "পরীক্ষা"),
        ("bn", "kagoj", "কাগজ"),        # RULE: dropped o before j
        ("bn", "sagor", "সাগর"),        # RULE: dropped o before r
        ("bn", "dokan", "দোকান"),
        ("bn", "Taka", "টাকা"),         # RULE: capital T=ট (also dict)
        ("bn", "poRa", "পড়া"),         # RULE: capital R=ড় (also dict)
        ("bn", "rasta", "রাস্তা"),
        ("bn", "bhalobasha", "ভালোবাসা"),  # OVERRIDE: rules give ভালবাশা
        ("bn", "dowa", "দোয়া"),           # OVERRIDE: rules give দওা
        ("bn", "khela", "খেলা"),
        ("bn", "lekha", "লেখা"),
        # Extra rule checks (unseen words, character fallback only).
        ("bn", "niShThur", "নিষ্ঠুর"),  # RULE: ShTh conjunct = ষ্ঠ
        ("bn", "krriShN", "কৃষ্ণ"),     # RULE: rri = ৃ (see note below)
        ("bn", "prithibi", "পৃথিবী"),   # OVERRIDE: rules give প্রিথিবি
        ("bn", "puShp", "পুষ্প"),       # RULE: Shp conjunct = ষ্প
        ("bn", "rriShi", "ঋষি"),        # RULE: rri = ঋ
        ("bn", "rriN", "ঋণ"),           # RULE: rri = ঋ
        ("bn", "rong", "রং"),           # RULE: word-end ng = ং
        ("bn", "angga", "আঙ্গা"),        # RULE: ngg conjunct = ঙ্গ
        ("bn", "biye", "বিয়ে"),        # RULE: y after vowel = য়
        ("bn", "koy", "কয়"),           # RULE: y after vowel = য়
        ("bn", "hawa", "হাওয়া"),       # OVERRIDE: rule 7 gives হাওা
        ("bn", "duHkh", "দুঃখ"),        # RULE: H = ঃ
        ("bn", "gOla", "গোলা"),         # RULE: capital O always = ো
        ("bn", "srm", "সর্ম"),          # RULE: reph (r before m)
        ("bn", "drm", "দর্ম"),          # RULE: reph (r before m)
        ("bn", "Sht", "ষ্ট"),           # RULE: single-token conjunct
        ("bn", "ShTh", "ষ্ঠ"),
        ("bn", "ShN", "ষ্ণ"),
        ("bn", "Shk", "ষ্ক"),
        ("bn", "Shp", "ষ্প"),
        ("bn", "hm", "হ্ম"),
        ("bn", "ddh", "দ্ধ"),
    ]
    # Direct engine checks (not through the suggestion bar).
    direct_checks = [
        # (method, input, expected)
        ("word", "kkh", "ক্ষ"),
        ("word", "Sh", "ষ"),
        ("word", "O", "ও"),
        ("line", "ami 123", "আমি ১২৩"),
        ("line", "ami.", "আমি।"),
        ("line", "dhaka.", "ঢাকা।"),
    ]
    ok = True
    for mode, inp, expected in checks:
        got = eng.suggest(inp, mode)[0]
        status = "PASS" if got == expected else "FAIL"
        if got != expected:
            ok = False
        print(f"{status}: mode={mode} {inp!r} -> {got!r} (expected {expected!r})")
    for method, inp, expected in direct_checks:
        got = eng.transliterate_word(inp) if method == "word" else eng.transliterate(inp)
        status = "PASS" if got == expected else "FAIL"
        if got != expected:
            ok = False
        print(f"{status}: {method} {inp!r} -> {got!r} (expected {expected!r})")
    print("ALL PASS" if ok else "SOME FAILED")
    sys.exit(0 if ok else 1)
