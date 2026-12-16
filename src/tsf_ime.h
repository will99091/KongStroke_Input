#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <msctf.h>
#include <ctfutb.h>

#include <string>

#include "candidate_ui.h"
#include "engine.h"
#include "guids.h"
#include "langbar.h"

namespace ks {

// Global DLL instance & refcount helpers (defined in dllmain.cpp)
extern HINSTANCE g_hInst;
void DllAddRef();
void DllRelease();
const DataStore* GetSharedDataStore();

class KongStrokeTextService :
    public ITfTextInputProcessorEx,
    public ITfKeyEventSink,
    public ITfThreadMgrEventSink,
    public ITfCompositionSink,
    public ITfTextEditSink,
    public ITfFnConfigure,
    public ITfFunctionProvider
{
public:
    KongStrokeTextService();
    virtual ~KongStrokeTextService();

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

    // ITfTextInputProcessor
    STDMETHODIMP Activate(ITfThreadMgr* ptim, TfClientId tid) override;
    STDMETHODIMP Deactivate() override;

    // ITfTextInputProcessorEx
    STDMETHODIMP ActivateEx(ITfThreadMgr* ptim, TfClientId tid, DWORD dwFlags) override;

    // ITfKeyEventSink
    STDMETHODIMP OnSetFocus(BOOL fForeground) override;
    STDMETHODIMP OnTestKeyDown(ITfContext* pic, WPARAM wParam, LPARAM lParam, BOOL* pfEaten) override;
    STDMETHODIMP OnTestKeyUp(ITfContext* pic, WPARAM wParam, LPARAM lParam, BOOL* pfEaten) override;
    STDMETHODIMP OnKeyDown(ITfContext* pic, WPARAM wParam, LPARAM lParam, BOOL* pfEaten) override;
    STDMETHODIMP OnKeyUp(ITfContext* pic, WPARAM wParam, LPARAM lParam, BOOL* pfEaten) override;
    STDMETHODIMP OnPreservedKey(ITfContext* pic, REFGUID rguid, BOOL* pfEaten) override;

    // ITfThreadMgrEventSink
    STDMETHODIMP OnInitDocumentMgr(ITfDocumentMgr* pdim) override;
    STDMETHODIMP OnUninitDocumentMgr(ITfDocumentMgr* pdim) override;
    STDMETHODIMP OnSetFocus(ITfDocumentMgr* pdimFocus, ITfDocumentMgr* pdimPrevFocus) override;
    STDMETHODIMP OnPushContext(ITfContext* pic) override;
    STDMETHODIMP OnPopContext(ITfContext* pic) override;

    // ITfCompositionSink
    STDMETHODIMP OnCompositionTerminated(TfEditCookie ecWrite, ITfComposition* pComposition) override;

    // ITfTextEditSink (detects mouse click / caret navigation back to earlier English words!)
    STDMETHODIMP OnEndEdit(ITfContext* pic, TfEditCookie ecReadOnly, ITfEditRecord* pEditRecord) override;

    // ITfFnConfigure (standard Windows TSF configuration entry point for RustyFiles / Windows Settings)
    STDMETHODIMP GetDisplayName(BSTR* pbstrName) override;
    STDMETHODIMP Show(HWND hwndParent, LANGID langid, REFGUID rguidProfile) override;

    // ITfFunctionProvider (exposes ITfFnConfigure to standard TSF function provider callers)
    STDMETHODIMP GetType(GUID* pguid) override;
    STDMETHODIMP GetDescription(BSTR* pbstrDesc) override;
    STDMETHODIMP GetFunction(REFGUID rguid, REFIID riid, IUnknown** ppunk) override;

    // Internal helpers called by EditSession & LangBarButton
    void ApplyEditResult(TfEditCookie ec, ITfContext* pContext, const KeyResult& res, bool showModeToast);
    void PeekContextBeforeCaret(TfEditCookie ec, ITfContext* pContext, bool allowEmptyReset);
    void ShowTypoCandidates(TfEditCookie ec, ITfContext* pContext, bool syncFromDoc, bool isNavigation);
    void ToggleLanguageModeFromUI();
    void SetInputModeFromUI(InputMode mode);
    bool IsInputModeEnabled(InputMode mode);
    HWND GetMenuOwnerHwnd() const { return candWnd_.GetHwnd(); }
    void OnCaretMovedFromHook();

private:
    KeyEvent BuildKeyEvent(WPARAM wParam, LPARAM lParam) const;
    void ToggleLanguageMode(ITfContext* pic);
    void ApplyInputModeChange(ITfContext* pic, InputMode nextMode);
    void RequestApply(ITfContext* pContext, const KeyResult& res, bool showModeToast = false);
    void RequestPeekContextBeforeCaret(ITfContext* pContext, bool sync = false, bool allowEmptyReset = true);
    void RequestShowTypoCandidates(ITfContext* pContext, bool syncFromDoc, bool isNavigation = false);
    bool ReplaceTextAroundCaret(TfEditCookie ec, ITfContext* pContext, int beforeCount, int afterCount,
                                const std::wstring& expectedOld, const std::wstring& replacement);
    void FlushDeferredSendInputReplace();
    bool TryReadEngWordAroundCaretLive(TfEditCookie ec, ITfContext* pContext,
                                       std::string& outBefore, std::string& outAfter,
                                       bool& outDirty, RECT& outWordRect);
    bool QueryEngWordRectLive(TfEditCookie ec, ITfContext* pContext,
                              int beforeCount, int afterCount, RECT& outWordRect);
    RECT GetBestCaretRectNoEdit();
    void ShowEngBarImmediate();
    void OnEngRefreshTimer();
    bool TryPeekContextBeforeCaretLive(TfEditCookie ec, ITfContext* pContext, Engine::ContextKind& outKind);
    void OnMouseSelectSlot(int slot_1_to_9);
    ITfContext* GetFocusedContext();
    RECT QueryCaretRect(TfEditCookie ec, ITfContext* pContext);
    void EndActiveComposition(TfEditCookie ec);
    void AdviseTextEditSink(ITfContext* pContext);
    void UnadviseTextEditSink();
    void UpdateTaskbarIndicators();
    void InitLangBar();
    void UninitLangBar();
    void ResetShiftTracking();

    LONG refCount_ = 1;
    ITfThreadMgr* threadMgr_ = nullptr;
    TfClientId clientId_ = 0;
    DWORD threadMgrEventSinkCookie_ = TF_INVALID_COOKIE;

    ITfComposition* composition_ = nullptr;
    ITfContext* lastContext_ = nullptr;
    ITfContext* textEditSinkCtx_ = nullptr;
    DWORD textEditSinkCookie_ = TF_INVALID_COOKIE;
    HWINEVENTHOOK caretWinEventHook_ = nullptr;
    KongStrokeLangBarButton* langBarBtn_ = nullptr;

    Engine engine_;
    CandidateWindow candWnd_;
    bool shiftPreserved_ = false;
    TF_PRESERVEDKEY preservedKeyShift_ = {};
    bool shiftPlainPreserved_ = false;
    TF_PRESERVEDKEY preservedKeyShiftPlain_ = {};
    bool shiftIsDown_ = false;
    bool shiftTapPending_ = false;
    bool shiftOtherKeyPressed_ = false;
    bool contextFromRecentKey_ = false;
    bool contextStoreReadable_ = false;
    RECT lastValidCaretRect_ = {0, 0, 0, 0};
    ULONGLONG shiftDownTick_ = 0;
    ULONGLONG lastOtherKeyTick_ = 0;
    ULONGLONG lastShiftComboSuppressTick_ = 0;
    ULONGLONG lastToggleTick_ = 0;
    ULONGLONG lastEngKeyTick_ = 0;
    bool pendingNavSync_ = false;
    bool inOwnEdit_ = false;
    UINT wmModeChanged_ = 0;
    bool active_ = false;

    // OnTestKeyDown duplicate-call guard for pass-through English tracking
    bool hasLastObs_ = false;
    DWORD lastObsMsgTime_ = 0;
    WPARAM lastObsVk_ = 0;
    LPARAM lastObsLParam_ = 0;
    ULONGLONG lastObsTick_ = 0;

    // Deferred atomic SendInput fallback for Chromium/Electron apps whose TSF store is read-only out of composition
    bool hasPendingReplace_ = false;
    int pendingReplaceBackspaces_ = 0;
    int pendingReplaceDeletes_ = 0;
    std::wstring pendingReplaceText_;
};

} // namespace ks
