// TextExpansion.h — text expansion, smart punctuation, emoji /
// symbol and Unicode picker (portable C++17).
//
// Portable: no Windows headers, no COM, no network. Mirrors
// src/common/expansion/expansion.py exactly — same trigger rules,
// same smart-punctuation rules, same search behaviour — so the two
// cannot drift apart silently. Verified with
// tests/cpp_expansion_check.cpp. Data files:
//   src/common/expansion/emoji.json    (emoji + symbols + Unicode)
//   src/common/expansion/snippets.json (default snippets + phrases)
// The C++ reader is a small object scanner for those two files
// (objects with string fields and string arrays only — NOT a
// general JSON parser, and must not be used for untrusted input).
// A file that cannot be loaded leaves the built-in tables in place.
#pragma once

#include <string>
#include <vector>

namespace KeyFlow {

struct EmojiEntry {
    std::wstring ch;      // the character itself, e.g. L"😊" (surrogate pair)
    std::wstring name;    // e.g. L"smile"
    std::vector<std::wstring> keywords;
};

struct Phrase {
    std::wstring category;
    std::wstring text;
};

struct UnicodeEntry {
    std::wstring ch;
    std::wstring codepoint; // e.g. L"U+0985"
    std::wstring name;
};

class TextExpansion {
public:
    TextExpansion(const std::wstring& emojiPath,
                  const std::wstring& snippetsPath);
    TextExpansion(); // built-in tables only (used by unit tests)

    // Whole-word trigger -> expansion, or empty when unknown.
    // Case-insensitive ("BRB" expands too).
    std::wstring ExpandTrigger(const std::wstring& trigger) const;
    // Replace whole-word triggers in a space-separated line.
    // Partial words are never expanded ("abbreviation" is safe).
    std::wstring ExpandInText(const std::wstring& text) const;
    std::vector<std::wstring> PhrasesIn(const std::wstring& category) const;

    // Emoji + symbol search: case-insensitive substring over the
    // entry name + keywords. Empty query returns the whole list.
    std::vector<EmojiEntry> SearchEmoji(const std::wstring& query) const;
    // Unicode lookup by codepoint ("U+0985", "0985", "0x985") or
    // by name substring. Returns "" when nothing matches.
    std::wstring LookupUnicode(const std::wstring& query) const;

    // Smart punctuation. English: straight quotes -> curly,
    // apostrophe between letters -> ’, -- -> em dash, ... -> ….
    // Bengali: '.' after Bengali text -> dari '।'.
    // Never call this on a sensitive field — the caller checks first.
    static std::wstring SmartPunctuation(const std::wstring& text, bool bengali);

    const std::vector<EmojiEntry>& Emoji() const { return _emoji; }
    const std::vector<std::pair<std::wstring, std::wstring>>& Snippets() const {
        return _snippets;
    }

private:
    void LoadBuiltInTables();
    void LoadEmojiFile(const std::wstring& path);
    void LoadSnippetsFile(const std::wstring& path);

    std::vector<EmojiEntry> _emoji; // emoji + symbols, in file order
    std::vector<UnicodeEntry> _unicode;
    // (trigger, expansion), triggers stored lowercased.
    std::vector<std::pair<std::wstring, std::wstring>> _snippets;
    std::vector<Phrase> _phrases;
};

} // namespace KeyFlow
