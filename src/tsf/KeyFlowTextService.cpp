// KeyFlowTextService.cpp — native TSF text service implementation.
//
// WINDOWS-ONLY (MSVC + Windows SDK 10.0.19041.0 or later). Cannot be
// compiled on Linux. Status: code-complete, NOT tested on Windows.
// See PROJECT_STATUS.md and tests/acceptance-checklist.md.
//
// How typing works here (the core idea, in one paragraph):
//  * TSF calls OnKeyDown for every physical keystroke while this TIP
//    is active. Printable roman letters are NOT sent to the app
//    directly; they are appended to _romanBuffer ("taim").
//  * The buffer is transliterated by PhoneticEngine and shown as a
//    live composition (ITfComposition) in the focused app, so the user
//    sees টাইম forming as they type.
//  * Space / Enter / punctuation ends the composition and commits the
//    Bengali text. Backspace removes the last ROMAN keystroke and
//    re-transliterates, so a combining character is never left half
//    deleted. Esc cancels the composition without committing.
//  * Ctrl+Space toggles Bengali <-> English mid-sentence.
//  * Auto-correction is applied only on commit, only when enabled,
//    and never in sensitive fields (see IsSensitiveField). It goes
//    through the prediction engine (CorrectWord): English words use
//    the corrections table, Bengali words are transliterated. The
//    committed correction can be undone with Ctrl+Z (UndoLastCorrection
//    replaces the last committed word with the original text).
//  * While typing, a live suggestion list is maintained
//    (RefreshSuggestions): the transliteration candidate first, then
//    prediction completions. Tab accepts the top suggestion,
//    Ctrl+1..5 accept a numbered one; accepting learns the word.
#ifdef _WIN32

#include "KeyFlowTextService.h"

#include <msctf.h>
#include <inputscope.h> // ITfInputScope — password / sensitive field check
#include <oleauto.h>
#include <algorithm> // std::find (suggestion de-duplication)
#include <cctype>    // std::isspace / std::isdigit (settings readers)
#include <cstring>   // std::memcmp (settings timestamp check)
#include <chrono>    // clipboard retention timestamps
#include <fstream>
#include <sstream>

namespace KeyFlow {

// ---------------------------------------------------------------------------
// Minimal settings.json readers (Milestone 6). The settings file is
// small, flat JSON written by the C# app; the service needs only a
// handful of keys, so a focused substring search is enough — this is
// NOT a general JSON parser and must not be used for untrusted
// input. Missing keys leave the current value untouched.
// ---------------------------------------------------------------------------
bool FindJsonBool(const std::string& json, const std::string& key, bool& out) {
    std::string needle = "\"" + key + "\"";
    size_t p = json.find(needle);
    if (p == std::string::npos) return false;
    p = json.find(':', p + needle.size());
    if (p == std::string::npos) return false;
    ++p;
    while (p < json.size() && std::isspace(static_cast<unsigned char>(json[p]))) ++p;
    if (json.compare(p, 4, "true") == 0) { out = true; return true; }
    if (json.compare(p, 5, "false") == 0) { out = false; return true; }
    return false;
}

bool FindJsonInt(const std::string& json, const std::string& key, long long& out) {
    std::string needle = "\"" + key + "\"";
    size_t p = json.find(needle);
    if (p == std::string::npos) return false;
    p = json.find(':', p + needle.size());
    if (p == std::string::npos) return false;
    ++p;
    while (p < json.size() && std::isspace(static_cast<unsigned char>(json[p]))) ++p;
    bool neg = false;
    if (p < json.size() && json[p] == '-') { neg = true; ++p; }
    if (p >= json.size() || !std::isdigit(static_cast<unsigned char>(json[p]))) return false;
    long long v = 0;
    while (p < json.size() && std::isdigit(static_cast<unsigned char>(json[p]))) {
        v = v * 10 + (json[p] - '0');
        ++p;
    }
    out = neg ? -v : v;
    return true;
}

bool FindJsonString(const std::string& json, const std::string& key, std::string& out) {
    std::string needle = "\"" + key + "\"";
    size_t p = json.find(needle);
    if (p == std::string::npos) return false;
    p = json.find(':', p + needle.size());
    if (p == std::string::npos) return false;
    p = json.find('"', p);
    if (p == std::string::npos) return false;
    ++p;
    size_t end = json.find('"', p);
    if (end == std::string::npos) return false;
    out = json.substr(p, end - p);
    return true;
}

std::string NarrowUtf8(const std::wstring& wide) {
    if (wide.empty()) return "";
    int needed = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(),
                                     static_cast<int>(wide.size()),
                                     nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return "";
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()),
                        out.data(), needed, nullptr, nullptr);
    return out;
}

// Milestone 7 — parse a shortcut string such as "Ctrl+Shift+D"
// into a virtual key + required modifiers. Mirrors the C#
// `TryParseShortcut` table (MainWindow.xaml.cs) and
// `ShortcutValidator`: at least one modifier plus one key; the
// Win key is not supported here (the service checks Ctrl/Shift/
// Alt with GetKeyState). Returns false for anything unparsable —
// the caller then keeps the previous shortcut.
bool ParseShortcut(const std::string& text, WPARAM& vk, bool& ctrl, bool& shift, bool& alt) {
    vk = 0; ctrl = false; shift = false; alt = false;
    std::vector<std::string> parts;
    size_t start = 0;
    while (start <= text.size()) {
        size_t pos = text.find('+', start);
        if (pos == std::string::npos) pos = text.size();
        std::string part = text.substr(start, pos - start);
        // Trim spaces, lower-case for comparison.
        size_t b = part.find_first_not_of(" \t");
        size_t e = part.find_last_not_of(" \t");
        if (b == std::string::npos) return false;
        part = part.substr(b, e - b + 1);
        for (char& ch : part) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        parts.push_back(part);
        if (pos == text.size()) break;
        start = pos + 1;
    }
    if (parts.size() < 2) return false; // need a modifier + a key
    for (size_t i = 0; i + 1 < parts.size(); ++i) {
        if (parts[i] == "ctrl") ctrl = true;
        else if (parts[i] == "shift") shift = true;
        else if (parts[i] == "alt") alt = true;
        else return false; // unknown modifier (incl. "win")
    }
    if (!ctrl && !shift && !alt) return false;
    const std::string& key = parts.back();
    if (key.size() == 1 && std::isalnum(static_cast<unsigned char>(key[0]))) {
        vk = static_cast<WPARAM>(std::toupper(static_cast<unsigned char>(key[0])));
        return true;
    }
    if (key == "space") vk = VK_SPACE;
    else if (key == "tab") vk = VK_TAB;
    else if (key == "enter") vk = VK_RETURN;
    else if (key == "escape") vk = VK_ESCAPE;
    else if (key == "up") vk = VK_UP;
    else if (key == "down") vk = VK_DOWN;
    else if (key == "left") vk = VK_LEFT;
    else if (key == "right") vk = VK_RIGHT;
    else if (key == "backspace") vk = VK_BACK;
    else if (key == "delete") vk = VK_DELETE;
    else if (key == "home") vk = VK_HOME;
    else if (key == "end") vk = VK_END;
    else if (key == "pageup") vk = VK_PRIOR;
    else if (key == "pagedown") vk = VK_NEXT;
    else if (key.size() == 2 && key[0] == 'f' && key[1] >= '1' && key[1] <= '9')
        vk = static_cast<WPARAM>(VK_F1 + (key[1] - '1'));
    else if (key == "f10") vk = VK_F10;
    else if (key == "f11") vk = VK_F11;
    else if (key == "f12") vk = VK_F12;
    else return false;
    return vk != 0;
}

// ---------------------------------------------------------------------------
// Edit session: TSF requires document edits to run inside an
// ITfEditSession. All text insertion / composition updates go through
// this class so they run on TSF's edit thread with a valid cookie.
// ---------------------------------------------------------------------------
class EditSession : public ITfEditSession {
public:
    enum class Op { UpdateComposition, CommitText, CancelComposition, ReplaceLastWord, QueryCaretRect };

