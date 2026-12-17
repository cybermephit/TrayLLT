#pragma once

#include "lucide_icons.h"

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <cstdint>

class AboutWindow {
public:
    AboutWindow() = default;
    ~AboutWindow();

    AboutWindow(const AboutWindow&) = delete;
    AboutWindow& operator=(const AboutWindow&) = delete;

    bool Init(HINSTANCE hInst);
    void Shutdown();

    void Show(HWND ownerHwnd = nullptr);
    void Hide();
    bool IsVisible() const;

private:
    struct LinkHit {
        int id = -1;
        D2D1_RECT_F rect{};
    };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    bool EnsureD2D();
    void ReleaseD2D();
    void EnsureAvatarBitmap();
    void StartAvatarSyncIfNeeded();
    void RebuildHits();
    void Render();

    int HitTestDip(float dx, float dy) const;

    HINSTANCE hInst_ = nullptr;
    HWND hwnd_ = nullptr;

    ID2D1Factory* d2dFactory_ = nullptr;
    ID2D1HwndRenderTarget* rt_ = nullptr;
    IDWriteFactory* dwFactory_ = nullptr;
    IDWriteTextFormat* titleFmt_ = nullptr;
    IDWriteTextFormat* subFmt_ = nullptr;
    IDWriteTextFormat* labelRightFmt_ = nullptr;
    IDWriteTextFormat* valueFmt_ = nullptr;
    IDWriteTextFormat* monoFallbackFmt_ = nullptr;
    ID2D1Bitmap* avatarBmp_ = nullptr;
    LucideIconRenderer icons_;

    bool avatarSyncStarted_ = false;
    bool avatarDirty_ = true;

    LinkHit hits_[4]{};
    int hitCount_ = 0;
    int hoverId_ = -1;
    bool trackingMouse_ = false;
};
