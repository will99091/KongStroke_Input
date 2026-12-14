#include "langbar.h"
#include "tsf_ime.h"

#include <cstring>
#include <oleauto.h>
#include <olectl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <string>

namespace ks {

static constexpr UINT MENU_ID_SETTINGS   = 101;
static constexpr UINT MENU_ID_MODE_MIX   = 102;
static constexpr UINT MENU_ID_MODE_ZH    = 103;
static constexpr UINT MENU_ID_MODE_EN    = 104;
static constexpr UINT MENU_ID_MEMFOLDER  = 105;
static constexpr DWORD LANGBAR_COOKIE    = 0x4B534C42;

KongStrokeLangBarButton::KongStrokeLangBarButton(KongStrokeTextService* svc)
    : svc_(svc) {
    DllAddRef();
}

KongStrokeLangBarButton::~KongStrokeLangBarButton() {
    if (sink_) {
        sink_->Release();
        sink_ = nullptr;
    }
    DllRelease();
}

void KongStrokeLangBarButton::DetachService() {
    svc_ = nullptr;
}

STDMETHODIMP KongStrokeLangBarButton::QueryInterface(REFIID riid, void** ppvObj) {
    if (!ppvObj) return E_INVALIDARG;
    *ppvObj = nullptr;

    if (IsEqualIID(riid, IID_IUnknown) ||
        IsEqualIID(riid, IID_ITfLangBarItem) ||
        IsEqualIID(riid, KS_IID_ITfLangBarItemButton)) {
        *ppvObj = static_cast<KS_ITfLangBarItemButton*>(this);
    } else if (IsEqualIID(riid, IID_ITfSource)) {
        *ppvObj = static_cast<ITfSource*>(this);
    } else {
        return E_NOINTERFACE;
    }

    AddRef();
    return S_OK;
}

STDMETHODIMP_(ULONG) KongStrokeLangBarButton::AddRef() {
    return (ULONG)InterlockedIncrement(&refCount_);
}

STDMETHODIMP_(ULONG) KongStrokeLangBarButton::Release() {
    LONG r = InterlockedDecrement(&refCount_);
    if (r == 0) delete this;
    return (ULONG)r;
}

STDMETHODIMP KongStrokeLangBarButton::GetInfo(TF_LANGBARITEMINFO* pInfo) {
    if (!pInfo) return E_INVALIDARG;
    pInfo->clsidService = CLSID_KongStrokeTSF;
    pInfo->guidItem = KS_GUID_LBI_INPUTMODE;
    pInfo->dwStyle = KS_TF_LBI_STYLE_BTN_BUTTON | KS_TF_LBI_STYLE_SHOWNINTRAY;
    pInfo->ulSort = 0;
    wcsncpy(pInfo->szDescription, L"\x6E2F\x7B46\x6A21\x5F0F\x5207\x63DB", TF_LBI_DESC_MAXLEN - 1); // 港筆模式切換
    pInfo->szDescription[TF_LBI_DESC_MAXLEN - 1] = L'\0';
    return S_OK;
}

STDMETHODIMP KongStrokeLangBarButton::GetStatus(DWORD* pdwStatus) {
    if (!pdwStatus) return E_INVALIDARG;
    *pdwStatus = 0;
    return S_OK;
}

STDMETHODIMP KongStrokeLangBarButton::Show(BOOL /*fShow*/) {
    return E_NOTIMPL;
}

STDMETHODIMP KongStrokeLangBarButton::GetTooltipString(BSTR* pbstrToolTip) {
    if (!pbstrToolTip) return E_INVALIDARG;
    const wchar_t* tip = nullptr;
    if (mode_ == InputMode::Mixed) {
        // 港筆 [混：中英混合] - 左鍵/Shift 輪流切換 (混/中/英)｜右鍵開設定
        tip = L"\x6E2F\x7B46 [\x6DF7\xFF1A\x4E2D\x82F1\x6DF7\x5408] - \x5DE6\x9375/Shift \x8F2A\x6D41\x5207\x63DB (\x6DF7/\x4E2D/\x82F1) | \x53F3\x9375\x958B\x8A2D\x5B9A";
    } else if (mode_ == InputMode::ChineseOnly) {
        // 港筆 [中：純中文全形] - 左鍵/Shift 輪流切換 (混/中/英)｜右鍵開設定
        tip = L"\x6E2F\x7B46 [\x4E2D\xFF1A\x7D14\x4E2D\x6587\x5168\x5F62] - \x5DE6\x9375/Shift \x8F2A\x6D41\x5207\x63DB (\x6DF7/\x4E2D/\x82F1) | \x53F3\x9375\x958B\x8A2D\x5B9A";
    } else {
        // 港筆 [英：純英文半形] - 左鍵/Shift 輪流切換 (混/中/英)｜右鍵開設定
        tip = L"\x6E2F\x7B46 [\x82F1\xFF1A\x7D14\x82F1\x6587\x534A\x5F62] - \x5DE6\x9375/Shift \x8F2A\x6D41\x5207\x63DB (\x6DF7/\x4E2D/\x82F1) | \x53F3\x9375\x958B\x8A2D\x5B9A";
    }
    *pbstrToolTip = SysAllocString(tip);
    return (*pbstrToolTip != nullptr) ? S_OK : E_OUTOFMEMORY;
}

void KongStrokeLangBarButton::LaunchSettingsApp() {
    std::wstring dir = L"C:\\Program Files\\KongStroke_Standalone";
    std::wstring exe = dir + L"\\KongStroke_Settings.exe";

    wchar_t dllPath[MAX_PATH] = {0};
    if (GetModuleFileNameW(g_hInst, dllPath, MAX_PATH) > 0) {
        std::wstring d(dllPath);
        size_t pos = d.find_last_of(L"\\/");
        if (pos != std::wstring::npos) {
            dir = d.substr(0, pos);
            exe = dir + L"\\KongStroke_Settings.exe";
        }
    }

    // Prefer CreateProcessW so Windows Explorer's Attachment Manager never pops up
    // "Open File - Security Warning"; fall back to ShellExecuteW if restricted.
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    std::wstring cmd = L"\"" + exe + L"\"";
    if (CreateProcessW(exe.c_str(), &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return;
    }

    ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr, dir.c_str(), SW_SHOWNORMAL);
}

void KongStrokeLangBarButton::OpenMemoryFolder() {
    wchar_t docs[MAX_PATH] = {0};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, 0, docs))) {
        std::wstring dir = std::wstring(docs) + L"\\KongStroke_UserData";
        CreateDirectoryW(dir.c_str(), nullptr);
        ShellExecuteW(nullptr, L"open", L"explorer.exe", dir.c_str(), nullptr, SW_SHOWNORMAL);
    }
}

