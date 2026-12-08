#pragma once

#include "common/raster.h"

#include <windows.h>

// Overlay esterno: finestra WS_EX_LAYERED + WS_EX_TRANSPARENT + WS_EX_TOPMOST,
// ridimensionata esattamente al mirino e disegnata con UpdateLayeredWindow.
// Non intercetta mouse/tastiera e non ruba il focus.
class ExternalOverlay {
public:
    bool Update(HWND owner, const mirino::Bitmap& bitmap, int x, int y);
    void Hide();
    void ReassertTopmost();
    bool Visible() const;

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
    bool EnsureWindow(HWND owner);

    HWND m_hwnd = nullptr;
    int m_x = 0;
    int m_y = 0;
    int m_width = 0;
    int m_height = 0;
};
