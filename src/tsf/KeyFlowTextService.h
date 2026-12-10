// KeyFlowTextService.h — KeyFlow native TSF text service (Windows-only).
//
// This file is Windows-only: it includes <msctf.h> and COM interfaces
// that exist only in the Windows SDK. It CANNOT be compiled on Linux.
// It is delivered as real, complete source for the user's Windows 10 PC
// (see build/WINDOWS_BUILD.md). Status: code-complete, NOT tested on
// Windows — see PROJECT_STATUS.md. Never mark it "complete" until the
// acceptance checklist in tests/acceptance-checklist.md passes there.
#pragma once

// ---------------------------------------------------------------------------
// WINDOWS-ONLY: the entire file below requires the Windows SDK + MSVC.
// ---------------------------------------------------------------------------
#ifdef _WIN32

#include <windows.h>
#include <msctf.h>
#include <string>
#include <vector>
#include <memory>

#include "ClipboardManager.h"
#include "ClipboardMonitor.h"
#include "DpapiCrypto.h"
#include "PhoneticEngine.h"
#include "PredictionEngine.h"
#include "SuggestionBar.h"
#include "SuggestionBarModel.h"
#include "Statistics.h"
#include "TextExpansion.h"
#include "VoiceTyping.h"
#include "VoiceTypingWin.h"

// TF_CLIENTID_NULL is defined in the MSVC Windows SDK's msctf.h but
// missing from mingw-w64's msctf.h (found by the Phase 3 cross-compile).
// Guarded define: harmless on MSVC (already defined there), required
// for mingw. Value 0 is the documented null client id.
#ifndef TF_CLIENTID_NULL
#define TF_CLIENTID_NULL ((TfClientId)0)
#endif

// {03C06D6B-BD4E-4DE3-81FA-12EAFF0CAFDE} — real GUID, generated
// 2026-12-07 (Phase 1, Milestone 2) with uuid4. Do NOT regenerate
// it: the same CLSID must be used in DllMain.cpp registration and
// in any already-installed copy. Regenerate ONLY for a completely
// fresh product identity (new AppId + new profile GUIDs too), and
// record the new values in build/WINDOWS_BUILD.md.
static const GUID CLSID_KeyFlowTextService =
    { 0x03C06D6B, 0xBD4E, 0x4DE3, { 0x81, 0xFA, 0x12, 0xEA, 0xFF, 0x0C, 0xAF, 0xDE } };

// Language profiles: Bengali (bn, 0x0445) and English (en-US, 0x0409).
// Literal LANGIDs are used deliberately: LANG_BENGALI is only defined
// in newer Windows SDKs, and a literal keeps the build working on the
// Windows 10 SDK (10.0.19041.0) named in build/WINDOWS_BUILD.md.
static const LANGID LANGID_BENGALI = 0x0445;
static const LANGID LANGID_ENGLISH_US = 0x0409;