STDMETHODIMP KongStrokeLangBarButton::OnClick(KS_TfLBIClick click, POINT pt, const RECT* /*prcArea*/) {
    if (click == KS_TF_LBI_CLK_LEFT) {
        if (svc_) svc_->ToggleLanguageModeFromUI();
        return S_OK;
    }
    if (click == KS_TF_LBI_CLK_RIGHT) {
        HMENU hMenu = CreatePopupMenu();
        if (hMenu) {
            AppendMenuW(hMenu, MF_STRING, MENU_ID_SETTINGS,
                        L"\x6E2F\x7B46\x8A2D\x5B9A (KongStroke Settings)");
            AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
            if (!svc_ || svc_->IsInputModeEnabled(InputMode::Mixed)) {
                AppendMenuW(hMenu, MF_STRING | (mode_ == InputMode::Mixed ? MF_CHECKED : 0), MENU_ID_MODE_MIX,
                            L"\x6DF7 - \x4E2D\x82F1\x6DF7\x5408\x6A21\x5F0F"); // 混 - 中英混合模式
            }
            if (!svc_ || svc_->IsInputModeEnabled(InputMode::ChineseOnly)) {
                AppendMenuW(hMenu, MF_STRING | (mode_ == InputMode::ChineseOnly ? MF_CHECKED : 0), MENU_ID_MODE_ZH,
                            L"\x4E2D - \x7D14\x4E2D\x6587\xFF0B\x5168\x5F62\x7B26\x865F"); // 中 - 純中文＋全形符號
            }
            if (!svc_ || svc_->IsInputModeEnabled(InputMode::English)) {
                AppendMenuW(hMenu, MF_STRING | (mode_ == InputMode::English ? MF_CHECKED : 0), MENU_ID_MODE_EN,
                            L"\x82F1 - \x7D14\x82F1\x6587\xFF0B\x534A\x5F62\x7B26\x865F"); // 英 - 純英文＋半形符號
            }
            AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(hMenu, MF_STRING, MENU_ID_MEMFOLDER,
                        L"\x8A18\x61B6\x6A94\x8CC7\x6599\x593E (KongStroke_UserData)");

            HWND hwndOwner = svc_ ? svc_->GetMenuOwnerHwnd() : nullptr;
            if (!hwndOwner) hwndOwner = GetForegroundWindow();
            if (!hwndOwner) hwndOwner = GetDesktopWindow();
            SetForegroundWindow(hwndOwner);
            UINT cmd = TrackPopupMenuEx(hMenu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                                        pt.x, pt.y, hwndOwner, nullptr);
            PostMessageW(hwndOwner, WM_NULL, 0, 0);
            DestroyMenu(hMenu);
            if (cmd != 0) OnMenuSelect(cmd);
        }
        return S_OK;
    }
    return S_OK;
}

