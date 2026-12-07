# C++ clipboard manager check (Milestone 4)

The C++ `ClipboardManager` is portable C++17 (no Windows headers), so
unlike the TSF service it CAN be compiled and run on Linux. This is
how the clipboard core was verified — it is the only C++ verification
possible on this VM; the TSF service itself still needs the Windows
build in `build/WINDOWS_BUILD.md`.

## Run it

```bash
cd ~/workspace/keyflow/project
g++ -std=c++17 -Wall -Wextra tests/cpp_clipboard_check.cpp \
    src/tsf/ClipboardManager.cpp -I src/tsf -o /tmp/test_clipboard
/tmp/test_clipboard
```

## Result (2026-12-07, Milestone 4)

**29/29 PASS, no compiler warnings.** Same scenarios as the Python
twin (`python3 src/common/clipboard/clipboard.py`, 34/34 PASS
including the 3 SQLite schema checks): sensitive and empty items are
not stored, pinned items list first and survive purge/enforce-max,
search is case-insensitive, filter by kind/pinned/category, delete,
purge (30 days, 1 old unpinned removed), enforce-max (8 items -> 3,
5 evicted, pinned kept), and a JSON persistence round-trip
(reload keeps count, pinned flag, and the next id).

## Windows cross-compile (same milestone)

```bash
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra -c src/tsf/ClipboardManager.cpp -I src/tsf -o /tmp/ClipboardManager_win.o
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra tests/cpp_clipboard_check.cpp src/tsf/ClipboardManager.cpp -I src/tsf -o /tmp/test_clipboard.exe
```

Both rc=0, no warnings. The `.exe` was not run (no Wine here) — it
proves the code links for Windows, not that it runs correctly.
