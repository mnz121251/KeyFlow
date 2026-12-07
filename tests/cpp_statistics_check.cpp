// Standalone check for src/tsf/Statistics.cpp on Linux.
// Build:
//   g++ -std=c++17 -Wall -Wextra tests/cpp_statistics_check.cpp
//       src/tsf/Statistics.cpp -I src/tsf -o /tmp/cpp_statistics_check
//   /tmp/cpp_statistics_check
#include "Statistics.h"

#include <cstdio>
#include <string>

static int failures = 0;
static int checks = 0;

static void check(const char* name, bool ok, const std::string& detail = "") {
    ++checks;
    if (!ok) ++failures;
    std::printf("%s: %s%s\n", ok ? "PASS" : "FAIL", name,
                detail.empty() ? "" : (" — " + detail).c_str());
}

int main() {
    using KeyFlow::Statistics;
    Statistics s;
    check("starts at zero", s.Total() == 0);
    s.Record("words_typed");
    s.Record("words_typed", 4);
    s.Record("corrections_made");
    s.Record("predictions_accepted", 2);
    s.Record("suggestions_shown", 3);
    s.Record("snippets_expanded");
    s.Record("clipboard_items_saved", 2);
    s.Record("ai_runs");
    s.Record("words_learned");
    check("counters increment",
          s.Counters().wordsTyped == 5 && s.Counters().correctionsMade == 1 &&
              s.Counters().predictionsAccepted == 2 &&
              s.Counters().suggestionsShown == 3 &&
              s.Counters().snippetsExpanded == 1 &&
              s.Counters().clipboardItemsSaved == 2 &&
              s.Counters().aiRuns == 1 && s.Counters().wordsLearned == 1);
    check("total is the sum", s.Total() == 16);
    s.Record("not_a_field");
    check("unknown field is ignored", s.Total() == 16);
    s.Record("words_typed", 0);
    check("zero amount is ignored", s.Counters().wordsTyped == 5);
    s.Record("words_typed", -3);
    check("negative amount is ignored", s.Counters().wordsTyped == 5);

    const std::string path = "/tmp/cpp_statistics_check.json";
    std::remove(path.c_str());
    Statistics s2(std::wstring(path.begin(), path.end()));
    s2.Record("words_typed", 7);
    s2.Record("corrections_made", 2);
    check("save writes a file", s2.Save());
    Statistics s3(std::wstring(path.begin(), path.end()));
    check("reload restores counters",
          s3.Counters().wordsTyped == 7 && s3.Counters().correctionsMade == 2 &&
              s3.Counters().predictionsAccepted == 0);
    s3.Clear();
    check("clear zeroes everything and saves",
          s3.Total() == 0 &&
              Statistics(std::wstring(path.begin(), path.end())).Total() == 0);
    {
        FILE* f = std::fopen(path.c_str(), "w");
        std::fputs("{not json", f);
        std::fclose(f);
    }
    check("corrupt file starts at zero",
          Statistics(std::wstring(path.begin(), path.end())).Total() == 0);
    {
        FILE* f = std::fopen(path.c_str(), "w");
        std::fputs("{\"words_typed\": -5, \"corrections_made\": 3, \"extra_field\": 99}", f);
        std::fclose(f);
    }
    Statistics s5(std::wstring(path.begin(), path.end()));
    check("negative and unknown fields are ignored on load",
          s5.Counters().wordsTyped == 0 && s5.Counters().correctionsMade == 3);
    std::remove(path.c_str());

    std::printf(failures == 0 ? "ALL PASS (%d checks)\n"
                               : "SOME FAILED (%d/%d checks)\n",
                failures == 0 ? checks : failures, checks);
    return failures == 0 ? 0 : 1;
}
