// VoiceTypingWin.cpp — Windows built-in speech recognition backend.
//
// WINDOWS-ONLY (SAPI + COM). See VoiceTypingWin.h for the design.
// Status: code-complete, NOT tested on Windows — no microphone,
// no speech pack, and no Windows in this VM. The mingw
// cross-compile (build/CROSS_COMPILE.md) is the only check that
// runs here; a live dictation test on a real Windows 10 PC is
// still required (see tests/acceptance-checklist.md).
#ifdef _WIN32

#include "VoiceTypingWin.h"

#include <comdef.h>
// NOTE (Milestone 9): no sphelper.h — it pulls in ATL (atlbase.h),
// which is not installed on the GitHub Actions runner and is not
// part of the plain Windows SDK install. The token enumeration
// below uses only sapi.h (CoCreateInstance + ISpObjectTokenCategory),
// so the code compiles without ATL. sapi.lib stays in the vcxproj.

namespace KeyFlow {
namespace {

// SAPI token language attributes: Bengali is LANGID 0x0445
// (written "445" in the token attribute), English (US) is
// 0x0409 ("409"). ISpObjectTokenCategory::EnumTokens matches
// the attribute string exactly, so the values are written as
// the SDK documents them.
const wchar_t* kLanguageAttribute(const std::wstring& language) {
    if (language == L"bn") return L"Language=445";
    if (language == L"en") return L"Language=409";
    return nullptr;
}

} // namespace

VoiceTypingWin::VoiceTypingWin() = default;

VoiceTypingWin::~VoiceTypingWin() {
    Stop();
}

bool VoiceTypingWin::SetLanguage(const std::wstring& language) {
    if (language != L"bn" && language != L"en") {
        _lastError = L"Voice language must be 'bn' or 'en'.";
        _languageAvailable = false;
        return false;
    }
    const wchar_t* attr = kLanguageAttribute(language);
    if (!attr) {
        _lastError = L"Voice language must be 'bn' or 'en'.";
        _languageAvailable = false;
        return false;
    }
    // Enumerate installed recogniser tokens for the language.
    // Milestone 9: the old SpEnumTokens call is gone with
    // sphelper.h (ATL, not installed on the runner). The pure
    // sapi.h route is CoCreateInstance(CLSID_SpObjectTokenCategory)
    // -> SetId(SPCAT_RECOGNIZERS) -> EnumTokens(attribute). A
    // missing Bengali pack means zero tokens, and that is
    // reported, not worked around.
    IEnumSpObjectTokens* pEnum = nullptr;
    ISpObjectTokenCategory* pCategory = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_SpObjectTokenCategory, nullptr,
                                  CLSCTX_INPROC_SERVER,
                                  IID_ISpObjectTokenCategory,
                                  reinterpret_cast<void**>(&pCategory));
    if (SUCCEEDED(hr) && pCategory) {
        hr = pCategory->SetId(SPCAT_RECOGNIZERS, FALSE);
        if (SUCCEEDED(hr)) {
            hr = pCategory->EnumTokens(attr, nullptr, &pEnum);
        }
        pCategory->Release();
    }
    if (FAILED(hr) || !pEnum) {
        _lastError = L"Could not list speech recognisers (SAPI).";
        _languageAvailable = false;
        return false;
    }
    ULONG fetched = 0;
    ISpObjectToken* pToken = nullptr;
    hr = pEnum->Next(1, &pToken, &fetched);
    pEnum->Release();
    if (FAILED(hr) || fetched == 0 || !pToken) {
        _language = language;
        _languageAvailable = false;
        _lastError = language == L"bn"
            ? L"No Bengali speech recogniser is installed. Install the "
              L"Bengali speech language pack (Settings > Time & Language "
              L"> Language > Bengali > Options > Speech) and try again."
            : L"No English speech recogniser is installed. Install the "
              L"English (US) speech language pack and try again.";
        return false;
    }
    pToken->Release();
    _language = language;
    _languageAvailable = true;
    _lastError.clear();
    return true;
}

bool VoiceTypingWin::Start() {
    if (_listening) return true;
    if (!_languageAvailable) {
        _lastError = L"Voice language is not available — call "
                     L"SetLanguage with an installed speech pack first.";
        return false;
    }
    _stopping = false;
    HRESULT hr = CoCreateInstance(CLSID_SpInprocRecognizer, nullptr,
                                  CLSCTX_INPROC_SERVER, IID_ISpRecognizer,
                                  reinterpret_cast<void**>(&_pRecognizer));
    if (FAILED(hr) || !_pRecognizer) {
        _lastError = L"Could not create the speech recogniser (SAPI).";
        return false;
    }
    hr = _pRecognizer->SetInput(nullptr, TRUE); // default audio input
    if (FAILED(hr)) {
        _lastError = L"No audio input is available for speech recognition.";
        _pRecognizer->Release();
        _pRecognizer = nullptr;
        return false;
    }
    hr = _pRecognizer->CreateRecoContext(&_pRecoContext);
    if (FAILED(hr) || !_pRecoContext) {
        _lastError = L"Could not create the recognition context (SAPI).";
        _pRecognizer->Release();
        _pRecognizer = nullptr;
        return false;
    }
    // SAPI calls the notify callback on a thread it owns; draining
    // GetEvents from inside the callback is the documented pattern
    // (no worker thread of our own, so no cross-thread COM calls
    // on a context created on the TSF thread).
    hr = _pRecoContext->SetNotifyCallbackFunction(
        &VoiceTypingWin::NotifyCallback, reinterpret_cast<WPARAM>(this), 0);
    if (SUCCEEDED(hr)) {
        hr = _pRecoContext->SetInterest(
            SPFEI(SPEI_RECOGNITION) | SPFEI(SPEI_HYPOTHESIS), TRUE);
    }
    if (FAILED(hr)) {
        _lastError = L"Could not subscribe to recognition events (SAPI).";
        _pRecoContext->Release();
        _pRecoContext = nullptr;
        _pRecognizer->Release();
        _pRecognizer = nullptr;
        return false;
    }
    hr = _pRecoContext->CreateGrammar(0, &_pGrammar);
    if (SUCCEEDED(hr)) {
        hr = _pGrammar->LoadDictation(nullptr, SPLO_STATIC);
    }
    if (SUCCEEDED(hr)) {
        hr = _pGrammar->SetDictationState(SPRS_ACTIVE);
    }
    if (FAILED(hr) || !_pGrammar) {
        _lastError = L"Could not load the dictation grammar (SAPI).";
        if (_pGrammar) { _pGrammar->Release(); _pGrammar = nullptr; }
        _pRecoContext->SetNotifyCallbackFunction(nullptr, 0, 0);
        _pRecoContext->Release();
        _pRecoContext = nullptr;
        _pRecognizer->Release();
        _pRecognizer = nullptr;
        return false;
    }
    _listening = true;
    _lastError.clear();
    return true;
}

