// ClipboardManager.cpp — portable implementation (C++17).
//
// Mirrors src/common/clipboard/clipboard.py exactly. JSON persistence
// uses a focused reader/writer for the one format this store writes
// ({"items": [{...}]}) — NOT a general JSON parser, and must not be
// used for untrusted input. A file that fails to load starts empty.
#include "ClipboardManager.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <fstream>
#include <sstream>
#include <cstring>
#include <functional>
#include <utility>

namespace KeyFlow {
namespace {

std::string ToNarrow(const std::wstring& s) {
    std::string out;
    for (wchar_t wc : s) {
        if (wc < 0x80) out.push_back(static_cast<char>(wc));
    }
    return out;
}

std::string LowerAscii(const std::string& s) {
    std::string out = s;
    for (auto& ch : out)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return out;
}

bool ContainsCaseInsensitive(const std::string& haystack,
                             const std::string& needle) {
    if (needle.empty()) return true;
    return LowerAscii(haystack).find(LowerAscii(needle)) != std::string::npos;
}

// --- minimal JSON helpers for the store format only ---
size_t SkipWs(const std::string& json, size_t p) {
    while (p < json.size() &&
           std::isspace(static_cast<unsigned char>(json[p]))) ++p;
    return p;
}

size_t ParseJsonString(const std::string& json, size_t p, std::string& value) {
    p = SkipWs(json, p);
    if (p >= json.size() || json[p] != '"') return std::string::npos;
    ++p;
    std::string raw;
    while (p < json.size() && json[p] != '"') {
        if (json[p] == '\\' && p + 1 < json.size()) {
            ++p;
            switch (json[p]) {
            case 'n': raw += '\n'; break;
            case 't': raw += '\t'; break;
            case 'r': raw += '\r'; break;
            case 'u': // \uXXXX — only BMP escapes we wrote (see EscapeJson)
                raw += '?';
                p += 4;
                break;
            default: raw += json[p]; break;
            }
            ++p;
        } else {
            raw += json[p++];
        }
    }
    if (p >= json.size()) return std::string::npos;
    value = raw;
    return p + 1;
}

bool ParseJsonInt(const std::string& json, size_t& p, int64_t& value) {
    p = SkipWs(json, p);
    if (p >= json.size()) return false;
    bool negative = false;
    if (json[p] == '-') { negative = true; ++p; }
    if (p >= json.size() ||
        !std::isdigit(static_cast<unsigned char>(json[p]))) return false;
    int64_t v = 0;
    while (p < json.size() &&
           std::isdigit(static_cast<unsigned char>(json[p]))) {
        v = v * 10 + (json[p] - '0');
        ++p;
    }
    value = negative ? -v : v;
    return true;
}

// Parse one {"id":..,"kind":"..","text":"..","category":"..",
// "pinned":true/false,"created_at":..} object. Field order is the
// order Save() writes them; unknown fields are skipped.
bool ParseItem(const std::string& json, size_t& p, ClipboardItem& item) {
    p = SkipWs(json, p);
    if (p >= json.size() || json[p] != '{') return false;
    ++p;
    while (true) {
        p = SkipWs(json, p);
        if (p >= json.size()) return false;
        if (json[p] == '}') { ++p; return true; }
        std::string key;
        p = ParseJsonString(json, p, key);
        if (p == std::string::npos) return false;
        p = SkipWs(json, p);
        if (p >= json.size() || json[p] != ':') return false;
        ++p;
        if (key == "id" || key == "created_at") {
            int64_t v = 0;
            if (!ParseJsonInt(json, p, v)) return false;
            if (key == "id") item.id = v; else item.createdAt = v;
        } else if (key == "kind" || key == "text" || key == "category") {
            std::string v;
            p = ParseJsonString(json, p, v);
            if (p == std::string::npos) return false;
            if (key == "kind") item.kind = v;
            else if (key == "text") item.text = v;
            else item.category = v;
        } else if (key == "pinned") {
            p = SkipWs(json, p);
            if (json.compare(p, 4, "true") == 0) { item.pinned = true; p += 4; }
            else if (json.compare(p, 5, "false") == 0) { item.pinned = false; p += 5; }
            else return false;
        } else {
            // Unknown field: skip a string or a number.
            p = SkipWs(json, p);
            if (p < json.size() && json[p] == '"') {
                std::string ignored;
                p = ParseJsonString(json, p, ignored);
                if (p == std::string::npos) return false;
            } else {
                int64_t ignored = 0;
                if (!ParseJsonInt(json, p, ignored)) return false;
            }
        }
        p = SkipWs(json, p);
        if (p < json.size() && json[p] == ',') { ++p; continue; }
        if (p < json.size() && json[p] == '}') { ++p; return true; }
        return false;
    }
}

} // namespace

ClipboardManager::ClipboardManager() = default;

ClipboardManager::ClipboardManager(const std::wstring& path) : _path(path) {
    Load();
}

bool ClipboardManager::IsValidKind(const std::string& kind) {
    return kind == "text" || kind == "link" || kind == "image";
}

std::string ClipboardManager::ClassifyKind(const std::string& text) {
    std::string t = text;
    size_t first = t.find_first_not_of(" \t\r\n");
    if (first != std::string::npos) t = t.substr(first);
    std::string lower = LowerAscii(t);
    if (lower.rfind("http://", 0) == 0 || lower.rfind("https://", 0) == 0 ||
        lower.rfind("www.", 0) == 0)
        return "link";
    return "text";
}

bool ClipboardManager::ShouldStore(const std::string& text,
                                   const std::string& kind, bool sensitive) {
    if (sensitive) return false;
    if (!IsValidKind(kind)) return false;
    if (kind == "text" || kind == "link") {
        if (text.find_first_not_of(" \t\r\n") == std::string::npos)
            return false; // empty text/link: noise
    }
    return true;
}

void ClipboardManager::SetPath(const std::wstring& path) {
    _path = path;
    Load();
}

void ClipboardManager::SetEncryptor(
    std::function<std::string(const std::string&)> encrypt,
    std::function<std::string(const std::string&)> decrypt) {
    _encrypt = std::move(encrypt);
    _decrypt = std::move(decrypt);
}

int64_t ClipboardManager::Add(const std::string& text, const std::string& kind,
                              const std::string& category, bool sensitive,
                              int64_t createdAt) {
    if (!IsValidKind(kind)) return -1;
    if (sensitive) return -1; // never store passwords / sensitive content
    std::string trimmed = text;
    size_t first = trimmed.find_first_not_of(" \t\r\n");
    if ((kind == "text" || kind == "link") &&
        (first == std::string::npos)) return -1; // empty text/link: noise
    ClipboardItem item;
    item.id = _nextId++;
    item.kind = kind;
    item.text = text;
    item.category = category.empty() ? "General" : category;
    item.pinned = false;
    item.createdAt = createdAt;
    _items.push_back(item);
    Save();
    return item.id;
}

int64_t ClipboardManager::Add(const std::string& text, const std::string& kind,
                              const std::string& category, bool sensitive) {
    int64_t now = static_cast<int64_t>(
        std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count());
    return Add(text, kind, category, sensitive, now);
}

std::vector<ClipboardItem> ClipboardManager::List() const {
    std::vector<ClipboardItem> out = _items;
    std::sort(out.begin(), out.end(), [](const ClipboardItem& a, const ClipboardItem& b) {
        if (a.pinned != b.pinned) return a.pinned > b.pinned; // pinned first
        if (a.createdAt != b.createdAt) return a.createdAt > b.createdAt;
        return a.id > b.id;
    });
    return out;
}

std::vector<ClipboardItem> ClipboardManager::Search(const std::string& query) const {
    std::vector<ClipboardItem> out;
    for (const auto& item : List()) {
        if (ContainsCaseInsensitive(item.text, query) ||
            ContainsCaseInsensitive(item.category, query))
            out.push_back(item);
    }
    return out;
}

std::vector<ClipboardItem> ClipboardManager::Filter(
    const std::string& kind, bool hasKind, bool pinned, bool hasPinned,
    const std::string& category, bool hasCategory) const {
    std::vector<ClipboardItem> out;
    for (const auto& item : List()) {
        if (hasKind && item.kind != kind) continue;
        if (hasPinned && item.pinned != pinned) continue;
        if (hasCategory && item.category != category) continue;
        out.push_back(item);
    }
    return out;
}

bool ClipboardManager::Pin(int64_t id, bool pinned) {
    for (auto& item : _items) {
        if (item.id == id) {
            item.pinned = pinned;
            Save();
            return true;
        }
    }
    return false;
}

bool ClipboardManager::Delete(int64_t id) {
    size_t before = _items.size();
    _items.erase(std::remove_if(_items.begin(), _items.end(),
                                [&](const ClipboardItem& i) { return i.id == id; }),
                 _items.end());
    if (_items.size() != before) { Save(); return true; }
    return false;
}

void ClipboardManager::ClearAll() {
    _items.clear();
    Save();
}

int ClipboardManager::Purge(int retentionDays, int64_t now) {
    int64_t cutoff = now - static_cast<int64_t>(retentionDays) * 86400;
    size_t before = _items.size();
    _items.erase(std::remove_if(_items.begin(), _items.end(),
                                [&](const ClipboardItem& i) {
                                    return !i.pinned && i.createdAt < cutoff;
                                }),
                 _items.end());
    int removed = static_cast<int>(before - _items.size());
    if (removed > 0) Save();
    return removed;
}

int ClipboardManager::EnforceMax(size_t maxItems) {
    int removed = 0;
    while (_items.size() > maxItems) {
        auto oldest = _items.end();
        for (auto it = _items.begin(); it != _items.end(); ++it) {
            if (it->pinned) continue;
            if (oldest == _items.end() ||
                it->createdAt < oldest->createdAt ||
                (it->createdAt == oldest->createdAt && it->id < oldest->id))
                oldest = it;
        }
        if (oldest == _items.end()) break; // everything left is pinned
        _items.erase(oldest);
        ++removed;
    }
    if (removed > 0) Save();
    return removed;
}

std::string ClipboardManager::EscapeJson(const std::string& s) {
    std::string out;
    for (unsigned char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\t': out += "\\t"; break;
        case '\r': out += "\\r"; break;
        default:
            if (c < 0x20) { out += "?"; break; }
            out += static_cast<char>(c);
            break;
        }
    }
    return out;
}

