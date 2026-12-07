"""KeyFlow AI writing assistant — portable reference implementation (Python).

This is the portable logic twin of src/tsf/AiAssistant.cpp and
src/app/AiAssistant.cs. All three implement the SAME behaviour, so a
change must be made in all three and re-verified here plus the C++
driver in tests/cpp_ai_check.cpp.

Two modes, and the difference is the whole point of this module:
  * OFFLINE (default, and the only mode that runs in this milestone):
    local, rule-based transforms only — grammar fix from the local
    correction table, tone rewrites by fixed word rules, extractive
    summarise (first sentence), mechanical expand, word-by-word
    translation from a small built-in dictionary. No network call,
    no API key needed, nothing leaves the machine. Results say so.
  * EXTERNAL (prepared, never sent in this milestone): when the user
    has enabled the assistant, picked a provider and saved an API
    key (DPAPI, see src/app/Dpapi.cs), prepare_external() builds the
    request (endpoint + payload shape, key redacted) and returns a
    pending request with an explicit disclosure. The text is sent
    ONLY after the user approves that exact request in the UI, and
    the actual HTTP client is a Phase 7 step. approve() in this
    milestone therefore returns sent=False with that fact stated —
    it never pretends a call happened.

No API key is ever embedded, logged or written to disk by this
module. The key lives only in the DPAPI blob the settings app
writes (%AppData%\\KeyFlow\\ai_key.bin).

Run:  python3 ai_assistant.py   (runs the built-in self-check)
"""
import importlib.util
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
PHONETIC_PY = os.path.join(HERE, "..", "phonetic", "phonetic.py")

PROVIDERS = ("None", "OpenAI", "Gemini", "Claude")
TONES = ("Formal", "Casual", "Academic", "Concise")
ENDPOINTS = {
    "OpenAI": "https://api.openai.com/v1/chat/completions",
    "Gemini": "https://generativelanguage.googleapis.com/v1beta/models/gemini-2.0-flash:generateContent",
    "Claude": "https://api.anthropic.com/v1/messages",
}

# Small built-in translation dictionary (offline fallback only).
# Unknown words are left as-is and listed in `untranslated`.
BN_TO_EN = {
    "ami": "I", "tumi": "you", "se": "he", "eta": "this", "ota": "that",
    "bhalo": "good", "kemon": "how", "acho": "are", "dhaka": "Dhaka",
    "bangla": "Bengali", "shomoy": "time", "din": "day", "rat": "night",
    "khabar": "food", "pani": "water", "boi": "book", "bari": "home",
    "kaj": "work", "shokal": "morning", "aj": "today", "kal": "tomorrow",
    "bhalobasha": "love", "mon": "mind", "shobai": "everyone",
    "dhonnobad": "thank you",
}
EN_TO_BN = {
    "i": "আমি", "you": "তুমি", "he": "সে", "this": "এটা", "that": "ওটা",
    "good": "ভালো", "how": "কেমন", "are": "আছো", "dhaka": "ঢাকা",
    "bengali": "বাংলা", "time": "সময়", "day": "দিন", "night": "রাত",
    "food": "খাবার", "water": "পানি", "book": "বই", "home": "বাড়ি",
    "work": "কাজ", "morning": "সকাল", "today": "আজ",
    "tomorrow": "কাল", "love": "ভালোবাসা", "mind": "মন",
    "everyone": "সবাই", "thank": "ধন্যবাদ",
}

EN_CORRECTIONS = {
    "teh": "the", "tiem": "time", "recieve": "receive",
    "adress": "address", "seperate": "separate", "occured": "occurred",
    "taim": "time",
}
CONTRACTIONS = {
    "don't": "do not", "can't": "cannot", "won't": "will not",
    "i'm": "I am", "it's": "it is", "you're": "you are",
    "we're": "we are", "that's": "that is", "isn't": "is not",
    "aren't": "are not", "didn't": "did not",
}
EXPANSIONS = {v: k for k, v in CONTRACTIONS.items()}
ACADEMIC = {
    "good": "beneficial", "bad": "detrimental", "big": "substantial",
    "help": "facilitate", "show": "demonstrate", "get": "obtain",
    "use": "utilise", "make": "produce", "hard": "challenging",
}
FILLERS = {"very", "really", "just", "actually", "basically",
           "literally", "quite", "simply"}


def _load_phonetic():
    spec = importlib.util.spec_from_file_location(
        "keyflow_phonetic", PHONETIC_PY)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module.PhoneticEngine()


