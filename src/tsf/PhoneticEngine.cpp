// PhoneticEngine.cpp — portable implementation (C++17, no Windows APIs).
//
// Mirrors src/common/phonetic/phonetic.py exactly. Lookup order:
//   1. word dictionary   2. fuzzy variants   3. single-token map
//   4. longest-match character transliteration (fallback only).
//
// JSON parsing: this file deliberately uses NO third-party JSON library.
// The table is small (a few hundred entries) and the installer ships it
// as bengali_phonetic.json next to the DLL. Parsing is a minimal,
// strict-enough reader for flat string->string and string->string[]
// objects — it is NOT a general JSON parser and must not be used for
// untrusted input. If parsing fails, the built-in table (core examples)
// is used instead, so typing never breaks. The full table is validated
// by the Python twin on Linux; the C++ parser is validated on Windows
// by the unit test in Phase 2 (see PROJECT_STATUS.md, "not started").
#include "PhoneticEngine.h"

#include <algorithm>
#include <cctype>
#include <cwctype> // ::towlower / ::towupper / ::iswupper (global, not std::)
#include <fstream>
#include <sstream>

namespace KeyFlow {
namespace {

// Minimal JSON helpers (flat objects only — see header comment).
std::wstring ToWide(const std::string& s) {
    // The JSON file is UTF-8. Convert UTF-8 -> UTF-16 (wchar_t on
    // Windows is UTF-16; on Linux wchar_t is UTF-32, but this file is
    // only ever compiled on Windows — see the _WIN32 note in the
    // TextService header. The conversion below is the Windows path.
    std::wstring out;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        char32_t cp = 0;
        size_t extra = 0;
        if (c < 0x80) { cp = c; extra = 0; }
        else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
        else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
        else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
        else { ++i; continue; } // invalid byte: skip, never crash
        for (size_t k = 1; k <= extra && i + k < s.size(); ++k)
            cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3F);
        i += extra + 1;
        if (cp < 0x10000) {
            out.push_back(static_cast<wchar_t>(cp));
        } else {
            cp -= 0x10000;
            out.push_back(static_cast<wchar_t>(0xD800 + (cp >> 10)));
            out.push_back(static_cast<wchar_t>(0xDC00 + (cp & 0x3FF)));
        }
    }
    return out;
}

std::wstring Lower(const std::wstring& s) {
    std::wstring out = s;
    for (auto& ch : out) ch = static_cast<wchar_t>(::towlower(ch));
    return out;
}

// Extract a flat {"key": "value", ...} object starting at `pos`.
// Returns the position just past the closing brace, or npos on failure.
size_t ParseStringMap(const std::string& json, size_t pos,
                      std::unordered_map<std::wstring, std::wstring>& out) {
    auto skipWs = [&](size_t p) {
        while (p < json.size() && std::isspace(static_cast<unsigned char>(json[p]))) ++p;
        return p;
    };
    auto parseString = [&](size_t p, std::string& value) -> size_t {
        p = skipWs(p);
        if (p >= json.size() || json[p] != '"') return std::string::npos;
        ++p;
        std::string raw;
        while (p < json.size() && json[p] != '"') {
            if (json[p] == '\\' && p + 1 < json.size()) { ++p; raw += json[p]; ++p; }
            else raw += json[p++];
        }
        if (p >= json.size()) return std::string::npos;
        value = raw;
        return p + 1;
    };
    pos = skipWs(pos);
    if (pos >= json.size() || json[pos] != '{') return std::string::npos;
    ++pos;
    while (true) {
        pos = skipWs(pos);
        if (pos >= json.size()) return std::string::npos;
        if (json[pos] == '}') return pos + 1;
        std::string key, value;
        pos = parseString(pos, key);
        if (pos == std::string::npos) return std::string::npos;
        pos = skipWs(pos);
        if (pos >= json.size() || json[pos] != ':') return std::string::npos;
        pos = parseString(pos + 1, value);
        if (pos == std::string::npos) return std::string::npos;
        out[ToWide(key)] = ToWide(value);
        pos = skipWs(pos);
        if (pos < json.size() && json[pos] == ',') { ++pos; continue; }
        if (pos < json.size() && json[pos] == '}') return pos + 1;
        return std::string::npos;
    }
}

