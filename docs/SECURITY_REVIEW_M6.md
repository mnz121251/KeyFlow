# KeyFlow — Phase 9 security review, Milestone 6 (2026-12-07)

Follow-up to `SECURITY_REVIEW_M5.md`. Scope: everything new in
Milestone 6 — live clipboard monitoring, the AI HTTP client +
assistant panel, DPAPI encryption of the clipboard store, the
settings watcher, and exact suggestion-bar caret positioning.
Method: code review on Linux + grep verification (commands below
are reproducible from `project/`). No Windows runtime audit yet —
that still needs a Windows run with a network monitor (open item
O4, unchanged).

## Checks run (all verified 2026-12-07)

| # | Check | Result |
|---|---|---|
| 1 | Network code surface: `grep -rn HttpClient\|WebRequest\|Socket\|TcpClient\|DownloadString\|GetAsync\|PostAsync src/` | Only `AiHttpClient.cs` (the client itself) plus the `AiHttpClient` field type and gate comments in `AiAssistant.cs`. No other network code anywhere. |
| 2 | Who can send: callers of `SendAsync` / `SendApprovedAsync` | Exactly one call chain: `AiAssistantPanel` (Send button, after checkbox approval) -> `AiService.SendApprovedAsync` -> `AiHttpClient.SendAsync`. No background, timer, or startup call. |
| 3 | Approval gate | Three independent checks: panel requires the approval checkbox; `SendApprovedAsync` returns failure when `pending.Approved` is false; `AiHttpClient.SendAsync` returns failure when `approved` is false. Verified by the Python twin `ai_http.py` (22/22 PASS, incl. "send without approval sends nothing"). |
| 4 | API key handling | Key is read from DPAPI storage only (`AiService.GetApiKey`, `%AppData%\KeyFlow\ai_key.bin`); it goes only into the `Authorization` header; `Describe()` shows `Bearer ***`; no key in any log, disclosure, exception, or result object. Grep for `sk-` / `api_key = "` finds nothing. No hardcoded key anywhere. |
| 5 | Timeout / failure handling | `AiHttpClient` timeout is 30 s; timeouts, network errors, and non-2xx responses return failed results, never throw. The panel falls back to the offline result on failure and says so. |
| 6 | Clipboard encryption | C# store writes `{"format": "dpapi-v1", "data": "<base64>"}` by default (DPAPI, current user); plain pre-1.0 files load and migrate on save. C++ store has the same format via its encryptor hook (wired to `DpapiCrypto` in the service). Verified by twins: `clipboard_encryption.py` ALL PASS (incl. wrong-transform -> None, not garbage) and `cpp_clipboard_monitor_check.cpp` 17/17 PASS (encrypted round-trip; no-decryptor load is empty, never garbage). |
| 7 | Clipboard monitoring privacy | `ClipboardMonitor` reads only text (CF_UNICODETEXT / CF_TEXT); images are not captured in v1. Sensitive/empty items are never stored (`ShouldStore`, verified 17/17 + Python 45/45). LIMIT (documented in `docs/PRIVACY.md` and the Clipboard page): a listener is not told which field a copy came from, so a copy in a password field in another app cannot be detected. The exclusion applies when KeyFlow itself has focus in a sensitive field. |
| 8 | Settings watcher | `ReloadSettings` reads only 10 named keys from `settings.json` with a focused substring search (not a general parser); a missing/corrupt file keeps current values; `TelemetryEnabled` is not read by the service at all. |
| 9 | No typed-text logging | Grep finds no logging of `_romanBuffer` or keystrokes to file, console, or network. No logging framework exists in the project. |
| 10 | No placeholders in new code | Grep for `TODO` / `FIXME` across `src/` finds nothing except the literal `\uXXXX` in a pre-existing comment in `ClipboardManager.cpp` (a JSON-escape note, not a task marker). |

## Findings fixed in this milestone

- **F7 — clipboard store was plain JSON (O3 from Milestone 5).**
  Fixed: DPAPI encryption in both stores (C# `ClipboardStore`,
  C++ encryptor hook + `DpapiCrypto`), with migration and a
  plain-text fallback that reports `Encrypted=false` instead of
  losing history. `docs/PRIVACY.md` limit #1 is now resolved.
- **F8 — settings were not re-read live (Known issue #19).**
  Fixed: `ReloadSettings` / `ReloadSettingsIfChanged` on
  Activate and on focus (timestamp check, not per keystroke).
- **F9 — `AiService.Approve()` claimed an external call was
  "not implemented".** Fixed: `Approve()` now reports the
  request as approved-and-ready, and `SendApprovedAsync` is the
  single send path, gated three times (see check 3).

## Open items (unchanged or new)

- **O4 — no runtime privacy audit yet.** The claim "nothing
  leaves the machine except an approved AI request" is proven
  by code review only. A Windows run under a network monitor
  is still needed (Phase 9, Windows PC).
- **O5 — personal dictionary and statistics are still plain
  JSON.** Single words and counts only; encryption is a
  follow-up, not a v1 blocker (same exposure as Milestone 5).
- **O6 — clipboard listener source-field limit** (see check 7).
  This is a Windows API limit, not a code bug: no clipboard
  listener API reports the source field. Mitigation is the
  on-page disclosure and the disable/clear controls.
- **O7 — the AI panel starts with the clipboard text.** That is
  deliberate and disclosed in the panel (it cannot read other
  apps' text). The text is only sent after the double approval
  gate; the offline actions never send it.
