// Main loop: window, main menu (scenario & nation selection), camera, input, simulation clock, battle view.
#include "game/Game.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

#include "imgui.h"
#include "raylib.h"
#include "raymath.h"
#include "render/BattleScene.h"
#include "render/MapRenderer.h"
#include "rlImGui.h"
#include "ui/UI.h"
#include "world/World.h"

namespace fh {

enum class Phase { Menu, Playing };

class GameImpl {
public:
    GameImpl(const std::string& dataDir, const GameOptions& opt) : dataDir_(dataDir), opt_(opt) {}
    int Run();

private:
    bool LoadScenario(const std::string& id);
    void StartGame(CountryId player, bool observer);
    void ResetCamera();
    void UpdateCamera(bool mouseFree, bool keysFree);
    void MapInput();
    void Keyboard();
    void Simulate(float dt);
    void DrawMenu();
    void DrawWorld(bool overlays);
    void HandleBattleView();
    void ApplyOpenPanel();

    std::string dataDir_;
    GameOptions opt_;
    std::unique_ptr<World> w_;
    MapRenderer mr_;
    bool mrReady_ = false;
    BattleScene battle_;
    UI ui_;
    UIState st_;
    Fonts fonts_;
    Camera2D cam_{};
    Phase phase_ = Phase::Menu;
    std::vector<ScenarioInfo> scenarios_;
    int scenarioSel_ = 0;
    std::string loadedScenario_;
    std::string loadError_;
    CountryId menuCountry_ = kNone;
    float dayTimer_ = 0, time_ = 0, hoverTime_ = 0;
    ProvinceId lastHover_ = kNone;
    bool dragging_ = false;
    Vector2 dragStart_{};
    bool battleZoomArmed_ = true;
    bool quit_ = false;
};

// ---------------------------------------------------------------------------
bool GameImpl::LoadScenario(const std::string& id) {
    auto w = std::make_unique<World>();
    std::string err;
    if (!w->Load(dataDir_, id, err)) { loadError_ = "Could not load scenario " + id + ": " + err; return false; }
    if (mrReady_) { mr_.Shutdown(); mrReady_ = false; }
    battle_.Close();
    w_ = std::move(w);
    if (!mr_.Init(*w_)) { loadError_ = "Could not initialise the map renderer."; return false; }
    mrReady_ = true;
    w_->onOwnershipChanged = [this](ProvinceId) { mr_.MarkDirty(); };
    ui_.Init(w_.get(), &mr_, fonts_);
    loadedScenario_ = id;
    loadError_.clear();
    menuCountry_ = kNone;
    st_ = UIState{};
    return true;
}

void GameImpl::ResetCamera() {
    cam_.offset = {GetScreenWidth() * 0.5f, GetScreenHeight() * 0.5f};
    cam_.rotation = 0;
    cam_.zoom = std::max(0.4f, std::min(GetScreenWidth() / (float)w_->map.width, GetScreenHeight() / (float)w_->map.height) * 1.6f);
    cam_.target = {w_->map.width * 0.5f, w_->map.height * 0.48f};
}

void GameImpl::StartGame(CountryId player, bool observer) {
    w_->observerMode = observer || player < 0;
    w_->player = w_->observerMode ? kNone : player;
    st_ = UIState{};
    st_.paused = true;
    phase_ = Phase::Playing;
    if (!w_->observerMode) {
        // centre on the capital
        const Country& c = w_->countries[player];
        if (c.capital >= 0) {
            cam_.target = {w_->provinces[c.capital].cityX, w_->provinces[c.capital].cityY};
            cam_.zoom = 1.6f;
        }
        st_.diploTarget = kNone;
    }
    mr_.MarkDirty();
}

// ---------------------------------------------------------------------------
void GameImpl::UpdateCamera(bool mouseFree, bool keysFree) {
    cam_.offset = {GetScreenWidth() * 0.5f, GetScreenHeight() * 0.5f};
    float dt = GetFrameTime();
    if (mouseFree) {
        float wheel = GetMouseWheelMove();
        if (wheel != 0) {
            Vector2 before = GetScreenToWorld2D(GetMousePosition(), cam_);
            cam_.zoom = std::clamp(cam_.zoom * std::pow(1.15f, wheel), 0.4f, 9.f);
            Vector2 after = GetScreenToWorld2D(GetMousePosition(), cam_);
            cam_.target = Vector2Add(cam_.target, Vector2Subtract(before, after));
        }
        if (IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)) {
            Vector2 d = GetMouseDelta();
            cam_.target = Vector2Subtract(cam_.target, Vector2Scale(d, 1.f / cam_.zoom));
        }
    }
    if (keysFree) {
        float sp = 700.f / cam_.zoom * dt * (IsKeyDown(KEY_LEFT_SHIFT) ? 2.5f : 1.f);
        if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) cam_.target.y -= sp;
        if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN)) cam_.target.y += sp;
        if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT)) cam_.target.x -= sp;
        if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) cam_.target.x += sp;
    }
    cam_.target.x = std::clamp(cam_.target.x, 0.f, (float)w_->map.width);
    cam_.target.y = std::clamp(cam_.target.y, 0.f, (float)w_->map.height);
    if (st_.focusRequest.x >= 0) {
        cam_.target = st_.focusRequest;
        cam_.zoom = std::max(cam_.zoom, 2.2f);
        st_.focusRequest = {-1, -1};
    }
}

