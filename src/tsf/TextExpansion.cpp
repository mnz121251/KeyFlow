// TextExpansion.cpp — portable implementation (C++17).
// Mirrors src/common/expansion/expansion.py exactly.
#include "TextExpansion.h"

#include <algorithm>
#include <cctype>
#include <cwctype>
#include <fstream>
#include <sstream>

namespace KeyFlow {
namespace {

std::wstring ToWide(const std::string& s) {
    std::wstring out;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        char32_t cp = 0;
        size_t extra = 0;
        if (c < 0x80) { cp = c; extra = 0; }
        else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
        else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
        else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
        else { ++i; continue; }
        for (size_t k = 1; k <= extra && i + k < s.size(); ++k)
            cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3F);
        i += extra + 1;
        if (cp < 0x10000 || sizeof(wchar_t) >= 4) {
            // Linux wchar_t is 32-bit: one wchar_t per code point,
            // even above the BMP (emoji). Windows wchar_t is 16-bit
            // and needs a surrogate pair there — see the else branch.
            // (Milestone 5 fix: the old code always emitted a
            // surrogate pair, so on Linux an emoji never equalled
            // the literal L"\U0001F42F" and emoji search failed.)
            out.push_back(static_cast<wchar_t>(cp));
        } else {
            cp -= 0x10000;
            out.push_back(static_cast<wchar_t>(0xD800 + (cp >> 10)));
            out.push_back(static_cast<wchar_t>(0xDC00 + (cp & 0x3FF)));
        }
    }
    return out;
}

std::string ToNarrow(const std::wstring& s) {
    std::string out;
    for (wchar_t wc : s) {
        if (wc < 0x80) out.push_back(static_cast<char>(wc));
    }
    return out;
}

std::wstring Lower(const std::wstring& s) {
    std::wstring out = s;
    for (auto& ch : out) ch = static_cast<wchar_t>(std::towlower(ch));
    return out;
}

bool ReadFileUtf8(const std::wstring& path, std::string& out) {
    std::ifstream in(ToNarrow(path));
    if (!in) return false;
    std::stringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

// Parse one JSON string starting at/after p (skips whitespace).
// Returns position past the closing quote, or npos.
size_t ParseJsonString(const std::string& json, size_t p, std::string& value) {
    while (p < json.size() && std::isspace(static_cast<unsigned char>(json[p]))) ++p;
    if (p >= json.size() || json[p] != '"') return std::string::npos;
    ++p;
    std::string raw;
    while (p < json.size() && json[p] != '"') {
        if (json[p] == '\\' && p + 1 < json.size()) { ++p; raw += json[p]; ++p; }
        else raw += json[p++];
    }
    if (p >= json.size()) return std::string::npos;
    value = raw;
    return p + 1;
}

// Extract the string value of "field" inside one JSON object
// substring. Returns false when the field is absent.
bool ExtractField(const std::string& obj, const char* field, std::string& value) {
    const std::string key = std::string("\"") + field + "\"";
    size_t p = obj.find(key);
    if (p == std::string::npos) return false;
    p = obj.find(':', p + key.size());
    if (p == std::string::npos) return false;
    return ParseJsonString(obj, p + 1, value) != std::string::npos;
}

// Extract the string array value of "field" inside one object.
bool ExtractStringArray(const std::string& obj, const char* field,
                        std::vector<std::string>& values) {
    const std::string key = std::string("\"") + field + "\"";
    size_t p = obj.find(key);
    if (p == std::string::npos) return false;
    p = obj.find('[', p + key.size());
    if (p == std::string::npos) return false;
    ++p;
    while (true) {
        while (p < obj.size() && std::isspace(static_cast<unsigned char>(obj[p]))) ++p;
        if (p >= obj.size()) return false;
        if (obj[p] == ']') return true;
        std::string v;
        p = ParseJsonString(obj, p, v);
        if (p == std::string::npos) return false;
        values.push_back(v);
        while (p < obj.size() && std::isspace(static_cast<unsigned char>(obj[p]))) ++p;
        if (p < obj.size() && obj[p] == ',') { ++p; continue; }
        if (p < obj.size() && obj[p] == ']') return true;
        return false;
    }
}

// Split the array named `name` in `json` into its top-level object
// substrings (each "{...}"). Returns false when the array is absent.
bool SplitArrayObjects(const std::string& json, const char* name,
                       std::vector<std::string>& objects) {
    const std::string key = std::string("\"") + name + "\"";
    size_t p = json.find(key);
    if (p == std::string::npos) return false;
    p = json.find('[', p + key.size());
    if (p == std::string::npos) return false;
    ++p;
    while (true) {
        while (p < json.size() && std::isspace(static_cast<unsigned char>(json[p]))) ++p;
        if (p >= json.size()) return false;
        if (json[p] == ']') return true;
        if (json[p] != '{') return false;
        int depth = 0;
        size_t start = p;
        bool inStr = false;
        for (; p < json.size(); ++p) {
            char c = json[p];
            if (inStr) {
                if (c == '\\') { ++p; continue; }
                if (c == '"') inStr = false;
            } else if (c == '"') inStr = true;
            else if (c == '{') ++depth;
            else if (c == '}') {
                if (--depth == 0) { ++p; break; }
            }
        }
        objects.push_back(json.substr(start, p - start));
        while (p < json.size() && std::isspace(static_cast<unsigned char>(json[p]))) ++p;
        if (p < json.size() && json[p] == ',') { ++p; continue; }
        if (p < json.size() && json[p] == ']') return true;
        if (p >= json.size()) return false;
    }
}

bool IsBengali(wchar_t ch) { return ch >= 0x0980 && ch <= 0x09FF; }

} // namespace