    EditSession(TextService* svc, ITfContext* ctx, Op op, std::wstring text)
        : _svc(svc), _ctx(ctx), _op(op), _text(std::move(text)) {
        if (_ctx) _ctx->AddRef();
    }
    // NOTE (Phase 3, Milestone 3): this was `~EditSession() override`
    // but ITfEditSession/IUnknown declare no virtual destructor, so
    // `override` is a compile error on MSVC and mingw alike. Plain
    // virtual destructor is correct for a COM object deleted via
    // Release() (see the -Wdelete-non-virtual-dtor warning it caused).
    virtual ~EditSession() { if (_ctx) _ctx->Release(); }

    STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj) override {
        if (!ppvObj) return E_INVALIDARG;
        *ppvObj = nullptr;
        if (riid == IID_IUnknown || riid == IID_ITfEditSession) {
            *ppvObj = static_cast<ITfEditSession*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return ++_refCount; }
    STDMETHODIMP_(ULONG) Release() override {
        ULONG r = --_refCount;
        if (r == 0) delete this;
        return r;
    }

    STDMETHODIMP DoEditSession(TfEditCookie ec) override {
        return _svc->DoEdit(ec, _ctx, static_cast<int>(_op), _text);
    }

private:
    long _refCount = 1;
    TextService* _svc; // not owned (the service outlives the session)
    ITfContext* _ctx;
    Op _op;
    std::wstring _text;
};

TextService::TextService()
    : _phonetic(std::make_unique<PhoneticEngine>()),
      _prediction(std::make_unique<PredictionEngine>()),
      _expansion(std::make_unique<TextExpansion>()) {
    // Statistics are persisted to %AppData%\KeyFlow\statistics.json
    // (the settings app reads the same file for its Statistics
    // page). A missing %APPDATA% leaves the counters in-memory
    // only — typing never depends on the file existing.
    wchar_t appData[MAX_PATH] = {};
    if (GetEnvironmentVariableW(L"APPDATA", appData, MAX_PATH) > 0) {
        std::wstring dir = std::wstring(appData) + L"\\KeyFlow";
        CreateDirectoryW(dir.c_str(), nullptr);
        _stats = Statistics(dir + L"\\statistics.json");
        _settingsPath = dir + L"\\settings.json";
        // Milestone 6: clipboard store, DPAPI-encrypted on disk
        // (Phase 9 follow-up, Known issue #17). The encryptor is
        // installed BEFORE SetPath loads the file, so an encrypted
        // store decrypts and a plain (pre-1.0) store still loads —
        // the next Save() migrates it to the encrypted format.
        // If DPAPI fails, the hook returns "" and the store stays
        // plain rather than losing history; see DpapiCrypto.h.
        _clipboard = std::make_unique<ClipboardManager>();
        _clipboard->SetEncryptor(DpapiProtectToBase64, DpapiUnprotectFromBase64);
        _clipboard->SetPath(dir + L"\\clipboard.json");
    }
    // Milestone 7 — voice typing: the portable pipeline with
    // default settings (ReloadSettings applies the saved ones on
    // Activate). The lock guards _pVoiceContext between the TSF
    // thread (OnPushContext / OnPopContext) and the SAPI callback
    // thread (OnVoiceResult).
    InitializeCriticalSection(&_voiceLock);
    _voiceEngine = std::make_unique<VoiceTypingEngine>();
}

TextService::~TextService() {
    StopVoiceTyping();
    EnterCriticalSection(&_voiceLock);
    if (_pVoiceContext) { _pVoiceContext->Release(); _pVoiceContext = nullptr; }
    LeaveCriticalSection(&_voiceLock);
    DeleteCriticalSection(&_voiceLock);
    if (_pComposition) { _pComposition->Release(); _pComposition = nullptr; }
    if (_pContext) { _pContext->Release(); _pContext = nullptr; }
}

// --- IUnknown ---------------------------------------------------------------
STDMETHODIMP TextService::QueryInterface(REFIID riid, void** ppvObj) {
    if (!ppvObj) return E_INVALIDARG;
    *ppvObj = nullptr;
    if (riid == IID_IUnknown || riid == IID_ITfTextInputProcessor) {
        *ppvObj = static_cast<ITfTextInputProcessor*>(this);
    } else if (riid == IID_ITfThreadMgrEventSink) {
        *ppvObj = static_cast<ITfThreadMgrEventSink*>(this);
    } else if (riid == IID_ITfKeyEventSink) {
        *ppvObj = static_cast<ITfKeyEventSink*>(this);
    } else if (riid == IID_ITfCompositionSink) {
        *ppvObj = static_cast<ITfCompositionSink*>(this);
    } else {
        return E_NOINTERFACE;
    }
    AddRef();
    return S_OK;
}
STDMETHODIMP_(ULONG) TextService::AddRef() { return ++_refCount; }
STDMETHODIMP_(ULONG) TextService::Release() {
    ULONG r = --_refCount;
    if (r == 0) delete this;
    return r;
}

// --- Activation -------------------------------------------------------------
STDMETHODIMP TextService::Activate(ITfThreadMgr* pThreadMgr, TfClientId tfClientId) {
    if (!pThreadMgr) return E_INVALIDARG;
    _pThreadMgr = pThreadMgr;
    _pThreadMgr->AddRef();
    _tfClientId = tfClientId;

    // Milestone 9: ITfThreadMgr has no AdviseThreadMgrEventSink
    // method (MSVC error C2039, GitHub run #4) — thread-manager
    // events are advised through ITfSource::AdviseSink, obtained
    // by QueryInterface on the thread manager. This is the
    // documented TSF pattern (ITfSource::AdviseSink with
    // IID_ITfThreadMgrEventSink); the old direct call never
    // existed on ITfThreadMgr in the current SDK, and mingw's
    // headers missing it was a real code bug, not a mingw gap.
    HRESULT hr = S_OK;
    ITfSource* pSource = nullptr;
    hr = _pThreadMgr->QueryInterface(IID_ITfSource, (void**)&pSource);
    if (SUCCEEDED(hr)) {
        // `this` alone is ambiguous: TextService inherits IUnknown
        // through four TSF interfaces, so the sink must be passed
        // as the ITfThreadMgrEventSink subobject explicitly.
        hr = pSource->AdviseSink(IID_ITfThreadMgrEventSink,
                                 static_cast<ITfThreadMgrEventSink*>(this),
                                 &_threadMgrSinkCookie);
        pSource->Release();
        if (FAILED(hr)) return hr;
    } else {
        return hr;
    }

    ITfKeystrokeMgr* pKeystrokeMgr = nullptr;
    hr = _pThreadMgr->QueryInterface(IID_ITfKeystrokeMgr, (void**)&pKeystrokeMgr);
    if (SUCCEEDED(hr)) {
        // Milestone 9: AdviseKeyEventSink takes 3 arguments in
        // the current SDK (client id, sink, foreground flag) —
        // no cookie (MSVC error C2660, GitHub run #4).
        hr = pKeystrokeMgr->AdviseKeyEventSink(_tfClientId, this, TRUE);
        pKeystrokeMgr->Release();
        if (FAILED(hr)) return hr;
    }

    // Language switching is a preserved key so it works even when the
    // host app has focus: Ctrl+Space toggles Bengali <-> English.
    // (Preserved-key registration is done here in v1; the exact
    // shortcut is configurable from the settings app in a later
    // milestone — see PROJECT_STATUS.md.)

    // Milestone 6: settings watcher + live clipboard monitoring.
    // Settings are re-read now (and again on focus, see
    // ReloadSettingsIfChanged), so the app and the IME agree
    // without restarting the service.
    ReloadSettings();
    if (_clipboardEnabled && _clipboard) {
        _clipboardMonitor = std::make_unique<ClipboardMonitor>();
        _clipboardMonitor->SetCallback(
            [this](const std::string& text, const std::string& kind) {
                OnClipboardText(text, kind);
            });
        // A failed Start() is not fatal: typing keeps working and
        // the Clipboard page still shows the stored history.
        _clipboardMonitor->Start();
    }
    return S_OK;
}

