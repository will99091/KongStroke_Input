#include "candidate_ui.h"

#include <algorithm>
#include <cstdio>

namespace ks {

static const wchar_t* kCandClassName = L"KongStroke_CandidateWnd_v012";
static const wchar_t* kToastClassName = L"KongStroke_ModeToastWnd_v012";
static const wchar_t* kSquiggleClassName = L"KongStroke_SquiggleWnd_v107";
static constexpr COLORREF kSquiggleColorKey = RGB(255, 0, 255);
static constexpr UINT_PTR kToastTimerId = 1001;
static constexpr UINT_PTR kEngRefreshTimerId = 1002;
static constexpr UINT WM_KS_DEFERRED_REPLACE = WM_APP + 101;

static std::wstring Utf8ToW(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0) return L"";
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

static bool IsWindowsLightTheme() {
    HKEY hKey = nullptr;
    DWORD val = 1; // default light
    DWORD sz = sizeof(val);
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                      0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        RegQueryValueExW(hKey, L"AppsUseLightTheme", nullptr, nullptr, (LPBYTE)&val, &sz);
        RegCloseKey(hKey);
    }
    return val != 0;
}

static COLORREF ReadWindowsAccentColor(bool light) {
    COLORREF fallback = light ? RGB(0, 103, 192) : RGB(96, 205, 255);
    HKEY hKey = nullptr;
    DWORD abgr = 0;
    DWORD sz = sizeof(abgr);
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        bool ok = (RegQueryValueExW(hKey, L"AccentColor", nullptr, nullptr, (LPBYTE)&abgr, &sz) == ERROR_SUCCESS);
        RegCloseKey(hKey);
        if (ok) {
            int r = (int)(abgr & 0xFFu);
            int g = (int)((abgr >> 8) & 0xFFu);
            int b = (int)((abgr >> 16) & 0xFFu);
            double luma = (0.299 * r + 0.587 * g + 0.114 * b) / 255.0;
            if (!light && luma < 0.55) {
                r = (int)(r + (255 - r) * 0.42);
                g = (int)(g + (255 - g) * 0.42);
                b = (int)(b + (255 - b) * 0.42);
            } else if (light && luma > 0.52) {
                r = (int)(r * 0.70);
                g = (int)(g * 0.70);
                b = (int)(b * 0.70);
            }
            return RGB(r, g, b);
        }
    }
    return fallback;
}

static void ApplyWin11PopupChrome(HWND hwnd, DWORD cornerPref) {
    if (!hwnd) return;
    // DWMWA_USE_IMMERSIVE_DARK_MODE = 20, DWMWA_WINDOW_CORNER_PREFERENCE = 33, DWMWA_BORDER_COLOR = 34
    typedef HRESULT(WINAPI* DwmSetWindowAttributeFn)(HWND, DWORD, LPCVOID, DWORD);
    HMODULE dwm = GetModuleHandleW(L"dwmapi.dll");
    if (!dwm) dwm = LoadLibraryW(L"dwmapi.dll");
    if (dwm) {
        auto fn = reinterpret_cast<DwmSetWindowAttributeFn>(
            reinterpret_cast<void*>(GetProcAddress(dwm, "DwmSetWindowAttribute")));
        if (fn) {
            bool light = IsWindowsLightTheme();
            BOOL dark = light ? FALSE : TRUE;
            fn(hwnd, 20, &dark, sizeof(dark));
            fn(hwnd, 33, &cornerPref, sizeof(cornerPref));
            COLORREF borderCol = light ? RGB(214, 214, 214) : RGB(68, 68, 68);
            fn(hwnd, 34, &borderCol, sizeof(borderCol));
        }
    }
}

static UINT QueryDpiForPoint(POINT pt) {
    typedef HRESULT(WINAPI* GetDpiForMonitorFn)(HMONITOR, int, UINT*, UINT*);
    HMODULE shcore = GetModuleHandleW(L"Shcore.dll");
    if (!shcore) shcore = LoadLibraryW(L"Shcore.dll");
    if (shcore) {
        auto fn = reinterpret_cast<GetDpiForMonitorFn>(
            reinterpret_cast<void*>(GetProcAddress(shcore, "GetDpiForMonitor")));
        if (fn) {
            HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
            UINT dx = 96, dy = 96;
            if (mon && SUCCEEDED(fn(mon, 0, &dx, &dy)) && dx >= 96) {
                return dx;
            }
        }
    }
    HDC hdc = GetDC(nullptr);
    UINT dpi = 96;
    if (hdc) {
        dpi = (UINT)GetDeviceCaps(hdc, LOGPIXELSX);
        ReleaseDC(nullptr, hdc);
    }
    return dpi >= 96 ? dpi : 96;
}

static void FillRoundedRect(HDC hdc, const RECT& rc, int radius, COLORREF color) {
    HBRUSH br = CreateSolidBrush(color);
    HPEN pen = CreatePen(PS_SOLID, 1, color);
    HGDIOBJ oldBr = SelectObject(hdc, br);
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, radius, radius);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBr);
    DeleteObject(pen);
    DeleteObject(br);
}

CandidateWindow::~CandidateWindow() {
    Destroy();
}