TextExpansion::TextExpansion(const std::wstring& emojiPath,
                             const std::wstring& snippetsPath) {
    LoadBuiltInTables();
    LoadEmojiFile(emojiPath);
    LoadSnippetsFile(snippetsPath);
}

TextExpansion::TextExpansion() { LoadBuiltInTables(); }

void TextExpansion::LoadBuiltInTables() {
    // Fallback only: the shipped JSON files carry the full tables
    // (24 emoji, 16 symbols, 11 Unicode entries, 8 snippets,
    // 6 phrases). These built-ins keep typing working if a file is
    // missing; LoadEmojiFile / LoadSnippetsFile replace them when
    // the files load.
    _emoji = {
        {L"\U0001F60A", L"smile", {L"happy", L"smile", L"joy"}},
        {L"\U0001F602", L"laugh", {L"laugh", L"funny", L"lol"}},
        {L"\u2764\uFE0F", L"heart", {L"love", L"heart", L"like"}},
        {L"\U0001F44D", L"thumbs up", {L"good", L"ok", L"agree", L"yes"}},
        {L"\U0001F64F", L"pray", {L"pray", L"please", L"thanks", L"dua"}},
        {L"\U0001F525", L"fire", {L"fire", L"hot", L"great"}},
        {L"\u09F3", L"taka", {L"taka", L"money", L"bangladesh", L"currency"}},
        {L"\u0964", L"dari (Bengali full stop)",
         {L"dari", L"bangla", L"full stop", L"period"}},
    };
    _unicode = {
        {L"\u0985", L"U+0985", L"Bengali letter A"},
        {L"\u0986", L"U+0986", L"Bengali letter AA"},
        {L"\u0995", L"U+0995", L"Bengali letter KA"},
        {L"\u09E6", L"U+09E6", L"Bengali digit zero"},
        {L"A", L"U+0041", L"Latin capital A"},
        {L"\u20AC", L"U+20AC", L"Euro sign"},
        {L"\u00A3", L"U+00A3", L"Pound sign"},
    };
    _snippets = {
        {L"brb", L"be right back"}, {L"omw", L"on my way"},
        {L"ty", L"thank you"}, {L"tysm", L"thank you so much"},
        {L"addr", L"Dhaka, Bangladesh"}, {L"sig", L"Md Minhaz"},
        {L"salam", L"Assalamu Alaikum"}, {L"salamr", L"Wa Alaikum Assalam"},
    };
    _phrases = {
        {L"Greeting", L"Assalamu Alaikum, how are you?"},
        {L"Greeting", L"\u0986\u09B8\u09B8\u09BE\u09B2\u09BE\u09AE\u09C1 \u0986\u09B2\u09BE\u0987\u0995\u09C1\u09AE, \u0995\u09C7\u09AE\u09A8 \u0986\u099B\u09C7\u09A8?"},
        {L"Email", L"Thank you for your email. I will reply soon."},
        {L"Email", L"Please let me know if you need anything else."},
        {L"Study", L"Could you please explain this again?"},
    };
}