def _capitalize_sentences(text):
    out = []
    cap = True
    for ch in text:
        if cap and ch.isalpha():
            out.append(ch.upper())
            cap = False
        else:
            out.append(ch)
        if ch in ".!?":
            cap = True
    return "".join(out)


def _replace_words(text, mapping):
    # Multi-word keys ("do not" -> "don't") must be replaced before
    # the single-word pass, which can only match one word at a time.
    for key in sorted((k for k in mapping if " " in k), key=len, reverse=True):
        pattern = re.compile(r"\b" + re.escape(key) + r"\b", re.IGNORECASE)

        def phrase_sub(m, repl=mapping[key]):
            if m.group(0)[:1].isupper():
                repl = repl[:1].upper() + repl[1:]
            return repl
        text = pattern.sub(phrase_sub, text)

    def sub(m):
        word = m.group(0)
        repl = mapping.get(word.lower())
        if repl is None:
            return word
        if word[:1].isupper():
            repl = repl[:1].upper() + repl[1:]
        return repl
    return re.sub(r"[A-Za-z']+", sub, text)


class AiAssistant:
    """Provider-independent assistant. `provider` is "None", "OpenAI",
    "Gemini" or "Claude"; `api_key_set` says only whether a DPAPI
    key exists — the key itself is never passed in here."""

    def __init__(self, provider="None", api_key_set=False):
        if provider not in PROVIDERS:
            raise ValueError("unknown provider")
        self.provider = provider
        self.api_key_set = bool(api_key_set)
        self.phonetic = _load_phonetic()

    # -- offline transforms (local only, no network) ----------------
    def grammar_fix(self, text, lang="en"):
        """Local grammar/spelling fix. English: correction table +
        standalone 'i' -> 'I', double spaces collapsed, first letter
        capitalised, terminal period added. Bengali roman input is
        transliterated; Bengali script is returned unchanged."""
        text = (text or "").strip()
        if not text:
            return {"output": "", "mode": "offline",
                    "disclosure": "Fixed locally. Nothing was sent anywhere.",
                    "requires_approval": False, "provider": self.provider,
                    "untranslated": []}
        if lang == "bn":
            if re.search(r"[A-Za-z]", text):
                out = self.phonetic.transliterate(text)
            else:
                out = text
        else:
            out = _replace_words(text, EN_CORRECTIONS)
            out = re.sub(r"\bi\b", "I", out)
            out = re.sub(r"\s+", " ", out)
            out = _capitalize_sentences(out)
            if out and out[-1] not in ".!?":
                out += "."
        return {"output": out, "mode": "offline",
                "disclosure": "Fixed locally. Nothing was sent anywhere.",
                "requires_approval": False, "provider": self.provider,
                "untranslated": []}

    def rewrite(self, text, tone="Formal"):
        """Tone rewrite by fixed word rules (offline fallback)."""
        if tone not in TONES:
            raise ValueError("unknown tone")
        text = (text or "").strip()
        if tone == "Formal":
            out = _replace_words(text, CONTRACTIONS)
            out = _capitalize_sentences(out)
        elif tone == "Casual":
            out = _replace_words(text, EXPANSIONS)
        elif tone == "Academic":
            out = _replace_words(text, CONTRACTIONS)
            out = _replace_words(out, ACADEMIC)
            out = _capitalize_sentences(out)
        else:  # Concise: drop filler words, collapse spaces
            words = [w for w in re.split(r"(\s+)", text)
                     if w.strip().lower() not in FILLERS or not w.strip()]
            out = re.sub(r"\s+", " ", "".join(words)).strip()
        return {"output": out, "mode": "offline",
                "disclosure": "Rewritten locally. Nothing was sent anywhere.",
                "requires_approval": False, "provider": self.provider,
                "untranslated": []}

    def summarise(self, text):
        """Extractive summary: the first sentence (max 200 chars)."""
        text = (text or "").strip()
        m = re.search(r"[.!?]", text)
        first = text[:m.end()] if m else text
        if len(first) > 200:
            first = first[:197].rstrip() + "..."
        return {"output": first, "mode": "offline",
                "disclosure": "Summarised locally. Nothing was sent anywhere.",
                "requires_approval": False, "provider": self.provider,
                "untranslated": []}

    def expand(self, text):
        """Mechanical local expansion: each sentence is restated once
        ("— that is, ..."). This is an offline fallback, not a real
        language-model expansion; the result says so."""
        text = (text or "").strip()
        sentences = [s.strip() for s in re.split(r"(?<=[.!?])\s+", text) if s.strip()]
        parts = []
        for s in sentences:
            core = s.rstrip(".!?")
            restated = core[:1].lower() + core[1:] if core else core
            parts.append(s + " — that is, " + restated + ".")
        out = " ".join(parts)
        return {"output": out, "mode": "offline",
                "disclosure": "Expanded locally by restating each sentence. "
                              "This is an offline fallback, not a language model.",
                "requires_approval": False, "provider": self.provider,
                "untranslated": []}

    def translate(self, text, direction="bn_to_en"):
        """Word-by-word translation from the built-in dictionary.
        Unknown words are left as-is and listed in `untranslated`."""
        text = (text or "").strip()
        table = BN_TO_EN if direction == "bn_to_en" else EN_TO_BN
        if direction not in ("bn_to_en", "en_to_bn"):
            raise ValueError("direction must be 'bn_to_en' or 'en_to_bn'")
        untranslated = []
        out_words = []
        for word in text.split():
            clean = word.strip(".,!?;:\"'()").lower()
            repl = table.get(clean)
            if repl is None:
                untranslated.append(word)
                out_words.append(word)
            else:
                out_words.append(repl)
        return {"output": " ".join(out_words), "mode": "offline",
                "disclosure": "Translated locally from a small dictionary. "
                              "Nothing was sent anywhere.",
                "requires_approval": False, "provider": self.provider,
                "untranslated": untranslated}

    def draft_reply(self, topic, tone="Formal"):
        """Template reply/email draft (offline)."""
        topic = (topic or "your message").strip()
        if tone == "Casual":
            out = (f"Hi,\n\nThanks for your message about {topic}. "
                   f"I will get back to you soon.\n\nBest,")
        elif tone == "Academic":
            out = (f"Dear Sir/Madam,\n\nThank you for your correspondence "
                   f"regarding {topic}. I shall respond in due course.\n\n"
                   f"Yours faithfully,")
        elif tone == "Concise":
            out = f"Re: {topic}\n\nNoted. I will reply soon."
        else:
            out = (f"Dear Sir/Madam,\n\nThank you for your message about "
                   f"{topic}. I will reply shortly.\n\nBest regards,")
        return {"output": out, "mode": "offline",
                "disclosure": "Drafted locally from a template. Nothing was sent anywhere.",
                "requires_approval": False, "provider": self.provider,
                "untranslated": []}

    def explain_word(self, word):
        """Local dictionary explanation for a known word."""
        word = (word or "").strip().lower()
        if word in BN_TO_EN:
            out = f"{word} — Bengali, means '{BN_TO_EN[word]}' in English."
        elif word in EN_TO_BN:
            out = f"{word} — English, means '{EN_TO_BN[word]}' in Bengali."
        elif word in ("ami",):
            out = "ami — Bengali, means 'I' in English."
        else:
            out = f"{word} — not in the local dictionary."
        return {"output": out, "mode": "offline",
                "disclosure": "Explained locally. Nothing was sent anywhere.",
                "requires_approval": False, "provider": self.provider,
                "untranslated": []}

    # -- external requests (prepared, never sent here) --------------
    def prepare_external(self, action, text):
        """Build the request that WOULD be sent to the provider.
        Returns a pending request with an explicit disclosure. The
        API key is never included here (it is read from DPAPI only
        at send time, on Windows). Nothing is sent by this call."""
        if self.provider == "None":
            raise ValueError("no AI provider selected")
        if not self.api_key_set:
            raise ValueError("no API key saved (DPAPI)")
        disclosure = (
            f"This would send the text below to {self.provider} "
            f"({ENDPOINTS[self.provider]}). The provider's privacy "
            f"policy would apply. Approve only if you agree.")
        return {"action": action, "text": text, "provider": self.provider,
                "endpoint": ENDPOINTS[self.provider],
                "api_key_included": False, "disclosure": disclosure,
                "approved": False, "sent": False}

    def approve(self, pending):
        """Approve a pending external request. In this milestone the
        HTTP client is NOT implemented (Phase 7), so approval returns
        sent=False and says so plainly — it never pretends a call
        happened. The approved request is logged in the result."""
        if not pending.get("approved", False):
            return {"output": "", "mode": "pending_external",
                    "disclosure": "Not approved yet. Nothing was sent.",
                    "requires_approval": True, "provider": self.provider,
                    "untranslated": [], "sent": False}
        return {"output": "", "mode": "pending_external",
                "disclosure": "Approved, but the external call is not "
                              "implemented in this build (Phase 7). The "
                              "request was prepared and NOT sent.",
                "requires_approval": False, "provider": self.provider,
                "untranslated": [], "sent": False}


