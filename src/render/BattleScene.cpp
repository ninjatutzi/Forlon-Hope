// Close-up battle view. The simulation runs as usual; this view only visualises the state of a Battle:
// regiments of the front and second line, skirmishers, volleys, smoke, cavalry charges and the fallen.
#include "render/BattleScene.h"

#include <algorithm>
#include <cmath>
#include <random>

#include "imgui.h"
#include "ui/Settings.h"
#include "raymath.h"
#include "render/MapRenderer.h"

namespace fh {

static float Hash01(int a, int b) {
    uint32_t h = (uint32_t)a * 374761393u + (uint32_t)b * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xFFFF) / 65535.f;
}

void BattleScene::Open(World& w, int battleId) {
    if (battleId < 0 || battleId >= (int)w.battles.size()) return;
    battle_ = battleId;
    bgReady_ = false;
    smoke_.clear();
    flashes_.clear();
    bodies_.clear();
    vis_.clear();
    shownLosses_[0] = shownLosses_[1] = 0;
    wantClose_ = false;
    endTimer_ = 0;
    lastPhase_ = -1;
}

void BattleScene::Close() {
    battle_ = -1;
    if (bg_.id) { UnloadRenderTexture(bg_); bg_ = {}; }
    bgReady_ = false;
}

Vector2 BattleScene::SlotPos(int side, int line, int i, int n) const {
    float cx = field_.x + field_.width * 0.5f;
    float gap = field_.width * 0.075f;
    float lineGap = field_.width * 0.085f;
    float x = side == 0 ? cx - gap - line * lineGap : cx + gap + line * lineGap;
    float top = field_.y + field_.height * 0.12f, h = field_.height * 0.76f;
    float y = top + (i + 0.5f) * h / std::max(1, n);
    return {x, y};
}