STDMETHODIMP TextService::Deactivate() {
    // Milestone 7: stop the recogniser first — its callback must
    // not fire while the rest of the service is being torn down.
    StopVoiceTyping();
    EnterCriticalSection(&_voiceLock);
    if (_pVoiceContext) { _pVoiceContext->Release(); _pVoiceContext = nullptr; }
    LeaveCriticalSection(&_voiceLock);
    HideSuggestionBar();
    // Milestone 6: stop the clipboard listener before tearing the
    // service down (its window must be gone first), and persist
    // the clipboard store (Add() already saves, this is a belt
    // and braces for any in-memory change).
    if (_clipboardMonitor) { _clipboardMonitor->Stop(); _clipboardMonitor.reset(); }
    if (_clipboard) _clipboard->Save();
    _stats.Save();
    if (_pThreadMgr) {
        ITfKeystrokeMgr* pKeystrokeMgr = nullptr;
        if (SUCCEEDED(_pThreadMgr->QueryInterface(IID_ITfKeystrokeMgr, (void**)&pKeystrokeMgr))) {
            // Milestone 9: UnadviseKeyEventSink takes the client
            // id, not a cookie (matches the 3-arg Advise call).
            pKeystrokeMgr->UnadviseKeyEventSink(_tfClientId);
            pKeystrokeMgr->Release();
        }
        // Milestone 9: no UnadviseThreadMgrEventSink on
        // ITfThreadMgr — unadvise through ITfSource::UnadviseSink
        // with the cookie from AdviseSink.
        if (_threadMgrSinkCookie != TF_INVALID_COOKIE) {
            ITfSource* pSource = nullptr;
            if (SUCCEEDED(_pThreadMgr->QueryInterface(IID_ITfSource, (void**)&pSource))) {
                pSource->UnadviseSink(_threadMgrSinkCookie);
                pSource->Release();
            }
        }
        _pThreadMgr->Release();
        _pThreadMgr = nullptr;
    }
    _threadMgrSinkCookie = TF_INVALID_COOKIE;
    _tfClientId = TF_CLIENTID_NULL;
    return S_OK;
}

// --- Thread-manager events (minimal: track focus only) ----------------------
STDMETHODIMP TextService::OnInitDocumentMgr(ITfDocumentMgr*) { return S_OK; }
STDMETHODIMP TextService::OnUninitDocumentMgr(ITfDocumentMgr*) { return S_OK; }
STDMETHODIMP TextService::OnSetFocus(ITfDocumentMgr*, ITfDocumentMgr*) { return S_OK; }
// Milestone 7 — voice typing: track the focused context here so
// the SAPI callback (which receives no context) has somewhere to
// dictate into. The pointer is AddRef'd under _voiceLock and
// released in OnPopContext / Deactivate / the destructor.
STDMETHODIMP TextService::OnPushContext(ITfContext* pContext) {
    EnterCriticalSection(&_voiceLock);
    if (_pVoiceContext) _pVoiceContext->Release();
    _pVoiceContext = pContext;
    if (_pVoiceContext) _pVoiceContext->AddRef();
    LeaveCriticalSection(&_voiceLock);
    return S_OK;
}
STDMETHODIMP TextService::OnPopContext(ITfContext* pContext) {
    EnterCriticalSection(&_voiceLock);
    if (_pVoiceContext == pContext) {
        _pVoiceContext->Release();
        _pVoiceContext = nullptr;
    }
    LeaveCriticalSection(&_voiceLock);
    return S_OK;
}

// --- Key events ---------------------------------------------------------------
STDMETHODIMP TextService::OnSetFocus(BOOL) {
    // Milestone 6 (settings watcher): focus changes are the cheap
    // place to notice a settings save — a stat call per focus
    // change, not per keystroke. See ReloadSettingsIfChanged.
    ReloadSettingsIfChanged();
    return S_OK;
}

STDMETHODIMP TextService::OnTestKeyDown(ITfContext* pContext, WPARAM wParam, LPARAM, BOOL* pfEaten) {
    if (!pfEaten) return E_INVALIDARG;
    *pfEaten = FALSE;
    if (!pContext) return S_OK;
    // Eat printable ASCII letters/digits and Backspace/Space while the
    // TIP is active, so the host app does not also insert the roman
    // keystroke. Everything else (arrows, Ctrl+letter shortcuts such
    // as Ctrl+C, function keys) is left to the host app.
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    // Milestone 7: the voice shortcut (default Ctrl+Shift+D, or
    // whatever the user set on the Voice page) must never reach
    // the host app.
    if (_voiceEnabled && IsVoiceShortcut(wParam)) {
        *pfEaten = TRUE;
        return S_OK;
    }
    if (ctrl) return S_OK; // let shortcuts through (except Ctrl+Space)
    // Milestone 5: arrow keys move the suggestion-bar highlight and
    // Enter accepts it, but ONLY while the bar is visible. This
    // check must come BEFORE the Backspace/Space/Return branch
    // below (Return matches that branch too): after a word commit
    // the buffer is empty but the next-word bar may still be
    // showing, and Enter must still accept from it. Otherwise
    // arrows/Enter reach the host untouched.
    if ((wParam == VK_UP || wParam == VK_DOWN) && _barModel.IsVisible()) {
        *pfEaten = TRUE;
        return S_OK;
    }
    if (wParam == VK_RETURN && _barModel.IsVisible()) {
        *pfEaten = TRUE;
        return S_OK;
    }
    if ((wParam >= 'A' && wParam <= 'Z') || (wParam >= '0' && wParam <= '9')) {
        *pfEaten = TRUE;
    } else if (wParam == VK_BACK || wParam == VK_SPACE || wParam == VK_RETURN ||
               wParam == VK_ESCAPE) {
        // Milestone 2 fix: eat these ONLY while a composition is in
        // progress. With an empty buffer, Backspace must delete the
        // host's previous character and Space/Return must reach the
        // host — Milestone 1 ate them in the test unconditionally
        // while OnKeyDown then let them through, contradicting the
        // test result. The test now matches OnKeyDown exactly.
        *pfEaten = !_romanBuffer.empty();
    } else if (wParam == VK_TAB) {
        // Milestone 4: Tab accepts the top suggestion, but ONLY while
        // a suggestion list is showing. Otherwise Tab must reach the
        // host (focus movement, indentation) untouched.
        *pfEaten = !_suggestions.empty();
    }
    return S_OK;
}

