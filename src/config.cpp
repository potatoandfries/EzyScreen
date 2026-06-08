// EzyScreen - Configuration parser
// Reads config.ini and populates the Config struct

#include "config.h"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cctype>

// Trim whitespace from both ends of a string
static std::string trim(const std::string& s)
{
    size_t start = s.find_first_not_of(" \t\r\n");
    size_t end = s.find_last_not_of(" \t\r\n");
    if (start == std::string::npos)
        return "";
    return s.substr(start, end - start + 1);
}

// Convert string to lowercase
static std::string toLower(const std::string& s)
{
    std::string result = s;
    std::transform(result.begin(), result.end(), result.begin(),
        [](unsigned char c) { return (char)std::tolower(c); });
    return result;
}

bool loadConfig(const std::string& path, Config& config)
{
    std::ifstream file(path);
    if (!file.is_open()) {
        return false;
    }

    std::string line;
    bool inSettings = false;

    while (std::getline(file, line)) {
        std::string trimmed = trim(line);

        // Skip empty lines and comments
        if (trimmed.empty() || trimmed[0] == ';' || trimmed[0] == '#')
            continue;

        // Check for section header
        if (trimmed[0] == '[') {
            size_t close = trimmed.find(']');
            if (close != std::string::npos) {
                std::string section = trim(trimmed.substr(1, close - 1));
                inSettings = (toLower(section) == "settings");
            }
            continue;
        }

        // Only parse key=value inside [Settings]
        if (!inSettings)
            continue;

        // Split line into key and value
        std::istringstream iss(trimmed);
        std::string key, value;
        if (std::getline(iss, key, '=') && std::getline(iss, value)) {
            key = trim(key);
            value = trim(value);

            std::string keyLower = toLower(key);

            if (keyLower == "image_folder") {
                config.imageFolder = value;
            } else if (keyLower == "display_duration") {
                config.displayDurationSec = std::stoi(value);
            } else if (keyLower == "transition_duration") {
                config.transitionDurationSec = std::stoi(value);
            } else if (keyLower == "shuffle") {
                std::string valLower = toLower(value);
                config.shuffle = (valLower == "true" || valLower == "1" || valLower == "yes");
            }
        }
    }

    return true;
}