bool CandidateWindow::Create(HINSTANCE hInst,
                             std::function<void(int)> onSelectSlot,
                             std::function<void(InputMode)> onExternalModeChange,
                             std::function<void()> onThemeChanged,
                             std::function<void()> onDismissLiteral,
                             std::function<void()> onDeferredReplace) {
    hInst_ = hInst;
    onSelectSlot_ = std::move(onSelectSlot);
    onExternalModeChange_ = std::move(onExternalModeChange);
    onThemeChanged_ = std::move(onThemeChanged);
    onDismissLiteral_ = std::move(onDismissLiteral);
    onDeferredReplace_ = std::move(onDeferredReplace);
    wmModeChanged_ = RegisterWindowMessageW(L"KongStrokeStandalone_ModeChanged");

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    // Avoid legacy CS_DROPSHADOW (spawns a separate SysShadow topmost HWND that triggers
    // desktop-wide cursor re-evaluation/flicker on every move/resize); Windows 11 DWM
    // DWMWCP_ROUND already provides native Fluent rounded shadow.
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = CandidateWindow::WndProc;
    wc.hInstance = hInst_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kCandClassName;
    RegisterClassExW(&wc);

    WNDCLASSEXW tc = {};
    tc.cbSize = sizeof(tc);
    tc.style = CS_HREDRAW | CS_VREDRAW;
    tc.lpfnWndProc = CandidateWindow::ToastWndProc;
    tc.hInstance = hInst_;
    tc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    tc.lpszClassName = kToastClassName;
    RegisterClassExW(&tc);

    WNDCLASSEXW sc = {};
    sc.cbSize = sizeof(sc);
    sc.style = CS_HREDRAW | CS_VREDRAW;
    sc.lpfnWndProc = CandidateWindow::SquiggleWndProc;
    sc.hInstance = hInst_;
    sc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    sc.lpszClassName = kSquiggleClassName;
    RegisterClassExW(&sc);

    hwnd_ = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
        kCandClassName, L"",
        WS_POPUP | WS_CLIPCHILDREN,
        0, 0, 140, 40,
        nullptr, nullptr, hInst_, this
    );

    toastHwnd_ = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT,
        kToastClassName, L"",
        WS_POPUP,
        0, 0, 44, 36,
        nullptr, nullptr, hInst_, this
    );

    squiggleHwnd_ = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT | WS_EX_LAYERED,
        kSquiggleClassName, L"",
        WS_POPUP,
        0, 0, 40, 6,
        nullptr, nullptr, hInst_, this
    );
    if (squiggleHwnd_) {
        SetLayeredWindowAttributes(squiggleHwnd_, kSquiggleColorKey, 255, LWA_COLORKEY);
    }

    visible_ = false;
    lastX_ = -99999;
    lastY_ = -99999;
    lastW_ = 0;
    lastH_ = 0;
    squiggleVisible_ = false;
    sqX_ = -99999;
    sqY_ = -99999;
    sqW_ = 0;
    sqH_ = 0;

    RefreshThemeCache();
    EnsureFonts(96);
    return hwnd_ != nullptr;
}

void CandidateWindow::PostDeferredReplace() {
    if (hwnd_) {
        PostMessageW(hwnd_, WM_KS_DEFERRED_REPLACE, 0, 0);
    }
}

void CandidateWindow::ScheduleEngRefresh(UINT delayMs) {
    if (hwnd_) {
        // Re-arming the same timer id simply restarts it (coalesces fast typing)
        SetTimer(hwnd_, kEngRefreshTimerId, delayMs, nullptr);
    }
}

void CandidateWindow::CancelEngRefresh() {
    if (hwnd_) {
        KillTimer(hwnd_, kEngRefreshTimerId);
    }
}

void CandidateWindow::RefreshThemeCache() {
    cachedLight_ = IsWindowsLightTheme();
    cachedAccent_ = ReadWindowsAccentColor(cachedLight_);
    if (hwnd_) {
        ApplyWin11PopupChrome(hwnd_, 2); // DWMWCP_ROUND
    }
    if (toastHwnd_) {
        ApplyWin11PopupChrome(toastHwnd_, 3); // DWMWCP_ROUNDSMALL
    }
}

void CandidateWindow::Destroy() {
    visible_ = false;
    squiggleVisible_ = false;
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    if (toastHwnd_) {
        DestroyWindow(toastHwnd_);
        toastHwnd_ = nullptr;
    }
    if (squiggleHwnd_) {
        DestroyWindow(squiggleHwnd_);
        squiggleHwnd_ = nullptr;
    }
    if (fontMain_)    { DeleteObject(fontMain_);    fontMain_ = nullptr; }
    if (fontLabel_)   { DeleteObject(fontLabel_);   fontLabel_ = nullptr; }
    if (fontHeader_)  { DeleteObject(fontHeader_);  fontHeader_ = nullptr; }
    if (fontPage_)    { DeleteObject(fontPage_);    fontPage_ = nullptr; }
    if (fontEng_)     { DeleteObject(fontEng_);     fontEng_ = nullptr; }
    if (fontEngBold_) { DeleteObject(fontEngBold_); fontEngBold_ = nullptr; }
    if (fontEngZh_)   { DeleteObject(fontEngZh_);   fontEngZh_ = nullptr; }
}

void CandidateWindow::EnsureFonts(UINT dpi) {
    if (fontMain_ && currentDpi_ == dpi) return;
    currentDpi_ = dpi;
    if (fontMain_)    DeleteObject(fontMain_);
    if (fontLabel_)   DeleteObject(fontLabel_);
    if (fontHeader_)  DeleteObject(fontHeader_);
    if (fontPage_)    DeleteObject(fontPage_);
    if (fontEng_)     DeleteObject(fontEng_);
    if (fontEngBold_) DeleteObject(fontEngBold_);
    if (fontEngZh_)   DeleteObject(fontEngZh_);

    auto makeFont = [&](int pt, int weight, const wchar_t* face) -> HFONT {
        int h = -MulDiv(pt, (int)dpi, 72);
        return CreateFontW(h, 0, 0, 0, weight, FALSE, FALSE, FALSE,
                           DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                           CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face);
    };

    // Windows 11 Microsoft Quick (速成) Fluent typography + Segoe UI / JhengHei bilingual QuickType bar
    fontMain_    = makeFont(13, FW_NORMAL,   L"Microsoft JhengHei UI");
    fontLabel_   = makeFont(10, FW_NORMAL,   L"Segoe UI");
    fontHeader_  = makeFont(11, FW_SEMIBOLD, L"Microsoft JhengHei UI");
    fontPage_    = makeFont(9,  FW_NORMAL,   L"Segoe UI");
    fontEng_     = makeFont(11, FW_NORMAL,   L"Segoe UI");
    fontEngBold_ = makeFont(11, FW_SEMIBOLD, L"Segoe UI");
    fontEngZh_   = makeFont(9,  FW_NORMAL,   L"Microsoft JhengHei UI");

    padX_    = MulDiv(12, (int)dpi, 96);
    padY_    = MulDiv(6,  (int)dpi, 96);
    headerH_ = MulDiv(30, (int)dpi, 96);
    rowH_    = MulDiv(30, (int)dpi, 96);
}