STDMETHODIMP TextService::OnKeyDown(ITfContext* pContext, WPARAM wParam, LPARAM, BOOL* pfEaten) {
    if (!pfEaten || !pContext) return E_INVALIDARG;
    *pfEaten = FALSE;

    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    if (ctrl && wParam == VK_SPACE) {
        // Ctrl+Space: language toggle, mid-sentence, no restart.
        SetLanguage(_language == InputLanguage::Bengali
                        ? InputLanguage::English : InputLanguage::Bengali);
        _romanBuffer.clear();
        _suggestions.clear();
        _suggestionIndex = 0;
        HideSuggestionBar();
        ClearUndoState();
        *pfEaten = TRUE;
        return S_OK;
    }
    if (_voiceEnabled && IsVoiceShortcut(wParam)) {
        // Milestone 7 — voice shortcut (default Ctrl+Shift+D, or
        // the shortcut set on the Voice page).
        // Push-to-talk (the default): start listening now; the
        // key-up handler stops it when the shortcut is released.
        // Continuous mode: the same shortcut toggles listening.
        // The microphone is never started any other way — not on
        // Activate, not on a settings reload.
        if (_voicePushToTalk) {
            StartVoiceTyping();
        } else if (_voiceListening) {
            StopVoiceTyping();
        } else {
            StartVoiceTyping();
        }
        *pfEaten = TRUE;
        return S_OK;
    }
    if (ctrl && wParam == 'Z') {
        // Ctrl+Z: undo the last auto-correction, if one was just
        // committed and nothing has been typed since. Otherwise let
        // the host handle Ctrl+Z itself (its own undo stack).
        if (_undoAvailable) {
            UndoLastCorrection(pContext);
            *pfEaten = TRUE;
        }
        return S_OK;
    }
    if (ctrl && wParam >= '1' && wParam <= '5') {
        // Ctrl+1..5: accept suggestion [n-1] from the live list.
        // Plain digit keys are NOT used for this — they must still
        // type digits into the composition buffer (e.g. "a1").
        size_t index = static_cast<size_t>(wParam - '1');
        if (_predictionEnabled && index < _suggestions.size() && !_romanBuffer.empty()) {
            AcceptSuggestion(pContext, index);
            *pfEaten = TRUE;
        }
        return S_OK;
    }
    if (ctrl) return S_OK;

    if (wParam == VK_UP || wParam == VK_DOWN) {
        // Milestone 5: move the suggestion-bar highlight (wrapping).
        // OnTestKeyDown already ate these only while the bar is
        // visible, so reaching here means the bar is showing.
        if (_barModel.IsVisible()) {
            MoveSuggestionSelection(wParam == VK_DOWN ? 1 : -1);
            ShowSuggestionBar(pContext); // repaint with new highlight
            *pfEaten = TRUE;
        }
        return S_OK;
    }
    if (wParam == VK_RETURN && _barModel.IsVisible()) {
        // Milestone 5: Enter accepts the highlighted suggestion
        // while the bar is visible (Tab does the same). With no bar
        // showing, Return falls through to the word-commit path
        // below, as before.
        AcceptSelectedSuggestion(pContext);
        *pfEaten = TRUE;
        return S_OK;
    }
    if (wParam == VK_TAB) {
        // Tab accepts the top suggestion (see OnTestKeyDown: Tab is
        // only eaten while a suggestion list is showing).
        if (_predictionEnabled && !_suggestions.empty() && !_romanBuffer.empty()) {
            AcceptSuggestion(pContext, _suggestionIndex);
            *pfEaten = TRUE;
        }
        return S_OK;
    }
    if (wParam == VK_ESCAPE) {
        HideSuggestionBar();
        if (!_romanBuffer.empty()) { EndComposition(pContext, false); *pfEaten = TRUE; }
        return S_OK;
    }
    if (wParam == VK_BACK) {
        if (!_romanBuffer.empty()) {
            ClearUndoState();
            _romanBuffer.pop_back();
            if (_romanBuffer.empty()) {
                HideSuggestionBar();
                EndComposition(pContext, false);
            } else {
                RefreshSuggestions();
                UpdateCompositionText(pContext);
                ShowSuggestionBar(pContext);
            }
            *pfEaten = TRUE;
        }
        return S_OK;
    }
    if (wParam == VK_SPACE || wParam == VK_RETURN) {
        if (!_romanBuffer.empty()) {
            // One edit session for word + separator (see
            // CommitBufferWithSeparator). Do NOT call EndComposition
            // and then InsertCommittedText here: two async sessions
            // can execute out of order and the separator could land
            // before the word.
            CommitBufferWithSeparator(pContext, (wParam == VK_SPACE) ? L" " : L"\r\n");
            *pfEaten = TRUE;
        }
        return S_OK;
    }
    if ((wParam >= 'A' && wParam <= 'Z') || (wParam >= '0' && wParam <= '9')) {
        wchar_t ch = static_cast<wchar_t>(wParam);
        // Shift state decides case for letters; digits are literal.
        const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        if (wParam >= 'A' && wParam <= 'Z' && !shift)
            ch = static_cast<wchar_t>(ch - 'A' + 'a');
        ClearUndoState();
        _romanBuffer.push_back(ch);
        RefreshSuggestions();
        if (_romanBuffer.size() == 1) StartComposition(pContext);
        else UpdateCompositionText(pContext);
        ShowSuggestionBar(pContext);
        *pfEaten = TRUE;
        return S_OK;
    }
    return S_OK;
}

STDMETHODIMP TextService::OnTestKeyUp(ITfContext*, WPARAM, LPARAM, BOOL* pfEaten) {
    if (pfEaten) *pfEaten = FALSE;
    return S_OK;
}
STDMETHODIMP TextService::OnKeyUp(ITfContext*, WPARAM wParam, LPARAM, BOOL* pfEaten) {
    if (pfEaten) *pfEaten = FALSE;
    // Milestone 7 — push-to-talk release: when the voice shortcut
    // key is released, stop listening. In continuous mode the
    // shortcut toggles instead, so key-up does nothing.
    if (_voiceEnabled && _voicePushToTalk && _voiceListening && IsVoiceShortcut(wParam)) {
        StopVoiceTyping();
    }
    return S_OK;
}
STDMETHODIMP TextService::OnPreservedKey(ITfContext*, REFGUID, BOOL* pfEaten) {
    if (pfEaten) *pfEaten = FALSE;
    return S_OK;
}

STDMETHODIMP TextService::OnCompositionTerminated(TfEditCookie, ITfComposition* pComposition) {
    if (pComposition == _pComposition) {
        _pComposition->Release();
        _pComposition = nullptr;
    }
    // Milestone 2: release the adopted context too (it was already
    // released by EndComposition in the normal path, so this is a
    // null-checked safety net for compositions TSF ends externally).
    if (_pContext) { _pContext->Release(); _pContext = nullptr; }
    _romanBuffer.clear();
    return S_OK;
}

// --- Composition --------------------------------------------------------------
HRESULT TextService::StartComposition(ITfContext* pContext) {
    if (_pComposition) return S_OK;
    ITfDocumentMgr* pDocMgr = nullptr;
    HRESULT hr = _pThreadMgr->GetFocus(&pDocMgr);
    if (FAILED(hr) || !pDocMgr) return E_FAIL;
    ITfContext* pCtx = pContext;
    if (!pCtx) {
        hr = pDocMgr->GetTop(&pCtx);
        pDocMgr->Release();
        if (FAILED(hr)) return hr;
    } else {
        pDocMgr->Release();
        pCtx->AddRef();
    }
    _pContext = pCtx; // owned; released in destructor / EndComposition

    EditSession* pSession = new EditSession(this, pCtx,
        EditSession::Op::UpdateComposition, TransliterateBuffer());
    HRESULT hrSession = S_OK;
    hr = pCtx->RequestEditSession(_tfClientId, pSession, TF_ES_ASYNCDONTCARE, &hrSession);
    pSession->Release();
    return hr;
}

HRESULT TextService::UpdateCompositionText(ITfContext* pContext) {
    ITfContext* pCtx = pContext ? pContext : _pContext;
    if (!pCtx) return E_FAIL;
    EditSession* pSession = new EditSession(this, pCtx,
        EditSession::Op::UpdateComposition, TransliterateBuffer());
    HRESULT hrSession = S_OK;
    HRESULT hr = pCtx->RequestEditSession(_tfClientId, pSession, TF_ES_ASYNCDONTCARE, &hrSession);
    pSession->Release();
    return hr;
}

HRESULT TextService::EndComposition(ITfContext* pContext, bool commit) {
    ITfContext* pCtx = pContext ? pContext : _pContext;
    if (!pCtx) return E_FAIL;
    HideSuggestionBar();
    std::wstring text;
    if (commit) {
        // Milestone 5: a committed word is a typed word.
        if (!_romanBuffer.empty()) _stats.Record("words_typed");
        // Milestone 4: correction now goes through the prediction
        // engine (CorrectWord), which honours the sensitive-field
        // guard and records the undo state. The buffer holds one
        // word at commit time in v1 (words are committed on
        // space/enter), so it is corrected as a word.
        text = CorrectWord(_romanBuffer, IsSensitiveField(pCtx));
    }
    EditSession* pSession = new EditSession(this, pCtx,
        commit ? EditSession::Op::CommitText : EditSession::Op::CancelComposition, text);
    HRESULT hrSession = S_OK;
    HRESULT hr = pCtx->RequestEditSession(_tfClientId, pSession, TF_ES_ASYNCDONTCARE, &hrSession);
    pSession->Release();
    _romanBuffer.clear();
    _suggestions.clear();
    _suggestionIndex = 0;
    // Milestone 2: release the context adopted in StartComposition.
    // The edit session holds its own reference, so this is safe, and
    // re-adopting it on the next StartComposition without a release
    // leaked one reference per word in Milestone 1.
    if (_pContext) { _pContext->Release(); _pContext = nullptr; }
    return hr;
}

