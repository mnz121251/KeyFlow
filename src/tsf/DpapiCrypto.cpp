// DpapiCrypto.cpp — DPAPI helpers (Windows-only, see DpapiCrypto.h).
#ifdef _WIN32

#include "DpapiCrypto.h"

#include <windows.h>
#include <wincrypt.h>

#pragma comment(lib, "crypt32.lib")

namespace KeyFlow {
namespace {

const char kBase64Chars[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

bool ProtectBytes(const std::string& plain, std::string& out) {
    DATA_BLOB in = {};
    in.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(plain.data()));
    in.cbData = static_cast<DWORD>(plain.size());
    DATA_BLOB blob = {};
    // CRYPTPROTECT_UI_FORBIDDEN: no prompts, ever — a keyboard must
    // never pop a dialog while the user is typing.
    if (!CryptProtectData(&in, nullptr, nullptr, nullptr, nullptr,
                          CRYPTPROTECT_UI_FORBIDDEN, &blob))
        return false;
    out.assign(reinterpret_cast<char*>(blob.pbData), blob.cbData);
    LocalFree(blob.pbData);
    return true;
}

bool UnprotectBytes(const std::string& cipher, std::string& out) {
    DATA_BLOB in = {};
    in.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(cipher.data()));
    in.cbData = static_cast<DWORD>(cipher.size());
    DATA_BLOB blob = {};
    if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr,
                            CRYPTPROTECT_UI_FORBIDDEN, &blob))
        return false;
    out.assign(reinterpret_cast<char*>(blob.pbData), blob.cbData);
    LocalFree(blob.pbData);
    return true;
}

} // namespace

std::string Base64Encode(const std::string& data) {
    std::string out;
    out.reserve(((data.size() + 2) / 3) * 4);
    for (size_t i = 0; i < data.size(); i += 3) {
        unsigned int n = static_cast<unsigned char>(data[i]) << 16;
        if (i + 1 < data.size()) n |= static_cast<unsigned char>(data[i + 1]) << 8;
        if (i + 2 < data.size()) n |= static_cast<unsigned char>(data[i + 2]);
        out += kBase64Chars[(n >> 18) & 63];
        out += kBase64Chars[(n >> 12) & 63];
        out += (i + 1 < data.size()) ? kBase64Chars[(n >> 6) & 63] : '=';
        out += (i + 2 < data.size()) ? kBase64Chars[n & 63] : '=';
    }
    return out;
}

std::string Base64Decode(const std::string& encoded) {
    auto value = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    std::string out;
    int acc = 0, bits = 0;
    for (char c : encoded) {
        if (c == '=') break;
        int v = value(c);
        if (v < 0) continue; // ignore whitespace / line breaks
        acc = (acc << 6) | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out += static_cast<char>((acc >> bits) & 0xFF);
        }
    }
    return out;
}

std::string DpapiProtectToBase64(const std::string& plain) {
    if (plain.empty()) return "";
    std::string cipher;
    if (!ProtectBytes(plain, cipher)) return "";
    return Base64Encode(cipher);
}

std::string DpapiUnprotectFromBase64(const std::string& encoded) {
    if (encoded.empty()) return "";
    std::string cipher = Base64Decode(encoded);
    if (cipher.empty()) return "";
    std::string plain;
    if (!UnprotectBytes(cipher, plain)) return "";
    return plain;
}

} // namespace KeyFlow

#endif // _WIN32
