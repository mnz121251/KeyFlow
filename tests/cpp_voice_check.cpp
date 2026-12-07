// Standalone check for src/tsf/VoiceTyping.cpp on Linux.
// The engine is portable C++17 (no Windows headers), so it can be
// compiled and run here with g++ — unlike the TSF service itself
// and the SAPI wrapper (VoiceTypingWin.cpp, Windows-only).
// Build:
//   g++ -std=c++17 -Wall -Wextra tests/cpp_voice_check.cpp
//       src/tsf/VoiceTyping.cpp src/tsf/PhoneticEngine.cpp
//       -I src/tsf -o /tmp/cpp_voice_check
//   /tmp/cpp_voice_check
// Mirrors src/common/voice/voice_typing.py exactly — same guards,
// same spoken punctuation, same transliteration / correction, same
// cloud gate. Any change must be made in both files.
#include "VoiceTyping.h"

#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>

using namespace KeyFlow;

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
    // ASCII literal -> wstring (all test inputs are ASCII except
    // the Bengali-script passthrough, which is built from UTF-8
    // bytes below with W8).
    std::wstring w;
    for (const char* p = s; *p; ++p) w += static_cast<wchar_t>(*p);
    return w;
}

static std::wstring W8(const char* s) {
    // UTF-8 literal -> wstring (Bengali is BMP: 3-byte sequences).
    std::wstring w;
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(s); *p;) {
        if (*p < 0x80) { w += static_cast<wchar_t>(*p++); continue; }
        char32_t cp = 0;
        int n = 0;
        if ((*p & 0xE0) == 0xC0) { cp = *p & 0x1F; n = 1; }
        else if ((*p & 0xF0) == 0xE0) { cp = *p & 0x0F; n = 2; }
        else if ((*p & 0xF8) == 0xF0) { cp = *p & 0x07; n = 3; }
        else { ++p; continue; }
        ++p;
        for (int i = 0; i < n && *p; ++i, ++p) cp = (cp << 6) | (*p & 0x3F);
        w += static_cast<wchar_t>(cp);
    }
    return w;
}

static void check(const char* name, bool ok, const std::string& detail) {
    ++checks;
    if (!ok) ++failures;
    printf("%s: %s: %s\n", ok ? "PASS" : "FAIL", name, detail.c_str());
}

static void checkText(const char* name, const VoiceOutcome& out,
                      bool wantAccepted, const std::wstring& wantText) {
    check(name, out.accepted == wantAccepted && out.insertText == wantText,
          "accepted=" + std::string(out.accepted ? "true" : "false") +
          " text='" + ToUtf8(out.insertText) + "' reason='" +
          ToUtf8(out.reason) + "'");
}

static VoiceRecognition Rec(const char* text, double conf, bool interim = false) {
    VoiceRecognition r;
    r.text = W(text);
    r.confidence = conf;
    r.language = L"bn";
    r.backend = L"windows";
    r.interim = interim;
    return r;
}

