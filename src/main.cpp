// EzyScreen - Desktop Wallpaper Changer
// Runs in the background and cycles your desktop wallpaper with smooth transitions
// Uses Windows SystemParametersInfo to set the desktop wallpaper

#define NOMINMAX
#include <windows.h>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include "config.h"
#include "image_loader.h"

// Application state
static Config g_config;
static ImageLoader g_imageLoader;
static int g_currentIndex = 0;
static bool g_running = true;
static HWND g_hwnd = nullptr;
static int g_screenW = 0;
static int g_screenH = 0;

// Forward declarations
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
bool LoadImages();
void SetNextWallpaper();

// Load images from the configured folder
bool LoadImages()
{
    if (!g_imageLoader.loadFolder(g_config.imageFolder, g_screenW, g_screenH)) {
        return false;
    }

    if (g_config.shuffle) {
        g_imageLoader.shuffle();
    }

    return g_imageLoader.getCount() > 0;
}

// Save a DIB section to a BMP file (preserves full color)
bool SaveDibToFile(HBITMAP hBitmap, const std::string& filePath)
{
    HDC hDC = GetDC(nullptr);
    if (!hDC) return false;

    BITMAP bm = {};
    GetObject(hBitmap, sizeof(BITMAP), &bm);

    // Use 24-bit BMP for reliable color (Windows wallpaper works best with 24-bit)
    BITMAPFILEHEADER bf = {};
    BITMAPINFOHEADER bi = {};

    bi.biSize = sizeof(BITMAPINFOHEADER);
    bi.biWidth = bm.bmWidth;
    bi.biHeight = bm.bmHeight;
    bi.biPlanes = 1;
    bi.biBitCount = 24;
    bi.biCompression = BI_RGB;
    // 24-bit: each row must be DWORD-aligned
    bi.biSizeImage = ((bm.bmWidth * 24 + 31) / 32) * 4 * bm.bmHeight;

    bf.bfType = 0x4D42;
    bf.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
    bf.bfSize = bf.bfOffBits + bi.biSizeImage;

    HANDLE hFile = CreateFileA(filePath.c_str(), GENERIC_WRITE, 0, nullptr,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) {
        ReleaseDC(nullptr, hDC);
        return false;
    }

    DWORD written;
    WriteFile(hFile, &bf, sizeof(BITMAPFILEHEADER), &written, nullptr);
    WriteFile(hFile, &bi, sizeof(BITMAPINFOHEADER), &written, nullptr);

    // Allocate buffer for 24-bit pixel data
    std::vector<BYTE> bits(bi.biSizeImage);
    
    // Get the bitmap bits in 24-bit BGR format
    GetDIBits(hDC, hBitmap, 0, bm.bmHeight, bits.data(), (BITMAPINFO*)&bi, DIB_RGB_COLORS);

    WriteFile(hFile, bits.data(), bi.biSizeImage, &written, nullptr);
    CloseHandle(hFile);
    ReleaseDC(nullptr, hDC);

    return true;
}

// Composite two images with cross-fade and save to temp file
// Uses a DIB section for direct pixel access (better color accuracy)
// Uses cached screen dimensions for efficiency
bool CreateTransitionBitmap(HBITMAP from, HBITMAP to, float progress, const std::string& outputPath)
{
    HDC hDC = GetDC(nullptr);
    if (!hDC) return false;

    // Use cached screen dimensions (set once at startup)
    int screenW = g_screenW;
    int screenH = g_screenH;

    // Create a 32-bit DIB section for the composite (top-down for easier processing)
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = screenW;
    bmi.bmiHeader.biHeight = -(LONG)screenH; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* compositeBits = nullptr;
    HBITMAP hComposite = CreateDIBSection(hDC, &bmi, DIB_RGB_COLORS, &compositeBits, nullptr, 0);
    if (!hComposite) {
        ReleaseDC(nullptr, hDC);
        return false;
    }

    HDC hMemDC = CreateCompatibleDC(hDC);
    HBITMAP hOldBmp = (HBITMAP)SelectObject(hMemDC, hComposite);

    // Fill with black
    RECT rect = { 0, 0, screenW, screenH };
    HBRUSH hBrush = CreateSolidBrush(RGB(0, 0, 0));
    FillRect(hMemDC, &rect, hBrush);
    DeleteObject(hBrush);

    // Helper lambda to draw a bitmap with alpha
    auto drawWithAlpha = [&](HBITMAP bitmap, float alpha) {
        if (!bitmap || alpha <= 0.0f) return;

        BITMAP bm = {};
        GetObject(bitmap, sizeof(BITMAP), &bm);
        int imgW = bm.bmWidth;
        int imgH = bm.bmHeight;

        // Calculate letterboxed position
        double scale = std::min((double)screenW / imgW, (double)screenH / imgH);
        int drawW = (int)(imgW * scale);
        int drawH = (int)(imgH * scale);
        int drawX = (screenW - drawW) / 2;
        int drawY = (screenH - drawH) / 2;

        HDC hSrcDC = CreateCompatibleDC(hMemDC);
        HBITMAP hOldSrc = (HBITMAP)SelectObject(hSrcDC, bitmap);

        if (alpha >= 1.0f) {
            SetStretchBltMode(hMemDC, HALFTONE);
            StretchBlt(hMemDC, drawX, drawY, drawW, drawH,
                       hSrcDC, 0, 0, imgW, imgH, SRCCOPY);
        } else {
            BLENDFUNCTION blend = {};
            blend.BlendOp = AC_SRC_OVER;
            blend.SourceConstantAlpha = (BYTE)(alpha * 255.0f);
            blend.AlphaFormat = 0;
            SetStretchBltMode(hMemDC, HALFTONE);
            AlphaBlend(hMemDC, drawX, drawY, drawW, drawH,
                       hSrcDC, 0, 0, imgW, imgH, blend);
        }

        SelectObject(hSrcDC, hOldSrc);
        DeleteDC(hSrcDC);
    };

    // Apply sine ease-in-out for smoother feel
    float easedProgress = (float)(sin((progress - 0.5f) * 3.14159f) * 0.5f + 0.5f);

    // Draw "from" fading out, "to" fading in
    drawWithAlpha(from, 1.0f - easedProgress);
    drawWithAlpha(to, easedProgress);

    SelectObject(hMemDC, hOldBmp);
    DeleteDC(hMemDC);

    // Save to file (24-bit BMP for best compatibility with Windows wallpaper)
    bool result = SaveDibToFile(hComposite, outputPath);
    DeleteObject(hComposite);
    ReleaseDC(nullptr, hDC);

    return result;
}

