// EzyScreen - Configuration header
#pragma once
#include <string>

struct Config {
    std::string imageFolder = "./images";
    int displayDurationSec = 120;    // 15 minutes
    int transitionDurationSec = 2;   // 2 seconds fade
    bool shuffle = true;
};

bool loadConfig(const std::string& path, Config& config);