std::string ClipboardManager::BuildJson() const {
    std::ostringstream out;
    out << "{\n  \"items\": [";
    std::vector<ClipboardItem> sorted = _items;
    std::sort(sorted.begin(), sorted.end(),
              [](const ClipboardItem& a, const ClipboardItem& b) { return a.id < b.id; });
    bool first = true;
    for (const auto& item : sorted) {
        if (!first) out << ",";
        first = false;
        out << "\n    {\"id\": " << item.id
            << ", \"kind\": \"" << EscapeJson(item.kind)
            << "\", \"text\": \"" << EscapeJson(item.text)
            << "\", \"category\": \"" << EscapeJson(item.category)
            << "\", \"pinned\": " << (item.pinned ? "true" : "false")
            << ", \"created_at\": " << item.createdAt << "}";
    }
    out << (sorted.empty() ? "]\n}\n" : "\n  ]\n}\n");
    return out.str();
}

bool ClipboardManager::Save() const {
    if (_path.empty()) return true; // in-memory only
    std::ofstream out(ToNarrow(_path));
    if (!out) return false;
    if (_encrypt) {
        // Encrypted store (Phase 9, Milestone 6): marker + opaque
        // payload. A reader without the decryptor must not mistake
        // it for plain JSON — the marker makes that impossible.
        out << kEncryptedMarker << _encrypt(BuildJson());
    } else {
        out << BuildJson();
    }
    return static_cast<bool>(out);
}

