# EzyScreen - Desktop Wallpaper Changer

A lightweight Windows wallpaper changer with smooth crossfade transitions. Cycles through your images automatically with a beautiful fade effect.

## Features

- 🖼️ **Automatic wallpaper cycling** — rotates through images in a folder
- 🌊 **Smooth crossfade transitions** — letterboxed with sine ease-in-out
- 🎨 **Full color support** — uses WIC format conversion for accurate colors
- ⚡ **Lightweight** — ~45MB RAM, near 0% CPU when idle
- 🚀 **Auto-startup** — runs automatically when you log into Windows
- 🔀 **Shuffle mode** — randomizes image order

## Requirements

- Windows 10 or 11
- [MinGW-w64](https://www.mingw-w64.org/) (for building from source)

## Quick Start

1. **Download** the latest `EzyWallpaper.exe` from Releases
2. **Create a folder** called `images` next to the exe and add your photos
3. **Run** `EzyWallpaper.exe` — it will start cycling your wallpapers!

## Configuration

Copy `config.sample.ini` to `config.ini` and edit:

```ini
[Settings]
image_folder=./images          ; Path to your images folder
display_duration=120           ; Seconds per wallpaper (120 = 2 min)
transition_duration=2          ; Seconds for fade transition
shuffle=true                   ; Randomize order (true/false)
```

## Building from Source

```bash
# Clone the repo
git clone https://github.com/YOUR_USERNAME/EzyScreen.git
cd EzyScreen

# Build with MinGW
g++ -std=c++17 -O2 -mwindows src/*.cpp -lole32 -loleaut32 -lwindowscodecs -lgdi32 -o EzyWallpaper.exe
```

Or use the included `build.bat` script.

## Auto-Startup

The app can be set to launch automatically on login:

1. Press **`Win + R`**, type **`shell:startup`**, press Enter
2. Right-click → New → Shortcut
3. Browse to `EzyWallpaper.exe`
4. Done! It will run every time you log in.

## How It Works

1. **Loads images** via Windows Imaging Component (WIC) — supports JPG, PNG, BMP, GIF, TIFF
2. **Resizes** images to your screen resolution while maintaining aspect ratio
3. **Cycles** through images at your configured interval
4. **Transitions** by compositing two images with alpha blending and saving as BMP
5. **Sets wallpaper** via `SystemParametersInfo` Windows API

## License

MIT
