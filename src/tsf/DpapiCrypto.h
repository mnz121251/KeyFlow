// DpapiCrypto.h — DPAPI helpers for the TSF DLL (Windows-only).
//
// Milestone 6, Phase 9 follow-up (Known issue #17 / open item O3):
// the clipboard store (and any other local file) can be encrypted
// with Windows DPAPI (CryptProtectData, current-user scope) so the
// file is readable only by the same Windows user on the same
// machine. The C# settings app has the equivalent wrapper in
// src/app/Dpapi.cs; this is the C++ twin for the TSF DLL.
//
//   DpapiProtectToBase64(plain)   -> base64 blob, or "" on failure
//   DpapiUnprotectFromBase64(b64) -> plain text, or "" on failure
//
// Failure never throws and never returns a partial result: an empty
// return means "do not store / do not use". The caller
// (ClipboardManager's encryptor hook) treats "" as failure and
// keeps the plain store rather than writing garbage.
// Base64 is used so the encrypted payload is plain ASCII and can
// sit after the "KEYFLOW-ENC1\n" marker in the store file.
// WINDOWS-ONLY (crypt32.lib via #pragma comment lib).
#pragma once

#ifdef _WIN32

#include <string>

namespace KeyFlow {

// Encrypt `plain` with DPAPI (current user) and return base64.
std::string DpapiProtectToBase64(const std::string& plain);
// Decode base64 and decrypt with DPAPI. Returns "" on any failure.
std::string DpapiUnprotectFromBase64(const std::string& encoded);

// Plain base64 helpers (no crypto) — also used by the tests through
// the encryptor hook's test transform, and kept public so the
// settings-side migration can be reasoned about in one place.
std::string Base64Encode(const std::string& data);
std::string Base64Decode(const std::string& encoded);

} // namespace KeyFlow

#endif // _WIN32
