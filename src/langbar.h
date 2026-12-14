#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <msctf.h>
#include <ctfutb.h>

#include "engine.h"
#include "guids.h"

namespace ks {

class KongStrokeTextService;

class KongStrokeLangBarButton :
    public KS_ITfLangBarItemButton,
    public ITfSource
{
public:
    explicit KongStrokeLangBarButton(KongStrokeTextService* svc);
    virtual ~KongStrokeLangBarButton();

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

    // ITfLangBarItem
    STDMETHODIMP GetInfo(TF_LANGBARITEMINFO* pInfo) override;
    STDMETHODIMP GetStatus(DWORD* pdwStatus) override;
    STDMETHODIMP Show(BOOL fShow) override;
    STDMETHODIMP GetTooltipString(BSTR* pbstrToolTip) override;

    // ITfLangBarItemButton
    STDMETHODIMP OnClick(KS_TfLBIClick click, POINT pt, const RECT* prcArea) override;
    STDMETHODIMP InitMenu(KS_ITfMenu* pMenu) override;
    STDMETHODIMP OnMenuSelect(UINT wID) override;
    STDMETHODIMP GetIcon(HICON* phIcon) override;
    STDMETHODIMP GetText(BSTR* pbstrText) override;

    // ITfSource
    STDMETHODIMP AdviseSink(REFIID riid, IUnknown* punk, DWORD* pdwCookie) override;
    STDMETHODIMP UnadviseSink(DWORD dwCookie) override;

    // Notify taskbar to refresh icon & tooltip (混 / 中 / 英)
    void UpdateState(InputMode mode);
    void DetachService();
    static void LaunchSettingsApp();

private:
    static HICON CreateModeIcon(InputMode mode);
    void OpenMemoryFolder();

    LONG refCount_ = 1;
    KongStrokeTextService* svc_ = nullptr;
    ITfLangBarItemSink* sink_ = nullptr;
    DWORD sinkCookie_ = 0;
    InputMode mode_ = InputMode::Mixed;
};

} // namespace ks