// File-scope JSON helpers for the string->string[] reader below.
size_t SkipWs(const std::string& json, size_t p) {
    while (p < json.size() && std::isspace(static_cast<unsigned char>(json[p]))) ++p;
    return p;
}

// Parse one JSON string at p (p must point at the opening quote, or
// at whitespace before it). Returns the position just past the
// closing quote, or npos on failure. Escape sequences are handled the
// same way as in ParseStringMap (\" \\ \/ etc. pass through; the
// table file uses raw UTF-8, not \u escapes).
size_t ParseJsonString(const std::string& json, size_t p, std::string& value) {
    p = SkipWs(json, p);
    if (p >= json.size() || json[p] != '"') return std::string::npos;
    ++p;
    std::string raw;
    while (p < json.size() && json[p] != '"') {
        if (json[p] == '\\' && p + 1 < json.size()) { ++p; raw += json[p]; ++p; }
        else raw += json[p++];
    }
    if (p >= json.size()) return std::string::npos;
    value = raw;
    return p + 1;
}

// Extract a flat {"key": ["a", "b"], ...} object starting at `pos`.
// Returns the position just past the closing brace, or npos on
// failure. Used for fuzzy_variants only. Like ParseStringMap, this
// is a minimal reader for our own table file, not a general parser.
size_t ParseStringArrayMap(const std::string& json, size_t pos,
                           std::unordered_map<std::wstring, std::vector<std::wstring>>& out) {
    pos = SkipWs(json, pos);
    if (pos >= json.size() || json[pos] != '{') return std::string::npos;
    ++pos;
    while (true) {
        pos = SkipWs(json, pos);
        if (pos >= json.size()) return std::string::npos;
        if (json[pos] == '}') return pos + 1;
        std::string key;
        pos = ParseJsonString(json, pos, key);
        if (pos == std::string::npos) return std::string::npos;
        pos = SkipWs(json, pos);
        if (pos >= json.size() || json[pos] != ':') return std::string::npos;
        pos = SkipWs(json, pos + 1);
        if (pos >= json.size() || json[pos] != '[') return std::string::npos;
        ++pos;
        std::vector<std::wstring> values;
        while (true) {
            pos = SkipWs(json, pos);
            if (pos >= json.size()) return std::string::npos;
            if (json[pos] == ']') { ++pos; break; }
            std::string v;
            pos = ParseJsonString(json, pos, v);
            if (pos == std::string::npos) return std::string::npos;
            values.push_back(ToWide(v));
            pos = SkipWs(json, pos);
            if (pos < json.size() && json[pos] == ',') { ++pos; continue; }
            if (pos < json.size() && json[pos] == ']') { ++pos; break; }
            return std::string::npos;
        }
        out[ToWide(key)] = values;
        pos = SkipWs(json, pos);
        if (pos < json.size() && json[pos] == ',') { ++pos; continue; }
        if (pos < json.size() && json[pos] == '}') return pos + 1;
        return std::string::npos;
    }
}

} // namespace

PhoneticEngine::PhoneticEngine() { LoadBuiltInTable(); }

PhoneticEngine::PhoneticEngine(const std::wstring& jsonPath) {
    LoadBuiltInTable(); // always present as a safe fallback
    std::ifstream in(std::string(jsonPath.begin(), jsonPath.end()));
    if (!in) return; // keep built-in table; caller logs the miss
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string json = ss.str();
    // Section-by-section parse; a failure in one section leaves the
    // other sections (and the built-in table) intact.
    auto findSection = [&](const char* name) -> size_t {
        const std::string key = std::string("\"") + name + "\"";
        size_t p = json.find(key);
        if (p == std::string::npos) return std::string::npos;
        return json.find('{', p + key.size());
    };
    size_t p;
    if ((p = findSection("word_dictionary")) != std::string::npos)
        ParseStringMap(json, p, _words);
    if ((p = findSection("english_corrections")) != std::string::npos)
        ParseStringMap(json, p, _corrections);
    if ((p = findSection("consonants")) != std::string::npos)
        ParseStringMap(json, p, _consonants);
    if ((p = findSection("conjuncts")) != std::string::npos)
        ParseStringMap(json, p, _conjuncts);
    if ((p = findSection("independent_vowels")) != std::string::npos)
        ParseStringMap(json, p, _vowels);
    if ((p = findSection("vowel_signs")) != std::string::npos)
        ParseStringMap(json, p, _signs);
    if ((p = findSection("digits")) != std::string::npos)
        ParseStringMap(json, p, _digits);
    // fuzzy_variants is string -> string[]; parsed by
    // ParseStringArrayMap below (fixed in Milestone 2 — Milestone 1
    // left _fuzzy empty here, so fuzzy-only spellings such as "tyme"
    // or "kamon" fell through to character transliteration and came
    // out wrong in C++. The Python twin always parsed them, which is
    // why the bug was invisible on Linux until the C++ reader was
    // tested directly. Verification: tests/cpp_phonetic_check.md and
    // the /tmp test driver described there.)
    if ((p = findSection("fuzzy_variants")) != std::string::npos)
        ParseStringArrayMap(json, p, _fuzzy);
}

