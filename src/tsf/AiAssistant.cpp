// AiAssistant.cpp — portable implementation (C++17).
//
// Mirrors src/common/ai/ai_assistant.py exactly. Same offline
// transforms, same built-in dictionaries, same external-request
// gate. No network code anywhere in this file.
#include "AiAssistant.h"

#include <algorithm>
#include <cctype>
#include <cwctype> // std::towlower / std::towupper
#include <stdexcept>

namespace KeyFlow {
namespace {

std::wstring Lower(const std::wstring& s) {
    std::wstring out = s;
    for (auto& ch : out) ch = static_cast<wchar_t>(std::towlower(ch));
    return out;
}

std::wstring Trim(const std::wstring& s) {
    size_t first = s.find_first_not_of(L" \t\r\n");
    if (first == std::wstring::npos) return L"";
    size_t last = s.find_last_not_of(L" \t\r\n");
    return s.substr(first, last - first + 1);
}

bool IsAlpha(wchar_t c) {
    return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z');
}

std::wstring CapitalizeFirst(const std::wstring& s) {
    if (s.empty()) return s;
    std::wstring out = s;
    if (IsAlpha(out[0])) out[0] = static_cast<wchar_t>(std::towupper(out[0]));
    return out;
}

// Case-insensitive phrase search on ASCII text (all contraction
// phrases are ASCII). Returns npos when not found.
size_t FindPhraseCi(const std::wstring& text, const std::wstring& phrase, size_t from) {
    std::wstring lowerText = Lower(text);
    std::wstring lowerPhrase = Lower(phrase);
    return lowerText.find(lowerPhrase, from);
}

const std::vector<std::pair<std::wstring, std::wstring>>& Contractions() {
    static const std::vector<std::pair<std::wstring, std::wstring>> k = {
        {L"don't", L"do not"}, {L"can't", L"cannot"}, {L"won't", L"will not"},
        {L"i'm", L"I am"}, {L"it's", L"it is"}, {L"you're", L"you are"},
        {L"we're", L"we are"}, {L"that's", L"that is"}, {L"isn't", L"is not"},
        {L"aren't", L"are not"}, {L"didn't", L"did not"},
    };
    return k;
}

const std::vector<std::pair<std::wstring, std::wstring>>& Expansions() {
    static const std::vector<std::pair<std::wstring, std::wstring>> k = {
        {L"do not", L"don't"}, {L"cannot", L"can't"}, {L"will not", L"won't"},
        {L"I am", L"I'm"}, {L"it is", L"it's"}, {L"you are", L"you're"},
        {L"we are", L"we're"}, {L"that is", L"that's"}, {L"is not", L"isn't"},
        {L"are not", L"aren't"}, {L"did not", L"didn't"},
    };
    return k;
}

const std::vector<std::pair<std::wstring, std::wstring>>& Academic() {
    static const std::vector<std::pair<std::wstring, std::wstring>> k = {
        {L"good", L"beneficial"}, {L"bad", L"detrimental"}, {L"big", L"substantial"},
        {L"help", L"facilitate"}, {L"show", L"demonstrate"}, {L"get", L"obtain"},
        {L"use", L"utilise"}, {L"make", L"produce"}, {L"hard", L"challenging"},
    };
    return k;
}

const std::vector<std::wstring>& Fillers() {
    static const std::vector<std::wstring> k = {
        L"very", L"really", L"just", L"actually", L"basically",
        L"literally", L"quite", L"simply",
    };
    return k;
}

const std::vector<std::pair<std::wstring, std::wstring>>& BnToEn() {
    static const std::vector<std::pair<std::wstring, std::wstring>> k = {
        {L"ami", L"I"}, {L"tumi", L"you"}, {L"se", L"he"}, {L"eta", L"this"},
        {L"ota", L"that"}, {L"bhalo", L"good"}, {L"kemon", L"how"},
        {L"acho", L"are"}, {L"dhaka", L"Dhaka"}, {L"bangla", L"Bengali"},
        {L"shomoy", L"time"}, {L"din", L"day"}, {L"rat", L"night"},
        {L"khabar", L"food"}, {L"pani", L"water"}, {L"boi", L"book"},
        {L"bari", L"home"}, {L"kaj", L"work"}, {L"shokal", L"morning"},
        {L"aj", L"today"}, {L"kal", L"tomorrow"}, {L"bhalobasha", L"love"},
        {L"mon", L"mind"}, {L"shobai", L"everyone"}, {L"dhonnobad", L"thank you"},
    };
    return k;
}

const std::vector<std::pair<std::wstring, std::wstring>>& EnToBn() {
    static const std::vector<std::pair<std::wstring, std::wstring>> k = {
        {L"i", L"আমি"}, {L"you", L"তুমি"}, {L"he", L"সে"}, {L"this", L"এটা"},
        {L"that", L"ওটা"}, {L"good", L"ভালো"}, {L"how", L"কেমন"},
        {L"are", L"আছো"}, {L"dhaka", L"ঢাকা"}, {L"bengali", L"বাংলা"},
        {L"time", L"সময়"}, {L"day", L"দিন"}, {L"night", L"রাত"},
        {L"food", L"খাবার"}, {L"water", L"পানি"}, {L"book", L"বই"},
        {L"home", L"বাড়ি"}, {L"work", L"কাজ"}, {L"morning", L"সকাল"},
        {L"today", L"আজ"}, {L"tomorrow", L"কাল"}, {L"love", L"ভালোবাসা"},
        {L"mind", L"মন"}, {L"everyone", L"সবাই"}, {L"thank", L"ধন্যবাদ"},
    };
    return k;
}

const std::wstring* FindIn(const std::vector<std::pair<std::wstring, std::wstring>>& table,
                           const std::wstring& key) {
    for (auto& kv : table) {
        if (kv.first == key) return &kv.second;
    }
    return nullptr;
}

std::wstring EndpointFor(const std::wstring& provider) {
    if (provider == L"OpenAI") return L"https://api.openai.com/v1/chat/completions";
    if (provider == L"Gemini")
        return L"https://generativelanguage.googleapis.com/v1beta/models/gemini-2.0-flash:generateContent";
    if (provider == L"Claude") return L"https://api.anthropic.com/v1/messages";
    return L"";
}

} // namespace

AiAssistant::AiAssistant(const std::wstring& provider, bool apiKeySet)
    : _provider(provider), _apiKeySet(apiKeySet) {
    if (provider != L"None" && provider != L"OpenAI" && provider != L"Gemini" &&
        provider != L"Claude")
        throw std::invalid_argument("unknown provider");
}

std::wstring AiAssistant::CapitalizeSentences(const std::wstring& text) {
    std::wstring out = text;
    bool cap = true;
    for (size_t i = 0; i < out.size(); ++i) {
        if (cap && IsAlpha(out[i])) {
            out[i] = static_cast<wchar_t>(std::towupper(out[i]));
            cap = false;
        }
        if (out[i] == L'.' || out[i] == L'!' || out[i] == L'?') cap = true;
    }
    return out;
}

std::wstring AiAssistant::ReplaceWords(
    const std::wstring& text,
    const std::vector<std::pair<std::wstring, std::wstring>>& mapping) {
    std::wstring out = text;
    // Multi-word keys first ("do not" -> "don't"), longest first —
    // the single-word pass below can only match one word at a time.
    std::vector<std::pair<std::wstring, std::wstring>> phrases;
    std::vector<std::pair<std::wstring, std::wstring>> singles;
    for (auto& kv : mapping) {
        if (kv.first.find(L' ') != std::wstring::npos) phrases.push_back(kv);
        else singles.push_back(kv);
    }
    std::sort(phrases.begin(), phrases.end(),
              [](const std::pair<std::wstring, std::wstring>& a,
                 const std::pair<std::wstring, std::wstring>& b) {
                  return a.first.size() > b.first.size();
              });
    for (auto& kv : phrases) {
        size_t pos = 0;
        while ((pos = FindPhraseCi(out, kv.first, pos)) != std::wstring::npos) {
            std::wstring repl = kv.second;
            // Capitalise the replacement ONLY when the matched text
            // itself started with a capital — IsAlpha alone would
            // capitalise every replacement (found by the driver:
            // "don't" became "Do not").
            if (out[pos] >= L'A' && out[pos] <= L'Z') repl = CapitalizeFirst(repl);
            out.replace(pos, kv.first.size(), repl);
            pos += repl.size();
        }
    }
    // Single words, preserving a leading capital.
    std::wstring result;
    size_t i = 0;
    while (i < out.size()) {
        if (IsAlpha(out[i]) || out[i] == L'\'') {
            size_t start = i;
            while (i < out.size() && (IsAlpha(out[i]) || out[i] == L'\'')) ++i;
            std::wstring word = out.substr(start, i - start);
            const std::wstring* repl = FindIn(singles, Lower(word));
            if (repl) {
                std::wstring r = *repl;
                if (word[0] >= L'A' && word[0] <= L'Z') r = CapitalizeFirst(r);
                result += r;
            } else {
                result += word;
            }
        } else {
            result += out[i++];
        }
    }
    return result;
}

AiResult AiAssistant::GrammarFix(const std::wstring& text, const std::wstring& lang) const {
    AiResult r;
    r.mode = L"offline";
    r.disclosure = L"Fixed locally. Nothing was sent anywhere.";
    r.requiresApproval = false;
    r.provider = _provider;
    std::wstring input = Trim(text);
    if (input.empty()) { r.output = L""; return r; }
    if (lang == L"bn") {
        // Roman Bengali input is transliterated; Bengali script is
        // returned unchanged (no ASCII letters to transliterate).
        bool hasRoman = false;
        for (wchar_t c : input) if (IsAlpha(c)) { hasRoman = true; break; }
        r.output = hasRoman ? _phonetic.Transliterate(input) : input;
        return r;
    }
    // English: correction table per word (via PhoneticEngine, which
    // owns the table), standalone "i" -> "I", double spaces
    // collapsed, first letter capitalised, terminal period added.
    std::wstring out;
    size_t i = 0;
    while (i < input.size()) {
        if (IsAlpha(input[i])) {
            size_t start = i;
            while (i < input.size() && IsAlpha(input[i])) ++i;
            std::wstring word = input.substr(start, i - start);
            std::wstring fixed = _phonetic.CorrectEnglish(word);
            if (Lower(word) == L"i") fixed = L"I";
            out += fixed;
        } else {
            out += input[i++];
        }
    }
    // Collapse runs of spaces.
    std::wstring collapsed;
    bool lastSpace = false;
    for (wchar_t c : out) {
        if (c == L' ' || c == L'\t') {
            if (!lastSpace) collapsed += L' ';
            lastSpace = true;
        } else {
            collapsed += c;
            lastSpace = false;
        }
    }
    out = CapitalizeSentences(Trim(collapsed));
    if (!out.empty() && out.back() != L'.' && out.back() != L'!' && out.back() != L'?')
        out += L".";
    r.output = out;
    return r;
}

AiResult AiAssistant::Rewrite(const std::wstring& text, const std::wstring& tone) const {
    if (tone != L"Formal" && tone != L"Casual" && tone != L"Academic" && tone != L"Concise")
        throw std::invalid_argument("unknown tone");
    AiResult r;
    r.mode = L"offline";
    r.disclosure = L"Rewritten locally. Nothing was sent anywhere.";
    r.requiresApproval = false;
    r.provider = _provider;
    std::wstring input = Trim(text);
    if (tone == L"Formal") {
        r.output = CapitalizeSentences(ReplaceWords(input, Contractions()));
    } else if (tone == L"Casual") {
        r.output = ReplaceWords(input, Expansions());
    } else if (tone == L"Academic") {
        std::wstring out = ReplaceWords(input, Contractions());
        r.output = CapitalizeSentences(ReplaceWords(out, Academic()));
    } else { // Concise: drop filler words, collapse spaces
        std::wstring out;
        size_t i = 0;
        while (i < input.size()) {
            if (IsAlpha(input[i])) {
                size_t start = i;
                while (i < input.size() && IsAlpha(input[i])) ++i;
                std::wstring word = input.substr(start, i - start);
                bool filler = false;
                for (auto& f : Fillers()) {
                    if (Lower(word) == f) { filler = true; break; }
                }
                if (!filler) out += word;
            } else {
                out += input[i++];
            }
        }
        std::wstring collapsed;
        bool lastSpace = false;
        for (wchar_t c : out) {
            if (c == L' ' || c == L'\t') {
                if (!lastSpace) collapsed += L' ';
                lastSpace = true;
            } else {
                collapsed += c;
                lastSpace = false;
            }
        }
        r.output = Trim(collapsed);
    }
    return r;
}

AiResult AiAssistant::Summarise(const std::wstring& text) const {
    AiResult r;
    r.mode = L"offline";
    r.disclosure = L"Summarised locally. Nothing was sent anywhere.";
    r.requiresApproval = false;
    r.provider = _provider;
    std::wstring input = Trim(text);
    size_t end = input.find_first_of(L".!?");
    std::wstring first = (end == std::wstring::npos) ? input : input.substr(0, end + 1);
    if (first.size() > 200) first = Trim(first.substr(0, 197)) + L"...";
    r.output = first;
    return r;
}

AiResult AiAssistant::Expand(const std::wstring& text) const {
    AiResult r;
    r.mode = L"offline";
    r.disclosure = L"Expanded locally by restating each sentence. "
                   L"This is an offline fallback, not a language model.";
    r.requiresApproval = false;
    r.provider = _provider;
    std::wstring input = Trim(text);
    // Split into sentences on . ! ? followed by whitespace.
    std::vector<std::wstring> sentences;
    size_t start = 0;
    for (size_t i = 0; i < input.size(); ++i) {
        if ((input[i] == L'.' || input[i] == L'!' || input[i] == L'?') &&
            (i + 1 >= input.size() || input[i + 1] == L' ')) {
            sentences.push_back(Trim(input.substr(start, i - start + 1)));
            start = i + 1;
        }
    }
    if (start < input.size()) {
        std::wstring tail = Trim(input.substr(start));
        if (!tail.empty()) sentences.push_back(tail);
    }
    std::wstring out;
    for (size_t k = 0; k < sentences.size(); ++k) {
        std::wstring s = sentences[k];
        std::wstring core = Trim(s);
        while (!core.empty() && (core.back() == L'.' || core.back() == L'!' || core.back() == L'?'))
            core.pop_back();
        std::wstring restated = core;
        if (!restated.empty() && IsAlpha(restated[0]))
            restated[0] = static_cast<wchar_t>(std::towlower(restated[0]));
        if (k > 0) out += L" ";
        out += s + L" — that is, " + restated + L".";
    }
    r.output = out;
    return r;
}

AiResult AiAssistant::Translate(const std::wstring& text, const std::wstring& direction) const {
    if (direction != L"bn_to_en" && direction != L"en_to_bn")
        throw std::invalid_argument("direction must be 'bn_to_en' or 'en_to_bn'");
    AiResult r;
    r.mode = L"offline";
    r.disclosure = L"Translated locally from a small dictionary. Nothing was sent anywhere.";
    r.requiresApproval = false;
    r.provider = _provider;
    const auto& table = (direction == L"bn_to_en") ? BnToEn() : EnToBn();
    std::wstring input = Trim(text);
    std::wstring out;
    size_t i = 0;
    bool firstWord = true;
    while (i < input.size()) {
        if (IsAlpha(input[i])) {
            size_t start = i;
            while (i < input.size() && IsAlpha(input[i])) ++i;
            std::wstring word = input.substr(start, i - start);
            const std::wstring* repl = FindIn(table, Lower(word));
            if (repl) {
                if (!firstWord) out += L" ";
                out += *repl;
            } else {
                if (!firstWord) out += L" ";
                out += word;
                r.untranslated.push_back(word);
            }
            firstWord = false;
        } else if (input[i] == L' ') {
            ++i; // word separators are re-added between words
        } else {
            out += input[i++];
        }
    }
    r.output = out;
    return r;
}

AiResult AiAssistant::DraftReply(const std::wstring& topic, const std::wstring& tone) const {
    AiResult r;
    r.mode = L"offline";
    r.disclosure = L"Drafted locally from a template. Nothing was sent anywhere.";
    r.requiresApproval = false;
    r.provider = _provider;
    std::wstring t = Trim(topic);
    if (t.empty()) t = L"your message";
    if (tone == L"Casual") {
        r.output = L"Hi,\n\nThanks for your message about " + t +
                   L". I will get back to you soon.\n\nBest,";
    } else if (tone == L"Academic") {
        r.output = L"Dear Sir/Madam,\n\nThank you for your correspondence regarding " + t +
                   L". I shall respond in due course.\n\nYours faithfully,";
    } else if (tone == L"Concise") {
        r.output = L"Re: " + t + L"\n\nNoted. I will reply soon.";
    } else {
        r.output = L"Dear Sir/Madam,\n\nThank you for your message about " + t +
                   L". I will reply shortly.\n\nBest regards,";
    }
    return r;
}

AiResult AiAssistant::ExplainWord(const std::wstring& word) const {
    AiResult r;
    r.mode = L"offline";
    r.disclosure = L"Explained locally. Nothing was sent anywhere.";
    r.requiresApproval = false;
    r.provider = _provider;
    std::wstring w = Lower(Trim(word));
    const std::wstring* en = FindIn(BnToEn(), w);
    if (en) {
        r.output = w + L" — Bengali, means '" + *en + L"' in English.";
        return r;
    }
    const std::wstring* bn = FindIn(EnToBn(), w);
    if (bn) {
        r.output = w + L" — English, means '" + *bn + L"' in Bengali.";
        return r;
    }
    r.output = w + L" — not in the local dictionary.";
    return r;
}

PendingExternalRequest AiAssistant::PrepareExternal(const std::wstring& action,
                                                    const std::wstring& text) const {
    if (_provider == L"None")
        throw std::invalid_argument("no AI provider selected");
    if (!_apiKeySet)
        throw std::invalid_argument("no API key saved (DPAPI)");
    PendingExternalRequest req;
    req.action = action;
    req.text = text;
    req.provider = _provider;
    req.endpoint = EndpointFor(_provider);
    req.apiKeyIncluded = false; // the key is never in the request object
    req.disclosure = L"This would send the text below to " + _provider + L" (" +
                     req.endpoint + L"). The provider's privacy policy would apply. "
                     L"Approve only if you agree.";
    req.approved = false;
    req.sent = false;
    return req;
}

AiResult AiAssistant::Approve(const PendingExternalRequest& pending) const {
    AiResult r;
    r.mode = L"pending_external";
    r.provider = _provider;
    if (!pending.approved) {
        r.disclosure = L"Not approved yet. Nothing was sent.";
        r.requiresApproval = true;
        r.sent = false;
        return r;
    }
    r.disclosure = L"Approved, but the external call is not implemented in this build "
                   L"(Phase 7). The request was prepared and NOT sent.";
    r.requiresApproval = false;
    r.sent = false;
    return r;
}

} // namespace KeyFlow
