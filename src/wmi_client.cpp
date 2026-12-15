#include "wmi_client.h"

#include <atomic>
#include <cwchar>

namespace {

template <typename T>
struct ComPtr {
    T* ptr = nullptr;
    ComPtr() = default;
    ~ComPtr() { Reset(); }
    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;
    void Reset() {
        if (ptr) {
            ptr->Release();
            ptr = nullptr;
        }
    }
    T** Put() {
        Reset();
        return &ptr;
    }
    T* Detach() {
        T* p = ptr;
        ptr = nullptr;
        return p;
    }
    T* operator->() const { return ptr; }
    explicit operator bool() const { return ptr != nullptr; }
};

struct ScopedBstr {
    BSTR val = nullptr;
    explicit ScopedBstr(const wchar_t* s) : val(s ? SysAllocString(s) : nullptr) {}
    ~ScopedBstr() {
        if (val) SysFreeString(val);
    }
    ScopedBstr(const ScopedBstr&) = delete;
    ScopedBstr& operator=(const ScopedBstr&) = delete;
    operator BSTR() const { return val; }
};

struct ScopedVariant {
    VARIANT v{};
    ScopedVariant() { VariantInit(&v); }
    ~ScopedVariant() { VariantClear(&v); }
    ScopedVariant(const ScopedVariant&) = delete;
    ScopedVariant& operator=(const ScopedVariant&) = delete;
};

bool VariantToInt32(const VARIANT& v, int32_t& out) {
    switch (v.vt) {
        case VT_I4:   out = v.lVal; return true;
        case VT_UI4:  out = static_cast<int32_t>(v.ulVal); return true;
        case VT_I2:   out = v.iVal; return true;
        case VT_UI2:  out = v.uiVal; return true;
        case VT_I1:   out = v.cVal; return true;
        case VT_UI1:  out = v.bVal; return true;
        case VT_BOOL: out = (v.boolVal == VARIANT_TRUE) ? 1 : 0; return true;
        case VT_INT:  out = v.intVal; return true;
        case VT_UINT: out = static_cast<int32_t>(v.uintVal); return true;
        default:      return false;
    }
}

bool PutWmiParam(IWbemClassObject* inst, const WmiParam& p) {
    if (!inst || !p.name) return false;
    ScopedVariant var;
    if (p.kind == WmiParam::Kind::String) {
        var.v.vt = VT_BSTR;
        var.v.bstrVal = SysAllocString(p.str ? p.str : L"");
        return SUCCEEDED(inst->Put(p.name, 0, &var.v, 0));
    }

    if (p.kind == WmiParam::Kind::Int32) {
        var.v.vt = VT_I4;
        var.v.lVal = p.i32;
        HRESULT hr = inst->Put(p.name, 0, &var.v, 0);
        if (SUCCEEDED(hr)) return true;
        var.v.vt = VT_UI4;
        var.v.ulVal = static_cast<ULONG>(p.i32);
        return SUCCEEDED(inst->Put(p.name, 0, &var.v, 0));
    }

    // Uint32: WMI automation prefers VT_I4 for uint32 unless rejected, so try VT_I4 then VT_UI4.
    var.v.vt = VT_I4;
    var.v.lVal = static_cast<LONG>(p.u32);
    HRESULT hr = inst->Put(p.name, 0, &var.v, 0);
    if (SUCCEEDED(hr)) return true;
    var.v.vt = VT_UI4;
    var.v.ulVal = p.u32;
    return SUCCEEDED(inst->Put(p.name, 0, &var.v, 0));
}

} // namespace

class WmiEventSink final : public IWbemObjectSink {
public:
    WmiEventSink(const wchar_t* propName, HWND hwnd, UINT msgId)
        : hwnd_(hwnd), msgId_(msgId) {
        wcsncpy_s(propName_, propName ? propName : L"", 63);
    }

    void DetachTarget() {
        active_.store(false, std::memory_order_release);
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return static_cast<ULONG>(refCount_.fetch_add(1, std::memory_order_relaxed) + 1);
    }

