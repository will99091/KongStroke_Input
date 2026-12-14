#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <guiddef.h>
#include <msctf.h>
#include <ctfutb.h>

// KongStroke_Standalone v0.0.3 unique GUIDs (zero overlap with Rime/Weasel)
// {6F8B3E21-4C9A-4D7E-8B12-9A5E3F01C801}
DEFINE_GUID(CLSID_KongStrokeTSF,
    0x6f8b3e21, 0x4c9a, 0x4d7e, 0x8b, 0x12, 0x9a, 0x5e, 0x3f, 0x01, 0xc8, 0x01);

// {6F8B3E21-4C9A-4D7E-8B12-9A5E3F01C802}
DEFINE_GUID(GUID_KongStrokeProfile,
    0x6f8b3e21, 0x4c9a, 0x4d7e, 0x8b, 0x12, 0x9a, 0x5e, 0x3f, 0x01, 0xc8, 0x02);

// {6F8B3E21-4C9A-4D7E-8B12-9A5E3F01C803}
DEFINE_GUID(GUID_KongStrokeLangBarItem,
    0x6f8b3e21, 0x4c9a, 0x4d7e, 0x8b, 0x12, 0x9a, 0x5e, 0x3f, 0x01, 0xc8, 0x03);

// {6F8B3E21-4C9A-4D7E-8B12-9A5E3F01C804} — Official Windows 11 TSF Shift-tap PreservedKey (VK_SHIFT + TF_MOD_ON_KEYUP | TF_MOD_SHIFT)
DEFINE_GUID(GUID_KongStrokePreservedKeyShift,
    0x6f8b3e21, 0x4c9a, 0x4d7e, 0x8b, 0x12, 0x9a, 0x5e, 0x3f, 0x01, 0xc8, 0x04);

// {6F8B3E21-4C9A-4D7E-8B12-9A5E3F01C805} — Companion Shift-tap PreservedKey (VK_SHIFT + TF_MOD_ON_KEYUP)
DEFINE_GUID(GUID_KongStrokePreservedKeyShiftPlain,
    0x6f8b3e21, 0x4c9a, 0x4d7e, 0x8b, 0x12, 0x9a, 0x5e, 0x3f, 0x01, 0xc8, 0x05);

// Standard Windows TSF Category GUIDs (explicitly defined for full MinGW-w64 Win10/11 compatibility)
DEFINE_GUID(KS_GUID_TFCAT_TIP_KEYBOARD,
    0x34745c63, 0xb2f0, 0x4784, 0x8b, 0x67, 0x5e, 0x12, 0xc8, 0x70, 0x1a, 0x31);

DEFINE_GUID(KS_GUID_TFCAT_TIPCAP_SECUREMODE,
    0x49d2f9ce, 0x1f5e, 0x11d7, 0xa6, 0xd3, 0x00, 0x06, 0x5b, 0x84, 0x43, 0x5c);

DEFINE_GUID(KS_GUID_TFCAT_TIPCAP_UIELEMENTENABLED,
    0x49d2f9cf, 0x1f5e, 0x11d7, 0xa6, 0xd3, 0x00, 0x06, 0x5b, 0x84, 0x43, 0x5c);

DEFINE_GUID(KS_GUID_TFCAT_TIPCAP_INPUTMODECOMPARTMENT,
    0xccf05dd7, 0x4a87, 0x11d7, 0xa6, 0xe2, 0x00, 0x06, 0x5b, 0x84, 0x43, 0x5c);

DEFINE_GUID(KS_GUID_TFCAT_TIPCAP_COMLESS,
    0x364215d9, 0x75bc, 0x11d7, 0xa6, 0xef, 0x00, 0x06, 0x5b, 0x84, 0x43, 0x5c);

DEFINE_GUID(KS_GUID_TFCAT_TIPCAP_IMMERSIVESUPPORT,
    0x13a016df, 0x560b, 0x46cd, 0x94, 0x7a, 0x4c, 0x3a, 0xf1, 0xe0, 0xe3, 0x5d);

