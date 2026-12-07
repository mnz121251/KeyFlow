"""KeyFlow text expansion, smart punctuation, emoji / symbol and
Unicode picker — portable reference implementation.

Portable logic twin of src/tsf/TextExpansion.h/.cpp. Data lives in
src/common/expansion/emoji.json (emoji + symbols + Unicode table)
and snippets.json (default snippets and phrases). Nothing here
touches the network or the Windows clipboard; the settings app
copies a picked character to the clipboard only when the user
presses Copy.

Rules (same in Python and C++):
  * Snippets: a whole word equal to a trigger (case-insensitive)
    expands to its expansion. "brb" -> "be right back".
    ExpandInText replaces whole-word triggers only — "brbbrb"
    and "abbreviation" are left alone.
  * Phrases: a named library (category + text). No expansion rule;
    the user picks one and it is inserted.
  * Smart punctuation, English: straight " -> curly quotes
    (opening after whitespace, closing otherwise), ' -> curly
    apostrophe between letters, -- -> em dash, ... -> ellipsis.
    Bengali: a '.' at the end of a word becomes the dari '।'
    (so "ami." -> "আমি।" after transliteration is handled by the
    phonetic engine; here the rule applies to already-Bengali
    text: "আমি." -> "আমি।"). Smart punctuation never runs in a
    sensitive field — the caller checks that first.
  * Emoji / symbol search: case-insensitive substring over the
    entry name + keywords. Empty query returns the whole list.
  * Unicode lookup: by codepoint ("U+0985", "0985", "0x985") or
    by name substring; returns the character or "".

Run:  python3 expansion.py   (runs the built-in self-check)
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
EMOJI_PATH = os.path.join(HERE, "emoji.json")
SNIPPETS_PATH = os.path.join(HERE, "snippets.json")


def _load_json(path, default):
    try:
        with open(path, encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError):
        return default


class TextExpansion:
    def __init__(self, emoji_path=EMOJI_PATH, snippets_path=SNIPPETS_PATH):
        emoji = _load_json(emoji_path, {})
        self.emoji = emoji.get("emoji", [])
        self.symbols = emoji.get("symbols", [])
        self.unicode_table = emoji.get("unicode_lookup", [])
        data = _load_json(snippets_path, {})
        self.snippets = {s["trigger"]: s["expansion"]
                         for s in data.get("snippets", [])}
        self.phrases = [(p["category"], p["text"])
                        for p in data.get("phrases", [])]

    def expand_trigger(self, trigger):
        if not trigger:
            return ""
        return self.snippets.get(trigger.lower(), "")

    def expand_in_text(self, text):
        if not text:
            return text
        out = []
        for word in text.split(" "):
            out.append(self.snippets.get(word.lower(), word))
        return " ".join(out)

    def phrases_in(self, category):
        return [t for (c, t) in self.phrases if c == category]

    def search_emoji(self, query):
        q = (query or "").strip().lower()
        entries = self.emoji + self.symbols
        if not q:
            return entries
        return [e for e in entries
                if q in e["name"].lower()
                or any(q in k.lower() for k in e["keywords"])]

    def lookup_unicode(self, query):
        q = (query or "").strip().upper()
        if not q:
            return ""
        for e in self.unicode_table:
            if e["codepoint"].upper() == q or \
                    e["codepoint"].upper().replace("U+", "") == q.replace("0X", ""):
                return e["char"]
        ql = q.lower()
        for e in self.unicode_table:
            if ql in e["name"].lower():
                return e["char"]
        return ""

    @staticmethod
    def smart_punctuation(text, bengali=False):
        if not text:
            return text
        if bengali:
            # A full stop after Bengali text is the dari.
            out = []
            for i, ch in enumerate(text):
                if ch == "." and i > 0 and "\u0980" <= text[i - 1] <= "\u09ff":
                    out.append("।")
                else:
                    out.append(ch)
            return "".join(out)
        out = []
        opening = True
        i = 0
        while i < len(text):
            if text[i:i + 3] == "...":
                out.append("…")
                i += 3
                continue
            if text[i:i + 2] == "--":
                out.append("—")
                i += 2
                continue
            ch = text[i]
            if ch == '"':
                out.append("“" if opening else "”")
                opening = not opening
            elif ch == "'":
                prev = text[i - 1] if i > 0 else " "
                nxt = text[i + 1] if i + 1 < len(text) else " "
                out.append("’" if prev.isalpha() and nxt.isalpha() else "'")
            else:
                out.append(ch)
            i += 1
        return "".join(out)


def _check(name, ok, detail=""):
    _check.count += 1
    if not ok:
        _check.failures += 1
    print(f"{'PASS' if ok else 'FAIL'}: {name}" + (f" — {detail}" if detail else ""))


_check.count = 0
_check.failures = 0


def _main():
    e = TextExpansion()
    _check("snippets loaded", len(e.snippets) == 8, str(len(e.snippets)))
    _check("expand brb", e.expand_trigger("brb") == "be right back")
    _check("expand is case-insensitive",
           e.expand_trigger("BRB") == "be right back")
    _check("unknown trigger expands to nothing",
           e.expand_trigger("zzzz") == "")
    _check("empty trigger expands to nothing", e.expand_trigger("") == "")
    _check("expand in text, whole words only",
           e.expand_in_text("brb ty now") == "be right back thank you now")
    _check("partial word is not expanded",
           e.expand_in_text("abbreviation") == "abbreviation")
    _check("empty text unchanged", e.expand_in_text("") == "")
    _check("phrases by category",
           e.phrases_in("Greeting") == ["Assalamu Alaikum, how are you?",
                                         "আসসালামু আলাইকুম, কেমন আছেন?"])
    _check("unknown category is empty", e.phrases_in("Nope") == [])
    _check("emoji search by keyword",
           any(x["char"] == "❤️" for x in e.search_emoji("love")))
    _check("emoji search by name",
           any(x["char"] == "🐯" for x in e.search_emoji("tiger")))
    _check("emoji search is case-insensitive",
           any(x["char"] == "😊" for x in e.search_emoji("SMILE")))
    _check("empty emoji query returns all",
           len(e.search_emoji("")) == len(e.emoji) + len(e.symbols))
    _check("unknown emoji query is empty",
           e.search_emoji("zzzzqq") == [])
    _check("symbol search finds taka",
           any(x["char"] == "৳" for x in e.search_emoji("taka")))
    _check("unicode by codepoint",
           e.lookup_unicode("U+0985") == "অ")
    _check("unicode by bare hex",
           e.lookup_unicode("0986") == "আ")
    _check("unicode by name",
           e.lookup_unicode("pound") == "£")
    _check("unknown unicode is empty", e.lookup_unicode("U+FFFF") == "")
    _check("smart quotes open then close",
           TextExpansion.smart_punctuation('"hi"') == "“hi”")
    _check("apostrophe between letters curls",
           TextExpansion.smart_punctuation("don't") == "don’t")
    _check("double dash becomes em dash",
           TextExpansion.smart_punctuation("a--b") == "a—b")
    _check("ellipsis",
           TextExpansion.smart_punctuation("wait...") == "wait…")
    _check("plain text unchanged by smart punctuation",
           TextExpansion.smart_punctuation("hello world") == "hello world")
    _check("Bengali full stop becomes dari",
           TextExpansion.smart_punctuation("আমি.", bengali=True) == "আমি।")
    _check("Bengali smart punctuation leaves Latin alone",
           TextExpansion.smart_punctuation("hi.", bengali=True) == "hi.")
    _check("Bengali dari mid-text",
           TextExpansion.smart_punctuation("আমি. তুমি.", bengali=True)
           == "আমি। তুমি।")

    print(f"ALL PASS ({_check.count} checks)" if _check.failures == 0
          else f"SOME FAILED ({_check.failures}/{_check.count} checks)")
    return 0 if _check.failures == 0 else 1


if __name__ == "__main__":
    sys.exit(_main())
