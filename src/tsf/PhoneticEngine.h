// PhoneticEngine.h — portable Bengali phonetic + English correction engine.
//
// Portable C++17: no Windows headers, no COM, no file I/O at runtime
// except loading the JSON table once at construction. The same lookup
// order is implemented in the Python twin
// (src/common/phonetic/phonetic.py), which IS verified on Linux —
// see that file and the test run recorded in PROJECT_STATUS.md.
// The C++ code below mirrors it exactly so the two cannot drift apart
// silently; any change to the lookup order must be made in both files
// and re-verified with `python3 phonetic.py` on Linux plus the Windows
// typing tests in tests/acceptance-checklist.md.
#pragma once

#include <string>
#include <vector>
#include <unordered_map>

namespace KeyFlow {

struct Suggestion {
    std::wstring text;
    bool isCorrection = false;
};

enum class InputLanguage;

class PhoneticEngine {
public:
    // Loads src/common/phonetic/bengali_phonetic.json from the given
    // path. If the file cannot be loaded, the engine falls back to a
    // small built-in table (core examples only) so typing never stops
    // working entirely — and logs the failure to the settings app.
    explicit PhoneticEngine(const std::wstring& jsonPath);
    PhoneticEngine(); // built-in table only (used by unit tests)

    // Bengali mode: roman word -> Bengali output.
    // Lookup order: word dictionary, fuzzy variants, single-token map,
    // then longest-match character transliteration. Dictionary/fuzzy
    // lookup is lowercased; the character fallback is case-sensitive
    // (Avro: T=ট vs t=ত, S=ষ vs s=স, R=ড় vs r=র) and follows the
    // rule table in src/common/phonetic/avro_rules.md (Milestone 3,
    // Part A). A trailing '.' on a word is the dari '।'.
    std::wstring TransliterateWord(const std::wstring& roman) const;

    // Bengali mode: whole line, word by word, preserving spaces.
    // Mirrors the Python twin's transliterate().
    std::wstring Transliterate(const std::wstring& text) const;

    // Bengali suggestion candidates for the suggestion bar, best first.
    std::vector<std::wstring> SuggestBengali(const std::wstring& roman) const;

    // English mode: returns the corrected word, or the input unchanged.
    // Preserves leading capitalisation ("Taim" -> "Time").
    std::wstring CorrectEnglish(const std::wstring& word) const;

    // Unified entry point used by the TSF service. In Bengali mode an
    // ambiguous word such as "time" offers টাইম; in English mode the
    // same input offers the corrected English word.
    std::vector<Suggestion> Suggest(const std::wstring& roman, bool bengaliMode) const;

    // True when the whole input is a known word (dictionary or fuzzy).
    bool IsKnownWord(const std::wstring& roman) const;

private:
    std::wstring TransliterateChars(const std::wstring& roman) const;
    // Longest-match split of a case-sensitive roman string. The
    // "rri" vowel wins over a conjunct ending in 'r' when they
    // overlap ("krri" -> k + rri, not kr + ri) — see avro_rules.md.
    std::vector<std::wstring> Tokenize(const std::wstring& roman) const;
    bool IsConsLike(const std::wstring& token) const;
    void LoadBuiltInTable();

    std::unordered_map<std::wstring, std::wstring> _words;       // word_dictionary
    std::unordered_map<std::wstring, std::vector<std::wstring>> _fuzzy; // fuzzy_variants
    std::unordered_map<std::wstring, std::wstring> _corrections; // english_corrections
    std::unordered_map<std::wstring, std::wstring> _consonants;
    std::unordered_map<std::wstring, std::wstring> _conjuncts;
    std::unordered_map<std::wstring, std::wstring> _vowels;      // independent
    std::unordered_map<std::wstring, std::wstring> _signs;       // vowel signs
    std::unordered_map<std::wstring, std::wstring> _digits;
};

} // namespace KeyFlow