STDMETHODIMP KongStrokeLangBarButton::InitMenu(KS_ITfMenu* pMenu) {
    if (!pMenu) return E_INVALIDARG;
    const wchar_t* sSettings = L"\x6E2F\x7B46\x8A2D\x5B9A (KongStroke Settings)";
    const wchar_t* sMix = L"\x6DF7 - \x4E2D\x82F1\x6DF7\x5408\x6A21\x5F0F";
    const wchar_t* sZh  = L"\x4E2D - \x7D14\x4E2D\x6587\xFF0B\x5168\x5F62\x7B26\x865F";
    const wchar_t* sEn  = L"\x82F1 - \x7D14\x82F1\x6587\xFF0B\x534A\x5F62\x7B26\x865F";
    const wchar_t* sMem = L"\x8A18\x61B6\x6A94\x8CC7\x6599\x593E";

    pMenu->AddMenuItem(MENU_ID_SETTINGS, 0, nullptr, nullptr, sSettings, (ULONG)wcslen(sSettings), nullptr);
    pMenu->AddMenuItem(0, KS_TF_LBMENUF_SEPARATOR, nullptr, nullptr, nullptr, 0, nullptr);
    if (!svc_ || svc_->IsInputModeEnabled(InputMode::Mixed)) {
        pMenu->AddMenuItem(MENU_ID_MODE_MIX, (mode_ == InputMode::Mixed) ? KS_TF_LBMENUF_CHECKED : 0, nullptr, nullptr, sMix, (ULONG)wcslen(sMix), nullptr);
    }
    if (!svc_ || svc_->IsInputModeEnabled(InputMode::ChineseOnly)) {
        pMenu->AddMenuItem(MENU_ID_MODE_ZH,  (mode_ == InputMode::ChineseOnly) ? KS_TF_LBMENUF_CHECKED : 0, nullptr, nullptr, sZh, (ULONG)wcslen(sZh), nullptr);
    }
    if (!svc_ || svc_->IsInputModeEnabled(InputMode::English)) {
        pMenu->AddMenuItem(MENU_ID_MODE_EN,  (mode_ == InputMode::English) ? KS_TF_LBMENUF_CHECKED : 0, nullptr, nullptr, sEn, (ULONG)wcslen(sEn), nullptr);
    }
    pMenu->AddMenuItem(0, KS_TF_LBMENUF_SEPARATOR, nullptr, nullptr, nullptr, 0, nullptr);
    pMenu->AddMenuItem(MENU_ID_MEMFOLDER, 0, nullptr, nullptr, sMem, (ULONG)wcslen(sMem), nullptr);
    return S_OK;
}

