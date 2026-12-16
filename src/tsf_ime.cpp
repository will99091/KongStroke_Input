#include "tsf_ime.h"
#include "guids.h"

#include <cstring>
#include <oleauto.h>

namespace ks {

static std::wstring Utf8ToWideStr(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0) return L"";
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

// ================= EditSession =================

class KongStrokeEditSession : public ITfEditSession {
public:
    KongStrokeEditSession(KongStrokeTextService* svc, ITfContext* ctx, const KeyResult& res, bool toast)
        : svc_(svc), ctx_(ctx), res_(res), toast_(toast) {
        if (svc_) svc_->AddRef();
        if (ctx_) ctx_->AddRef();
    }

    virtual ~KongStrokeEditSession() {
        if (ctx_) ctx_->Release();
        if (svc_) svc_->Release();
    }

    STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj) override {
        if (!ppvObj) return E_INVALIDARG;
        *ppvObj = nullptr;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITfEditSession)) {
            *ppvObj = static_cast<ITfEditSession*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }

    STDMETHODIMP_(ULONG) AddRef() override {
        return (ULONG)InterlockedIncrement(&ref_);
    }

    STDMETHODIMP_(ULONG) Release() override {
        LONG r = InterlockedDecrement(&ref_);
        if (r == 0) delete this;
        return (ULONG)r;
    }

    STDMETHODIMP DoEditSession(TfEditCookie ec) override {
        if (svc_ && ctx_) {
            svc_->ApplyEditResult(ec, ctx_, res_, toast_);
        }
        return S_OK;
    }

private:
    LONG ref_ = 1;
    KongStrokeTextService* svc_ = nullptr;
    ITfContext* ctx_ = nullptr;
    KeyResult res_;
    bool toast_ = false;
};

class KongStrokePeekContextSession : public ITfEditSession {
public:
    KongStrokePeekContextSession(KongStrokeTextService* svc, ITfContext* ctx, bool allowEmptyReset)
        : svc_(svc), ctx_(ctx), allowEmptyReset_(allowEmptyReset) {
        if (svc_) svc_->AddRef();
        if (ctx_) ctx_->AddRef();
    }

    virtual ~KongStrokePeekContextSession() {
        if (ctx_) ctx_->Release();
        if (svc_) svc_->Release();
    }

    STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj) override {
        if (!ppvObj) return E_INVALIDARG;
        *ppvObj = nullptr;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITfEditSession)) {
            *ppvObj = static_cast<ITfEditSession*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }

    STDMETHODIMP_(ULONG) AddRef() override {
        return (ULONG)InterlockedIncrement(&ref_);
    }

    STDMETHODIMP_(ULONG) Release() override {
        LONG r = InterlockedDecrement(&ref_);
        if (r == 0) delete this;
        return (ULONG)r;
    }

    STDMETHODIMP DoEditSession(TfEditCookie ec) override {
        if (svc_ && ctx_) {
            svc_->PeekContextBeforeCaret(ec, ctx_, allowEmptyReset_);
        }
        return S_OK;
    }

private:
    LONG ref_ = 1;
    KongStrokeTextService* svc_ = nullptr;
    ITfContext* ctx_ = nullptr;
    bool allowEmptyReset_ = true;
};

class KongStrokeShowTypoSession : public ITfEditSession {
public:
    KongStrokeShowTypoSession(KongStrokeTextService* svc, ITfContext* ctx, bool syncFromDoc, bool isNavigation)
        : svc_(svc), ctx_(ctx), syncFromDoc_(syncFromDoc), isNavigation_(isNavigation) {
        if (svc_) svc_->AddRef();
        if (ctx_) ctx_->AddRef();
    }

    virtual ~KongStrokeShowTypoSession() {
        if (ctx_) ctx_->Release();
        if (svc_) svc_->Release();
    }

    STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj) override {
        if (!ppvObj) return E_INVALIDARG;
        *ppvObj = nullptr;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITfEditSession)) {
            *ppvObj = static_cast<ITfEditSession*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }

    STDMETHODIMP_(ULONG) AddRef() override {
        return (ULONG)InterlockedIncrement(&ref_);
    }

    STDMETHODIMP_(ULONG) Release() override {
        LONG r = InterlockedDecrement(&ref_);
        if (r == 0) delete this;
        return (ULONG)r;
    }

    STDMETHODIMP DoEditSession(TfEditCookie ec) override {
        if (svc_ && ctx_) {
            svc_->ShowTypoCandidates(ec, ctx_, syncFromDoc_, isNavigation_);
        }
        return S_OK;
    }

private:
    LONG ref_ = 1;
    KongStrokeTextService* svc_ = nullptr;
    ITfContext* ctx_ = nullptr;
    bool syncFromDoc_ = false;
    bool isNavigation_ = false;
};

static thread_local KongStrokeTextService* g_tlActiveSvc = nullptr;

static void CALLBACK CaretWinEventProc(HWINEVENTHOOK /*hook*/, DWORD event, HWND /*hwnd*/,
                                       LONG idObject, LONG /*idChild*/, DWORD /*dwThread*/, DWORD /*dwTime*/) {
    if (event == EVENT_OBJECT_LOCATIONCHANGE && idObject == OBJID_CARET && g_tlActiveSvc) {
        g_tlActiveSvc->OnCaretMovedFromHook();
    }
}

// ================= KongStrokeTextService =================

KongStrokeTextService::KongStrokeTextService() {
    DllAddRef();
}

KongStrokeTextService::~KongStrokeTextService() {
    Deactivate();
    DllRelease();
}

STDMETHODIMP KongStrokeTextService::QueryInterface(REFIID riid, void** ppvObj) {
    if (!ppvObj) return E_INVALIDARG;
    *ppvObj = nullptr;

    if (IsEqualIID(riid, IID_IUnknown) ||
        IsEqualIID(riid, IID_ITfTextInputProcessor) ||
        IsEqualIID(riid, KS_IID_ITfTextInputProcessorEx)) {
        *ppvObj = static_cast<ITfTextInputProcessorEx*>(this);
    } else if (IsEqualIID(riid, IID_ITfKeyEventSink)) {
        *ppvObj = static_cast<ITfKeyEventSink*>(this);
    } else if (IsEqualIID(riid, IID_ITfThreadMgrEventSink)) {
        *ppvObj = static_cast<ITfThreadMgrEventSink*>(this);
    } else if (IsEqualIID(riid, IID_ITfCompositionSink)) {
        *ppvObj = static_cast<ITfCompositionSink*>(this);
    } else if (IsEqualIID(riid, IID_ITfTextEditSink)) {
        *ppvObj = static_cast<ITfTextEditSink*>(this);
    } else if (IsEqualIID(riid, KS_IID_ITfFnConfigure) ||
               IsEqualIID(riid, KS_IID_ITfFunction)) {
        *ppvObj = static_cast<ITfFnConfigure*>(this);
    } else if (IsEqualIID(riid, IID_ITfFunctionProvider)) {
        *ppvObj = static_cast<ITfFunctionProvider*>(this);
    } else {
        return E_NOINTERFACE;
    }

    AddRef();
    return S_OK;
}

STDMETHODIMP_(ULONG) KongStrokeTextService::AddRef() {
    return (ULONG)InterlockedIncrement(&refCount_);
}

STDMETHODIMP_(ULONG) KongStrokeTextService::Release() {
    LONG r = InterlockedDecrement(&refCount_);
    if (r == 0) {
        delete this;
    }
    return (ULONG)r;
}

// ================= ITfFnConfigure & ITfFunctionProvider =================

STDMETHODIMP KongStrokeTextService::GetDisplayName(BSTR* pbstrName) {
    if (!pbstrName) return E_INVALIDARG;
    // 港筆輸入法 設定
    *pbstrName = SysAllocString(L"\x6E2F\x7B46\x8F38\x5165\x6CD5 \x8A2D\x5B9A");
    return (*pbstrName != nullptr) ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP KongStrokeTextService::Show(HWND /*hwndParent*/, LANGID /*langid*/, REFGUID /*rguidProfile*/) {
    KongStrokeLangBarButton::LaunchSettingsApp();
    return S_OK;
}

STDMETHODIMP KongStrokeTextService::GetType(GUID* pguid) {
    if (!pguid) return E_INVALIDARG;
    *pguid = CLSID_KongStrokeTSF;
    return S_OK;
}

STDMETHODIMP KongStrokeTextService::GetDescription(BSTR* pbstrDesc) {
    if (!pbstrDesc) return E_INVALIDARG;
    *pbstrDesc = SysAllocString(KONGSTROKE_TIP_DESC);
    return (*pbstrDesc != nullptr) ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP KongStrokeTextService::GetFunction(REFGUID rguid, REFIID riid, IUnknown** ppunk) {
    if (!ppunk) return E_INVALIDARG;
    *ppunk = nullptr;
    if (!IsEqualGUID(rguid, GUID_NULL) && !IsEqualGUID(rguid, CLSID_KongStrokeTSF)) {
        return E_NOINTERFACE;
    }
    if (IsEqualIID(riid, KS_IID_ITfFnConfigure) || IsEqualIID(riid, KS_IID_ITfFunction)) {
        *ppunk = static_cast<ITfFnConfigure*>(this);
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

void KongStrokeTextService::InitLangBar() {
    if (!threadMgr_ || langBarBtn_) return;
    ITfLangBarItemMgr* pMgr = nullptr;
    if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfLangBarItemMgr, (void**)&pMgr)) && pMgr) {
        langBarBtn_ = new KongStrokeLangBarButton(this);
        langBarBtn_->UpdateState(engine_.GetInputMode());
        if (FAILED(pMgr->AddItem(langBarBtn_))) {
            langBarBtn_->DetachService();
            langBarBtn_->Release();
            langBarBtn_ = nullptr;
        }
        pMgr->Release();
    }
}

void KongStrokeTextService::UninitLangBar() {
    if (!langBarBtn_) return;
    if (threadMgr_) {
        ITfLangBarItemMgr* pMgr = nullptr;
        if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfLangBarItemMgr, (void**)&pMgr)) && pMgr) {
            pMgr->RemoveItem(langBarBtn_);
            pMgr->Release();
        }
    }
    langBarBtn_->DetachService();
    langBarBtn_->Release();
    langBarBtn_ = nullptr;
}

void KongStrokeTextService::UpdateTaskbarIndicators() {
    InputMode mode = engine_.GetInputMode();
    if (langBarBtn_) {
        langBarBtn_->UpdateState(mode);
    }
    if (threadMgr_) {
        ITfCompartmentMgr* pCompMgr = nullptr;
        if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfCompartmentMgr, (void**)&pCompMgr)) && pCompMgr) {
            ITfCompartment* pConv = nullptr;
            if (SUCCEEDED(pCompMgr->GetCompartment(KS_GUID_COMPARTMENT_KEYBOARD_INPUTMODE_CONVERSION, &pConv)) && pConv) {
                VARIANT var;
                var.vt = VT_I4;
                var.lVal = (mode == InputMode::English) ? KS_TF_CONVERSIONMODE_ALPHANUMERIC : KS_TF_CONVERSIONMODE_NATIVE;
                pConv->SetValue(clientId_, &var);
                pConv->Release();
            }
            pCompMgr->Release();
        }
    }
}

