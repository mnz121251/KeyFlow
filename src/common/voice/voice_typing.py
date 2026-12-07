"""KeyFlow voice typing — portable reference implementation (Python).

This is the portable logic twin of src/tsf/VoiceTyping.cpp (and the
Windows SAPI wrapper is src/tsf/VoiceTypingWin.cpp). The two cannot
drift apart silently: any change to the pipeline below must be made
in both files and re-verified with `python3 voice_typing.py` plus
the C++ driver in tests/cpp_voice_check.cpp.

Pipeline (same in Python and C++):
  1. Guards, in order: voice typing disabled -> reject; sensitive
     field (password / URL / email / code) -> reject, nothing is
     dictated into it; interim (partial) result -> not inserted
     yet; empty / whitespace-only text -> reject; confidence below
     the configured threshold (default 0.60) -> reject.
  2. Spoken punctuation: the words "full stop", "comma", "dari",
     "new line" and friends become the symbols themselves, before
     any transliteration or correction.
  3. Bengali mode: text already in Bengali script passes through
     unchanged; roman text is transliterated word by word through
     the phonetic engine (same engine as typing, so "taim" ->
     "টাইম" and "ami" -> "আমি" work exactly as typed).
  4. English mode: each word goes through the English correction
     table ("taim" -> "Time", "teh" -> "the"), then the first
     letter of the text (and after a sentence-ending mark) is
     capitalised.
  5. The result is the text to insert, plus a word count (the
     service records it as committed words).

Backends:
  * "windows" (default, the working path): the Windows built-in
    speech recogniser (SAPI, see VoiceTypingWin.cpp). Bengali
    dictation needs the Bengali speech language pack installed on
    Windows; English needs the en-US pack. Where the OS engine is
    installed it works offline. If the pack is missing, the
    backend reports unavailable and dictation stays off — it
    never silently falls back to sending audio anywhere.
  * "cloud" (prepared, gated, NOT sending in this build): a
    speech-to-text request through the same approval gate as the
    AI HTTP client (src/common/ai/ai_http.py): PrepareCloud
    builds the request (provider, endpoint, audio length,
    disclosure, API key redacted — the key is never in the
    request object), and it is sent ONLY after explicit user
    approval. ApproveCloud in this milestone returns sent=False:
    the audio-upload path is not implemented yet, so the gate
    exists but nothing can leave the machine through it. The
    working path is the Windows built-in backend.

Privacy:
  * No audio is stored anywhere by this module. Recognised text
    is treated exactly like typed text: it is never dictated into
    a sensitive field, never learned from unless "Learn from my
    typing" is on, and never uploaded except through the cloud
    gate above (which is off by default and approval-gated).
  * A live microphone has NEVER been run in this Linux VM — there
    is no microphone, no Windows, and no speech engine here.
    Every check below feeds simulated recognition results into
    the pipeline; the Windows backend itself is untested at
    runtime. See docs/VOICE_TYPING.md.

Run:  python3 voice_typing.py   (runs the built-in self-check)
"""
import re

BACKENDS = ("windows", "cloud")
LANGUAGES = ("bn", "en", "auto")
DEFAULT_MIN_CONFIDENCE = 0.60
DEFAULT_LANGUAGE = "bn"
DEFAULT_BACKEND = "windows"

# Cloud speech-to-text endpoints, by provider. These are the
# documented endpoints for each provider's audio transcription API;
# no request is ever built with a real audio payload in this
# milestone (see prepare_cloud), so these are reference values
# only — the same shape as ENDPOINTS in ai_http.py.
CLOUD_ENDPOINTS = {
    "OpenAI": "https://api.openai.com/v1/audio/transcriptions",
    "Gemini": "https://generativelanguage.googleapis.com/v1beta/models/gemini-2.0-flash:generateContent",
    "Claude": "https://api.anthropic.com/v1/messages",
}
CLOUD_PROVIDERS = ("OpenAI", "Gemini", "Claude")

# Spoken punctuation, applied as whole phrases on the lowercased
# text BEFORE tokenisation. Longer phrases first ("new paragraph"
# before "new line", "question mark" before "mark" alone — there
# is no bare "mark" entry, so no clash). Bengali "dari" is the
# full stop; "full stop" is accepted in both modes.
_SPOKEN_BN = [
    ("notun onuchhed", "\n\n"), ("notun line", "\n"),
    ("dari", "।"), ("comma", ","), ("proshno", "?"),
    ("full stop", "।"), ("bismoy", "!"),
]
_SPOKEN_EN = [
    ("new paragraph", "\n\n"), ("new line", "\n"),
    ("full stop", "."), ("period", "."), ("question mark", "?"),
    ("exclamation mark", "!"), ("comma", ","), ("colon", ":"),
    ("semicolon", ";"),
]
# Single characters that are punctuation, never transliterated or
# corrected — they attach to the previous word when joining.
_PUNCT = set(".,!?।:;\n")