    ULONG STDMETHODCALLTYPE Release() override {
        LONG c = refCount_.fetch_sub(1, std::memory_order_acq_rel) - 1;
        if (c == 0) {
            delete this;
            return 0;
        }
        return static_cast<ULONG>(c);
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_IWbemObjectSink) {
            *ppv = static_cast<IWbemObjectSink*>(this);
            AddRef();
            return WBEM_S_NO_ERROR;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }

    HRESULT STDMETHODCALLTYPE Indicate(LONG lObjectCount, IWbemClassObject** apObjArray) override {
        if (!active_.load(std::memory_order_acquire) || !apObjArray) {
            return WBEM_S_NO_ERROR;
        }
        for (LONG i = 0; i < lObjectCount; ++i) {
            if (!apObjArray[i]) continue;
            ScopedVariant val;
            if (SUCCEEDED(apObjArray[i]->Get(propName_, 0, &val.v, nullptr, nullptr))) {
                int32_t intVal = 0;
                if (VariantToInt32(val.v, intVal) && hwnd_ && IsWindow(hwnd_)) {
                    PostMessageW(hwnd_, msgId_, static_cast<WPARAM>(intVal), 0);
                }
            }
        }
        return WBEM_S_NO_ERROR;
    }

    HRESULT STDMETHODCALLTYPE SetStatus(LONG, HRESULT, BSTR, IWbemClassObject*) override {
        return WBEM_S_NO_ERROR;
    }

private:
    ~WmiEventSink() = default;

    std::atomic<LONG> refCount_{1};
    std::atomic<bool> active_{true};
    wchar_t propName_[64] = {};
    HWND hwnd_ = nullptr;
    UINT msgId_ = 0;
};

WmiClient::~WmiClient() {
    Disconnect();
}

bool WmiClient::Connect() {
    if (services_) return true;

    ComPtr<IWbemLocator> locator;
    HRESULT hr = CoCreateInstance(
        CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER,
        IID_IWbemLocator, reinterpret_cast<void**>(locator.Put()));
    if (FAILED(hr) || !locator) return false;

    ScopedBstr ns(L"root\\WMI");
    ComPtr<IWbemServices> svc;
    hr = locator->ConnectServer(ns, nullptr, nullptr, nullptr, 0, nullptr, nullptr, svc.Put());
    if (FAILED(hr) || !svc) return false;

    hr = CoSetProxyBlanket(
        svc.ptr,
        RPC_C_AUTHN_WINNT,
        RPC_C_AUTHZ_NONE,
        nullptr,
        RPC_C_AUTHN_LEVEL_CALL,
        RPC_C_IMP_LEVEL_IMPERSONATE,
        nullptr,
        EOAC_NONE);
    if (FAILED(hr)) return false;

    services_ = svc.Detach();
    return true;
}

void WmiClient::Disconnect() {
    if (services_) {
        services_->Release();
        services_ = nullptr;
    }
}

bool WmiClient::Exists(const wchar_t* wqlQuery) {
    if (!Connect()) return false;

    ScopedBstr lang(L"WQL");
    ScopedBstr query(wqlQuery);
    ComPtr<IEnumWbemClassObject> enumObj;
    HRESULT hr = services_->ExecQuery(
        lang, query,
        WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY,
        nullptr, enumObj.Put());
    if (FAILED(hr) || !enumObj) return false;

    ComPtr<IWbemClassObject> inst;
    ULONG returned = 0;
    hr = enumObj->Next(3000, 1, inst.Put(), &returned);
    return SUCCEEDED(hr) && returned > 0 && inst;
}