void KongStrokeTextService::ResetShiftTracking() {
    shiftIsDown_ = false;
    shiftTapPending_ = false;
    shiftOtherKeyPressed_ = false;
    shiftDownTick_ = 0;
    lastOtherKeyTick_ = 0;
    lastShiftComboSuppressTick_ = 0;
}

STDMETHODIMP KongStrokeTextService::Activate(ITfThreadMgr* ptim, TfClientId tid) {
    return ActivateEx(ptim, tid, 0);
}

STDMETHODIMP KongStrokeTextService::ActivateEx(ITfThreadMgr* ptim, TfClientId tid, DWORD /*dwFlags*/) {
    if (!ptim) return E_INVALIDARG;

    if (active_) Deactivate();

    threadMgr_ = ptim;
    threadMgr_->AddRef();
    clientId_ = tid;
    active_ = true;
    shiftPreserved_ = false;
    shiftPlainPreserved_ = false;
    ResetShiftTracking();
    contextFromRecentKey_ = false;
    contextStoreReadable_ = false;
    lastValidCaretRect_ = {0, 0, 0, 0};
    lastToggleTick_ = 0;
    hasLastObs_ = false;
    hasPendingReplace_ = false;
    pendingReplaceBackspaces_ = 0;
    pendingReplaceText_.clear();
    wmModeChanged_ = RegisterWindowMessageW(L"KongStrokeStandalone_ModeChanged");

    // Load shared memory-mapped kongstroke.dat & initialize engine
    const DataStore* ds = GetSharedDataStore();
    engine_.Init(ds);

    // Create floating candidate window on this UI thread
    candWnd_.Create(
        g_hInst,
        [this](int slot) { this->OnMouseSelectSlot(slot); },
        [this](InputMode mode) {
            if (engine_.GetInputMode() != mode) {
                engine_.SetInputMode(mode, false);
                candWnd_.Hide();
                UpdateTaskbarIndicators();
            } else if (engine_.SyncInputModeFromSystem()) {
                UpdateTaskbarIndicators();
            }
        },
        [this]() {
            UpdateTaskbarIndicators();
        },
        [this]() {
            engine_.DismissEngTypoKeepLiteral();
            candWnd_.Hide();
        },
        [this]() {
            this->FlushDeferredSendInputReplace();
        }
    );
    candWnd_.SetOnEngRefresh([this]() { this->OnEngRefreshTimer(); });

    // Advise ITfThreadMgrEventSink
    ITfSource* pSource = nullptr;
    if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfSource, (void**)&pSource)) && pSource) {
        pSource->AdviseSink(IID_ITfThreadMgrEventSink,
                            static_cast<ITfThreadMgrEventSink*>(this),
                            &threadMgrEventSinkCookie_);
        pSource->Release();
    }

    // Advise ITfKeyEventSink & register official Windows 11 TSF Shift-tap PreservedKey
    ITfKeystrokeMgr* pKeyMgr = nullptr;
    if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfKeystrokeMgr, (void**)&pKeyMgr)) && pKeyMgr) {
        pKeyMgr->AdviseKeyEventSink(clientId_, static_cast<ITfKeyEventSink*>(this), TRUE);

        preservedKeyShift_.uVKey = VK_SHIFT;
        preservedKeyShift_.uModifiers = TF_MOD_ON_KEYUP | TF_MOD_SHIFT;
        const wchar_t* desc1 = L"\x4E2D\x82F1\x5207\x63DB (Shift)";
        if (SUCCEEDED(pKeyMgr->PreserveKey(clientId_, GUID_KongStrokePreservedKeyShift,
                                           &preservedKeyShift_, desc1, (ULONG)wcslen(desc1)))) {
            shiftPreserved_ = true;
        }

        preservedKeyShiftPlain_.uVKey = VK_SHIFT;
        preservedKeyShiftPlain_.uModifiers = TF_MOD_ON_KEYUP;
        const wchar_t* desc2 = L"\x4E2D\x82F1\x5207\x63DB";
        if (SUCCEEDED(pKeyMgr->PreserveKey(clientId_, GUID_KongStrokePreservedKeyShiftPlain,
                                           &preservedKeyShiftPlain_, desc2, (ULONG)wcslen(desc2)))) {
            shiftPlainPreserved_ = true;
        }

        pKeyMgr->Release();
    }

    // Mark keyboard open compartment = 1
    ITfCompartmentMgr* pCompMgr = nullptr;
    if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfCompartmentMgr, (void**)&pCompMgr)) && pCompMgr) {
        ITfCompartment* pComp = nullptr;
        if (SUCCEEDED(pCompMgr->GetCompartment(GUID_COMPARTMENT_KEYBOARD_OPENCLOSE, &pComp)) && pComp) {
            VARIANT var;
            var.vt = VT_I4;
            var.lVal = 1;
            pComp->SetValue(clientId_, &var);
            pComp->Release();
        }
        pCompMgr->Release();
    }

    // Register Windows 10/11 taskbar 中/英 LangBar button (GUID_LBI_INPUTMODE)
    InitLangBar();
    UpdateTaskbarIndicators();

    // Watch caret moves (mouse clicks / arrow keys) on this UI thread so jumping back to an earlier word
    // immediately triggers English suggestions & red underline!
    g_tlActiveSvc = this;
    pendingNavSync_ = false;
    inOwnEdit_ = false;
    lastEngKeyTick_ = 0;
    pendingReplaceDeletes_ = 0;
    if (!caretWinEventHook_) {
        caretWinEventHook_ = SetWinEventHook(
            EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE,
            nullptr, CaretWinEventProc,
            GetCurrentProcessId(), GetCurrentThreadId(),
            WINEVENT_OUTOFCONTEXT
        );
    }
    ITfContext* initCtx = GetFocusedContext();
    if (initCtx) {
        AdviseTextEditSink(initCtx);
        initCtx->Release();
    }

    return S_OK;
}

STDMETHODIMP KongStrokeTextService::Deactivate() {
    if (!active_) return S_OK;
    active_ = false;

    if (caretWinEventHook_) {
        UnhookWinEvent(caretWinEventHook_);
        caretWinEventHook_ = nullptr;
    }
    if (g_tlActiveSvc == this) {
        g_tlActiveSvc = nullptr;
    }
    UnadviseTextEditSink();

    UninitLangBar();
    candWnd_.Destroy();
    engine_.ResetState();
    ResetShiftTracking();
    pendingNavSync_ = false;
    inOwnEdit_ = false;

    if (composition_) {
        composition_->Release();
        composition_ = nullptr;
    }
    if (lastContext_) {
        lastContext_->Release();
        lastContext_ = nullptr;
    }

    if (threadMgr_) {
        ITfKeystrokeMgr* pKeyMgr = nullptr;
        if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfKeystrokeMgr, (void**)&pKeyMgr)) && pKeyMgr) {
            if (shiftPreserved_) {
                pKeyMgr->UnpreserveKey(GUID_KongStrokePreservedKeyShift, &preservedKeyShift_);
                shiftPreserved_ = false;
            }
            if (shiftPlainPreserved_) {
                pKeyMgr->UnpreserveKey(GUID_KongStrokePreservedKeyShiftPlain, &preservedKeyShiftPlain_);
                shiftPlainPreserved_ = false;
            }
            pKeyMgr->UnadviseKeyEventSink(clientId_);
            pKeyMgr->Release();
        }

        if (threadMgrEventSinkCookie_ != TF_INVALID_COOKIE) {
            ITfSource* pSource = nullptr;
            if (SUCCEEDED(threadMgr_->QueryInterface(IID_ITfSource, (void**)&pSource)) && pSource) {
                pSource->UnadviseSink(threadMgrEventSinkCookie_);
                pSource->Release();
            }
            threadMgrEventSinkCookie_ = TF_INVALID_COOKIE;
        }

        threadMgr_->Release();
        threadMgr_ = nullptr;
    }

    clientId_ = 0;
    return S_OK;
}

void KongStrokeTextService::AdviseTextEditSink(ITfContext* pContext) {
    if (textEditSinkCtx_ == pContext) return;
    UnadviseTextEditSink();
    if (!pContext) return;
    ITfSource* pSource = nullptr;
    if (SUCCEEDED(pContext->QueryInterface(IID_ITfSource, (void**)&pSource)) && pSource) {
        DWORD cookie = TF_INVALID_COOKIE;
        if (SUCCEEDED(pSource->AdviseSink(IID_ITfTextEditSink, static_cast<ITfTextEditSink*>(this), &cookie))) {
            textEditSinkCtx_ = pContext;
            textEditSinkCtx_->AddRef();
            textEditSinkCookie_ = cookie;
        }
        pSource->Release();
    }
}

void KongStrokeTextService::UnadviseTextEditSink() {
    if (textEditSinkCtx_) {
        if (textEditSinkCookie_ != TF_INVALID_COOKIE) {
            ITfSource* pSource = nullptr;
            if (SUCCEEDED(textEditSinkCtx_->QueryInterface(IID_ITfSource, (void**)&pSource)) && pSource) {
                pSource->UnadviseSink(textEditSinkCookie_);
                pSource->Release();
            }
            textEditSinkCookie_ = TF_INVALID_COOKIE;
        }
        textEditSinkCtx_->Release();
        textEditSinkCtx_ = nullptr;
    }
}

STDMETHODIMP KongStrokeTextService::OnEndEdit(ITfContext* /*pic*/, TfEditCookie /*ecReadOnly*/, ITfEditRecord* pEditRecord) {
    if (!active_ || inOwnEdit_ || !pEditRecord) return S_OK;
    if (engine_.GetInputMode() != InputMode::English || !engine_.GetConfig().eng_typo_suggest) return S_OK;

    BOOL fSelChanged = FALSE;
    if (SUCCEEDED(pEditRecord->GetSelectionStatus(&fSelChanged)) && fSelChanged) {
        ULONGLONG now = GetTickCount64();
        if (now - lastEngKeyTick_ > 70) {
            pendingNavSync_ = true;
            candWnd_.ScheduleEngRefresh(45);
        }
    }
    return S_OK;
}

void KongStrokeTextService::OnCaretMovedFromHook() {
    if (!active_ || inOwnEdit_) return;
    if (engine_.GetInputMode() != InputMode::English || !engine_.GetConfig().eng_typo_suggest) return;
    ULONGLONG now = GetTickCount64();
    if (now - lastEngKeyTick_ <= 85) return; // active typing already manages refresh
    pendingNavSync_ = true;
    candWnd_.ScheduleEngRefresh(55);
}

// ================= ITfThreadMgrEventSink =================

STDMETHODIMP KongStrokeTextService::OnInitDocumentMgr(ITfDocumentMgr* /*pdim*/) { return S_OK; }
STDMETHODIMP KongStrokeTextService::OnUninitDocumentMgr(ITfDocumentMgr* /*pdim*/) { return S_OK; }