// Commits the current word plus its trailing separator in a single
// edit session. Milestone 2 fix for a real ordering bug: the old
// space/enter path requested two async sessions (commit the word,
// then insert " "), and TF_ES_ASYNCDONTCARE sessions are not
// guaranteed to execute in request order — the space could land
// before the word. One session carrying "word " cannot reorder, and
// DoEdit's CommitText path writes it into the composition range and
// ends the composition in the same session.
HRESULT TextService::CommitBufferWithSeparator(ITfContext* pContext, const std::wstring& separator) {
    if (!pContext || _romanBuffer.empty()) return S_OK;
    // Milestone 5: a whole-word snippet trigger expands before
    // correction ("brb" -> "be right back"). The trigger is checked
    // against the roman buffer as typed; a snippet is never
    // auto-corrected afterwards, and expanding one is not a
    // correction (no undo state is recorded for it).
    // Milestone 5 (security review O2, fixed here): the
    // sensitive-field check comes FIRST and is queried exactly
    // once per commit. A snippet trigger typed in a password
    // field must not expand, and correction must not run there
    // either — both branches below use this one `sensitive` value.
    const bool sensitive = IsSensitiveField(pContext);
    std::wstring text;
    std::wstring expanded = (_snippetsEnabled && !sensitive && _expansion)
        ? _expansion->ExpandTrigger(_romanBuffer) : L"";
    if (!expanded.empty()) {
        text = expanded;
        _stats.Record("snippets_expanded");
        ClearUndoState();
    } else {
        // Milestone 4: correction goes through the prediction engine
        // (CorrectWord) — undo state recorded when a word actually
        // changed.
        text = CorrectWord(_romanBuffer, sensitive);
    }
    // Remember the committed roman word for next-word prediction.
    _prevWords.push_back(_romanBuffer);
    if (_prevWords.size() > 2) _prevWords.erase(_prevWords.begin());
    return CommitTextWithSeparator(pContext, text, separator);
}

// Shared single-session commit used by word commits and by
// suggestion accepts alike: text + separator in ONE edit session
// (see the Milestone 2 ordering note in CommitBufferWithSeparator).
HRESULT TextService::CommitTextWithSeparator(ITfContext* pContext, const std::wstring& text,
                                             const std::wstring& separator) {
    if (!pContext) return S_OK;
    // Milestone 5: smart punctuation applies to the committed word
    // (not the separator) when enabled — never in a sensitive field,
    // which CorrectWord already guarded for the word itself; the
    // snippet path above also passes through here, and curling a
    // quote inside a snippet expansion is the intended behaviour.
    std::wstring committed = text;
    if (_smartPunctuation && _expansion)
        committed = TextExpansion::SmartPunctuation(
            committed, _language == InputLanguage::Bengali);
    std::wstring full = committed + separator;
    _romanBuffer.clear();
    _suggestions.clear();
    _suggestionIndex = 0;
    _stats.Record("words_typed");
    EditSession* pSession = new EditSession(this, pContext,
        EditSession::Op::CommitText, full);
    HRESULT hrSession = S_OK;
    HRESULT hr = pContext->RequestEditSession(_tfClientId, pSession, TF_ES_ASYNCDONTCARE, &hrSession);
    pSession->Release();
    if (_pContext) { _pContext->Release(); _pContext = nullptr; }
    _stats.Save(); // the settings app reads this file live
    // Milestone 5: after a word is committed, offer next-word
    // candidates in the bar (Tab after a space accepts one).
    RefreshNextWordSuggestions();
    ShowSuggestionBar(pContext);
    return hr;
}

// --- Milestone 4: prediction wiring -----------------------------------------
void TextService::ClearUndoState() {
    _undoAvailable = false;
    _undoOriginal.clear();
    _undoCorrectedLength = 0;
}

void TextService::RefreshSuggestions() {
    _suggestions.clear();
    _suggestionIndex = 0;
    if (!_predictionEnabled || !_prediction || _romanBuffer.empty()) {
        _barModel.Hide();
        return;
    }
    const bool bengali = _language == InputLanguage::Bengali;
    // 1. The transliteration / correction candidate first, so the
    //    user always sees what the buffer itself would commit as.
    std::wstring first = TransliterateBuffer();
    if (!first.empty()) _suggestions.push_back(first);
    // 2. Completions from the prediction engine (personal dictionary
    //    first, then frequency), de-duplicated against #1.
    std::vector<std::wstring> completions =
        _prediction->SuggestCompletion(_romanBuffer, bengali, 5);
    for (const auto& c : completions) {
        if (_suggestions.size() >= 5) break;
        if (std::find(_suggestions.begin(), _suggestions.end(), c) == _suggestions.end())
            _suggestions.push_back(c);
    }
    // Milestone 5: feed the suggestion-bar model with the same list
    // (plus next-word candidates when the buffer is empty — that
    // case is handled by RefreshNextWordSuggestions instead).
    // "Suggestions shown" counts a newly visible list, not every
    // keystroke that rebuilds the same list.
    const bool wasVisible = _barModel.IsVisible();
    const std::vector<std::wstring> prev = _barModel.Candidates();
    _barModel.SetCandidates(_suggestions);
    if (_barModel.IsVisible() && (!wasVisible || _barModel.Candidates() != prev))
        _stats.Record("suggestions_shown");
}

void TextService::RefreshNextWordSuggestions() {
    _suggestions.clear();
    _suggestionIndex = 0;
    if (!_predictionEnabled || !_prediction || _prevWords.empty()) {
        _barModel.Hide();
        return;
    }
    _suggestions = _prediction->SuggestNext(
        _prevWords, _language == InputLanguage::Bengali, 5);
    const bool wasVisible = _barModel.IsVisible();
    const std::vector<std::wstring> prev = _barModel.Candidates();
    _barModel.SetCandidates(_suggestions);
    if (_barModel.IsVisible() && (!wasVisible || _barModel.Candidates() != prev))
        _stats.Record("suggestions_shown");
}

void TextService::ShowSuggestionBar(ITfContext* pContext) {
    if (!_barModel.IsVisible() || _barModel.Candidates().empty()) {
        HideSuggestionBar();
        return;
    }
    if (!_suggestionBar) {
        _suggestionBar = std::make_unique<SuggestionBar>();
        // If the window cannot be created, typing still works —
        // Tab / Ctrl+1..5 accept from the (invisible) list.
        _suggestionBar->Create();
    }
    if (!_suggestionBar) return;
    // Milestone 6: ask TSF for the exact caret rectangle (async
    // read session — it lands in _caretRect for the NEXT show),
    // and use the last exact rectangle when we have one.
    RequestCaretRect(pContext);
    if (_caretRectValid) {
        POINT pt = {_caretRect.left, _caretRect.top};
        _suggestionBar->ShowAtPosition(_barModel.Candidates(),
                                       _barModel.SelectedIndex(), pt);
    } else {
        _suggestionBar->Show(pContext, _barModel.Candidates(),
                             _barModel.SelectedIndex());
    }
}