void PhoneticEngine::LoadBuiltInTable() {
    // Core examples only — the acceptance test must pass even if the
    // JSON file is missing. Mirrors the Python twin's word dictionary.
    _words = {
        {L"ami", L"আমি"}, {L"taim", L"টাইম"}, {L"time", L"টাইম"},
        {L"bangla", L"বাংলা"}, {L"kemon", L"কেমন"}, {L"acho", L"আছো"},
        {L"tumi", L"তুমি"}, {L"bhalo", L"ভালো"}, {L"dhaka", L"ঢাকা"},
        // Milestone 3, Part A dictionary overrides (see avro_rules.md).
        {L"kormo", L"কর্ম"}, {L"shona", L"শোনা"}, {L"shobai", L"সবাই"},
        {L"hawa", L"হাওয়া"}, {L"prithibi", L"পৃথিবী"},
    };
    _fuzzy = {
        {L"time", {L"টাইম", L"টাইমে"}},
        {L"taim", {L"টাইম", L"টাইমে"}},
    };
    _corrections = {
        {L"taim", L"Time"}, {L"tiem", L"time"}, {L"teh", L"the"},
        {L"recieve", L"receive"},
    };
    _consonants = {
        {L"k", L"ক"}, {L"kh", L"খ"}, {L"g", L"গ"}, {L"gh", L"ঘ"},
        {L"ng", L"ঙ"}, {L"c", L"চ"}, {L"ch", L"ছ"}, {L"j", L"জ"},
        {L"t", L"ত"}, {L"th", L"থ"}, {L"d", L"দ"}, {L"dh", L"ধ"},
        {L"n", L"ন"}, {L"p", L"প"}, {L"ph", L"ফ"}, {L"b", L"ব"},
        {L"bh", L"ভ"}, {L"m", L"ম"}, {L"r", L"র"}, {L"l", L"ল"},
        {L"s", L"স"}, {L"sh", L"শ"}, {L"Sh", L"ষ"}, {L"h", L"হ"},
    };
    _conjuncts = {
        {L"kt", L"ক্ত"}, {L"tr", L"ত্র"}, {L"st", L"স্ত"},
        // Milestone 3, Part A (see avro_rules.md).
        {L"Sht", L"ষ্ট"}, {L"ShTh", L"ষ্ঠ"}, {L"ShN", L"ষ্ণ"},
        {L"Shk", L"ষ্ক"}, {L"Shp", L"ষ্প"}, {L"hm", L"হ্ম"},
        {L"ddh", L"দ্ধ"},
    };
    _vowels = {
        {L"a", L"অ"}, {L"A", L"আ"}, {L"i", L"ই"}, {L"I", L"ঈ"},
        {L"u", L"উ"}, {L"U", L"ঊ"}, {L"e", L"এ"}, {L"o", L"ও"},
        {L"O", L"ও"}, {L"rri", L"ঋ"},
    };
    _signs = {
        {L"a", L"া"}, {L"A", L"া"}, {L"i", L"ি"}, {L"I", L"ী"},
        {L"u", L"ু"}, {L"U", L"ূ"}, {L"e", L"ে"}, {L"o", L"ো"},
        {L"O", L"ো"}, {L"rri", L"ৃ"},
    };
    _digits = {
        {L"0", L"০"}, {L"1", L"১"}, {L"2", L"২"}, {L"3", L"৩"},
        {L"4", L"৪"}, {L"5", L"৫"}, {L"6", L"৬"}, {L"7", L"৭"},
        {L"8", L"৮"}, {L"9", L"৯"},
    };
}

