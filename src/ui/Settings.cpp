#include "ui/Settings.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>

#include "imgui.h"
#include "raylib.h"
#include <nlohmann/json.hpp>
#include "ui/UI.h"

namespace fh {

bool LoadSettings(const std::string& path) {
    gSettingsPath = path;
    std::ifstream f(path);
    if (!f) return false;
    try {
        nlohmann::json j = nlohmann::json::parse(f);
        Settings& s = gSettings;
        s.uiScale = std::clamp(j.value("ui_scale", s.uiScale), kMinUIScale, kMaxUIScale);
        s.mapTextScale = std::clamp(j.value("map_text_scale", s.mapTextScale), 0.6f, 2.5f);
        s.fullscreen = j.value("fullscreen", s.fullscreen);
        s.showFps = j.value("show_fps", s.showFps);
        s.edgeScroll = j.value("edge_scroll", s.edgeScroll);
        s.windowW = std::max(800, j.value("window_width", s.windowW));
        s.windowH = std::max(600, j.value("window_height", s.windowH));
    } catch (...) {
        return false;
    }
    gScaleDirty = true;
    return true;
}

bool SaveSettings(const std::string& path) {
    const Settings& s = gSettings;
    nlohmann::json j = {{"ui_scale", s.uiScale},       {"map_text_scale", s.mapTextScale}, {"fullscreen", s.fullscreen},
                        {"show_fps", s.showFps},       {"edge_scroll", s.edgeScroll},      {"window_width", s.windowW},
                        {"window_height", s.windowH}};
    std::ofstream f(path);
    if (!f) return false;
    f << j.dump(2) << "\n";
    return true;
}

void ApplyUIScale() {
    ImGuiStyle& st = ImGui::GetStyle();
    st = ImGuiStyle();
    ApplyParchmentTheme();
    st.ScaleAllSizes(gSettings.uiScale);
    st.FontScaleMain = gSettings.uiScale;
    gScaleDirty = false;
}

static void SetFullscreen(bool on) {
    bool isOn = IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE);
    if (on != isOn) ToggleBorderlessWindowed();
}

bool DrawSettingsWindow() {
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos({io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f}, ImGuiCond_Appearing, {0.5f, 0.5f});
    bool open = true;
    ImGui::Begin("Settings", &open, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
    Settings& s = gSettings;
    ImGui::SeparatorText("Interface");
    ImGui::TextUnformatted("Interface size");
    static const float presets[] = {0.85f, 1.0f, 1.15f, 1.3f, 1.5f, 1.75f, 2.0f};
    for (float p : presets) {
        char lbl[16];
        std::snprintf(lbl, sizeof lbl, "%.0f%%", p * 100);
        bool cur = std::fabs(s.uiScale - p) < 0.01f;
        if (cur) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.59f, 0.27f, 0.18f, 1));
        if (ImGui::Button(lbl, {S(58), 0})) { s.uiScale = p; gScaleDirty = true; }
        if (cur) ImGui::PopStyleColor();
        ImGui::SameLine();
    }
    ImGui::NewLine();
    float sc = s.uiScale * 100;
    ImGui::SetNextItemWidth(S(320));
    if (ImGui::SliderFloat("##uiscale", &sc, kMinUIScale * 100, kMaxUIScale * 100, "%.0f%%")) { s.uiScale = sc / 100; }
    if (ImGui::IsItemDeactivatedAfterEdit()) gScaleDirty = true;   // apply when the slider is released
    ImGui::TextDisabled("Shortcut: Ctrl + Plus / Ctrl + Minus / Ctrl + 0");
    float mt = s.mapTextScale * 100;
    ImGui::SetNextItemWidth(S(320));
    if (ImGui::SliderFloat("Map names", &mt, 60, 250, "%.0f%%")) s.mapTextScale = mt / 100;

    ImGui::SeparatorText("Display");
    if (ImGui::Checkbox("Fullscreen (borderless)", &s.fullscreen)) SetFullscreen(s.fullscreen);
    ImGui::Checkbox("Show frames per second", &s.showFps);
    ImGui::Checkbox("Scroll the map at the screen edge", &s.edgeScroll);

    ImGui::Separator();
    if (ImGui::Button("Reset to defaults", {S(180), 0})) {
        bool fs = s.fullscreen;
        s = Settings{};
        s.fullscreen = false;
        if (fs) SetFullscreen(false);
        gScaleDirty = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Close", {S(120), 0})) open = false;
    ImGui::End();
    if (!open) SaveSettings(gSettingsPath);
    return open;
}

}  // namespace fh
