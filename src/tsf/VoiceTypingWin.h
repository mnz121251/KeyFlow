// VoiceTypingWin.h — Windows built-in speech recognition backend.
//
// WINDOWS-ONLY: SAPI (sapi.h) + COM. This file is inside
// #ifdef _WIN32 and cannot be compiled on Linux. It is delivered
// as real, complete source for the user's Windows 10 PC (see
// build/WINDOWS_BUILD.md). Status: code-complete, NOT tested on
// Windows — no microphone has ever been run against it here, and
// the Bengali speech language pack is not installed in this VM.
// Never mark it "complete" until a live dictation test passes on
// a real Windows 10 PC (see tests/acceptance-checklist.md).
//
// Design:
//   * In-process SAPI recogniser (CLSID_SpInprocRecognizer) with
//     the default audio input and a dictation grammar
//     (SPLO_STATIC). Final results arrive as SPEI_RECOGNITION
//     events; partial hypotheses arrive as SPEI_HYPOTHESIS and
//     are delivered with interim=true (the portable engine never
//     inserts interim results — see VoiceTyping.h).
//   * Events are drained from SAPI's own notify callback
//     (SetNotifyCallbackFunction): SAPI calls the callback on a
//     thread it owns, and draining ISpEventSource::GetEvents from
//     inside that callback is the documented pattern. No worker
//     thread of our own (draining from another thread would risk
//     cross-thread COM calls on a context created on the TSF
//     thread). The callback only drains and forwards; it never
//     calls TSF directly — the service's OnVoiceResult inserts
//     through the async edit session (see KeyFlowTextService.h).
//   * Language: "bn" needs a recogniser token whose Language
//     attribute is 445 (Bengali, LANGID 0x0445); "en" needs 409
//     (en-US). SetLanguage enumerates SAPI recogniser tokens and
//     picks one that matches; when none matches it returns false
//     and Start() refuses to run — dictation stays off instead of
//     silently recognising in the wrong language or sending audio
//     anywhere. On Windows 10 the Bengali pack is an optional
//     "Speech" language feature (Settings > Time & Language >
//     Language > Bengali > Options > Speech); without it, Bengali
//     dictation is unavailable and IsLanguageAvailable() is false.
//   * Confidence: the average SREngineConfidence of the phrase's
//     elements (0..1), from ISpRecoResult::GetPhrase. Hypothesis
//     results report 0 — the engine rejects them as interim
//     anyway.
//   * Stop() sets the grammar inactive, clears the notify
//     callback and sets _stopping before releasing anything, so
//     no callback can deliver after the service is gone.
#pragma once

// ---------------------------------------------------------------------------
// WINDOWS-ONLY: the entire file below requires the Windows SDK + SAPI.
// ---------------------------------------------------------------------------
#ifdef _WIN32

#include <windows.h>
#include <sapi.h>

#include <atomic>
#include <functional>
#include <string>

namespace KeyFlow {

// Delivered to the service for every recognition event.
// `interim` is true for a hypothesis (may still change);
// `confidence` is 0..1 for final results, 0 for hypotheses.
using VoiceResultCallback =
    std::function<void(const std::wstring& text, double confidence, bool interim)>;

class VoiceTypingWin {
public:
    VoiceTypingWin();
    ~VoiceTypingWin();

    // Non-copyable (owns COM objects).
    VoiceTypingWin(const VoiceTypingWin&) = delete;
    VoiceTypingWin& operator=(const VoiceTypingWin&) = delete;

    // "bn" or "en". Returns false when no recogniser token for
    // that language is installed (Bengali pack missing, etc.).
    // Does not start recognition; call Start() after this.
    bool SetLanguage(const std::wstring& language);
    const std::wstring& Language() const { return _language; }

    // True when a recogniser token exists for the current
    // language (checked at SetLanguage time; false before any
    // SetLanguage call, and false when the pack is missing).
    bool IsLanguageAvailable() const { return _languageAvailable; }

    // Start listening. Returns false when no language was set,
    // the language is unavailable, audio input is missing, or
    // SAPI fails — LastError() then explains why. Safe to call
    // twice (second call is a no-op returning true).
    bool Start();
    // Stop listening and release the recogniser. Safe to call
    // when not started. Sets _stopping first so an in-flight
    // SAPI callback cannot deliver after teardown begins.
    void Stop();
    bool IsListening() const { return _listening; }

    void SetResultCallback(VoiceResultCallback callback) { _callback = std::move(callback); }
    const std::wstring& LastError() const { return _lastError; }

private:
    // SAPI notify callback (called on a SAPI-owned thread).
    // wParam is `this`; drains the event queue.
    static void CALLBACK NotifyCallback(WPARAM wParam, LPARAM lParam);
    void DrainEvents();  // one GetEvents loop; delivers results
    void DeliverResult(ISpRecoResult* pResult, bool interim);

    std::wstring _language = L"bn";
    bool _languageAvailable = false;
    bool _listening = false;
    std::atomic<bool> _stopping{false};
    std::wstring _lastError;

    ISpRecognizer* _pRecognizer = nullptr;
    ISpRecoContext* _pRecoContext = nullptr;
    ISpRecoGrammar* _pGrammar = nullptr;
    VoiceResultCallback _callback;
};

} // namespace KeyFlow

#endif // _WIN32