void CandidateWindow::UpdateAndShow(const KeyResult& state, const RECT& caretRect, const RECT* wordRect) {
    if (!hwnd_) return;
    if (!state.show_candidates || state.page_cands.empty()) {
        Hide();
        return;
    }

    isEngBar_ = state.is_eng_bar;
    engAutoCorrectArmed_ = state.eng_autocorrect_armed;
    engIsTypo_ = state.is_eng_bar && state.eng_is_typo;
    engLiteralText_ = Utf8ToW(state.eng_literal_text);

    headerText_ = Utf8ToW(state.header_text);
    if (!isEngBar_ && state.total_pages > 1) {
        wchar_t pbuf[32];
        swprintf(pbuf, 32, L"%d/%d", state.page_no + 1, state.total_pages);
        pageText_ = pbuf;
    } else {
        pageText_.clear();
    }

    rows_.clear();
    rows_.reserve(state.page_cands.size());
    engHasZh_ = false;
    for (const auto& c : state.page_cands) {
        Row r;
        // Strip trailing dot for cleaner Windows 11 速成 look ("1", "2", ... or "0", "9", ...)
        std::string lbl = c.label;
        if (!lbl.empty() && lbl.back() == '.') lbl.pop_back();
        r.label = Utf8ToW(lbl);
        r.text = Utf8ToW(c.text);
        r.comment = Utf8ToW(c.comment);
        if (isEngBar_ && !r.comment.empty()) {
            engHasZh_ = true;
        }
        r.isRad = c.is_rad;
        rows_.push_back(std::move(r));
    }
    hoverRow_ = -1;

    // Show/hide crisp red wavy underline right under misspelled words!
    if (engIsTypo_) {
        UpdateSquiggle(state, caretRect, wordRect);
    } else {
        HideSquiggle();
    }

    int x = 0, y = 0;
    MeasureAndComputePos(caretRect, x, y);

    bool alreadyVisible = visible_ && IsWindowVisible(hwnd_);
    if (!alreadyVisible) {
        // Atomic move + resize + topmost + show in ONE call (avoids extra ShowWindow cursor churn)
        SetWindowPos(hwnd_, HWND_TOPMOST, x, y, winW_, winH_,
                     SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_SHOWWINDOW);
        visible_ = true;
        lastX_ = x;
        lastY_ = y;
        lastW_ = winW_;
        lastH_ = winH_;
    } else if (x != lastX_ || y != lastY_ || winW_ != lastW_ || winH_ != lastH_) {
        // Already visible: NEVER touch Z-order (SWP_NOZORDER) so Win32k doesn't broadcast
        // WM_SETCURSOR / flicker the desktop mouse cursor on every keystroke!
        UINT flags = SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER;
        if (x == lastX_ && y == lastY_) flags |= SWP_NOMOVE;
        if (winW_ == lastW_ && winH_ == lastH_) flags |= SWP_NOSIZE;
        SetWindowPos(hwnd_, nullptr, x, y, winW_, winH_, flags);
        lastX_ = x;
        lastY_ = y;
        lastW_ = winW_;
        lastH_ = winH_;
    }

    InvalidateRect(hwnd_, nullptr, FALSE);
    UpdateWindow(hwnd_);
}

void CandidateWindow::Hide() {
    if (hwnd_ && (visible_ || IsWindowVisible(hwnd_))) {
        ShowWindow(hwnd_, SW_HIDE);
    }
    visible_ = false;
    hoverRow_ = -1;
    HideSquiggle();
}

void CandidateWindow::HideSquiggle() {
    if (squiggleHwnd_ && (squiggleVisible_ || IsWindowVisible(squiggleHwnd_))) {
        ShowWindow(squiggleHwnd_, SW_HIDE);
    }
    squiggleVisible_ = false;
}