// Set the next wallpaper with smooth transition
void SetNextWallpaper()
{
    int count = g_imageLoader.getCount();
    if (count == 0) return;

    int nextIndex = (g_currentIndex + 1) % count;
    ImageInfo currentImg = g_imageLoader.getImage(g_currentIndex);
    ImageInfo nextImg = g_imageLoader.getImage(nextIndex);

    std::string tempPath = std::string(getenv("TEMP")) + "\\ezy_wallpaper.bmp";

    // Use high-resolution timer for precise frame timing
    LARGE_INTEGER freq = {};
    QueryPerformanceFrequency(&freq);
    double invFreq = 1.0 / freq.QuadPart;

    int totalMs = g_config.transitionDurationSec * 1000;
    int frameInterval = 100; // ~10 FPS (smooth enough for crossfade, 33% fewer frames than 15fps)
    int totalFrames = totalMs / frameInterval;
    if (totalFrames < 1) totalFrames = 1;

    LARGE_INTEGER startTime = {};
    QueryPerformanceCounter(&startTime);

    for (int i = 1; i <= totalFrames; i++) {
        float progress = (float)i / totalFrames;

        if (CreateTransitionBitmap(currentImg.bitmap, nextImg.bitmap, progress, tempPath)) {
            SystemParametersInfoA(SPI_SETDESKWALLPAPER, 0, (PVOID)tempPath.c_str(),
                                 SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
        }

        // Calculate elapsed time and sleep only what's needed
        if (i < totalFrames) {
            LARGE_INTEGER now = {};
            QueryPerformanceCounter(&now);
            double elapsedMs = (now.QuadPart - startTime.QuadPart) * invFreq * 1000.0;
            double targetMs = (double)i * frameInterval;
            double sleepMs = targetMs - elapsedMs;
            if (sleepMs > 5) {
                Sleep((DWORD)sleepMs);
            }
        }
    }

    g_currentIndex = nextIndex;
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow)
{
    // Load configuration
    if (!loadConfig("config.ini", g_config)) {
        // Use defaults if config not found
        g_config.imageFolder = "./images";
        g_config.displayDurationSec = 900;
        g_config.transitionDurationSec = 2;
        g_config.shuffle = true;
    }

    // Cache screen dimensions once at startup (avoids repeated GetDeviceCaps calls)
    {
        HDC hdc = GetDC(nullptr);
        g_screenW = GetDeviceCaps(hdc, HORZRES);
        g_screenH = GetDeviceCaps(hdc, VERTRES);
        ReleaseDC(nullptr, hdc);
    }

    // Load images
    if (!LoadImages()) {
        MessageBoxA(nullptr, "No images found in the configured folder.\n"
                    "Please add images to the 'images' folder or update config.ini.",
                    "EzyScreen - No Images", MB_OK | MB_ICONWARNING);
        return 1;
    }

    // Register a hidden window class for the timer
    WNDCLASSEX wc = {};
    wc.cbSize = sizeof(WNDCLASSEX);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = "EzyWallpaperChanger";

    if (!RegisterClassEx(&wc)) {
        MessageBoxA(nullptr, "Failed to register window class", "Error", MB_OK | MB_ICONERROR);
        return 1;
    }

    // Create a hidden window to receive timer messages
    g_hwnd = CreateWindowEx(0, "EzyWallpaperChanger", "EzyScreen",
                            WS_OVERLAPPEDWINDOW, 0, 0, 0, 0,
                            nullptr, nullptr, hInstance, nullptr);
    if (!g_hwnd) {
        MessageBoxA(nullptr, "Failed to create window", "Error", MB_OK | MB_ICONERROR);
        return 1;
    }

    // Set the first wallpaper immediately
    {
        ImageInfo firstImg = g_imageLoader.getImage(0);
        std::string tempPath = std::string(getenv("TEMP")) + "\\ezy_wallpaper.bmp";
        if (CreateTransitionBitmap(nullptr, firstImg.bitmap, 1.0f, tempPath)) {
            SystemParametersInfoA(SPI_SETDESKWALLPAPER, 0, (PVOID)tempPath.c_str(),
                                 SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
        }
    }

    // Set timer for wallpaper rotation
    SetTimer(g_hwnd, 1, g_config.displayDurationSec * 1000, nullptr);

    // Message loop
    MSG msg = {};
    while (g_running && GetMessage(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    // Cleanup
    g_imageLoader.cleanup();

    return 0;
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
        case WM_TIMER:
            if (wParam == 1) {
                // Time to change the wallpaper
                SetNextWallpaper();
            }
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, 1);
            g_running = false;
            PostQuitMessage(0);
            return 0;
    }

    return DefWindowProc(hwnd, msg, wParam, lParam);
}
