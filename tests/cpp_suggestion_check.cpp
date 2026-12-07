// Standalone check for src/tsf/SuggestionBarModel.cpp on Linux.
// Build:
//   g++ -std=c++17 -Wall -Wextra tests/cpp_suggestion_check.cpp
//       src/tsf/SuggestionBarModel.cpp -I src/tsf -o /tmp/cpp_suggestion_check
//   /tmp/cpp_suggestion_check
#include "SuggestionBarModel.h"

#include <cstdio>
#include <string>
#include <vector>

static int failures = 0;
static int checks = 0;

static std::string ToUtf8(const std::wstring& w) {
    std::string out;
    for (wchar_t wc : w) {
        char32_t cp = static_cast<char32_t>(wc);
        if (cp < 0x80) out += static_cast<char>(cp);
        else if (cp < 0x800) {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }
    return out;
}

static std::string Join(const std::vector<std::wstring>& v) {
    std::string out = "[";
    for (size_t i = 0; i < v.size(); ++i) {
        if (i) out += ", ";
        out += ToUtf8(v[i]);
    }
    return out + "]";
}

static void check(const char* name, bool ok, const std::string& detail = "") {
    ++checks;
    if (!ok) ++failures;
    std::printf("%s: %s%s\n", ok ? "PASS" : "FAIL", name,
                detail.empty() ? "" : (" — " + detail).c_str());
}

int main() {
    using KeyFlow::SuggestionBarModel;
    SuggestionBarModel m;
    check("starts hidden", !m.IsVisible() && m.Accept().empty());
    check("move down while hidden is a no-op", !m.MoveDown());
    check("move up while hidden is a no-op", !m.MoveUp());

    m.SetCandidates({L"আমি", L"আমার", L"আসা"});
    check("visible with candidates", m.IsVisible() && m.Candidates().size() == 3);
    check("first candidate highlighted", m.SelectedIndex() == 0 && m.Accept() == L"আমি");
    m.MoveDown();
    check("down moves highlight", m.SelectedIndex() == 1 && m.Accept() == L"আমার");
    m.MoveDown();
    check("down again", m.SelectedIndex() == 2);
    m.MoveDown();
    check("down wraps to first", m.SelectedIndex() == 0 && m.Accept() == L"আমি");
    m.MoveUp();
    check("up wraps to last", m.SelectedIndex() == 2 && m.Accept() == L"আসা");
    m.MoveUp();
    check("up moves back", m.SelectedIndex() == 1);

    m.SetCandidates({L"Time", L"time", L"Time", L"the", L"thank", L"tomorrow", L"today"});
    check("de-duplicates and caps at 5",
          m.Candidates().size() == 5 && m.Candidates()[0] == L"Time" &&
              m.Candidates()[4] == L"tomorrow",
          Join(m.Candidates()));
    m.SetCandidates({L"টাইম"}, {L"ভালো", L"টাইম"});
    check("next-word merged after completions, de-duplicated",
          m.Candidates().size() == 2 && m.Candidates()[1] == L"ভালো",
          Join(m.Candidates()));
    check("not a next-word bar when completions exist", !m.IsShowingNextWords());
    m.SetCandidates({});
    check("empty candidates hide the bar", !m.IsVisible() && m.Accept().empty());
    m.ShowNextWords({L"ভালো", L"তোমাকে"});
    check("next-word bar shows after a commit",
          m.IsVisible() && m.Candidates().size() == 2 && m.IsShowingNextWords());
    check("next-word accept is the first", m.Accept() == L"ভালো");
    m.Hide();
    check("hide clears everything",
          !m.IsVisible() && m.Candidates().empty() && m.SelectedIndex() == 0);
    m.SetCandidates({L"only"});
    check("single candidate: up/down stay on it",
          m.MoveDown() && m.SelectedIndex() == 0 && m.MoveUp() && m.SelectedIndex() == 0);

    std::printf(failures == 0 ? "ALL PASS (%d checks)\n"
                               : "SOME FAILED (%d/%d checks)\n",
                failures == 0 ? checks : failures, checks);
    return failures == 0 ? 0 : 1;
}
