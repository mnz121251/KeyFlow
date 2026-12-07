// Statistics.h — typing statistics counters (portable C++17).
//
// Portable: no Windows headers, no COM. Mirrors
// src/common/statistics/statistics.py exactly and the C#
// StatisticsStore (src/app/StatisticsStore.cs) — same field names,
// same JSON format, same rules. Counters are ONLY incremented by
// real events (see statistics.py): words committed, corrections
// that actually changed a word, suggestions accepted/shown,
// snippets expanded, clipboard items saved, AI runs, words
// learned. Nothing is invented or estimated. A fresh install
// starts at zero.
//
// Persistence is one JSON file, %AppData%\KeyFlow\statistics.json
// on Windows (the TSF service writes it, the settings app reads
// it). A missing or corrupt file starts at zero, never throws.
#pragma once

#include <cstdint>
#include <string>

namespace KeyFlow {

struct StatisticsCounters {
    int64_t wordsTyped = 0;
    int64_t correctionsMade = 0;
    int64_t predictionsAccepted = 0;
    int64_t suggestionsShown = 0;
    int64_t snippetsExpanded = 0;
    int64_t clipboardItemsSaved = 0;
    int64_t aiRuns = 0;
    int64_t wordsLearned = 0;
    int64_t Total() const {
        return wordsTyped + correctionsMade + predictionsAccepted +
               suggestionsShown + snippetsExpanded + clipboardItemsSaved +
               aiRuns + wordsLearned;
    }
};

class Statistics {
public:
    // In-memory only (used by unit tests).
    Statistics();
    // Loads statistics.json from `path` when it exists; an absent or
    // corrupt file starts at zero, never throws.
    explicit Statistics(const std::wstring& path);

    // Field names are the JSON keys: "words_typed",
    // "corrections_made", "predictions_accepted", "suggestions_shown",
    // "snippets_expanded", "clipboard_items_saved", "ai_runs",
    // "words_learned". Unknown fields and non-positive amounts are
    // ignored.
    void Record(const std::string& field, int64_t amount = 1);
    void Clear(); // zeroes everything (and saves, when a path is set)
    bool Save() const;
    bool Load();

    const StatisticsCounters& Counters() const { return _counters; }
    int64_t Total() const { return _counters.Total(); }

private:
    StatisticsCounters _counters;
    std::wstring _path; // empty = in-memory only
};

} // namespace KeyFlow
