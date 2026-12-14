#define INITGUID
#include "guids.h"
#include "tsf_ime.h"

#include <new>
#include <olectl.h>
#include <shlwapi.h>
#include <string>

namespace ks {

HINSTANCE g_hInst = nullptr;
static LONG g_dllRefCount = 0;
static CRITICAL_SECTION g_dsLock;
static bool g_dsLockInit = false;
static DataStore* g_sharedStore = nullptr;
static bool g_storeTried = false;

void DllAddRef() {
    InterlockedIncrement(&g_dllRefCount);
}

void DllRelease() {
    InterlockedDecrement(&g_dllRefCount);
}

static std::wstring GetDllDir() {
    wchar_t path[MAX_PATH] = {0};
    if (GetModuleFileNameW(g_hInst, path, MAX_PATH) == 0) return L"";
    std::wstring s(path);
    size_t pos = s.find_last_of(L"\\/");
    return (pos != std::wstring::npos) ? s.substr(0, pos) : L"";
}

static std::string WideToUtf8Dll(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return "";
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

const DataStore* GetSharedDataStore() {
    if (!g_dsLockInit) return nullptr;
    EnterCriticalSection(&g_dsLock);
    if (!g_storeTried) {
        g_storeTried = true;
        std::wstring datPath = GetDllDir() + L"\\kongstroke.dat";
        g_sharedStore = new (std::nothrow) DataStore();
        if (g_sharedStore && !g_sharedStore->Load(WideToUtf8Dll(datPath))) {
            delete g_sharedStore;
            g_sharedStore = nullptr;
        }
    }
    const DataStore* res = g_sharedStore;
    LeaveCriticalSection(&g_dsLock);
    return res;
}

class KongStrokeClassFactory : public IClassFactory {
public:
    STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj) override {
        if (!ppvObj) return E_INVALIDARG;
        *ppvObj = nullptr;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IClassFactory)) {
            *ppvObj = static_cast<IClassFactory*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }

    STDMETHODIMP_(ULONG) AddRef() override {
        DllAddRef();
        return 2;
    }

    STDMETHODIMP_(ULONG) Release() override {
        DllRelease();
        return 1;
    }

    STDMETHODIMP CreateInstance(IUnknown* pUnkOuter, REFIID riid, void** ppvObj) override {
        if (!ppvObj) return E_INVALIDARG;
        *ppvObj = nullptr;
        if (pUnkOuter != nullptr) return CLASS_E_NOAGGREGATION;

        auto* svc = new (std::nothrow) KongStrokeTextService();
        if (!svc) return E_OUTOFMEMORY;

        HRESULT hr = svc->QueryInterface(riid, ppvObj);
        svc->Release();
        return hr;
    }

    STDMETHODIMP LockServer(BOOL fLock) override {
        if (fLock) DllAddRef();
        else DllRelease();
        return S_OK;
    }
};

static KongStrokeClassFactory g_classFactory;

static const GUID* const kTsfCategories[] = {
    &KS_GUID_TFCAT_TIP_KEYBOARD,
    &KS_GUID_TFCAT_TIPCAP_SECUREMODE,
    &KS_GUID_TFCAT_TIPCAP_UIELEMENTENABLED,
    &KS_GUID_TFCAT_TIPCAP_INPUTMODECOMPARTMENT,
    &KS_GUID_TFCAT_TIPCAP_COMLESS,
    &KS_GUID_TFCAT_TIPCAP_IMMERSIVESUPPORT,
    &KS_GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT,
};

static void CallInstallLayoutOrTip(bool install) {
    typedef BOOL(WINAPI* InstallLayoutOrTipFn)(LPCWSTR psz, DWORD dwFlags);
    HMODULE hInput = LoadLibraryW(L"input.dll");
    if (!hInput) return;
    auto fn = reinterpret_cast<InstallLayoutOrTipFn>(reinterpret_cast<void*>(GetProcAddress(hInput, "InstallLayoutOrTip")));
    if (fn) {
        std::wstring tip = L"0C04:";
        tip += KONGSTROKE_CLSID_STR;
        tip += KONGSTROKE_PROFILE_STR;
        // ILOT_UNINSTALL = 0x00000001, 0 = install & enable
        fn(tip.c_str(), install ? 0 : 1);
    }
    FreeLibrary(hInput);
}

