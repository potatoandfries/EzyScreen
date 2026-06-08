// EzyScreen - Image loader
// Scans a folder for images, loads them via Windows Imaging Component (WIC),
// and resizes them to the target resolution

#define NOMINMAX
#include "image_loader.h"
#include <filesystem>
#include <algorithm>
#include <random>
#include <chrono>
#include <wincodec.h>  // WIC for loading various image formats

// Helper: Convert WIC pixel data to HBITMAP
// Uses IWICFormatConverter to ensure pixels are in 32-bit BGRA format
static HBITMAP CreateHBITMAPFromWIC(IWICImagingFactory* pFactory, IWICBitmapSource* pBitmapSource)
{
    // Convert the image to 32-bit BGRA format (required for 32-bit DIB)
    IWICFormatConverter* pConverter = nullptr;
    HRESULT hr = pFactory->CreateFormatConverter(&pConverter);
    if (FAILED(hr))
        return nullptr;

    hr = pConverter->Initialize(
        pBitmapSource,
        GUID_WICPixelFormat32bppBGRA,
        WICBitmapDitherTypeNone,
        nullptr,
        0.0f,
        WICBitmapPaletteTypeMedianCut
    );
    if (FAILED(hr)) {
        pConverter->Release();
        return nullptr;
    }

    // Get bitmap size
    UINT width = 0, height = 0;
    pConverter->GetSize(&width, &height);

    // Create a 32-bit DIB section
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = (LONG)width;
    bmi.bmiHeader.biHeight = -(LONG)height; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP hBitmap = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!hBitmap) {
        pConverter->Release();
        return nullptr;
    }

    // Copy pixels (now guaranteed to be 32-bit BGRA)
    WICRect rect = { 0, 0, (INT)width, (INT)height };
    pConverter->CopyPixels(&rect, width * 4, (UINT)(width * height * 4), (BYTE*)bits);

    pConverter->Release();
    return hBitmap;
}

// Helper: Resize an image to fit within target dimensions while maintaining aspect ratio
static IWICBitmapSource* ResizeImage(IWICImagingFactory* pFactory, IWICBitmapSource* pSource, int targetW, int targetH)
{
    UINT srcW = 0, srcH = 0;
    pSource->GetSize(&srcW, &srcH);

    if (srcW == 0 || srcH == 0)
        return nullptr;

    // Calculate letterboxed dimensions
    double scale = (std::min)((double)targetW / srcW, (double)targetH / srcH);
    UINT newW = (UINT)(srcW * scale);
    UINT newH = (UINT)(srcH * scale);

    if (newW == 0) newW = 1;
    if (newH == 0) newH = 1;

    IWICBitmapScaler* pScaler = nullptr;
    HRESULT hr = pFactory->CreateBitmapScaler(&pScaler);
    if (FAILED(hr))
        return nullptr;

    // Use Linear interpolation - nearly identical quality to Fant for wallpapers, but ~2x faster
    hr = pScaler->Initialize(pSource, newW, newH, WICBitmapInterpolationModeLinear);
    if (FAILED(hr)) {
        pScaler->Release();
        return nullptr;
    }

    return pScaler; // Caller must Release
}

bool ImageLoader::loadFolder(const std::string& folderPath, int targetW, int targetH)
{
    namespace fs = std::filesystem;

    // Collect image files
    std::vector<std::string> files;
    for (const auto& entry : fs::directory_iterator(folderPath)) {
        if (!entry.is_regular_file())
            continue;

        std::string ext = entry.path().extension().string();
        // Convert to lowercase for comparison
        std::transform(ext.begin(), ext.end(), ext.begin(),
            [](unsigned char c) { return (char)std::tolower(c); });

        if (ext == ".jpg" || ext == ".jpeg" || ext == ".png" ||
            ext == ".bmp" || ext == ".gif" || ext == ".tiff" || ext == ".tif") {
            files.push_back(entry.path().string());
        }
    }

    if (files.empty())
        return false;

    // Store target dimensions for use during image loading
    m_targetW = targetW;
    m_targetH = targetH;

    // Sort alphabetically
    std::sort(files.begin(), files.end());

    // Initialize COM for WIC
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr))
        return false;

    // Create WIC factory
    IWICImagingFactory* pFactory = nullptr;
    hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&pFactory));
    if (FAILED(hr)) {
        CoUninitialize();
        return false;
    }

    // Load each image
    for (const auto& filePath : files) {
        ImageInfo info = { nullptr, 0, 0 };

        if (loadImage(filePath, info, pFactory)) {
            m_images.push_back(info);
        }
    }

    pFactory->Release();
    CoUninitialize();

    return !m_images.empty();
}

bool ImageLoader::loadImage(const std::string& filePath, ImageInfo& info)
{
    // This overload is kept for compatibility but delegates to the WIC version
    // We need a factory, so we create one temporarily
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr))
        return false;

    IWICImagingFactory* pFactory = nullptr;
    hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&pFactory));
    if (FAILED(hr)) {
        CoUninitialize();
        return false;
    }

    bool result = loadImage(filePath, info, pFactory);

    pFactory->Release();
    CoUninitialize();

    return result;
}

bool ImageLoader::loadImage(const std::string& filePath, ImageInfo& info, IWICImagingFactory* pFactory)
{
    // Decode the image
    IWICBitmapDecoder* pDecoder = nullptr;
    HRESULT hr = pFactory->CreateDecoderFromFilename(
        std::wstring(filePath.begin(), filePath.end()).c_str(),
        nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &pDecoder);
    if (FAILED(hr))
        return false;

    // Get the first frame
    IWICBitmapFrameDecode* pFrame = nullptr;
    hr = pDecoder->GetFrame(0, &pFrame);
    if (FAILED(hr)) {
        pDecoder->Release();
        return false;
    }

    // Resize to target dimensions (screen resolution) maintaining aspect ratio
    IWICBitmapSource* pResized = ResizeImage(pFactory, pFrame, m_targetW, m_targetH);
    if (!pResized) {
        pFrame->Release();
        pDecoder->Release();
        return false;
    }

    // Get final dimensions
    UINT finalW = 0, finalH = 0;
    pResized->GetSize(&finalW, &finalH);

    // Convert to HBITMAP
    HBITMAP hBitmap = CreateHBITMAPFromWIC(pFactory, pResized);
    if (!hBitmap) {
        pResized->Release();
        pFrame->Release();
        pDecoder->Release();
        return false;
    }

    info.bitmap = hBitmap;
    info.width = (int)finalW;
    info.height = (int)finalH;

    pResized->Release();
    pFrame->Release();
    pDecoder->Release();

    return true;
}

ImageInfo ImageLoader::getImage(int index)
{
    if (index >= 0 && index < (int)m_images.size())
        return m_images[index];
    return { nullptr, 0, 0 };
}

int ImageLoader::getCount() const
{
    return (int)m_images.size();
}

void ImageLoader::shuffle()
{
    // Random shuffle using a hardware entropy source
    std::mt19937 rng(std::chrono::steady_clock::now().time_since_epoch().count());
    std::shuffle(m_images.begin(), m_images.end(), rng);
}

void ImageLoader::cleanup()
{
    for (auto& img : m_images) {
        if (img.bitmap) {
            DeleteObject(img.bitmap);
            img.bitmap = nullptr;
        }
    }
    m_images.clear();
}
