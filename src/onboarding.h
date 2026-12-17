#pragma once

#include "config.h"
#include "energy_driver.h"
#include "lucide_icons.h"
#include "software_disabler.h"

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <cstdint>

enum class OnboardingStep : int {
    Start = 0,
    System = 1,
    Apps = 2,
    Preferences = 3,
    Done = 4,
};

struct OnboardingCallbacks {
    void* user = nullptr;
    bool (*isDriverConnected)(void* user) = nullptr;
    bool (*recheckDriver)(void* user) = nullptr;
    bool (*isWmiConnected)(void* user) = nullptr;
    bool (*isStartupEnabled)(void* user) = nullptr;
    bool (*setStartupEnabled)(void* user, bool enable) = nullptr;
    void (*onSmartFnToggled)(void* user, bool enabled) = nullptr;
    void (*onOsdToggled)(void* user, bool enabled) = nullptr;
    void (*onOsdPositionChanged)(void* user, OsdPosition pos) = nullptr;
    void (*onPreviewOsd)(void* user) = nullptr;
    void (*onSoftwareChanged)(void* user) = nullptr;
    void (*onCompleted)(void* user, bool openQuickPanel) = nullptr;
    void (*onOpenAbout)(void* user, HWND ownerHwnd) = nullptr;
};

class OnboardingWindow {
public:
    OnboardingWindow() = default;
    ~OnboardingWindow();

    OnboardingWindow(const OnboardingWindow&) = delete;
    OnboardingWindow& operator=(const OnboardingWindow&) = delete;

    bool Init(HINSTANCE hInst, const OnboardingCallbacks& cb);
    void Shutdown();

    void Show(const MachineSummary& machine, const AppConfig& cfg,
              const SoftwareDisablerReport& report, OnboardingStep initialStep = OnboardingStep::Start);
    void Hide();
    bool IsVisible() const;
    HWND Hwnd() const { return hwnd_; }

    void SyncConfig(const AppConfig& cfg);

private:
    struct HitItem {
        int id = -1;
        D2D1_RECT_F rect{};
    };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    bool EnsureD2D();
    void ReleaseD2D();
    void RefreshSystemStrings();
    void RebuildHits();
    void Render();

    void OnMouseMovePx(int px, int py);
    void OnLButtonUpPx(int px, int py);
    int HitTestDip(float dx, float dy) const;

    void StartSoftwareWorker(bool allActive, SoftwareTarget target, bool enable);
    void FinishWizard(bool openQuickPanel);

    HINSTANCE hInst_ = nullptr;
    HWND hwnd_ = nullptr;
    OnboardingCallbacks cb_{};

    ID2D1Factory* d2dFactory_ = nullptr;
    ID2D1HwndRenderTarget* rt_ = nullptr;
    IDWriteFactory* dwFactory_ = nullptr;
    IDWriteTextFormat* heroTitleFmt_ = nullptr;
    IDWriteTextFormat* modelTitleFmt_ = nullptr;
    IDWriteTextFormat* headingFmt_ = nullptr;
    IDWriteTextFormat* bodyFmt_ = nullptr;
    IDWriteTextFormat* bodyCenterFmt_ = nullptr;
    IDWriteTextFormat* labelRightFmt_ = nullptr;
    IDWriteTextFormat* smallFmt_ = nullptr;
    IDWriteTextFormat* smallCenterFmt_ = nullptr;
    IDWriteTextFormat* btnFmt_ = nullptr;
    ID2D1Bitmap* appIconBmp_ = nullptr;
    LucideIconRenderer icons_;

    OnboardingStep step_ = OnboardingStep::Start;
    MachineSummary machine_{};
    AppConfig cfg_{};
    SoftwareDisablerReport report_{};

    wchar_t modelDisplay_[128] = {};
    wchar_t subDisplay_[128] = {};
    wchar_t biosVersion_[64] = {};
    wchar_t windowsLabel_[64] = {};
    bool startupEnabled_ = false;
    bool driverOk_ = false;
    bool wmiOk_ = false;

    bool workerBusy_ = false;
    bool workingAll_ = false;
    int busyTarget_ = -1;
    wchar_t statusNote_[128] = {};

    HitItem hits_[32]{};
    int hitCount_ = 0;
    int hoverId_ = -1;
    bool trackingMouse_ = false;
};
