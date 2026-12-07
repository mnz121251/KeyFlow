// PredictionEngine.h — offline prediction + auto-correction engine.
//
// Portable C++17: no Windows headers, no COM. Mirrors
// src/common/prediction/prediction.py exactly so the two cannot drift
// apart silently; any change to ranking, correction or undo behaviour
// must be made in both files and re-verified with
// `python3 prediction.py` on Linux plus the C++ driver in
// tests/cpp_prediction_check.cpp.
//
// Data files (flat maps only, so the minimal JSON reader in the .cpp
// can parse them — same style as PhoneticEngine.cpp):
//   src/common/prediction/word_frequency.json
//       bn_words / en_words   (word -> frequency)
//       bn_bigrams / en_bigrams (word -> [next words])
//   src/common/prediction/personal_dictionary.json
//       bn / en (word -> times learned)
//
// Ranking (same in Python and C++):
//   1. Personal-dictionary words first, by times learned (desc),
//      then base frequency (desc), then alphabetically.
//   2. All other words by frequency (desc), then alphabetically.
// Bigram results keep their stored order.
//
// Auto-correction never runs in a sensitive field (password, code,
// URL, email — spec section 2): Correct(..., sensitive=true) returns
// the word unchanged and records nothing for undo.
#pragma once

#include "PhoneticEngine.h"

#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace KeyFlow {

struct Correction {
    std::wstring output;   // corrected (or transliterated) word
    bool changed = false;  // true when output differs from input
    std::wstring original; // input word, unchanged
};

class PredictionEngine {
public:
    // Loads word_frequency.json, personal_dictionary.json and the
    // phonetic table from the given paths. A file that cannot be
    // loaded leaves the built-in table in place, so prediction never
    // breaks typing entirely.
    PredictionEngine(const std::wstring& freqPath,
                     const std::wstring& personalPath,
                     const std::wstring& phoneticPath);
    PredictionEngine(); // built-in tables only (used by unit tests)

    // Completion: roman prefix -> ranked candidates, best first.
    // Bengali results are transliterated to Bengali script via
    // PhoneticEngine; English results are plain words.
    // bengaliMode=true selects Bengali, false selects English.
    std::vector<std::wstring> SuggestCompletion(const std::wstring& prefix,
                                                bool bengaliMode,
                                                size_t limit = 5) const;

    // Next-word prediction after the words typed so far; only the
    // last word is used. Falls back to the top-frequency words when
    // no bigram is known for it.
    std::vector<std::wstring> SuggestNext(
        const std::vector<std::wstring>& prevWords, bool bengaliMode,
        size_t limit = 5) const;

    // Record `roman` as a user-approved word (persisted to the
    // personal dictionary file when one was given). Learned words
    // rank above all others afterwards.
    void LearnWord(const std::wstring& roman, bool bengaliMode);

    // Auto-correct one word. English mode uses the existing
    // english_corrections table; Bengali mode transliterates.
    // With sensitive=true the word is returned unchanged.
    Correction Correct(const std::wstring& word, bool bengaliMode,
                       bool sensitive = false);

    // Original text of the last correction that changed something,
    // or std::nullopt when there is nothing to undo. Clears after use.
    std::optional<std::wstring> UndoLast();

private:
    void LoadBuiltInTables();
    void LoadFrequencyFile(const std::wstring& path);
    void LoadPersonalFile(const std::wstring& path);
    void SavePersonalFile() const;
    std::wstring Display(const std::wstring& roman, bool bengaliMode) const;
    std::vector<std::wstring> Ranked(
        const std::vector<std::wstring>& romans, bool bengaliMode) const;

    PhoneticEngine _phonetic;
    std::unordered_map<std::wstring, int> _bnWords;
    std::unordered_map<std::wstring, int> _enWords;
    std::unordered_map<std::wstring, std::vector<std::wstring>> _bnBigrams;
    std::unordered_map<std::wstring, std::vector<std::wstring>> _enBigrams;
    // std::map (sorted) so the persisted file is deterministic.
    std::map<std::wstring, int> _bnPersonal;
    std::map<std::wstring, int> _enPersonal;
    std::wstring _personalPath; // empty when no file was given
    std::optional<std::pair<std::wstring, std::wstring>> _lastCorrection;
};

} // namespace KeyFlow
