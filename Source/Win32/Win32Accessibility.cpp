#include "Win32/Win32Accessibility.h"

#include "Core/Context.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#include <objbase.h>
#include <UIAutomation.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#endif

namespace holo {
#if defined(_WIN32)
namespace {
using UiaReturnRawElementProviderFn = LRESULT(WINAPI*)(
    HWND,
    WPARAM,
    LPARAM,
    IRawElementProviderSimple*);
using UiaHostProviderFromHwndFn = HRESULT(WINAPI*)(
    HWND,
    IRawElementProviderSimple**);
using UiaRaiseAutomationEventFn = HRESULT(WINAPI*)(
    IRawElementProviderSimple*,
    EVENTID);
using UiaRaiseAutomationPropertyChangedEventFn = HRESULT(WINAPI*)(
    IRawElementProviderSimple*,
    PROPERTYID,
    VARIANT,
    VARIANT);
using UiaRaiseStructureChangedEventFn = HRESULT(WINAPI*)(
    IRawElementProviderSimple*,
    StructureChangeType,
    int*,
    int);
using UiaClientsAreListeningFn = BOOL(WINAPI*)();
using SysAllocStringFn = BSTR(WINAPI*)(const OLECHAR*);
using SafeArrayCreateVectorFn = SAFEARRAY*(WINAPI*)(VARTYPE, LONG, ULONG);
using SafeArrayPutElementFn = HRESULT(WINAPI*)(SAFEARRAY*, LONG*, void*);

struct UiaDynamicApi {
    HMODULE uiaModule = nullptr;
    HMODULE oleAutModule = nullptr;
    bool loaded = false;

    UiaReturnRawElementProviderFn returnRawElementProvider = nullptr;
    UiaHostProviderFromHwndFn hostProviderFromHwnd = nullptr;
    UiaRaiseAutomationEventFn raiseAutomationEvent = nullptr;
    UiaRaiseAutomationPropertyChangedEventFn raisePropertyChangedEvent = nullptr;
    UiaRaiseStructureChangedEventFn raiseStructureChangedEvent = nullptr;
    UiaClientsAreListeningFn clientsAreListening = nullptr;
    SysAllocStringFn sysAllocString = nullptr;
    SafeArrayCreateVectorFn safeArrayCreateVector = nullptr;
    SafeArrayPutElementFn safeArrayPutElement = nullptr;

