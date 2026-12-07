// cpp_clipboard_check.cpp — Linux driver for ClipboardManager.
//
// Mirrors the Python self-check in src/common/clipboard/clipboard.py
// (same scenarios, same fixed epoch). Build on Linux:
//   g++ -std=c++17 -Wall -Wextra tests/cpp_clipboard_check.cpp
//       src/tsf/ClipboardManager.cpp -I src/tsf -o /tmp/test_clipboard
// Expected: 29/29 PASS, no warnings. The .exe is NOT run on Windows
// here; the mingw cross-compile (build/CROSS_COMPILE.md) only proves
// the file compiles for the Windows target.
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

static void CheckInt(const std::string& name, long long got, long long expected) {
    ++checks;
    bool ok = (got == expected);
    if (!ok) ++failures;
    std::printf("%s: %s: got %lld (expected %lld)\n", ok ? "PASS" : "FAIL",
                name.c_str(), got, expected);
}

static std::vector<int64_t> Ids(const std::vector<ClipboardItem>& items) {
    std::vector<int64_t> out;
    for (auto& i : items) out.push_back(i.id);
    return out;
}

int main() {
    const int64_t T0 = 1796600000;
    ClipboardManager store; // in-memory

    CheckInt("add text returns id 1",
             store.Add("hello world", "text", "General", false, T0), 1);
    CheckInt("sensitive item is NOT stored",
             store.Add("my password", "text", "General", true, T0), -1);
    CheckInt("empty text is NOT stored",
             store.Add("   ", "text", "General", false, T0), -1);
    CheckInt("count after rejected adds", static_cast<long long>(store.Count()), 1);
    CheckInt("add link returns id 2",
             store.Add("https://example.com", "link", "Links", false, T0 + 10), 2);
    CheckInt("add image returns id 3",
             store.Add("[image 800x600]", "image", "Images", false, T0 + 20), 3);
    CheckInt("bad kind is NOT stored",
             store.Add("x", "video", "General", false, T0), -1);
    Check("list newest first", Ids(store.List()) == std::vector<int64_t>{3, 2, 1}, true);
    Check("pin id 1", store.Pin(1, true), true);
    Check("pinned item lists first", Ids(store.List()) == std::vector<int64_t>{1, 3, 2}, true);
    Check("pin unknown id", store.Pin(99, true), false);
    Check("search 'hello' finds id 1",
          Ids(store.Search("hello")) == std::vector<int64_t>{1}, true);
    Check("search is case-insensitive",
          Ids(store.Search("HELLO")) == std::vector<int64_t>{1}, true);
    Check("search category 'links'",
          Ids(store.Search("links")) == std::vector<int64_t>{2}, true);
    CheckInt("search empty query returns all",
             static_cast<long long>(store.Search("").size()), 3);
    Check("filter kind=link",
          Ids(store.Filter("link", true, false, false, "", false)) == std::vector<int64_t>{2}, true);
    Check("filter pinned=true",
          Ids(store.Filter("", false, true, true, "", false)) == std::vector<int64_t>{1}, true);
    Check("filter category=Images",
          Ids(store.Filter("", false, false, false, "Images", true)) == std::vector<int64_t>{3}, true);
    Check("delete id 2", store.Delete(2), true);
    Check("delete unknown id", store.Delete(99), false);
    CheckInt("count after delete", static_cast<long long>(store.Count()), 2);

    store.Add("old note", "text", "General", false, T0 - 40 * 86400);
    store.Add("recent note", "text", "General", false, T0);
    CheckInt("purge 30 days removes 1 old unpinned", store.Purge(30, T0), 1);
    {
        auto ids = Ids(store.List());
        bool has1 = std::find(ids.begin(), ids.end(), 1) != ids.end();
        Check("pinned old item survives purge", has1, true);
    }
    for (int n = 0; n < 5; ++n)
        store.Add("filler " + std::to_string(n), "text", "General", false, T0 + 100 + n);
    CheckInt("enforce_max 3 removes 5 (8 items -> 3)", store.EnforceMax(3), 5);
    {
        auto ids = Ids(store.List());
        bool has1 = std::find(ids.begin(), ids.end(), 1) != ids.end();
        Check("pinned id 1 survives enforce_max", has1, true);
    }
    CheckInt("count after enforce_max", static_cast<long long>(store.Count()), 3);

    // Persistence round-trip (JSON file, same format as Python/C#).
    const std::string tmpPath = "/tmp/keyflow_clipboard_test.json";
    std::remove(tmpPath.c_str());
    ClipboardManager fileStore(std::wstring(tmpPath.begin(), tmpPath.end()));
    fileStore.Add("persist one", "text", "General", false, T0);
    fileStore.Add("persist two", "link", "Links", false, T0 + 5);
    fileStore.Pin(1, true);
    ClipboardManager reloaded(std::wstring(tmpPath.begin(), tmpPath.end()));
    CheckInt("reload keeps count", static_cast<long long>(reloaded.Count()), 2);
    Check("reload keeps pinned flag",
          Ids(reloaded.Filter("", false, true, true, "", false)) == std::vector<int64_t>{1}, true);
    CheckInt("reload keeps next id growing",
             reloaded.Add("after reload", "text", "General", false, T0 + 999), 3);
    std::remove(tmpPath.c_str());

    std::printf("\n%d/%d checks passed\n", checks - failures, checks);
    if (failures) {
        std::printf("SOME FAILED (%d)\n", failures);
        return 1;
    }
    std::printf("ALL PASS\n");
    return 0;
}