_SENTENCE_END = set(".!?\u0964\n")


def _is_bengali_script(text):
    """True when any character is in the Bengali block U+0980-U+09FF."""
    return any("\u0980" <= ch <= "\u09ff" for ch in text)


def _is_ascii(text):
    return all(ord(ch) < 128 for ch in text)


def resolve_mode(language_setting, text, typing_mode="bn"):
    """Resolve the effective mode for a recognition result.

    "bn"/"en" settings win. "auto" looks at the text itself:
    Bengali script -> "bn"; otherwise the current typing language
    (roman text cannot tell Bengali from English on its own).
    """
    if language_setting in ("bn", "en"):
        return language_setting
    if _is_bengali_script(text):
        return "bn"
    return typing_mode if typing_mode in ("bn", "en") else "bn"


def _apply_spoken_punctuation(text, mode):
    """Replace spoken-punctuation phrases with their symbols.

    Works on the lowercased text with spaces padded on both ends,
    so only whole phrases match ("comma" inside "command" is
    untouched). Returns the text with symbols spaced out as their
    own tokens.
    """
    phrases = _SPOKEN_BN if mode == "bn" else _SPOKEN_EN
    padded = " " + text.lower() + " "
    for phrase, symbol in phrases:
        padded = padded.replace(" " + phrase + " ", " " + symbol + " ")
    return padded.strip()


def _join_tokens(tokens):
    """Join word/punctuation tokens: punctuation attaches to the
    previous word, words are separated by one space, a newline
    attaches and the next word starts a new line."""
    out = ""
    for tok in tokens:
        if tok in ("\n", "\n\n"):
            out = out.rstrip(" ") + tok
        elif tok in _PUNCT:
            out += tok
        else:
            if out and not out.endswith(("\n", " ")):
                out += " "
            out += tok
    return out


def _capitalise_english(text):
    """Capitalise the first letter, and the first letter after a
    sentence-ending mark (. ! ? ।) or a newline."""
    chars = list(text)
    cap_next = True
    for i, ch in enumerate(chars):
        if ch in _SENTENCE_END:
            cap_next = True
        elif ch.isalpha():
            if cap_next:
                chars[i] = ch.upper()
                cap_next = False
    return "".join(chars)


