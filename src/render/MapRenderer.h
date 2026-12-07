#pragma once
#include <string>
#include <vector>

#include "raylib.h"
#include "world/World.h"

namespace fh {

enum class MapMode : int { Political, Terrain, Culture, Religion, Population, Diplomacy, Resources, Supply, Count };
const char* MapModeName(MapMode m);

struct CountryLabel {
    CountryId country = kNone;
    Vector2 pos{};
    float angle = 0, size = 0;
    bool valid = false;
};

struct ArmyMarker {
    ArmyId army = kNone;
    Rectangle rect{};   // screen space
};

class MapRenderer {
public:
    bool Init(World& w);
    void Shutdown();
    void Draw(World& w, const Camera2D& cam, MapMode mode, ProvinceId hovered, ProvinceId selected,
              const std::vector<ArmyId>& selectedArmies, float time);
    // screen-space overlays (after EndMode2D)
    void DrawOverlays(World& w, const Camera2D& cam, const std::vector<ArmyId>& selectedArmies, float time);
    ProvinceId ProvinceAt(const World& w, Vector2 worldPos) const;
    ArmyId ArmyAtScreen(Vector2 screen) const;
    const std::vector<ArmyMarker>& Markers() const { return markers_; }
    void MarkDirty() { labelsDirty_ = true; }
    Font& LabelFont() { return labelFont_; }
    Font& TextFont() { return textFont_; }
    Vector2 ArmyWorldPos(const World& w, const Army& a) const;

private:
    void BuildTerrainTexture(World& w);
    void UpdateLut(World& w, MapMode mode, ProvinceId hovered, ProvinceId selected);
    void ComputeLabels(World& w);
    void DrawLabels(World& w, const Camera2D& cam);
    void DrawCities(World& w, const Camera2D& cam);
    void DrawPaths(World& w, const Camera2D& cam, const std::vector<ArmyId>& selectedArmies, float time);

    Texture2D idTex_{}, terrainTex_{}, lutTex_{};
    Shader shader_{};
    int locTerrain_ = -1, locLut_ = -1, locMapSize_ = -1, locZoom_ = -1, locTime_ = -1, locFill_ = -1, locSel_ = -1, locHover_ = -1;
    std::vector<unsigned char> lut_;
    std::vector<CountryLabel> labels_;
    bool labelsDirty_ = true;
    int labelsVersion_ = -1;
    Font labelFont_{}, textFont_{};
    std::vector<ArmyMarker> markers_;
    int lutW_ = 1024;
};

// helpers shared by renderers
Color ToColor(Color3 c, unsigned char a = 255);
void DrawFlagRL(Rectangle r, const FlagSpec& f);

}  // namespace fh