STDMETHODIMP KongStrokeTextService::OnSetFocus(ITfDocumentMgr* pdimFocus, ITfDocumentMgr* /*pdimPrevFocus*/) {
    ResetShiftTracking();
    contextFromRecentKey_ = false;
    contextStoreReadable_ = false;
    lastValidCaretRect_ = {0, 0, 0, 0};
    hasLastObs_ = false;
    hasPendingReplace_ = false;
    pendingNavSync_ = false;
    engine_.SetContextBeforeCaret(Engine::ContextKind::Unknown);
    engine_.ResetEngWordBuffer();
    candWnd_.CancelEngRefresh();
    if (lastContext_) {
        lastContext_->Release();
        lastContext_ = nullptr;
    }
    if (pdimFocus) {
        pdimFocus->GetTop(&lastContext_);
        AdviseTextEditSink(lastContext_);
        if (engine_.SyncAsciiModeFromSystem()) {
            UpdateTaskbarIndicators();
        }
        if (lastContext_ && engine_.GetConfig().punct_mode == "smart") {
            RequestPeekContextBeforeCaret(lastContext_, false, true);
        }
    } else {
        UnadviseTextEditSink();
        engine_.ResetState();
        candWnd_.Hide();
        if (composition_) {
            composition_->Release();
            composition_ = nullptr;
        }
    }
    return S_OK;
}

STDMETHODIMP KongStrokeTextService::OnPushContext(ITfContext* /*pic*/) { return S_OK; }
STDMETHODIMP KongStrokeTextService::OnPopContext(ITfContext* /*pic*/) { return S_OK; }

// ================= ITfCompositionSink =================

STDMETHODIMP KongStrokeTextService::OnCompositionTerminated(TfEditCookie /*ecWrite*/, ITfComposition* pComposition) {
    if (composition_ && composition_ == pComposition) {
        composition_->Release();
        composition_ = nullptr;
    }
    engine_.ResetState();
    candWnd_.CancelEngRefresh();
    candWnd_.Hide();
    return S_OK;
}

// ================= ITfKeyEventSink =================

STDMETHODIMP KongStrokeTextService::OnSetFocus(BOOL fForeground) {
    candWnd_.CancelEngRefresh();
    ResetShiftTracking();
    if (!fForeground) {
        contextFromRecentKey_ = false;
        contextStoreReadable_ = false;
        lastValidCaretRect_ = {0, 0, 0, 0};
        hasLastObs_ = false;
        hasPendingReplace_ = false;
        engine_.ResetEngWordBuffer();
        candWnd_.Hide();
    } else {
        contextFromRecentKey_ = false;
        contextStoreReadable_ = false;
        lastValidCaretRect_ = {0, 0, 0, 0};
        hasLastObs_ = false;
        hasPendingReplace_ = false;
        engine_.SetContextBeforeCaret(Engine::ContextKind::Unknown);
        engine_.ResetEngWordBuffer();
        if (engine_.SyncAsciiModeFromSystem()) {
            UpdateTaskbarIndicators();
        }
        if (engine_.GetConfig().punct_mode == "smart") {
            ITfContext* ctx = GetFocusedContext();
            if (ctx) {
                RequestPeekContextBeforeCaret(ctx, false, true);
                ctx->Release();
            }
        }
    }
    return S_OK;
}

KeyEvent KongStrokeTextService::BuildKeyEvent(WPARAM wParam, LPARAM lParam) const {
    KeyEvent ev;
    ev.vk = (uint32_t)wParam;
    ev.shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    ev.ctrl  = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    ev.alt   = (GetKeyState(VK_MENU) & 0x8000) != 0;
    ev.win   = ((GetKeyState(VK_LWIN) & 0x8000) != 0) || ((GetKeyState(VK_RWIN) & 0x8000) != 0);
    ev.caps_lock = (GetKeyState(VK_CAPITAL) & 0x0001) != 0;
    ev.num_lock  = (GetKeyState(VK_NUMLOCK) & 0x0001) != 0;
    ev.is_numpad = (wParam >= VK_NUMPAD0 && wParam <= VK_NUMPAD9);

    if (!ev.ctrl && !ev.alt && !ev.win && !ev.is_numpad &&
        wParam != VK_ESCAPE && wParam != VK_BACK && wParam != VK_RETURN && wParam != VK_TAB) {
        BYTE ks[256] = {};
        if (GetKeyboardState(ks)) {
            ks[VK_CONTROL] = 0;
            ks[VK_MENU] = 0;
            wchar_t buf[4] = {};
            UINT scan = (UINT)((lParam >> 16) & 0xFF);
            int n = ToUnicode((UINT)wParam, scan, ks, buf, 4, 0);
            if (n == 1 && buf[0] >= 32 && buf[0] < 127) {
                ev.ch = (char)buf[0];
            }
        }
    }
    return ev;
}

static constexpr ULONG_PTR KS_INJECT_MAGIC = (ULONG_PTR)0x4B53494Eu; // "KSIN"

static bool IsShiftVk(WPARAM wParam) {
    return wParam == VK_SHIFT || wParam == VK_LSHIFT || wParam == VK_RSHIFT;
}

