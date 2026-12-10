// PredictionEngine.cpp — portable implementation (C++17, no Windows APIs).
//
// Mirrors src/common/prediction/prediction.py exactly. JSON parsing
// uses the same minimal, strict-enough reader style as
// PhoneticEngine.cpp (flat string->int and string->string[] objects
// only — NOT a general JSON parser, and must not be used for
// untrusted input). If a file fails to load, the built-in tables are
// used instead, so typing never breaks. The full tables are validated
// by the Python twin on Linux; the C++ reader is validated by the
// driver in tests/cpp_prediction_check.cpp.
#include "PredictionEngine.h"

#include <algorithm>
#include <cctype>
#include <cwctype> // ::towlower (global, not std::)
#include <fstream>
#include <sstream>

namespace KeyFlow {
namespace {

// Minimal JSON helpers (flat objects only — see PhoneticEngine.cpp).
// The frequency file is UTF-8; conversion is the same Windows-path
// conversion as PhoneticEngine.cpp (Bengali is BMP, so one wchar_t
// per code point on both Windows UTF-16 and Linux UTF-32).
std::wstring ToWide(const std::string& s) {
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

// Roman keys are ASCII, so narrow conversion is exact for them.
std::string ToNarrow(const std::wstring& s) {
    std::string out;
    for (wchar_t wc : s) {
        if (wc < 0x80) out.push_back(static_cast<char>(wc));
    }
    return out;
}

std::wstring Lower(const std::wstring& s) {
    std::wstring out = s;
    for (auto& ch : out) ch = static_cast<wchar_t>(::towlower(ch));
    return out;
}

size_t SkipWs(const std::string& json, size_t p) {
    while (p < json.size() && std::isspace(static_cast<unsigned char>(json[p]))) ++p;
    return p;
}

// Parse one JSON string at p (whitespace before the quote is skipped).
// Returns the position just past the closing quote, or npos on failure.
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

// Extract a flat {"key": 123, ...} object starting at `pos`.
// Returns the position just past the closing brace, or npos on failure.
size_t ParseIntMap(const std::string& json, size_t pos,
                   std::unordered_map<std::wstring, int>& out) {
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
        if (pos >= json.size()) return std::string::npos;
        bool negative = false;
        if (json[pos] == '-') { negative = true; ++pos; }
        if (pos >= json.size() ||
            !std::isdigit(static_cast<unsigned char>(json[pos])))
            return std::string::npos;
        long value = 0;
        while (pos < json.size() &&
               std::isdigit(static_cast<unsigned char>(json[pos]))) {
            value = value * 10 + (json[pos] - '0');
            ++pos;
        }
        out[ToWide(key)] = negative ? -static_cast<int>(value)
                                    : static_cast<int>(value);
        pos = SkipWs(json, pos);
        if (pos < json.size() && json[pos] == ',') { ++pos; continue; }
        if (pos < json.size() && json[pos] == '}') return pos + 1;
        return std::string::npos;
    }
}

// Same as ParseIntMap, but into a sorted map (personal dictionary —
// the persisted file must be deterministic).
size_t ParseIntMapSorted(const std::string& json, size_t pos,
                         std::map<std::wstring, int>& out) {
    std::unordered_map<std::wstring, int> tmp;
    size_t end = ParseIntMap(json, pos, tmp);
    if (end == std::string::npos) return end;
    for (auto& kv : tmp) out[kv.first] = kv.second;
    return end;
}

// Extract a flat {"key": ["a", "b"], ...} object starting at `pos`.
// Same reader as PhoneticEngine.cpp's ParseStringArrayMap.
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

bool ReadFileUtf8(const std::wstring& path, std::string& out) {
    std::ifstream in(ToNarrow(path));
    if (!in) return false;
    std::stringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

// Position of the '{' that opens the named section, or npos.
size_t FindSection(const std::string& json, const char* name) {
    const std::string key = std::string("\"") + name + "\"";
    size_t p = json.find(key);
    if (p == std::string::npos) return std::string::npos;
    return json.find('{', p + key.size());
}

std::wstring StripEdgePunct(const std::wstring& w) {
    static const std::wstring punct = L".,!?;:\"'()";
    size_t first = 0;
    size_t last = w.size();
    while (first < last && punct.find(w[first]) != std::wstring::npos) ++first;
    while (last > first && punct.find(w[last - 1]) != std::wstring::npos) --last;
    return w.substr(first, last - first);
}

} // namespace

PredictionEngine::PredictionEngine(const std::wstring& freqPath,
                                   const std::wstring& personalPath,
                                   const std::wstring& phoneticPath)
    : _phonetic(phoneticPath), _personalPath(personalPath) {
    LoadBuiltInTables(); // always present as a safe fallback
    LoadFrequencyFile(freqPath);
    LoadPersonalFile(personalPath);
}

PredictionEngine::PredictionEngine() { LoadBuiltInTables(); }

void PredictionEngine::LoadBuiltInTables() {
    _bnWords = {
        {L"ami", 100}, {L"amar", 90}, {L"tumi", 88}, {L"tomake", 85},
        {L"bhalo", 85}, {L"kemon", 80}, {L"bangla", 80}, {L"dhaka", 70},
    };
    _enWords = {
        {L"the", 120}, {L"i", 110}, {L"you", 100},
        {L"time", 85}, {L"good", 80}, {L"thank", 76},
    };
    _bnBigrams = {
        {L"ami", {L"bhalo", L"tomake"}},
        {L"kemon", {L"acho"}},
    };
    _enBigrams = {
        {L"i", {L"am", L"will", L"have"}},
        {L"thank", {L"you"}},
        {L"good", {L"morning", L"night"}},
    };
    _bnPersonal.clear();
    _enPersonal.clear();
}

void PredictionEngine::LoadFrequencyFile(const std::wstring& path) {
    std::string json;
    if (!ReadFileUtf8(path, json)) return;
    size_t p;
    if ((p = FindSection(json, "bn_words")) != std::string::npos)
        ParseIntMap(json, p, _bnWords);
    if ((p = FindSection(json, "en_words")) != std::string::npos)
        ParseIntMap(json, p, _enWords);
    if ((p = FindSection(json, "bn_bigrams")) != std::string::npos)
        ParseStringArrayMap(json, p, _bnBigrams);
    if ((p = FindSection(json, "en_bigrams")) != std::string::npos)
        ParseStringArrayMap(json, p, _enBigrams);
}

void PredictionEngine::LoadPersonalFile(const std::wstring& path) {
    std::string json;
    if (!ReadFileUtf8(path, json)) return;
    size_t p;
    if ((p = FindSection(json, "bn")) != std::string::npos)
        ParseIntMapSorted(json, p, _bnPersonal);
    if ((p = FindSection(json, "en")) != std::string::npos)
        ParseIntMapSorted(json, p, _enPersonal);
}

void PredictionEngine::SavePersonalFile() const {
    if (_personalPath.empty()) return;
    std::ofstream out(ToNarrow(_personalPath));
    if (!out) return;
    auto writeMap = [&](const char* name,
                        const std::map<std::wstring, int>& m) {
        out << "  \"" << name << "\": {";
        bool first = true;
        for (auto& kv : m) {
            if (!first) out << ",";
            first = false;
            out << "\n    \"" << ToNarrow(kv.first) << "\": " << kv.second;
        }
        out << (m.empty() ? "}" : "\n  }");
    };
    out << "{\n";
    writeMap("bn", _bnPersonal);
    out << ",\n";
    writeMap("en", _enPersonal);
    out << "\n}\n";
}

std::wstring PredictionEngine::Display(const std::wstring& roman,
                                       bool bengaliMode) const {
    if (bengaliMode) return _phonetic.TransliterateWord(roman);
    return roman;
}

std::vector<std::wstring> PredictionEngine::Ranked(
    const std::vector<std::wstring>& romans, bool bengaliMode) const {
    const auto& freq = bengaliMode ? _bnWords : _enWords;
    const auto& personal = bengaliMode ? _bnPersonal : _enPersonal;
    std::vector<std::wstring> out = romans;
    std::sort(out.begin(), out.end(),
              [&](const std::wstring& a, const std::wstring& b) {
                  bool aPers = personal.count(a) > 0;
                  bool bPers = personal.count(b) > 0;
                  if (aPers != bPers) return aPers; // personal first
                  if (aPers && bPers) {
                      int ca = personal.at(a), cb = personal.at(b);
                      if (ca != cb) return ca > cb;
                  }
                  int fa = 0, fb = 0;
                  auto ia = freq.find(a), ib = freq.find(b);
                  if (ia != freq.end()) fa = ia->second;
                  if (ib != freq.end()) fb = ib->second;
                  if (fa != fb) return fa > fb;
                  return a < b;
              });
    return out;
}

std::vector<std::wstring> PredictionEngine::SuggestCompletion(
    const std::wstring& prefix, bool bengaliMode, size_t limit) const {
    const std::wstring p = Lower(prefix);
    const auto& freq = bengaliMode ? _bnWords : _enWords;
    const auto& personal = bengaliMode ? _bnPersonal : _enPersonal;
    std::vector<std::wstring> candidates;
    auto startsWith = [&](const std::wstring& w) {
        return w.size() >= p.size() && w.compare(0, p.size(), p) == 0;
    };
    for (auto& kv : freq)
        if (startsWith(kv.first)) candidates.push_back(kv.first);
    for (auto& kv : personal)
        if (startsWith(kv.first) &&
            std::find(candidates.begin(), candidates.end(), kv.first) ==
                candidates.end())
            candidates.push_back(kv.first);
    std::vector<std::wstring> ranked = Ranked(candidates, bengaliMode);
    if (ranked.size() > limit) ranked.resize(limit);
    std::vector<std::wstring> out;
    for (auto& r : ranked) out.push_back(Display(r, bengaliMode));
    return out;
}

std::vector<std::wstring> PredictionEngine::SuggestNext(
    const std::vector<std::wstring>& prevWords, bool bengaliMode,
    size_t limit) const {
    const auto& bigrams = bengaliMode ? _bnBigrams : _enBigrams;
    std::wstring last;
    for (auto it = prevWords.rbegin(); it != prevWords.rend(); ++it) {
        std::wstring w = StripEdgePunct(Lower(*it));
        if (!w.empty()) { last = w; break; }
    }
    if (!last.empty()) {
        auto it = bigrams.find(last);
        if (it != bigrams.end()) {
            std::vector<std::wstring> out;
            for (size_t i = 0; i < it->second.size() && out.size() < limit; ++i)
                out.push_back(Display(it->second[i], bengaliMode));
            return out;
        }
    }
    // Fallback: top-frequency words (personal boost applies).
    const auto& freq = bengaliMode ? _bnWords : _enWords;
    std::vector<std::wstring> all;
    for (auto& kv : freq) all.push_back(kv.first);
    std::vector<std::wstring> ranked = Ranked(all, bengaliMode);
    if (ranked.size() > limit) ranked.resize(limit);
    std::vector<std::wstring> out;
    for (auto& r : ranked) out.push_back(Display(r, bengaliMode));
    return out;
}

void PredictionEngine::LearnWord(const std::wstring& roman, bool bengaliMode) {
    std::wstring word = Lower(StripEdgePunct(roman));
    if (word.empty()) return;
    auto& personal = bengaliMode ? _bnPersonal : _enPersonal;
    personal[word] = personal[word] + 1;
    SavePersonalFile();
}

Correction PredictionEngine::Correct(const std::wstring& word,
                                     bool bengaliMode, bool sensitive) {
    Correction result;
    result.original = word;
    if (sensitive) {
        // Spec section 2: never auto-correct passwords, code, URLs
        // or email addresses. Nothing is recorded for undo.
        result.output = word;
        result.changed = false;
        return result;
    }
    if (bengaliMode)
        result.output = _phonetic.TransliterateWord(word);
    else
        result.output = _phonetic.CorrectEnglish(word);
    result.changed = (result.output != word);
    if (result.changed)
        _lastCorrection = std::make_pair(word, result.output);
    return result;
}

std::optional<std::wstring> PredictionEngine::UndoLast() {
    if (!_lastCorrection.has_value()) return std::nullopt;
    std::wstring original = _lastCorrection->first;
    _lastCorrection.reset();
    return original;
}

} // namespace KeyFlow