DEFINE_GUID(KS_GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT,
    0x25504fb4, 0x7bab, 0x4bc1, 0x9c, 0x69, 0xcf, 0x81, 0x89, 0x0f, 0x0e, 0xf5);

// {6E4E2102-F9CD-433D-B496-303CE03A6507} — Standard Windows ITfTextInputProcessorEx IID
DEFINE_GUID(KS_IID_ITfTextInputProcessorEx,
    0x6e4e2102, 0xf9cd, 0x433d, 0xb4, 0x96, 0x30, 0x3c, 0xe0, 0x3a, 0x65, 0x07);

// {2C77A81E-41CC-4178-A3A7-5F8A987568E6} — Standard Windows GUID_LBI_INPUTMODE (Win10/11 taskbar 中/英 button!)
DEFINE_GUID(KS_GUID_LBI_INPUTMODE,
    0x2c77a81e, 0x41cc, 0x4178, 0xa3, 0xa7, 0x5f, 0x8a, 0x98, 0x75, 0x68, 0xe6);

// {28C7F1D0-DE25-11D2-AFDD-00105A2799B5} — Standard Windows IID_ITfLangBarItemButton
DEFINE_GUID(KS_IID_ITfLangBarItemButton,
    0x28c7f1d0, 0xde25, 0x11d2, 0xaf, 0xdd, 0x00, 0x10, 0x5a, 0x27, 0x99, 0xb5);

// {CCF05DD8-4A87-11D7-A6E2-00065B84435C} — Standard Windows GUID_COMPARTMENT_KEYBOARD_INPUTMODE_CONVERSION
DEFINE_GUID(KS_GUID_COMPARTMENT_KEYBOARD_INPUTMODE_CONVERSION,
    0xccf05dd8, 0x4a87, 0x11d7, 0xa6, 0xe2, 0x00, 0x06, 0x5b, 0x84, 0x43, 0x5c);

// {DB593490-098F-11D3-8DF0-00105A2799B5} — Standard Windows IID_ITfFunction (ctffunc.h)
DEFINE_GUID(KS_IID_ITfFunction,
    0xdb593490, 0x098f, 0x11d3, 0x8d, 0xf0, 0x00, 0x10, 0x5a, 0x27, 0x99, 0xb5);

// {88F567C6-1757-49F8-A1B2-89234C1EEFF9} — Standard Windows IID_ITfFnConfigure (ctffunc.h)
DEFINE_GUID(KS_IID_ITfFnConfigure,
    0x88f567c6, 0x1757, 0x49f8, 0xa1, 0xb2, 0x89, 0x23, 0x4c, 0x1e, 0xef, 0xf9);

#ifndef __ITfFunction_INTERFACE_DEFINED__
#define __ITfFunction_INTERFACE_DEFINED__
struct ITfFunction : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetDisplayName(BSTR* pbstrName) = 0;
};
#endif

#ifndef __ITfFnConfigure_INTERFACE_DEFINED__
#define __ITfFnConfigure_INTERFACE_DEFINED__
struct ITfFnConfigure : public ITfFunction {
    virtual HRESULT STDMETHODCALLTYPE Show(HWND hwndParent, LANGID langid, REFGUID rguidProfile) = 0;
};
#endif

#ifndef __ITfTextInputProcessorEx_INTERFACE_DEFINED__
#define __ITfTextInputProcessorEx_INTERFACE_DEFINED__
struct ITfTextInputProcessorEx : public ITfTextInputProcessor {
    virtual HRESULT STDMETHODCALLTYPE ActivateEx(ITfThreadMgr* ptim, TfClientId tid, DWORD dwFlags) = 0;
};
#endif

#ifndef __ITfLangBarItemButton_INTERFACE_DEFINED__
#define __ITfLangBarItemButton_INTERFACE_DEFINED__
typedef enum {
    KS_TF_LBI_CLK_RIGHT = 1,
    KS_TF_LBI_CLK_LEFT  = 2
} KS_TfLBIClick;

