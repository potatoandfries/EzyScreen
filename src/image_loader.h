// EzyScreen - Image loader header
#pragma once
#include <windows.h>
#include <string>
#include <vector>

// Forward declaration
struct IWICImagingFactory;

struct ImageInfo {
    HBITMAP bitmap;
    int width;
    int height;
};

class ImageLoader {
public:
    bool loadFolder(const std::string& folderPath, int targetW = 1920, int targetH = 1080);
    ImageInfo getImage(int index);
    int getCount() const;
    void shuffle();
    void cleanup();
    
private:
    std::vector<ImageInfo> m_images;
    int m_targetW = 1920;
    int m_targetH = 1080;
    
    bool loadImage(const std::string& filePath, ImageInfo& info);
    bool loadImage(const std::string& filePath, ImageInfo& info, IWICImagingFactory* pFactory);
};
