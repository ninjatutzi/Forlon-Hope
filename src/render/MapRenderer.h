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

struct Glyph {
    float x, y, size;
    uint8_t type;      // atlas cell
    uint8_t shade;     // brightness variation
    int16_t province;
};

struct House {
    float x, y, w, h;
    Color roof;
    uint8_t kind;      // 0 house, 1 church, 2 tower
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
    void BuildAtlas();
    void BuildGlyphs(World& w);
    void BuildCities(World& w);
    void DrawGlyphs(World& w, const Camera2D& cam);
    void DrawTowns(World& w, const Camera2D& cam);

public:
    Texture2D& Atlas() { return atlas_; }
    static constexpr int kAtlasCell = 64;
    enum GlyphType { GTreeLeaf1, GTreeLeaf2, GTreeConifer, GMountain1, GMountain2, GHill, GReeds, GPalm, GDune, GConifer2, GGlyphCount };
private:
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
    Texture2D atlas_{};
    std::vector<Glyph> glyphs_;
    std::vector<std::vector<House>> towns_;
    std::vector<float> provSnow_;
    int locSnow_ = -1;
};

// helpers shared by renderers
Color ToColor(Color3 c, unsigned char a = 255);
void DrawFlagRL(Rectangle r, const FlagSpec& f);

}  // namespace fh
