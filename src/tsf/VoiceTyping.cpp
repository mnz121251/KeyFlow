// VoiceTyping.cpp — voice typing pipeline (portable C++17).
//
// Portable twin of src/common/voice/voice_typing.py — same guards,
// same spoken-punctuation tables, same transliteration / correction
// pipeline, same cloud gate. See VoiceTyping.h for the design and
// docs/VOICE_TYPING.md for the backends. No Windows headers, no
// microphone code, no network code anywhere in this file.
#include "VoiceTyping.h"

#include <cwctype>
#include <sstream>
#include <stdexcept>

namespace KeyFlow {
namespace {

// Spoken punctuation, applied as whole phrases on the lowercased
// text BEFORE tokenisation. Longer phrases first ("new paragraph"
// before "new line"). Bengali "dari" is the full stop; "full stop"
// is accepted in both modes. Same order as the Python twin.
const std::vector<std::pair<std::wstring, std::wstring>> kSpokenBn = {
    {L"notun onuchhed", L"\n\n"},
    {L"notun line", L"\n"},
    {L"dari", L"।"},
    {L"comma", L","},
    {L"proshno", L"?"},
    {L"full stop", L"।"},
    {L"bismoy", L"!"},
};
const std::vector<std::pair<std::wstring, std::wstring>> kSpokenEn = {
    {L"new paragraph", L"\n\n"},
    {L"new line", L"\n"},
    {L"full stop", L"."},
    {L"period", L"."},
    {L"question mark", L"?"},
    {L"exclamation mark", L"!"},
    {L"comma", L","},
    {L"colon", L":"},
    {L"semicolon", L";"},
};

bool IsPunctToken(const std::wstring& tok) {
    return tok == L"." || tok == L"," || tok == L"!" || tok == L"?" ||
           tok == L"।" || tok == L":" || tok == L";" || tok == L"\n" ||
           tok == L"\n\n";
}

bool IsSentenceEnd(wchar_t ch) {
    // Milestone 9: the dari was a raw Bengali character in a wide
    // character literal (L'<U+0964>'), which MSVC reads as a
    // multi-character constant (warning C4066, GitHub run #4)
    // because the source file is UTF-8 without a BOM. The
    // universal-character-name escape is the same code point
    // (U+0964, DEVANAGARI DANDA) on every compiler — the same
    // idiom TextExpansion.cpp already uses (L'\u0964').
    return ch == L'.' || ch == L'!' || ch == L'?' || ch == L'\u0964' || ch == L'\n';
}

} // namespace

VoiceTypingEngine::VoiceTypingEngine(const VoiceConfig& config)
    : _config(config) {
    if (_config.language != L"bn" && _config.language != L"en" &&
        _config.language != L"auto") {
        throw std::invalid_argument("language must be 'bn', 'en' or 'auto'");
    }
    if (_config.backend != L"windows" && _config.backend != L"cloud") {
        throw std::invalid_argument("backend must be 'windows' or 'cloud'");
    }
    if (_config.minConfidence < 0.0 || _config.minConfidence > 1.0) {
        throw std::invalid_argument("minConfidence must be between 0 and 1");
    }
}

bool VoiceTypingEngine::IsBengaliScript(const std::wstring& text) {
    for (wchar_t ch : text) {
        if (ch >= 0x0980 && ch <= 0x09FF) return true;
    }
    return false;
}

bool VoiceTypingEngine::IsAscii(const std::wstring& text) {
    for (wchar_t ch : text) {
        if (ch >= 0x80) return false;
    }
    return true;
}

std::wstring VoiceTypingEngine::ToLower(const std::wstring& text) {
    std::wstring out = text;
    for (wchar_t& ch : out) ch = ::towlower(ch);
    return out;
}

bool VoiceTypingEngine::ResolveBengaliMode(const std::wstring& languageSetting,
                                           const std::wstring& text,
                                           bool typingBengali) const {
    if (languageSetting == L"bn") return true;
    if (languageSetting == L"en") return false;
    // "auto": Bengali script -> bn, otherwise the current typing
    // language (roman text cannot tell Bengali from English alone).
    if (IsBengaliScript(text)) return true;
    return typingBengali;
}

std::wstring VoiceTypingEngine::ApplySpokenPunctuation(const std::wstring& text,
                                                       bool bengaliMode) const {
    // Whole-phrase replacement on the lowercased text with spaces
    // padded on both ends, so only whole phrases match ("comma"
    // inside "command" is untouched). Same as the Python twin.
    std::wstring padded = L" " + ToLower(text) + L" ";
    const auto& phrases = bengaliMode ? kSpokenBn : kSpokenEn;
    for (const auto& [phrase, symbol] : phrases) {
        const std::wstring needle = L" " + phrase + L" ";
        const std::wstring replacement = L" " + symbol + L" ";
        size_t pos = 0;
        while ((pos = padded.find(needle, pos)) != std::wstring::npos) {
            padded.replace(pos, needle.size(), replacement);
            pos += replacement.size();
        }
    }
    // Strip the padding (but keep a leading/trailing newline token
    // if the text starts/ends with one — the tokeniser below
    // handles it; strip only spaces).
    size_t first = padded.find_first_not_of(L" ");
    if (first == std::wstring::npos) return L"";
    size_t last = padded.find_last_not_of(L" ");
    return padded.substr(first, last - first + 1);
}

std::wstring VoiceTypingEngine::JoinTokens(const std::vector<std::wstring>& tokens) {
    // Punctuation attaches to the previous word, words are
    // separated by one space, a newline attaches and the next
    // word starts a new line. Same as the Python twin.
    std::wstring out;
    for (const auto& tok : tokens) {
        if (tok == L"\n" || tok == L"\n\n") {
            while (!out.empty() && out.back() == L' ') out.pop_back();
            out += tok;
        } else if (IsPunctToken(tok)) {
            out += tok;
        } else {
            if (!out.empty() && out.back() != L'\n' && out.back() != L' ') out += L" ";
            out += tok;
        }
    }
    return out;
}

std::wstring VoiceTypingEngine::CapitaliseEnglish(const std::wstring& text) {
    std::wstring out = text;
    bool capNext = true;
    for (size_t i = 0; i < out.size(); ++i) {
        if (IsSentenceEnd(out[i])) {
            capNext = true;
        } else if (::iswalpha(out[i])) {
            if (capNext) {
                out[i] = ::towupper(out[i]);
                capNext = false;
            }
        }
    }
    return out;
}

std::wstring VoiceTypingEngine::ProcessText(const std::wstring& text,
                                            bool bengaliMode) const {
    std::wstring spoken = ApplySpokenPunctuation(text, bengaliMode);
    // Split on spaces ONLY (std::wistringstream would also split
    // on the "\n" tokens that spoken punctuation just produced
    // and drop them — the same bug the Python twin's self-check
    // caught there).
    std::vector<std::wstring> tokens;
    size_t start = 0;
    while (start <= spoken.size()) {
        size_t pos = spoken.find(L' ', start);
        if (pos == std::wstring::npos) pos = spoken.size();
        if (pos > start) tokens.push_back(spoken.substr(start, pos - start));
        if (pos == spoken.size()) break;
        start = pos + 1;
    }
    std::vector<std::wstring> outTokens;
    for (const auto& tok : tokens) {
        if (IsPunctToken(tok)) {
            outTokens.push_back(tok);
            continue;
        }
        if (bengaliMode) {
            if (IsAscii(tok)) {
                outTokens.push_back(_phonetic.TransliterateWord(tok));
            } else {
                // Already Bengali script (or a token the phonetic
                // engine cannot handle): keep as-is.
                outTokens.push_back(tok);
            }
        } else {
            outTokens.push_back(_phonetic.CorrectEnglish(tok));
        }
    }
    std::wstring joined = JoinTokens(outTokens);
    if (!bengaliMode) joined = CapitaliseEnglish(joined);
    return joined;
}

VoiceOutcome VoiceTypingEngine::ProcessResult(const VoiceRecognition& result,
                                             bool sensitive,
                                             bool typingBengali) const {
    VoiceOutcome out;
    if (!_config.enabled) {
        out.reason = L"voice typing is disabled";
        return out;
    }
    if (sensitive) {
        out.reason = L"sensitive field — dictation blocked";
        return out;
    }
    if (result.interim) {
        out.reason = L"interim result — not inserted yet";
        return out;
    }
    bool empty = true;
    for (wchar_t ch : result.text) {
        if (!::iswspace(ch)) { empty = false; break; }
    }
    if (empty) {
        out.reason = L"empty recognition result";
        return out;
    }
    if (result.confidence < _config.minConfidence) {
        std::wostringstream oss;
        oss << L"low confidence (" << result.confidence << L") — below "
            << _config.minConfidence;
        out.reason = oss.str();
        return out;
    }
    bool bengaliMode = ResolveBengaliMode(_config.language, result.text, typingBengali);
    std::wstring insert = ProcessText(result.text, bengaliMode);
    bool blank = true;
    for (wchar_t ch : insert) {
        if (!::iswspace(ch)) { blank = false; break; }
    }
    if (blank) {
        out.reason = L"nothing to insert after processing";
        return out;
    }
    // Word count: tokens separated by spaces or newlines.
    int words = 0;
    bool inWord = false;
    for (wchar_t ch : insert) {
        if (ch == L' ' || ch == L'\n') {
            inWord = false;
        } else if (!inWord) {
            inWord = true;
            ++words;
        }
    }
    out.accepted = true;
    out.insertText = insert;
    out.words = words;
    std::wostringstream oss;
    oss << L"accepted (" << words << L" word(s))";
    out.reason = oss.str();
    return out;
}

std::wstring VoiceTypingEngine::DescribeBackend(const std::wstring& backend,
                                               const std::wstring& language) {
    if (backend == L"windows") {
        std::wstring text = L"Windows built-in speech recognition (SAPI). ";
        if (language == L"bn") {
            text += L"Bengali needs the Bengali speech language pack "
                    L"installed on Windows; English needs the en-US pack. ";
        } else {
            text += L"English needs the en-US speech language pack "
                    L"installed on Windows. ";
        }
        text += L"Works offline where the OS speech engine is installed. "
                L"If the pack is missing, the backend reports unavailable "
                L"and dictation stays off — audio is never sent anywhere "
                L"as a fallback.";
        return text;
    }
    if (backend == L"cloud") {
        return L"Cloud speech-to-text through the AI provider. Audio is "
               L"sent only after you approve that exact request in the "
               L"settings app. Not implemented in this build — the "
               L"Windows built-in backend is the working path; see "
               L"docs/VOICE_TYPING.md.";
    }
    throw std::invalid_argument("backend must be 'windows' or 'cloud'");
}

PendingCloudRequest VoiceTypingEngine::PrepareCloud(long long audioBytes,
                                                   const std::wstring& language,
                                                   const std::wstring& provider,
                                                   bool apiKeySet) const {
    std::wstring endpoint;
    if (provider == L"OpenAI") {
        endpoint = L"https://api.openai.com/v1/audio/transcriptions";
    } else if (provider == L"Gemini") {
        endpoint = L"https://generativelanguage.googleapis.com/v1beta/models/gemini-2.0-flash:generateContent";
    } else if (provider == L"Claude") {
        endpoint = L"https://api.anthropic.com/v1/messages";
    } else {
        throw std::invalid_argument("unknown provider");
    }
    if (!apiKeySet) {
        throw std::invalid_argument("no API key saved (DPAPI)");
    }
    if (audioBytes < 0) {
        throw std::invalid_argument("audioBytes must be a non-negative count");
    }
    PendingCloudRequest req;
    req.provider = provider;
    req.endpoint = endpoint;
    req.language = language;
    req.audioBytes = audioBytes;
    req.approved = false;
    req.sent = false;
    std::wostringstream oss;
    oss << L"Provider: " << provider << L"\n"
        << L"Endpoint: " << endpoint << L"\n"
        << L"Language: " << language << L"\n"
        << L"Audio: " << audioBytes << L" bytes\n"
        << L"Authorization: Bearer *** (key stored encrypted, never shown)\n"
        << L"This audio would be sent to the provider for transcription. "
        << L"The provider's privacy policy would apply. Approve only "
        << L"if you agree — nothing is sent until you approve.";
    req.disclosure = oss.str();
    return req;
}

CloudSendResult VoiceTypingEngine::ApproveCloud(const PendingCloudRequest& pending) {
    CloudSendResult result;
    if (!pending.approved) {
        result.error = L"not approved — nothing was sent";
        return result;
    }
    // Approved, but the audio-upload path is not implemented in
    // this build: send nothing and say so plainly, exactly like
    // the Python twin. Never pretend a transcription happened.
    result.error = L"Cloud speech upload is not implemented in this "
                   L"build — use the Windows built-in backend. "
                   L"Nothing was sent.";
    return result;
}

} // namespace KeyFlow
