#pragma once

#include <windows.h>
#include <wbemidl.h>
#include <cstdint>

struct WmiParam {
    enum class Kind { Int32, Uint32, String };
    const wchar_t* name = nullptr;
    Kind kind = Kind::Int32;
    int32_t i32 = 0;
    uint32_t u32 = 0;
    const wchar_t* str = nullptr;

    static WmiParam FromInt(const wchar_t* n, int32_t v) {
        WmiParam p;
        p.name = n;
        p.kind = Kind::Int32;
        p.i32 = v;
        return p;
    }
    static WmiParam FromUint(const wchar_t* n, uint32_t v) {
        WmiParam p;
        p.name = n;
        p.kind = Kind::Uint32;
        p.u32 = v;
        return p;
    }
    static WmiParam FromStr(const wchar_t* n, const wchar_t* s) {
        WmiParam p;
        p.name = n;
        p.kind = Kind::String;
        p.str = s;
        return p;
    }
};

struct WmiCapabilityEntry {
    uint32_t id = 0;
    int32_t capability = 0;
};

class WmiEventSink;

class WmiClient {
public:
    WmiClient() = default;
    ~WmiClient();

    WmiClient(const WmiClient&) = delete;
    WmiClient& operator=(const WmiClient&) = delete;

    bool Connect();
    void Disconnect();
    bool IsConnected() const { return services_ != nullptr; }

    bool Exists(const wchar_t* wqlQuery);

    bool CallInt(
        const wchar_t* className,
        const wchar_t* methodName,
        const WmiParam* params,
        size_t paramCount,
        const wchar_t* outPropName,
        int32_t& outVal);

    bool CallVoid(
        const wchar_t* className,
        const wchar_t* methodName,
        const WmiParam* params,
        size_t paramCount);

    bool CallString(
        const wchar_t* className,
        const wchar_t* methodName,
        const WmiParam* params,
        size_t paramCount,
        const wchar_t* outPropName,
        wchar_t* outBuf,
        size_t outCap);

    size_t ReadCapabilities00(WmiCapabilityEntry* outEntries, size_t maxEntries);
    bool ExistsCapability01(uint32_t targetId);

    bool ReadBiosSetting(const wchar_t* settingName, wchar_t* outValue, size_t outCap);

    WmiEventSink* SubscribeIntEvent(
        const wchar_t* wqlQuery,
        const wchar_t* propName,
        HWND targetHwnd,
        UINT msgId);

    void Unsubscribe(WmiEventSink* sink);

private:
    bool ExecMethodCore(
        const wchar_t* className,
        const wchar_t* methodName,
        const WmiParam* params,
        size_t paramCount,
        IWbemClassObject** outResult);

    IWbemServices* services_ = nullptr;
};