void TextService::RequestCaretRect(ITfContext* pContext) {
    if (!pContext) return;
    EditSession* pSession = new EditSession(this, pContext,
                                            EditSession::Op::QueryCaretRect, L"");
    HRESULT hrSession = S_OK;
    HRESULT hr = pContext->RequestEditSession(_tfClientId, pSession,
                                              TF_ES_READ | TF_ES_ASYNCDONTCARE,
                                              &hrSession);
    if (FAILED(hr)) {
        // The session object is owned by TSF once requested; on a
        // failed request TSF does not take it — release it here.
        // (Same ownership rule as the other RequestEditSession
        // call sites in this file.)
        pSession->Release();
    }
}

void TextService::HideSuggestionBar() {
    if (_suggestionBar) _suggestionBar->Hide();
    _barModel.Hide();
    _caretRectValid = false; // the caret moved on; do not reuse it
}

void TextService::MoveSuggestionSelection(int delta) {
    if (!_barModel.IsVisible()) return;
    if (delta > 0) _barModel.MoveDown();
    else _barModel.MoveUp();
    _suggestionIndex = _barModel.SelectedIndex();
}

HRESULT TextService::AcceptSelectedSuggestion(ITfContext* pContext) {
    if (!_barModel.IsVisible()) return S_OK;
    return AcceptSuggestion(pContext, _barModel.SelectedIndex());
}

std::wstring TextService::CorrectWord(const std::wstring& roman, bool sensitive) {
    if (roman.empty()) return L"";
    const bool bengali = _language == InputLanguage::Bengali;
    if (!_correctionEnabled || sensitive) {
        // Correction off or sensitive field: commit the plain
        // transliteration / roman text, and record no undo state.
        ClearUndoState();
        return TransliterateBuffer();
    }
    if (bengali) {
        // Bengali "correction" IS the transliteration itself — there
        // is no separate corrected form to undo, so no undo state.
        ClearUndoState();
        return _phonetic->TransliterateWord(roman);
    }
    // English: the prediction engine applies the corrections table
    // (taim -> Time, tiem -> time, teh -> the, ...).
    Correction result = _prediction->Correct(roman, false, false);
    if (result.changed) {
        // Record the undo state: the original as typed, and the
        // length of the committed (corrected) text so the
        // ReplaceLastWord session can find it again.
        _undoAvailable = true;
        _undoOriginal = result.original;
        _undoCorrectedLength = result.output.size();
        // Milestone 5: a correction that actually changed a word.
        _stats.Record("corrections_made");
    } else {
        ClearUndoState();
    }
    return result.output;
}

HRESULT TextService::AcceptSuggestion(ITfContext* pContext, size_t index) {
    if (!pContext || index >= _suggestions.size() || _romanBuffer.empty()) return S_OK;
    std::wstring chosen = _suggestions[index];
    std::wstring roman = _romanBuffer;
    // Accepting is the user's explicit approval: learn the word so
    // it ranks higher next time (personal dictionary, persisted by
    // the prediction engine when a file path was given).
    // Milestone 5: learning is gated by the "Learn from my typing"
    // setting — when it is off, accepting still works, but nothing
    // is learned and nothing is recorded as learned.
    if (_learnFromTyping && _prediction) {
        _prediction->LearnWord(roman, _language == InputLanguage::Bengali);
        _stats.Record("words_learned");
    }
    _stats.Record("predictions_accepted");
    _prevWords.push_back(roman);
    if (_prevWords.size() > 2) _prevWords.erase(_prevWords.begin());
    ClearUndoState(); // an accepted suggestion is not a correction
    return CommitTextWithSeparator(pContext, chosen, L" ");
}

HRESULT TextService::UndoLastCorrection(ITfContext* pContext) {
    if (!pContext || !_undoAvailable) return S_OK;
    // Keep the engine's own undo record in sync (it clears after use).
    if (_prediction) _prediction->UndoLast();
    _replaceLength = _undoCorrectedLength;
    std::wstring original = _undoOriginal;
    ClearUndoState();
    EditSession* pSession = new EditSession(this, pContext,
        EditSession::Op::ReplaceLastWord, original);
    HRESULT hrSession = S_OK;
    HRESULT hr = pContext->RequestEditSession(_tfClientId, pSession, TF_ES_ASYNCDONTCARE, &hrSession);
    pSession->Release();
    return hr;
}

HRESULT TextService::InsertCommittedText(ITfContext* pContext, const std::wstring& text) {
    if (!pContext || text.empty()) return S_OK;
    EditSession* pSession = new EditSession(this, pContext,
        EditSession::Op::CommitText, text);
    HRESULT hrSession = S_OK;
    HRESULT hr = pContext->RequestEditSession(_tfClientId, pSession, TF_ES_ASYNCDONTCARE, &hrSession);
    pSession->Release();
    return hr;
}

// Runs inside the edit session, on TSF's edit thread, with a valid
// cookie. This is the only place that touches the document.
// op: 0 = update composition, 1 = commit text, 2 = cancel composition,
// 3 = replace the last committed word (undo of an auto-correction).
HRESULT TextService::DoEdit(TfEditCookie ec, ITfContext* pContext,
                            int op, const std::wstring& text) {
    if (!pContext) return E_FAIL;
    if (op == 4) { // QueryCaretRect (Milestone 6): exact caret
        // rectangle for the suggestion bar. Read-only: no text is
        // changed. GetTextExt returns screen coordinates.
        ITfRange* pRange = nullptr;
        TF_SELECTION sel = {};
        ULONG fetched = 0;
        HRESULT hr = pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &sel, &fetched);
        if (FAILED(hr) || fetched == 0) return E_FAIL;
        pRange = sel.range;
        ITfContextView* pView = nullptr;
        hr = pContext->GetActiveView(&pView);
        if (SUCCEEDED(hr) && pView) {
            RECT rect = {};
            BOOL clipped = FALSE;
            hr = pView->GetTextExt(ec, pRange, &rect, &clipped);
            if (SUCCEEDED(hr)) {
                _caretRect = rect;
                _caretRectValid = true;
            }
            pView->Release();
        }
        pRange->Release();
        return hr;
    }
    if (op == 2) { // CancelComposition
        if (_pComposition) {
            _pComposition->EndComposition(ec);
            _pComposition->Release();
            _pComposition = nullptr;
        }
        return S_OK;
    }
    if (op == 3) { // ReplaceLastWord (Ctrl+Z undo of a correction)
        // The caret sits just after the committed word (plus the
        // separator that followed it). Move the selection start back
        // over the separator (1 char) plus the corrected word, then
        // replace that span with the original text. _replaceLength
        // was set by UndoLastCorrection just before this session.
        // NOTE: this path is Windows-only and NOT TESTED yet — the
        // acceptance checklist covers Ctrl+Z explicitly.
        ITfRange* pRange = nullptr;
        TF_SELECTION sel = {};
        ULONG fetched = 0;
        HRESULT hr = pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &sel, &fetched);
        if (FAILED(hr) || fetched == 0) return E_FAIL;
        pRange = sel.range;
        LONG moved = 0;
        LONG back = static_cast<LONG>(_replaceLength) + 1; // word + separator
        hr = pRange->ShiftStart(ec, -back, &moved, nullptr);
        if (SUCCEEDED(hr)) {
            hr = pRange->SetText(ec, 0, text.c_str(), static_cast<LONG>(text.size()));
            // Leave the caret after the restored word.
            pRange->Collapse(ec, TF_ANCHOR_END);
        }
        pRange->Release();
        return hr;
    }
    // Get the insertion point (current selection, collapsed).
    ITfRange* pRange = nullptr;
    TF_SELECTION sel = {};
    ULONG fetched = 0;
    HRESULT hr = pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &sel, &fetched);
    if (FAILED(hr) || fetched == 0) return E_FAIL;
    pRange = sel.range;
    if (!_pComposition) {
        // NOTE (Phase 3, Milestone 3 — mingw cross-compile found this):
        // ITfContext has NO StartComposition method in either SDK;
        // compositions are started through ITfContextComposition,
        // obtained by QueryInterface on the context. The old direct
        // call would not compile on MSVC either.
        ITfContextComposition* pContextComp = nullptr;
        hr = pContext->QueryInterface(IID_ITfContextComposition,
                                      (void**)&pContextComp);
        if (SUCCEEDED(hr)) {
            hr = pContextComp->StartComposition(ec, pRange, this,
                                                &_pComposition);
            pContextComp->Release();
        }
        if (FAILED(hr)) { pRange->Release(); return hr; }
    }
    if (op == 0) { // UpdateComposition
        ITfRange* pCompRange = nullptr;
        hr = _pComposition->GetRange(&pCompRange);
        if (SUCCEEDED(hr)) {
            hr = pCompRange->SetText(ec, 0, text.c_str(), static_cast<LONG>(text.size()));
            pCompRange->Release();
        }
    } else { // CommitText (op == 1)
        ITfRange* pCompRange = nullptr;
        hr = _pComposition->GetRange(&pCompRange);
        if (SUCCEEDED(hr)) {
            hr = pCompRange->SetText(ec, 0, text.c_str(), static_cast<LONG>(text.size()));
            pCompRange->Release();
        }
        _pComposition->EndComposition(ec);
        _pComposition->Release();
        _pComposition = nullptr;
    }
    pRange->Release();
    return S_OK;
}