void GameImpl::MapInput() {
    Vector2 m = GetMousePosition();
    Vector2 wp = GetScreenToWorld2D(m, cam_);
    ProvinceId hov = mr_.ProvinceAt(*w_, wp);
    st_.hoveredProvince = hov;
    CountryId me = w_->observerMode ? kNone : w_->player;

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { dragging_ = true; dragStart_ = m; }
    if (dragging_ && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        dragging_ = false;
        bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
        if (Vector2Distance(dragStart_, m) > 8) {
            // box selection of our own armies
            Rectangle box{std::min(dragStart_.x, m.x), std::min(dragStart_.y, m.y), std::fabs(m.x - dragStart_.x), std::fabs(m.y - dragStart_.y)};
            if (!shift) st_.selectedArmies.clear();
            for (auto& mk : mr_.Markers()) {
                const Army& a = w_->armies[mk.army];
                if ((a.owner == me || w_->observerMode) && CheckCollisionRecs(box, mk.rect) &&
                    std::find(st_.selectedArmies.begin(), st_.selectedArmies.end(), mk.army) == st_.selectedArmies.end())
                    st_.selectedArmies.push_back(mk.army);
            }
            st_.regSel.clear();
        } else {
            ArmyId a = mr_.ArmyAtScreen(m);
            if (a >= 0) {
                if (shift) {
                    auto it = std::find(st_.selectedArmies.begin(), st_.selectedArmies.end(), a);
                    if (it == st_.selectedArmies.end()) st_.selectedArmies.push_back(a);
                    else st_.selectedArmies.erase(it);
                } else {
                    st_.selectedArmies = {a};
                }
                st_.regSel.clear();
                const Army& ar = w_->armies[a];
                if (ar.battle >= 0 && IsKeyDown(KEY_LEFT_CONTROL)) { st_.wantBattleView = true; st_.battleToOpen = ar.battle; }
            } else {
                st_.selectedArmies.clear();
                st_.regSel.clear();
                st_.selectedProvince = hov;
                if (hov >= 0 && w_->provinces[hov].owner >= 0 && w_->provinces[hov].owner != me) st_.diploTarget = w_->provinces[hov].owner;
            }
        }
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && hov >= 0) {
        for (ArmyId a : st_.selectedArmies) {
            const Army& ar = w_->armies[a];
            if (ar.alive && (ar.owner == me || w_->observerMode)) w_->MoveArmy(a, hov);
        }
    }
}

static const Screen kFScreens[11] = {Screen::Military, Screen::Generals, Screen::Diplomacy, Screen::Wars, Screen::Economy, Screen::Production,
                                     Screen::Research, Screen::Population, Screen::Ledger, Screen::Messages, Screen::Help};