bool ClipboardManager::Load() {
    if (_path.empty()) return true;
    std::ifstream in(ToNarrow(_path));
    if (!in) return true; // absent file: start empty
    std::stringstream ss;
    ss << in.rdbuf();
    std::string json = ss.str();
    if (json.rfind(kEncryptedMarker, 0) == 0) {
        // Encrypted store: without a decryptor there is nothing safe
        // to do — keep the current (empty) items, never guess.
        if (!_decrypt) return false;
        json = _decrypt(json.substr(std::strlen(kEncryptedMarker)));
    }
    size_t p = json.find("\"items\"");
    if (p == std::string::npos) return false;
    p = json.find('[', p);
    if (p == std::string::npos) return false;
    ++p;
    std::vector<ClipboardItem> items;
    int64_t maxId = 0;
    while (true) {
        p = SkipWs(json, p);
        if (p >= json.size()) return false;
        if (json[p] == ']') break;
        ClipboardItem item;
        if (!ParseItem(json, p, item)) return false;
        // Keep any item with a valid id — image items may legitimately
        // carry empty text (their label lives in the category). The
        // Python twin has the same rule; do not re-impose a text
        // check here or the two stores would diverge on reload.
        if (item.id > 0) {
            items.push_back(item);
            if (item.id > maxId) maxId = item.id;
        }
        p = SkipWs(json, p);
        if (p < json.size() && json[p] == ',') { ++p; continue; }
        if (p < json.size() && json[p] == ']') break;
        return false;
    }
    _items = items;
    _nextId = maxId + 1;
    return true;
}

} // namespace KeyFlow
