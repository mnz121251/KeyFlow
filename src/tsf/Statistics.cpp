// Statistics.cpp — portable implementation (C++17).
// Mirrors src/common/statistics/statistics.py exactly.
// The JSON reader/writer here is deliberately minimal (flat
// string->integer object only) — the same style as the other
// portable engines — and must not be used for untrusted input.
#include "Statistics.h"

#include <cctype>
#include <fstream>
#include <sstream>

namespace KeyFlow {
namespace {

std::string ToNarrow(const std::wstring& s) {
    std::string out;
    for (wchar_t wc : s) {
        if (wc < 0x80) out.push_back(static_cast<char>(wc));
    }
    return out;
}

int64_t* FieldPtr(StatisticsCounters& c, const std::string& field) {
    if (field == "words_typed") return &c.wordsTyped;
    if (field == "corrections_made") return &c.correctionsMade;
    if (field == "predictions_accepted") return &c.predictionsAccepted;
    if (field == "suggestions_shown") return &c.suggestionsShown;
    if (field == "snippets_expanded") return &c.snippetsExpanded;
    if (field == "clipboard_items_saved") return &c.clipboardItemsSaved;
    if (field == "ai_runs") return &c.aiRuns;
    if (field == "words_learned") return &c.wordsLearned;
    return nullptr;
}

} // namespace

Statistics::Statistics() = default;

Statistics::Statistics(const std::wstring& path) : _path(path) { Load(); }

void Statistics::Record(const std::string& field, int64_t amount) {
    if (amount <= 0) return;
    int64_t* p = FieldPtr(_counters, field);
    if (p) *p += amount;
}

void Statistics::Clear() {
    _counters = StatisticsCounters{};
    if (!_path.empty()) Save();
}

bool Statistics::Save() const {
    if (_path.empty()) return false;
    std::string tmp = ToNarrow(_path) + ".tmp";
    std::ofstream out(tmp);
    if (!out) return false;
    out << "{\n"
        << "  \"ai_runs\": " << _counters.aiRuns << ",\n"
        << "  \"clipboard_items_saved\": " << _counters.clipboardItemsSaved << ",\n"
        << "  \"corrections_made\": " << _counters.correctionsMade << ",\n"
        << "  \"predictions_accepted\": " << _counters.predictionsAccepted << ",\n"
        << "  \"snippets_expanded\": " << _counters.snippetsExpanded << ",\n"
        << "  \"suggestions_shown\": " << _counters.suggestionsShown << ",\n"
        << "  \"words_learned\": " << _counters.wordsLearned << ",\n"
        << "  \"words_typed\": " << _counters.wordsTyped << "\n"
        << "}\n";
    out.close();
    if (!out) return false;
    // Atomic-ish replace: rename over the old file. std::rename
    // replaces on Windows and POSIX alike for files.
    std::remove(ToNarrow(_path).c_str());
    return std::rename(tmp.c_str(), ToNarrow(_path).c_str()) == 0;
}

bool Statistics::Load() {
    if (_path.empty()) return false;
    std::ifstream in(ToNarrow(_path));
    if (!in) return false;
    std::stringstream ss;
    ss << in.rdbuf();
    std::string json = ss.str();
    // Flat scan for "key": number pairs. Negative or unknown values
    // are ignored (a negative count can never be real).
    StatisticsCounters loaded;
    size_t p = 0;
    while (p < json.size()) {
        size_t q1 = json.find('"', p);
        if (q1 == std::string::npos) break;
        size_t q2 = json.find('"', q1 + 1);
        if (q2 == std::string::npos) break;
        std::string key = json.substr(q1 + 1, q2 - q1 - 1);
        size_t colon = json.find(':', q2 + 1);
        if (colon == std::string::npos) break;
        size_t n = colon + 1;
        while (n < json.size() &&
               std::isspace(static_cast<unsigned char>(json[n]))) ++n;
        bool negative = false;
        if (n < json.size() && json[n] == '-') { negative = true; ++n; }
        if (n >= json.size() ||
            !std::isdigit(static_cast<unsigned char>(json[n]))) {
            p = q2 + 1;
            continue;
        }
        int64_t value = 0;
        while (n < json.size() &&
               std::isdigit(static_cast<unsigned char>(json[n]))) {
            value = value * 10 + (json[n] - '0');
            ++n;
        }
        if (!negative) {
            int64_t* dst = FieldPtr(loaded, key);
            if (dst) *dst = value;
        }
        p = n;
    }
    _counters = loaded;
    return true;
}

} // namespace KeyFlow