void TextExpansion::LoadEmojiFile(const std::wstring& path) {
    std::string json;
    if (!ReadFileUtf8(path, json)) return;
    std::vector<std::string> objects;
    std::vector<EmojiEntry> emoji;
    if (SplitArrayObjects(json, "emoji", objects)) {
        for (auto& o : objects) {
            std::string ch, name;
            std::vector<std::string> kw;
            if (!ExtractField(o, "char", ch) || !ExtractField(o, "name", name))
                continue;
            ExtractStringArray(o, "keywords", kw);
            EmojiEntry e{ToWide(ch), ToWide(name), {}};
            for (auto& k : kw) e.keywords.push_back(ToWide(k));
            emoji.push_back(e);
        }
    }
    objects.clear();
    if (SplitArrayObjects(json, "symbols", objects)) {
        for (auto& o : objects) {
            std::string ch, name;
            std::vector<std::string> kw;
            if (!ExtractField(o, "char", ch) || !ExtractField(o, "name", name))
                continue;
            ExtractStringArray(o, "keywords", kw);
            EmojiEntry e{ToWide(ch), ToWide(name), {}};
            for (auto& k : kw) e.keywords.push_back(ToWide(k));
            emoji.push_back(e);
        }
    }
    if (!emoji.empty()) _emoji = emoji;
    objects.clear();
    std::vector<UnicodeEntry> uni;
    if (SplitArrayObjects(json, "unicode_lookup", objects)) {
        for (auto& o : objects) {
            std::string ch, cp, name;
            if (!ExtractField(o, "char", ch) || !ExtractField(o, "codepoint", cp) ||
                !ExtractField(o, "name", name))
                continue;
            uni.push_back({ToWide(ch), ToWide(cp), ToWide(name)});
        }
    }
    if (!uni.empty()) _unicode = uni;
}

void TextExpansion::LoadSnippetsFile(const std::wstring& path) {
    std::string json;
    if (!ReadFileUtf8(path, json)) return;
    std::vector<std::string> objects;
    std::vector<std::pair<std::wstring, std::wstring>> snippets;
    if (SplitArrayObjects(json, "snippets", objects)) {
        for (auto& o : objects) {
            std::string trigger, expansion;
            if (!ExtractField(o, "trigger", trigger) ||
                !ExtractField(o, "expansion", expansion))
                continue;
            snippets.push_back({Lower(ToWide(trigger)), ToWide(expansion)});
        }
    }
    if (!snippets.empty()) _snippets = snippets;
    objects.clear();
    std::vector<Phrase> phrases;
    if (SplitArrayObjects(json, "phrases", objects)) {
        for (auto& o : objects) {
            std::string category, text;
            if (!ExtractField(o, "category", category) ||
                !ExtractField(o, "text", text))
                continue;
            phrases.push_back({ToWide(category), ToWide(text)});
        }
    }
    if (!phrases.empty()) _phrases = phrases;
}

std::wstring TextExpansion::ExpandTrigger(const std::wstring& trigger) const {
    if (trigger.empty()) return L"";
    std::wstring key = Lower(trigger);
    for (auto& kv : _snippets)
        if (kv.first == key) return kv.second;
    return L"";
}