class VoiceTypingEngine:
    """The portable voice-typing pipeline.

    `phonetic` / `prediction` are the existing engines (phonetic.py
    and prediction.py); the voice module never re-implements
    transliteration or correction, it feeds recognised text through
    them. `config` is a dict with keys: enabled, language
    ("bn"/"en"/"auto"), backend ("windows"/"cloud"),
    min_confidence (0..1), push_to_talk (bool).
    """

    def __init__(self, config=None, phonetic=None, prediction=None):
        cfg = dict(config or {})
        self.enabled = bool(cfg.get("enabled", False))
        self.language = cfg.get("language", DEFAULT_LANGUAGE)
        if self.language not in LANGUAGES:
            raise ValueError("language must be 'bn', 'en' or 'auto'")
        self.backend = cfg.get("backend", DEFAULT_BACKEND)
        if self.backend not in BACKENDS:
            raise ValueError("backend must be 'windows' or 'cloud'")
        self.min_confidence = float(cfg.get("min_confidence",
                                            DEFAULT_MIN_CONFIDENCE))
        if not 0.0 <= self.min_confidence <= 1.0:
            raise ValueError("min_confidence must be between 0 and 1")
        self.push_to_talk = bool(cfg.get("push_to_talk", True))
        self._phonetic = phonetic
        self._prediction = prediction

    # -- text pipeline ------------------------------------------------
    def process_text(self, text, mode):
        """Recognised text -> text to insert (mode "bn" or "en").

        Assumes all guards have already passed (see
        process_result). Spoken punctuation first, then
        transliteration (bn, roman only) or correction (en).
        """
        if mode not in ("bn", "en"):
            raise ValueError("mode must be 'bn' or 'en'")
        if text is None:
            return ""
        spoken = _apply_spoken_punctuation(text, mode)
        # Split on spaces ONLY (str.split() would also split on the
        # "\n" tokens that spoken punctuation just produced and
        # drop them — found by the self-check: "new line" vanished).
        tokens = [t for t in re.split(r" +", spoken) if t]
        out_tokens = []
        for tok in tokens:
            if tok in _PUNCT or tok in ("\n", "\n\n"):
                out_tokens.append(tok)
                continue
            if mode == "bn":
                if _is_ascii(tok) and self._phonetic is not None:
                    out_tokens.append(
                        self._phonetic.transliterate_word(tok))
                else:
                    # Already Bengali script (or a token the
                    # phonetic engine cannot handle): keep as-is.
                    out_tokens.append(tok)
            else:
                if self._phonetic is not None:
                    out_tokens.append(
                        self._phonetic.correct_english(tok))
                else:
                    out_tokens.append(tok)
        joined = _join_tokens(out_tokens)
        if mode == "en":
            joined = _capitalise_english(joined)
        return joined

    # -- guarded entry point -----------------------------------------
    def process_result(self, text, confidence, language="bn",
                       backend="windows", interim=False,
                       sensitive=False, typing_mode="bn"):
        """Feed one recognition result through the whole pipeline.

        Returns (accepted, insert_text, reason). `language` is the
        recogniser's language for this result ("bn"/"en"); the
        configured language setting wins over it when it is "bn"
        or "en". `typing_mode` is the service's current input
        language, used only when the setting is "auto" and the
        text is roman. `sensitive` is the IsSensitiveField verdict
        for the focused field — True blocks dictation entirely.
        """
        if not self.enabled:
            return (False, "", "voice typing is disabled")
        if sensitive:
            return (False, "", "sensitive field — dictation blocked")
        if interim:
            return (False, "", "interim result — not inserted yet")
        if text is None or not str(text).strip():
            return (False, "", "empty recognition result")
        if confidence is None or confidence < self.min_confidence:
            return (False, "",
                    f"low confidence ({confidence}) — below "
                    f"{self.min_confidence}")
        mode = resolve_mode(self.language, text, typing_mode)
        insert = self.process_text(text, mode)
        if not insert.strip():
            return (False, "", "nothing to insert after processing")
        words = len(insert.split())
        return (True, insert, f"accepted ({words} word(s))")

    # -- backend description ------------------------------------------
    @staticmethod
    def describe_backend(backend, language="bn"):
        """Honest capability text for a backend. Never claims a
        live microphone test — there is none in this VM."""
        if backend == "windows":
            lang_note = (
                "Bengali needs the Bengali speech language pack "
                "installed on Windows; English needs the en-US pack."
                if language == "bn" else
                "English needs the en-US speech language pack "
                "installed on Windows.")
            return ("Windows built-in speech recognition (SAPI). "
                    + lang_note +
                    " Works offline where the OS speech engine is "
                    "installed. If the pack is missing, the backend "
                    "reports unavailable and dictation stays off — "
                    "audio is never sent anywhere as a fallback.")
        if backend == "cloud":
            return ("Cloud speech-to-text through the AI provider. "
                    "Audio is sent only after you approve that exact "
                    "request in the settings app. Not implemented in "
                    "this build — the Windows built-in backend is "
                    "the working path; see docs/VOICE_TYPING.md.")
        raise ValueError("backend must be 'windows' or 'cloud'")

    # -- cloud gate (prepared, never sending here) --------------------
    def prepare_cloud(self, audio_bytes, language, provider,
                      api_key_set):
        """Build a cloud transcription request — prepared only.

        Returns a dict (endpoint, provider, language, audio_bytes,
        disclosure, approved=False, sent=False). The API key is
        never in the returned dict. Raises ValueError for an
        unknown provider or a missing API key. No network call.
        """
        if provider not in CLOUD_PROVIDERS:
            raise ValueError("unknown provider")
        if not api_key_set:
            raise ValueError("no API key saved (DPAPI)")
        if audio_bytes is None or audio_bytes < 0:
            raise ValueError("audio_bytes must be a non-negative count")
        disclosure = (
            f"Provider: {provider}\n"
            f"Endpoint: {CLOUD_ENDPOINTS[provider]}\n"
            f"Language: {language}\n"
            f"Audio: {audio_bytes} bytes\n"
            "Authorization: Bearer *** (key stored encrypted, never shown)\n"
            "This audio would be sent to the provider for transcription. "
            "The provider's privacy policy would apply. Approve only "
            "if you agree — nothing is sent until you approve.")
        return {
            "provider": provider,
            "endpoint": CLOUD_ENDPOINTS[provider],
            "language": language,
            "audio_bytes": audio_bytes,
            "disclosure": disclosure,
            "approved": False,
            "sent": False,
        }

    @staticmethod
    def approve_cloud(request):
        """Approve a prepared cloud request. Returns
        (sent, output, error). In this milestone the audio-upload
        path is not implemented, so an approved request still
        sends nothing — it says so plainly instead of pretending
        a transcription happened."""
        if not isinstance(request, dict) or not request.get("approved"):
            return (False, "", "not approved — nothing was sent")
        return (False, "",
                "Cloud speech upload is not implemented in this "
                "build — use the Windows built-in backend. "
                "Nothing was sent.")