static bool DeleteRegKeyRecursive(HKEY hRoot, const wchar_t* subKey) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(hRoot, subKey, 0, KEY_READ | KEY_WRITE, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    wchar_t name[256];
    DWORD nameLen = 256;
    while (RegEnumKeyExW(hKey, 0, name, &nameLen, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS) {
        std::wstring child = std::wstring(subKey) + L"\\" + name;
        DeleteRegKeyRecursive(hRoot, child.c_str());
        nameLen = 256;
    }
    RegCloseKey(hKey);
    RegDeleteKeyW(hRoot, subKey);
    return true;
}

} // namespace ks

BOOL WINAPI DllMain(HINSTANCE hInstance, DWORD dwReason, LPVOID /*lpReserved*/) {
    if (dwReason == DLL_PROCESS_ATTACH) {
        ks::g_hInst = hInstance;
        DisableThreadLibraryCalls(hInstance);
        InitializeCriticalSection(&ks::g_dsLock);
        ks::g_dsLockInit = true;
    } else if (dwReason == DLL_PROCESS_DETACH) {
        if (ks::g_dsLockInit) {
            EnterCriticalSection(&ks::g_dsLock);
            if (ks::g_sharedStore) {
                delete ks::g_sharedStore;
                ks::g_sharedStore = nullptr;
            }
            LeaveCriticalSection(&ks::g_dsLock);
            DeleteCriticalSection(&ks::g_dsLock);
            ks::g_dsLockInit = false;
        }
    }
    return TRUE;
}

STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, void** ppvObj) {
    if (!ppvObj) return E_INVALIDARG;
    *ppvObj = nullptr;
    if (IsEqualCLSID(rclsid, CLSID_KongStrokeTSF)) {
        return ks::g_classFactory.QueryInterface(riid, ppvObj);
    }
    return CLASS_E_CLASSNOTAVAILABLE;
}

STDAPI DllCanUnloadNow() {
    return (ks::g_dllRefCount == 0) ? S_OK : S_FALSE;
}

