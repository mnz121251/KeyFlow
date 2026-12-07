// ClipboardMonitor.h — live Windows clipboard monitoring (Phase 6).
//
// WINDOWS-ONLY (Win32, MSVC + Windows SDK). Code-complete, NOT
// tested on Windows — see PROJECT_STATUS.md. Never mark it
// "complete" until the acceptance checklist passes on a real
// Windows 10 PC.
//
// Design:
//  * A message-only window (HWND_MESSAGE) registered with
//    AddClipboardFormatListener receives WM_CLIPBOARDUPDATE whenever
//    anything is copied in any app. The window never shows, never
//    takes focus, and its messages are pumped by the host app's
//    normal message loop — the monitor adds no thread of its own.
//  * On an update it reads CF_UNICODETEXT (falling back to CF_TEXT),
//    converts to UTF-8, classifies the text with
//    ClipboardManager::ClassifyKind (URL -> "link", else "text"),
//    and hands it to the callback. The callback — owned by the text
//    service — decides sensitivity from the focused field
//    (IsSensitiveField) and applies the store's pin / retention /
//    max-items rules, so the monitor itself never stores anything.
//  * Consecutive identical copies are dropped (some apps fire the
//    notification twice for one copy). Empty text is dropped.
//  * Images are NOT captured in v1: the store records image items
//    by label only, and capturing bitmaps would bloat the store.
//    The callback is therefore text-only; image support is a v2
//    item, documented in docs/PRIVACY.md.
//  * Start() / Stop() are safe to call repeatedly and from
//    Activate / Deactivate. Failure to register the listener is
//    not fatal: Start() returns false and typing keeps working.
#pragma once

#ifdef _WIN32

#include <windows.h>
#include <functional>
#include <string>

namespace KeyFlow {

// Callback: (utf8Text, kind) where kind is "text" or "link".
using ClipboardTextCallback = std::function<void(const std::string&, const std::string&)>;

class ClipboardMonitor {
public:
    ClipboardMonitor() = default;
    ~ClipboardMonitor();

    // Non-copyable (it owns a window handle).
    ClipboardMonitor(const ClipboardMonitor&) = delete;
    ClipboardMonitor& operator=(const ClipboardMonitor&) = delete;

    // Install the callback before Start(). The callback must be
    // fast and must not block: it runs on the host's UI thread
    // inside WM_CLIPBOARDUPDATE handling.
    void SetCallback(ClipboardTextCallback callback) { _callback = std::move(callback); }

    // Creates the message-only window and registers the listener.
    // Returns false when registration fails (typing unaffected).
    bool Start();
    void Stop();
    bool IsRunning() const { return _hwnd != nullptr; }

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    void OnClipboardUpdate();

    HWND _hwnd = nullptr;
    ClipboardTextCallback _callback;
    std::string _lastText; // de-duplication: skip repeat notifications
};

} // namespace KeyFlow

#endif // _WIN32
