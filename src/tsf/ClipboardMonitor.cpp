// ClipboardMonitor.cpp — live clipboard monitoring (Windows-only).
// See ClipboardMonitor.h for the design and the honesty note.
#ifdef _WIN32

#include "ClipboardMonitor.h"

#include "ClipboardManager.h"

namespace KeyFlow {
namespace {
const wchar_t kClassName[] = L"KeyFlowClipboardMonitor";
bool g_classRegistered = false;

std::string WideToUtf8(const std::wstring& wide) {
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

std::string AnsiToUtf8(const std::string& ansi) {
    if (ansi.empty()) return "";
    int wideNeeded = MultiByteToWideChar(CP_ACP, 0, ansi.c_str(),
                                         static_cast<int>(ansi.size()),
                                         nullptr, 0);
    if (wideNeeded <= 0) return "";
    std::wstring wide(static_cast<size_t>(wideNeeded), L'\0');
    MultiByteToWideChar(CP_ACP, 0, ansi.c_str(), static_cast<int>(ansi.size()),
                        wide.data(), wideNeeded);
    return WideToUtf8(wide);
}
} // namespace

ClipboardMonitor::~ClipboardMonitor() { Stop(); }

bool ClipboardMonitor::Start() {
    if (_hwnd) return true;
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    if (!g_classRegistered) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &ClipboardMonitor::WndProc;
        wc.hInstance = hInst;
        wc.lpszClassName = kClassName;
        if (!RegisterClassExW(&wc)) return false;
        g_classRegistered = true;
    }
    // Message-only window: never visible, never focused, but still
    // receives WM_CLIPBOARDUPDATE from the host's message loop.
    _hwnd = CreateWindowExW(0, kClassName, L"KeyFlowClipboardMonitor",
                            0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, hInst, this);
    if (!_hwnd) return false;
    if (!AddClipboardFormatListener(_hwnd)) {
        DestroyWindow(_hwnd);
        _hwnd = nullptr;
        return false;
    }
    return true;
}

void ClipboardMonitor::Stop() {
    if (!_hwnd) return;
    RemoveClipboardFormatListener(_hwnd);
    DestroyWindow(_hwnd);
    _hwnd = nullptr;
    _lastText.clear();
}

LRESULT CALLBACK ClipboardMonitor::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    ClipboardMonitor* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<ClipboardMonitor*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<ClipboardMonitor*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self && msg == WM_CLIPBOARDUPDATE) {
        self->OnClipboardUpdate();
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void ClipboardMonitor::OnClipboardUpdate() {
    if (!_callback) return;
    if (!OpenClipboard(_hwnd)) return; // another app owns it right now; skip this update
    std::string utf8;
    HANDLE hData = GetClipboardData(CF_UNICODETEXT);
    if (hData) {
        const wchar_t* text = static_cast<const wchar_t*>(GlobalLock(hData));
        if (text) {
            utf8 = WideToUtf8(text);
            GlobalUnlock(hData);
        }
    }
    if (utf8.empty()) {
        // Fall back to ANSI text (old apps that only offer CF_TEXT).
        hData = GetClipboardData(CF_TEXT);
        if (hData) {
            const char* text = static_cast<const char*>(GlobalLock(hData));
            if (text) {
                utf8 = AnsiToUtf8(text);
                GlobalUnlock(hData);
            }
        }
    }
    CloseClipboard();
    if (utf8.empty()) return;
    if (utf8 == _lastText) return; // same copy notified twice
    _lastText = utf8;
    _callback(utf8, ClipboardManager::ClassifyKind(utf8));
}

} // namespace KeyFlow

#endif // _WIN32
