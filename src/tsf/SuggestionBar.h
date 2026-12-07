// SuggestionBar.h — on-screen candidate window for the TSF service.
//
// WINDOWS-ONLY (Win32 + TSF, MSVC + Windows SDK). Cannot be compiled
// on Linux, and mingw-w64 cannot compile the TSF service at all
// (see build/CROSS_COMPILE.md — 3 header gaps). Status:
// code-complete, NOT tested on Windows — see PROJECT_STATUS.md.
// Never mark it "complete" until the acceptance checklist passes
// on a real Windows 10 PC.
//
// Design:
//  * A WS_POPUP window (WS_EX_TOPMOST | WS_EX_TOOLWINDOW |
//    WS_EX_NOACTIVATE) so it floats above the host app without
//    stealing keyboard focus — the physical keyboard still talks
//    to the TSF service, never to this window.
//  * It paints whatever SuggestionBarModel holds (see
//    SuggestionBarModel.h — that model IS verified on Linux);
//    this class is only the paint + position + lifetime shell.
//  * Position: the system caret of the focused window
//    (GetCaretPos), clamped inside the work area so it is never
//    half off-screen. Milestone 6: the service now also asks TSF
//    for the exact caret rectangle (ITfContextView::GetTextExt,
//    via an edit session) and calls ShowAtPosition with it when
//    available; GetCaretPos remains the fallback for the first
//    show and for hosts that do not report a text extent.
//  * Size follows the settings app's SuggestionBarSize
//    (Small / Medium / Large) — item height 22 / 28 / 34 px.
#pragma once

#ifdef _WIN32

#include <windows.h>
#include <msctf.h>
#include <string>
#include <vector>

namespace KeyFlow {

class SuggestionBar {
public:
    SuggestionBar();
    ~SuggestionBar();

    // Creates the window (once). Returns false when creation fails;
    // the service must keep typing working without the bar.
    bool Create();
    void Destroy();

    // Shows the given candidates (best first, at most 5) with the
    // highlighted index, positioned near the caret in `pContext`.
    // A no-op (bar hidden) when the list is empty.
    void Show(ITfContext* pContext, const std::vector<std::wstring>& candidates,
              size_t selectedIndex);
    // Milestone 6 — exact caret positioning: show the bar just
    // below the given screen point, which the service obtained from
    // ITfContextView::GetTextExt (the true caret rectangle in the
    // host). Falls back to Show()'s GetCaretPos path when no exact
    // rectangle is available; ShowAtPosition itself never falls
    // back — the caller chooses.
    void ShowAtPosition(const std::vector<std::wstring>& candidates,
                        size_t selectedIndex, POINT caretScreenPoint);
    void Hide();
    bool IsVisible() const { return _hwnd != nullptr && IsWindowVisible(_hwnd); }

    // Item height for the given settings size name.
    static int ItemHeightForSize(const std::wstring& sizeName);

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    void OnPaint();
    void ClampToWorkArea(RECT& rect) const;

    HWND _hwnd = nullptr;
    std::vector<std::wstring> _candidates;
    size_t _selected = 0;
    int _itemHeight = 28;
    HFONT _font = nullptr;
};

} // namespace KeyFlow

#endif // _WIN32
