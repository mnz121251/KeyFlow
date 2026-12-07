// cpp_clipboard_monitor_check.cpp — Linux driver for the Milestone 6
// clipboard-monitor rules and the encrypted-store hook.
//
// Tests the portable parts of ClipboardManager that the Windows
// monitor (ClipboardMonitor, AddClipboardFormatListener) relies on:
//   * ClassifyKind — copied URLs are "link", everything else "text".
//   * ShouldStore — sensitive / empty / unknown-kind items are never
//     stored (the monitor calls this before Add()).
//   * Encryption hook — SetEncryptor with a reversible test transform
//     (string reversal, standing in for DPAPI on Windows): an
//     encrypted store round-trips, and a store written encrypted
//     without a decryptor loads as empty rather than as garbage.
// Build on Linux:
//   g++ -std=c++17 -Wall -Wextra tests/cpp_clipboard_monitor_check.cpp
//       src/tsf/ClipboardManager.cpp -I src/tsf -o /tmp/test_clip_monitor
// Expected: 17/17 PASS, no warnings.
#include "ClipboardManager.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

using namespace KeyFlow;

static int failures = 0;
static int checks = 0;

static void Check(const std::string& name, bool got, bool expected) {
    ++checks;
    bool ok = (got == expected);
    if (!ok) ++failures;
    std::printf("%s: %s: got %s (expected %s)\n", ok ? "PASS" : "FAIL",
                name.c_str(), got ? "true" : "false",
                expected ? "true" : "false");
}

static void CheckStr(const std::string& name, const std::string& got,
                     const std::string& expected) {
    ++checks;
    bool ok = (got == expected);
    if (!ok) ++failures;
    std::printf("%s: %s: got %s (expected %s)\n", ok ? "PASS" : "FAIL",
                name.c_str(), got.c_str(), expected.c_str());
}

static std::string Reverse(const std::string& s) {
    return std::string(s.rbegin(), s.rend());
}

int main() {
    // --- ClassifyKind ---
    CheckStr("classify https URL is link",
             ClipboardManager::ClassifyKind("https://example.com/page"), "link");
    CheckStr("classify http URL is link",
             ClipboardManager::ClassifyKind("HTTP://Example.COM"), "link");
    CheckStr("classify www. is link",
             ClipboardManager::ClassifyKind("  www.example.com"), "link");
    CheckStr("classify plain text is text",
             ClipboardManager::ClassifyKind("hello world"), "text");
    CheckStr("classify Bengali text is text",
             ClipboardManager::ClassifyKind("আমি ভালো আছি"), "text");
    CheckStr("classify empty is text",
             ClipboardManager::ClassifyKind("   "), "text");

    // --- ShouldStore ---
    Check("should_store rejects sensitive",
          ClipboardManager::ShouldStore("secret", "text", true), false);
    Check("should_store rejects empty text",
          ClipboardManager::ShouldStore("   ", "text", false), false);
    Check("should_store rejects unknown kind",
          ClipboardManager::ShouldStore("x", "video", false), false);
    Check("should_store accepts link",
          ClipboardManager::ShouldStore("https://x.test", "link", false), true);
    Check("should_store accepts image with empty text",
          ClipboardManager::ShouldStore("", "image", false), true);
    Check("should_store accepts normal text",
          ClipboardManager::ShouldStore("note", "text", false), true);

    // --- Encryption hook round-trip (test transform = reversal) ---
    const std::string path = "/tmp/keyflow_monitor_check.json";
    std::remove(path.c_str());
    {
        ClipboardManager store(std::wstring(path.begin(), path.end()));
        store.SetEncryptor(Reverse, Reverse);
        Check("encrypted add returns id 1",
              store.Add("hello world", "text", "General", false, 1796600000) == 1, true);
        Check("encrypted store count is 1",
              store.Count() == 1, true);
    }
    {
        // Reopen WITH the decryptor: the item must come back.
        ClipboardManager store(std::wstring(path.begin(), path.end()));
        store.SetEncryptor(Reverse, Reverse);
        // NOTE: the path constructor calls Load() before the hook is
        // set, so an encrypted file loads empty there. Reload after
        // installing the hook to exercise the decrypt path.
        Check("encrypted reopen loads 1 item after decryptor + reload",
              store.Load() && store.Count() == 1, true);
        Check("encrypted reopen keeps text",
              !store.List().empty() && store.List()[0].text == "hello world", true);
    }
    {
        // Reopen WITHOUT a decryptor: must load empty, never garbage.
        ClipboardManager store(std::wstring(path.begin(), path.end()));
        Check("encrypted file without decryptor loads empty",
              store.Count() == 0, true);
    }
    std::remove(path.c_str());

    std::printf("%s: %d/%d checks passed\n",
                failures == 0 ? "ALL PASS" : "SOME FAILED", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
