// EzyScreen - Renderer header
#pragma once
#include <windows.h>

class Renderer {
public:
    bool initialize(HWND hwnd);
    void draw(HBITMAP bitmap, float alpha = 1.0f);
    void drawTransition(HBITMAP from, HBITMAP to, float progress);
    void present(HWND hwnd);
    void cleanup();
    
    HDC getDC() const { return m_hdc; }
    
private:
    HDC m_hdc;          // Back buffer DC
    HBITMAP m_backBitmap; // Back buffer bitmap
    int m_width;
    int m_height;
    
    void drawImage(HBITMAP bitmap, float alpha);
};