void BattleScene::BuildBackground(World& w, MapRenderer& mr) {
    const Battle& b = w.battles[battle_];
    const Province& p = w.provinces[b.province];
    int W = GetScreenWidth(), H = GetScreenHeight();
    if (bg_.id) UnloadRenderTexture(bg_);
    bg_ = LoadRenderTexture(W, H);
    Season se = w.SeasonAt(b.province);
    std::mt19937 rng(b.id * 31 + 7);
    std::uniform_real_distribution<float> U(0.f, 1.f);
    Color base;
    switch (p.terrain) {
        case Terrain::Forest: base = {78, 104, 58, 255}; break;
        case Terrain::Hills: base = {128, 128, 78, 255}; break;
        case Terrain::Mountains: base = {120, 116, 96, 255}; break;
        case Terrain::Marsh: base = {88, 108, 78, 255}; break;
        case Terrain::Steppe: base = {176, 160, 104, 255}; break;
        default: base = {116, 138, 70, 255}; break;
    }
    if (w.ProvinceLat(p) < 36.f) base = {186, 168, 118, 255};
    Color snowC{230, 234, 240, 255};
    auto mixc = [](Color a, Color b, float t) {
        return Color{(unsigned char)(a.r + (b.r - a.r) * t), (unsigned char)(a.g + (b.g - a.g) * t), (unsigned char)(a.b + (b.b - a.b) * t), 255};
    };
    Color ground = mixc(base, snowC, se.snow * 0.85f);
    ground = mixc(ground, Color{100, 82, 60, 255}, se.mud * 0.4f);

    BeginTextureMode(bg_);
    ClearBackground(ground);
    // ground texture: patches of lighter and darker grass, ploughed strips
    for (int i = 0; i < 900; ++i) {
        float x = U(rng) * W, y = U(rng) * H, r = 10 + U(rng) * 60;
        float k = (U(rng) - 0.5f) * 0.18f;
        Color c = ground;
        c.r = (unsigned char)std::clamp(c.r * (1 + k), 0.f, 255.f);
        c.g = (unsigned char)std::clamp(c.g * (1 + k), 0.f, 255.f);
        c.b = (unsigned char)std::clamp(c.b * (1 + k), 0.f, 255.f);
        c.a = 90;
        DrawEllipse((int)x, (int)y, r * 1.6f, r * 0.6f, c);
    }
    if (p.terrain == Terrain::Plains && se.snow < 0.3f)
        for (int f = 0; f < 6; ++f) {  // fields
            float fx = U(rng) * W, fy = U(rng) * H, fw = 120 + U(rng) * 200, fh = 60 + U(rng) * 90;
            Color fc = U(rng) < 0.5f ? Color{170, 160, 90, 70} : Color{120, 96, 62, 60};
            DrawRectanglePro({fx, fy, fw, fh}, {fw / 2, fh / 2}, (U(rng) - 0.5f) * 20, fc);
        }
    // a road through the field and a village behind the defender
    DrawLineEx({0, H * (0.4f + U(rng) * 0.3f)}, {(float)W, H * (0.35f + U(rng) * 0.3f)}, 14, Color{150, 130, 96, 140});
    if (p.terrain == Terrain::Marsh)
        for (int i = 0; i < 14; ++i) DrawEllipse((int)(U(rng) * W), (int)(U(rng) * H), 40 + U(rng) * 80, 14 + U(rng) * 20, Color{80, 110, 120, 150});
    // a stream for some variety
    if (U(rng) < 0.5f) {
        float y0 = U(rng) * H;
        Vector2 prev{0, y0};
        for (int x = 40; x <= W; x += 40) {
            Vector2 nx{(float)x, y0 + std::sin(x * 0.01f) * 40};
            DrawLineEx(prev, nx, 6, Color{80, 120, 150, 200});
            prev = nx;
        }
    }
    // scenery along the top and bottom edges (trees, hills, mountains) from the map atlas
    Texture2D& atlas = mr.Atlas();
    const float cs = (float)MapRenderer::kAtlasCell;
    int nScenery = p.terrain == Terrain::Forest ? 260 : p.terrain == Terrain::Plains ? 70 : 140;
    std::vector<std::pair<float, int>> items;
    for (int i = 0; i < nScenery; ++i) {
        float y = U(rng) < 0.5f ? U(rng) * H * 0.12f : H * (0.88f + U(rng) * 0.12f);
        if (p.terrain == Terrain::Forest && U(rng) < 0.3f) y = U(rng) * H;  // woods everywhere
        items.push_back({y, i});
    }
    std::sort(items.begin(), items.end());
    for (auto& [y, i] : items) {
        float x = U(rng) * W;
        int type;
        float size;
        switch (p.terrain) {
            case Terrain::Mountains: type = U(rng) < 0.6f ? MapRenderer::GMountain1 + (int)(U(rng) * 2) : MapRenderer::GTreeConifer; size = type < 3 ? 46 : 150; break;
            case Terrain::Hills: type = U(rng) < 0.5f ? MapRenderer::GHill : MapRenderer::GTreeLeaf1; size = type == MapRenderer::GHill ? 120 : 46; break;
            case Terrain::Marsh: type = U(rng) < 0.6f ? MapRenderer::GReeds : MapRenderer::GTreeLeaf1; size = 40; break;
            case Terrain::Steppe: type = w.ProvinceLat(p) < 36 ? MapRenderer::GPalm : MapRenderer::GTreeLeaf2; size = 44; break;
            default: type = w.ProvinceLat(p) > 54 ? MapRenderer::GTreeConifer : (U(rng) < 0.5f ? MapRenderer::GTreeLeaf1 : MapRenderer::GTreeLeaf2); size = 44 + U(rng) * 14; break;
        }
        if (type == MapRenderer::GMountain1 || type == MapRenderer::GMountain2) size = 150 + U(rng) * 80;
        Color tint = WHITE;
        if (se.snow > 0.1f) tint = mixc(WHITE, Color{235, 240, 250, 255}, se.snow * 0.6f);
        DrawTexturePro(atlas, {type * cs, 0, cs, cs}, {x - size / 2, y - size * 0.85f, size, size}, {0, 0}, 0, tint);
    }
    // village of the province behind the defender's line
    float vx = W * 0.86f, vy = H * 0.5f;
    for (int i = 0; i < 18; ++i) {
        float hx = vx + (U(rng) - 0.5f) * 160, hy = vy + (U(rng) - 0.5f) * 220;
        float hw = 18 + U(rng) * 14, hh = 12 + U(rng) * 8;
        DrawRectangleRec({hx + 3, hy + 3, hw, hh}, Color{0, 0, 0, 60});
        DrawRectangleRec({hx, hy, hw, hh}, Color{160, 156, 148, 255});
        Color roof = (Color[]){{168, 64, 48, 255}, {120, 82, 60, 255}, {92, 96, 112, 255}, {186, 112, 64, 255}}[i % 4];
        if (se.snow > 0.3f) roof = mixc(roof, snowC, 0.7f);
        DrawRectangleRec({hx, hy, hw, hh * 0.55f}, roof);
    }
    EndTextureMode();
    SetTextureFilter(bg_.texture, TEXTURE_FILTER_BILINEAR);
    bgReady_ = true;
}

