// AiAssistant.h — AI writing assistant abstraction (portable C++17).
//
// Portable: no Windows headers, no COM, no network code. Mirrors
// src/common/ai/ai_assistant.py exactly — same offline transforms,
// same built-in dictionaries, same external-request gate — so the
// two cannot drift apart silently. Any change must be made in both
// files and re-verified with `python3 ai_assistant.py` plus the C++
// driver in tests/cpp_ai_check.cpp.
//
// Two modes, and the difference is the whole point of this module:
//   * OFFLINE (default, and the only mode that runs in this
//     milestone): local, rule-based transforms only — grammar fix
//     from the local correction table, tone rewrites by fixed word
//     rules, extractive summarise (first sentence), mechanical
//     expand, word-by-word translation from a small built-in
//     dictionary. No network call, no API key needed, nothing
//     leaves the machine.
//   * EXTERNAL (prepared, never sent in this milestone): when the
//     user has enabled the assistant, picked a provider and saved
//     an API key (DPAPI, see src/app/Dpapi.cs), PrepareExternal()
//     builds the request (endpoint + payload shape, key redacted)
//     and returns a pending request with an explicit disclosure.
//     The text is sent ONLY after the user approves that exact
//     request in the UI, and the actual HTTP client is a Phase 7
//     step. Approve() therefore returns sent=false and says so —
//     it never pretends a call happened.
//
// No API key is ever embedded, logged or written to disk by this
// module. The key lives only in the DPAPI blob the settings app
// writes (%AppData%\KeyFlow\ai_key.bin).
#pragma once

#include "PhoneticEngine.h"

#include <string>
#include <vector>

namespace KeyFlow {

struct AiResult {
    std::wstring output;
    std::wstring mode; // "offline" | "pending_external"
    std::wstring disclosure;
    bool requiresApproval = false;
    std::wstring provider; // "None" | "OpenAI" | "Gemini" | "Claude"
    std::vector<std::wstring> untranslated;
    bool sent = false;
};

// A request that WOULD be sent to an AI provider. Built by
// PrepareExternal, sent only after explicit user approval — and the
// HTTP client itself is Phase 7, so even an approved request is
// NOT sent by this milestone's code (see AiAssistant::Approve).
struct PendingExternalRequest {
    std::wstring action;
    std::wstring text;
    std::wstring provider;
    std::wstring endpoint;
    bool apiKeyIncluded = false; // always false: the key is never in here
    std::wstring disclosure;
    bool approved = false;
    bool sent = false;
};

class AiAssistant {
public:
    // provider: "None" | "OpenAI" | "Gemini" | "Claude".
    // apiKeySet says only whether a DPAPI key exists — the key
    // itself is never passed in here.
    AiAssistant(const std::wstring& provider = L"None", bool apiKeySet = false);

    // -- offline transforms (local only, no network) --
    AiResult GrammarFix(const std::wstring& text, const std::wstring& lang = L"en") const;
    AiResult Rewrite(const std::wstring& text, const std::wstring& tone) const;
    AiResult Summarise(const std::wstring& text) const;
    AiResult Expand(const std::wstring& text) const;
    // direction: "bn_to_en" | "en_to_bn".
    AiResult Translate(const std::wstring& text, const std::wstring& direction) const;
    AiResult DraftReply(const std::wstring& topic, const std::wstring& tone) const;
    AiResult ExplainWord(const std::wstring& word) const;

    // -- external requests (prepared, never sent here) --
    // Throws std::invalid_argument when no provider is selected or
    // no API key is saved. Returns a pending request (sent=false).
    PendingExternalRequest PrepareExternal(const std::wstring& action,
                                           const std::wstring& text) const;
    // Approve a pending request. Returns sent=false in this
    // milestone and says so in the disclosure — the HTTP client is
    // Phase 7. A request that was never approved returns
    // requiresApproval=true, sent=false.
    AiResult Approve(const PendingExternalRequest& pending) const;

    const std::wstring& Provider() const { return _provider; }
    bool ApiKeySet() const { return _apiKeySet; }

private:
    static std::wstring CapitalizeSentences(const std::wstring& text);
    static std::wstring ReplaceWords(const std::wstring& text,
                                     const std::vector<std::pair<std::wstring, std::wstring>>& mapping);

    PhoneticEngine _phonetic;
    std::wstring _provider;
    bool _apiKeySet;
};

} // namespace KeyFlow