// --- Helpers ------------------------------------------------------------------
std::wstring TextService::TransliterateBuffer() const {
    if (_language == InputLanguage::English) {
        // English mode: show the roman text as typed; correction
        // happens on commit, not while composing.
        return _romanBuffer;
    }
    return _phonetic->TransliterateWord(_romanBuffer);
}

bool TextService::IsSensitiveInputScope(long scope) {
    // InputScope values (inputscope.h, current enum as shipped in the
    // Windows 10 SDK). Correction must never run in any of these: a
    // password/PIN, a private field, a URL, an e-mail address, a
    // login name, a file path/name, or a telephone number.
    // Everything else (IS_DEFAULT, IS_SEARCH, IS_NAME_OR_PHONENUMBER,
    // IS_TEXT, IS_CHAT, ...) is correctable.
    // NOTE (Phase 3, Milestone 3 — mingw cross-compile found this):
    // the old code used IS_EMAIL_SNN, IS_FILE_FULL_PATH,
    // IS_FILE_PATTERN and IS_TELEPHONE. Those names do not exist in
    // the current InputScope enum (they are from a retired version);
    // they would not compile on MSVC either. The current names below
    // are the replacements; IS_FILE_PATTERN has no equivalent and
    // is dropped (file paths are covered by FULLFILEPATH/FILENAME).
    switch (static_cast<InputScope>(scope)) {
    case IS_PASSWORD:
    case IS_PRIVATE:
    case IS_URL:
    case IS_EMAIL_USERNAME:
    case IS_EMAIL_SMTPEMAILADDRESS:
    case IS_EMAILNAME_OR_ADDRESS:
    case IS_LOGINNAME:
    case IS_FILE_FULLFILEPATH:
    case IS_FILE_FILENAME:
    case IS_TELEPHONE_FULLTELEPHONENUMBER:
    case IS_TELEPHONE_COUNTRYCODE:
    case IS_TELEPHONE_AREACODE:
    case IS_TELEPHONE_LOCALNUMBER:
        return true;
    default:
        return false;
    }
}

bool TextService::IsSensitiveField(ITfContext* pContext) {
    // Definitive check (Milestone 2): query ITfInputScope directly on
    // the context. Unlike GetSelection, this query needs NO edit
    // cookie — the Milestone 1 comment claiming otherwise was wrong,
    // and that is why v1 returned false here. Querying the scope is a
    // read-only COM query, not a document edit.
    //
    // Conservative fallback, by design: if the context is null, the
    // host does not expose ITfInputScope (plain Notepad does not), or
    // GetInputScopes fails, return TRUE — treat the field as sensitive
    // and skip auto-correction (and, in v2, learning). Typing itself
    // is never blocked by this function; only correction is skipped.
    // Consequence to be aware of on Windows testing: in hosts with no
    // input scope, English auto-correction will not run. That is the
    // safe trade-off for v1; a whitelist for known plain-text hosts
    // may be added in Phase 3 only after the Windows tests show which
    // hosts report which scopes (see PROJECT_STATUS.md).
    if (!pContext) return true;
    ITfInputScope* pScope = nullptr;
    HRESULT hr = pContext->QueryInterface(IID_ITfInputScope, (void**)&pScope);
    if (FAILED(hr) || !pScope) return true;
    InputScope* pScopes = nullptr;
    UINT count = 0;
    hr = pScope->GetInputScopes(&pScopes, &count);
    if (FAILED(hr)) { pScope->Release(); return true; }
    bool sensitive = false;
    for (UINT i = 0; i < count; ++i) {
        if (IsSensitiveInputScope(static_cast<long>(pScopes[i]))) {
            sensitive = true;
            break;
        }
    }
    if (pScopes) CoTaskMemFree(pScopes);
    pScope->Release();
    return sensitive;
}

void TextService::ReloadSettings() {
    if (_settingsPath.empty()) return;
    // NOTE (Milestone 6 cross-compile): std::ifstream has no
    // std::wstring constructor in mingw's libstdc++ (MSVC's does),
    // so convert the path to UTF-8 narrow first. This also
    // compiles on MSVC.
    std::ifstream in(NarrowUtf8(_settingsPath));
    if (!in) return; // no settings file yet: keep current values
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string json = ss.str();
    bool b = false;
    long long n = 0;
    std::string str;
    if (FindJsonString(json, "Language", str)) {
        if (str == "en") _language = InputLanguage::English;
        else if (str == "bn") _language = InputLanguage::Bengali;
    }
    if (FindJsonBool(json, "PredictionEnabled", b)) _predictionEnabled = b;
    if (FindJsonBool(json, "CorrectionEnabled", b)) _correctionEnabled = b;
    if (FindJsonBool(json, "LearnFromTyping", b)) _learnFromTyping = b;
    if (FindJsonBool(json, "SmartPunctuation", b)) _smartPunctuation = b;
    if (FindJsonBool(json, "SnippetsEnabled", b)) _snippetsEnabled = b;
    if (FindJsonBool(json, "ClipboardEnabled", b)) _clipboardEnabled = b;
    if (FindJsonInt(json, "ClipboardMaxItems", n) && n > 0)
        _clipboardMaxItems = static_cast<size_t>(n);
    if (FindJsonInt(json, "ClipboardRetentionDays", n) && n > 0)
        _clipboardRetentionDays = static_cast<int>(n);
    // Milestone 7 — voice typing. Confidence is stored as an
    // integer percent (0-100) in settings.json because the minimal
    // reader above parses integers only. The microphone is never
    // started here: it starts only on the voice shortcut, so
    // turning voice on in the settings app arms it but does not
    // listen. If the recogniser is running and the language
    // changed, restart it with the new one; if voice was turned
    // off while listening, stop it.
    const bool wasListening = _voiceListening;
    const std::wstring prevVoiceLang = _voiceLanguage;
    if (FindJsonBool(json, "VoiceEnabled", b)) _voiceEnabled = b;
    if (FindJsonString(json, "VoiceLanguage", str)) {
        if (str == "bn" || str == "en" || str == "auto")
            _voiceLanguage = std::wstring(str.begin(), str.end());
    }
    if (FindJsonString(json, "VoiceBackend", str)) {
        if (str == "windows" || str == "cloud")
            _voiceBackend = std::wstring(str.begin(), str.end());
    }
    if (FindJsonInt(json, "VoiceMinConfidencePercent", n) && n >= 0 && n <= 100)
        _voiceMinConfidence = static_cast<double>(n) / 100.0;
    if (FindJsonBool(json, "VoicePushToTalk", b)) _voicePushToTalk = b;
    if (FindJsonString(json, "VoiceShortcut", str)) {
        WPARAM vk = 0; bool c = false, s = false, a = false;
        if (ParseShortcut(str, vk, c, s, a)) {
            _voiceShortcutVk = vk;
            _voiceShortcutCtrl = c;
            _voiceShortcutShift = s;
            _voiceShortcutAlt = a;
        }
        // Unparsable: keep the previous shortcut (never half-applied).
    }
    {
        VoiceConfig vc;
        vc.enabled = _voiceEnabled;
        vc.language = _voiceLanguage;
        vc.backend = _voiceBackend;
        vc.minConfidence = _voiceMinConfidence;
        vc.pushToTalk = _voicePushToTalk;
        _voiceEngine = std::make_unique<VoiceTypingEngine>(vc);
    }
    if (wasListening && !_voiceEnabled) {
        StopVoiceTyping();
    } else if (wasListening && prevVoiceLang != _voiceLanguage) {
        StopVoiceTyping();
        StartVoiceTyping();
    }
    // Remember the timestamp so ReloadSettingsIfChanged can tell a
    // later save apart from this one.
    WIN32_FILE_ATTRIBUTE_DATA attr = {};
    if (GetFileAttributesExW(_settingsPath.c_str(), GetFileExInfoStandard, &attr)) {
        _settingsMtime = attr.ftLastWriteTime;
        _settingsMtimeValid = true;
    }
}