void BattleScene::Update(World& w, float dt) {
    if (battle_ < 0) return;
    time_ += dt;
    const Battle& b = w.battles[battle_];
    if (!b.active) {
        endTimer_ += dt;
    }
    // particles
    for (auto& s : smoke_) {
        s.p = Vector2Add(s.p, Vector2Scale(s.v, dt));
        s.v = Vector2Scale(s.v, 1.f - 0.6f * dt);
        s.p.x += 6.f * dt;  // a light breeze
        s.r += 6.f * dt;
        s.life -= dt;
    }
    smoke_.erase(std::remove_if(smoke_.begin(), smoke_.end(), [](const Smoke& s) { return s.life <= 0; }), smoke_.end());
    for (auto& f : flashes_) f.life -= dt;
    flashes_.erase(std::remove_if(flashes_.begin(), flashes_.end(), [](const Flash& f) { return f.life <= 0; }), flashes_.end());
}

void BattleScene::DrawRegiment(World& w, const Regiment& r, CountryId owner, Vector2 pos, int side, float time, bool routed, float charge) {
    const UnitType& t = w.unitTypes[r.type];
    const Country& c = w.countries[owner];
    Color uni = ToColor(c.uniform);
    if (t.id == "grenadiers" || t.id == "guard_infantry") uni = Color{(unsigned char)(uni.r * 0.8f), (unsigned char)(uni.g * 0.8f), (unsigned char)(uni.b * 0.8f), 255};
    if (routed) uni = Color{(unsigned char)((uni.r + 200) / 2), (unsigned char)((uni.g + 200) / 2), (unsigned char)((uni.b + 200) / 2), 200};
    float dir = side == 0 ? 1.f : -1.f;
    int figures = std::max(1, (int)std::round(r.strength / 70.f));
    float sc = field_.height / 900.f * 1.9f;  // scale with the window
    int seed = (int)(intptr_t)&r;
    if (t.category == UnitCategory::Infantry) {
        int ranks = 3;
        int files = (figures + ranks - 1) / ranks;
        float sp = 4.2f * sc;
        bool skirm = t.skirmish > 0.6f && w.battles[battle_].phase == BattlePhase::Skirmish;
        for (int i = 0; i < figures; ++i) {
            int rank = i % ranks, file = i / ranks;
            float fx = pos.x - dir * rank * sp, fy = pos.y + (file - files / 2.f) * sp;
            if (skirm) {  // light troops spread out in front
                fx += dir * (12 + 10 * Hash01(seed, i)) * sc;
                fy += (Hash01(i, seed) - 0.5f) * 14 * sc;
            }
            if (routed) {
                fx -= dir * (10 + 25 * Hash01(seed, i)) * sc;
                fy += (Hash01(i, seed + 1) - 0.5f) * 30 * sc;
            }
            fx += dir * charge * 40 * sc;
            float bob = std::sin(time * 3 + i) * 0.4f * sc;
            DrawRectangleRec({fx - 1.4f * sc, fy - 2.f * sc + bob, 2.8f * sc, 4.f * sc}, uni);           // coat
            DrawRectangleRec({fx - 1.1f * sc, fy - 3.4f * sc + bob, 2.2f * sc, 1.5f * sc}, Color{20, 20, 24, 255});  // shako
            DrawLineEx({fx - 1.2f * sc, fy - 1.6f * sc + bob}, {fx + 1.2f * sc, fy + 0.8f * sc + bob}, 0.6f * sc, Color{235, 235, 225, 220});  // crossbelt
            DrawLineEx({fx + dir * 1.2f * sc, fy - 3.8f * sc + bob}, {fx + dir * 1.6f * sc, fy + 1.6f * sc + bob}, 0.5f * sc, Color{90, 70, 50, 255});  // musket
        }
        // colours
        if (!routed) {
            Vector2 fp{pos.x - dir * 6 * sc + dir * charge * 40 * sc, pos.y - files * sp * 0.5f - 8 * sc};
            DrawLineEx(fp, {fp.x, fp.y + 12 * sc}, 0.8f * sc, Color{60, 45, 30, 255});
            DrawFlagRL({fp.x, fp.y, 8 * sc, 5 * sc}, c.flag);
        }
    } else if (t.category == UnitCategory::Cavalry) {
        int n = std::max(1, figures / 2);
        int ranks = 2, files = (n + 1) / 2;
        float sp = 6.5f * sc;
        Color horse = t.id == "cuirassiers" ? Color{60, 40, 30, 255} : Color{120, 80, 50, 255};
        for (int i = 0; i < n; ++i) {
            int rank = i % ranks, file = i / ranks;
            float fx = pos.x - dir * rank * sp * 1.4f + dir * charge * 90 * sc, fy = pos.y + (file - files / 2.f) * sp;
            if (routed) { fx -= dir * (20 + 30 * Hash01(seed, i)) * sc; fy += (Hash01(i, seed) - 0.5f) * 30 * sc; }
            float gallop = charge > 0.05f ? std::sin(time * 14 + i) * 0.8f * sc : 0.f;
            DrawEllipse((int)fx, (int)(fy + gallop), 4.2f * sc, 1.9f * sc, horse);
            DrawCircleV({fx + dir * 3.8f * sc, fy - 1.2f * sc + gallop}, 1.2f * sc, horse);
            DrawRectangleRec({fx - 1.f * sc, fy - 3.8f * sc + gallop, 2.2f * sc, 3.f * sc}, uni);
            DrawCircleV({fx + 0.1f * sc, fy - 4.4f * sc + gallop}, 1.0f * sc, t.id == "cuirassiers" ? Color{200, 200, 210, 255} : Color{25, 25, 30, 255});
            if (t.id == "lancers" || t.id == "cossacks")
                DrawLineEx({fx, fy - 2 * sc}, {fx + dir * 7 * sc, fy - 6 * sc}, 0.5f * sc, Color{110, 90, 60, 255});
        }
    } else {
        int guns = std::max(1, (int)std::round(r.strength / 200.f));
        for (int i = 0; i < guns; ++i) {
            float fx = pos.x, fy = pos.y + (i - guns / 2.f) * 13 * sc;
            if (routed) fx -= dir * 15 * sc;
            DrawRectanglePro({fx, fy, 9 * sc, 2.4f * sc}, {4.5f * sc, 1.2f * sc}, 0, Color{40, 40, 44, 255});  // barrel
            DrawCircleV({fx - dir * 1.5f * sc, fy + 1.6f * sc}, 2.0f * sc, Color{100, 70, 40, 255});        // wheel
            DrawCircleLinesV({fx - dir * 1.5f * sc, fy + 1.6f * sc}, 2.0f * sc, Color{50, 35, 20, 255});
            for (int k = 0; k < 3; ++k) {  // crew
                float cx = fx - dir * (6 + k * 3) * sc, cy = fy + (k - 1) * 3 * sc;
                DrawRectangleRec({cx - 1.2f * sc, cy - 2 * sc, 2.4f * sc, 3.6f * sc}, uni);
                DrawRectangleRec({cx - 1.f * sc, cy - 3.2f * sc, 2.f * sc, 1.3f * sc}, Color{20, 20, 24, 255});
            }
        }
    }
}