static bool IsOtherModifierDown() {
    // Use real-time physical key state so a stale thread GetKeyState (e.g. after Alt+Tab or Win+Space)
    // can never permanently lock out Shift mode switching.
    return ((GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0) ||
           ((GetAsyncKeyState(VK_MENU) & 0x8000) != 0) ||
           ((GetAsyncKeyState(VK_LWIN) & 0x8000) != 0) ||
           ((GetAsyncKeyState(VK_RWIN) & 0x8000) != 0);
}

STDMETHODIMP KongStrokeTextService::OnTestKeyDown(ITfContext* pic, WPARAM wParam, LPARAM lParam, BOOL* pfEaten) {
    if (!pfEaten) return E_INVALIDARG;
    *pfEaten = FALSE;

    // Never intercept or observe our own atomic SendInput replacement keystrokes!
    if ((ULONG_PTR)GetMessageExtraInfo() == KS_INJECT_MAGIC) {
        return S_OK;
    }

    if (pic && lastContext_ != pic) {
        if (lastContext_) lastContext_->Release();
        lastContext_ = pic;
        lastContext_->AddRef();
        AdviseTextEditSink(lastContext_);
    }

    if (engine_.SyncAsciiModeFromSystem()) {
        UpdateTaskbarIndicators();
    }

    if (IsShiftVk(wParam)) {
        // NEVER eat VK_SHIFT down: let Windows 11 msctf.dll track Shift natively for PreserveKey
        // and keep Shift+A / Shift+1..0 / Shift+? / Shift+Arrow / Shift+Click 100% native!
        ULONGLONG now = GetTickCount64();
        bool isRepeat = ((lParam & (1LL << 30)) != 0);
        if (!IsOtherModifierDown()) {
            // Fresh physical press (!isRepeat) ALWAYS re-arms Shift tap even if an earlier Shift key-up
            // was missed (e.g. Shift+Click, Win+Shift+S, popup/menu stealing focus).
            // Auto-repeat messages while holding Shift do NOT reset shiftDownTick_.
            if (!shiftIsDown_ || !isRepeat) {
                shiftIsDown_ = true;
                shiftTapPending_ = true;
                shiftOtherKeyPressed_ = false;
                shiftDownTick_ = now;
                lastOtherKeyTick_ = 0;
                lastShiftComboSuppressTick_ = 0;
                lastToggleTick_ = 0;
            }
        } else {
            shiftIsDown_ = false;
            shiftTapPending_ = false;
            shiftOtherKeyPressed_ = true;
            lastOtherKeyTick_ = now;
        }
        *pfEaten = FALSE;
        return S_OK;
    }

    // Any non-Shift keydown while Shift is held cancels Shift tap toggle (including OnPreservedKey
    // which Windows msctf.dll still fires when our IME eats Shift+1/2/3/... punctuation keys).
    bool physShift = ((GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0);
    bool threadShift = ((GetKeyState(VK_SHIFT) & 0x8000) != 0);
    if (shiftIsDown_ && !physShift && !threadShift) {
        // Self-heal stale shiftIsDown_ if a previous Shift key-up happened outside this window
        ResetShiftTracking();
    }
    bool shiftHeldNow = shiftIsDown_ || physShift || threadShift;
    shiftTapPending_ = false;
    if (shiftHeldNow) {
        shiftOtherKeyPressed_ = true;
        lastOtherKeyTick_ = GetTickCount64();
    } else {
        shiftOtherKeyPressed_ = false;
    }

    KeyEvent ev = BuildKeyEvent(wParam, lParam);
    if (ev.ctrl && ev.alt && !ev.win && !ev.shift && wParam == 'K') {
        *pfEaten = TRUE;
        return S_OK;
    }

    // In Mixed (混) + smart punctuation mode, refresh config and attempt a live peek before ProcessKey
    // (ApplyEditResult also performs a guaranteed live read inside its own EditSession!)
    engine_.ReloadConfigFromSystem();
    if (pic && !ev.ctrl && !ev.alt && !ev.win &&
        engine_.GetInputMode() == InputMode::Mixed &&
        engine_.GetConfig().punct_mode == "smart" && engine_.IsPunctKey(ev)) {
        RequestPeekContextBeforeCaret(pic, true, false);
    }

    KeyResult res = engine_.ProcessKey(ev, true);
    *pfEaten = res.handled ? TRUE : FALSE;

    if (!res.handled) {
        bool isModifierOrLock =
            (wParam == VK_CONTROL || wParam == VK_LCONTROL || wParam == VK_RCONTROL ||
             wParam == VK_MENU || wParam == VK_LMENU || wParam == VK_RMENU ||
             wParam == VK_LWIN || wParam == VK_RWIN ||
             wParam == VK_CAPITAL || wParam == VK_NUMLOCK);

        if (!isModifierOrLock && !engine_.IsEngTypoMode() &&
            (candWnd_.IsVisible() || engine_.IsComposing())) {
            engine_.ResetState();
            candWnd_.Hide();
        }

        if (!isModifierOrLock) {
            // Deduplicate: Chrome/Electron/Office can invoke OnTestKeyDown twice for the exact same WM_KEYDOWN!
            // (Tick window guarantees genuine fast double letters like "ll" in "hello" are never dropped.)
            DWORD msgTime = (DWORD)GetMessageTime();
            ULONGLONG nowTick = GetTickCount64();
            bool isDup = hasLastObs_ &&
                         (msgTime == lastObsMsgTime_) &&
                         (wParam == lastObsVk_) &&
                         (lParam == lastObsLParam_) &&
                         (nowTick - lastObsTick_ <= 40);
            if (!isDup) {
                hasLastObs_ = true;
                lastObsMsgTime_ = msgTime;
                lastObsVk_ = wParam;
                lastObsLParam_ = lParam;
                lastObsTick_ = nowTick;

                bool isLetter = (wParam >= 'A' && wParam <= 'Z');
                bool isNavKey = (wParam == VK_LEFT || wParam == VK_RIGHT ||
                                 wParam == VK_UP || wParam == VK_DOWN ||
                                 wParam == VK_HOME || wParam == VK_END ||
                                 wParam == VK_PRIOR || wParam == VK_NEXT);

                if (!isNavKey && !ev.ctrl && !ev.alt && !ev.win) {
                    lastEngKeyTick_ = nowTick;
                }

                KeyResult typoRes = engine_.ObservePassThroughKey(ev);
                if (typoRes.show_candidates) {
                    // Instant: query exact TSF caret rect & show bar WITHOUT reading stale pre-keystroke doc text!
                    RequestShowTypoCandidates(pic, false, false);
                } else if (!engine_.IsComposing() && candWnd_.IsVisible()) {
                    candWnd_.Hide();
                }

                bool engTrack = pic && engine_.GetConfig().eng_typo_suggest &&
                                engine_.GetInputMode() == InputMode::English &&
                                !ev.ctrl && !ev.alt && !ev.win;
                if (engTrack && (isLetter || wParam == VK_BACK || wParam == VK_DELETE)) {
                    // Deferred: fires AFTER the app has inserted/deleted the character, pre-warming caret rect
                    // and tolerantly syncing with the document (e.g. BackSpace/Delete into an earlier word).
                    pendingNavSync_ = false;
                    candWnd_.ScheduleEngRefresh((wParam == VK_BACK || wParam == VK_DELETE) ? 65 : 50);
                } else if (engTrack && isNavKey) {
                    // Caret jumped via Arrow/Home/End/PageUp/PageDown: read the English word around the new caret!
                    pendingNavSync_ = true;
                    candWnd_.ScheduleEngRefresh(50);
                } else {
                    pendingNavSync_ = false;
                    candWnd_.CancelEngRefresh();
                }
            }
        }

        // Keep smart punctuation context accurate for pass-through keys (when OnKeyDown won't be called)
        if (!ev.ctrl && !ev.alt && !ev.win) {
            if ((wParam >= 'A' && wParam <= 'Z') ||
                (wParam >= '0' && wParam <= '9') ||
                (wParam >= VK_NUMPAD0 && wParam <= VK_NUMPAD9) ||
                wParam == VK_SPACE || wParam == VK_TAB ||
                (ev.ch >= 0x20 && ev.ch <= 0x7E)) {
                engine_.SetContextBeforeCaret(Engine::ContextKind::English);
                contextFromRecentKey_ = true;
            } else if (wParam == VK_RETURN) {
                engine_.SetContextBeforeCaret(Engine::ContextKind::Unknown);
                contextFromRecentKey_ = true;
            } else if (wParam == VK_LEFT || wParam == VK_RIGHT || wParam == VK_UP || wParam == VK_DOWN ||
                       wParam == VK_HOME || wParam == VK_END || wParam == VK_BACK || wParam == VK_DELETE) {
                contextFromRecentKey_ = false;
            }
        } else if (ev.ctrl && !ev.alt && !ev.win &&
                   (wParam == 'V' || wParam == 'X' || wParam == 'Z' || wParam == 'Y')) {
            contextFromRecentKey_ = false;
            if (engine_.GetConfig().punct_mode == "smart") {
                RequestPeekContextBeforeCaret(pic, false, true);
            }
        }
    }
    return S_OK;
}

STDMETHODIMP KongStrokeTextService::OnKeyDown(ITfContext* pic, WPARAM wParam, LPARAM lParam, BOOL* pfEaten) {
    if (!pfEaten) return E_INVALIDARG;
    *pfEaten = FALSE;

    if ((ULONG_PTR)GetMessageExtraInfo() == KS_INJECT_MAGIC) {
        return S_OK;
    }

    if (pic) {
        if (lastContext_ != pic) {
            if (lastContext_) lastContext_->Release();
            lastContext_ = pic;
            lastContext_->AddRef();
            AdviseTextEditSink(lastContext_);
        }
    }

    if (IsShiftVk(wParam)) {
        *pfEaten = FALSE;
        return S_OK;
    }

    bool physShift = ((GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0);
    bool threadShift = ((GetKeyState(VK_SHIFT) & 0x8000) != 0);
    if (shiftIsDown_ && !physShift && !threadShift) {
        ResetShiftTracking();
    }
    bool shiftHeldNow = shiftIsDown_ || physShift || threadShift;
    shiftTapPending_ = false;
    if (shiftHeldNow) {
        shiftOtherKeyPressed_ = true;
        lastOtherKeyTick_ = GetTickCount64();
    }

    KeyEvent ev = BuildKeyEvent(wParam, lParam);
    if (ev.ctrl && ev.alt && !ev.win && !ev.shift && wParam == 'K') {
        KongStrokeLangBarButton::LaunchSettingsApp();
        *pfEaten = TRUE;
        return S_OK;
    }
    KeyResult res = engine_.ProcessKey(ev, false);
    *pfEaten = res.handled ? TRUE : FALSE;

    if (res.handled) {
        lastEngKeyTick_ = GetTickCount64();
        if (!res.commit_text.empty()) {
            contextFromRecentKey_ = true;
        }
    }

    if (res.handled || !res.commit_text.empty() || !res.show_candidates) {
        if (res.handled || composition_ != nullptr || candWnd_.IsVisible()) {
            RequestApply(pic, res, false);
        }
    }
    return S_OK;
}

STDMETHODIMP KongStrokeTextService::OnTestKeyUp(ITfContext* pic, WPARAM wParam, LPARAM /*lParam*/, BOOL* pfEaten) {
    if (!pfEaten) return E_INVALIDARG;
    *pfEaten = FALSE;

    if ((ULONG_PTR)GetMessageExtraInfo() == KS_INJECT_MAGIC) {
        return S_OK;
    }

    if (IsShiftVk(wParam)) {
        ULONGLONG now = GetTickCount64();
        bool otherMod = IsOtherModifierDown();
        bool mouseDown = ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0) ||
                         ((GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0);
        ULONGLONG elapsed = (shiftDownTick_ != 0) ? (now - shiftDownTick_) : 0;
        bool recentlySuppressed = (lastShiftComboSuppressTick_ != 0) &&
                                  (now - lastShiftComboSuppressTick_ <= 60);
        bool blockedByCombo = shiftOtherKeyPressed_ || otherMod || recentlySuppressed ||
                              (shiftDownTick_ != 0 && lastOtherKeyTick_ >= shiftDownTick_);
        bool tooLong = (shiftDownTick_ != 0 && elapsed >= 1000);
        bool wasTap = shiftTapPending_ && !blockedByCombo && !tooLong && !mouseDown;

        // Always fully clear Shift tracking on Shift release so stale combo state can never lock out future taps
        shiftIsDown_ = false;
        shiftTapPending_ = false;
        shiftOtherKeyPressed_ = false;
        shiftDownTick_ = 0;
        lastOtherKeyTick_ = 0;

        if (blockedByCombo || tooLong || mouseDown) {
            // Brief guard so a paired OnPreservedKey for this same Shift release also stays suppressed
            lastShiftComboSuppressTick_ = now;
        } else if (wasTap && (now - lastToggleTick_ > 80)) {
            // Fallback layer: if OnPreservedKey did not already handle this Shift release,
            // toggle immediately right here in OnTestKeyUp (80ms dedupe prevents same-release double-toggle).
            lastShiftComboSuppressTick_ = 0;
            ToggleLanguageMode(pic);
        }
    } else if (pic) {
        bool isNavOrEdit = (wParam == VK_LEFT || wParam == VK_RIGHT || wParam == VK_UP || wParam == VK_DOWN ||
                            wParam == VK_HOME || wParam == VK_END || wParam == VK_PRIOR || wParam == VK_NEXT ||
                            wParam == VK_BACK || wParam == VK_DELETE);
        if (isNavOrEdit) {
            if (engine_.GetConfig().punct_mode == "smart") {
                // Peek AFTER the app has moved the caret or deleted a character
                contextFromRecentKey_ = false;
                RequestPeekContextBeforeCaret(pic, false, true);
            }
            if (engine_.GetInputMode() == InputMode::English && engine_.GetConfig().eng_typo_suggest) {
                bool isNavOnly = (wParam != VK_BACK && wParam != VK_DELETE);
                if (isNavOnly) {
                    pendingNavSync_ = true;
                }
                candWnd_.ScheduleEngRefresh(45);
            }
        }
    }
    return S_OK;
}

STDMETHODIMP KongStrokeTextService::OnKeyUp(ITfContext* /*pic*/, WPARAM wParam, LPARAM /*lParam*/, BOOL* pfEaten) {
    if (!pfEaten) return E_INVALIDARG;
    *pfEaten = FALSE;
    if ((ULONG_PTR)GetMessageExtraInfo() == KS_INJECT_MAGIC) {
        return S_OK;
    }
    if (IsShiftVk(wParam)) {
        shiftIsDown_ = false;
        shiftTapPending_ = false;
        shiftOtherKeyPressed_ = false;
        shiftDownTick_ = 0;
        lastOtherKeyTick_ = 0;
    }
    return S_OK;
}

STDMETHODIMP KongStrokeTextService::OnPreservedKey(ITfContext* pic, REFGUID rguid, BOOL* pfEaten) {
    if (pfEaten) *pfEaten = FALSE;
    if (IsEqualGUID(rguid, GUID_KongStrokePreservedKeyShift) ||
        IsEqualGUID(rguid, GUID_KongStrokePreservedKeyShiftPlain)) {
        ULONGLONG now = GetTickCount64();
        bool otherMod = IsOtherModifierDown();
        bool mouseDown = ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0) ||
                         ((GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0);
        bool recentlySuppressed = (lastShiftComboSuppressTick_ != 0) &&
                                  (now - lastShiftComboSuppressTick_ <= 60);
        bool blockedByCombo = shiftOtherKeyPressed_ || otherMod || recentlySuppressed ||
                              (shiftIsDown_ && !shiftTapPending_) ||
                              (shiftDownTick_ != 0 && lastOtherKeyTick_ >= shiftDownTick_);
        bool tooLong = (shiftDownTick_ != 0 && (now - shiftDownTick_) >= 1000);

        // Always fully clear Shift tracking on Shift release so stale combo state can never lock out future taps
        shiftIsDown_ = false;
        shiftTapPending_ = false;
        shiftOtherKeyPressed_ = false;
        shiftDownTick_ = 0;
        lastOtherKeyTick_ = 0;

        if (blockedByCombo || tooLong || mouseDown) {
            lastShiftComboSuppressTick_ = now;
            if (pfEaten) *pfEaten = FALSE;
            return S_OK;
        }

        lastShiftComboSuppressTick_ = 0;
        if (pfEaten) *pfEaten = TRUE;
        if (now - lastToggleTick_ > 80) {
            ToggleLanguageMode(pic);
        }
        return S_OK;
    }
    return S_OK;
}

// ================= Language Bar & Mouse Click Actions =================

void KongStrokeTextService::ApplyInputModeChange(ITfContext* pic, InputMode nextMode) {
    lastToggleTick_ = GetTickCount64();
    ResetShiftTracking();

    engine_.SetInputMode(nextMode, true);
    UpdateTaskbarIndicators();

    if (wmModeChanged_ != 0) {
        PostMessageW(HWND_BROADCAST, wmModeChanged_, (WPARAM)static_cast<int>(nextMode), 0);
    }

    KeyResult res;
    res.handled = true;
    res.commit_text.clear();
    res.preedit_text.clear();
    res.show_candidates = false;
    res.ascii_mode = (nextMode == InputMode::English);
    res.input_mode = nextMode;

    if (pic) {
        RequestApply(pic, res, true);
    } else {
        ITfContext* ctx = GetFocusedContext();
        if (ctx) {
            RequestApply(ctx, res, true);
            ctx->Release();
        } else {
            RECT emptyRc = {};
            candWnd_.Hide();
            candWnd_.ShowModeToast(nextMode, emptyRc);
        }
    }
}

void KongStrokeTextService::ToggleLanguageMode(ITfContext* pic) {
    engine_.ReloadConfigFromSystem();
    InputMode cur = engine_.GetInputMode();
    InputMode next = engine_.GetNextEnabledMode();
    if (next == cur) {
        UpdateTaskbarIndicators();
        return;
    }
    ApplyInputModeChange(pic, next);
}

void KongStrokeTextService::ToggleLanguageModeFromUI() {
    ToggleLanguageMode(nullptr);
}

void KongStrokeTextService::SetInputModeFromUI(InputMode mode) {
    engine_.ReloadConfigFromSystem();
    if (!engine_.IsInputModeEnabled(mode)) return;
    ApplyInputModeChange(nullptr, mode);
}

bool KongStrokeTextService::IsInputModeEnabled(InputMode mode) {
    engine_.ReloadConfigFromSystem();
    return engine_.IsInputModeEnabled(mode);
}

ITfContext* KongStrokeTextService::GetFocusedContext() {
    if (threadMgr_) {
        ITfDocumentMgr* pDoc = nullptr;
        if (SUCCEEDED(threadMgr_->GetFocus(&pDoc)) && pDoc) {
            ITfContext* pCtx = nullptr;
            pDoc->GetTop(&pCtx);
            pDoc->Release();
            if (pCtx) return pCtx;
        }
    }
    if (lastContext_) {
        lastContext_->AddRef();
        return lastContext_;
    }
    return nullptr;
}

void KongStrokeTextService::OnMouseSelectSlot(int slot_1_to_9) {
    lastEngKeyTick_ = GetTickCount64();
    pendingNavSync_ = false;
    candWnd_.CancelEngRefresh();
    KeyResult res = engine_.SelectSlot(slot_1_to_9);
    if (!res.handled) return;
    ITfContext* ctx = GetFocusedContext();
    if (ctx) {
        RequestApply(ctx, res, false);
        ctx->Release();
    }
}

void KongStrokeTextService::RequestApply(ITfContext* pContext, const KeyResult& res, bool showModeToast) {
    if (!pContext) {
        if (!res.show_candidates) candWnd_.Hide();
        if (showModeToast) {
            RECT emptyRc = {};
            candWnd_.ShowModeToast(res.input_mode, emptyRc);
        }
        return;
    }
    auto* session = new KongStrokeEditSession(this, pContext, res, showModeToast);
    HRESULT hrSession = S_OK;
    HRESULT hr = pContext->RequestEditSession(clientId_, session, TF_ES_ASYNCDONTCARE | TF_ES_READWRITE, &hrSession);
    if (FAILED(hr)) {
        pContext->RequestEditSession(clientId_, session, TF_ES_SYNC | TF_ES_READWRITE, &hrSession);
    }
    session->Release();
}

void KongStrokeTextService::RequestPeekContextBeforeCaret(ITfContext* pContext, bool sync, bool allowEmptyReset) {
    if (!pContext) return;
    auto* session = new KongStrokePeekContextSession(this, pContext, allowEmptyReset);
    HRESULT hrSession = S_OK;
    DWORD flags = sync ? (TF_ES_SYNC | TF_ES_READ) : (TF_ES_ASYNCDONTCARE | TF_ES_READ);
    pContext->RequestEditSession(clientId_, session, flags, &hrSession);
    session->Release();
}

void KongStrokeTextService::RequestShowTypoCandidates(ITfContext* pContext, bool syncFromDoc, bool isNavigation) {
    if (!pContext) {
        if (engine_.IsEngTypoMode()) {
            ShowEngBarImmediate();
        } else if (!engine_.IsComposing()) {
            candWnd_.Hide();
        }
        return;
    }
    auto* session = new KongStrokeShowTypoSession(this, pContext, syncFromDoc, isNavigation);
    HRESULT hrSession = S_OK;
    HRESULT hr = pContext->RequestEditSession(clientId_, session, TF_ES_ASYNCDONTCARE | TF_ES_READ, &hrSession);
    session->Release();
    // If TSF queued the session asynchronously or rejected it, show immediately with our cached caret rect
    // so the QuickType bar NEVER fails to appear even if an app delays/refuses read edit sessions!
    if (!syncFromDoc && (FAILED(hr) || hrSession == TS_S_ASYNC)) {
        ShowEngBarImmediate();
    }
}

void KongStrokeTextService::ShowTypoCandidates(TfEditCookie ec, ITfContext* pContext, bool syncFromDoc, bool isNavigation) {
    if (engine_.GetInputMode() != InputMode::English) {
        if (!engine_.IsComposing()) candWnd_.Hide();
        return;
    }

    RECT wordRect = {0, 0, 0, 0};

    if (syncFromDoc) {
        // Runs from the deferred timer AFTER the app inserted/deleted or moved the caret.
        // Reads both before AND after the caret so jumping back into any earlier English word
        // (even mid-word like "laur|nch") shows bilingual suggestions & red wavy underline!
        std::string liveBefore, liveAfter;
        bool liveDirty = false;
        if (TryReadEngWordAroundCaretLive(ec, pContext, liveBefore, liveAfter, liveDirty, wordRect)) {
            engine_.SyncEngWordAroundCaret(liveBefore, liveAfter, liveDirty, isNavigation);
        }
    }

    if (!engine_.IsEngTypoMode()) {
        // Even on a 1-letter prefix, pre-warm lastValidCaretRect_ so the bar snaps to the exact caret on letter #2!
        if (!engine_.GetEngWordBuffer().empty()) {
            QueryCaretRect(ec, pContext);
        }
        if (!engine_.IsComposing()) {
            candWnd_.Hide();
        }
        return;
    }
    KeyResult cur = engine_.GetCurrentState();
    if (cur.show_candidates) {
        RECT rc = QueryCaretRect(ec, pContext);
        if (cur.eng_is_typo && (wordRect.right - wordRect.left < 8)) {
            QueryEngWordRectLive(ec, pContext, cur.eng_before_len, cur.eng_after_len, wordRect);
        }
        const RECT* pWordRect = (wordRect.right - wordRect.left >= 8) ? &wordRect : nullptr;
        candWnd_.UpdateAndShow(cur, rc, pWordRect);
    } else {
        candWnd_.Hide();
    }
}

RECT KongStrokeTextService::GetBestCaretRectNoEdit() {
    // Prefer the last precise TSF caret rect when available (pre-warmed on letter #1 or previous edit).
    if (lastValidCaretRect_.left != 0 || lastValidCaretRect_.top != 0 ||
        lastValidCaretRect_.right != 0 || lastValidCaretRect_.bottom != 0) {
        return lastValidCaretRect_;
    }
    RECT rc = {0, 0, 0, 0};
    GUITHREADINFO gti = {};
    gti.cbSize = sizeof(gti);
    if (GetGUIThreadInfo(GetCurrentThreadId(), &gti) && gti.hwndCaret &&
        (gti.rcCaret.right > gti.rcCaret.left || gti.rcCaret.bottom > gti.rcCaret.top)) {
        POINT tl = { gti.rcCaret.left, gti.rcCaret.top };
        POINT br = { gti.rcCaret.right, gti.rcCaret.bottom };
        ClientToScreen(gti.hwndCaret, &tl);
        ClientToScreen(gti.hwndCaret, &br);
        rc.left = tl.x;
        rc.top = tl.y;
        rc.right = br.x;
        rc.bottom = br.y;
        return rc;
    }
    return rc; // empty -> candidate window falls back near cursor until deferred edit session updates
}

void KongStrokeTextService::ShowEngBarImmediate() {
    if (engine_.GetInputMode() != InputMode::English) return;
    if (!engine_.IsEngTypoMode()) {
        if (!engine_.IsComposing()) candWnd_.Hide();
        return;
    }
    KeyResult cur = engine_.GetCurrentState();
    if (!cur.show_candidates) {
        candWnd_.Hide();
        return;
    }
    candWnd_.UpdateAndShow(cur, GetBestCaretRectNoEdit(), nullptr);
}

void KongStrokeTextService::OnEngRefreshTimer() {
    if (!active_) return;
    bool isNav = pendingNavSync_;
    pendingNavSync_ = false;
    if (engine_.GetInputMode() != InputMode::English) return;
    if (!engine_.GetConfig().eng_typo_suggest) return;
    if (engine_.IsComposing() && !engine_.IsEngTypoMode()) return; // Chinese composition owns the window
    ITfContext* ctx = GetFocusedContext();
    if (ctx) {
        RequestShowTypoCandidates(ctx, true, isNav);
        ctx->Release();
    } else {
        ShowEngBarImmediate();
    }
}

namespace {

struct KS_CHARRANGE {
    LONG cpMin;
    LONG cpMax;
};

struct KS_TEXTRANGEW {
    KS_CHARRANGE chrg;
    LPWSTR lpstrText;
};

static constexpr UINT KS_EM_EXGETSEL = WM_USER + 52;
static constexpr UINT KS_EM_EXSETSEL = WM_USER + 55;
static constexpr UINT KS_EM_GETTEXTRANGE = WM_USER + 75;

static bool IsRichEditClass(const wchar_t* cls) {
    for (int i = 0; cls[i] != L'\0'; ++i) {
        if ((cls[i] == L'R' || cls[i] == L'r') &&
            (cls[i + 1] == L'I' || cls[i + 1] == L'i') &&
            (cls[i + 2] == L'C' || cls[i + 2] == L'c') &&
            (cls[i + 3] == L'H' || cls[i + 3] == L'h')) {
            return true;
        }
    }
    return false;
}

static bool WideEqualsAsciiCI(const wchar_t* buf, int len, const std::wstring& expected) {
    if (expected.empty()) return true;
    if (len != (int)expected.size()) return false;
    for (int i = 0; i < len; ++i) {
        wchar_t a = buf[i];
        wchar_t b = expected[i];
        if (a >= L'A' && a <= L'Z') a = (wchar_t)(a - L'A' + L'a');
        if (b >= L'A' && b <= L'Z') b = (wchar_t)(b - L'A' + L'a');
        if (a != b) return false;
    }
    return true;
}

static void ExtractTrailingEngWord(const wchar_t* buf, int len, std::string& outWord, bool& outDirty) {
    outWord.clear();
    outDirty = false;
    // Skip trailing invisible zero-width chars if any
    int end = len;
    while (end > 0 && (buf[end - 1] == 0x200B || buf[end - 1] == 0x200C || buf[end - 1] == 0x200D || buf[end - 1] == 0xFEFF)) {
        --end;
    }
    int start = end;
    while (start > 0) {
        wchar_t wc = buf[start - 1];
        if ((wc >= L'A' && wc <= L'Z') || (wc >= L'a' && wc <= L'z')) {
            --start;
        } else {
            break;
        }
    }
    if (start > 0) {
        wchar_t prev = buf[start - 1];
        if ((prev >= L'0' && prev <= L'9') || prev == L'_' || prev == L'@' || prev == L'/' || prev == L'\\') {
            outDirty = true;
            return;
        }
    }
    int wlen = end - start;
    if (wlen > 0 && wlen <= 32) {
        outWord.reserve((size_t)wlen);
        for (int i = start; i < end; ++i) {
            outWord.push_back((char)buf[i]);
        }
    } else if (wlen > 32) {
        outDirty = true;
    }
}

static void ExtractLeadingEngWord(const wchar_t* buf, int len, std::string& outWord, bool& outDirty) {
    outWord.clear();
    outDirty = false;
    int start = 0;
    while (start < len && (buf[start] == 0x200B || buf[start] == 0x200C || buf[start] == 0x200D || buf[start] == 0xFEFF)) {
        ++start;
    }
    int end = start;
    while (end < len) {
        wchar_t wc = buf[end];
        if ((wc >= L'A' && wc <= L'Z') || (wc >= L'a' && wc <= L'z')) {
            ++end;
        } else {
            break;
        }
    }
    if (end < len) {
        wchar_t next = buf[end];
        if ((next >= L'0' && next <= L'9') || next == L'_' || next == L'@' || next == L'/' || next == L'\\') {
            outDirty = true;
            return;
        }
    }
    int wlen = end - start;
    if (wlen > 0 && wlen <= 32) {
        outWord.reserve((size_t)wlen);
        for (int i = start; i < end; ++i) {
            outWord.push_back((char)buf[i]);
        }
    } else if (wlen > 32) {
        outDirty = true;
    }
}

static bool TryReadWin32EditTail(wchar_t* outBuf, int maxChars, int& outLen) {
    outLen = 0;
    GUITHREADINFO gti = {};
    gti.cbSize = sizeof(gti);
    if (!GetGUIThreadInfo(GetCurrentThreadId(), &gti) || !gti.hwndFocus) {
        return false;
    }
    HWND hFocus = gti.hwndFocus;
    wchar_t cls[64] = {};
    if (GetClassNameW(hFocus, cls, 64) <= 0) {
        return false;
    }

    if (IsRichEditClass(cls)) {
        KS_CHARRANGE cr = {0, 0};
        SendMessageW(hFocus, KS_EM_EXGETSEL, 0, (LPARAM)&cr);
        if (cr.cpMin == 0) {
            outLen = 0;
            return true;
        }
        if (cr.cpMin > 0) {
            LONG start = (cr.cpMin > maxChars - 1) ? (cr.cpMin - (maxChars - 1)) : 0;
            KS_TEXTRANGEW tr = {};
            tr.chrg.cpMin = start;
            tr.chrg.cpMax = cr.cpMin;
            tr.lpstrText = outBuf;
            LRESULT got = SendMessageW(hFocus, KS_EM_GETTEXTRANGE, 0, (LPARAM)&tr);
            if (got >= 0 && got < maxChars) {
                outLen = (int)got;
                return true;
            }
        }
        return false;
    }

    if (_wcsicmp(cls, L"Edit") == 0) {
        DWORD selStart = 0, selEnd = 0;
        SendMessageW(hFocus, EM_GETSEL, (WPARAM)&selStart, (LPARAM)&selEnd);
        if (selStart == 0) {
            outLen = 0;
            return true;
        }
        if (selStart > 0 && selStart <= 65536) {
            std::vector<wchar_t> buf((size_t)selStart + 2, L'\0');
            LRESULT got = SendMessageW(hFocus, WM_GETTEXT, (WPARAM)(selStart + 1), (LPARAM)buf.data());
            if (got >= 0) {
                int avail = (got < (LRESULT)selStart) ? (int)got : (int)selStart;
                int take = std::min<int>(avail, maxChars - 1);
                if (take > 0) {
                    std::memcpy(outBuf, buf.data() + (avail - take), (size_t)take * sizeof(wchar_t));
                }
                outBuf[take] = L'\0';
                outLen = take;
                return true;
            }
        }
    }
    return false;
}

static bool TryReadWin32EditAroundCaret(wchar_t* beforeBuf, int maxBefore, int& outBeforeLen,
                                        wchar_t* afterBuf, int maxAfter, int& outAfterLen) {
    outBeforeLen = 0;
    outAfterLen = 0;
    if (maxBefore > 0) beforeBuf[0] = L'\0';
    if (maxAfter > 0) afterBuf[0] = L'\0';

    GUITHREADINFO gti = {};
    gti.cbSize = sizeof(gti);
    if (!GetGUIThreadInfo(GetCurrentThreadId(), &gti) || !gti.hwndFocus) {
        return false;
    }
    HWND hFocus = gti.hwndFocus;
    wchar_t cls[64] = {};
    if (GetClassNameW(hFocus, cls, 64) <= 0) {
        return false;
    }

    if (IsRichEditClass(cls)) {
        KS_CHARRANGE cr = {0, 0};
        SendMessageW(hFocus, KS_EM_EXGETSEL, 0, (LPARAM)&cr);
        if (cr.cpMin != cr.cpMax) {
            // Active highlight selection: do not pop typo suggestions on top of selected text
            return true;
        }
        if (cr.cpMin > 0) {
            LONG start = (cr.cpMin > maxBefore - 1) ? (cr.cpMin - (maxBefore - 1)) : 0;
            KS_TEXTRANGEW tr = {};
            tr.chrg.cpMin = start;
            tr.chrg.cpMax = cr.cpMin;
            tr.lpstrText = beforeBuf;
            LRESULT got = SendMessageW(hFocus, KS_EM_GETTEXTRANGE, 0, (LPARAM)&tr);
            if (got >= 0 && got < maxBefore) {
                outBeforeLen = (int)got;
            }
        }
        {
            KS_TEXTRANGEW tr = {};
            tr.chrg.cpMin = cr.cpMin;
            tr.chrg.cpMax = cr.cpMin + (maxAfter - 1);
            tr.lpstrText = afterBuf;
            LRESULT got = SendMessageW(hFocus, KS_EM_GETTEXTRANGE, 0, (LPARAM)&tr);
            if (got >= 0 && got < maxAfter) {
                outAfterLen = (int)got;
            }
        }
        return true;
    }

    if (_wcsicmp(cls, L"Edit") == 0) {
        DWORD selStart = 0, selEnd = 0;
        SendMessageW(hFocus, EM_GETSEL, (WPARAM)&selStart, (LPARAM)&selEnd);
        if (selStart != selEnd) {
            return true;
        }
        LRESULT totalLen = SendMessageW(hFocus, WM_GETTEXTLENGTH, 0, 0);
        if (totalLen < 0 || totalLen > 65536) return false;
        if (totalLen == 0) return true;

        size_t need = (size_t)std::min<LRESULT>(totalLen, (LRESULT)selStart + (LRESULT)(maxAfter - 1));
        std::vector<wchar_t> buf(need + 2, L'\0');
        LRESULT got = SendMessageW(hFocus, WM_GETTEXT, (WPARAM)(need + 1), (LPARAM)buf.data());
        if (got < 0) return false;

        int availBefore = (got < (LRESULT)selStart) ? (int)got : (int)selStart;
        int takeBefore = std::min<int>(availBefore, maxBefore - 1);
        if (takeBefore > 0) {
            std::memcpy(beforeBuf, buf.data() + (availBefore - takeBefore), (size_t)takeBefore * sizeof(wchar_t));
            beforeBuf[takeBefore] = L'\0';
            outBeforeLen = takeBefore;
        }
        if ((LRESULT)selStart < got) {
            int availAfter = (int)(got - (LRESULT)selStart);
            int takeAfter = std::min<int>(availAfter, maxAfter - 1);
            if (takeAfter > 0) {
                std::memcpy(afterBuf, buf.data() + selStart, (size_t)takeAfter * sizeof(wchar_t));
                afterBuf[takeAfter] = L'\0';
                outAfterLen = takeAfter;
            }
        }
        return true;
    }
    return false;
}

static bool TryReplaceWin32EditAroundCaret(int beforeCount, int afterCount,
                                           const std::wstring& expectedOld, const std::wstring& replacement) {
    int totalCount = beforeCount + afterCount;
    if (totalCount <= 0 || beforeCount < 0 || afterCount < 0) return false;
    GUITHREADINFO gti = {};
    gti.cbSize = sizeof(gti);
    if (!GetGUIThreadInfo(GetCurrentThreadId(), &gti) || !gti.hwndFocus) {
        return false;
    }
    HWND hFocus = gti.hwndFocus;
    wchar_t cls[64] = {};
    if (GetClassNameW(hFocus, cls, 64) <= 0) {
        return false;
    }

    if (IsRichEditClass(cls)) {
        KS_CHARRANGE cr = {0, 0};
        SendMessageW(hFocus, KS_EM_EXGETSEL, 0, (LPARAM)&cr);
        if (cr.cpMin >= beforeCount && totalCount < 60) {
            LONG repStart = cr.cpMin - beforeCount;
            LONG repEnd = cr.cpMin + afterCount;
            if (!expectedOld.empty()) {
                wchar_t checkBuf[64] = {};
                KS_TEXTRANGEW tr = {};
                tr.chrg.cpMin = repStart;
                tr.chrg.cpMax = repEnd;
                tr.lpstrText = checkBuf;
                LRESULT got = SendMessageW(hFocus, KS_EM_GETTEXTRANGE, 0, (LPARAM)&tr);
                if (!WideEqualsAsciiCI(checkBuf, (int)got, expectedOld)) {
                    return false;
                }
            }
            KS_CHARRANGE rep = { repStart, repEnd };
            SendMessageW(hFocus, KS_EM_EXSETSEL, 0, (LPARAM)&rep);
            SendMessageW(hFocus, EM_REPLACESEL, TRUE, (LPARAM)replacement.c_str());
            return true;
        }
        return false;
    }

    if (_wcsicmp(cls, L"Edit") == 0) {
        DWORD selStart = 0, selEnd = 0;
        SendMessageW(hFocus, EM_GETSEL, (WPARAM)&selStart, (LPARAM)&selEnd);
        if (selStart >= (DWORD)beforeCount && selStart <= 65536 && totalCount < 60) {
            DWORD repStart = selStart - (DWORD)beforeCount;
            DWORD repEnd = selStart + (DWORD)afterCount;
            if (!expectedOld.empty()) {
                std::vector<wchar_t> buf((size_t)repEnd + 2, L'\0');
                LRESULT got = SendMessageW(hFocus, WM_GETTEXT, (WPARAM)(repEnd + 1), (LPARAM)buf.data());
                if (got < (LRESULT)repEnd || !WideEqualsAsciiCI(buf.data() + repStart, totalCount, expectedOld)) {
                    return false;
                }
            }
            SendMessageW(hFocus, EM_SETSEL, (WPARAM)repStart, (LPARAM)repEnd);
            SendMessageW(hFocus, EM_REPLACESEL, TRUE, (LPARAM)replacement.c_str());
            return true;
        }
    }
    return false;
}

static bool ClassifyBufferTail(const wchar_t* buf, int len, Engine::ContextKind& outKind) {
    for (int idx = len - 1; idx >= 0; --idx) {
        wchar_t wc = buf[idx];
        // Skip only invisible zero-width formatting characters (e.g. rich web editors)
        if (wc == 0x200B || wc == 0x200C || wc == 0x200D || wc == 0xFEFF) {
            continue;
        }
        if (wc == L'\r' || wc == L'\n') {
            outKind = Engine::ContextKind::Unknown;
            return true;
        }
        uint32_t cp = (uint32_t)wc;
        // Handle UTF-16 surrogate pair (e.g. CJK Extension B-I, emoji)
        if (wc >= 0xDC00 && wc <= 0xDFFF && idx > 0 && buf[idx - 1] >= 0xD800 && buf[idx - 1] <= 0xDBFF) {
            cp = 0x10000u + ((((uint32_t)buf[idx - 1] - 0xD800u) << 10) | ((uint32_t)wc - 0xDC00u));
        }
        outKind = Engine::ClassifyCodepoint(cp);
        return true;
    }
    return false;
}

static bool TryPeekWin32EditBeforeCaret(Engine::ContextKind& outKind) {
    wchar_t buf[16] = {};
    int len = 0;
    if (!TryReadWin32EditTail(buf, 16, len)) {
        return false;
    }
    if (len == 0) {
        outKind = Engine::ContextKind::Unknown;
        return true;
    }
    return ClassifyBufferTail(buf, len, outKind);
}

} // namespace

bool KongStrokeTextService::QueryEngWordRectLive(TfEditCookie ec, ITfContext* pContext,
                                                 int beforeCount, int afterCount, RECT& outWordRect) {
    outWordRect = {0, 0, 0, 0};
    if (!pContext || beforeCount < 0 || afterCount < 0 || (beforeCount + afterCount) <= 0) return false;

    TF_SELECTION sel = {};
    ULONG fetched = 0;
    if (FAILED(pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &sel, &fetched)) || fetched == 0 || !sel.range) {
        return false;
    }

    bool ok = false;
    ITfRange* pWord = nullptr;
    if (SUCCEEDED(sel.range->Clone(&pWord)) && pWord) {
        pWord->Collapse(ec, TF_ANCHOR_START);
        LONG s1 = 0, s2 = 0;
        bool okStart = (beforeCount == 0) ||
                       (SUCCEEDED(pWord->ShiftStart(ec, -beforeCount, &s1, nullptr)) && s1 == -beforeCount);
        bool okEnd = (afterCount == 0) ||
                     (SUCCEEDED(pWord->ShiftEnd(ec, afterCount, &s2, nullptr)) && s2 == afterCount);
        if (okStart && okEnd) {
            ITfContextView* pView = nullptr;
            if (SUCCEEDED(pContext->GetActiveView(&pView)) && pView) {
                BOOL clipped = FALSE;
                RECT r = {};
                if (SUCCEEDED(pView->GetTextExt(ec, pWord, &r, &clipped))) {
                    int w = r.right - r.left;
                    int h = r.bottom - r.top;
                    if (w >= 8 && w <= 800 && h >= 6 && h <= 160) {
                        outWordRect = r;
                        ok = true;
                    }
                }
                pView->Release();
            }
        }
        pWord->Release();
    }
    sel.range->Release();
    return ok;
}

bool KongStrokeTextService::TryReadEngWordAroundCaretLive(TfEditCookie ec, ITfContext* pContext,
                                                          std::string& outBefore, std::string& outAfter,
                                                          bool& outDirty, RECT& outWordRect) {
    outBefore.clear();
    outAfter.clear();
    outDirty = false;
    outWordRect = {0, 0, 0, 0};
    if (!pContext) return false;

    // Layer 1: TSF active text store (works in Word, UWP, Notepad++, Chrome/Edge TSF, File Explorer search, etc.)
    TF_SELECTION sel = {};
    ULONG fetched = 0;
    if (SUCCEEDED(pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &sel, &fetched)) && fetched > 0 && sel.range) {
        BOOL isEmpty = TRUE;
        sel.range->IsEmpty(ec, &isEmpty);
        if (!isEmpty) {
            // User has a non-empty text selection highlighted -> do not show typo bar over selection
            sel.range->Release();
            return true;
        }

        bool gotTsf = false;
        bool dirtyBefore = false, dirtyAfter = false;

        ITfRange* pBefore = nullptr;
        if (SUCCEEDED(sel.range->Clone(&pBefore)) && pBefore) {
            pBefore->Collapse(ec, TF_ANCHOR_START);
            LONG shifted = 0;
            if (SUCCEEDED(pBefore->ShiftStart(ec, -34, &shifted, nullptr)) && shifted < 0) {
                wchar_t buf[40] = {};
                ULONG cch = 0;
                if (SUCCEEDED(pBefore->GetText(ec, 0, buf, 38, &cch)) && cch > 0) {
                    ExtractTrailingEngWord(buf, (int)cch, outBefore, dirtyBefore);
                    gotTsf = true;
                }
            }
            pBefore->Release();
        }

        ITfRange* pAfter = nullptr;
        if (SUCCEEDED(sel.range->Clone(&pAfter)) && pAfter) {
            pAfter->Collapse(ec, TF_ANCHOR_END);
            LONG shifted = 0;
            if (SUCCEEDED(pAfter->ShiftEnd(ec, 34, &shifted, nullptr)) && shifted > 0) {
                wchar_t buf[40] = {};
                ULONG cch = 0;
                if (SUCCEEDED(pAfter->GetText(ec, 0, buf, 38, &cch)) && cch > 0) {
                    ExtractLeadingEngWord(buf, (int)cch, outAfter, dirtyAfter);
                    gotTsf = true;
                }
            }
            pAfter->Release();
        }

        sel.range->Release();

        if (gotTsf) {
            outDirty = dirtyBefore || dirtyAfter || ((outBefore.size() + outAfter.size()) > 32);
            if (!outDirty && (!outBefore.empty() || !outAfter.empty())) {
                QueryEngWordRectLive(ec, pContext, (int)outBefore.size(), (int)outAfter.size(), outWordRect);
            }
            return true;
        }
    }

    // Layer 2: Win32 RichEdit / Edit (Windows 11 Notepad RichEditD2DPT, File Explorer search/rename, dialogs)
    wchar_t wBefore[40] = {};
    wchar_t wAfter[40] = {};
    int bLen = 0, aLen = 0;
    if (TryReadWin32EditAroundCaret(wBefore, 38, bLen, wAfter, 38, aLen)) {
        bool dirtyBefore = false, dirtyAfter = false;
        if (bLen > 0) ExtractTrailingEngWord(wBefore, bLen, outBefore, dirtyBefore);
        if (aLen > 0) ExtractLeadingEngWord(wAfter, aLen, outAfter, dirtyAfter);
        outDirty = dirtyBefore || dirtyAfter || ((outBefore.size() + outAfter.size()) > 32);
        return true;
    }
    return false;
}

void KongStrokeTextService::FlushDeferredSendInputReplace() {
    if (!hasPendingReplace_) return;
    int bsCount = pendingReplaceBackspaces_;
    int delCount = pendingReplaceDeletes_;
    std::wstring text = pendingReplaceText_;
    hasPendingReplace_ = false;
    pendingReplaceBackspaces_ = 0;
    pendingReplaceDeletes_ = 0;
    pendingReplaceText_.clear();

    if (bsCount <= 0 && delCount <= 0 && text.empty()) return;

    lastEngKeyTick_ = GetTickCount64();

    std::vector<INPUT> inputs;
    inputs.reserve((size_t)(delCount + bsCount + (int)text.size()) * 2);

    // Delete characters AFTER caret first, then BackSpace characters BEFORE caret, then type replacement
    for (int i = 0; i < delCount; ++i) {
        INPUT down = {};
        down.type = INPUT_KEYBOARD;
        down.ki.wVk = VK_DELETE;
        down.ki.dwExtraInfo = KS_INJECT_MAGIC;
        inputs.push_back(down);

        INPUT up = down;
        up.ki.dwFlags = KEYEVENTF_KEYUP;
        inputs.push_back(up);
    }

    for (int i = 0; i < bsCount; ++i) {
        INPUT down = {};
        down.type = INPUT_KEYBOARD;
        down.ki.wVk = VK_BACK;
        down.ki.dwExtraInfo = KS_INJECT_MAGIC;
        inputs.push_back(down);

        INPUT up = down;
        up.ki.dwFlags = KEYEVENTF_KEYUP;
        inputs.push_back(up);
    }

    for (wchar_t ch : text) {
        INPUT down = {};
        down.type = INPUT_KEYBOARD;
        down.ki.wVk = 0;
        down.ki.wScan = (WORD)ch;
        down.ki.dwFlags = KEYEVENTF_UNICODE;
        down.ki.dwExtraInfo = KS_INJECT_MAGIC;
        inputs.push_back(down);

        INPUT up = down;
        up.ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
        inputs.push_back(up);
    }

    if (!inputs.empty()) {
        SendInput((UINT)inputs.size(), inputs.data(), sizeof(INPUT));
    }
}

bool KongStrokeTextService::ReplaceTextAroundCaret(TfEditCookie ec, ITfContext* pContext,
                                                   int beforeCount, int afterCount,
                                                   const std::wstring& expectedOld, const std::wstring& replacement) {
    int totalCount = beforeCount + afterCount;
    if (!pContext || totalCount <= 0 || beforeCount < 0 || afterCount < 0) return false;

    // Layer 1: Direct TSF range replacement (supports mid-word replacement with content verification!)
    TF_SELECTION sel = {};
    ULONG fetched = 0;
    if (SUCCEEDED(pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &sel, &fetched)) && fetched > 0 && sel.range) {
        ITfRange* pRange = sel.range;
        pRange->Collapse(ec, TF_ANCHOR_START);
        LONG shiftedStart = 0;
        LONG shiftedEnd = 0;
        bool okStart = (beforeCount == 0) ||
                       (SUCCEEDED(pRange->ShiftStart(ec, -beforeCount, &shiftedStart, nullptr)) && shiftedStart == -beforeCount);
        bool okEnd = (afterCount == 0) ||
                     (SUCCEEDED(pRange->ShiftEnd(ec, afterCount, &shiftedEnd, nullptr)) && shiftedEnd == afterCount);
        if (okStart && okEnd) {
            bool verified = true;
            if (!expectedOld.empty() && totalCount < 60) {
                wchar_t checkBuf[64] = {};
                ULONG cch = 0;
                if (FAILED(pRange->GetText(ec, 0, checkBuf, 62, &cch)) ||
                    !WideEqualsAsciiCI(checkBuf, (int)cch, expectedOld)) {
                    verified = false;
                }
            }
            if (verified) {
                HRESULT hrSet = pRange->SetText(ec, 0, replacement.c_str(), (LONG)replacement.size());
                if (SUCCEEDED(hrSet)) {
                    pRange->Collapse(ec, TF_ANCHOR_END);
                    TF_SELECTION endSel = {};
                    endSel.range = pRange;
                    endSel.style.ase = TF_AE_NONE;
                    endSel.style.fInterimChar = FALSE;
                    pContext->SetSelection(ec, 1, &endSel);
                    pRange->Release();
                    return true;
                }
            }
        }
        pRange->Release();
    }

    // Layer 2: Win32 RichEdit (Windows 11 Notepad) & classic Edit control (verified!)
    if (TryReplaceWin32EditAroundCaret(beforeCount, afterCount, expectedOld, replacement)) {
        return true;
    }

    // Layer 3: Guarded atomic SendInput fallback (works 100% in Chrome, Edge, Electron, Antigravity, VS Code, Discord, WhatsApp!)
    pendingReplaceBackspaces_ = beforeCount;
    pendingReplaceDeletes_ = afterCount;
    pendingReplaceText_ = replacement;
    hasPendingReplace_ = true;
    candWnd_.PostDeferredReplace();
    return true;
}