void VoiceTypingWin::Stop() {
    if (!_listening && !_pRecoContext) return;
    // Stop new callbacks before releasing anything. An in-flight
    // callback checks _stopping in DrainEvents and delivers
    // nothing.
    _stopping = true;
    if (_pGrammar) {
        _pGrammar->SetDictationState(SPRS_INACTIVE);
        _pGrammar->Release();
        _pGrammar = nullptr;
    }
    if (_pRecoContext) {
        _pRecoContext->SetNotifyCallbackFunction(nullptr, 0, 0);
        _pRecoContext->Release();
        _pRecoContext = nullptr;
    }
    if (_pRecognizer) {
        _pRecognizer->Release();
        _pRecognizer = nullptr;
    }
    _listening = false;
}

void CALLBACK VoiceTypingWin::NotifyCallback(WPARAM wParam, LPARAM /*lParam*/) {
    auto* self = reinterpret_cast<VoiceTypingWin*>(wParam);
    if (!self) return;
    self->DrainEvents();
}

void VoiceTypingWin::DrainEvents() {
    if (_stopping || !_pRecoContext) return;
    // ISpEventSource has no single GetEvent — events come in a
    // batch through GetEvents (found by the mingw cross-compile:
    // GetEvent does not exist in either SDK). When the queue is
    // empty, fetched is 0 and the loop ends.
    while (true) {
        SPEVENT events[16] = {};
        ULONG fetched = 0;
        HRESULT hr = _pRecoContext->GetEvents(16, events, &fetched);
        if (FAILED(hr) || fetched == 0) break;
        for (ULONG i = 0; i < fetched; ++i) {
            const SPEVENT& event = events[i];
            if ((event.eEventId == SPEI_RECOGNITION ||
                 event.eEventId == SPEI_HYPOTHESIS) &&
                event.lParam) {
                // lParam is an ISpRecoResult interface pointer
                // owned by the caller — Release it, never
                // CoTaskMemFree it. (LPARAM is an integer type, so
                // this needs reinterpret_cast, not static_cast —
                // also found by the mingw cross-compile.)
                auto* pResult = reinterpret_cast<ISpRecoResult*>(event.lParam);
                if (!_stopping) {
                    DeliverResult(pResult, event.eEventId == SPEI_HYPOTHESIS);
                }
                pResult->Release();
            }
            // Other event types carry no caller-owned lParam here.
        }
        if (_stopping) break;
    }
}

void VoiceTypingWin::DeliverResult(ISpRecoResult* pResult, bool interim) {
    if (!_callback || _stopping) return;
    // Text: the display form of the whole recognised phrase.
    // ISpPhrase::GetText takes (start, count, useTextReplacements)
    // — SP_GETWHOLEPHRASE for both means the entire phrase
    // (found by the mingw cross-compile: the one-argument
    // GetText form does not exist in either SDK).
    WCHAR* pszText = nullptr;
    HRESULT hr = pResult->GetText(SP_GETWHOLEPHRASE, SP_GETWHOLEPHRASE,
                                  TRUE, &pszText, nullptr);
    if (FAILED(hr) || !pszText) return;
    std::wstring text = pszText;
    CoTaskMemFree(pszText);
    // Confidence: average SREngineConfidence over the phrase's
    // elements (0..1). Hypotheses report 0 — the portable engine
    // rejects them as interim anyway.
    double confidence = 0.0;
    if (!interim) {
        SPPHRASE* pPhrase = nullptr;
        if (SUCCEEDED(pResult->GetPhrase(&pPhrase)) && pPhrase) {
            double sum = 0.0;
            ULONG count = 0;
            for (ULONG i = 0; i < pPhrase->Rule.ulCountOfElements; ++i) {
                const SPPHRASEELEMENT& el = pPhrase->pElements[i];
                // Skip inter-word spaces (they carry no confidence).
                if (el.pszDisplayText && el.pszDisplayText[0] == L' ') continue;
                sum += static_cast<double>(el.SREngineConfidence);
                ++count;
            }
            if (count > 0) confidence = sum / static_cast<double>(count);
            CoTaskMemFree(pPhrase);
        }
    }
    _callback(text, confidence, interim);
}

} // namespace KeyFlow

#endif // _WIN32
