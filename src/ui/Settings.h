#pragma once
// User settings (stored in settings.json in the game folder).
#include <string>

namespace fh {

struct Settings {
    float uiScale = 1.0f;        // interface size: fonts, windows, buttons, map markers
    float mapTextScale = 1.0f;   // province and country names on the map
    bool fullscreen = false;
    bool showFps = false;
    bool edgeScroll = false;     // move the map when the mouse touches the screen edge
    int windowW = 1600, windowH = 900;
};

inline Settings gSettings;
inline std::string gSettingsPath = "settings.json";
inline bool gScaleDirty = true;   // ApplyUIScale() pending (applied between frames)

// scale a size in pixels by the interface size
inline float S(float v) { return v * gSettings.uiScale; }

bool LoadSettings(const std::string& path);
bool SaveSettings(const std::string& path);
// re-applies the theme with all sizes scaled (call when uiScale changed)
void ApplyUIScale();

// the settings window (shared by the title screen and the in-game menu); returns false when closed
bool DrawSettingsWindow();

constexpr float kMinUIScale = 0.75f, kMaxUIScale = 2.5f;

}  // namespace fh
