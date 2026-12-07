// Standalone check for src/tsf/TextExpansion.cpp on Linux.
// Build:
//   g++ -std=c++17 -Wall -Wextra tests/cpp_expansion_check.cpp
//       src/tsf/TextExpansion.cpp -I src/tsf -o /tmp/cpp_expansion_check
//   /tmp/cpp_expansion_check [emoji.json] [snippets.json]
// Defaults point at the shipped data files; the check also verifies
// the file-loading path (not just the built-in tables).
#include "TextExpansion.h"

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
        } else if (cp < 0x10000) {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            cp -= 0x10000;
            out += static_cast<char>(0xF0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }
    return out;
}

static void check(const char* name, bool ok, const std::string& detail = "") {
    ++checks;
    if (!ok) ++failures;
    std::printf("%s: %s%s\n", ok ? "PASS" : "FAIL", name,
                detail.empty() ? "" : (" — " + detail).c_str());
}

int main(int argc, char** argv) {
    const char* emoji = argc > 1 ? argv[1]
        : "/home/hatch/workspace/keyflow/project/src/common/expansion/emoji.json";
    const char* snippets = argc > 2 ? argv[2]
        : "/home/hatch/workspace/keyflow/project/src/common/expansion/snippets.json";
    std::wstring wEmoji, wSnippets;
    for (const char* p = emoji; *p; ++p) wEmoji += static_cast<wchar_t>(*p);
    for (const char* p = snippets; *p; ++p) wSnippets += static_cast<wchar_t>(*p);
    KeyFlow::TextExpansion e(wEmoji, wSnippets);

    check("snippets loaded from file", e.Snippets().size() == 8,
          std::to_string(e.Snippets().size()));
    check("expand brb", e.ExpandTrigger(L"brb") == L"be right back");
    check("expand is case-insensitive", e.ExpandTrigger(L"BRB") == L"be right back");
    check("unknown trigger expands to nothing", e.ExpandTrigger(L"zzzz").empty());
    check("empty trigger expands to nothing", e.ExpandTrigger(L"").empty());
    check("expand in text, whole words only",
          e.ExpandInText(L"brb ty now") == L"be right back thank you now",
          ToUtf8(e.ExpandInText(L"brb ty now")));
    check("partial word is not expanded",
          e.ExpandInText(L"abbreviation") == L"abbreviation");
    check("empty text unchanged", e.ExpandInText(L"").empty());
    {
        auto g = e.PhrasesIn(L"Greeting");
        check("phrases by category", g.size() == 2 && g[0] == L"Assalamu Alaikum, how are you?");
    }
    check("unknown category is empty", e.PhrasesIn(L"Nope").empty());
    check("emoji search by keyword",
          [&] { for (auto& x : e.SearchEmoji(L"love")) if (x.ch == L"\u2764\uFE0F") return true; return false; }());
    check("emoji search by name",
          [&] { for (auto& x : e.SearchEmoji(L"tiger")) if (x.ch == L"\U0001F42F") return true; return false; }());
    check("emoji search is case-insensitive",
          [&] { for (auto& x : e.SearchEmoji(L"SMILE")) if (x.ch == L"\U0001F60A") return true; return false; }());
    check("empty emoji query returns all",
          e.SearchEmoji(L"").size() == e.Emoji().size());
    check("unknown emoji query is empty", e.SearchEmoji(L"zzzzqq").empty());
    check("symbol search finds taka",
          [&] { for (auto& x : e.SearchEmoji(L"taka")) if (x.ch == L"\u09F3") return true; return false; }());
    check("emoji table loaded from file (24 emoji + 16 symbols)",
          e.Emoji().size() == 40, std::to_string(e.Emoji().size()));
    check("unicode by codepoint", e.LookupUnicode(L"U+0985") == L"\u0985");
    check("unicode by bare hex", e.LookupUnicode(L"0986") == L"\u0986");
    check("unicode by name", e.LookupUnicode(L"pound") == L"\u00A3");
    check("unknown unicode is empty", e.LookupUnicode(L"U+FFFF").empty());
    check("smart quotes open then close",
          KeyFlow::TextExpansion::SmartPunctuation(L"\"hi\"", false) == L"\u201Chi\u201D");
    check("apostrophe between letters curls",
          KeyFlow::TextExpansion::SmartPunctuation(L"don't", false) == L"don\u2019t");
    check("double dash becomes em dash",
          KeyFlow::TextExpansion::SmartPunctuation(L"a--b", false) == L"a\u2014b");
    check("ellipsis",
          KeyFlow::TextExpansion::SmartPunctuation(L"wait...", false) == L"wait\u2026");
    check("plain text unchanged",
          KeyFlow::TextExpansion::SmartPunctuation(L"hello world", false) == L"hello world");
    check("Bengali full stop becomes dari",
          KeyFlow::TextExpansion::SmartPunctuation(L"\u0986\u09AE\u09BF.", true) ==
              L"\u0986\u09AE\u09BF\u0964");
    check("Bengali smart punctuation leaves Latin alone",
          KeyFlow::TextExpansion::SmartPunctuation(L"hi.", true) == L"hi.");

    std::printf(failures == 0 ? "ALL PASS (%d checks)\n"
                               : "SOME FAILED (%d/%d checks)\n",
                failures == 0 ? checks : failures, checks);
    return failures == 0 ? 0 : 1;
}
