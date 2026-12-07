// DllMain.cpp — DLL entry point, COM registration, TSF TIP registration.
//
// WINDOWS-ONLY (MSVC + Windows SDK). Cannot be compiled on Linux.
// Status: code-complete, NOT tested on Windows.
//
// What registration does (so the user can verify it by hand):
//  * DllRegisterServer writes the COM class registration for
//    CLSID_KeyFlowTextService under HKCR\CLSID\{...} and registers the
//    text service with TSF under
//    HKLM\SOFTWARE\Microsoft\CTF\TIP\{CLSID}\LanguageProfile\0x00000445\{profile-GUID}
//    (Bengali) and ...\0x00000409\... (English).
//  * DllUnregisterServer removes exactly those keys. The installer
//    (installer/keyflow.iss) calls regsvr32 on install and uninstall;
//    the acceptance checklist step 5 verifies the keys are gone.
//  * GUIDs are real, generated 2026-12-07 (Phase 1, Milestone 2)
//    with uuid4 — see build/WINDOWS_BUILD.md step 2. Do NOT
//    regenerate them for a rebuild; regenerate ONLY for a
//    completely fresh product identity, and update every file
//    listed in build/WINDOWS_BUILD.md step 2 together.
#ifdef _WIN32

#include <windows.h>
#include <msctf.h>
#include <objbase.h> // StringFromGUID2, CoCreateInstance
#include <strsafe.h>
#include "KeyFlowTextService.h"

namespace {
long g_dllRefCount = 0;
HINSTANCE g_hInstance = nullptr;

const wchar_t kTipDescription[] = L"KeyFlow Bengali-English Keyboard";
const wchar_t kProfileDescriptionBn[] = L"KeyFlow — Bengali (Phonetic)";
const wchar_t kProfileDescriptionEn[] = L"KeyFlow — English";

// Profile GUIDs — real, generated 2026-12-07 (Milestone 2).
const GUID GUID_KeyFlowProfileBn =
    { 0x8CA7C845, 0x5A59, 0x4817, { 0xAD, 0x15, 0x79, 0xEA, 0x84, 0xBD, 0x5F, 0x8F } };
const GUID GUID_KeyFlowProfileEn =
    { 0x03A154BC, 0xD331, 0x4A08, { 0x85, 0x17, 0xA6, 0x72, 0xCC, 0x05, 0xAC, 0x03 } };

std::wstring GuidString(const GUID& g) {
    wchar_t buf[64] = {};
    StringFromGUID2(g, buf, 64);
    return buf;
}

bool WriteRegString(HKEY root, const std::wstring& subKey, const std::wstring& valueName,
                    const std::wstring& value) {
    HKEY hKey = nullptr;
    LONG r = RegCreateKeyExW(root, subKey.c_str(), 0, nullptr, 0,
                             KEY_WRITE, nullptr, &hKey, nullptr);
    if (r != ERROR_SUCCESS) return false;
    r = RegSetValueExW(hKey, valueName.empty() ? nullptr : valueName.c_str(), 0, REG_SZ,
                       reinterpret_cast<const BYTE*>(value.c_str()),
                       static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(hKey);
    return r == ERROR_SUCCESS;
}

bool RegisterLanguageProfile(const GUID& profileGuid, LANGID langid,
                             const wchar_t* description) {
    // Real TSF registration uses ITfInputProcessorProfileMgr::RegisterProfile.
    // Doing it through the COM API (not raw registry writes) is the
    // supported path and is what this function does.
    ITfInputProcessorProfileMgr* pMgr = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr,
                                  CLSCTX_INPROC_SERVER,
                                  IID_ITfInputProcessorProfileMgr, (void**)&pMgr);
    if (FAILED(hr)) return false;
    // NOTE (Phase 3, Milestone 3 — mingw cross-compile found this):
    // RegisterProfile takes 12 arguments; the old call passed 11
    // (missing dwFlags) and would not compile on MSVC either.
    // bEnabledByDefault is TRUE so the profile is usable right after
    // install without a manual trip to language settings; the old 0
    // there would have installed it disabled by default.
    hr = pMgr->RegisterProfile(CLSID_KeyFlowTextService, langid,
                               profileGuid, description,
                               static_cast<LONG>(wcslen(description)),
                               nullptr, 0, 0, nullptr, 0, TRUE, 0);
    pMgr->Release();
    return SUCCEEDED(hr);
}

bool UnregisterLanguageProfile(const GUID& profileGuid, LANGID langid) {
    ITfInputProcessorProfileMgr* pMgr = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr,
                                  CLSCTX_INPROC_SERVER,
                                  IID_ITfInputProcessorProfileMgr, (void**)&pMgr);
    if (FAILED(hr)) return false;
    hr = pMgr->UnregisterProfile(CLSID_KeyFlowTextService, langid,
                                 profileGuid, 0);
    pMgr->Release();
    return SUCCEEDED(hr);
}

} // namespace

extern "C" LONG KeyFlowDllAddRef() { return InterlockedIncrement(&g_dllRefCount); }
extern "C" LONG KeyFlowDllRelease() { return InterlockedDecrement(&g_dllRefCount); }

BOOL APIENTRY DllMain(HINSTANCE hInstance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_hInstance = hInstance;
        DisableThreadLibraryCalls(hInstance);
    }
    return TRUE;
}

STDAPI DllCanUnloadNow() {
    return g_dllRefCount == 0 ? S_OK : S_FALSE;
}

STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, void** ppvObj) {
    if (!ppvObj) return E_INVALIDARG;
    *ppvObj = nullptr;
    if (!IsEqualCLSID(rclsid, CLSID_KeyFlowTextService))
        return CLASS_E_CLASSNOTAVAILABLE;
    KeyFlow::ClassFactory* pFactory = new KeyFlow::ClassFactory();
    HRESULT hr = pFactory->QueryInterface(riid, ppvObj);
    pFactory->Release();
    return hr;
}

STDAPI DllRegisterServer() {
    wchar_t dllPath[MAX_PATH] = {};
    if (!GetModuleFileNameW(g_hInstance, dllPath, MAX_PATH)) return E_FAIL;

    const std::wstring clsid = GuidString(CLSID_KeyFlowTextService);
    const std::wstring clsidKey = L"CLSID\\" + clsid;
    if (!WriteRegString(HKEY_CLASSES_ROOT, clsidKey, L"", kTipDescription)) return E_FAIL;
    if (!WriteRegString(HKEY_CLASSES_ROOT, clsidKey + L"\\InprocServer32", L"", dllPath)) return E_FAIL;
    if (!WriteRegString(HKEY_CLASSES_ROOT, clsidKey + L"\\InprocServer32",
                        L"ThreadingModel", L"Apartment")) return E_FAIL;

    if (!RegisterLanguageProfile(GUID_KeyFlowProfileBn, LANGID_BENGALI, kProfileDescriptionBn))
        return E_FAIL;
    if (!RegisterLanguageProfile(GUID_KeyFlowProfileEn, LANGID_ENGLISH_US, kProfileDescriptionEn))
        return E_FAIL;
    return S_OK;
}

STDAPI DllUnregisterServer() {
    UnregisterLanguageProfile(GUID_KeyFlowProfileBn, LANGID_BENGALI);
    UnregisterLanguageProfile(GUID_KeyFlowProfileEn, LANGID_ENGLISH_US);
    const std::wstring clsidKey = L"CLSID\\" + GuidString(CLSID_KeyFlowTextService);
    RegDeleteTreeW(HKEY_CLASSES_ROOT, clsidKey.c_str());
    return S_OK;
}

#endif // _WIN32