void GameImpl::Keyboard() {
    if (IsKeyPressed(KEY_SPACE)) st_.paused = !st_.paused;
    for (int i = 0; i < 5; ++i)
        if (IsKeyPressed((KeyboardKey)(KEY_ONE + i))) { st_.speed = i + 1; }
    if (IsKeyPressed(KEY_EQUAL) || IsKeyPressed(KEY_KP_ADD)) st_.speed = std::min(5, st_.speed + 1);
    if (IsKeyPressed(KEY_MINUS) || IsKeyPressed(KEY_KP_SUBTRACT)) st_.speed = std::max(1, st_.speed - 1);
    for (int i = 0; i < 11; ++i)
        if (IsKeyPressed((KeyboardKey)(KEY_F1 + i))) st_.screen = st_.screen == kFScreens[i] ? Screen::None : kFScreens[i];
    int mm = (int)st_.mapMode, n = (int)MapMode::Count;
    if (IsKeyPressed(KEY_E)) st_.mapMode = (MapMode)((mm + 1) % n);
    if (IsKeyPressed(KEY_Q)) st_.mapMode = (MapMode)((mm + n - 1) % n);
    if (IsKeyPressed(KEY_ESCAPE)) {
        if (st_.declareOpen) st_.declareOpen = false;
        else if (st_.peaceOpen) st_.peaceOpen = false;
        else if (st_.screen != Screen::None) st_.screen = Screen::None;
        else if (!st_.selectedArmies.empty() || st_.selectedProvince >= 0) { st_.selectedArmies.clear(); st_.selectedProvince = kNone; }
        else st_.menuOpen = !st_.menuOpen;
    }
}

void GameImpl::Simulate(float dt) {
    if (st_.paused || st_.menuOpen || ui_.PopupActive()) return;
    static const float kSecondsPerDay[6] = {0, 1.0f, 0.5f, 0.22f, 0.08f, 0.0f};
    if (st_.speed >= 5) {
        // as fast as the machine allows, but keep the frame responsive
        double start = GetTime();
        for (int i = 0; i < 6 && GetTime() - start < 0.02; ++i) {
            w_->AdvanceDay();
            if (ui_.PopupActive()) break;
        }
        return;
    }
    dayTimer_ += dt;
    float spd = kSecondsPerDay[st_.speed];
    int guard = 0;
    while (dayTimer_ >= spd && guard++ < 4) {
        dayTimer_ -= spd;
        w_->AdvanceDay();
        if (ui_.PopupActive()) { dayTimer_ = 0; break; }
    }
    if (guard >= 4) dayTimer_ = 0;
}

// ---------------------------------------------------------------------------
void GameImpl::DrawWorld(bool overlays) {
    BeginMode2D(cam_);
    mr_.Draw(*w_, cam_, st_.mapMode, st_.hoveredProvince, st_.selectedProvince, st_.selectedArmies, time_);
    EndMode2D();
    if (overlays) mr_.DrawOverlays(*w_, cam_, st_.selectedArmies, time_);
    if (dragging_ && phase_ == Phase::Playing) {
        Vector2 m = GetMousePosition();
        if (Vector2Distance(dragStart_, m) > 8) {
            Rectangle box{std::min(dragStart_.x, m.x), std::min(dragStart_.y, m.y), std::fabs(m.x - dragStart_.x), std::fabs(m.y - dragStart_.y)};
            DrawRectangleRec(box, {250, 230, 160, 40});
            DrawRectangleLinesEx(box, 1.5f, {250, 230, 160, 220});
        }
    }
}

void GameImpl::HandleBattleView() {
    if (battle_.IsOpen()) {
        int id = battle_.BattleId();
        if (battle_.WantsClose() || id >= (int)w_->battles.size()) {
            ProvinceId p = id < (int)w_->battles.size() ? w_->battles[id].province : kNone;
            battle_.Close();
            battleZoomArmed_ = false;
            if (p >= 0) { cam_.target = {w_->provinces[p].cityX, w_->provinces[p].cityY}; }
            cam_.zoom = std::min(cam_.zoom, 5.0f);
        }
        return;
    }
    if (st_.wantBattleView) {
        st_.wantBattleView = false;
        if (st_.battleToOpen >= 0 && st_.battleToOpen < (int)w_->battles.size() && w_->battles[st_.battleToOpen].active) {
            battle_.Open(*w_, st_.battleToOpen);
            return;
        }
    }
    // zooming deep into the landscape over a battle opens the close-up view
    if (cam_.zoom < 6.0f) battleZoomArmed_ = true;
    if (cam_.zoom >= 7.0f && battleZoomArmed_) {
        float best = 1e9f;
        int pick = -1;
        for (auto& b : w_->battles) {
            if (!b.active) continue;
            const Province& p = w_->provinces[b.province];
            float d = Vector2Distance({p.cityX, p.cityY}, cam_.target);
            if (d < best) { best = d; pick = b.id; }
        }
        if (pick >= 0 && best * cam_.zoom < GetScreenHeight() * 0.35f) {
            battle_.Open(*w_, pick);
            battleZoomArmed_ = false;
        }
    }
}

