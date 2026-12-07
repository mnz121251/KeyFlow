// VoiceTyping.h — voice typing pipeline (portable C++17).
//
// Portable: no Windows headers, no COM, no microphone code, no
// network code. Mirrors src/common/voice/voice_typing.py exactly —
// same guards, same spoken-punctuation tables, same transliteration
// / correction pipeline, same cloud gate — so the two cannot drift
// apart silently. Any change must be made in both files and
// re-verified with `python3 voice_typing.py` plus the C++ driver
// in tests/cpp_voice_check.cpp.
//
// Pipeline (same in Python and C++):
//   1. Guards, in order: disabled -> reject; sensitive field ->
//      reject (nothing is dictated into a password / URL / email /
//      code field); interim (partial) result -> not inserted yet;
//      empty text -> reject; confidence below the configured
//      threshold (default 0.60) -> reject.
//   2. Spoken punctuation ("full stop", "comma", "dari", "new
//      line" ...) becomes the symbol itself, before any
//      transliteration or correction.
//   3. Bengali mode: text already in Bengali script passes
//      through unchanged; roman text is transliterated word by
//      word through PhoneticEngine (the same engine typing uses,
//      so "taim" -> "টাইম", "ami" -> "আমি").
//   4. English mode: each word goes through the English
//      correction table ("taim" -> "Time", "teh" -> "the"), then
//      the first letter (and after a sentence-ending mark) is
//      capitalised.
//   5. The result is the text to insert, plus a word count.
//
// Backends:
//   * "windows" (default, the working path): the Windows built-in
//     speech recogniser (SAPI — see VoiceTypingWin.h/.cpp).
//     Bengali needs the Bengali speech language pack installed on
//     Windows; English needs the en-US pack. Where the OS engine
//     is installed it works offline. If the pack is missing, the
//     backend reports unavailable and dictation stays off — it
//     never silently falls back to sending audio anywhere.
//   * "cloud" (prepared, gated, NOT sending in this build): a
//     speech-to-text request through the same approval gate as
//     the AI HTTP client (src/common/ai/ai_http.py). PrepareCloud
//     builds the request (provider, endpoint, audio length,
//     disclosure, key redacted — the key is never in the request
//     object) and it is sent ONLY after explicit user approval.
//     ApproveCloud returns sent=false: the audio-upload path is
//     not implemented yet, so the gate exists but nothing can
//     leave the machine through it.
//
// Privacy: no audio is stored anywhere by this module.
// Recognised text is treated exactly like typed text: never
// dictated into a sensitive field, never learned from, never
// uploaded except through the cloud gate above (off by default,
// approval-gated). A live microphone has NEVER been run in this
// Linux VM — there is no microphone, no Windows, and no speech
// engine here. Every check feeds simulated recognition results
// into the pipeline; the Windows backend itself is untested at
// runtime. See docs/VOICE_TYPING.md.
#pragma once

#include "PhoneticEngine.h"

#include <string>
#include <utility>
#include <vector>

namespace KeyFlow {

// One recognition result, as delivered by a backend. `confidence`
// is 0..1 (SAPI's per-phrase engine confidence, averaged over its
// elements — see VoiceTypingWin.cpp). `interim` is true for a
// hypothesis that may still change; only final results are
// inserted.
struct VoiceRecognition {
    std::wstring text;
    double confidence = 0.0;
    std::wstring language = L"bn"; // "bn" | "en"
    std::wstring backend = L"windows"; // "windows" | "cloud"
    bool interim = false;
};

// Outcome of feeding one result through the pipeline.
struct VoiceOutcome {
    bool accepted = false;
    std::wstring insertText; // text to insert (empty when rejected)
    std::wstring reason;     // human-readable: why / "accepted (N word(s))"
    int words = 0;           // word count of insertText
};

// User settings for voice typing (mirrors the settings app's
// Voice* properties in src/app/Settings.cs).
struct VoiceConfig {
    bool enabled = false;
    std::wstring language = L"bn"; // "bn" | "en" | "auto"
    std::wstring backend = L"windows"; // "windows" | "cloud"
    double minConfidence = 0.60;
    bool pushToTalk = true;
};

// A cloud transcription request that WOULD be sent. Built by
// PrepareCloud, sent only after explicit user approval — and the
// audio-upload path is not implemented in this build, so even an
// approved request is NOT sent (see ApproveCloud). The API key is
// never in here.
struct PendingCloudRequest {
    std::wstring provider; // "OpenAI" | "Gemini" | "Claude"
    std::wstring endpoint;
    std::wstring language; // "bn" | "en"
    long long audioBytes = 0;
    std::wstring disclosure;
    bool approved = false;
    bool sent = false;
};

struct CloudSendResult {
    bool sent = false;
    std::wstring output;
    std::wstring error;
};

class VoiceTypingEngine {
public:
    // Throws std::invalid_argument for a bad language, backend or
    // confidence (same validation as the Python twin).
    explicit VoiceTypingEngine(const VoiceConfig& config = VoiceConfig());

    // Recognised text -> text to insert (mode "bn" or "en").
    // Assumes the guards have already passed (see ProcessResult).
    std::wstring ProcessText(const std::wstring& text, bool bengaliMode) const;

    // Feed one recognition result through the whole pipeline.
    // `typingBengali` is the service's current input language,
    // used only when the setting is "auto" and the text is roman.
    // `sensitive` is the IsSensitiveField verdict for the focused
    // field — true blocks dictation entirely.
    VoiceOutcome ProcessResult(const VoiceRecognition& result,
                               bool sensitive, bool typingBengali) const;

    // Resolve the effective mode for a result. "bn"/"en" settings
    // win; "auto" looks at the text (Bengali script -> bn) and
    // otherwise uses the current typing language.
    bool ResolveBengaliMode(const std::wstring& languageSetting,
                            const std::wstring& text,
                            bool typingBengali) const;

    // Honest capability text for a backend. Never claims a live
    // microphone test — there is none in this VM.
    static std::wstring DescribeBackend(const std::wstring& backend,
                                        const std::wstring& language);

    // Cloud gate (prepared, never sending here). Throws
    // std::invalid_argument for an unknown provider or a missing
    // API key. No network call.
    PendingCloudRequest PrepareCloud(long long audioBytes,
                                     const std::wstring& language,
                                     const std::wstring& provider,
                                     bool apiKeySet) const;
    // Approve a prepared cloud request. Returns sent=false in
    // this milestone and says so — the audio-upload path is not
    // implemented. A request that was never approved returns
    // sent=false with "not approved".
    static CloudSendResult ApproveCloud(const PendingCloudRequest& pending);

    const VoiceConfig& Config() const { return _config; }
    static bool IsBengaliScript(const std::wstring& text);
    static bool IsAscii(const std::wstring& text);

private:
    std::wstring ApplySpokenPunctuation(const std::wstring& text,
                                        bool bengaliMode) const;
    static std::wstring JoinTokens(const std::vector<std::wstring>& tokens);
    static std::wstring CapitaliseEnglish(const std::wstring& text);
    static std::wstring ToLower(const std::wstring& text);

    VoiceConfig _config;
    PhoneticEngine _phonetic;
};

} // namespace KeyFlow