bool KongStrokeTextService::TryPeekContextBeforeCaretLive(TfEditCookie ec, ITfContext* pContext, Engine::ContextKind& outKind) {
    if (!pContext) return false;

    ITfRange* pBase = nullptr;
    if (composition_) {
        composition_->GetRange(&pBase);
    }
    if (!pBase) {
        TF_SELECTION sel = {};
        ULONG fetched = 0;
        if (SUCCEEDED(pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &sel, &fetched)) && fetched > 0 && sel.range) {
            pBase = sel.range;
        }
    }

    bool tsfHadResult = false;
    if (pBase) {
        ITfRange* pClone = nullptr;
        if (SUCCEEDED(pBase->Clone(&pClone)) && pClone) {
            pClone->Collapse(ec, TF_ANCHOR_START);
            LONG shifted = 0;
            if (SUCCEEDED(pClone->ShiftStart(ec, -8, &shifted, nullptr)) && shifted < 0) {
                wchar_t buf[16] = {};
                ULONG cch = 0;
                if (SUCCEEDED(pClone->GetText(ec, 0, buf, 16, &cch)) && cch > 0) {
                    contextStoreReadable_ = true;
                    if (ClassifyBufferTail(buf, (int)cch, outKind)) {
                        tsfHadResult = true;
                    } else {
                        outKind = Engine::ContextKind::Unknown;
                        tsfHadResult = true;
                    }
                }
            } else {
                // Check whether text exists after the caret (proves a real TSF text store at offset 0)
                LONG shiftedFwd = 0;
                if (SUCCEEDED(pClone->ShiftEnd(ec, 1, &shiftedFwd, nullptr)) && shiftedFwd > 0) {
                    contextStoreReadable_ = true;
                    outKind = Engine::ContextKind::Unknown;
                    tsfHadResult = true;
                }
            }
            pClone->Release();
        }
        pBase->Release();
    }

    if (tsfHadResult) {
        return true;
    }

    // Layer 2: Win32 RichEdit / Edit fallback (catches controls whose TSF store is empty)
    if (TryPeekWin32EditBeforeCaret(outKind)) {
        contextStoreReadable_ = true;
        return true;
    }

    // Layer 3: If this control's text store was previously readable and is now empty, caret is at start
    if (contextStoreReadable_) {
        outKind = Engine::ContextKind::Unknown;
        return true;
    }
    return false;
}

