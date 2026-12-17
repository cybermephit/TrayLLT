#pragma once

#include "config.h"

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <dwmapi.h>
#include <algorithm>
#include <cstdint>

template <typename T>
inline void UiSafeRelease(T*& p) {
    if (p) {
        p->Release();
        p = nullptr;
    }
}

inline void UiApplyDwmDarkWindow(HWND hwnd) {
    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &dark, sizeof(dark));
    DWORD cornerPref = 2 /*DWMWCP_ROUND*/;
    DwmSetWindowAttribute(hwnd, 33 /*DWMWA_WINDOW_CORNER_PREFERENCE*/, &cornerPref, sizeof(cornerPref));
    COLORREF border = RGB(38, 38, 43);
    DwmSetWindowAttribute(hwnd, 34 /*DWMWA_BORDER_COLOR*/, &border, sizeof(border));
    COLORREF caption = RGB(11, 11, 12);
    DwmSetWindowAttribute(hwnd, 35 /*DWMWA_CAPTION_COLOR*/, &caption, sizeof(caption));
}

inline bool UiPointInRectF(float x, float y, const D2D1_RECT_F& r) {
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}

inline bool UiMakeTextFormat(IDWriteFactory* dw, float sizeDip, DWRITE_FONT_WEIGHT weight,
                             DWRITE_TEXT_ALIGNMENT align, IDWriteTextFormat*& outFmt,
                             DWRITE_PARAGRAPH_ALIGNMENT paraAlign = DWRITE_PARAGRAPH_ALIGNMENT_CENTER) {
    if (outFmt) return true;
    if (!dw) return false;
    if (FAILED(dw->CreateTextFormat(L"Segoe UI", nullptr, weight,
                                    DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                    sizeDip, L"en-us", &outFmt)) || !outFmt) {
        return false;
    }
    outFmt->SetParagraphAlignment(paraAlign);
    outFmt->SetTextAlignment(align);
    outFmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    return true;
}

inline void UiCenterWindowForClientDip(HWND hwnd, float clientDipW, float clientDipH, HWND ownerHwnd) {
    HMONITOR hMon = nullptr;
    if (ownerHwnd && IsWindow(ownerHwnd)) {
        hMon = MonitorFromWindow(ownerHwnd, MONITOR_DEFAULTTONEAREST);
    } else {
        POINT pt{};
        GetCursorPos(&pt);
        hMon = MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY);
    }

    UINT dpi = GetDpiForWindow(hwnd);
    if (dpi == 0) dpi = 96;
    const float scale = static_cast<float>(dpi) / 96.0f;

    RECT rcDesired{
        0, 0,
        static_cast<LONG>(clientDipW * scale + 0.5f),
        static_cast<LONG>(clientDipH * scale + 0.5f)
    };
    DWORD style = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_STYLE));
    DWORD exStyle = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_EXSTYLE));
    AdjustWindowRectExForDpi(&rcDesired, style, FALSE, exStyle, dpi);

    int winW = static_cast<int>(rcDesired.right - rcDesired.left);
    int winH = static_cast<int>(rcDesired.bottom - rcDesired.top);

    RECT work = GetSafeMonitorWorkArea(hMon, scale);
    int x = work.left + ((work.right - work.left) - winW) / 2;
    int y = work.top + ((work.bottom - work.top) - winH) / 2;
    if (x < work.left) x = work.left;
    if (y < work.top) y = work.top;

    SetWindowPos(hwnd, nullptr, x, y, winW, winH, SWP_NOZORDER | SWP_NOACTIVATE);
}

inline void UiHandleDpiChanged(HWND hwnd, ID2D1HwndRenderTarget* rt, WPARAM wParam, LPARAM lParam) {
    const RECT* suggested = reinterpret_cast<const RECT*>(lParam);
    SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                 suggested->right - suggested->left, suggested->bottom - suggested->top,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    if (rt) {
        UINT dpi = HIWORD(wParam);
        if (dpi == 0) dpi = 96;
        rt->SetDpi(static_cast<float>(dpi), static_cast<float>(dpi));
        RECT rc{};
        GetClientRect(hwnd, &rc);
        rt->Resize(D2D1::SizeU(
            static_cast<UINT32>((std::max)(1L, rc.right - rc.left)),
            static_cast<UINT32>((std::max)(1L, rc.bottom - rc.top))));
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

inline void UiDrawBottomRadialGlow(ID2D1Factory* factory, ID2D1RenderTarget* rt,
                                   const D2D1_RECT_F& rect, UINT32 rgb, float centerAlpha) {
    if (!factory || !rt) return;
    D2D1_GRADIENT_STOP stops[3] = {
        { 0.0f,  D2D1::ColorF(rgb, centerAlpha) },
        { 0.6f,  D2D1::ColorF(rgb, centerAlpha * 0.25f) },
        { 1.0f,  D2D1::ColorF(rgb, 0.0f) }
    };
    ID2D1GradientStopCollection* stopCol = nullptr;
    if (SUCCEEDED(rt->CreateGradientStopCollection(stops, 3, &stopCol)) && stopCol) {
        const float w = rect.right - rect.left;
        const float h = rect.bottom - rect.top;
        ID2D1RadialGradientBrush* glowBrush = nullptr;
        D2D1_POINT_2F center = D2D1::Point2F(rect.left + w * 0.5f, rect.bottom);
        if (SUCCEEDED(rt->CreateRadialGradientBrush(
                D2D1::RadialGradientBrushProperties(center, D2D1::Point2F(0, 0), w * 0.55f, (std::min)(140.0f, h * 0.42f)),
                stopCol, &glowBrush)) && glowBrush) {
            rt->FillRectangle(rect, glowBrush);
            glowBrush->Release();
        }
        stopCol->Release();
    }

    // Subtle 1px bottom highlight line matching _REF ONBOARDING bottom glow lip
    ID2D1SolidColorBrush* lipBrush = nullptr;
    if (SUCCEEDED(rt->CreateSolidColorBrush(D2D1::ColorF(rgb, centerAlpha * 1.15f), &lipBrush)) && lipBrush) {
        rt->DrawLine(D2D1::Point2F(rect.left, rect.bottom - 0.5f),
                     D2D1::Point2F(rect.right, rect.bottom - 0.5f), lipBrush, 1.0f);
        lipBrush->Release();
    }
}
