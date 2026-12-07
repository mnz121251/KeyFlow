// SuggestionBar.cpp — on-screen candidate window (Windows-only).
//
// See SuggestionBar.h for the design. This file is Windows-only
// (MSVC + Windows SDK) and NOT tested on Windows here — see
// PROJECT_STATUS.md. It uses only documented Win32 / TSF APIs:
// ITfContextView::GetTextExt for the caret rectangle, GetCaretPos
// as a fallback, and plain GDI painting (no DirectWrite, no extra
// dependencies) so the first Windows build has nothing new to link.
#ifdef _WIN32

#include "SuggestionBar.h"

namespace KeyFlow {
namespace {
const wchar_t kClassName[] = L"KeyFlowSuggestionBar";
bool g_classRegistered = false;
constexpr int kMaxWidth = 320;
constexpr COLORREF kAccent = RGB(0x0F, 0x76, 0x6E);
} // namespace

SuggestionBar::SuggestionBar() = default;

SuggestionBar::~SuggestionBar() { Destroy(); }

int SuggestionBar::ItemHeightForSize(const std::wstring& sizeName) {
    if (sizeName == L"Small") return 22;
    if (sizeName == L"Large") return 34;
    return 28; // "Medium" and anything unknown
}

bool SuggestionBar::Create() {
    if (_hwnd) return true;
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    if (!g_classRegistered) {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = &SuggestionBar::WndProc;
        wc.hInstance = hInst;
        // IDC_ARROW is an ANSI resource macro (LPSTR); the wide
        // LoadCursorW needs it reinterpreted as LPCWSTR. The
        // pointer value is the small resource id 32512, so this is
        // the standard Win32 idiom and compiles on MSVC and mingw.
        wc.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
        wc.lpszClassName = kClassName;
        if (!RegisterClassExW(&wc)) return false;
        g_classRegistered = true;
    }
    _hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                            kClassName, L"KeyFlow", WS_POPUP | WS_BORDER,
                            0, 0, kMaxWidth, _itemHeight,
                            nullptr, nullptr, hInst, this);
    if (!_hwnd) return false;
    // Font: Nirmala UI renders Bengali; Segoe UI is the fallback
    // when it is absent. Created once; destroyed with the window.
    _font = CreateFontW(-MulDiv(10, GetDeviceCaps(GetDC(_hwnd), LOGPIXELSY), 72),
                        0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                        DEFAULT_PITCH | FF_DONTCARE, L"Nirmala UI");
    return true;
}

void SuggestionBar::Destroy() {
    if (_font) { DeleteObject(_font); _font = nullptr; }
    if (_hwnd) { DestroyWindow(_hwnd); _hwnd = nullptr; }
    _candidates.clear();
    _selected = 0;
}

void SuggestionBar::Show(ITfContext* pContext,
                         const std::vector<std::wstring>& candidates,
                         size_t selectedIndex) {
    if (candidates.empty()) { Hide(); return; }
    if (!Create()) return; // typing must work without the bar
    _candidates = candidates;
    if (_candidates.size() > 5) _candidates.resize(5);
    _selected = selectedIndex < _candidates.size() ? selectedIndex : 0;

    // Position (fallback): the system caret of the focused
    // window (GetCaretPos). Milestone 6: the service prefers the
    // exact caret rectangle (ShowAtPosition) when it has one; this
    // path covers the first show and hosts that report no extent.
    // pContext is unused here — the exact-extent query lives in
    // the service (it owns the edit session), not in this window.
    (void)pContext;
    int x = 100, y = 100;
    HWND focus = GetFocus();
    POINT pt = {};
    if (focus && GetCaretPos(&pt)) {
        ClientToScreen(focus, &pt);
        x = pt.x;
        y = pt.y + 16;
    }
    ShowAtPosition(candidates, selectedIndex, POINT{x, y - 16});
}

void SuggestionBar::ShowAtPosition(const std::vector<std::wstring>& candidates,
                                   size_t selectedIndex, POINT caretScreenPoint) {
    // Milestone 6 — exact caret positioning. caretScreenPoint is
    // the caret's screen position (from ITfContextView::GetTextExt,
    // top-left of the caret rect); the bar goes just below it.
    // Show() above delegates here after computing its fallback
    // point, so the two paths can never drift apart.
    if (candidates.empty()) { Hide(); return; }
    if (!Create()) return; // typing must work without the bar
    _candidates = candidates;
    if (_candidates.size() > 5) _candidates.resize(5);
    _selected = selectedIndex < _candidates.size() ? selectedIndex : 0;
    const int x = caretScreenPoint.x;
    const int y = caretScreenPoint.y + 16;
    const int height = static_cast<int>(_candidates.size()) * _itemHeight + 4;
    RECT rect = {x, y, x + kMaxWidth, y + height};
    ClampToWorkArea(rect);
    SetWindowPos(_hwnd, HWND_TOPMOST, rect.left, rect.top,
                 rect.right - rect.left, rect.bottom - rect.top,
                 SWP_SHOWWINDOW | SWP_NOACTIVATE);
    InvalidateRect(_hwnd, nullptr, TRUE);
}

void SuggestionBar::Hide() {
    if (_hwnd) ShowWindow(_hwnd, SWP_HIDEWINDOW);
    _candidates.clear();
    _selected = 0;
}

void SuggestionBar::ClampToWorkArea(RECT& rect) const {
    RECT work = {};
    if (!SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0)) return;
    const int w = rect.right - rect.left;
    const int h = rect.bottom - rect.top;
    if (rect.right > work.right) { rect.left = work.right - w; rect.right = work.right; }
    if (rect.left < work.left) { rect.left = work.left; rect.right = work.left + w; }
    if (rect.bottom > work.bottom) {
        // No room below the caret: show above it instead.
        rect.bottom = rect.top - _itemHeight - 2;
        rect.top = rect.bottom - h;
    }
    if (rect.top < work.top) { rect.top = work.top; rect.bottom = work.top + h; }
}

LRESULT CALLBACK SuggestionBar::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    SuggestionBar* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<SuggestionBar*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<SuggestionBar*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self && msg == WM_PAINT) { self->OnPaint(); return 0; }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void SuggestionBar::OnPaint() {
    PAINTSTRUCT ps = {};
    HDC hdc = BeginPaint(_hwnd, &ps);
    if (_font) SelectObject(hdc, _font);
    SetBkMode(hdc, TRANSPARENT);
    RECT client = {};
    GetClientRect(_hwnd, &client);
    FillRect(hdc, &client, reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1));
    for (size_t i = 0; i < _candidates.size(); ++i) {
        RECT row = {2, static_cast<LONG>(2 + i * _itemHeight),
                    client.right - 2, static_cast<LONG>(2 + (i + 1) * _itemHeight)};
        if (i == _selected) {
            HBRUSH brush = CreateSolidBrush(kAccent);
            FillRect(hdc, &row, brush);
            DeleteObject(brush);
            SetTextColor(hdc, RGB(255, 255, 255));
        } else {
            SetTextColor(hdc, GetSysColor(COLOR_WINDOWTEXT));
        }
        std::wstring line = std::to_wstring(i + 1) + L". " + _candidates[i];
        DrawTextW(hdc, line.c_str(), static_cast<int>(line.size()), &row,
                  DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    }
    EndPaint(_hwnd, &ps);
}

} // namespace KeyFlow

#endif // _WIN32
