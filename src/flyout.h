#pragma once

#include "config.h"
#include "features.h"
#include "lucide_icons.h"
#include "smart_fn_lock.h"

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <cstdint>

enum class FlyoutRowId : int {
    Microphone = 0,
    TouchpadLock,
    FnLock,
    WinKeyLock,
    PowerMode,
    BatteryMode,
    NightCharge,
    AlwaysOnUsb,
    InstantBoot,
    FlipToStart,
    GpuWorkingMode,
    SmartFnLock,
};

struct FlyoutCallbacks {
    void* user = nullptr;
    void (*onToggle)(void* user, FlyoutRowId id) = nullptr;
    void (*onSelectOption)(void* user, FlyoutRowId id, int optionIndex) = nullptr;
    void (*onOpenSettingsMenu)(void* user, POINT screenPt) = nullptr;
};

class FlyoutWindow {
public:
    FlyoutWindow() = default;
    ~FlyoutWindow();

    FlyoutWindow(const FlyoutWindow&) = delete;
    FlyoutWindow& operator=(const FlyoutWindow&) = delete;

    bool Init(HINSTANCE hInst, const FlyoutCallbacks& cb);
    void Shutdown();

    void SetHardwareContext(const MachineSummary& machine, const FeatureCapabilities& caps);
    void UpdateState(const FeatureSnapshot& snap, const AppConfig& cfg, bool smartFnOverridden, bool driverOk);

    void ShowAtTray(POINT anchorScreenPt, bool bypassDebounce = false);
    void Hide();
    bool IsVisible() const;

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    struct BentoTile {
        FlyoutRowId id{};
        const wchar_t* shortLabel = L"";
        bool isSelector = false;
        bool isQuickRow = false;
        D2D1_RECT_F rect{};
    };

    struct DropdownMenuLayout {
        bool open = false;
        int tileIndex = -1;
        D2D1_RECT_F boxRect{};
        int itemCount = 0;
        int hoverItem = -1;
        int selectedItem = -1;
        const wchar_t* labels[6] = {};
        int optionValues[6] = {};
    };

    void RebuildLayout();
    void PositionNearTray(POINT anchorScreenPt);

    bool EnsureD2D();
    void ReleaseD2D();
    void Render();

    D2D1_RECT_F SettingsBtnRectDip() const;
    int HitTestTileDip(float xDip, float yDip) const;
    int HitTestDropdownItemDip(float xDip, float yDip) const;
    void PopulateDropdownForTile(int tileIndex);

    void TileDisplayInfo(const BentoTile& t, LucideIcon& outIcon, bool& outActive, const wchar_t*& outValue) const;

    void OnMouseMovePx(int xPx, int yPx);
    void OnLButtonUpPx(int xPx, int yPx);

    HINSTANCE hInst_ = nullptr;
    HWND hwnd_ = nullptr;
    FlyoutCallbacks cb_{};

    ID2D1Factory* d2dFactory_ = nullptr;
    ID2D1HwndRenderTarget* rt_ = nullptr;
    IDWriteFactory* dwFactory_ = nullptr;
    IDWriteTextFormat* titleFmt_ = nullptr;
    IDWriteTextFormat* subFmt_ = nullptr;
    IDWriteTextFormat* labelFmt_ = nullptr;
    IDWriteTextFormat* valueFmt_ = nullptr;
    IDWriteTextFormat* quickFmt_ = nullptr;
    LucideIconRenderer icons_;

    MachineSummary machine_{};
    FeatureCapabilities caps_{};
    FeatureSnapshot snap_{};
    AppConfig cfg_{};
    bool smartFnOverridden_ = false;
    bool driverOk_ = false;

    BentoTile tiles_[14] = {};
    int tileCount_ = 0;
    float contentHeightDip_ = 120.0f;

    int hoverTile_ = -1;
    bool hoverSettings_ = false;
    bool trackingMouse_ = false;
    ULONGLONG lastDeactivateTick_ = 0;
    DropdownMenuLayout dropdown_{};
};