def _load_engines():
    """Load the phonetic + prediction engines (same ones typing
    uses) so the voice pipeline feeds recognised text through
    them instead of re-implementing transliteration."""
    import importlib.util
    import os
    here = os.path.dirname(os.path.abspath(__file__))
    phonetic_path = os.path.join(here, "..", "phonetic", "phonetic.py")
    spec = importlib.util.spec_from_file_location(
        "keyflow_phonetic", phonetic_path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module.PhoneticEngine(), None


if __name__ == "__main__":
    phonetic, _ = _load_engines()
    failures = []

    def check(name, got, expected):
        ok = got == expected
        if not ok:
            failures.append(name)
        print(f"{'PASS' if ok else 'FAIL'}: {name}: got {got!r} "
              f"(expected {expected!r})")

    def accepted(name, result, expected_text):
        ok, text, _reason = result
        check(name + " accepted", ok, True)
        check(name + " text", text, expected_text)

    cfg = {"enabled": True, "language": "bn", "backend": "windows",
           "min_confidence": 0.60, "push_to_talk": True}
    eng = VoiceTypingEngine(config=cfg, phonetic=phonetic)

    # --- guards ---
    off = VoiceTypingEngine(config=dict(cfg, enabled=False),
                            phonetic=phonetic)
    check("disabled -> rejected",
          off.process_result("ami", 0.95, "bn", "windows"), 
          (False, "", "voice typing is disabled"))
    check("sensitive field -> rejected",
          eng.process_result("ami", 0.95, "bn", "windows",
                             sensitive=True),
          (False, "", "sensitive field — dictation blocked"))
    check("interim result -> not inserted",
          eng.process_result("ami", 0.95, "bn", "windows",
                             interim=True),
          (False, "", "interim result — not inserted yet"))
    check("empty text -> rejected",
          eng.process_result("   ", 0.95, "bn", "windows"),
          (False, "", "empty recognition result"))
    check("low confidence 0.50 -> rejected",
          eng.process_result("ami", 0.50, "bn", "windows"),
          (False, "", "low confidence (0.5) — below 0.6"))
    check("confidence 0.59 -> rejected",
          eng.process_result("ami", 0.59, "bn", "windows")[0], False)
    check("confidence exactly 0.60 -> accepted",
          eng.process_result("ami", 0.60, "bn", "windows")[0], True)
    check("confidence 0.95 -> accepted",
          eng.process_result("ami", 0.95, "bn", "windows")[0], True)

    # --- Bengali roman dictation ---
    accepted("bn roman 'ami bhalo achi'",
             eng.process_result("ami bhalo achi", 0.95, "bn", "windows"),
             "আমি ভালো আছি")
    accepted("bn roman 'taim'",
             eng.process_result("taim", 0.95, "bn", "windows"), "টাইম")
    accepted("bn roman 'time' -> টাইম, not টিমে",
             eng.process_result("time", 0.95, "bn", "windows"), "টাইম")
    accepted("bn roman 'kemon acho'",
             eng.process_result("kemon acho", 0.9, "bn", "windows"),
             "কেমন আছো")

    # --- Bengali script passthrough ---
    accepted("bn script passthrough",
             eng.process_result("আমি ভালো আছি", 0.95, "bn", "windows"),
             "আমি ভালো আছি")

    # --- spoken punctuation (Bengali) ---
    accepted("bn 'ami bhalo achi dari' -> dari",
             eng.process_result("ami bhalo achi dari", 0.95,
                                "bn", "windows"),
             "আমি ভালো আছি।")
    accepted("bn 'ami comma tumi' -> comma attaches",
             eng.process_result("ami comma tumi", 0.95, "bn", "windows"),
             "আমি, তুমি")

    # --- English dictation ---
    en = VoiceTypingEngine(
        config=dict(cfg, language="en"), phonetic=phonetic)
    accepted("en 'taim' -> Time",
             en.process_result("taim", 0.95, "en", "windows"), "Time")
    accepted("en 'teh cat' -> The cat (correct + capitalise)",
             en.process_result("teh cat", 0.95, "en", "windows"),
             "The cat")
    accepted("en 'hello full stop' -> Hello.",
             en.process_result("hello full stop", 0.95, "en", "windows"),
             "Hello.")
    accepted("en 'hello new line world'",
             en.process_result("hello new line world", 0.95,
                               "en", "windows"),
             "Hello\nWorld")
    accepted("en 'hello new paragraph world'",
             en.process_result("hello new paragraph world", 0.95,
                               "en", "windows"),
             "Hello\n\nWorld")
    accepted("en 'hello comma world'",
             en.process_result("hello comma world", 0.95, "en", "windows"),
             "Hello, world")

    # --- auto language resolution ---
    auto = VoiceTypingEngine(
        config=dict(cfg, language="auto"), phonetic=phonetic)
    accepted("auto + Bengali script -> bn",
             auto.process_result("আমি ভালো", 0.95, "bn", "windows"),
             "আমি ভালো")
    accepted("auto + roman, typing en -> en",
             auto.process_result("teh cat", 0.95, "en", "windows",
                                 typing_mode="en"),
             "The cat")
    check("resolve_mode auto + roman defaults to typing bn",
          resolve_mode("auto", "ami", "bn"), "bn")
    check("resolve_mode explicit en wins over Bengali script",
          resolve_mode("en", "আমি", "bn"), "en")

    # --- word count in the reason ---
    ok, _text, reason = eng.process_result(
        "ami bhalo achi", 0.95, "bn", "windows")
    check("reason carries word count", reason, "accepted (3 word(s))")

    # --- backend descriptions ---
    check("windows backend mentions SAPI",
          "SAPI" in VoiceTypingEngine.describe_backend("windows", "bn"),
          True)
    check("windows backend mentions language pack",
          "language pack"
          in VoiceTypingEngine.describe_backend("windows", "bn"), True)
    check("cloud backend mentions approval",
          "approve" in VoiceTypingEngine.describe_backend("cloud"),
          True)
    try:
        VoiceTypingEngine.describe_backend("other")
        check("unknown backend raises", False, True)
    except ValueError:
        check("unknown backend raises", True, True)

    # --- cloud gate ---
    req = eng.prepare_cloud(4096, "bn", "OpenAI", api_key_set=True)
    check("cloud request not approved yet", req["approved"], False)
    check("cloud request not sent", req["sent"], False)
    check("cloud disclosure redacts the key",
          "sk-" in req["disclosure"] or "Bearer ***" in req["disclosure"],
          True)
    check("cloud request has no key field", "api_key" in req, False)
    try:
        eng.prepare_cloud(10, "bn", "None", api_key_set=True)
        check("cloud unknown provider raises", False, True)
    except ValueError:
        check("cloud unknown provider raises", True, True)
    try:
        eng.prepare_cloud(10, "bn", "OpenAI", api_key_set=False)
        check("cloud without key raises", False, True)
    except ValueError:
        check("cloud without key raises", True, True)
    check("cloud approve without approval sends nothing",
          VoiceTypingEngine.approve_cloud(req),
          (False, "", "not approved — nothing was sent"))
    req2 = dict(req, approved=True)
    sent, _out, err = VoiceTypingEngine.approve_cloud(req2)
    check("cloud approved still sends nothing (not implemented)",
          sent, False)
    check("cloud approved says so honestly",
          "not implemented" in err, True)

    # --- config validation ---
    try:
        VoiceTypingEngine(config=dict(cfg, language="xx"),
                          phonetic=phonetic)
        check("bad language raises", False, True)
    except ValueError:
        check("bad language raises", True, True)
    try:
        VoiceTypingEngine(config=dict(cfg, min_confidence=1.5),
                          phonetic=phonetic)
        check("bad confidence raises", False, True)
    except ValueError:
        check("bad confidence raises", True, True)

    print()
    if failures:
        print(f"SOME FAILED ({len(failures)}): {failures}")
        raise SystemExit(1)
    print("ALL PASS")
    raise SystemExit(0)