namespace KeyFlow {

// Current input language for this thread's text service instance.
enum class InputLanguage { Bengali, English };

// A candidate shown in the suggestion bar.
// NOTE (Phase 3, Milestone 3 — mingw cross-compile found this): an
// earlier copy of this struct lived here AND in PhoneticEngine.h,
// which is a redefinition error on any compiler. The single definition
// is in PhoneticEngine.h (text + isCorrection); `display` was never
// used anywhere, so it is gone, not moved.

// The TSF text service. Implements the minimum real surface a TIP needs:
//   ITfTextInputProcessor  — activation / deactivation by TSF
//   ITfThreadMgrEventSink  — thread-manager lifetime events
//   ITfKeyEventSink        — physical keystrokes (OnKeyDown / OnKeyUp)
//   ITfCompositionSink     — composition start / end (for Bengali
//                            combining characters and juktakkhor)
//   ITfLanguageProfileNotifySink — language-profile changes
//
// Design notes (see docs/ARCHITECTURE.md for the full reasoning):
//  * One composition per edit session. Bengali output is committed
//    through ITfComposition::EndComposition only when the user accepts
//    (space / punctuation / suggestion accept) or cancels (Esc).
//  * Backspace deletes ONE logical Bengali character: the composition
//    buffer holds the roman keystrokes, so deleting the last roman
//    keystroke and re-transliterating gives correct behaviour for
//    combining characters instead of leaving a half-letter behind.
//  * Auto-correction never runs in password / sensitive fields: the
//    service queries the document's input scope (ITfInputScope) and
//    skips correction when it reports a password or private scope.
//  * No typing data leaves the process. The phonetic engine is local
//    and offline; there is no network call anywhere in this component.
class TextService : public ITfTextInputProcessor,
                     public ITfThreadMgrEventSink,
                     public ITfKeyEventSink,
                     public ITfCompositionSink {
public:
    TextService();
    virtual ~TextService();

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

    // ITfTextInputProcessor
    STDMETHODIMP Activate(ITfThreadMgr* pThreadMgr, TfClientId tfClientId) override;
    STDMETHODIMP Deactivate() override;

    // ITfThreadMgrEventSink
    STDMETHODIMP OnInitDocumentMgr(ITfDocumentMgr* pDocMgr) override;
    STDMETHODIMP OnUninitDocumentMgr(ITfDocumentMgr* pDocMgr) override;
    STDMETHODIMP OnSetFocus(ITfDocumentMgr* pDocMgrFocus, ITfDocumentMgr* pDocMgrPrevFocus) override;
    STDMETHODIMP OnPushContext(ITfContext* pContext) override;
    STDMETHODIMP OnPopContext(ITfContext* pContext) override;

    // ITfKeyEventSink
    STDMETHODIMP OnSetFocus(BOOL fForeground) override;
    STDMETHODIMP OnTestKeyDown(ITfContext* pContext, WPARAM wParam, LPARAM lParam, BOOL* pfEaten) override;
    STDMETHODIMP OnKeyDown(ITfContext* pContext, WPARAM wParam, LPARAM lParam, BOOL* pfEaten) override;
    STDMETHODIMP OnTestKeyUp(ITfContext* pContext, WPARAM wParam, LPARAM lParam, BOOL* pfEaten) override;
    STDMETHODIMP OnKeyUp(ITfContext* pContext, WPARAM wParam, LPARAM lParam, BOOL* pfEaten) override;
    STDMETHODIMP OnPreservedKey(ITfContext* pContext, REFGUID rguid, BOOL* pfEaten) override;

    // ITfCompositionSink
    STDMETHODIMP OnCompositionTerminated(TfEditCookie ecWrite, ITfComposition* pComposition) override;

    // KeyFlow-specific (called by the settings app through a private
    // COM-free IPC channel in v1; the settings app writes the same
    // JSON config the service reads on Activate).
    void SetLanguage(InputLanguage lang);
    InputLanguage GetLanguage() const { return _language; }
    void SetCorrectionEnabled(bool enabled) { _correctionEnabled = enabled; }
    void SetPredictionEnabled(bool enabled) { _predictionEnabled = enabled; }
    // Milestone 5 — Phase 8/9 settings the service honours.
    // Learning is gated: AcceptSuggestion only calls LearnWord
    // when _learnFromTyping is true (settings: "Learn from my
    // typing"). Smart punctuation and snippets are off by default
    // in v1 and are enabled from the settings app.
    void SetLearnFromTyping(bool enabled) { _learnFromTyping = enabled; }
    void SetSmartPunctuationEnabled(bool enabled) { _smartPunctuation = enabled; }
    void SetSnippetsEnabled(bool enabled) { _snippetsEnabled = enabled; }
    std::vector<Suggestion> GetSuggestionsFor(const std::wstring& roman) const;

    // Phase 3/4, Milestone 4 — prediction wiring. The live suggestion
    // list for the current composition buffer, best first (at most 5,
    // the settings app's default MaxSuggestions). Refreshed after
    // every keystroke that changes _romanBuffer. Empty when prediction
    // is off or the buffer is empty. The settings app has no live
    // suggestion bar yet — this list is what that bar will display,
    // and Tab / Ctrl+1..5 accept from it (see OnKeyDown).
    const std::vector<std::wstring>& GetCurrentSuggestions() const { return _suggestions; }
    // Accept suggestion [index] from the live list: commits it (plus
    // a trailing space, as a word commit does) and learns the word,
    // because accepting is the user's explicit approval.
    HRESULT AcceptSuggestion(ITfContext* pContext, size_t index);
    // Undo the last auto-correction, if one was just committed and
    // nothing has been typed since. Returns S_OK in all cases (a
    // missing undo is not an error — there is simply nothing to do).
    HRESULT UndoLastCorrection(ITfContext* pContext);

    // Runs inside an ITfEditSession, on TSF's edit thread, with a valid
    // cookie. op: 0 = update composition text, 1 = commit text,
    // 2 = cancel composition, 3 = replace the last committed word
    // (undo of an auto-correction; _replaceLength holds how many
    // characters back from the caret to replace), 4 = query the
    // caret rectangle (Milestone 6: exact suggestion-bar position —
    // stores it in _caretRect, no text change). (An int is used
    // here instead of the EditSession::Op enum because the edit-session
    // class lives in the .cpp file; the values are documented in
    // KeyFlowTextService.cpp.)
    HRESULT DoEdit(TfEditCookie ec, ITfContext* pContext, int op,
                   const std::wstring& text);

    // Milestone 6 — settings watcher (Known issue #19, fixed):
    // re-reads %AppData%\KeyFlow\settings.json on Activate and
    // whenever its timestamp changes (checked on focus), so a
    // change in the settings app takes effect without restarting
    // the IME. Only the keys the service honours are applied;
    // a missing or corrupt file keeps the current values.
    void ReloadSettings();
    void ReloadSettingsIfChanged();
    // Milestone 6 — clipboard monitor callback: a copy observed by
    // ClipboardMonitor. Applies the store rules (sensitive/empty
    // exclusion, retention, max items). See the .cpp for the
    // sensitivity limit when no live context exists.
    void OnClipboardText(const std::string& text, const std::string& kind);

    // Milestone 7 — voice typing (see docs/VOICE_TYPING.md).
    // The microphone is NEVER started automatically: StartVoiceTyping
    // runs only when the user presses the voice shortcut
    // (Ctrl+Shift+D by default) in the focused app. Push-to-talk
    // (the default) listens only while the shortcut is held;
    // with push-to-talk off, the same shortcut toggles listening.
    // OnVoiceResult runs on a SAPI-owned thread and inserts through
    // the async edit session only (see the .cpp) — it never calls
    // TSF synchronously and never touches the suggestion bar,
    // statistics or the composition buffer from that thread.
    // VoiceLastError is the last start / recognition failure; the
    // settings app has no live IPC in v1, so it surfaces there in
    // a later milestone (same pattern as GetSuggestionsFor).
    void StartVoiceTyping();
    void StopVoiceTyping();
    bool IsVoiceListening() const { return _voiceListening; }
    const std::wstring& VoiceLastError() const { return _voiceLastError; }
    void OnVoiceResult(const std::wstring& text, double confidence, bool interim);

private:
    // Composition handling.
    HRESULT StartComposition(ITfContext* pContext);
    HRESULT EndComposition(ITfContext* pContext, bool commit);
    // Commits the current word plus a trailing separator (space or
    // newline) in ONE edit session. Milestone 2: the old space/enter
    // path requested two async sessions (commit, then insert " "),
    // whose execution order is not guaranteed — the separator could
    // land before the word. A single session cannot reorder.
    HRESULT CommitBufferWithSeparator(ITfContext* pContext, const std::wstring& separator);
    HRESULT UpdateCompositionText(ITfContext* pContext);
    HRESULT InsertCommittedText(ITfContext* pContext, const std::wstring& text);

    // Input-scope check: returns true when the focused field is a
    // password / sensitive field, in which case correction and learning
    // are skipped entirely. Implemented by querying ITfInputScope on
    // the context (no edit cookie is needed for that query).
    // CONSERVATIVE FALLBACK: when the scope cannot be determined
    // (null context, or the host does not expose ITfInputScope — e.g.
    // plain Notepad), this returns TRUE, i.e. the field is treated as
    // sensitive and correction is skipped. Typing itself is never
    // blocked, only auto-correction. This is deliberate for v1: a
    // missed correction is harmless, a correction in a password field
    // is not. See KeyFlowTextService.cpp for the scope list.
    bool IsSensitiveField(ITfContext* pContext);
    // True for InputScope values that must never be auto-corrected:
    // password, private, URL, e-mail, file path, telephone.
    static bool IsSensitiveInputScope(long scope);

    // Roman keystroke -> Bengali / English output for the current
    // composition buffer. Delegates to PhoneticEngine.
    std::wstring TransliterateBuffer() const;

    // Milestone 4 — prediction wiring helpers (all private; the
    // suggestion list is exposed read-only via GetCurrentSuggestions).
    // Rebuilds _suggestions from _romanBuffer using the prediction
    // engine (completions) merged with the phonetic transliteration
    // candidate first. No-op when prediction is off or the buffer
    // is empty. Clears _suggestionIndex to 0. Also feeds the
    // suggestion-bar model and records "suggestions_shown" when
    // the bar becomes visible with a new list.
    void RefreshSuggestions();
    // After a word is committed: offer next-word candidates from
    // _prevWords (SuggestNext) in the bar, so Tab after a space
    // accepts the predicted next word. No-op when prediction is
    // off or there is no previous word.
    void RefreshNextWordSuggestions();
    // Show / hide the on-screen candidate window for the model's
    // current list. Show is a no-op when the model is hidden.
    // Milestone 6: Show asks TSF for the exact caret rectangle
    // (RequestCaretRect, ITfContextView::GetTextExt) and positions
    // the bar with it when available; GetCaretPos (inside
    // SuggestionBar::Show) remains the fallback.
    void ShowSuggestionBar(ITfContext* pContext);
    void HideSuggestionBar();
    // Milestone 6: requests a read-only edit session that stores
    // the caret rectangle in _caretRect (op 4, see DoEdit). Async
    // by design — the rectangle is used on the NEXT show, so the
    // first show still uses the GetCaretPos fallback.
    void RequestCaretRect(ITfContext* pContext);
    // Move the bar highlight (+1 down, -1 up, wrapping) and keep
    // _suggestionIndex in sync. No-op when the bar is hidden.
    void MoveSuggestionSelection(int delta);
    // Accept the highlighted suggestion from the bar.
    HRESULT AcceptSelectedSuggestion(ITfContext* pContext);
    // Commit `text` plus a trailing separator in one edit session
    // (the shared path for word commit and suggestion accept).
    HRESULT CommitTextWithSeparator(ITfContext* pContext, const std::wstring& text,
                                    const std::wstring& separator);
    // Auto-correct one roman word through the prediction engine,
    // honouring the sensitive-field guard. Returns the corrected
    // display text and records the undo state when it changed.
    // `sensitive` must already be decided by the caller via
    // IsSensitiveField so it is queried exactly once per commit.
    std::wstring CorrectWord(const std::wstring& roman, bool sensitive);
    // Clears the undo state (called on any keystroke after a commit).
    void ClearUndoState();

    long _refCount = 1;
    ITfThreadMgr* _pThreadMgr = nullptr;
    TfClientId _tfClientId = TF_CLIENTID_NULL;
    DWORD _threadMgrSinkCookie = TF_INVALID_COOKIE;
    // No key-event-sink cookie: ITfKeystrokeMgr::AdviseKeyEventSink
    // takes no cookie in the current SDK (3 args: client id, sink,
    // foreground flag), and UnadviseKeyEventSink takes the client id.
    // An earlier draft kept a _keyEventSinkCookie here; it was dead
    // state that looked live, so it was removed in Milestone 9.

    ITfComposition* _pComposition = nullptr;
    ITfContext* _pContext = nullptr;

    // Roman keystrokes in the current composition (e.g. "taim").
    // Kept separately from the Bengali output so Backspace can delete
    // one roman keystroke and re-transliterate, instead of deleting
    // one UTF-16 code unit of a combining character.
    std::wstring _romanBuffer;

    InputLanguage _language = InputLanguage::Bengali;
    bool _correctionEnabled = true;
    bool _predictionEnabled = true;

    std::unique_ptr<PhoneticEngine> _phonetic;
    // Milestone 4: the offline prediction + correction engine. Built
    // with the default constructor (built-in tables only) — the
    // file-backed frequency / personal-dictionary tables are loaded
    // by the settings app into the same %AppData%\KeyFlow files, and
    // a future milestone will pass those paths here on Activate.
    std::unique_ptr<PredictionEngine> _prediction;

    // Live suggestion list for the current composition buffer, best
    // first (see GetCurrentSuggestions). Index of the highlighted
    // suggestion; Tab / Enter accept _suggestions[_suggestionIndex].
    // Milestone 5: the highlight is navigable — Up/Down move it
    // (see MoveSuggestionSelection) and the on-screen bar
    // (SuggestionBar) paints it. _barModel mirrors this list and
    // is the single source of truth for what the bar shows.
    std::vector<std::wstring> _suggestions;
    size_t _suggestionIndex = 0;
    SuggestionBarModel _barModel;
    // The on-screen candidate window (Windows-only, created lazily
    // on first show). Null until then; typing works without it.
    std::unique_ptr<SuggestionBar> _suggestionBar;
    // Real typing counters (Milestone 5): incremented only by real
    // events and persisted to %AppData%\KeyFlow\statistics.json,
    // which the settings app reads for its Statistics page.
    Statistics _stats;
    // Snippets / phrases / smart punctuation (Milestone 5).
    // Built-in tables only in v1; the settings app's files are
    // loaded by a later milestone on Activate.
    std::unique_ptr<TextExpansion> _expansion;
    bool _learnFromTyping = true;
    bool _smartPunctuation = false;
    bool _snippetsEnabled = true;

    // Undo state for the last auto-correction. Set on a commit that
    // changed a word; cleared by any later keystroke. _undoOriginal
    // is the display text before correction (e.g. "taim" in English
    // mode, or the uncorrected transliteration in Bengali mode);
    // _undoCorrectedLength is the length of the committed (corrected)
    // text, used by the ReplaceLastWord edit session to find it.
    bool _undoAvailable = false;
    std::wstring _undoOriginal;
    size_t _undoCorrectedLength = 0;
    // Length (in UTF-16 code units) of the word the next
    // ReplaceLastWord edit session must replace, set by
    // UndoLastCorrection just before requesting the session.
    size_t _replaceLength = 0;

    // Last committed roman words (max 2 kept) — the context for
    // next-word prediction after a word is committed. Not yet used
    // by the suggestion bar (Milestone 4 shows completions for the
    // word being typed); kept so Phase 5 can offer next-word
    // candidates without re-reading the document.
    std::vector<std::wstring> _prevWords;

    // Milestone 6 — clipboard monitor + settings watcher state.
    // Declared last so they are destroyed first: the monitor's
    // window must be gone before the service itself is torn down.
    std::unique_ptr<ClipboardManager> _clipboard;
    std::unique_ptr<ClipboardMonitor> _clipboardMonitor;
    bool _clipboardEnabled = true;
    int _clipboardRetentionDays = 30;
    size_t _clipboardMaxItems = 100;
    std::wstring _settingsPath;
    FILETIME _settingsMtime = {};
    bool _settingsMtimeValid = false;
    // Exact caret rectangle from the last QueryCaretRect session
    // (screen coordinates, from ITfContextView::GetTextExt).
    RECT _caretRect = {};
    bool _caretRectValid = false;

    // Milestone 7 — voice typing state (see docs/VOICE_TYPING.md).
    // _voiceEngine is the portable pipeline (same logic as the
    // Python twin); _voiceWin is the Windows SAPI backend.
    // _pVoiceContext is the focused field, tracked via
    // OnPushContext / OnPopContext, because the SAPI callback has
    // no context of its own. It is guarded by _voiceLock: the
    // callback runs on a SAPI thread while TSF calls
    // OnPushContext / OnPopContext on the TSF thread.
    std::unique_ptr<VoiceTypingEngine> _voiceEngine;
    std::unique_ptr<VoiceTypingWin> _voiceWin;
    bool _voiceEnabled = false;
    std::wstring _voiceLanguage = L"bn"; // "bn" | "en" | "auto"
    std::wstring _voiceBackend = L"windows"; // "windows" | "cloud"
    double _voiceMinConfidence = 0.60;
    bool _voicePushToTalk = true;
    bool _voiceListening = false;
    std::wstring _voiceLastError;
    // Voice shortcut, parsed from the "VoiceShortcut" setting
    // (default Ctrl+Shift+D). The settings app validates the
    // format; the service parses it here so a changed shortcut
    // actually works — a stored setting the service ignored would
    // be a fake setting. Unknown / unparsable values keep the
    // previous shortcut (never a half-parsed one).
    WPARAM _voiceShortcutVk = 'D';
    bool _voiceShortcutCtrl = true;
    bool _voiceShortcutShift = true;
    bool _voiceShortcutAlt = false;
    // True when the physical key state matches the configured
    // voice shortcut (modifiers held + the shortcut key).
    bool IsVoiceShortcut(WPARAM wParam) const;
    ITfContext* _pVoiceContext = nullptr;
    CRITICAL_SECTION _voiceLock = {};
};

// Class factory for COM activation of the text service.
class ClassFactory : public IClassFactory {
public:
    // Virtual destructor: ClassFactory is deleted via Release(), and
    // without this mingw/MSVC warn -Wdelete-non-virtual-dtor
    // (found by the Phase 3 cross-compile).
    virtual ~ClassFactory() = default;
    STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP CreateInstance(IUnknown* pUnkOuter, REFIID riid, void** ppvObj) override;
    STDMETHODIMP LockServer(BOOL fLock) override;
private:
    long _refCount = 1;
};

} // namespace KeyFlow

// DLL lifetime helpers, defined in DllMain.cpp. ClassFactory::LockServer
// calls them so COM keeps the DLL loaded while a client holds a lock.
extern "C" LONG KeyFlowDllAddRef();
extern "C" LONG KeyFlowDllRelease();

#endif // _WIN32
