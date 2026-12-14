#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <functional>
#include <string>
#include <vector>

#include "engine.h"

namespace ks {

class CandidateWindow {
public:
    CandidateWindow() = default;
    ~CandidateWindow();

    CandidateWindow(const CandidateWindow&) = delete;
    CandidateWindow& operator=(const CandidateWindow&) = delete;

    bool Create(HINSTANCE hInst,
                std::function<void(int)> onSelectSlot,
                std::function<void(InputMode)> onExternalModeChange = nullptr,
                std::function<void()> onThemeChanged = nullptr,
                std::function<void()> onDismissLiteral = nullptr,
                std::function<void()> onDeferredReplace = nullptr);
    void Destroy();
    HWND GetHwnd() const { return hwnd_; }
    void PostDeferredReplace();

    // Deferred English QuickType refresh: fires AFTER the app has inserted the pass-through keystroke
    void SetOnEngRefresh(std::function<void()> cb) { onEngRefresh_ = std::move(cb); }
    void ScheduleEngRefresh(UINT delayMs);
    void CancelEngRefresh();

    void UpdateAndShow(const KeyResult& state, const RECT& caretRect, const RECT* wordRect = nullptr);
    void Hide();
    bool IsVisible() const;

    // Brief floating 混/中/英 toast near caret when cycling Shift
    void ShowModeToast(InputMode mode, const RECT& caretRect);

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK ToastWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK SquiggleWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void EnsureFonts(UINT dpi);
    void RefreshThemeCache();
    void Paint(HDC hdc);
    void PaintEngBar(HDC hdc, int w, int h);
    void PaintToast(HDC hdc);
    void PaintSquiggle(HDC hdc);
    void UpdateSquiggle(const KeyResult& state, const RECT& caretRect, const RECT* wordRect);
    void HideSquiggle();
    void MeasureAndComputePos(const RECT& caretRect, int& outX, int& outY);
    int HitTestPoint(int x, int y) const;

    HINSTANCE hInst_ = nullptr;
    HWND hwnd_ = nullptr;
    HWND toastHwnd_ = nullptr;
    HWND squiggleHwnd_ = nullptr;
    std::function<void(int)> onSelectSlot_;
    std::function<void(InputMode)> onExternalModeChange_;
    std::function<void()> onThemeChanged_;
    std::function<void()> onDismissLiteral_;
    std::function<void()> onDeferredReplace_;
    std::function<void()> onEngRefresh_;
    UINT wmModeChanged_ = 0;

    std::wstring headerText_;
    std::wstring pageText_;
    struct Row {
        std::wstring label;
        std::wstring text;
        std::wstring comment;
        bool isRad = false;
    };
    std::vector<Row> rows_;
    int hoverRow_ = -1; // -1=none, 0..N-1=candidate index

    // iPhone QuickType horizontal bilingual pill bar state
    bool isEngBar_ = false;
    bool engAutoCorrectArmed_ = false;
    bool engIsTypo_ = false;
    bool engHasZh_ = false;
    std::wstring engLiteralText_;
    struct EngPill {
        RECT rc = {};
        int slotIdx = -1; // 0..N-1 for suggestions
        std::wstring label;
        std::wstring text;
        std::wstring zh;
        bool isPrimaryArmed = false;
    };
    std::vector<EngPill> engPills_;

    UINT currentDpi_ = 96;
    HFONT fontMain_ = nullptr;
    HFONT fontLabel_ = nullptr;
    HFONT fontHeader_ = nullptr;
    HFONT fontPage_ = nullptr;
    HFONT fontEng_ = nullptr;
    HFONT fontEngBold_ = nullptr;
    HFONT fontEngZh_ = nullptr;

    bool cachedLight_ = true;
    COLORREF cachedAccent_ = RGB(0, 103, 192);

    bool visible_ = false;
    int lastX_ = -99999;
    int lastY_ = -99999;
    int lastW_ = 0;
    int lastH_ = 0;

    bool squiggleVisible_ = false;
    int sqX_ = -99999;
    int sqY_ = -99999;
    int sqW_ = 0;
    int sqH_ = 0;

    int winW_ = 120;
    int winH_ = 40;
    int headerH_ = 28;
    int rowH_ = 26;
    int padX_ = 8;
    int padY_ = 5;

    std::wstring toastText_;
};

} // namespace ks