std::wstring TextExpansion::ExpandInText(const std::wstring& text) const {
    if (text.empty()) return text;
    std::wstring out;
    size_t i = 0;
    while (i < text.size()) {
        if (text[i] == L' ') { out.push_back(L' '); ++i; continue; }
        size_t j = text.find(L' ', i);
        if (j == std::wstring::npos) j = text.size();
        std::wstring word = text.substr(i, j - i);
        std::wstring expanded = ExpandTrigger(word);
        out += expanded.empty() ? word : expanded;
        i = j;
    }
    return out;
}

std::vector<std::wstring> TextExpansion::PhrasesIn(const std::wstring& category) const {
    std::vector<std::wstring> out;
    for (auto& p : _phrases)
        if (p.category == category) out.push_back(p.text);
    return out;
}

std::vector<EmojiEntry> TextExpansion::SearchEmoji(const std::wstring& query) const {
    std::wstring q = Lower(query);
    // Trim whitespace (narrow-safe: query is ASCII in practice).
    size_t first = q.find_first_not_of(L" \t");
    if (first == std::wstring::npos) return _emoji;
    q = q.substr(first, q.find_last_not_of(L" \t") - first + 1);
    if (q.empty()) return _emoji;
    std::vector<EmojiEntry> out;
    for (auto& e : _emoji) {
        if (Lower(e.name).find(q) != std::wstring::npos) { out.push_back(e); continue; }
        for (auto& k : e.keywords)
            if (Lower(k).find(q) != std::wstring::npos) { out.push_back(e); break; }
    }
    return out;
}

std::wstring TextExpansion::LookupUnicode(const std::wstring& query) const {
    if (query.empty()) return L"";
    std::wstring q = query;
    // Trim.
    size_t first = q.find_first_not_of(L" \t");
    if (first == std::wstring::npos) return L"";
    q = q.substr(first, q.find_last_not_of(L" \t") - first + 1);
    std::wstring upper = q;
    for (auto& ch : upper) ch = static_cast<wchar_t>(std::towupper(ch));
    std::wstring bare = upper;
    if (bare.rfind(L"U+", 0) == 0) bare = bare.substr(2);
    if (bare.rfind(L"0X", 0) == 0) bare = bare.substr(2);
    for (auto& e : _unicode) {
        std::wstring cp = e.codepoint;
        for (auto& ch : cp) ch = static_cast<wchar_t>(std::towupper(ch));
        std::wstring cpBare = cp;
        if (cpBare.rfind(L"U+", 0) == 0) cpBare = cpBare.substr(2);
        if (cp == upper || cpBare == bare) return e.ch;
    }
    std::wstring ql = Lower(query);
    for (auto& e : _unicode)
        if (Lower(e.name).find(ql) != std::wstring::npos) return e.ch;
    return L"";
}

std::wstring TextExpansion::SmartPunctuation(const std::wstring& text, bool bengali) {
    if (text.empty()) return text;
    if (bengali) {
        std::wstring out;
        for (size_t i = 0; i < text.size(); ++i) {
            if (text[i] == L'.' && i > 0 && IsBengali(text[i - 1]))
                out.push_back(L'\u0964'); // dari
            else
                out.push_back(text[i]);
        }
        return out;
    }
    std::wstring out;
    bool opening = true;
    for (size_t i = 0; i < text.size();) {
        if (text.compare(i, 3, L"...") == 0) { out.push_back(L'\u2026'); i += 3; continue; }
        if (text.compare(i, 2, L"--") == 0) { out.push_back(L'\u2014'); i += 2; continue; }
        wchar_t ch = text[i];
        if (ch == L'"') {
            out.push_back(opening ? L'\u201C' : L'\u201D');
            opening = !opening;
        } else if (ch == L'\'') {
            bool prevAlpha = i > 0 && std::iswalpha(text[i - 1]);
            bool nextAlpha = i + 1 < text.size() && std::iswalpha(text[i + 1]);
            out.push_back((prevAlpha && nextAlpha) ? L'\u2019' : L'\'');
        } else {
            out.push_back(ch);
        }
        ++i;
    }
    return out;
}

} // namespace KeyFlow