if __name__ == "__main__":
    failures = []

    def check(name, got, expected):
        ok = got == expected
        if not ok:
            failures.append(name)
        print(f"{'PASS' if ok else 'FAIL'}: {name}: got {got!r} "
              f"(expected {expected!r})")

    ai = AiAssistant()
    check("offline grammar fix teh->the",
          ai.grammar_fix("teh cat is here", "en")["output"], "The cat is here.")
    check("offline grammar fix standalone i",
          ai.grammar_fix("i am here", "en")["output"], "I am here.")
    check("offline grammar fix empty",
          ai.grammar_fix("", "en")["output"], "")
    check("offline grammar fix bn roman",
          ai.grammar_fix("ami bhalo", "bn")["output"], "আমি ভালো")
    check("offline grammar mode is offline",
          ai.grammar_fix("hello", "en")["mode"], "offline")
    check("offline grammar requires no approval",
          ai.grammar_fix("hello", "en")["requires_approval"], False)
    check("formal rewrite expands don't",
          ai.rewrite("I don't know.", "Formal")["output"], "I do not know.")
    check("casual rewrite contracts do not",
          ai.rewrite("I do not know.", "Casual")["output"], "I don't know.")
    check("academic rewrite good->beneficial",
          ai.rewrite("This is good.", "Academic")["output"],
          "This is beneficial.")
    check("concise rewrite drops filler",
          ai.rewrite("This is very good, just really nice.", "Concise")["output"],
          "This is good, nice.")
    check("summarise takes first sentence",
          ai.summarise("First one. Second one. Third one.")["output"], "First one.")
    check("expand restates the sentence",
          ai.expand("Dhaka is big.")["output"],
          "Dhaka is big. — that is, dhaka is big.")
    check("translate bn->en ami bhalo",
          ai.translate("ami bhalo", "bn_to_en")["output"], "I good")
    check("translate en->bn I good",
          ai.translate("I good", "en_to_bn")["output"], "আমি ভালো")
    check("translate lists unknown words",
          ai.translate("ami xyz", "bn_to_en")["untranslated"], ["xyz"])
    check("draft reply formal has greeting",
          ai.draft_reply("the meeting", "Formal")["output"].startswith("Dear Sir/Madam,"),
          True)
    check("draft reply concise is short",
          "Noted." in ai.draft_reply("the meeting", "Concise")["output"], True)
    check("explain known bn word",
          ai.explain_word("bhalo")["output"],
          "bhalo — Bengali, means 'good' in English.")
    check("explain unknown word says so",
          "not in the local dictionary" in ai.explain_word("zzz")["output"], True)
    try:
        AiAssistant(provider="Nope")
        check("bad provider raises ValueError", "no error", "ValueError")
    except ValueError:
        check("bad provider raises ValueError", "ValueError", "ValueError")
    try:
        ai.rewrite("x", "Shouty")
        check("bad tone raises ValueError", "no error", "ValueError")
    except ValueError:
        check("bad tone raises ValueError", "ValueError", "ValueError")

    # --- external gate ---
    ai_off = AiAssistant(provider="None")
    try:
        ai_off.prepare_external("grammar", "hello")
        check("prepare with no provider raises", "no error", "ValueError")
    except ValueError:
        check("prepare with no provider raises", "ValueError", "ValueError")
    ai_nokey = AiAssistant(provider="OpenAI", api_key_set=False)
    try:
        ai_nokey.prepare_external("grammar", "hello")
        check("prepare with no key raises", "no error", "ValueError")
    except ValueError:
        check("prepare with no key raises", "ValueError", "ValueError")
    ai_ok = AiAssistant(provider="Gemini", api_key_set=True)
    pending = ai_ok.prepare_external("grammar", "hello world")
    check("pending request never includes the key",
          pending["api_key_included"], False)
    check("pending request is not sent",
          pending["sent"], False)
    check("pending disclosure names the provider",
          "Gemini" in pending["disclosure"], True)
    check("approve without approval flag sends nothing",
          ai_ok.approve(pending)["sent"], False)
    pending["approved"] = True
    result = ai_ok.approve(pending)
    check("approved request still sends nothing in this milestone",
          result["sent"], False)
    check("approved result says the call is not implemented",
          "not implemented" in result["disclosure"], True)

    print()
    if failures:
        print(f"SOME FAILED ({len(failures)}): {failures}")
        raise SystemExit(1)
    print("ALL PASS")
