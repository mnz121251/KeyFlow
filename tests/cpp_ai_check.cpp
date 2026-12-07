// cpp_ai_check.cpp — Linux driver for AiAssistant.
//
// Mirrors the Python self-check in src/common/ai/ai_assistant.py
// (same scenarios). Build on Linux:
//   g++ -std=c++17 -Wall -Wextra tests/cpp_ai_check.cpp
//       src/tsf/AiAssistant.cpp src/tsf/PhoneticEngine.cpp
//       -I src/tsf -o /tmp/test_ai
// Expected: 29/29 PASS, no warnings. (The Python twin has 30 checks —
// it also checks the empty-input grammar case, which the C++
// driver covers via the empty-output path in GrammarFix.)
#include "AiAssistant.h"

#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>

using namespace KeyFlow;

static int failures = 0;
static int checks = 0;

static void Check(const std::string& name, const std::wstring& got,
                  const std::wstring& expected) {
    ++checks;
    bool ok = (got == expected);
    if (!ok) ++failures;
    std::printf("%s: %s\n", ok ? "PASS" : "FAIL", name.c_str());
    if (!ok) {
        std::printf("      got: %ls\n  expected: %ls\n", got.c_str(), expected.c_str());
    }
}

static void CheckBool(const std::string& name, bool got, bool expected) {
    ++checks;
    bool ok = (got == expected);
    if (!ok) ++failures;
    std::printf("%s: %s: got %s (expected %s)\n", ok ? "PASS" : "FAIL",
                name.c_str(), got ? "true" : "false",
                expected ? "true" : "false");
}

int main() {
    AiAssistant ai;

    Check("offline grammar fix teh->the",
          ai.GrammarFix(L"teh cat is here", L"en").output, L"The cat is here.");
    Check("offline grammar fix standalone i",
          ai.GrammarFix(L"i am here", L"en").output, L"I am here.");
    Check("offline grammar fix empty",
          ai.GrammarFix(L"", L"en").output, L"");
    Check("offline grammar fix bn roman",
          ai.GrammarFix(L"ami bhalo", L"bn").output, L"আমি ভালো");
    Check("offline grammar mode is offline",
          ai.GrammarFix(L"hello", L"en").mode, L"offline");
    CheckBool("offline grammar requires no approval",
              ai.GrammarFix(L"hello", L"en").requiresApproval, false);
    Check("formal rewrite expands don't",
          ai.Rewrite(L"I don't know.", L"Formal").output, L"I do not know.");
    Check("casual rewrite contracts do not",
          ai.Rewrite(L"I do not know.", L"Casual").output, L"I don't know.");
    Check("academic rewrite good->beneficial",
          ai.Rewrite(L"This is good.", L"Academic").output, L"This is beneficial.");
    Check("concise rewrite drops filler",
          ai.Rewrite(L"This is very good, just really nice.", L"Concise").output,
          L"This is good, nice.");
    Check("summarise takes first sentence",
          ai.Summarise(L"First one. Second one. Third one.").output, L"First one.");
    Check("expand restates the sentence",
          ai.Expand(L"Dhaka is big.").output,
          L"Dhaka is big. — that is, dhaka is big.");
    Check("translate bn->en ami bhalo",
          ai.Translate(L"ami bhalo", L"bn_to_en").output, L"I good");
    Check("translate en->bn I good",
          ai.Translate(L"I good", L"en_to_bn").output, L"আমি ভালো");
    Check("translate lists unknown words",
          ai.Translate(L"ami xyz", L"bn_to_en").untranslated == std::vector<std::wstring>{L"xyz"} ? L"yes" : L"no",
          L"yes");
    CheckBool("draft reply formal has greeting",
              ai.DraftReply(L"the meeting", L"Formal").output.rfind(L"Dear Sir/Madam,", 0) == 0,
              true);
    CheckBool("draft reply concise is short",
              ai.DraftReply(L"the meeting", L"Concise").output.find(L"Noted.") != std::wstring::npos,
              true);
    Check("explain known bn word",
          ai.ExplainWord(L"bhalo").output,
          L"bhalo — Bengali, means 'good' in English.");
    CheckBool("explain unknown word says so",
              ai.ExplainWord(L"zzz").output.find(L"not in the local dictionary") != std::wstring::npos,
              true);
    bool badProvider = false;
    try { AiAssistant bad(L"Nope"); } catch (const std::invalid_argument&) { badProvider = true; }
    CheckBool("bad provider raises", badProvider, true);
    bool badTone = false;
    try { ai.Rewrite(L"x", L"Shouty"); } catch (const std::invalid_argument&) { badTone = true; }
    CheckBool("bad tone raises", badTone, true);

    // --- external gate ---
    AiAssistant aiOff(L"None");
    bool noProvider = false;
    try { aiOff.PrepareExternal(L"grammar", L"hello"); } catch (const std::invalid_argument&) { noProvider = true; }
    CheckBool("prepare with no provider raises", noProvider, true);
    AiAssistant aiNoKey(L"OpenAI", false);
    bool noKey = false;
    try { aiNoKey.PrepareExternal(L"grammar", L"hello"); } catch (const std::invalid_argument&) { noKey = true; }
    CheckBool("prepare with no key raises", noKey, true);
    AiAssistant aiOk(L"Gemini", true);
    PendingExternalRequest pending = aiOk.PrepareExternal(L"grammar", L"hello world");
    CheckBool("pending request never includes the key", pending.apiKeyIncluded, false);
    CheckBool("pending request is not sent", pending.sent, false);
    CheckBool("pending disclosure names the provider",
              pending.disclosure.find(L"Gemini") != std::wstring::npos, true);
    CheckBool("approve without approval flag sends nothing",
              aiOk.Approve(pending).sent, false);
    pending.approved = true;
    AiResult result = aiOk.Approve(pending);
    CheckBool("approved request still sends nothing in this milestone", result.sent, false);
    CheckBool("approved result says the call is not implemented",
              result.disclosure.find(L"not implemented") != std::wstring::npos, true);

    std::printf("\n%d/%d checks passed\n", checks - failures, checks);
    if (failures) {
        std::printf("SOME FAILED (%d)\n", failures);
        return 1;
    }
    std::printf("ALL PASS\n");
    return 0;
}
