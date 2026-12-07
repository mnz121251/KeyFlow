// ClipboardManager.h — clipboard history core (portable C++17).
//
// Portable: no Windows headers, no COM, no SQLite dependency in v1.
// Mirrors src/common/clipboard/clipboard.py exactly — same item
// fields, same rules, same JSON persistence format — so the two
// cannot drift apart silently. Any change to the rules must be made
// in both files and re-verified with `python3 clipboard.py` plus
// the C++ driver in tests/cpp_clipboard_check.cpp.
//
// Rules (also in clipboard.py and schema.sql):
//   * Add() returns the new id, or -1 when the item must NOT be
//     stored: sensitive content (passwords etc.) or empty text for
//     text/link items. Sensitive items are never stored.
//   * List() returns pinned first, then newest first.
//   * Search() is a case-insensitive substring over text+category.
//   * Purge(retentionDays, now) deletes UNPINNED items older than
//     the window; EnforceMax(maxItems) deletes the oldest UNPINNED
//     items until the count fits. Pinned items are never purged or
//     evicted.
//   * Persistence is a JSON file {"items": [...]} — the same format
//     the Python twin and the C# ClipboardStore read and write.
//     The SQLite schema in src/common/clipboard/schema.sql is the
//     Phase 6 migration target for the Windows store; its semantics
//     are identical and it is validated by the Python self-check
//     against a real in-memory SQLite database.
//   * This is the STORE, not live clipboard monitoring. Watching the
//     Windows clipboard (AddClipboardFormatListener) lives in
//     ClipboardMonitor (src/tsf/ClipboardMonitor.h), wired into the
//     text service in Phase 6, Milestone 6.
//   * ClassifyKind / ShouldStore are the monitor's rules, shared by
//     the C++ store, the Python twin and the C# store: a copied URL
//     is a "link", anything else is "text"; sensitive or empty text
//     is never stored.
//   * Encryption hook (Phase 9, Milestone 6): SetEncryptor installs
//     an opaque encrypt/decrypt pair (on Windows: DPAPI via
//     DpapiCrypto). When set, Save() writes the marker
//     "KEYFLOW-ENC1\n" followed by the encrypted payload and Load()
//     decrypts it; without an encryptor the plain JSON format is
//     used, so old stores still load. The hook is testable on Linux
//     with any reversible transform.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace KeyFlow {

struct ClipboardItem {
    int64_t id = 0;
    std::string kind = "text"; // "text" | "link" | "image"
    std::string text;
    std::string category = "General";
    bool pinned = false;
    int64_t createdAt = 0; // epoch seconds
};

class ClipboardManager {
public:
    // In-memory only (used by unit tests).
    ClipboardManager();
    // Loads the JSON store from `path` when it exists; an absent or
    // corrupt file starts empty, never throws.
    explicit ClipboardManager(const std::wstring& path);

    // Store one item. Returns the new id, or -1 when not stored
    // (sensitive content, empty text/link, or unknown kind).
    int64_t Add(const std::string& text, const std::string& kind,
                const std::string& category, bool sensitive,
                int64_t createdAt);
    // Convenience overload using the current time (not used in tests,
    // where createdAt is passed explicitly for determinism).
    int64_t Add(const std::string& text, const std::string& kind = "text",
                const std::string& category = "General",
                bool sensitive = false);

    std::vector<ClipboardItem> List() const;
    std::vector<ClipboardItem> Search(const std::string& query) const;
    std::vector<ClipboardItem> Filter(const std::string& kind, bool hasKind,
                                      bool pinned, bool hasPinned,
                                      const std::string& category,
                                      bool hasCategory) const;
    bool Pin(int64_t id, bool pinned);
    bool Delete(int64_t id);
    void ClearAll();
    // Deletes unpinned items older than retentionDays before `now`
    // (epoch seconds). Returns the number deleted.
    int Purge(int retentionDays, int64_t now);
    // Deletes oldest unpinned items until Count() <= maxItems.
    // Returns the number deleted.
    int EnforceMax(size_t maxItems);
    size_t Count() const { return _items.size(); }

    bool Save() const;
    bool Load();

    // Monitor rules (shared with the Python twin and C# store).
    // ClassifyKind: "link" when the trimmed text starts with
    // http://, https:// or www. (case-insensitive), else "text".
    static std::string ClassifyKind(const std::string& text);
    // ShouldStore: false for sensitive content, for empty text/link
    // items, and for unknown kinds; true otherwise.
    static bool ShouldStore(const std::string& text, const std::string& kind,
                            bool sensitive);

    // Encryption hook (see header comment). Both functions must be
    // set together; setting an empty encryptor clears the hook.
    void SetEncryptor(std::function<std::string(const std::string&)> encrypt,
                      std::function<std::string(const std::string&)> decrypt);
    // Set the persistence path AFTER installing an encryptor (the
    // path constructor loads immediately, before any hook is set —
    // an encrypted store would load empty there). Loads the file.
    void SetPath(const std::wstring& path);
    static constexpr const char* kEncryptedMarker = "KEYFLOW-ENC1\n";

private:
    static bool IsValidKind(const std::string& kind);
    static std::string EscapeJson(const std::string& s);
    std::string BuildJson() const;

    std::vector<ClipboardItem> _items;
    int64_t _nextId = 1;
    std::wstring _path; // empty = in-memory only
    std::function<std::string(const std::string&)> _encrypt;
    std::function<std::string(const std::string&)> _decrypt;
};

} // namespace KeyFlow
