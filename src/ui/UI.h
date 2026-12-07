#pragma once
// All ImGui based interface panels of Forlon Hope.
#include <string>
#include <vector>

#include "raylib.h"
#include "render/MapRenderer.h"
#include "world/World.h"

struct ImFont;

namespace fh {

enum class Screen { None, Military, Generals, Diplomacy, Wars, Economy, Production, Research, Population, Ledger, Messages, Help };

struct UIState {
    ProvinceId selectedProvince = kNone;
    ProvinceId hoveredProvince = kNone;
    std::vector<ArmyId> selectedArmies;
    CountryId diploTarget = kNone;
    Screen screen = Screen::None;
    MapMode mapMode = MapMode::Political;
    int speed = 2;           // 1..5
    bool paused = true;
    bool wantBattleView = false;
    int battleToOpen = -1;
    // peace negotiation
    bool peaceOpen = false;
    PeaceOffer peace;
    // declare war dialog
    bool declareOpen = false;
    CountryId declareTarget = kNone;
    int declareGoal = 0;
    ProvinceId declareProvince = kNone;
    // regiment selection inside the army panel
    std::vector<int> regSel;
    int recruitProvince = kNone;
    // recruitment window
    bool recruitOpen = false;
    ArmyId recruitTarget = kNone;   // kNone: new regiments wait as a reserve
    bool menuOpen = false;   // in-game menu (Esc)
    bool settingsOpen = false;
    bool quitRequested = false;
    bool returnToMenu = false;
    Vector2 focusRequest{-1, -1};
};

struct Fonts {
    ImFont* body = nullptr;
    ImFont* heading = nullptr;
    ImFont* title = nullptr;
    ImFont* small = nullptr;
};

void ApplyParchmentTheme();
Fonts LoadUIFonts(const std::string& dataDir);

class UI {
public:
    void Init(World* w, MapRenderer* mr, Fonts f) { w_ = w; mr_ = mr; fonts_ = f; }
    void Draw(UIState& st);
    bool PopupActive() const;
    // map tooltip for the hovered province
    void ProvinceTooltip(UIState& st, ProvinceId p);
    // only the full-screen windows (used by the title screen for the help)
    void DrawScreens(UIState& st);

private:
    // frame parts
    void TopBar(UIState& st);
    void MapModeBar(UIState& st);
    void Outliner(UIState& st);
    void ProvincePanel(UIState& st);
    void ArmyPanel(UIState& st);
    void Popups(UIState& st);
    void MessageTicker(UIState& st);
    void InGameMenu(UIState& st);
    // screens
    void MilitaryScreen(UIState& st);
    void GeneralsScreen(UIState& st);
    void DiplomacyScreen(UIState& st);
    void WarsScreen(UIState& st);
    void EconomyScreen(UIState& st);
    void ProductionScreen(UIState& st);
    void ResearchScreen(UIState& st);
    void PopulationScreen(UIState& st);
    void LedgerScreen(UIState& st);
    void MessagesScreen(UIState& st);
    void HelpScreen(UIState& st);
    void PeaceDialog(UIState& st);
    void DeclareWarDialog(UIState& st);
    void RecruitWindow(UIState& st);
    void RecruitCard(UIState& st, int unitType, ProvinceId where, float width);
    void ArmyComposition(const Army* a, ArmyId target);

    // helpers
    bool BeginScreen(const char* title, UIState& st, float w = 900, float h = 640);
    void EndScreen();
    void Flag(const FlagSpec& f, float w, float h);
    void Portrait(const General& g, float size);
    void EvalTooltip(const World::Evaluation& e);
    void GeneralCard(const General& g, UIState& st, bool compact);
    void BattleJoinButtons(UIState& st, const std::vector<ArmyId>& armies);
    CountryId Me() const;

    World* w_ = nullptr;
    MapRenderer* mr_ = nullptr;
    Fonts fonts_;
    // cached marching distances for the recruitment window
    std::vector<std::pair<ProvinceId, float>> recruitProvs_;
    ArmyId recruitProvsFor_ = -2;
    ProvinceId recruitProvsLoc_ = -2;
    int recruitProvsFrame_ = -100000;
};

}  // namespace fh