STDAPI DllRegisterServer() {
    wchar_t dllPath[MAX_PATH] = {0};
    if (GetModuleFileNameW(ks::g_hInst, dllPath, MAX_PATH) == 0) {
        return E_FAIL;
    }

    // 1. Register COM CLSID InprocServer32
    std::wstring clsidKeyPath = std::wstring(L"CLSID\\") + KONGSTROKE_CLSID_STR;
    HKEY hClsid = nullptr;
    if (RegCreateKeyExW(HKEY_CLASSES_ROOT, clsidKeyPath.c_str(), 0, nullptr, 0,
                        KEY_WRITE, nullptr, &hClsid, nullptr) != ERROR_SUCCESS) {
        return E_ACCESSDENIED;
    }
    const wchar_t* desc = L"KongStroke_Standalone v1.0.10";
    RegSetValueExW(hClsid, nullptr, 0, REG_SZ, (const BYTE*)desc, (DWORD)((wcslen(desc) + 1) * sizeof(wchar_t)));

    HKEY hInproc = nullptr;
    if (RegCreateKeyExW(hClsid, L"InprocServer32", 0, nullptr, 0,
                        KEY_WRITE, nullptr, &hInproc, nullptr) == ERROR_SUCCESS) {
        RegSetValueExW(hInproc, nullptr, 0, REG_SZ, (const BYTE*)dllPath, (DWORD)((wcslen(dllPath) + 1) * sizeof(wchar_t)));
        const wchar_t* model = L"Apartment";
        RegSetValueExW(hInproc, L"ThreadingModel", 0, REG_SZ, (const BYTE*)model, (DWORD)((wcslen(model) + 1) * sizeof(wchar_t)));
        RegCloseKey(hInproc);
    }
    RegCloseKey(hClsid);

    // 2. Register TSF Profile & Categories
    HRESULT hrCo = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    // Windows 10/11 Input Indicator requires the branding icon to come from a DLL/EXE resource
    // (index 0 = first embedded ICON resource 101 in KongStrokeIME64.dll / KongStrokeIME32.dll).
    ULONG dllPathLen = (ULONG)wcslen(dllPath);
    bool profileRegistered = false;

    ITfInputProcessorProfileMgr* pProfileMgr = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_ITfInputProcessorProfileMgr, (void**)&pProfileMgr)) && pProfileMgr) {
        HRESULT hrReg = pProfileMgr->RegisterProfile(
            CLSID_KongStrokeTSF,
            KONGSTROKE_LANGID,
            GUID_KongStrokeProfile,
            KONGSTROKE_TIP_DESC,
            (ULONG)wcslen(KONGSTROKE_TIP_DESC),
            dllPath,
            dllPathLen,
            0,
            nullptr,
            0,
            TRUE,
            0
        );
        if (SUCCEEDED(hrReg)) profileRegistered = true;
        pProfileMgr->Release();
    }

    if (!profileRegistered) {
        ITfInputProcessorProfiles* pProfiles = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                       IID_ITfInputProcessorProfiles, (void**)&pProfiles)) && pProfiles) {
            if (SUCCEEDED(pProfiles->Register(CLSID_KongStrokeTSF))) {
                pProfiles->AddLanguageProfile(
                    CLSID_KongStrokeTSF,
                    KONGSTROKE_LANGID,
                    GUID_KongStrokeProfile,
                    KONGSTROKE_TIP_DESC,
                    (ULONG)wcslen(KONGSTROKE_TIP_DESC),
                    dllPath,
                    dllPathLen,
                    0
                );
            }
            pProfiles->Release();
        }
    }

    ITfCategoryMgr* pCatMgr = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_ITfCategoryMgr, (void**)&pCatMgr)) && pCatMgr) {
        for (const GUID* cat : ks::kTsfCategories) {
            pCatMgr->RegisterCategory(CLSID_KongStrokeTSF, *cat, CLSID_KongStrokeTSF);
        }
        pCatMgr->Release();
    }

    ks::CallInstallLayoutOrTip(true);

    if (SUCCEEDED(hrCo)) CoUninitialize();
    return S_OK;
}

STDAPI DllUnregisterServer() {
    HRESULT hrCo = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    ks::CallInstallLayoutOrTip(false);

    ITfCategoryMgr* pCatMgr = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_ITfCategoryMgr, (void**)&pCatMgr)) && pCatMgr) {
        for (const GUID* cat : ks::kTsfCategories) {
            pCatMgr->UnregisterCategory(CLSID_KongStrokeTSF, *cat, CLSID_KongStrokeTSF);
        }
        pCatMgr->Release();
    }

    ITfInputProcessorProfileMgr* pProfileMgr = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_ITfInputProcessorProfileMgr, (void**)&pProfileMgr)) && pProfileMgr) {
        pProfileMgr->UnregisterProfile(CLSID_KongStrokeTSF, KONGSTROKE_LANGID, GUID_KongStrokeProfile, 0);
        pProfileMgr->Release();
    }

    ITfInputProcessorProfiles* pProfiles = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_ITfInputProcessorProfiles, (void**)&pProfiles)) && pProfiles) {
        pProfiles->Unregister(CLSID_KongStrokeTSF);
        pProfiles->Release();
    }

    std::wstring clsidKeyPath = std::wstring(L"CLSID\\") + KONGSTROKE_CLSID_STR;
    ks::DeleteRegKeyRecursive(HKEY_CLASSES_ROOT, clsidKeyPath.c_str());

    if (SUCCEEDED(hrCo)) CoUninitialize();
    return S_OK;
}