void CandidateWindow::UpdateSquiggle(const KeyResult& state, const RECT& caretRect, const RECT* wordRect) {
    if (!squiggleHwnd_) return;

    bool hasWordRect = (wordRect != nullptr && (wordRect->right - wordRect->left) >= 8 &&
                        (wordRect->bottom > wordRect->top));
    bool hasCaretRect = (caretRect.left != 0 || caretRect.top != 0 || caretRect.right != 0 || caretRect.bottom != 0);
    if (!hasWordRect && !hasCaretRect) {
        HideSquiggle();
        return;
    }

    POINT anchor = hasWordRect ? POINT{wordRect->left, wordRect->bottom} : POINT{caretRect.left, caretRect.bottom};
    UINT dpi = QueryDpiForPoint(anchor);

    int x1 = 0, x2 = 0, yBot = 0;
    if (hasWordRect) {
        x1 = wordRect->left;
        x2 = wordRect->right;
        yBot = wordRect->bottom;
    } else {
        int lineH = (int)(caretRect.bottom - caretRect.top);
        if (lineH < MulDiv(12, (int)dpi, 96) || lineH > MulDiv(48, (int)dpi, 96)) {
            lineH = MulDiv(18, (int)dpi, 96);
        }
        int beforeN = state.eng_before_len;
        int afterN  = state.eng_after_len;
        if (beforeN <= 0 && afterN <= 0) {
            beforeN = (int)state.eng_literal_text.size();
        }
        double charW = (double)lineH * 0.48;
        x1 = (int)(caretRect.left - beforeN * charW);
        x2 = (int)(caretRect.left + afterN * charW);
        yBot = caretRect.bottom;
    }

    int sqW = std::max<int>(MulDiv(12, (int)dpi, 96), x2 - x1);
    int sqH = std::max<int>(4, MulDiv(5, (int)dpi, 96));
    int sqX = x1;
    int sqY = yBot - 1;

    HMONITOR mon = MonitorFromPoint(anchor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    if (mon && GetMonitorInfoW(mon, &mi)) {
        if (sqX < mi.rcWork.left) {
            sqW -= (mi.rcWork.left - sqX);
            sqX = mi.rcWork.left;
        }
        if (sqX + sqW > mi.rcWork.right) {
            sqW = mi.rcWork.right - sqX;
        }
        if (sqW < 8 || sqY < mi.rcWork.top || sqY > mi.rcWork.bottom) {
            HideSquiggle();
            return;
        }
    }

    bool alreadyVis = squiggleVisible_ && IsWindowVisible(squiggleHwnd_);
    if (!alreadyVis) {
        SetWindowPos(squiggleHwnd_, HWND_TOPMOST, sqX, sqY, sqW, sqH,
                     SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_SHOWWINDOW);
        squiggleVisible_ = true;
        sqX_ = sqX; sqY_ = sqY; sqW_ = sqW; sqH_ = sqH;
    } else if (sqX != sqX_ || sqY != sqY_ || sqW != sqW_ || sqH != sqH_) {
        UINT flags = SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER;
        if (sqX == sqX_ && sqY == sqY_) flags |= SWP_NOMOVE;
        if (sqW == sqW_ && sqH == sqH_) flags |= SWP_NOSIZE;
        SetWindowPos(squiggleHwnd_, nullptr, sqX, sqY, sqW, sqH, flags);
        sqX_ = sqX; sqY_ = sqY; sqW_ = sqW; sqH_ = sqH;
    }
    InvalidateRect(squiggleHwnd_, nullptr, FALSE);
    UpdateWindow(squiggleHwnd_);
}

bool CandidateWindow::IsVisible() const {
    return visible_ && hwnd_ && IsWindowVisible(hwnd_);
}

void CandidateWindow::ShowModeToast(InputMode mode, const RECT& caretRect) {
    if (!toastHwnd_) return;
    POINT pt = { caretRect.left, caretRect.bottom };
    if (pt.x == 0 && pt.y == 0) GetCursorPos(&pt);
    UINT dpi = QueryDpiForPoint(pt);
    EnsureFonts(dpi);

    if (mode == InputMode::Mixed) {
        toastText_ = L"\x6DF7"; // 混
    } else if (mode == InputMode::ChineseOnly) {
        toastText_ = L"\x4E2D"; // 中
    } else {
        toastText_ = L"\x82F1"; // 英
    }
    int w = MulDiv(40, (int)dpi, 96);
    int h = MulDiv(36, (int)dpi, 96);

    HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    RECT work = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    if (mon && GetMonitorInfoW(mon, &mi)) work = mi.rcWork;

    int x = pt.x + 6;
    int y = pt.y + 8;
    if (x + w > work.right) x = work.right - w - 6;
    if (x < work.left) x = work.left + 6;
    if (y + h > work.bottom) y = std::max<int>(work.top + 6, caretRect.top - h - 8);

    if (IsWindowVisible(toastHwnd_)) {
        SetWindowPos(toastHwnd_, nullptr, x, y, w, h, SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER);
    } else {
        SetWindowPos(toastHwnd_, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_SHOWWINDOW);
    }
    InvalidateRect(toastHwnd_, nullptr, FALSE);
    UpdateWindow(toastHwnd_);
    SetTimer(toastHwnd_, kToastTimerId, 750, nullptr);
}

void CandidateWindow::MeasureAndComputePos(const RECT& caretRect, int& outX, int& outY) {
    POINT anchor = { caretRect.left, caretRect.bottom };
    if (caretRect.left == 0 && caretRect.top == 0 && caretRect.right == 0 && caretRect.bottom == 0) {
        GetCursorPos(&anchor);
        anchor.x += 14;
        anchor.y += 20;
    }
    UINT dpi = QueryDpiForPoint(anchor);
    EnsureFonts(dpi);

    HMONITOR mon = MonitorFromPoint(anchor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    RECT work = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    if (mon && GetMonitorInfoW(mon, &mi)) work = mi.rcWork;

    int workW = std::max<int>(160, (int)(work.right - work.left) - 12);
    int workH = std::max<int>(120, (int)(work.bottom - work.top) - 12);

    if (isEngBar_) {
        // Sleek iPhone QuickType horizontal bilingual pill bar (NO repeated literal word pill!)
        engPills_.clear();
        int barH = MulDiv(engHasZh_ ? 52 : 36, (int)dpi, 96);
        int outerX = MulDiv(5, (int)dpi, 96);
        int outerY = MulDiv(4, (int)dpi, 96);
        int pillPadX = MulDiv(11, (int)dpi, 96);
        int pillGap = MulDiv(5, (int)dpi, 96);
        int lblGap = MulDiv(5, (int)dpi, 96);

        HDC hdc = GetDC(hwnd_);
        int curX = 1 + outerX;
        int pillTop = 1 + outerY;
        int pillBot = barH - 1 - outerY;

        auto measurePill = [&](const std::wstring& lbl, const std::wstring& txt, const std::wstring& zh, bool bold) -> int {
            SIZE szL = {}, szT = {}, szZ = {};
            if (hdc) {
                HGDIOBJ old = SelectObject(hdc, fontLabel_);
                if (!lbl.empty()) GetTextExtentPoint32W(hdc, lbl.c_str(), (int)lbl.size(), &szL);
                SelectObject(hdc, bold ? fontEngBold_ : fontEng_);
                if (!txt.empty()) GetTextExtentPoint32W(hdc, txt.c_str(), (int)txt.size(), &szT);
                if (!zh.empty()) {
                    SelectObject(hdc, fontEngZh_);
                    GetTextExtentPoint32W(hdc, zh.c_str(), (int)zh.size(), &szZ);
                }
                SelectObject(hdc, old);
            } else {
                szT.cx = (LONG)(txt.size() * MulDiv(8, (int)dpi, 96));
                szZ.cx = (LONG)(zh.size() * MulDiv(12, (int)dpi, 96));
            }
            int topW = szT.cx + (szL.cx > 0 ? (szL.cx + lblGap) : 0);
            int contentW = std::max<int>(topW, szZ.cx);
            int w = pillPadX * 2 + contentW;
            return std::max<int>(w, MulDiv(52, (int)dpi, 96));
        };

        for (int i = 0; i < (int)rows_.size(); ++i) {
            EngPill p;
            p.slotIdx = i;
            p.label = rows_[i].label;
            p.text = rows_[i].text;
            p.zh = rows_[i].comment;
            p.isPrimaryArmed = (i == 0 && engAutoCorrectArmed_);
            int pw = measurePill(p.label, p.text, p.zh, p.isPrimaryArmed || i == 0);
            p.rc = {curX, pillTop, curX + pw, pillBot};
            engPills_.push_back(std::move(p));
            curX += pw + pillGap;
        }
        if (hdc) ReleaseDC(hwnd_, hdc);

        int totalW = curX - pillGap + outerX + 1;
        winW_ = std::min<int>(std::max<int>(totalW, MulDiv(96, (int)dpi, 96)), workW);
        winH_ = std::min<int>(barH, workH);
    } else {
        HDC hdc = GetDC(hwnd_);
        int maxW = MulDiv(136, (int)dpi, 96);

        if (hdc) {
            SIZE szH = {}, szP = {};
            HGDIOBJ old = SelectObject(hdc, fontHeader_);
            if (!headerText_.empty()) GetTextExtentPoint32W(hdc, headerText_.c_str(), (int)headerText_.size(), &szH);
            SelectObject(hdc, fontPage_);
            if (!pageText_.empty()) GetTextExtentPoint32W(hdc, pageText_.c_str(), (int)pageText_.size(), &szP);
            int hdrW = padX_ * 2 + szH.cx + (szP.cx > 0 ? (szP.cx + MulDiv(18, (int)dpi, 96)) : 0);
            if (hdrW > maxW) maxW = hdrW;

            int labelGap = MulDiv(10, (int)dpi, 96);
            int cmtGap = MulDiv(6, (int)dpi, 96);
            for (const auto& r : rows_) {
                SIZE szL = {}, szT = {}, szC = {};
                SelectObject(hdc, fontLabel_);
                GetTextExtentPoint32W(hdc, r.label.c_str(), (int)r.label.size(), &szL);
                SelectObject(hdc, fontMain_);
                GetTextExtentPoint32W(hdc, r.text.c_str(), (int)r.text.size(), &szT);
                if (!r.comment.empty()) {
                    GetTextExtentPoint32W(hdc, r.comment.c_str(), (int)r.comment.size(), &szC);
                }
                int rw = padX_ * 2 + MulDiv(8, (int)dpi, 96) + szL.cx + labelGap + szT.cx + (szC.cx > 0 ? (cmtGap + szC.cx) : 0);
                if (rw > maxW) maxW = rw;
            }
            SelectObject(hdc, old);
            ReleaseDC(hwnd_, hdc);
        }

        winW_ = std::min<int>(maxW + 2, workW);
        winH_ = std::min<int>(2 + headerH_ + 1 + padY_ + (int)rows_.size() * rowH_ + padY_, workH);
    }

    int margin = MulDiv(engIsTypo_ ? 9 : 6, (int)dpi, 96);
    int x = anchor.x;
    int y = anchor.y + margin;
    if (x + winW_ > work.right) x = work.right - winW_ - margin;
    if (x < work.left) x = work.left + margin;
    if (y + winH_ > work.bottom) {
        int above = caretRect.top - winH_ - MulDiv(6, (int)dpi, 96);
        if (above >= work.top) y = above;
        else y = work.bottom - winH_ - margin;
    }
    if (y < work.top) y = work.top + margin;

    outX = x;
    outY = y;
}

int CandidateWindow::HitTestPoint(int x, int y) const {
    if (isEngBar_) {
        POINT pt = {x, y};
        for (const auto& p : engPills_) {
            if (PtInRect(&p.rc, pt)) {
                return p.slotIdx;
            }
        }
        return -1;
    }
    int top = 1 + headerH_ + 1 + padY_;
    if (y < top) return -1;
    int idx = (y - top) / rowH_;
    if (idx < 0 || idx >= (int)rows_.size()) return -1;
    return idx;
}

void CandidateWindow::PaintEngBar(HDC hdc, int w, int h) {
    RECT rc = {0, 0, w, h};
    const bool light = cachedLight_;
    const COLORREF colAccent = cachedAccent_;

    const COLORREF colBg        = light ? RGB(249, 249, 249) : RGB(44, 44, 44);
    const COLORREF colBorder    = light ? RGB(214, 214, 214) : RGB(68, 68, 68);
    const COLORREF colDivider   = light ? RGB(224, 224, 224) : RGB(64, 64, 64);
    const COLORREF colHoverBg   = light ? RGB(232, 232, 232) : RGB(64, 64, 64);
    const COLORREF colSubtleBg  = light ? RGB(238, 242, 248) : RGB(56, 62, 70);
    const COLORREF colMainTxt   = light ? RGB(24, 24, 24)    : RGB(255, 255, 255);
    const COLORREF colMutedTxt  = light ? RGB(100, 100, 100) : RGB(178, 178, 178);
    const COLORREF colZhTxt     = light ? RGB(92, 98, 110)   : RGB(188, 194, 204);

    // Pick high-contrast foreground text on the accent blue pill
    double accLuma = (0.299 * GetRValue(colAccent) + 0.587 * GetGValue(colAccent) + 0.114 * GetBValue(colAccent)) / 255.0;
    const COLORREF colAccentTxt = (accLuma > 0.62) ? RGB(16, 16, 16) : RGB(255, 255, 255);
    const COLORREF colAccentLbl = (accLuma > 0.62) ? RGB(40, 40, 40) : RGB(225, 240, 255);
    const COLORREF colAccentZh  = (accLuma > 0.62) ? RGB(30, 38, 48) : RGB(232, 244, 255);

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ oldBmp = SelectObject(memDC, bmp);

    HBRUSH bgBrush = CreateSolidBrush(colBg);
    FillRect(memDC, &rc, bgBrush);
    DeleteObject(bgBrush);

    SetBkMode(memDC, TRANSPARENT);
    int pillRad = MulDiv(10, (int)currentDpi_, 96);
    int lblGap  = MulDiv(5, (int)currentDpi_, 96);
    int divPadY = MulDiv(10, (int)currentDpi_, 96);

    HGDIOBJ oldFont = SelectObject(memDC, fontEng_);
    for (size_t i = 0; i < engPills_.size(); ++i) {
        const EngPill& p = engPills_[i];
        bool isHover = (hoverRow_ == p.slotIdx);

        if (p.isPrimaryArmed) {
            FillRoundedRect(memDC, p.rc, pillRad, colAccent);
        } else if (isHover) {
            FillRoundedRect(memDC, p.rc, pillRad, colHoverBg);
        } else if (!engAutoCorrectArmed_ && p.slotIdx == 0) {
            // Subtle iPhone predictive highlight on top completion (Tab accepts!)
            FillRoundedRect(memDC, p.rc, pillRad, colSubtleBg);
        }

        // Measure label + English text to center cleanly inside pill
        SIZE szL = {}, szT = {};
        if (!p.label.empty()) {
            SelectObject(memDC, fontLabel_);
            GetTextExtentPoint32W(memDC, p.label.c_str(), (int)p.label.size(), &szL);
        }
        bool useBold = p.isPrimaryArmed || (!engAutoCorrectArmed_ && p.slotIdx == 0);
        SelectObject(memDC, useBold ? fontEngBold_ : fontEng_);
        GetTextExtentPoint32W(memDC, p.text.c_str(), (int)p.text.size(), &szT);

        int topRowW = szT.cx + (szL.cx > 0 ? (szL.cx + lblGap) : 0);
        int startX = p.rc.left + std::max<int>(2, (int)((p.rc.right - p.rc.left) - topRowW) / 2);

        int pillH = (int)(p.rc.bottom - p.rc.top);
        int topRowTop = p.rc.top;
        int topRowBot = engHasZh_ ? (p.rc.top + (pillH * 56) / 100) : p.rc.bottom;

        if (!p.label.empty()) {
            SelectObject(memDC, fontLabel_);
            SetTextColor(memDC, p.isPrimaryArmed ? colAccentLbl : colMutedTxt);
            RECT lRc = {startX, topRowTop, startX + szL.cx + 2, topRowBot};
            DrawTextW(memDC, p.label.c_str(), (int)p.label.size(), &lRc,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            startX += szL.cx + lblGap;
        }

        SelectObject(memDC, useBold ? fontEngBold_ : fontEng_);
        SetTextColor(memDC, p.isPrimaryArmed ? colAccentTxt : colMainTxt);
        RECT tRc = {startX, topRowTop, p.rc.right - 2, topRowBot};
        DrawTextW(memDC, p.text.c_str(), (int)p.text.size(), &tRc,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        if (engHasZh_ && !p.zh.empty()) {
            SelectObject(memDC, fontEngZh_);
            SetTextColor(memDC, p.isPrimaryArmed ? colAccentZh : colZhTxt);
            RECT zRc = {p.rc.left + 3, topRowBot - MulDiv(2, (int)currentDpi_, 96), p.rc.right - 3, p.rc.bottom - 1};
            DrawTextW(memDC, p.zh.c_str(), (int)p.zh.size(), &zRc,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        }

        // Subtle divider between adjacent pills (skip adjacent to solid blue armed pill)
        if (i + 1 < engPills_.size() && !p.isPrimaryArmed && !engPills_[i + 1].isPrimaryArmed) {
            int divX = (p.rc.right + engPills_[i + 1].rc.left) / 2;
            RECT dRc = {divX, divPadY, divX + 1, h - divPadY};
            HBRUSH dBr = CreateSolidBrush(colDivider);
            FillRect(memDC, &dRc, dBr);
            DeleteObject(dBr);
        }
    }

    HBRUSH brdBrush = CreateSolidBrush(colBorder);
    FrameRect(memDC, &rc, brdBrush);
    DeleteObject(brdBrush);

    SelectObject(memDC, oldFont);
    BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDC);
}

void CandidateWindow::Paint(HDC hdc) {
    RECT rc;
    GetClientRect(hwnd_, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    if (isEngBar_) {
        PaintEngBar(hdc, w, h);
        return;
    }

    const bool light = cachedLight_;
    const COLORREF colAccent = cachedAccent_;

    // Windows 11 Microsoft Quick (速成) Fluent Palette (Auto Light / Dark + System Accent)
    const COLORREF colBg        = light ? RGB(249, 249, 249) : RGB(44, 44, 44);
    const COLORREF colHeaderBg  = light ? RGB(242, 242, 242) : RGB(36, 36, 36);
    const COLORREF colBorder    = light ? RGB(214, 214, 214) : RGB(68, 68, 68);
    const COLORREF colDivider   = light ? RGB(228, 228, 228) : RGB(58, 58, 58);
    const COLORREF colHeaderTxt = light ? RGB(26, 26, 26)    : RGB(245, 245, 245);
    const COLORREF colPageTxt   = light ? RGB(105, 105, 105) : RGB(165, 165, 165);
    const COLORREF colLabelTxt  = light ? RGB(102, 102, 102) : RGB(160, 160, 160);
    const COLORREF colMainTxt   = light ? RGB(24, 24, 24)    : RGB(255, 255, 255);
    const COLORREF colRadTxt    = colAccent;
    const COLORREF colSelBg     = light ? RGB(234, 234, 234) : RGB(62, 62, 62);

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ oldBmp = SelectObject(memDC, bmp);

    // Main Fluent surface background
    HBRUSH bgBrush = CreateSolidBrush(colBg);
    FillRect(memDC, &rc, bgBrush);
    DeleteObject(bgBrush);

    // Header strip (strokes + page indicator)
    RECT hdrRc = {1, 1, w - 1, 1 + headerH_};
    HBRUSH hdrBrush = CreateSolidBrush(colHeaderBg);
    FillRect(memDC, &hdrRc, hdrBrush);
    DeleteObject(hdrBrush);

    // Subtle 1px divider below header
    RECT divRc = {1, 1 + headerH_, w - 1, 2 + headerH_};
    HBRUSH divBrush = CreateSolidBrush(colDivider);
    FillRect(memDC, &divRc, divBrush);
    DeleteObject(divBrush);

    SetBkMode(memDC, TRANSPARENT);

    // Header text
    HGDIOBJ oldFont = SelectObject(memDC, fontHeader_);
    SetTextColor(memDC, colHeaderTxt);
    RECT hdrTextRc = {1 + padX_, 1, w - 1 - padX_, 1 + headerH_};
    DrawTextW(memDC, headerText_.c_str(), (int)headerText_.size(), &hdrTextRc,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    if (!pageText_.empty()) {
        SelectObject(memDC, fontPage_);
        SetTextColor(memDC, colPageTxt);
        DrawTextW(memDC, pageText_.c_str(), (int)pageText_.size(), &hdrTextRc,
                  DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    // Candidate rows (Windows 11 速成 style: rounded selection pill + 3px left accent indicator!)
    int y = 2 + headerH_ + padY_;
    int activeRow = (hoverRow_ >= 0) ? hoverRow_ : 0;
    int pillInsetX = MulDiv(5, (int)currentDpi_, 96);
    int pillInsetY = MulDiv(1, (int)currentDpi_, 96);
    int pillRad    = MulDiv(8, (int)currentDpi_, 96);
    int accentW    = MulDiv(3, (int)currentDpi_, 96);
    int accentPadY = MulDiv(6, (int)currentDpi_, 96);
    int labelGap   = MulDiv(10, (int)currentDpi_, 96);
    int cmtGap     = MulDiv(6, (int)currentDpi_, 96);

    for (int i = 0; i < (int)rows_.size(); ++i) {
        bool isActive = (i == activeRow);
        if (isActive) {
            RECT pillRc = {1 + pillInsetX, y + pillInsetY, w - 1 - pillInsetX, y + rowH_ - pillInsetY};
            FillRoundedRect(memDC, pillRc, pillRad, colSelBg);

            // Windows 11 Fluent vertical accent bar on left edge of active candidate!
            RECT accRc = {pillRc.left + MulDiv(2, (int)currentDpi_, 96),
                          pillRc.top + accentPadY,
                          pillRc.left + MulDiv(2, (int)currentDpi_, 96) + accentW,
                          pillRc.bottom - accentPadY};
            FillRoundedRect(memDC, accRc, accentW, colAccent);
        }

        const Row& r = rows_[i];
        int x = 1 + padX_ + MulDiv(4, (int)currentDpi_, 96);

        // Label ("1".."9" or "0".."2")
        SelectObject(memDC, fontLabel_);
        SetTextColor(memDC, isActive ? colMainTxt : colLabelTxt);
        SIZE szL = {};
        GetTextExtentPoint32W(memDC, r.label.c_str(), (int)r.label.size(), &szL);
        RECT lRc = {x, y, x + szL.cx + 2, y + rowH_};
        DrawTextW(memDC, r.label.c_str(), (int)r.label.size(), &lRc,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        x += szL.cx + labelGap;

        // Candidate character/phrase
        SelectObject(memDC, fontMain_);
        SetTextColor(memDC, r.isRad ? colRadTxt : colMainTxt);
        SIZE szT = {};
        GetTextExtentPoint32W(memDC, r.text.c_str(), (int)r.text.size(), &szT);
        RECT tRc = {x, y, w - 1 - padX_, y + rowH_};
        DrawTextW(memDC, r.text.c_str(), (int)r.text.size(), &tRc,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        if (!r.comment.empty()) {
            x += szT.cx + cmtGap;
            SetTextColor(memDC, r.isRad ? colRadTxt : colPageTxt);
            RECT cRc = {x, y, w - 1 - padX_, y + rowH_};
            DrawTextW(memDC, r.comment.c_str(), (int)r.comment.size(), &cRc,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }

        y += rowH_;
    }

    // Subtle 1px outer Fluent border
    HBRUSH brdBrush = CreateSolidBrush(colBorder);
    FrameRect(memDC, &rc, brdBrush);
    DeleteObject(brdBrush);

    SelectObject(memDC, oldFont);
    BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDC);
}

void CandidateWindow::PaintToast(HDC hdc) {
    RECT rc;
    GetClientRect(toastHwnd_, &rc);
    const bool light = cachedLight_;

    COLORREF bg  = light ? RGB(249, 249, 249) : RGB(44, 44, 44);
    COLORREF brd = cachedAccent_;
    COLORREF txt = light ? RGB(20, 20, 20)    : RGB(255, 255, 255);

    HBRUSH bgBrush = CreateSolidBrush(bg);
    FillRect(hdc, &rc, bgBrush);
    DeleteObject(bgBrush);

    HBRUSH brdBrush = CreateSolidBrush(brd);
    FrameRect(hdc, &rc, brdBrush);
    DeleteObject(brdBrush);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, txt);
    HGDIOBJ old = SelectObject(hdc, fontHeader_);
    DrawTextW(hdc, toastText_.c_str(), (int)toastText_.size(), &rc,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(hdc, old);
}

LRESULT CALLBACK CandidateWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    CandidateWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = (CREATESTRUCTW*)lParam;
        self = (CandidateWindow*)cs->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)self);
        return TRUE;
    }
    self = (CandidateWindow*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);

    if (self && msg == WM_KS_DEFERRED_REPLACE) {
        if (self->onDeferredReplace_) {
            self->onDeferredReplace_();
        }
        return 0;
    }

    if (msg == WM_TIMER && wParam == kEngRefreshTimerId) {
        KillTimer(hwnd, kEngRefreshTimerId); // one-shot
        if (self && self->onEngRefresh_) {
            self->onEngRefresh_();
        }
        return 0;
    }

    if (self && self->wmModeChanged_ != 0 && msg == self->wmModeChanged_) {
        if (self->onExternalModeChange_) {
            InputMode m = InputMode::Mixed;
            if (wParam == 1) m = InputMode::ChineseOnly;
            else if (wParam == 2) m = InputMode::English;
            self->onExternalModeChange_(m);
        }
        return 0;
    }

    if (msg == WM_SETTINGCHANGE || msg == WM_THEMECHANGED || msg == 0x0320 /* WM_DWMCOLORIZATIONCOLORCHANGED */) {
        if (self) {
            self->RefreshThemeCache();
            if (self->hwnd_ && IsWindowVisible(self->hwnd_)) InvalidateRect(self->hwnd_, nullptr, FALSE);
            if (self->toastHwnd_ && IsWindowVisible(self->toastHwnd_)) InvalidateRect(self->toastHwnd_, nullptr, FALSE);
            if (self->onThemeChanged_) self->onThemeChanged_();
        }
        return 0;
    }

    switch (msg) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (self) self->Paint(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_MOUSEMOVE: {
            if (self) {
                int x = (short)LOWORD(lParam);
                int y = (short)HIWORD(lParam);
                int hr = self->HitTestPoint(x, y);
                if (hr != self->hoverRow_) {
                    self->hoverRow_ = hr;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                TRACKMOUSEEVENT tme = {};
                tme.cbSize = sizeof(tme);
                tme.dwFlags = TME_LEAVE;
                tme.hwndTrack = hwnd;
                TrackMouseEvent(&tme);
            }
            return 0;
        }

        case WM_MOUSELEAVE: {
            if (self && self->hoverRow_ != -1) {
                self->hoverRow_ = -1;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }

        case WM_LBUTTONUP: {
            if (self) {
                int x = (short)LOWORD(lParam);
                int y = (short)HIWORD(lParam);
                int idx = self->HitTestPoint(x, y);
                if (idx == -2) {
                    if (self->onDismissLiteral_) self->onDismissLiteral_();
                } else if (idx >= 0 && self->onSelectSlot_) {
                    self->onSelectSlot_(idx + 1);
                }
            }
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK CandidateWindow::ToastWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    CandidateWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = (CREATESTRUCTW*)lParam;
        self = (CandidateWindow*)cs->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)self);
        return TRUE;
    }
    self = (CandidateWindow*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);

    switch (msg) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_TIMER:
            if (wParam == kToastTimerId) {
                KillTimer(hwnd, kToastTimerId);
                ShowWindow(hwnd, SW_HIDE);
            }
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (self) self->PaintToast(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void CandidateWindow::PaintSquiggle(HDC hdc) {
    RECT rc;
    GetClientRect(squiggleHwnd_, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;

    // Fill with transparent color-key so ONLY the crisp red wavy squiggle is visible
    HBRUSH keyBr = CreateSolidBrush(kSquiggleColorKey);
    FillRect(hdc, &rc, keyBr);
    DeleteObject(keyBr);

    COLORREF colRed = cachedLight_ ? RGB(232, 46, 46) : RGB(255, 92, 92);
    int penW = std::max<int>(1, MulDiv(1, (int)currentDpi_, 96));
    if (currentDpi_ >= 144) penW = 2;
    HPEN pen = CreatePen(PS_SOLID, penW, colRed);
    HGDIOBJ oldPen = SelectObject(hdc, pen);

    int step = std::max<int>(2, MulDiv(3, (int)currentDpi_, 96));
    int yHi = 1;
    int yLo = std::max<int>(yHi + 2, h - 2);
    bool up = false;
    MoveToEx(hdc, 0, yLo, nullptr);
    for (int x = step; x <= w + step; x += step) {
        int px = std::min<int>(x, w - 1);
        LineTo(hdc, px, up ? yHi : yLo);
        up = !up;
    }

    SelectObject(hdc, oldPen);
    DeleteObject(pen);
}

LRESULT CALLBACK CandidateWindow::SquiggleWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    CandidateWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = (CREATESTRUCTW*)lParam;
        self = (CandidateWindow*)cs->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)self);
        return TRUE;
    }
    self = (CandidateWindow*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);

    switch (msg) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (self) self->PaintSquiggle(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace ks