std::wstring PhoneticEngine::TransliterateWord(const std::wstring& roman) const {
    // Trailing '.' (dari) in Bengali mode — see avro_rules.md §8.
    if (!roman.empty() && roman.back() == L'.')
        return TransliterateWord(roman.substr(0, roman.size() - 1)) + L"।";
    // Dictionary/fuzzy lookup is lowercased; the character fallback
    // below is case-sensitive (Avro: T=ট vs t=ত).
    const std::wstring w = Lower(roman);
    auto it = _words.find(w);
    if (it != _words.end()) return it->second;
    auto fz = _fuzzy.find(w);
    if (fz != _fuzzy.end() && !fz->second.empty()) return fz->second[0];
    if (w == L"ng") return L"ং"; // word-end form; mid-word is ঙ
    // Single-token map is case-sensitive and uses the original input.
    auto c = _consonants.find(roman);
    if (c != _consonants.end()) return c->second;
    auto cj = _conjuncts.find(roman);
    if (cj != _conjuncts.end()) return cj->second;
    return TransliterateChars(roman);
}

std::wstring PhoneticEngine::Transliterate(const std::wstring& text) const {
    std::wstring out;
    size_t start = 0;
    while (true) {
        size_t sp = text.find(L' ', start);
        const std::wstring word = text.substr(
            start, sp == std::wstring::npos ? std::wstring::npos : sp - start);
        if (!out.empty()) out += L' ';
        out += TransliterateWord(word);
        if (sp == std::wstring::npos) break;
        start = sp + 1;
    }
    return out;
}

bool PhoneticEngine::IsConsLike(const std::wstring& token) const {
    // A token that behaves as a consonant for lookahead: consonants,
    // conjuncts, digits and 'w' (ব-ফলা). 'H' (ঃ) is a sign, not a
    // consonant, so it does not count here.
    return _consonants.count(token) || _conjuncts.count(token)
        || _digits.count(token) || token == L"w";
}

std::vector<std::wstring> PhoneticEngine::Tokenize(const std::wstring& w) const {
    // Longest-match keys, longest first. 'w' and 'H' are handled by
    // special rules in TransliterateChars but must still tokenise.
    std::vector<std::wstring> keys;
    for (auto& kv : _conjuncts) keys.push_back(kv.first);
    for (auto& kv : _consonants) keys.push_back(kv.first);
    for (auto& kv : _vowels) keys.push_back(kv.first);
    for (auto& kv : _digits) keys.push_back(kv.first);
    keys.push_back(L"w");
    keys.push_back(L"H");
    std::sort(keys.begin(), keys.end(),
              [](const std::wstring& a, const std::wstring& b) { return a.size() > b.size(); });

    std::vector<std::wstring> tokens;
    size_t i = 0;
    while (i < w.size()) {
        std::wstring matched;
        for (const auto& key : keys) {
            if (w.compare(i, key.size(), key) == 0) { matched = key; break; }
        }
        if (matched.empty()) { tokens.push_back(w.substr(i, 1)); ++i; continue; }
        // "krri": the 3-letter vowel "rri" wins over a conjunct
        // ending in 'r' when they overlap (see avro_rules.md).
        if (_conjuncts.count(matched) && !matched.empty() && matched.back() == L'r'
            && w.compare(i + matched.size() - 1, 3, L"rri") == 0)
            matched = matched.substr(0, matched.size() - 1);
        tokens.push_back(matched);
        i += matched.size();
    }
    return tokens;
}