void BattleScene::Draw(World& w, MapRenderer& mr) {
    if (battle_ < 0) return;
    Battle& b = w.battles[battle_];
    int W = GetScreenWidth(), H = GetScreenHeight();
    field_ = {0, 10, (float)W, (float)H - 250};
    if (!bgReady_ || bg_.texture.width != W || bg_.texture.height != H) BuildBackground(w, mr);
    DrawTextureRec(bg_.texture, {0, 0, (float)W, -(float)H}, {0, 0}, WHITE);

    float dt = GetFrameTime();
    std::mt19937 rng((unsigned)(time_ * 1000));
    std::uniform_real_distribution<float> U(0.f, 1.f);

    // the fallen: one body per 60 casualties
    for (int s = 0; s < 2; ++s) {
        while (shownLosses_[s] + 60 <= b.side[s].losses && bodies_.size() < 1500) {
            shownLosses_[s] += 60;
            CountryId owner = b.side[s].leader;
            float cx = field_.x + field_.width * 0.5f + (s == 0 ? -1 : 1) * field_.width * (0.03f + U(rng) * 0.09f);
            float cy = field_.y + field_.height * (0.12f + U(rng) * 0.76f);
            bodies_.push_back({{cx, cy}, owner >= 0 ? ToColor(w.countries[owner].uniform) : GRAY, U(rng) * 180});
        }
    }
    for (auto& bd : bodies_) {
        DrawRectanglePro({bd.p.x, bd.p.y, 4.f, 2.f}, {2, 1}, bd.rot, Color{bd.c.r, bd.c.g, bd.c.b, 170});
        DrawCircleV({bd.p.x + 1, bd.p.y + 1}, 1.6f, Color{110, 20, 20, 90});
    }

    float phaseT = time_;
    for (int s = 0; s < 2; ++s) {
        BattleSide& S = b.side[s];
        CountryId owner = S.leader;
        auto drawLine = [&](std::vector<RegRef>& refs, int line) {
            int n = (int)refs.size();
            for (int i = 0; i < n; ++i) {
                Regiment* r = w.RegAt(refs[i]);
                if (!r || r->strength < 1) continue;
                auto key = std::make_pair(refs[i].army, refs[i].index);
                RegVis& v = vis_[key];
                v.target = SlotPos(s, line, i, n);
                if (!v.init) { v.pos = v.target; v.pos.x += (s == 0 ? -1 : 1) * 200; v.init = true; }
                v.pos = Vector2Lerp(v.pos, v.target, std::min(1.f, dt * 1.5f));
                // charges in the shock phase
                const UnitType& t = w.unitTypes[r->type];
                float want = 0;
                if (b.active && b.phase == BattlePhase::Shock && line == 0)
                    want = t.category == UnitCategory::Cavalry ? 0.5f + 0.5f * std::sin(phaseT * 1.3f + i) : 0.35f + 0.15f * std::sin(phaseT * 2 + i);
                v.charge += (want - v.charge) * std::min(1.f, dt * 2.f);
                CountryId ro = w.armies[refs[i].army].owner;
                DrawRegiment(w, *r, ro, v.pos, s, phaseT, r->routed, v.charge);
                // volleys and cannon fire
                if (b.active && !r->routed) {
                    bool fire = (b.phase == BattlePhase::Fire && t.category != UnitCategory::Cavalry) ||
                                (b.phase == BattlePhase::Skirmish && (t.category == UnitCategory::Artillery || t.skirmish > 0.6f));
                    float rate = t.category == UnitCategory::Artillery ? 0.7f : (b.phase == BattlePhase::Fire ? 0.9f : 0.5f);
                    if (fire && U(rng) < rate * dt) {
                        float dir = s == 0 ? 1.f : -1.f;
                        float mx = v.pos.x + dir * (t.category == UnitCategory::Artillery ? 8.f : 4.f);
                        int puffs = t.category == UnitCategory::Artillery ? 3 : 6;
                        for (int k = 0; k < puffs; ++k) {
                            float yy = v.pos.y + (U(rng) - 0.5f) * (t.category == UnitCategory::Artillery ? 30 : 40);
                            flashes_.push_back({{mx, yy}, 0.12f});
                            smoke_.push_back({{mx + dir * 4, yy}, {dir * (20 + U(rng) * 25), (U(rng) - 0.5f) * 8}, 4 + U(rng) * 3,
                                              4.f + U(rng) * 3, 7.f, 0.85f + U(rng) * 0.15f});
                        }
                    }
                    if (b.phase == BattlePhase::Shock && line == 0 && v.charge > 0.3f && U(rng) < dt * 3) {
                        float mx = field_.x + field_.width * 0.5f + (U(rng) - 0.5f) * 30;
                        flashes_.push_back({{mx, v.pos.y + (U(rng) - 0.5f) * 30}, 0.08f});
                        smoke_.push_back({{mx, v.pos.y}, {0, -10}, 3, 1.5f, 1.5f, 0.75f});  // dust of the melee
                    }
                }
            }
        };
        drawLine(S.front, 0);
        drawLine(S.back, 1);
        // reserves wait further back in column
        int rn = (int)S.reserve.size();
        for (int i = 0; i < rn && i < 24; ++i) {
            Regiment* r = w.RegAt(S.reserve[i]);
            if (!r || r->strength < 1) continue;
            Vector2 p = SlotPos(s, 2, i % 12, 12);
            p.x += (s == 0 ? -1 : 1) * (i / 12) * field_.width * 0.05f;
            DrawRegiment(w, *r, w.armies[S.reserve[i].army].owner, p, s, phaseT, false, 0);
        }
        (void)owner;
    }
    // smoke on top
    for (auto& sm : smoke_) {
        float a = std::clamp(sm.life / sm.maxLife, 0.f, 1.f);
        unsigned char g = (unsigned char)(225 * sm.shade);
        DrawCircleV(sm.p, sm.r, Color{g, g, (unsigned char)(g * 0.98f), (unsigned char)(120 * a)});
    }
    for (auto& f : flashes_) DrawCircleV(f.p, 3.5f, Color{255, 220, 120, (unsigned char)(255 * std::min(1.f, f.life * 10))});

    // vignette
    DrawRectangleGradientV(0, 0, W, 160, Color{0, 0, 0, 140}, Color{0, 0, 0, 0});
    DrawRectangleGradientV(0, H - 200, W, 200, Color{0, 0, 0, 0}, Color{0, 0, 0, 160});
}

