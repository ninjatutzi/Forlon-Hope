#pragma once
// The close-up battle view: a living diorama of a battle in progress.
#include <map>
#include <vector>

#include "raylib.h"
#include "world/World.h"

namespace fh {

class MapRenderer;

class BattleScene {
public:
    void Open(World& w, int battleId);
    void Close();
    bool IsOpen() const { return battle_ >= 0; }
    int BattleId() const { return battle_; }
    void Update(World& w, float dt);
    void Draw(World& w, MapRenderer& mr);   // full screen, call between BeginDrawing/EndDrawing
    void DrawUI(World& w);                  // ImGui overlay
    bool WantsClose() const { return wantClose_; }

private:
    struct Smoke { Vector2 p, v; float r, life, maxLife, shade; };
    struct Flash { Vector2 p; float life; };
    struct Body { Vector2 p; Color c; float rot; };
    struct RegVis { Vector2 pos{}, target{}; bool init = false; float charge = 0; };

    void BuildBackground(World& w, MapRenderer& mr);
    void DrawRegiment(World& w, const Regiment& r, CountryId owner, Vector2 pos, int side, float time, bool routed, float charge);
    Vector2 SlotPos(int side, int line, int i, int n) const;

    int battle_ = -1;
    RenderTexture2D bg_{};
    bool bgReady_ = false;
    float time_ = 0, nextVolley_[2] = {0, 0};
    std::vector<Smoke> smoke_;
    std::vector<Flash> flashes_;
    std::vector<Body> bodies_;
    std::map<std::pair<int, int>, RegVis> vis_;
    float shownLosses_[2] = {0, 0};
    int lastPhase_ = -1;
    bool wantClose_ = false;
    float endTimer_ = 0;
    Rectangle field_{};
};

}  // namespace fh