void KongStrokeTextService::PeekContextBeforeCaret(TfEditCookie ec, ITfContext* pContext, bool allowEmptyReset) {
    Engine::ContextKind found = Engine::ContextKind::Unknown;
    if (TryPeekContextBeforeCaretLive(ec, pContext, found)) {
        engine_.SetContextBeforeCaret(found);
    } else if (allowEmptyReset || !contextFromRecentKey_) {
        engine_.SetContextBeforeCaret(Engine::ContextKind::Unknown);
    }
}

void KongStrokeTextService::EndActiveComposition(TfEditCookie ec) {
    if (!composition_) return;
    ITfRange* pRange = nullptr;
    if (SUCCEEDED(composition_->GetRange(&pRange)) && pRange) {
        pRange->SetText(ec, 0, L"", 0);
        pRange->Release();
    }
    composition_->EndComposition(ec);
    composition_->Release();
    composition_ = nullptr;
}

RECT KongStrokeTextService::QueryCaretRect(TfEditCookie ec, ITfContext* pContext) {
    RECT rc = {0, 0, 0, 0};

    ITfRange* pRange = nullptr;
    if (composition_) {
        composition_->GetRange(&pRange);
    }
    if (!pRange && pContext) {
        TF_SELECTION sel = {};
        ULONG fetched = 0;
        if (SUCCEEDED(pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &sel, &fetched)) && fetched > 0) {
            pRange = sel.range;
        }
    }

    if (pRange && pContext) {
        ITfContextView* pView = nullptr;
        if (SUCCEEDED(pContext->GetActiveView(&pView)) && pView) {
            BOOL clipped = FALSE;
            RECT r = {};
            if (SUCCEEDED(pView->GetTextExt(ec, pRange, &r, &clipped))) {
                if (r.right != 0 || r.bottom != 0 || r.left != 0 || r.top != 0) {
                    rc = r;
                }
            }
            pView->Release();
        }
        pRange->Release();
    }

    if (rc.left == 0 && rc.top == 0 && rc.right == 0 && rc.bottom == 0) {
        GUITHREADINFO gti = {};
        gti.cbSize = sizeof(gti);
        if (GetGUIThreadInfo(GetCurrentThreadId(), &gti) && gti.hwndCaret &&
            (gti.rcCaret.right > gti.rcCaret.left || gti.rcCaret.bottom > gti.rcCaret.top)) {
            POINT tl = { gti.rcCaret.left, gti.rcCaret.top };
            POINT br = { gti.rcCaret.right, gti.rcCaret.bottom };
            ClientToScreen(gti.hwndCaret, &tl);
            ClientToScreen(gti.hwndCaret, &br);
            rc.left = tl.x;
            rc.top = tl.y;
            rc.right = br.x;
            rc.bottom = br.y;
        }
    }

    bool hasValid = (rc.left != 0 || rc.top != 0 || rc.right != 0 || rc.bottom != 0);
    if (hasValid) {
        lastValidCaretRect_ = rc;
        return rc;
    }

    if (lastValidCaretRect_.left != 0 || lastValidCaretRect_.top != 0 ||
        lastValidCaretRect_.right != 0 || lastValidCaretRect_.bottom != 0) {
        return lastValidCaretRect_;
    }

    POINT pt = {};
    GetCursorPos(&pt);
    rc.left = pt.x + 14;
    rc.top = pt.y + 18;
    rc.right = rc.left + 2;
    rc.bottom = rc.top + 18;
    return rc;
}

