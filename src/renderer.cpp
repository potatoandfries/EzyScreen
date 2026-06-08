// EzyScreen - Renderer
// Handles drawing images with letterboxing and smooth fade transitions

#define NOMINMAX
#include "renderer.h"
#include <algorithm>

bool Renderer::initialize(HWND hwnd)
{
    // Get window DC
    HDC hdcScreen = GetDC(hwnd);
    if (!hdcScreen)
        return false;

    // Get screen dimensions
    m_width = GetDeviceCaps(hdcScreen, HORZRES);
    m_height = GetDeviceCaps(hdcScreen, VERTRES);

    // Create back buffer DC (compatible with screen)
    m_hdc = CreateCompatibleDC(hdcScreen);
    if (!m_hdc) {
        ReleaseDC(hwnd, hdcScreen);
        return false;
    }

    // Create back buffer bitmap
    m_backBitmap = CreateCompatibleBitmap(hdcScreen, m_width, m_height);
    if (!m_backBitmap) {
        DeleteDC(m_hdc);
        m_hdc = nullptr;
        ReleaseDC(hwnd, hdcScreen);
        return false;
    }

    // Select back buffer bitmap into the memory DC
    SelectObject(m_hdc, m_backBitmap);

    ReleaseDC(hwnd, hdcScreen);
    return true;
}

void Renderer::draw(HBITMAP bitmap, float alpha)
{
    if (!m_hdc || !bitmap)
        return;

    // Clear back buffer to black
    RECT rect = { 0, 0, m_width, m_height };
    HBRUSH hBrush = CreateSolidBrush(RGB(0, 0, 0));
    FillRect(m_hdc, &rect, hBrush);
    DeleteObject(hBrush);

    // Draw the image with alpha
    drawImage(bitmap, alpha);
}

void Renderer::drawTransition(HBITMAP from, HBITMAP to, float progress)
{
    if (!m_hdc)
        return;

    // Clear back buffer to black
    RECT rect = { 0, 0, m_width, m_height };
    HBRUSH hBrush = CreateSolidBrush(RGB(0, 0, 0));
    FillRect(m_hdc, &rect, hBrush);
    DeleteObject(hBrush);

    // Draw "from" image fading out (alpha = 1.0 - progress)
    if (from)
        drawImage(from, 1.0f - progress);

    // Draw "to" image fading in (alpha = progress)
    if (to)
        drawImage(to, progress);
}

void Renderer::present(HWND hwnd)
{
    if (!m_hdc)
        return;

    HDC hdcScreen = GetDC(hwnd);
    if (!hdcScreen)
        return;

    // Blit the back buffer to the screen
    BitBlt(hdcScreen, 0, 0, m_width, m_height, m_hdc, 0, 0, SRCCOPY);

    ReleaseDC(hwnd, hdcScreen);
}

void Renderer::cleanup()
{
    if (m_backBitmap) {
        DeleteObject(m_backBitmap);
        m_backBitmap = nullptr;
    }
    if (m_hdc) {
        DeleteDC(m_hdc);
        m_hdc = nullptr;
    }
}

void Renderer::drawImage(HBITMAP bitmap, float alpha)
{
    // Get bitmap dimensions
    BITMAP bm = {};
    GetObject(bitmap, sizeof(BITMAP), &bm);

    int imgW = bm.bmWidth;
    int imgH = bm.bmHeight;

    if (imgW == 0 || imgH == 0)
        return;

    // Calculate letterboxed position (maintain aspect ratio)
    double scale = (std::min)((double)m_width / imgW, (double)m_height / imgH);
    int drawW = (int)(imgW * scale);
    int drawH = (int)(imgH * scale);
    int drawX = (m_width - drawW) / 2;
    int drawY = (m_height - drawH) / 2;

    // Create a memory DC and select the bitmap
    HDC hdcMem = CreateCompatibleDC(m_hdc);
    if (!hdcMem)
        return;

    HBITMAP hOldBmp = (HBITMAP)SelectObject(hdcMem, bitmap);

    if (alpha >= 1.0f) {
        // Fully opaque - simple BitBlt
        SetStretchBltMode(m_hdc, HALFTONE);
        StretchBlt(m_hdc, drawX, drawY, drawW, drawH,
                   hdcMem, 0, 0, imgW, imgH, SRCCOPY);
    } else if (alpha > 0.0f) {
        // Alpha blending using AlphaBlend
        BLENDFUNCTION blend = {};
        blend.BlendOp = AC_SRC_OVER;
        blend.SourceConstantAlpha = (BYTE)(alpha * 255.0f);
        blend.AlphaFormat = 0; // No per-pixel alpha (we use constant alpha)

        SetStretchBltMode(m_hdc, HALFTONE);
        AlphaBlend(m_hdc, drawX, drawY, drawW, drawH,
                   hdcMem, 0, 0, imgW, imgH, blend);
    }
    // If alpha <= 0.0f, we skip drawing (already black background)

    // Cleanup
    SelectObject(hdcMem, hOldBmp);
    DeleteDC(hdcMem);
}