void BattleScene::DrawUI(World& w) {
    if (battle_ < 0) return;
    Battle& b = w.battles[battle_];
    const Province& p = w.provinces[b.province];
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos({io.DisplaySize.x * 0.5f, io.DisplaySize.y - 8}, ImGuiCond_Always, {0.5f, 1});
    ImGui::SetNextWindowSize({std::min(S(1100), io.DisplaySize.x - 40), 0});
    ImGui::Begin("##battlehdr", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    const char* phase = b.phase == BattlePhase::Skirmish ? "Skirmish" : b.phase == BattlePhase::Fire ? "Fire" : "Shock";
    std::string title = "Battle of " + p.name;
    float tw = ImGui::CalcTextSize(title.c_str()).x;
    ImGui::SetCursorPosX((ImGui::GetWindowWidth() - tw) * 0.5f);
    ImGui::TextColored({0.45f, 0.12f, 0.08f, 1}, "%s", title.c_str());
    Season se = w.SeasonAt(b.province);
    char sub[160];
    std::snprintf(sub, sizeof sub, "%s  -  Day %d  -  %s phase  -  frontage %d  -  %s%s", w.terrains[(int)p.terrain].name.c_str(), b.day + 1, phase, b.width,
                  w.SeasonName(), se.snow > 0.3f ? ", snow" : (se.mud > 0.3f ? ", mud" : ""));
    float sw = ImGui::CalcTextSize(sub).x;
    ImGui::SetCursorPosX((ImGui::GetWindowWidth() - sw) * 0.5f);
    ImGui::TextUnformatted(sub);
    ImGui::Separator();
    if (ImGui::BeginTable("sides", 2, ImGuiTableFlags_SizingStretchSame)) {
        for (int s = 0; s < 2; ++s) {
            ImGui::TableNextColumn();
            BattleSide& S = b.side[s];
            const Country& c = w.countries[S.leader];
            float str = w.SideStrength(b, s), mor = w.SideMorale(b, s);
            ImGui::Text("%s  (%s)", c.name.c_str(), s == 0 ? "attacker" : "defender");
            if (S.general >= 0) {
                const General& g = w.generals[S.general];
                ImGui::Text("%s %s   Atk %.1f  Def %.1f", g.fieldMarshal ? "Field Marshal" : "General", g.name.c_str(), g.BattleAttack(), g.BattleDefense());
            } else {
                ImGui::TextDisabled("No commander   Atk %.1f  Def %.1f", General::kNoCommander, General::kNoCommander);
            }
            char buf[64];
            std::snprintf(buf, sizeof buf, "%d / %d men", (int)str, (int)S.startStrength);
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.55f, 0.15f, 0.12f, 1));
            ImGui::ProgressBar(S.startStrength > 0 ? str / S.startStrength : 0, {-1, 0}, buf);
            ImGui::PopStyleColor();
            std::snprintf(buf, sizeof buf, "Morale %.0f%%", mor * 100);
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.25f, 0.45f, 0.2f, 1));
            ImGui::ProgressBar(mor, {-1, 0}, buf);
            ImGui::PopStyleColor();
            int inf = 0, cav = 0, art = 0;
            for (ArmyId a : S.armies)
                for (auto& r : w.armies[a].regiments) {
                    auto cat = w.unitTypes[r.type].category;
                    (cat == UnitCategory::Infantry ? inf : cat == UnitCategory::Cavalry ? cav : art)++;
                }
            ImGui::Text("Losses %d   |   %d inf  %d cav  %d art   |   dice %.0f", (int)S.losses, inf, cav, art, S.dice);
            // nations fighting on this side, and reinforcements on the march
            std::string nations;
            for (ArmyId a : S.armies) {
                const std::string& n = w.countries[w.armies[a].owner].name;
                if (nations.find(n) == std::string::npos) nations += (nations.empty() ? "" : ", ") + n;
            }
            if (nations != c.name) ImGui::TextDisabled("Fighting: %s", nations.c_str());
            for (auto& a : w.armies) {
                if (!a.alive || a.battle != kNone || a.path.empty() || a.path.back() != b.province || a.regiments.empty()) continue;
                if (w.BattleSideFor(a.owner, b) != s) continue;
                float eta = w.EstimateTravelDays(a, b.province);
                if (eta < 0 || eta > 30) continue;
                ImGui::TextColored({0.2f, 0.4f, 0.15f, 1}, "Reinforcements: %s (%s, %d men) in %.0f days", a.name.c_str(), w.countries[a.owner].name.c_str(),
                                   w.ArmyMen(a), std::ceil(std::max(0.f, eta)));
            }
        }
        ImGui::EndTable();
    }
    if (!b.active) {
        const Country& win = w.countries[b.side[std::max(0, b.winner)].leader];
        std::string res = (b.winner >= 0 ? win.adj + " victory!" : std::string("The battle is over."));
        float rw = ImGui::CalcTextSize(res.c_str()).x;
        ImGui::SetCursorPosX((ImGui::GetWindowWidth() - rw) * 0.5f);
        ImGui::TextColored({0.6f, 0.4f, 0.05f, 1}, "%s", res.c_str());
    }
    // our armies that could still join this battle
    if (b.active && !w.observerMode && w.player >= 0) {
        bool first = true;
        for (auto& a : w.armies) {
            if (!a.alive || a.owner != w.player || a.battle != kNone || a.regiments.empty()) continue;
            if (!a.path.empty() && a.path.back() == b.province) continue;   // already on the way
            float eta = 0;
            bool nw = false;
            int side = w.CanJoinBattle(a.id, b.id, &eta, &nw);
            if (side < 0 || eta > 20) continue;
            if (first) { ImGui::Separator(); ImGui::TextUnformatted("Send reinforcements:"); first = false; }
            ImGui::SameLine();
            char lbl[128];
            std::snprintf(lbl, sizeof lbl, "%s%s (%dk, %.0f d)##j%d", nw ? "Join the war: " : "", a.name.c_str(), w.ArmyMen(a) / 1000, std::ceil(eta), a.id);
            if (ImGui::SmallButton(lbl)) w.JoinBattle(a.id, b.id);
            if (ImGui::BeginItemTooltip()) {
                ImGui::Text("March to %s and join the %s side.", p.name.c_str(), w.countries[b.side[side].leader].name.c_str());
                if (nw) ImGui::TextColored({0.6f, 0.15f, 0.1f, 1}, "This declares war on %s.", w.countries[b.side[1 - side].leader].name.c_str());
                ImGui::EndTooltip();
            }
        }
    }
    float bw = 200;
    ImGui::SetCursorPosX((ImGui::GetWindowWidth() - bw) * 0.5f);
    if (ImGui::Button("Return to the map  (Esc)", {bw, 0})) wantClose_ = true;
    ImGui::End();
}

}  // namespace fh
