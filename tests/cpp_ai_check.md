# C++ AI assistant check (Milestone 4)

The C++ `AiAssistant` is portable C++17 (no Windows headers, no
network code), so unlike the TSF service it CAN be compiled and run
on Linux. This is how the AI abstraction was verified — it is the
only C++ verification possible on this VM; the TSF service itself
still needs the Windows build in `build/WINDOWS_BUILD.md`.

## Run it

```bash
cd ~/workspace/keyflow/project
g++ -std=c++17 -Wall -Wextra tests/cpp_ai_check.cpp \
    src/tsf/AiAssistant.cpp src/tsf/PhoneticEngine.cpp \
    -I src/tsf -o /tmp/test_ai
/tmp/test_ai
```

## Result (2026-12-07, Milestone 4)

**29/29 PASS, no compiler warnings.** Same scenarios as the Python
twin (`python3 src/common/ai/ai_assistant.py`, 30/30 PASS — the
Python twin has one extra check, the empty-input grammar case):
offline grammar fix (teh->the, standalone i->I, Bengali roman
transliteration), tone rewrites (Formal expands don't, Casual
contracts do not, Academic good->beneficial, Concise drops filler),
extractive summarise, mechanical expand, word-by-word translation
both directions with untranslated words listed, template reply
drafts, dictionary explanations, and the external-request gate
(no provider / no key raise; a pending request never includes the
key and is never sent; even an approved request returns
sent=false with "not implemented (Phase 7)" in its disclosure).

Two real bugs were found and fixed by this driver (both would have
failed on MSVC too):
1. `std::towlower` / `std::towupper` need `<cwctype>` — missing
   include, compile error.
2. `ReplaceWords` capitalised EVERY replacement: the check was
   "is a letter" instead of "is uppercase", so "don't" became
   "Do not" and "good" became "Beneficial". Fixed in both the
   phrase and the single-word paths.

## Windows cross-compile (same milestone)

```bash
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra -c src/tsf/AiAssistant.cpp -I src/tsf -o /tmp/AiAssistant_win.o
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra tests/cpp_ai_check.cpp src/tsf/AiAssistant.cpp src/tsf/PhoneticEngine.cpp -I src/tsf -o /tmp/test_ai.exe
```

Both rc=0, no warnings. The `.exe` was not run (no Wine here) — it
proves the code links for Windows, not that it runs correctly.