void KongStrokeTextService::ApplyEditResult(TfEditCookie ec, ITfContext* pContext, const KeyResult& res, bool showModeToast) {
    if (!pContext) return;

    struct OwnEditGuard {
        bool& flag;
        explicit OwnEditGuard(bool& f) : flag(f) { flag = true; }
        ~OwnEditGuard() { flag = false; }
    } ownEditGuard(inOwnEdit_);

    std::string commitText = res.commit_text;

    // Live real-time smart punctuation resolution INSIDE the guaranteed TSF EditSession:
    // reads the actual character immediately before the caret right before committing,
    // so moving back with mouse click or arrow keys between English and Chinese works 100% live!
    if (!res.smart_punct_name.empty() && res.smart_punct_eng_prefix.empty()) {
        Engine::ContextKind liveKind = Engine::ContextKind::Unknown;
        if (TryPeekContextBeforeCaretLive(ec, pContext, liveKind)) {
            bool liveUseFull = (liveKind == Engine::ContextKind::Chinese);
            std::string updated = engine_.ReResolveSmartPunctuation(
                res.smart_punct_name, res.smart_punct_used_full, liveUseFull);
            if (!updated.empty()) {
                commitText = updated;
            }
        }
    }

    if (!commitText.empty()) {
        std::wstring wcommit = Utf8ToWideStr(commitText);
        if (res.replace_before_caret > 0 || res.replace_after_caret > 0) {
            lastEngKeyTick_ = GetTickCount64();
            EndActiveComposition(ec);
            std::wstring wexpected = Utf8ToWideStr(res.replace_expected_text);
            ReplaceTextAroundCaret(ec, pContext, res.replace_before_caret, res.replace_after_caret, wexpected, wcommit);
        } else if (composition_) {
            ITfRange* pRange = nullptr;
            if (SUCCEEDED(composition_->GetRange(&pRange)) && pRange) {
                pRange->SetText(ec, 0, wcommit.c_str(), (LONG)wcommit.size());
                pRange->Collapse(ec, TF_ANCHOR_END);
                TF_SELECTION sel = {};
                sel.range = pRange;
                sel.style.ase = TF_AE_NONE;
                sel.style.fInterimChar = FALSE;
                pContext->SetSelection(ec, 1, &sel);
                pRange->Release();
            }
            composition_->EndComposition(ec);
            composition_->Release();
            composition_ = nullptr;
        } else {
            ITfInsertAtSelection* pIns = nullptr;
            if (SUCCEEDED(pContext->QueryInterface(IID_ITfInsertAtSelection, (void**)&pIns)) && pIns) {
                ITfRange* pRange = nullptr;
                if (SUCCEEDED(pIns->InsertTextAtSelection(ec, 0, wcommit.c_str(), (LONG)wcommit.size(), &pRange)) && pRange) {
                    pRange->Collapse(ec, TF_ANCHOR_END);
                    TF_SELECTION sel = {};
                    sel.range = pRange;
                    sel.style.ase = TF_AE_NONE;
                    sel.style.fInterimChar = FALSE;
                    pContext->SetSelection(ec, 1, &sel);
                    pRange->Release();
                }
                pIns->Release();
            }
        }
    }

    if (!res.preedit_text.empty()) {
        std::wstring wpre = Utf8ToWideStr(res.preedit_text);
        if (!composition_) {
            ITfInsertAtSelection* pIns = nullptr;
            ITfContextComposition* pCtxComp = nullptr;
            if (SUCCEEDED(pContext->QueryInterface(IID_ITfInsertAtSelection, (void**)&pIns)) && pIns &&
                SUCCEEDED(pContext->QueryInterface(IID_ITfContextComposition, (void**)&pCtxComp)) && pCtxComp) {
                ITfRange* pSelRange = nullptr;
                if (SUCCEEDED(pIns->InsertTextAtSelection(ec, TF_IAS_QUERYONLY, nullptr, 0, &pSelRange)) && pSelRange) {
                    pCtxComp->StartComposition(ec, pSelRange, static_cast<ITfCompositionSink*>(this), &composition_);
                    pSelRange->Release();
                }
            }
            if (pIns) pIns->Release();
            if (pCtxComp) pCtxComp->Release();
        }

        if (composition_) {
            ITfRange* pRange = nullptr;
            if (SUCCEEDED(composition_->GetRange(&pRange)) && pRange) {
                pRange->SetText(ec, 0, wpre.c_str(), (LONG)wpre.size());
                ITfRange* pEnd = nullptr;
                if (SUCCEEDED(pRange->Clone(&pEnd)) && pEnd) {
                    pEnd->Collapse(ec, TF_ANCHOR_END);
                    TF_SELECTION sel = {};
                    sel.range = pEnd;
                    sel.style.ase = TF_AE_NONE;
                    sel.style.fInterimChar = FALSE;
                    pContext->SetSelection(ec, 1, &sel);
                    pEnd->Release();
                }
                pRange->Release();
            }
        }
    } else {
        EndActiveComposition(ec);
    }

    if (res.show_candidates) {
        RECT rc = QueryCaretRect(ec, pContext);
        RECT wordRect = {0, 0, 0, 0};
        if (res.eng_is_typo) {
            QueryEngWordRectLive(ec, pContext, res.eng_before_len, res.eng_after_len, wordRect);
        }
        const RECT* pWordRect = (wordRect.right - wordRect.left >= 8) ? &wordRect : nullptr;
        candWnd_.UpdateAndShow(res, rc, pWordRect);
    } else {
        candWnd_.Hide();
    }

    if (showModeToast) {
        RECT rc = QueryCaretRect(ec, pContext);
        candWnd_.ShowModeToast(res.input_mode, rc);
    }
}

} // namespace ks