std::wstring PhoneticEngine::TransliterateChars(const std::wstring& w) const {
    // Avro rule table — mirrors phonetic.py::_transliterate_chars
    // exactly. See src/common/phonetic/avro_rules.md.
    const std::vector<std::wstring> tokens = Tokenize(w);
    std::wstring out;
    bool pendingConsonant = false;
    std::wstring prevToken;
    for (size_t idx = 0; idx < tokens.size(); ++idx) {
        const std::wstring& tok = tokens[idx];
        const std::wstring* next =
            (idx + 1 < tokens.size()) ? &tokens[idx + 1] : nullptr;
        if (_digits.count(tok)) {
            out += _digits.at(tok); pendingConsonant = false;
        } else if (tok == L"ng") {
            // Rule 5: ঙ before k/kh/g/gh or a vowel, else ং.
            if (next != nullptr
                && (*next == L"k" || *next == L"kh" || *next == L"g"
                    || *next == L"gh" || _vowels.count(*next))) {
                out += L"ঙ"; pendingConsonant = true;
            } else {
                out += L"ং"; pendingConsonant = false;
            }
        } else if (tok == L"r") {
            // Rule 4: reph before a consonant, ra-phala otherwise.
            if (pendingConsonant) {
                if (next != nullptr && IsConsLike(*next)) {
                    out += L"র্"; pendingConsonant = false; // reph
                } else {
                    out += L"্র"; // ra-phala; pending stays true
                }
            } else {
                out += L"র"; pendingConsonant = true;
            }
        } else if (tok == L"y") {
            // Rule 6: ্য after a consonant, য় after a vowel, else য.
            if (pendingConsonant) {
                out += L"্য"; // ya-phala; pending stays true
            } else if (!prevToken.empty() && _vowels.count(prevToken)) {
                out += L"য়"; pendingConsonant = true; // consonant letter
            } else {
                out += L"য"; pendingConsonant = true;
            }
        } else if (tok == L"w") {
            // Rule 7: ্ব after a consonant, otherwise ও.
            if (pendingConsonant) {
                out += L"্ব"; // wa-phala; pending stays true
            } else {
                out += L"ও"; pendingConsonant = true; // vowel takes a sign
            }
        } else if (tok == L"H") {
            out += L"ঃ"; pendingConsonant = false; // visarga
        } else if (_conjuncts.count(tok)) {
            if (pendingConsonant) out += L"্";
            out += _conjuncts.at(tok); pendingConsonant = true;
        } else if (_consonants.count(tok)) {
            if (pendingConsonant) out += L"্";
            out += _consonants.at(tok); pendingConsonant = true;
        } else if (_vowels.count(tok)) {
            if (tok == L"a" && !pendingConsonant) {
                // Rule 2: a bare 'a' (no pending consonant) is আ.
                out += L"আ";
            } else if (tok == L"o" && pendingConsonant) {
                // Rule 3: lowercase 'o' after a consonant is the
                // inherent vowel — drop it before a consonant/
                // conjunct/digit, emit ো only before a vowel,
                // punctuation or end of word. Capital 'O' always
                // takes the sign below.
                if (next == nullptr || !IsConsLike(*next)) out += L"ো";
                pendingConsonant = false;
            } else if (pendingConsonant) {
                auto s = _signs.find(tok);
                out += (s != _signs.end()) ? s->second : _vowels.at(tok);
                pendingConsonant = false;
            } else {
                out += _vowels.at(tok); pendingConsonant = false;
            }
        } else {
            // Unknown character (punctuation etc.): keep it as-is.
            out += tok; pendingConsonant = false;
        }
        prevToken = tok;
    }
    return out;
}

std::vector<std::wstring> PhoneticEngine::SuggestBengali(const std::wstring& roman) const {
    const std::wstring w = Lower(roman);
    std::vector<std::wstring> out;
    auto add = [&](const std::wstring& s) {
        if (!s.empty() && std::find(out.begin(), out.end(), s) == out.end())
            out.push_back(s);
    };
    auto it = _words.find(w);
    if (it != _words.end()) add(it->second);
    auto fz = _fuzzy.find(w);
    if (fz != _fuzzy.end()) for (auto& s : fz->second) add(s);
    // Character fallback sees the original case (TransliterateWord
    // lowercases internally for the lookups above).
    add(TransliterateWord(roman));
    return out;
}

std::wstring PhoneticEngine::CorrectEnglish(const std::wstring& word) const {
    const std::wstring w = Lower(word);
    auto it = _corrections.find(w);
    if (it == _corrections.end()) return word;
    std::wstring fixed = it->second;
    if (!word.empty() && ::iswupper(word[0]) && !fixed.empty())
        fixed[0] = static_cast<wchar_t>(::towupper(fixed[0]));
    return fixed;
}

std::vector<Suggestion> PhoneticEngine::Suggest(const std::wstring& roman, bool bengaliMode) const {
    std::vector<Suggestion> out;
    if (!bengaliMode) {
        out.push_back({CorrectEnglish(roman), false});
        return out;
    }
    for (auto& s : SuggestBengali(roman))
        out.push_back({s, false});
    return out;
}

bool PhoneticEngine::IsKnownWord(const std::wstring& roman) const {
    const std::wstring w = Lower(roman);
    return _words.count(w) || _fuzzy.count(w);
}

} // namespace KeyFlow