STDMETHODIMP KongStrokeLangBarButton::OnMenuSelect(UINT wID) {
    switch (wID) {
        case MENU_ID_SETTINGS:
            LaunchSettingsApp();
            break;
        case MENU_ID_MODE_MIX:
            if (svc_) svc_->SetInputModeFromUI(InputMode::Mixed);
            break;
        case MENU_ID_MODE_ZH:
            if (svc_) svc_->SetInputModeFromUI(InputMode::ChineseOnly);
            break;
        case MENU_ID_MODE_EN:
            if (svc_) svc_->SetInputModeFromUI(InputMode::English);
            break;
        case MENU_ID_MEMFOLDER:
            OpenMemoryFolder();
            break;
        default:
            break;
    }
    return S_OK;
}

static bool IsWindowsTaskbarLight() {
    HKEY hKey = nullptr;
    DWORD val = 0; // default dark taskbar on Windows 11
    DWORD sz = sizeof(val);
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                      0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        if (RegQueryValueExW(hKey, L"SystemUsesLightTheme", nullptr, nullptr, (LPBYTE)&val, &sz) != ERROR_SUCCESS) {
            sz = sizeof(val);
            RegQueryValueExW(hKey, L"AppsUseLightTheme", nullptr, nullptr, (LPBYTE)&val, &sz);
        }
        RegCloseKey(hKey);
    }
    return val != 0;
}