struct KS_ITfMenu : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE AddMenuItem(
        UINT uId, DWORD dwFlags, HBITMAP hbmp, HBITMAP hbmpMask,
        const WCHAR* pch, ULONG cch, KS_ITfMenu** ppMenu) = 0;
};

struct KS_ITfLangBarItemButton : public ITfLangBarItem {
    virtual HRESULT STDMETHODCALLTYPE OnClick(KS_TfLBIClick click, POINT pt, const RECT* prcArea) = 0;
    virtual HRESULT STDMETHODCALLTYPE InitMenu(KS_ITfMenu* pMenu) = 0;
    virtual HRESULT STDMETHODCALLTYPE OnMenuSelect(UINT wID) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetIcon(HICON* phIcon) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetText(BSTR* pbstrText) = 0;
};
#endif

// Standard LangBar constants (verified against official Microsoft Ctfutb.h)
static constexpr DWORD KS_TF_LBI_STYLE_HIDDENSTATUSCONTROL = 0x00000001;
static constexpr DWORD KS_TF_LBI_STYLE_SHOWNINTRAY         = 0x00000002;
static constexpr DWORD KS_TF_LBI_STYLE_HIDEONNOOTHERITEMS  = 0x00000004;
static constexpr DWORD KS_TF_LBI_STYLE_TEXTCOLORICON       = 0x00000020;
static constexpr DWORD KS_TF_LBI_STYLE_BTN_BUTTON          = 0x00010000;
static constexpr DWORD KS_TF_LBI_STYLE_BTN_MENU            = 0x00020000;
static constexpr DWORD KS_TF_LBI_STYLE_BTN_TOGGLE          = 0x00040000;
static constexpr DWORD KS_TF_LBI_ICON                      = 0x00000001;
static constexpr DWORD KS_TF_LBI_TEXT                      = 0x00000002;
static constexpr DWORD KS_TF_LBI_TOOLTIP                   = 0x00000004;
static constexpr DWORD KS_TF_LBI_BITMAP                    = 0x00000008;
static constexpr DWORD KS_TF_LBI_BALLOON                   = 0x00000010;
static constexpr DWORD KS_TF_LBI_STATUS                    = 0x00010000;
static constexpr DWORD KS_TF_LBMENUF_CHECKED               = 0x00000001;
static constexpr DWORD KS_TF_LBMENUF_SEPARATOR             = 0x00000004;
static constexpr LONG  KS_TF_CONVERSIONMODE_ALPHANUMERIC   = 0x0000;
static constexpr LONG  KS_TF_CONVERSIONMODE_NATIVE         = 0x0001;

// Embedded icon resource IDs (defined in resource.rc)
static constexpr WORD IDI_KS_BRANDING       = 101;
static constexpr WORD IDI_KS_MODE_ZH_DARK   = 102;
static constexpr WORD IDI_KS_MODE_EN_DARK   = 103;
static constexpr WORD IDI_KS_MODE_ZH_LIGHT  = 104;
static constexpr WORD IDI_KS_MODE_EN_LIGHT  = 105;
static constexpr WORD IDI_KS_MODE_MIX_DARK  = 106;
static constexpr WORD IDI_KS_MODE_MIX_LIGHT = 107;

// Language ID: Chinese (Traditional, Hong Kong SAR) = 0x0C04
static constexpr LANGID KONGSTROKE_LANGID = 0x0C04;

// String constants
static constexpr const wchar_t* KONGSTROKE_CLSID_STR   = L"{6F8B3E21-4C9A-4D7E-8B12-9A5E3F01C801}";
static constexpr const wchar_t* KONGSTROKE_PROFILE_STR = L"{6F8B3E21-4C9A-4D7E-8B12-9A5E3F01C802}";
static constexpr const wchar_t* KONGSTROKE_TIP_DESC    = L"\x6E2F\x7B46\x8F38\x5165\x6CD5"; // 港筆輸入法
static constexpr const wchar_t* KONGSTROKE_VERSION_W   = L"1.0.10";