// ---------------------------------------------------------------------------
void GameImpl::DrawMenu() {
    ImGuiIO& io = ImGui::GetIO();
    // title
    ImGui::SetNextWindowPos({io.DisplaySize.x * 0.5f, 24}, ImGuiCond_Always, {0.5f, 0});
    ImGui::SetNextWindowBgAlpha(0.88f);
    ImGui::Begin("##title", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PushFont(fonts_.title, 44);
    ImGui::TextColored({0.45f, 0.13f, 0.09f, 1}, "FORLON HOPE");
    ImGui::PopFont();
    ImGui::TextDisabled("A grand strategy game of the Napoleonic age");
    ImGui::End();

    ImGui::SetNextWindowPos({24, 140}, ImGuiCond_Always);
    ImGui::SetNextWindowSize({420, io.DisplaySize.y - 170}, ImGuiCond_Always);
    ImGui::Begin("Start a new game", nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PushFont(fonts_.heading, 0);
    ImGui::TextUnformatted("Start date");
    ImGui::PopFont();
    for (int i = 0; i < (int)scenarios_.size(); ++i) {
        const ScenarioInfo& s = scenarios_[i];
        bool sel = loadedScenario_ == s.id;
        char lbl[160];
        std::snprintf(lbl, sizeof lbl, "%s  -  %s", s.start.ToString().c_str(), s.name.c_str());
        if (ImGui::Selectable(lbl, sel) && !sel) { scenarioSel_ = i; LoadScenario(s.id); }
        if (sel && !s.description.empty()) {
            ImGui::PushTextWrapPos(0);
            ImGui::TextDisabled("%s", s.description.c_str());
            ImGui::PopTextWrapPos();
        }
    }
    if (!loadError_.empty()) ImGui::TextColored({0.7f, 0.1f, 0.1f, 1}, "%s", loadError_.c_str());
    ImGui::Separator();
    ImGui::PushFont(fonts_.heading, 0);
    ImGui::TextUnformatted("Choose your nation");
    ImGui::PopFont();
    ImGui::TextDisabled("Click a country on the map or pick one below.");
    if (w_) {
        ImGui::BeginChild("nations", {0, -150}, ImGuiChildFlags_Borders);
        for (int rank = 0; rank <= 2; ++rank) {
            ImGui::TextDisabled("%s", rank == 0 ? "Great Powers" : rank == 1 ? "Major Powers" : "Minor Powers");
            std::vector<CountryId> ids;
            for (auto& c : w_->countries) if (c.alive && c.rank == rank) ids.push_back(c.id);
            std::sort(ids.begin(), ids.end(), [&](CountryId a, CountryId b) { return w_->countries[a].name < w_->countries[b].name; });
            for (CountryId id : ids) {
                const Country& c = w_->countries[id];
                ImVec2 p = ImGui::GetCursorScreenPos();
                ImDrawList* dl = ImGui::GetWindowDrawList();
                dl->AddRectFilled({p.x, p.y + 3}, {p.x + 22, p.y + 17}, IM_COL32(c.color.r, c.color.g, c.color.b, 255));
                dl->AddRect({p.x, p.y + 3}, {p.x + 22, p.y + 17}, IM_COL32(60, 40, 20, 255));
                ImGui::Dummy({26, 18});
                ImGui::SameLine();
                if (ImGui::Selectable((c.name + "##n" + std::to_string(id)).c_str(), menuCountry_ == id)) {
                    menuCountry_ = id;
                    if (c.capital >= 0) cam_.target = {w_->provinces[c.capital].cityX, w_->provinces[c.capital].cityY};
                }
            }
        }
        ImGui::EndChild();
        if (menuCountry_ >= 0) {
            const Country& c = w_->countries[menuCountry_];
            double men = 0;
            for (auto& a : w_->armies) if (a.alive && a.owner == c.id) men += w_->ArmyMen(a);
            ImGui::Text("%s  (%s)", c.name.c_str(), c.government.c_str());
            ImGui::Text("Population %.1fM, %d provinces, %.0fk soldiers, %d generals", c.population / 1e6, w_->CountryProvinceCount(c.id), men / 1000, (int)c.generals.size());
        } else {
            ImGui::TextDisabled("No nation selected");
            ImGui::NewLine();
        }
        ImGui::BeginDisabled(menuCountry_ < 0);
        if (ImGui::Button("Play", {180, 36})) StartGame(menuCountry_, false);
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Observe (AI only)", {180, 36})) StartGame(kNone, true);
    }
    if (ImGui::Button("Quit", {180, 0})) quit_ = true;
    ImGui::End();
}

void GameImpl::ApplyOpenPanel() {
    const std::string& p = opt_.openPanel;
    static const char* names[11] = {"military", "generals", "diplomacy", "wars", "economy", "production", "research", "population", "ledger", "messages", "help"};
    for (int i = 0; i < 11; ++i)
        if (p == names[i]) st_.screen = kFScreens[i];
    if (p == "battle") {
        // fast-forward until a battle with at least a few thousand men per side is being fought
        for (int d = 0; d < 400 && !st_.wantBattleView; ++d) {
            for (auto& b : w_->battles)
                if (b.active && b.side[0].startStrength > 4000 && b.side[1].startStrength > 4000 && b.day >= 1) {
                    st_.wantBattleView = true;
                    st_.battleToOpen = b.id;
                    break;
                }
            if (st_.wantBattleView) break;
            w_->AdvanceDay();
            while (!w_->popups.empty()) {
                auto pop = std::move(w_->popups.front());
                w_->popups.pop_front();
                if (pop.onChoice) pop.onChoice(0);
            }
        }
        mr_.MarkDirty();
    }
    if (p == "menu") st_.menuOpen = true;
    if (p == "diplomacy")
        for (auto& c : w_->countries)
            if (c.alive && c.rank == 0 && c.id != w_->player) { st_.diploTarget = c.id; break; }
    if (p == "army") {
        for (auto& a : w_->armies)
            if (a.alive && a.owner == w_->player && !a.regiments.empty()) { st_.selectedArmies = {a.id}; break; }
    }
    if (p == "province" && w_->player >= 0) st_.selectedProvince = w_->countries[w_->player].capital;
    if (p == "peace") {
        for (auto& wr : w_->wars)
            if (wr.active && wr.SideOf(w_->player) >= 0) {
                st_.peaceOpen = true;
                st_.peace = PeaceOffer{};
                st_.peace.warId = wr.id;
                st_.peace.from = w_->player;
                st_.peace.to = wr.Leader(1 - wr.SideOf(w_->player));
                st_.peace.fromIsWinner = true;
                break;
            }
    }
}

// ---------------------------------------------------------------------------
int GameImpl::Run() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
    InitWindow(opt_.width, opt_.height, "Forlon Hope");
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);

    rlImGuiBeginInitImGui();
    ImGui::GetIO().IniFilename = nullptr;
    fonts_ = LoadUIFonts(dataDir_);
    ApplyParchmentTheme();
    rlImGuiEndInitImGui();

    scenarios_ = World::ListScenarios(dataDir_);
    std::string first = opt_.scenario;
    if (first.empty()) first = scenarios_.empty() ? "1805" : scenarios_.front().id;
    for (int i = 0; i < (int)scenarios_.size(); ++i) if (scenarios_[i].id == first) scenarioSel_ = i;
    if (!LoadScenario(first)) {
        std::fprintf(stderr, "%s\n", loadError_.c_str());
        rlImGuiShutdown();
        CloseWindow();
        return 1;
    }
    ResetCamera();

    if (!opt_.autoCountry.empty()) {
        int id = w_->CountryByTag(opt_.autoCountry);
        StartGame(id, id < 0);
        for (int d = 0; d < opt_.skipDays; ++d) {
            w_->AdvanceDay();
            while (!w_->popups.empty()) {
                auto pop = std::move(w_->popups.front());
                w_->popups.pop_front();
                if (pop.onChoice) pop.onChoice(0);
            }
        }
        mr_.MarkDirty();
        ApplyOpenPanel();
    }
    if (opt_.camZoom > 0) { cam_.target = {opt_.camX, opt_.camY}; cam_.zoom = opt_.camZoom; }

    int frames = 0;
    int exitAfter = opt_.exitAfterFrames > 0 ? opt_.exitAfterFrames : (opt_.screenshotPath.empty() ? 0 : 30);
    while (!WindowShouldClose() && !quit_) {
        float dt = GetFrameTime();
        time_ += dt;
        ImGuiIO& io = ImGui::GetIO();
        bool mouseFree = !io.WantCaptureMouse;
        bool keysFree = !io.WantCaptureKeyboard;

        if (phase_ == Phase::Menu) {
            UpdateCamera(mouseFree, keysFree);
            Vector2 wp = GetScreenToWorld2D(GetMousePosition(), cam_);
            ProvinceId hov = mouseFree ? mr_.ProvinceAt(*w_, wp) : kNone;
            st_.hoveredProvince = hov;
            if (mouseFree && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && hov >= 0 && w_->provinces[hov].owner >= 0) menuCountry_ = w_->provinces[hov].owner;
            st_.selectedProvince = menuCountry_ >= 0 && w_->countries[menuCountry_].capital >= 0 ? w_->countries[menuCountry_].capital : kNone;

            BeginDrawing();
            ClearBackground({38, 56, 78, 255});
            DrawWorld(false);
            rlImGuiBegin();
            DrawMenu();
            if (hov >= 0 && w_->provinces[hov].owner >= 0) {
                ImGui::BeginTooltip();
                ImGui::TextUnformatted(w_->countries[w_->provinces[hov].owner].name.c_str());
                ImGui::TextDisabled("%s", w_->provinces[hov].name.c_str());
                ImGui::EndTooltip();
            }
            rlImGuiEnd();
        } else {
            HandleBattleView();
            bool inBattle = battle_.IsOpen();
            if (inBattle) {
                battle_.Update(*w_, dt);
                if (keysFree && IsKeyPressed(KEY_SPACE)) st_.paused = !st_.paused;
                if (keysFree && IsKeyPressed(KEY_ESCAPE)) { battle_.Close(); battleZoomArmed_ = false; cam_.zoom = std::min(cam_.zoom, 5.f); inBattle = false; }
                for (int i = 0; i < 5; ++i) if (keysFree && IsKeyPressed((KeyboardKey)(KEY_ONE + i))) st_.speed = i + 1;
                if (mouseFree && GetMouseWheelMove() < 0) { battle_.Close(); battleZoomArmed_ = false; cam_.zoom = 5.f; inBattle = false; }
            } else {
                UpdateCamera(mouseFree, keysFree);
                if (keysFree) Keyboard();
                if (mouseFree && !ui_.PopupActive()) MapInput();
                else { st_.hoveredProvince = kNone; if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) dragging_ = false; }
            }
            Simulate(dt);
            // drop selections of armies that no longer exist
            st_.selectedArmies.erase(std::remove_if(st_.selectedArmies.begin(), st_.selectedArmies.end(),
                                                    [&](ArmyId a) { return a < 0 || a >= (int)w_->armies.size() || !w_->armies[a].alive; }),
                                     st_.selectedArmies.end());
            if (st_.hoveredProvince != lastHover_) { lastHover_ = st_.hoveredProvince; hoverTime_ = 0; }
            hoverTime_ += dt;

            BeginDrawing();
            ClearBackground({38, 56, 78, 255});
            if (inBattle) battle_.Draw(*w_, mr_);
            else DrawWorld(true);
            rlImGuiBegin();
            if (inBattle) battle_.DrawUI(*w_);
            else {
                ui_.Draw(st_);
                if (st_.hoveredProvince >= 0 && hoverTime_ > 0.35f && !dragging_) ui_.ProvinceTooltip(st_, st_.hoveredProvince);
            }
            rlImGuiEnd();
            if (st_.quitRequested) quit_ = true;
            if (st_.returnToMenu) {
                std::string id = loadedScenario_;
                phase_ = Phase::Menu;
                LoadScenario(id);
                ResetCamera();
            }
        }
        ++frames;
        if (!opt_.screenshotPath.empty() && frames == exitAfter) {
            Image img = LoadImageFromScreen();
            ExportImage(img, opt_.screenshotPath.c_str());
            UnloadImage(img);
        }
        EndDrawing();
        if (exitAfter > 0 && frames >= exitAfter) break;
    }
    battle_.Close();
    if (mrReady_) mr_.Shutdown();
    rlImGuiShutdown();
    CloseWindow();
    return 0;
}

// ---------------------------------------------------------------------------
Game::Game(const std::string& dataDir, const GameOptions& opt) : impl_(std::make_unique<GameImpl>(dataDir, opt)) {}
Game::~Game() = default;
int Game::Run() { return impl_->Run(); }

}  // namespace fh