bool WmiClient::ExecMethodCore(
    const wchar_t* className,
    const wchar_t* methodName,
    const WmiParam* params,
    size_t paramCount,
    IWbemClassObject** outResult) {
    if (!Connect() || !className || !methodName) return false;

    wchar_t wql[256] = {};
    swprintf_s(wql, 256, L"SELECT * FROM %ls", className);

    ScopedBstr lang(L"WQL");
    ScopedBstr query(wql);
    ComPtr<IEnumWbemClassObject> enumObj;
    HRESULT hr = services_->ExecQuery(
        lang, query,
        WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY,
        nullptr, enumObj.Put());
    if (FAILED(hr) || !enumObj) return false;

    ComPtr<IWbemClassObject> inst;
    ULONG returned = 0;
    hr = enumObj->Next(3000, 1, inst.Put(), &returned);
    if (FAILED(hr) || returned == 0 || !inst) return false;

    ScopedVariant relPath;
    if (FAILED(inst->Get(L"__RELPATH", 0, &relPath.v, nullptr, nullptr)) ||
        relPath.v.vt != VT_BSTR || !relPath.v.bstrVal) {
        return false;
    }

    ScopedBstr bClass(className);
    ComPtr<IWbemClassObject> clsObj;
    hr = services_->GetObject(bClass, 0, nullptr, clsObj.Put(), nullptr);
    if (FAILED(hr) || !clsObj) return false;

    ScopedBstr bMethod(methodName);
    ComPtr<IWbemClassObject> inSig;
    hr = clsObj->GetMethod(bMethod, 0, inSig.Put(), nullptr);
    if (FAILED(hr)) return false;

    ComPtr<IWbemClassObject> inInst;
    if (inSig && paramCount > 0) {
        hr = inSig->SpawnInstance(0, inInst.Put());
        if (FAILED(hr) || !inInst) return false;
        for (size_t i = 0; i < paramCount; ++i) {
            if (!PutWmiParam(inInst.ptr, params[i])) return false;
        }
    }

    ComPtr<IWbemClassObject> outObj;
    hr = services_->ExecMethod(relPath.v.bstrVal, bMethod, 0, nullptr, inInst.ptr, outObj.Put(), nullptr);
    if (FAILED(hr)) return false;

    if (outResult) {
        *outResult = outObj.Detach();
    }
    return true;
}

bool WmiClient::CallInt(
    const wchar_t* className,
    const wchar_t* methodName,
    const WmiParam* params,
    size_t paramCount,
    const wchar_t* outPropName,
    int32_t& outVal) {
    ComPtr<IWbemClassObject> outObj;
    if (!ExecMethodCore(className, methodName, params, paramCount, outObj.Put()) || !outObj) {
        return false;
    }
    ScopedVariant val;
    if (FAILED(outObj->Get(outPropName, 0, &val.v, nullptr, nullptr))) {
        return false;
    }
    return VariantToInt32(val.v, outVal);
}

bool WmiClient::CallVoid(
    const wchar_t* className,
    const wchar_t* methodName,
    const WmiParam* params,
    size_t paramCount) {
    return ExecMethodCore(className, methodName, params, paramCount, nullptr);
}

bool WmiClient::CallString(
    const wchar_t* className,
    const wchar_t* methodName,
    const WmiParam* params,
    size_t paramCount,
    const wchar_t* outPropName,
    wchar_t* outBuf,
    size_t outCap) {
    if (!outBuf || outCap == 0) return false;
    outBuf[0] = L'\0';

    ComPtr<IWbemClassObject> outObj;
    if (!ExecMethodCore(className, methodName, params, paramCount, outObj.Put()) || !outObj) {
        return false;
    }
    ScopedVariant val;
    if (FAILED(outObj->Get(outPropName, 0, &val.v, nullptr, nullptr))) {
        return false;
    }
    if (val.v.vt != VT_BSTR || !val.v.bstrVal) return false;
    wcsncpy_s(outBuf, outCap, val.v.bstrVal, outCap - 1);
    return true;
}