int main() {
    VoiceConfig cfg;
    cfg.enabled = true;
    cfg.language = L"bn";
    cfg.backend = L"windows";
    cfg.minConfidence = 0.60;
    cfg.pushToTalk = true;
    VoiceTypingEngine eng(cfg);

    // --- guards ---
    VoiceConfig offCfg = cfg;
    offCfg.enabled = false;
    VoiceTypingEngine off(offCfg);
    checkText("disabled -> rejected",
              off.ProcessResult(Rec("ami", 0.95), false, true),
              false, L"");
    checkText("sensitive field -> rejected",
              eng.ProcessResult(Rec("ami", 0.95), true, true),
              false, L"");
    checkText("interim result -> not inserted",
              eng.ProcessResult(Rec("ami", 0.95, true), false, true),
              false, L"");
    checkText("empty text -> rejected",
              eng.ProcessResult(Rec("   ", 0.95), false, true),
              false, L"");
    checkText("low confidence 0.50 -> rejected",
              eng.ProcessResult(Rec("ami", 0.50), false, true),
              false, L"");
    {
        VoiceOutcome o = eng.ProcessResult(Rec("ami", 0.59), false, true);
        check("confidence 0.59 -> rejected", !o.accepted, "accepted=false");
        o = eng.ProcessResult(Rec("ami", 0.60), false, true);
        check("confidence exactly 0.60 -> accepted", o.accepted, "accepted=true");
    }

    // --- Bengali roman dictation ---
    checkText("bn roman 'ami bhalo achi'",
              eng.ProcessResult(Rec("ami bhalo achi", 0.95), false, true),
              true, W8("আমি ভালো আছি"));
    checkText("bn roman 'taim'",
              eng.ProcessResult(Rec("taim", 0.95), false, true),
              true, W8("টাইম"));
    checkText("bn roman 'time' -> টাইম, not টিমে",
              eng.ProcessResult(Rec("time", 0.95), false, true),
              true, W8("টাইম"));
    checkText("bn roman 'kemon acho'",
              eng.ProcessResult(Rec("kemon acho", 0.9), false, true),
              true, W8("কেমন আছো"));

    // --- Bengali script passthrough ---
    {
        VoiceRecognition r;
        r.text = W8("আমি ভালো আছি");
        r.confidence = 0.95;
        checkText("bn script passthrough",
                  eng.ProcessResult(r, false, true),
                  true, W8("আমি ভালো আছি"));
    }

    // --- spoken punctuation (Bengali) ---
    checkText("bn 'ami bhalo achi dari' -> dari",
              eng.ProcessResult(Rec("ami bhalo achi dari", 0.95), false, true),
              true, W8("আমি ভালো আছি।"));
    checkText("bn 'ami comma tumi' -> comma attaches",
              eng.ProcessResult(Rec("ami comma tumi", 0.95), false, true),
              true, W8("আমি, তুমি"));

    // --- English dictation ---
    VoiceConfig enCfg = cfg;
    enCfg.language = L"en";
    VoiceTypingEngine en(enCfg);
    checkText("en 'taim' -> Time",
              en.ProcessResult(Rec("taim", 0.95), false, false),
              true, W("Time"));
    checkText("en 'teh cat' -> The cat",
              en.ProcessResult(Rec("teh cat", 0.95), false, false),
              true, W("The cat"));
    checkText("en 'hello full stop' -> Hello.",
              en.ProcessResult(Rec("hello full stop", 0.95), false, false),
              true, W("Hello."));
    checkText("en 'hello new line world'",
              en.ProcessResult(Rec("hello new line world", 0.95), false, false),
              true, W("Hello\nWorld"));
    checkText("en 'hello comma world'",
              en.ProcessResult(Rec("hello comma world", 0.95), false, false),
              true, W("Hello, world"));

    // --- auto language resolution ---
    VoiceConfig autoCfg = cfg;
    autoCfg.language = L"auto";
    VoiceTypingEngine autoEng(autoCfg);
    {
        VoiceRecognition r;
        r.text = W8("আমি ভালো");
        r.confidence = 0.95;
        checkText("auto + Bengali script -> bn",
                  autoEng.ProcessResult(r, false, false),
                  true, W8("আমি ভালো"));
    }
    checkText("auto + roman, typing en -> en",
              autoEng.ProcessResult(Rec("teh cat", 0.95), false, false),
              true, W("The cat"));
    check("resolve_mode auto + roman defaults to typing bn",
          autoEng.ResolveBengaliMode(L"auto", W("ami"), true), "bn");
    check("resolve_mode explicit en wins over Bengali script",
          !autoEng.ResolveBengaliMode(L"en", W8("আমি"), true), "en");

    // --- word count ---
    {
        VoiceOutcome o = eng.ProcessResult(Rec("ami bhalo achi", 0.95), false, true);
        check("word count is 3", o.words == 3,
              "words=" + std::to_string(o.words));
    }

    // --- backend descriptions ---
    check("windows backend mentions SAPI",
          VoiceTypingEngine::DescribeBackend(L"windows", L"bn").find(L"SAPI") != std::wstring::npos,
          "SAPI present");
    check("cloud backend mentions approval",
          VoiceTypingEngine::DescribeBackend(L"cloud", L"bn").find(L"approve") != std::wstring::npos,
          "approve present");
    {
        bool raised = false;
        try { VoiceTypingEngine::DescribeBackend(L"other", L"bn"); }
        catch (const std::invalid_argument&) { raised = true; }
        check("unknown backend raises", raised, "raised=true");
    }

    // --- cloud gate ---
    {
        PendingCloudRequest req = eng.PrepareCloud(4096, L"bn", L"OpenAI", true);
        check("cloud request not approved yet", !req.approved, "approved=false");
        check("cloud request not sent", !req.sent, "sent=false");
        check("cloud disclosure redacts the key",
              req.disclosure.find(L"Bearer ***") != std::wstring::npos,
              "Bearer *** present");
        bool raised = false;
        try { eng.PrepareCloud(10, L"bn", L"None", true); }
        catch (const std::invalid_argument&) { raised = true; }
        check("cloud unknown provider raises", raised, "raised=true");
        raised = false;
        try { eng.PrepareCloud(10, L"bn", L"OpenAI", false); }
        catch (const std::invalid_argument&) { raised = true; }
        check("cloud without key raises", raised, "raised=true");
        CloudSendResult r0 = VoiceTypingEngine::ApproveCloud(req);
        check("cloud approve without approval sends nothing",
              !r0.sent && r0.error == L"not approved — nothing was sent",
              ToUtf8(r0.error));
        PendingCloudRequest req2 = req;
        req2.approved = true;
        CloudSendResult r1 = VoiceTypingEngine::ApproveCloud(req2);
        check("cloud approved still sends nothing (not implemented)",
              !r1.sent, "sent=false");
        check("cloud approved says so honestly",
              r1.error.find(L"not implemented") != std::wstring::npos,
              ToUtf8(r1.error));
    }

    // --- config validation ---
    {
        bool raised = false;
        VoiceConfig bad = cfg;
        bad.language = L"xx";
        try { VoiceTypingEngine e(bad); } catch (const std::invalid_argument&) { raised = true; }
        check("bad language raises", raised, "raised=true");
        raised = false;
        bad = cfg;
        bad.minConfidence = 1.5;
        try { VoiceTypingEngine e(bad); } catch (const std::invalid_argument&) { raised = true; }
        check("bad confidence raises", raised, "raised=true");
    }

    printf("\n%d checks, %d failures\n", checks, failures);
    if (failures) {
        printf("SOME FAILED\n");
        return 1;
    }
    printf("ALL PASS\n");
    return 0;
}
