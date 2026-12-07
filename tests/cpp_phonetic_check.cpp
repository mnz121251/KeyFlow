// Standalone check for src/tsf/PhoneticEngine.cpp on Linux.
// The engine is portable C++17 (no Windows headers), so it can be
// compiled and run here with g++ — unlike the TSF service itself.
// Build: g++ -std=c++17 test_engine.cpp PhoneticEngine.cpp -I src/tsf
// Checks the JSON load path (not just the built-in table), including
// fuzzy-only spellings that Milestone 1's C++ reader could not parse.
#include "PhoneticEngine.h"
#include <cstdio>
#include <string>
#include <vector>

static int failures = 0;
static void check(const char* mode, const char* in, const char* expected,
                  const std::wstring& got_w) {
    // Convert the (Bengali/ASCII) wide result back to UTF-8 for printing.
    std::string got;
    for (wchar_t wc : got_w) {
        char32_t cp = static_cast<char32_t>(wc);
        if (cp < 0x80) got += static_cast<char>(cp);
        else if (cp < 0x800) {
            got += static_cast<char>(0xC0 | (cp >> 6));
            got += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            got += static_cast<char>(0xE0 | (cp >> 12));
            got += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            got += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }
    bool ok = (got == expected);
    if (!ok) ++failures;
    std::printf("%s: mode=%s %s -> %s (expected %s)\n",
                ok ? "PASS" : "FAIL", mode, in, got.c_str(), expected);
}

int main(int argc, char** argv) {
    const char* json = argc > 1 ? argv[1]
        : "/home/hatch/workspace/keyflow/project/src/common/phonetic/bengali_phonetic.json";
    // PhoneticEngine takes a wstring path; the path is ASCII so the
    // narrow->wide conversion in the constructor is exact.
    std::wstring wpath;
    for (const char* p = json; *p; ++p) wpath += static_cast<wchar_t>(*p);
    KeyFlow::PhoneticEngine eng(wpath);

    auto bn = [&](const char* in, const char* exp) {
        std::wstring w;
        for (const char* p = in; *p; ++p) w += static_cast<wchar_t>(*p);
        check("bn", in, exp, eng.TransliterateWord(w));
    };
    auto en = [&](const char* in, const char* exp) {
        std::wstring w;
        for (const char* p = in; *p; ++p) w += static_cast<wchar_t>(*p);
        check("en", in, exp, eng.CorrectEnglish(w));
    };
    auto line = [&](const char* in, const char* exp) {
        std::wstring w;
        for (const char* p = in; *p; ++p) w += static_cast<wchar_t>(*p);
        check("bn-line", in, exp, eng.Transliterate(w));
    };

    // Core acceptance examples.
    bn("ami", "আমি"); bn("kh", "খ"); bn("ng", "ং");
    bn("taim", "টাইম"); bn("time", "টাইম"); bn("bangla", "বাংলা");
    en("taim", "Time"); en("tiem", "time"); en("teh", "the");
    // Fuzzy-only spellings: NOT in word_dictionary, so these pass
    // only if ParseStringArrayMap (Milestone 2 fix) works.
    bn("tyme", "টাইম"); bn("kamon", "কেমন"); bn("skool", "স্কুল");
    bn("bazar", "বাজার"); bn("tme", "টাইম"); bn("dhakha", "ঢাকা");
    // New dictionary words (Milestone 2 expansion).
    bn("baba", "বাবা"); bn("bondhu", "বন্ধু"); bn("shundor", "সুন্দর");
    bn("kotha", "কথা"); bn("taka", "টাকা");
    en("accomodate", "accommodate"); en("grammer", "grammar");
    en("remeber", "remember"); en("peopel", "people");
    // Milestone 3, Part A (2026-12-07): Avro rule-table checks.
    // Mirrors phonetic.py. Most go through the word dictionary;
    // the ones marked RULE are unseen words that must pass on the
    // character fallback alone, and OVERRIDE marks new dictionary
    // entries for words the rules alone get wrong (avro_rules.md).
    bn("kolom", "কলম"); bn("shokal", "সকাল");
    bn("bikash", "বিকাশ");              // RULE
    bn("bari", "বাড়ি"); bn("pani", "পানি"); bn("khabar", "খাবার");
    bn("notun", "নতুন"); bn("chokh", "চোখ"); bn("mukh", "মুখ");
    bn("alo", "আলো");                  // RULE: initial a=আ, final o=ো
    bn("amar", "আমার"); bn("gram", "গ্রাম"); bn("prem", "প্রেম");
    bn("sorkar", "সর্কার");              // RULE: dropped o + reph
    bn("bortoman", "বর্তমান");          // RULE: dropped o, reph, া
    bn("shomoy", "সময়"); bn("hoy", "হয়"); bn("shob", "সব");
    bn("shobai", "সবাই");               // OVERRIDE: rules give শবাই
    bn("kalo", "কালো");                 // RULE
    bn("purono", "পুরনো"); bn("bhalo", "ভালো");
    bn("shundor", "সুন্দর"); bn("ekhon", "এখন"); bn("kotha", "কথা");
    bn("bidyaloy", "বিদ্যালয়");        // RULE: ্য + য়
    bn("shikkha", "শিক্ষা");            // RULE: kkh conjunct = ক্ষ
    bn("porikkha", "পরীক্ষা");
    bn("kagoj", "কাগজ");                // RULE: dropped o before j
    bn("sagor", "সাগর");                // RULE: dropped o before r
    bn("dokan", "দোকান");
    bn("Taka", "টাকা");                 // RULE: capital T=ট (also dict)
    bn("poRa", "পড়া");                 // RULE: capital R=ড় (also dict)
    bn("rasta", "রাস্তা"); bn("khela", "খেলা"); bn("lekha", "লেখা");
    bn("bhalobasha", "ভালোবাসা");     // OVERRIDE: rules give ভালবাশা (অ/ও)
    bn("dowa", "দোয়া");               // OVERRIDE: rules give দওা (অ/ও)
    // Extra rule checks (unseen words, character fallback only).
    bn("niShThur", "নিষ্ঠুর");          // RULE: ShTh = ষ্ঠ
    bn("krriShN", "কৃষ্ণ");             // RULE: rri = ৃ, ShN = ষ্ণ
    bn("prithibi", "পৃথিবী");           // OVERRIDE: rules give প্রিথিবি
    bn("puShp", "পুষ্প");               // RULE: Shp = ষ্প
    bn("rriShi", "ঋষি"); bn("rriN", "ঋণ");   // RULE: rri = ঋ
    bn("rong", "রং");                   // RULE: word-end ng = ং
    bn("angga", "আঙ্গা");                // RULE: ngg = ঙ্গ
    bn("biye", "বিয়ে"); bn("koy", "কয়");     // RULE: y after vowel = য়
    bn("hawa", "হাওয়া");                // OVERRIDE: rule 7 gives হাওা
    bn("duHkh", "দুঃখ");                // RULE: H = ঃ
    bn("gOla", "গোলা");                 // RULE: capital O always = ো
    bn("srm", "সর্ম"); bn("drm", "দর্ম");      // RULE: reph
    bn("Sht", "ষ্ট"); bn("ShTh", "ষ্ঠ"); bn("ShN", "ষ্ণ");
    bn("Shk", "ষ্ক"); bn("Shp", "ষ্প"); bn("hm", "হ্ম"); bn("ddh", "দ্ধ");
    // Direct word/line checks.
    bn("kkh", "ক্ষ"); bn("Sh", "ষ"); bn("O", "ও");
    line("ami 123", "আমি ১২৩"); line("ami.", "আমি।"); line("dhaka.", "ঢাকা।");
    // Suggestion path must also return the fuzzy candidates.
    {
        std::wstring w = L"time";
        auto s = eng.SuggestBengali(w);
        bool ok = !s.empty() && s[0] == L"টাইম";
        if (!ok) ++failures;
        std::printf("%s: SuggestBengali('time')[0] == টাইম\n", ok ? "PASS" : "FAIL");
    }
    std::printf(failures == 0 ? "ALL PASS\n" : "SOME FAILED\n");
    return failures == 0 ? 0 : 1;
}