    void ensureLoaded() {
        if (loaded) {
            return;
        }
        loaded = true;
        uiaModule = LoadLibraryW(L"uiautomationcore.dll");
        if (uiaModule != nullptr) {
            returnRawElementProvider = reinterpret_cast<UiaReturnRawElementProviderFn>(
                reinterpret_cast<void*>(GetProcAddress(uiaModule, "UiaReturnRawElementProvider")));
            hostProviderFromHwnd = reinterpret_cast<UiaHostProviderFromHwndFn>(
                reinterpret_cast<void*>(GetProcAddress(uiaModule, "UiaHostProviderFromHwnd")));
            raiseAutomationEvent = reinterpret_cast<UiaRaiseAutomationEventFn>(
                reinterpret_cast<void*>(GetProcAddress(uiaModule, "UiaRaiseAutomationEvent")));
            raisePropertyChangedEvent = reinterpret_cast<UiaRaiseAutomationPropertyChangedEventFn>(
                reinterpret_cast<void*>(GetProcAddress(uiaModule, "UiaRaiseAutomationPropertyChangedEvent")));
            raiseStructureChangedEvent = reinterpret_cast<UiaRaiseStructureChangedEventFn>(
                reinterpret_cast<void*>(GetProcAddress(uiaModule, "UiaRaiseStructureChangedEvent")));
            clientsAreListening = reinterpret_cast<UiaClientsAreListeningFn>(
                reinterpret_cast<void*>(GetProcAddress(uiaModule, "UiaClientsAreListening")));
        }
        oleAutModule = LoadLibraryW(L"oleaut32.dll");
        if (oleAutModule != nullptr) {
            sysAllocString = reinterpret_cast<SysAllocStringFn>(
                reinterpret_cast<void*>(GetProcAddress(oleAutModule, "SysAllocString")));
            safeArrayCreateVector = reinterpret_cast<SafeArrayCreateVectorFn>(
                reinterpret_cast<void*>(GetProcAddress(oleAutModule, "SafeArrayCreateVector")));
            safeArrayPutElement = reinterpret_cast<SafeArrayPutElementFn>(
                reinterpret_cast<void*>(GetProcAddress(oleAutModule, "SafeArrayPutElement")));
        }
    }
};

UiaDynamicApi& uiaApi() {
    static UiaDynamicApi api;
    return api;
}

std::wstring utf8ToUtf16(std::string_view utf8) {
    if (utf8.empty()) {
        return std::wstring();
    }
    const int wideLen = MultiByteToWideChar(
        CP_UTF8,
        0,
        utf8.data(),
        static_cast<int>(utf8.size()),
        nullptr,
        0);
    if (wideLen <= 0) {
        return std::wstring();
    }
    std::wstring wide(static_cast<size_t>(wideLen), L'\0');
    MultiByteToWideChar(
        CP_UTF8,
        0,
        utf8.data(),
        static_cast<int>(utf8.size()),
        wide.data(),
        wideLen);
    return wide;
}

std::string utf16ToUtf8(const wchar_t* wide) {
    if (wide == nullptr || *wide == L'\0') {
        return std::string();
    }
    const int byteLen = WideCharToMultiByte(
        CP_UTF8,
        0,
        wide,
        -1,
        nullptr,
        0,
        nullptr,
        nullptr);
    if (byteLen <= 1) {
        return std::string();
    }
    std::string utf8(static_cast<size_t>(byteLen - 1), '\0');
    WideCharToMultiByte(
        CP_UTF8,
        0,
        wide,
        -1,
        utf8.data(),
        byteLen,
        nullptr,
        nullptr);
    return utf8;
}

BSTR allocBstrFromUtf8(std::string_view text) {
    uiaApi().ensureLoaded();
    if (uiaApi().sysAllocString == nullptr) {
        return nullptr;
    }
    const std::wstring wide = utf8ToUtf16(text);
    return uiaApi().sysAllocString(wide.empty() ? L"" : wide.c_str());
}

long mapUiaControlType(AccessibleRole role) {
    switch (role) {
    case AccessibleRole::Window:
    case AccessibleRole::Dialog:
        return UIA_WindowControlTypeId;
    case AccessibleRole::Pane:
        return UIA_PaneControlTypeId;
    case AccessibleRole::Text:
        return UIA_TextControlTypeId;
    case AccessibleRole::Button:
    case AccessibleRole::Switch:
        return UIA_ButtonControlTypeId;
    case AccessibleRole::CheckBox:
        return UIA_CheckBoxControlTypeId;
    case AccessibleRole::Slider:
        return UIA_SliderControlTypeId;
    case AccessibleRole::TextBox:
        return UIA_EditControlTypeId;
    case AccessibleRole::Image:
        return UIA_ImageControlTypeId;
    case AccessibleRole::ScrollArea:
        return UIA_PaneControlTypeId;
    case AccessibleRole::Separator:
        return UIA_SeparatorControlTypeId;
    case AccessibleRole::ListItem:
        return UIA_ListItemControlTypeId;
    case AccessibleRole::Menu:
        return UIA_MenuControlTypeId;
    case AccessibleRole::MenuItem:
        return UIA_MenuItemControlTypeId;
    case AccessibleRole::Tab:
        return UIA_TabItemControlTypeId;
    case AccessibleRole::TabPanel:
        return UIA_PaneControlTypeId;
    case AccessibleRole::Tree:
        return UIA_TreeControlTypeId;
    case AccessibleRole::TreeItem:
        return UIA_TreeItemControlTypeId;
    case AccessibleRole::ProgressBar:
        return UIA_ProgressBarControlTypeId;
    case AccessibleRole::ComboBox:
        return UIA_ComboBoxControlTypeId;
    default:
        return UIA_CustomControlTypeId;
    }
}

bool isFocusableRole(AccessibleRole role) {
    switch (role) {
    case AccessibleRole::Button:
    case AccessibleRole::CheckBox:
    case AccessibleRole::Switch:
    case AccessibleRole::Slider:
    case AccessibleRole::TextBox:
    case AccessibleRole::MenuItem:
    case AccessibleRole::Tab:
    case AccessibleRole::ListItem:
    case AccessibleRole::TreeItem:
    case AccessibleRole::ComboBox:
        return true;
    default:
        return false;
    }
}

bool supportsInvoke(const AccessibleNode& node) {
    return node.role == AccessibleRole::Button ||
        node.role == AccessibleRole::MenuItem;
}

bool supportsToggle(const AccessibleNode& node) {
    return node.hasToggleState ||
        node.role == AccessibleRole::CheckBox ||
        node.role == AccessibleRole::Switch;
}

bool supportsRange(const AccessibleNode& node) {
    return node.hasRangeValue ||
        node.role == AccessibleRole::Slider ||
        node.role == AccessibleRole::ProgressBar;
}

bool supportsValue(const AccessibleNode& node) {
    return node.role == AccessibleRole::TextBox ||
        node.role == AccessibleRole::ComboBox ||
        node.role == AccessibleRole::Slider;
}

bool supportsExpand(const AccessibleNode& node) {
    return node.hasExpandState ||
        node.role == AccessibleRole::ComboBox ||
        node.role == AccessibleRole::TreeItem;
}

bool supportsSelectionItem(const AccessibleNode& node) {
    return node.role == AccessibleRole::Tab ||
        node.role == AccessibleRole::ListItem ||
        node.role == AccessibleRole::TreeItem;
}

struct Win32A11yHostState {
    std::mutex mutex;
    HWND hwnd = nullptr;
    Context* context = nullptr;
    float scale = 1.0f;
    std::vector<AccessibleNode> nodes;
    std::vector<int32_t> parentAccessIdx;
    std::vector<size_t> rootChildIndices;
    uint64_t lastFocusedId = 0;
    uint64_t lastStructureSignature = 0;
};

struct HostEntry {
    HWND hwnd = nullptr;
    std::shared_ptr<Win32A11yHostState> state;
};

std::mutex gHostRegistryMutex;
std::vector<HostEntry> gHostRegistry;

std::shared_ptr<Win32A11yHostState> findOrCreateHost(HWND hwnd, Context* ctx, bool createIfMissing) {
    std::lock_guard<std::mutex> lock(gHostRegistryMutex);
    for (HostEntry& entry : gHostRegistry) {
        if (entry.hwnd == hwnd) {
            if (ctx != nullptr) {
                std::lock_guard<std::mutex> hostLock(entry.state->mutex);
                entry.state->context = ctx;
            }
            return entry.state;
        }
    }
    if (!createIfMissing) {
        return nullptr;
    }
    auto state = std::make_shared<Win32A11yHostState>();
    state->hwnd = hwnd;
    state->context = ctx;
    gHostRegistry.push_back(HostEntry{hwnd, state});
    return state;
}

void removeHostEntry(HWND hwnd) {
    std::shared_ptr<Win32A11yHostState> removed;
    {
        std::lock_guard<std::mutex> lock(gHostRegistryMutex);
        for (size_t i = 0; i < gHostRegistry.size(); i++) {
            if (gHostRegistry[i].hwnd == hwnd) {
                removed = std::move(gHostRegistry[i].state);
                gHostRegistry.erase(gHostRegistry.begin() + static_cast<std::ptrdiff_t>(i));
                break;
            }
        }
    }
    if (removed != nullptr) {
        std::lock_guard<std::mutex> hostLock(removed->mutex);
        removed->context = nullptr;
        removed->hwnd = nullptr;
    }
}

int findNodeIndexLocked(const Win32A11yHostState& state, uint64_t nodeId) {
    for (size_t i = 0; i < state.nodes.size(); i++) {
        if (state.nodes[i].id == nodeId) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

class HoloUiaProvider final :
    public IRawElementProviderSimple,
    public IRawElementProviderFragment,
    public IRawElementProviderFragmentRoot,
    public IInvokeProvider,
    public IToggleProvider,
    public IRangeValueProvider,
    public IValueProvider,
    public IExpandCollapseProvider,
    public ISelectionItemProvider {
public:
    HoloUiaProvider(
        std::shared_ptr<Win32A11yHostState> hostState,
        bool isRoot,
        uint64_t nodeId)
        : _refCount(1)
        , _host(std::move(hostState))
        , _isRoot(isRoot)
        , _nodeId(nodeId) {
    }

    ~HoloUiaProvider() = default;

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppvObject) override {
        if (ppvObject == nullptr) {
            return E_INVALIDARG;
        }
        *ppvObject = nullptr;
        if (IsEqualIID(riid, __uuidof(IUnknown)) ||
            IsEqualIID(riid, __uuidof(IRawElementProviderSimple))) {
            *ppvObject = static_cast<IRawElementProviderSimple*>(this);
        } else if (IsEqualIID(riid, __uuidof(IRawElementProviderFragment))) {
            *ppvObject = static_cast<IRawElementProviderFragment*>(this);
        } else if (_isRoot && IsEqualIID(riid, __uuidof(IRawElementProviderFragmentRoot))) {
            *ppvObject = static_cast<IRawElementProviderFragmentRoot*>(this);
        } else if (IsEqualIID(riid, __uuidof(IInvokeProvider))) {
            *ppvObject = static_cast<IInvokeProvider*>(this);
        } else if (IsEqualIID(riid, __uuidof(IToggleProvider))) {
            *ppvObject = static_cast<IToggleProvider*>(this);
        } else if (IsEqualIID(riid, __uuidof(IRangeValueProvider))) {
            *ppvObject = static_cast<IRangeValueProvider*>(this);
        } else if (IsEqualIID(riid, __uuidof(IValueProvider))) {
            *ppvObject = static_cast<IValueProvider*>(this);
        } else if (IsEqualIID(riid, __uuidof(IExpandCollapseProvider))) {
            *ppvObject = static_cast<IExpandCollapseProvider*>(this);
        } else if (IsEqualIID(riid, __uuidof(ISelectionItemProvider))) {
            *ppvObject = static_cast<ISelectionItemProvider*>(this);
        } else {
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return static_cast<ULONG>(_refCount.fetch_add(1, std::memory_order_relaxed) + 1);
    }

    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG next = static_cast<ULONG>(_refCount.fetch_sub(1, std::memory_order_acq_rel) - 1);
        if (next == 0) {
            delete this;
        }
        return next;
    }

    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* pRetVal) override {
        if (pRetVal == nullptr) {
            return E_INVALIDARG;
        }
        *pRetVal = static_cast<ProviderOptions>(
            ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID patternId, IUnknown** pRetVal) override {
        if (pRetVal == nullptr) {
            return E_INVALIDARG;
        }
        *pRetVal = nullptr;
        if (_isRoot || _host == nullptr) {
            return S_OK;
        }
        std::lock_guard<std::mutex> lock(_host->mutex);
        const int idx = findNodeIndexLocked(*_host, _nodeId);
        if (idx < 0) {
            return S_OK;
        }
        const AccessibleNode& node = _host->nodes[static_cast<size_t>(idx)];
        if (patternId == UIA_InvokePatternId && supportsInvoke(node)) {
            *pRetVal = static_cast<IInvokeProvider*>(this);
        } else if (patternId == UIA_TogglePatternId && supportsToggle(node)) {
            *pRetVal = static_cast<IToggleProvider*>(this);
        } else if (patternId == UIA_RangeValuePatternId && supportsRange(node)) {
            *pRetVal = static_cast<IRangeValueProvider*>(this);
        } else if (patternId == UIA_ValuePatternId && supportsValue(node)) {
            *pRetVal = static_cast<IValueProvider*>(this);
        } else if (patternId == UIA_ExpandCollapsePatternId && supportsExpand(node)) {
            *pRetVal = static_cast<IExpandCollapseProvider*>(this);
        } else if (patternId == UIA_SelectionItemPatternId && supportsSelectionItem(node)) {
            *pRetVal = static_cast<ISelectionItemProvider*>(this);
        }
        if (*pRetVal != nullptr) {
            AddRef();
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID propertyId, VARIANT* pRetVal) override {
        if (pRetVal == nullptr) {
            return E_INVALIDARG;
        }
        pRetVal->vt = VT_EMPTY;
        if (_host == nullptr) {
            return S_OK;
        }

        if (_isRoot) {
            if (propertyId == UIA_ControlTypePropertyId) {
                pRetVal->vt = VT_I4;
                pRetVal->lVal = UIA_WindowControlTypeId;
            } else if (propertyId == UIA_IsControlElementPropertyId ||
                propertyId == UIA_IsContentElementPropertyId ||
                propertyId == UIA_IsEnabledPropertyId ||
                propertyId == UIA_IsKeyboardFocusablePropertyId) {
                pRetVal->vt = VT_BOOL;
                pRetVal->boolVal = VARIANT_TRUE;
            } else if (propertyId == UIA_NamePropertyId) {
                std::lock_guard<std::mutex> lock(_host->mutex);
                if (_host->hwnd != nullptr && IsWindow(_host->hwnd)) {
                    wchar_t titleBuf[256]{};
                    GetWindowTextW(_host->hwnd, titleBuf, 255);
                    if (titleBuf[0] != L'\0') {
                        uiaApi().ensureLoaded();
                        if (uiaApi().sysAllocString != nullptr) {
                            pRetVal->vt = VT_BSTR;
                            pRetVal->bstrVal = uiaApi().sysAllocString(titleBuf);
                        }
                    }
                }
            }
            return S_OK;
        }

        std::lock_guard<std::mutex> lock(_host->mutex);
        const int idx = findNodeIndexLocked(*_host, _nodeId);
        if (idx < 0) {
            return S_OK;
        }
        const AccessibleNode& node = _host->nodes[static_cast<size_t>(idx)];

        if (propertyId == UIA_ControlTypePropertyId) {
            pRetVal->vt = VT_I4;
            pRetVal->lVal = mapUiaControlType(node.role);
        } else if (propertyId == UIA_NamePropertyId) {
            BSTR bstr = allocBstrFromUtf8(node.name);
            if (bstr != nullptr) {
                pRetVal->vt = VT_BSTR;
                pRetVal->bstrVal = bstr;
            }
        } else if (propertyId == UIA_AutomationIdPropertyId) {
            char idBuf[32]{};
            std::snprintf(idBuf, sizeof(idBuf), "%llu", static_cast<unsigned long long>(node.id));
            BSTR bstr = allocBstrFromUtf8(idBuf);
            if (bstr != nullptr) {
                pRetVal->vt = VT_BSTR;
                pRetVal->bstrVal = bstr;
            }
        } else if (propertyId == UIA_IsEnabledPropertyId) {
            pRetVal->vt = VT_BOOL;
            pRetVal->boolVal = node.disabled ? VARIANT_FALSE : VARIANT_TRUE;
        } else if (propertyId == UIA_HasKeyboardFocusPropertyId) {
            pRetVal->vt = VT_BOOL;
            pRetVal->boolVal = node.focused ? VARIANT_TRUE : VARIANT_FALSE;
        } else if (propertyId == UIA_IsKeyboardFocusablePropertyId) {
            pRetVal->vt = VT_BOOL;
            pRetVal->boolVal = (!node.disabled && isFocusableRole(node.role)) ? VARIANT_TRUE : VARIANT_FALSE;
        } else if (propertyId == UIA_IsPasswordPropertyId) {
            pRetVal->vt = VT_BOOL;
            pRetVal->boolVal = node.isPassword ? VARIANT_TRUE : VARIANT_FALSE;
        } else if (propertyId == UIA_IsDialogPropertyId) {
            pRetVal->vt = VT_BOOL;
            pRetVal->boolVal = (node.role == AccessibleRole::Dialog) ? VARIANT_TRUE : VARIANT_FALSE;
        } else if (propertyId == UIA_IsOffscreenPropertyId) {
            pRetVal->vt = VT_BOOL;
            pRetVal->boolVal = node.bounds.isEmpty() ? VARIANT_TRUE : VARIANT_FALSE;
        } else if (propertyId == UIA_IsControlElementPropertyId ||
            propertyId == UIA_IsContentElementPropertyId) {
            pRetVal->vt = VT_BOOL;
            pRetVal->boolVal = VARIANT_TRUE;
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** pRetVal) override {
        if (pRetVal == nullptr) {
            return E_INVALIDARG;
        }
        *pRetVal = nullptr;
        if (!_isRoot || _host == nullptr) {
            return S_OK;
        }
        HWND hwnd = nullptr;
        {
            std::lock_guard<std::mutex> lock(_host->mutex);
            hwnd = _host->hwnd;
        }
        if (hwnd == nullptr || !IsWindow(hwnd)) {
            return S_OK;
        }
        uiaApi().ensureLoaded();
        if (uiaApi().hostProviderFromHwnd != nullptr) {
            return uiaApi().hostProviderFromHwnd(hwnd, pRetVal);
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Navigate(
        NavigateDirection direction,
        IRawElementProviderFragment** pRetVal) override {
        if (pRetVal == nullptr) {
            return E_INVALIDARG;
        }
        *pRetVal = nullptr;
        if (_host == nullptr) {
            return S_OK;
        }
        std::lock_guard<std::mutex> lock(_host->mutex);
        if (_isRoot) {
            if (direction == NavigateDirection_FirstChild && !_host->rootChildIndices.empty()) {
                const size_t childIdx = _host->rootChildIndices.front();
                *pRetVal = new HoloUiaProvider(_host, false, _host->nodes[childIdx].id);
            } else if (direction == NavigateDirection_LastChild && !_host->rootChildIndices.empty()) {
                const size_t childIdx = _host->rootChildIndices.back();
                *pRetVal = new HoloUiaProvider(_host, false, _host->nodes[childIdx].id);
            }
            return S_OK;
        }

        const int idx = findNodeIndexLocked(*_host, _nodeId);
        if (idx < 0) {
            return S_OK;
        }
        const AccessibleNode& node = _host->nodes[static_cast<size_t>(idx)];
        const int32_t parentIdx = _host->parentAccessIdx[static_cast<size_t>(idx)];

        if (direction == NavigateDirection_Parent) {
            if (parentIdx < 0) {
                *pRetVal = new HoloUiaProvider(_host, true, 0);
            } else {
                *pRetVal = new HoloUiaProvider(
                    _host,
                    false,
                    _host->nodes[static_cast<size_t>(parentIdx)].id);
            }
            return S_OK;
        }

        if (direction == NavigateDirection_FirstChild) {
            if (!node.childIndices.empty()) {
                const size_t c = node.childIndices.front();
                *pRetVal = new HoloUiaProvider(_host, false, _host->nodes[c].id);
            }
            return S_OK;
        }

        if (direction == NavigateDirection_LastChild) {
            if (!node.childIndices.empty()) {
                const size_t c = node.childIndices.back();
                *pRetVal = new HoloUiaProvider(_host, false, _host->nodes[c].id);
            }
            return S_OK;
        }

        const std::vector<size_t>& siblings = parentIdx < 0
            ? _host->rootChildIndices
            : _host->nodes[static_cast<size_t>(parentIdx)].childIndices;
        size_t pos = 0;
        bool found = false;
        for (size_t si = 0; si < siblings.size(); si++) {
            if (siblings[si] == static_cast<size_t>(idx)) {
                pos = si;
                found = true;
                break;
            }
        }
        if (!found) {
            return S_OK;
        }
        if (direction == NavigateDirection_NextSibling && pos + 1u < siblings.size()) {
            const size_t nextIdx = siblings[pos + 1u];
            *pRetVal = new HoloUiaProvider(_host, false, _host->nodes[nextIdx].id);
        } else if (direction == NavigateDirection_PreviousSibling && pos > 0u) {
            const size_t prevIdx = siblings[pos - 1u];
            *pRetVal = new HoloUiaProvider(_host, false, _host->nodes[prevIdx].id);
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** pRetVal) override {
        if (pRetVal == nullptr) {
            return E_INVALIDARG;
        }
        *pRetVal = nullptr;
        if (_isRoot) {
            return S_OK;
        }
        uiaApi().ensureLoaded();
        if (uiaApi().safeArrayCreateVector == nullptr || uiaApi().safeArrayPutElement == nullptr) {
            return S_OK;
        }
        SAFEARRAY* psa = uiaApi().safeArrayCreateVector(VT_I4, 0, 2);
        if (psa == nullptr) {
            return E_OUTOFMEMORY;
        }
        int32_t idParts[2] = {
            UiaAppendRuntimeId,
            static_cast<int32_t>((_nodeId ^ (_nodeId >> 32)) & 0x7FFFFFFFull)
        };
        if (idParts[1] == 0) {
            idParts[1] = 1;
        }
        LONG i0 = 0;
        LONG i1 = 1;
        uiaApi().safeArrayPutElement(psa, &i0, &idParts[0]);
        uiaApi().safeArrayPutElement(psa, &i1, &idParts[1]);
        *pRetVal = psa;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* pRetVal) override {
        if (pRetVal == nullptr) {
            return E_INVALIDARG;
        }
        *pRetVal = UiaRect{0.0, 0.0, 0.0, 0.0};
        if (_host == nullptr) {
            return S_OK;
        }
        std::lock_guard<std::mutex> lock(_host->mutex);
        if (_host->hwnd == nullptr || !IsWindow(_host->hwnd)) {
            return S_OK;
        }
        const float s = std::max(0.5f, _host->scale);
        if (_isRoot) {
            RECT rc{};
            GetWindowRect(_host->hwnd, &rc);
            pRetVal->left = static_cast<double>(rc.left);
            pRetVal->top = static_cast<double>(rc.top);
            pRetVal->width = static_cast<double>(rc.right - rc.left);
            pRetVal->height = static_cast<double>(rc.bottom - rc.top);
            return S_OK;
        }
        const int idx = findNodeIndexLocked(*_host, _nodeId);
        if (idx < 0) {
            return S_OK;
        }
        const Rect& b = _host->nodes[static_cast<size_t>(idx)].bounds;
        POINT clientPt{
            static_cast<LONG>(std::lround(b.x * s)),
            static_cast<LONG>(std::lround(b.y * s))
        };
        ClientToScreen(_host->hwnd, &clientPt);
        pRetVal->left = static_cast<double>(clientPt.x);
        pRetVal->top = static_cast<double>(clientPt.y);
        pRetVal->width = static_cast<double>(b.width * s);
        pRetVal->height = static_cast<double>(b.height * s);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** pRetVal) override {
        if (pRetVal == nullptr) {
            return E_INVALIDARG;
        }
        *pRetVal = nullptr;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE SetFocus() override {
        if (_isRoot) {
            return S_OK;
        }
        queueAction(AccessibleAction::Focus);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_FragmentRoot(IRawElementProviderFragmentRoot** pRetVal) override {
        if (pRetVal == nullptr) {
            return E_INVALIDARG;
        }
        *pRetVal = new HoloUiaProvider(_host, true, 0);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE ElementProviderFromPoint(
        double x,
        double y,
        IRawElementProviderFragment** pRetVal) override {
        if (pRetVal == nullptr) {
            return E_INVALIDARG;
        }
        *pRetVal = nullptr;
        if (_host == nullptr) {
            return S_OK;
        }
        std::lock_guard<std::mutex> lock(_host->mutex);
        if (_host->hwnd == nullptr || !IsWindow(_host->hwnd)) {
            return S_OK;
        }
        POINT pt{static_cast<LONG>(std::lround(x)), static_cast<LONG>(std::lround(y))};
        ScreenToClient(_host->hwnd, &pt);
        const float s = std::max(0.5f, _host->scale);
        const Vec2 logicalPt(static_cast<float>(pt.x) / s, static_cast<float>(pt.y) / s);
        for (int i = static_cast<int>(_host->nodes.size()) - 1; i >= 0; i--) {
            const AccessibleNode& n = _host->nodes[static_cast<size_t>(i)];
            if (n.bounds.contains(logicalPt)) {
                *pRetVal = new HoloUiaProvider(_host, false, n.id);
                return S_OK;
            }
        }
        *pRetVal = new HoloUiaProvider(_host, true, 0);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetFocus(IRawElementProviderFragment** pRetVal) override {
        if (pRetVal == nullptr) {
            return E_INVALIDARG;
        }
        *pRetVal = nullptr;
        if (_host == nullptr) {
            return S_OK;
        }
        std::lock_guard<std::mutex> lock(_host->mutex);
        for (const AccessibleNode& n : _host->nodes) {
            if (n.focused) {
                *pRetVal = new HoloUiaProvider(_host, false, n.id);
                return S_OK;
            }
        }
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Invoke() override {
        queueAction(AccessibleAction::Invoke);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Toggle() override {
        queueAction(AccessibleAction::Toggle);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_ToggleState(ToggleState* pRetVal) override {
        if (pRetVal == nullptr) {
            return E_INVALIDARG;
        }
        std::lock_guard<std::mutex> lock(_host->mutex);
        const int idx = findNodeIndexLocked(*_host, _nodeId);
        *pRetVal = (idx >= 0 && _host->nodes[static_cast<size_t>(idx)].checked)
            ? ToggleState_On
            : ToggleState_Off;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE SetValue(double val) override {
        queueAction(AccessibleAction::SetNumericValue, std::string_view(), val);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_Value(double* pRetVal) override {
        if (pRetVal == nullptr) {
            return E_INVALIDARG;
        }
        std::lock_guard<std::mutex> lock(_host->mutex);
        const int idx = findNodeIndexLocked(*_host, _nodeId);
        *pRetVal = idx >= 0 ? _host->nodes[static_cast<size_t>(idx)].numericValue : 0.0;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_IsReadOnly(BOOL* pRetVal) override {
        if (pRetVal == nullptr) {
            return E_INVALIDARG;
        }
        std::lock_guard<std::mutex> lock(_host->mutex);
        const int idx = findNodeIndexLocked(*_host, _nodeId);
        const bool ro = idx >= 0 &&
            (_host->nodes[static_cast<size_t>(idx)].readOnly ||
                _host->nodes[static_cast<size_t>(idx)].disabled);
        *pRetVal = ro ? TRUE : FALSE;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_Maximum(double* pRetVal) override {
        if (pRetVal == nullptr) {
            return E_INVALIDARG;
        }
        std::lock_guard<std::mutex> lock(_host->mutex);
        const int idx = findNodeIndexLocked(*_host, _nodeId);
        *pRetVal = idx >= 0 ? _host->nodes[static_cast<size_t>(idx)].maxValue : 1.0;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_Minimum(double* pRetVal) override {
        if (pRetVal == nullptr) {
            return E_INVALIDARG;
        }
        std::lock_guard<std::mutex> lock(_host->mutex);
        const int idx = findNodeIndexLocked(*_host, _nodeId);
        *pRetVal = idx >= 0 ? _host->nodes[static_cast<size_t>(idx)].minValue : 0.0;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_LargeChange(double* pRetVal) override {
        if (pRetVal == nullptr) {
            return E_INVALIDARG;
        }
        std::lock_guard<std::mutex> lock(_host->mutex);
        const int idx = findNodeIndexLocked(*_host, _nodeId);
        const double span = idx >= 0
            ? (_host->nodes[static_cast<size_t>(idx)].maxValue -
                _host->nodes[static_cast<size_t>(idx)].minValue)
            : 1.0;
        *pRetVal = std::max(0.01, span * 0.1);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_SmallChange(double* pRetVal) override {
        if (pRetVal == nullptr) {
            return E_INVALIDARG;
        }
        std::lock_guard<std::mutex> lock(_host->mutex);
        const int idx = findNodeIndexLocked(*_host, _nodeId);
        const double span = idx >= 0
            ? (_host->nodes[static_cast<size_t>(idx)].maxValue -
                _host->nodes[static_cast<size_t>(idx)].minValue)
            : 1.0;
        *pRetVal = std::max(0.01, span * 0.02);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE SetValue(LPCWSTR val) override {
        const std::string utf8 = utf16ToUtf8(val);
        queueAction(AccessibleAction::SetValue, utf8, 0.0);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_Value(BSTR* pRetVal) override {
        if (pRetVal == nullptr) {
            return E_INVALIDARG;
        }
        std::lock_guard<std::mutex> lock(_host->mutex);
        const int idx = findNodeIndexLocked(*_host, _nodeId);
        if (idx < 0 || _host->nodes[static_cast<size_t>(idx)].isPassword) {
            *pRetVal = allocBstrFromUtf8(std::string_view());
            return S_OK;
        }
        *pRetVal = allocBstrFromUtf8(_host->nodes[static_cast<size_t>(idx)].value);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Expand() override {
        queueAction(AccessibleAction::Expand);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Collapse() override {
        queueAction(AccessibleAction::Collapse);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_ExpandCollapseState(ExpandCollapseState* pRetVal) override {
        if (pRetVal == nullptr) {
            return E_INVALIDARG;
        }
        std::lock_guard<std::mutex> lock(_host->mutex);
        const int idx = findNodeIndexLocked(*_host, _nodeId);
        *pRetVal = (idx >= 0 && _host->nodes[static_cast<size_t>(idx)].expanded)
            ? ExpandCollapseState_Expanded
            : ExpandCollapseState_Collapsed;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Select() override {
        queueAction(AccessibleAction::Select);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE AddToSelection() override {
        queueAction(AccessibleAction::Select);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE RemoveFromSelection() override {
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_IsSelected(BOOL* pRetVal) override {
        if (pRetVal == nullptr) {
            return E_INVALIDARG;
        }
        std::lock_guard<std::mutex> lock(_host->mutex);
        const int idx = findNodeIndexLocked(*_host, _nodeId);
        *pRetVal = (idx >= 0 && _host->nodes[static_cast<size_t>(idx)].selected) ? TRUE : FALSE;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_SelectionContainer(IRawElementProviderSimple** pRetVal) override {
        if (pRetVal == nullptr) {
            return E_INVALIDARG;
        }
        *pRetVal = new HoloUiaProvider(_host, true, 0);
        return S_OK;
    }

private:
    void queueAction(
        AccessibleAction action,
        std::string_view text = std::string_view(),
        double numeric = 0.0) {
        if (_host == nullptr || _isRoot) {
            return;
        }
        Context* ctx = nullptr;
        {
            std::lock_guard<std::mutex> lock(_host->mutex);
            ctx = _host->context;
        }
        if (ctx != nullptr) {
            ctx->queueAccessibleAction(_nodeId, action, text, numeric);
        }
    }

    std::atomic<ULONG> _refCount;
    std::shared_ptr<Win32A11yHostState> _host;
    bool _isRoot = false;
    uint64_t _nodeId = 0;
};
}
#endif

void Win32Accessibility::attachWindow(void* nativeWindowHandle, Context& context) {
#if defined(_WIN32)
    HWND hwnd = static_cast<HWND>(nativeWindowHandle);
    if (hwnd == nullptr) {
        return;
    }
    context.setAccessibilityEnabled(true);
    findOrCreateHost(hwnd, &context, true);
#else
    (void)nativeWindowHandle;
    (void)context;
#endif
}

void Win32Accessibility::detachWindow(void* nativeWindowHandle) {
#if defined(_WIN32)
    HWND hwnd = static_cast<HWND>(nativeWindowHandle);
    if (hwnd == nullptr) {
        return;
    }
    removeHostEntry(hwnd);
#else
    (void)nativeWindowHandle;
#endif
}

void Win32Accessibility::syncTree(
    void* nativeWindowHandle,
    Context& context,
    std::span<const AccessibleNode> nodes,
    float effectiveScale) {
#if defined(_WIN32)
    HWND hwnd = static_cast<HWND>(nativeWindowHandle);
    if (hwnd == nullptr) {
        return;
    }
    std::shared_ptr<Win32A11yHostState> host = findOrCreateHost(hwnd, &context, false);
    if (host == nullptr) {
        return;
    }

    uint64_t newFocusedId = 0;
    bool focusChanged = false;
    bool structureChanged = false;
    {
        std::lock_guard<std::mutex> lock(host->mutex);
        host->context = &context;
        host->scale = std::max(0.5f, effectiveScale);
        host->nodes.assign(nodes.begin(), nodes.end());
        host->parentAccessIdx.assign(host->nodes.size(), -1);
        host->rootChildIndices.clear();

        for (size_t i = 0; i < host->nodes.size(); i++) {
            for (size_t childIdx : host->nodes[i].childIndices) {
                if (childIdx < host->parentAccessIdx.size()) {
                    host->parentAccessIdx[childIdx] = static_cast<int32_t>(i);
                }
            }
        }
        for (size_t i = 0; i < host->nodes.size(); i++) {
            if (host->parentAccessIdx[i] < 0) {
                host->rootChildIndices.push_back(i);
            }
            if (host->nodes[i].focused) {
                newFocusedId = host->nodes[i].id;
            }
        }

        uint64_t sig = 14695981039346656037ULL;
        for (const AccessibleNode& n : host->nodes) {
            sig ^= n.id;
            sig *= 1099511628211ULL;
        }
        structureChanged = sig != host->lastStructureSignature;
        host->lastStructureSignature = sig;

        focusChanged = newFocusedId != 0 && newFocusedId != host->lastFocusedId;
        host->lastFocusedId = newFocusedId;
    }

    uiaApi().ensureLoaded();
    if (uiaApi().clientsAreListening != nullptr && uiaApi().clientsAreListening()) {
        if (focusChanged && uiaApi().raiseAutomationEvent != nullptr) {
            IRawElementProviderSimple* focusedProv = new HoloUiaProvider(host, false, newFocusedId);
            uiaApi().raiseAutomationEvent(focusedProv, UIA_AutomationFocusChangedEventId);
            focusedProv->Release();
        }
        if (structureChanged && uiaApi().raiseStructureChangedEvent != nullptr) {
            IRawElementProviderSimple* rootProv = new HoloUiaProvider(host, true, 0);
            uiaApi().raiseStructureChangedEvent(
                rootProv,
                StructureChangeType_ChildrenBulkAdded,
                nullptr,
                0);
            rootProv->Release();
        }
    }
#else
    (void)nativeWindowHandle;
    (void)context;
    (void)nodes;
    (void)effectiveScale;
#endif
}

bool Win32Accessibility::handleGetObject(
    void* nativeWindowHandle,
    uint64_t wParam,
    int64_t lParam,
    Context& context,
    int64_t& outResult) {
#if defined(_WIN32)
    HWND hwnd = static_cast<HWND>(nativeWindowHandle);
    if (hwnd == nullptr || static_cast<long>(lParam) != UiaRootObjectId) {
        return false;
    }
    uiaApi().ensureLoaded();
    if (uiaApi().returnRawElementProvider == nullptr) {
        return false;
    }
    context.setAccessibilityEnabled(true);
    std::shared_ptr<Win32A11yHostState> host = findOrCreateHost(hwnd, &context, true);
    IRawElementProviderSimple* root = new HoloUiaProvider(host, true, 0);
    const LRESULT lr = uiaApi().returnRawElementProvider(
        hwnd,
        static_cast<WPARAM>(wParam),
        static_cast<LPARAM>(lParam),
        root);
    root->Release();
    outResult = static_cast<int64_t>(lr);
    return true;
#else
    (void)nativeWindowHandle;
    (void)wParam;
    (void)lParam;
    (void)context;
    (void)outResult;
    return false;
#endif
}
}