HICON KongStrokeLangBarButton::CreateModeIcon(InputMode mode) {
    // Primary path: load embedded 6-resolution (16..48px, 32-bit RGBA) Windows 11 Light/Dark icon.
    // Do NOT pass LR_SHARED because Windows TSF owns and destroys the returned HICON!
    bool lightTaskbar = IsWindowsTaskbarLight();
    WORD resId = IDI_KS_MODE_MIX_DARK;
    if (mode == InputMode::Mixed) {
        resId = lightTaskbar ? IDI_KS_MODE_MIX_LIGHT : IDI_KS_MODE_MIX_DARK;
    } else if (mode == InputMode::ChineseOnly) {
        resId = lightTaskbar ? IDI_KS_MODE_ZH_LIGHT : IDI_KS_MODE_ZH_DARK;
    } else {
        resId = lightTaskbar ? IDI_KS_MODE_EN_LIGHT : IDI_KS_MODE_EN_DARK;
    }
    int cx = GetSystemMetrics(SM_CXSMICON);
    int cy = GetSystemMetrics(SM_CYSMICON);
    if (cx <= 0) cx = 16;
    if (cy <= 0) cy = 16;

    if (g_hInst) {
        HICON hRes = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(resId), IMAGE_ICON, cx, cy, 0);
        if (hRes) return hRes;
        hRes = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(resId), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
        if (hRes) return hRes;
    }

    // Fallback GDI path with properly zero-initialized 1bpp AND mask
    const int size = 32;
    BITMAPV5HEADER bi = {};
    bi.bV5Size = sizeof(BITMAPV5HEADER);
    bi.bV5Width = size;
    bi.bV5Height = -size;
    bi.bV5Planes = 1;
    bi.bV5BitCount = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask   = 0x00FF0000;
    bi.bV5GreenMask = 0x0000FF00;
    bi.bV5BlueMask  = 0x000000FF;
    bi.bV5AlphaMask = 0xFF000000;

    void* bits = nullptr;
    HDC screenDC = GetDC(nullptr);
    HBITMAP hColor = CreateDIBSection(screenDC, (BITMAPINFO*)&bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    unsigned char zeroMask[(size / 8) * size] = {};
    HBITMAP hMask = CreateBitmap(size, size, 1, 1, zeroMask);

    if (!hColor || !hMask || !bits) {
        if (hColor) DeleteObject(hColor);
        if (hMask) DeleteObject(hMask);
        if (screenDC) ReleaseDC(nullptr, screenDC);
        return nullptr;
    }

    HDC memDC = CreateCompatibleDC(screenDC);
    HGDIOBJ oldBmp = SelectObject(memDC, hColor);

    COLORREF bgCol  = (mode == InputMode::English) ? RGB(51, 65, 85) : RGB(13, 115, 119);
    COLORREF brdCol = (mode == InputMode::English) ? RGB(234, 179, 8) : RGB(45, 185, 190);

    RECT rc = {0, 0, size, size};
    HBRUSH bgBrush = CreateSolidBrush(bgCol);
    FillRect(memDC, &rc, bgBrush);
    DeleteObject(bgBrush);

    HPEN pen = CreatePen(PS_SOLID, 2, brdCol);
    HGDIOBJ oldPen = SelectObject(memDC, pen);
    HGDIOBJ oldBr = SelectObject(memDC, GetStockObject(NULL_BRUSH));
    Rectangle(memDC, 1, 1, size - 1, size - 1);
    SelectObject(memDC, oldBr);
    SelectObject(memDC, oldPen);
    DeleteObject(pen);

    HFONT font = CreateFontW(
        -22, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
        L"Microsoft JhengHei UI"
    );
    HGDIOBJ oldFont = SelectObject(memDC, font);
    SetBkMode(memDC, TRANSPARENT);
    SetTextColor(memDC, RGB(255, 255, 255));
    const wchar_t* glyph = (mode == InputMode::Mixed) ? L"\x6DF7"
                         : (mode == InputMode::ChineseOnly) ? L"\x4E2D"
                         : L"\x82F1";
    RECT textRc = {0, 0, size, size};
    DrawTextW(memDC, glyph, 1, &textRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(memDC, oldFont);
    DeleteObject(font);

    GdiFlush();

    uint32_t* px = (uint32_t*)bits;
    for (int i = 0; i < size * size; ++i) {
        px[i] |= 0xFF000000u;
    }

    SelectObject(memDC, oldBmp);
    DeleteDC(memDC);
    if (screenDC) ReleaseDC(nullptr, screenDC);

    ICONINFO ii = {};
    ii.fIcon = TRUE;
    ii.hbmMask = hMask;
    ii.hbmColor = hColor;
    HICON hIcon = CreateIconIndirect(&ii);

    DeleteObject(hColor);
    DeleteObject(hMask);
    return hIcon;
}

STDMETHODIMP KongStrokeLangBarButton::GetIcon(HICON* phIcon) {
    if (!phIcon) return E_INVALIDARG;
    *phIcon = CreateModeIcon(mode_);
    return (*phIcon != nullptr) ? S_OK : E_FAIL;
}

STDMETHODIMP KongStrokeLangBarButton::GetText(BSTR* pbstrText) {
    if (!pbstrText) return E_INVALIDARG;
    const wchar_t* txt = (mode_ == InputMode::Mixed) ? L"\x6DF7"
                       : (mode_ == InputMode::ChineseOnly) ? L"\x4E2D"
                       : L"\x82F1"; // 混 / 中 / 英
    *pbstrText = SysAllocString(txt);
    return (*pbstrText != nullptr) ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP KongStrokeLangBarButton::AdviseSink(REFIID riid, IUnknown* punk, DWORD* pdwCookie) {
    if (!punk || !pdwCookie) return E_INVALIDARG;
    if (!IsEqualIID(riid, IID_ITfLangBarItemSink)) return CONNECT_E_CANNOTCONNECT;
    if (sink_) return CONNECT_E_ADVISELIMIT;

    if (FAILED(punk->QueryInterface(IID_ITfLangBarItemSink, (void**)&sink_)) || !sink_) {
        return E_NOINTERFACE;
    }
    sinkCookie_ = LANGBAR_COOKIE;
    *pdwCookie = sinkCookie_;
    return S_OK;
}

STDMETHODIMP KongStrokeLangBarButton::UnadviseSink(DWORD dwCookie) {
    if (dwCookie != sinkCookie_ || !sink_) return CONNECT_E_NOCONNECTION;
    sink_->Release();
    sink_ = nullptr;
    sinkCookie_ = 0;
    return S_OK;
}

void KongStrokeLangBarButton::UpdateState(InputMode mode) {
    mode_ = mode;
    if (sink_) {
        sink_->OnUpdate(KS_TF_LBI_ICON | KS_TF_LBI_TEXT | KS_TF_LBI_TOOLTIP | KS_TF_LBI_STATUS);
    }
}

} // namespace ks