size_t WmiClient::ReadCapabilities00(WmiCapabilityEntry* outEntries, size_t maxEntries) {
    if (!Connect() || !outEntries || maxEntries == 0) return 0;

    ScopedBstr lang(L"WQL");
    ScopedBstr query(L"SELECT IDs, Capability FROM LENOVO_CAPABILITY_DATA_00");
    ComPtr<IEnumWbemClassObject> enumObj;
    HRESULT hr = services_->ExecQuery(
        lang, query,
        WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY,
        nullptr, enumObj.Put());
    if (FAILED(hr) || !enumObj) return 0;

    size_t count = 0;
    while (count < maxEntries) {
        ComPtr<IWbemClassObject> inst;
        ULONG returned = 0;
        hr = enumObj->Next(2000, 1, inst.Put(), &returned);
        if (FAILED(hr) || returned == 0 || !inst) break;

        ScopedVariant idVar;
        ScopedVariant capVar;
        int32_t idVal = 0;
        int32_t capVal = 0;
        if (SUCCEEDED(inst->Get(L"IDs", 0, &idVar.v, nullptr, nullptr)) &&
            VariantToInt32(idVar.v, idVal)) {
            if (SUCCEEDED(inst->Get(L"Capability", 0, &capVar.v, nullptr, nullptr))) {
                VariantToInt32(capVar.v, capVal);
            }
            outEntries[count].id = static_cast<uint32_t>(idVal);
            outEntries[count].capability = capVal;
            ++count;
        }
    }
    return count;
}

bool WmiClient::ExistsCapability01(uint32_t targetId) {
    if (!Connect()) return false;

    wchar_t wql[160] = {};
    swprintf_s(wql, 160, L"SELECT IDs FROM LENOVO_CAPABILITY_DATA_01 WHERE IDs = %u", targetId);
    return Exists(wql);
}

bool WmiClient::ReadBiosSetting(const wchar_t* settingName, wchar_t* outValue, size_t outCap) {
    if (!Connect() || !settingName || !outValue || outCap == 0) return false;
    outValue[0] = L'\0';

    ScopedBstr lang(L"WQL");
    ScopedBstr query(L"SELECT CurrentSetting FROM Lenovo_BiosSetting");
    ComPtr<IEnumWbemClassObject> enumObj;
    HRESULT hr = services_->ExecQuery(
        lang, query,
        WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY,
        nullptr, enumObj.Put());
    if (FAILED(hr) || !enumObj) return false;

    size_t nameLen = wcslen(settingName);
    while (true) {
        ComPtr<IWbemClassObject> inst;
        ULONG returned = 0;
        hr = enumObj->Next(2000, 1, inst.Put(), &returned);
        if (FAILED(hr) || returned == 0 || !inst) break;

        ScopedVariant cur;
        if (SUCCEEDED(inst->Get(L"CurrentSetting", 0, &cur.v, nullptr, nullptr)) &&
            cur.v.vt == VT_BSTR && cur.v.bstrVal) {
            const wchar_t* s = cur.v.bstrVal;
            if (_wcsnicmp(s, settingName, nameLen) == 0 && s[nameLen] == L',') {
                const wchar_t* valStart = s + nameLen + 1;
                const wchar_t* comma = wcschr(valStart, L',');
                size_t len = comma ? static_cast<size_t>(comma - valStart) : wcslen(valStart);
                if (len >= outCap) len = outCap - 1;
                wcsncpy_s(outValue, outCap, valStart, len);
                return true;
            }
        }
    }
    return false;
}

WmiEventSink* WmiClient::SubscribeIntEvent(
    const wchar_t* wqlQuery,
    const wchar_t* propName,
    HWND targetHwnd,
    UINT msgId) {
    if (!Connect() || !wqlQuery || !propName || !targetHwnd) return nullptr;

    auto* sink = new WmiEventSink(propName, targetHwnd, msgId);
    ScopedBstr lang(L"WQL");
    ScopedBstr query(wqlQuery);

    HRESULT hr = services_->ExecNotificationQueryAsync(
        lang, query, WBEM_FLAG_SEND_STATUS, nullptr, sink);
    if (FAILED(hr)) {
        sink->Release();
        return nullptr;
    }
    return sink;
}

void WmiClient::Unsubscribe(WmiEventSink* sink) {
    if (!sink) return;
    sink->DetachTarget();
    if (services_) {
        services_->CancelAsyncCall(sink);
    }
    sink->Release();
}
