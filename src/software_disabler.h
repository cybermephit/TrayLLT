#pragma once

#include <windows.h>
#include <cstdint>
#include <cstddef>

enum class SoftwareTarget : uint8_t {
    Vantage = 0,
    FnKeys,
    LegionZone,
    LegionSpace,
    Count
};

enum class SoftwareStatus : uint8_t {
    NotFound = 0,
    Disabled,
    Enabled,
    RebootRequired
};

struct SoftwareItemState {
    SoftwareTarget target = SoftwareTarget::Vantage;
    const wchar_t* displayName = L"";
    SoftwareStatus status = SoftwareStatus::NotFound;
};

struct SoftwareDisablerReport {
    SoftwareItemState items[static_cast<size_t>(SoftwareTarget::Count)]{};

    bool HasAnyActiveConflict() const;
    bool HasAnyDetected() const;
    bool NeedsReboot() const;
    SoftwareStatus StatusOf(SoftwareTarget target) const;
};

struct SoftwareActionResult {
    bool ok = false;
    bool rebootRequired = false;
    SoftwareStatus newStatus = SoftwareStatus::NotFound;
    wchar_t message[256] = {};
};

const wchar_t* SoftwareTargetDisplayName(SoftwareTarget target);
SoftwareDisablerReport ProbeLenovoSoftware();
SoftwareActionResult SetLenovoSoftwareEnabled(SoftwareTarget target, bool enable);
