// Standalone check for src/tsf/PredictionEngine.cpp on Linux.
// The engine is portable C++17 (no Windows headers), so it can be
// compiled and run here with g++ — unlike the TSF service itself.
// Build:
//   g++ -std=c++17 -Wall -Wextra tests/cpp_prediction_check.cpp
//       src/tsf/PredictionEngine.cpp src/tsf/PhoneticEngine.cpp
//       -I src/tsf -o /tmp/cpp_prediction_check
//   /tmp/cpp_prediction_check [freq.json] [personal.json] [phonetic.json]
// The personal-dictionary path defaults to a temp file that the
// driver deletes first, so the shipped personal_dictionary.json is
// never polluted. Checks the JSON load path (not just the built-in
// table), the ranking rules, the sensitive-field guard, undo and
// persistence across a reload.
#include "PredictionEngine.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

static int failures = 0;
static int checks = 0;

static std::string ToUtf8(const std::wstring& w) {
    // Wide result back to UTF-8 for printing (Bengali is BMP, so one
    // wchar_t per code point on Linux — same as
    // tests/cpp_phonetic_check.cpp).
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

static std::wstring W(const char* s) {
    std::wstring w;
    for (const char* p = s; *p; ++p) w += static_cast<wchar_t>(*p);
    return w;
}

static std::string Join(const std::vector<std::wstring>& v) {
    std::string out = "[";
    for (size_t i = 0; i < v.size(); ++i) {
        if (i) out += ", ";
        out += ToUtf8(v[i]);
    }
    return out + "]";
}

static void check(const char* name, bool ok, const std::string& detail) {
    ++checks;
    if (!ok) ++failures;
    std::printf("%s: %s%s\n", ok ? "PASS" : "FAIL", name,
                detail.empty() ? "" : (" — " + detail).c_str());
}

static void checkFirst(const char* name,
                       const std::vector<std::wstring>& got,
                       const char* expected) {
    std::string detail = "got " + Join(got) + ", expected first " + expected;
    check(name, !got.empty() && ToUtf8(got[0]) == expected, detail);
}

int main(int argc, char** argv) {
    const char* freq = argc > 1 ? argv[1]
        : "/home/hatch/workspace/keyflow/project/src/common/prediction/word_frequency.json";
    const char* personal = argc > 2 ? argv[2] : "/tmp/cpp_prediction_personal.json";
    const char* phonetic = argc > 3 ? argv[3]
        : "/home/hatch/workspace/keyflow/project/src/common/phonetic/bengali_phonetic.json";
    std::remove(personal); // start from an empty personal dictionary

    KeyFlow::PredictionEngine eng(W(freq), W(personal), W(phonetic));

    // --- completion by prefix ---
    checkFirst("bn completion 'a' -> ami first",
               eng.SuggestCompletion(W("a"), true), "আমি");
    checkFirst("bn completion 'bh' -> bhalo first",
               eng.SuggestCompletion(W("bh"), true), "ভালো");
    checkFirst("en completion 'th' -> the first",
               eng.SuggestCompletion(W("th"), false), "the");
    checkFirst("en completion 'go' -> good first",
               eng.SuggestCompletion(W("go"), false), "good");
    check("en completion 't' contains time and thank",
          [&] {
              auto v = eng.SuggestCompletion(W("t"), false);
              bool hasTime = false, hasThank = false;
              for (auto& s : v) {
                  if (s == L"time") hasTime = true;
                  if (s == L"thank") hasThank = true;
              }
              return hasTime && hasThank;
          }(),
          Join(eng.SuggestCompletion(W("t"), false)));

    // --- next word from bigrams ---
    {
        auto got = eng.SuggestNext({W("ami")}, true);
        check("bn next after 'ami'",
              got.size() == 2 && got[0] == L"ভালো" && got[1] == L"তোমাকে",
              Join(got));
    }
    {
        auto got = eng.SuggestNext({W("thank")}, false);
        check("en next after 'thank'",
              got.size() == 1 && got[0] == L"you", Join(got));
    }
    checkFirst("en next after 'i' -> am first",
               eng.SuggestNext({W("i")}, false), "am");

    // --- fallback when no bigram ---
    checkFirst("en fallback (no bigram) -> the first",
               eng.SuggestNext({W("zzzz")}, false), "the");
    checkFirst("bn fallback (no bigram) -> ami first",
               eng.SuggestNext({W("zzzz")}, true), "আমি");

    // --- personal-dictionary boost (rare word outranks frequent) ---
    checkFirst("before learning, en 't' top is the (freq 120)",
               eng.SuggestCompletion(W("t"), false), "the");
    eng.LearnWord(W("tomorrow"), false);
    checkFirst("after learning tomorrow, en 't' top is tomorrow",
               eng.SuggestCompletion(W("t"), false), "tomorrow");
    checkFirst("before learning, bn 's' top is salam (freq 70)",
               eng.SuggestCompletion(W("s"), true), "সালাম");
    eng.LearnWord(W("shokal"), true);
    checkFirst("after learning shokal, bn 's' top is shokal",
               eng.SuggestCompletion(W("s"), true), "সকাল");
    eng.LearnWord(W("keyflow"), false);
    {
        auto got = eng.SuggestCompletion(W("key"), false);
        check("learned word outside freq table is still suggested",
              got.size() == 1 && got[0] == L"keyflow", Join(got));
    }

    // --- auto-correction ---
    {
        auto c = eng.Correct(W("taim"), false);
        check("en correct taim -> Time",
              c.changed && c.output == L"Time" && c.original == L"taim",
              ToUtf8(c.output));
    }
    {
        auto c = eng.Correct(W("tiem"), false);
        check("en correct tiem -> time",
              c.changed && c.output == L"time", ToUtf8(c.output));
    }
    {
        auto c = eng.Correct(W("ami"), true);
        check("bn correct ami -> আমি",
              c.changed && c.output == L"আমি", ToUtf8(c.output));
    }
    {
        auto c = eng.Correct(W("hello"), false);
        check("en correct hello unchanged",
              !c.changed && c.output == L"hello", ToUtf8(c.output));
    }

    // --- sensitive-field guard: never correct ---
    {
        auto c = eng.Correct(W("taim"), false, true);
        check("sensitive en: taim unchanged",
              !c.changed && c.output == L"taim", ToUtf8(c.output));
    }
    {
        auto c = eng.Correct(W("ami"), true, true);
        check("sensitive bn: ami unchanged",
              !c.changed && c.output == L"ami", ToUtf8(c.output));
    }

    // --- undo ---
    {
        KeyFlow::PredictionEngine e2(W(freq), W(personal), W(phonetic));
        auto none = e2.UndoLast();
        check("undo with no correction -> none", !none.has_value(), "");
        e2.Correct(W("taim"), false);
        auto back = e2.UndoLast();
        check("undo restores original",
              back.has_value() && *back == L"taim",
              back.has_value() ? ToUtf8(*back) : "(none)");
        check("undo clears after use", !e2.UndoLast().has_value(), "");
    }

    // --- persistence: reload from disk, still boosted ---
    {
        KeyFlow::PredictionEngine e3(W(freq), W(personal), W(phonetic));
        checkFirst("persistence: reloaded engine still boosts tomorrow",
                   e3.SuggestCompletion(W("t"), false), "tomorrow");
        checkFirst("persistence: reloaded engine still boosts shokal",
                   e3.SuggestCompletion(W("s"), true), "সকাল");
    }

    std::printf(failures == 0 ? "ALL PASS (%d checks)\n"
                               : "SOME FAILED (%d/%d checks)\n",
                failures == 0 ? checks : failures, checks);
    return failures == 0 ? 0 : 1;
}