void TextService::ReloadSettingsIfChanged() {
    if (_settingsPath.empty()) return;
    WIN32_FILE_ATTRIBUTE_DATA attr = {};
    if (!GetFileAttributesExW(_settingsPath.c_str(), GetFileExInfoStandard, &attr))
        return;
    if (_settingsMtimeValid &&
        std::memcmp(&_settingsMtime, &attr.ftLastWriteTime, sizeof(FILETIME)) == 0)
        return; // unchanged since the last load
    ReloadSettings();
}

void TextService::OnClipboardText(const std::string& text, const std::string& kind) {
    if (!_clipboardEnabled || !_clipboard) return;
    // Sensitivity limit, stated honestly (see docs/PRIVACY.md):
    // a clipboard listener is NOT told which field the copy came
    // from, so when KeyFlow has no live context (_pContext is
    // null — the usual case for a copy in another app) there is no
    // field to check and the item is stored. The exclusion DOES
    // apply when the user copies while KeyFlow has focus in a
    // sensitive field, and the user can disable history or clear
    // it at any time. Never block the copy itself — only storage.
    bool sensitive = _pContext ? IsSensitiveField(_pContext) : false;
    if (!ClipboardManager::ShouldStore(text, kind, sensitive)) return;
    int64_t id = _clipboard->Add(text, kind, "General", sensitive);
    if (id < 0) return;
    int64_t now = static_cast<int64_t>(
        std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count());
    _clipboard->Purge(_clipboardRetentionDays, now);
    _clipboard->EnforceMax(_clipboardMaxItems);
}

void TextService::SetLanguage(InputLanguage lang) {
    _language = lang;
    HideSuggestionBar(); // suggestions belong to the old language
}

// --- Milestone 7: voice typing ----------------------------------------------
// The microphone is never started automatically (not on Activate,
// not on a settings reload) — only by the voice shortcut, so the
// user always knows when listening starts. "auto" language follows
// the current input language at start time.
bool TextService::IsVoiceShortcut(WPARAM wParam) const {
    if (wParam != _voiceShortcutVk) return false;
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
    return ctrl == _voiceShortcutCtrl && shift == _voiceShortcutShift &&
           alt == _voiceShortcutAlt;
}

void TextService::StartVoiceTyping() {
    if (_voiceListening) return;
    if (!_voiceEnabled) {
        _voiceLastError = L"Voice typing is disabled in settings.";
        return;
    }
    if (_voiceBackend != L"windows") {
        _voiceLastError = L"Cloud speech is not implemented in this "
                          L"build — use the Windows built-in backend.";
        return;
    }
    const std::wstring recogLang = (_voiceLanguage == L"auto")
        ? (_language == InputLanguage::Bengali ? L"bn" : L"en")
        : _voiceLanguage;
    if (!_voiceWin) _voiceWin = std::make_unique<VoiceTypingWin>();
    if (!_voiceWin->SetLanguage(recogLang)) {
        _voiceLastError = _voiceWin->LastError();
        return;
    }
    _voiceWin->SetResultCallback(
        [this](const std::wstring& text, double confidence, bool interim) {
            OnVoiceResult(text, confidence, interim);
        });
    if (!_voiceWin->Start()) {
        _voiceLastError = _voiceWin->LastError();
        return;
    }
    _voiceListening = true;
    _voiceLastError.clear();
}

void TextService::StopVoiceTyping() {
    if (_voiceWin) _voiceWin->Stop();
    _voiceListening = false;
}

void TextService::OnVoiceResult(const std::wstring& text, double confidence, bool interim) {
    // Runs on a SAPI-owned thread (see VoiceTypingWin.h). It must
    // never call TSF synchronously and never touch _stats, the
    // suggestion bar or _romanBuffer from here — those live on the
    // TSF thread. InsertCommittedText requests an ASYNCDONTCARE
    // edit session, which is the safe call from this thread; the
    // actual insertion runs later on TSF's edit thread. Dictated
    // words are therefore NOT counted in statistics (honest limit,
    // see docs/VOICE_TYPING.md).
    if (!_voiceListening || !_voiceEngine) return;
    // A composition is in progress: do not clobber the typing.
    // The user finishes or cancels the word, then dictates.
    if (!_romanBuffer.empty()) return;
    ITfContext* pCtx = nullptr;
    EnterCriticalSection(&_voiceLock);
    pCtx = _pVoiceContext;
    if (pCtx) pCtx->AddRef();
    LeaveCriticalSection(&_voiceLock);
    if (!pCtx) return; // no focused field: nothing to dictate into
    const bool sensitive = IsSensitiveField(pCtx);
    VoiceRecognition rec;
    rec.text = text;
    rec.confidence = confidence;
    rec.language = (_voiceLanguage == L"auto")
        ? (_language == InputLanguage::Bengali ? L"bn" : L"en")
        : _voiceLanguage;
    rec.backend = L"windows";
    rec.interim = interim;
    VoiceOutcome outcome = _voiceEngine->ProcessResult(
        rec, sensitive, _language == InputLanguage::Bengali);
    if (outcome.accepted) {
        InsertCommittedText(pCtx, outcome.insertText);
    } else {
        // Surfaced on the Voice page in a later milestone (no live
        // IPC in v1); the rejection itself is the behaviour — a
        // low-confidence or sensitive-field result is dropped, not
        // inserted.
        _voiceLastError = outcome.reason;
    }
    pCtx->Release();
}

std::vector<Suggestion> TextService::GetSuggestionsFor(const std::wstring& roman) const {
    return _phonetic->Suggest(roman, _language == InputLanguage::Bengali);
}

// --- Class factory --------------------------------------------------------------
STDMETHODIMP ClassFactory::QueryInterface(REFIID riid, void** ppvObj) {
    if (!ppvObj) return E_INVALIDARG;
    *ppvObj = nullptr;
    if (riid == IID_IUnknown || riid == IID_IClassFactory) {
        *ppvObj = static_cast<IClassFactory*>(this);
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}
STDMETHODIMP_(ULONG) ClassFactory::AddRef() { return ++_refCount; }
STDMETHODIMP_(ULONG) ClassFactory::Release() {
    ULONG r = --_refCount;
    if (r == 0) delete this;
    return r;
}
STDMETHODIMP ClassFactory::CreateInstance(IUnknown* pUnkOuter, REFIID riid, void** ppvObj) {
    if (pUnkOuter) return CLASS_E_NOAGGREGATION;
    TextService* pSvc = new TextService();
    HRESULT hr = pSvc->QueryInterface(riid, ppvObj);
    pSvc->Release();
    return hr;
}
STDMETHODIMP ClassFactory::LockServer(BOOL fLock) {
    if (fLock) KeyFlowDllAddRef();
    else KeyFlowDllRelease();
    return S_OK;
}

} // namespace KeyFlow

#endif // _WIN32
