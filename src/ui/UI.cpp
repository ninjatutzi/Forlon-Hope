// Main interface: theme, top bar, outliner, province & army panels, popups and tooltips.
#include "ui/UI.h"
#include "ui/Icons.h"
#include "ui/Settings.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "imgui.h"

namespace fh {

static ImVec4 Col(int r, int g, int b, float a = 1.f) { return ImVec4(r / 255.f, g / 255.f, b / 255.f, a); }
static ImU32 U32(Color3 c, int a = 255) { return IM_COL32(c.r, c.g, c.b, a); }

void ApplyParchmentTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 3;
    s.FrameRounding = 2;
    s.GrabRounding = 2;
    s.TabRounding = 2;
    s.WindowBorderSize = 1.5f;
    s.FrameBorderSize = 1;
    s.WindowPadding = {12, 10};
    s.FramePadding = {8, 4};
    s.ItemSpacing = {8, 6};
    s.ScrollbarSize = 14;
    ImVec4* c = s.Colors;
    c[ImGuiCol_Text] = Col(45, 30, 18);
    c[ImGuiCol_TextDisabled] = Col(120, 100, 80);
    c[ImGuiCol_WindowBg] = Col(238, 226, 196, 0.97f);
    c[ImGuiCol_ChildBg] = Col(228, 214, 180, 0.6f);
    c[ImGuiCol_PopupBg] = Col(242, 232, 206, 0.98f);
    c[ImGuiCol_Border] = Col(120, 84, 48, 0.9f);
    c[ImGuiCol_FrameBg] = Col(222, 204, 166);
    c[ImGuiCol_FrameBgHovered] = Col(232, 214, 172);
    c[ImGuiCol_FrameBgActive] = Col(212, 190, 146);
    c[ImGuiCol_TitleBg] = Col(110, 38, 28);
    c[ImGuiCol_TitleBgActive] = Col(130, 44, 32);
    c[ImGuiCol_TitleBgCollapsed] = Col(110, 38, 28, 0.8f);
    c[ImGuiCol_MenuBarBg] = Col(214, 196, 158);
    c[ImGuiCol_ScrollbarBg] = Col(220, 204, 170);
    c[ImGuiCol_ScrollbarGrab] = Col(160, 124, 84);
    c[ImGuiCol_ScrollbarGrabHovered] = Col(140, 104, 66);
    c[ImGuiCol_ScrollbarGrabActive] = Col(120, 84, 48);
    c[ImGuiCol_CheckMark] = Col(130, 44, 32);
    c[ImGuiCol_SliderGrab] = Col(130, 60, 40);
    c[ImGuiCol_SliderGrabActive] = Col(150, 50, 30);
    c[ImGuiCol_Button] = Col(196, 164, 112);
    c[ImGuiCol_ButtonHovered] = Col(214, 180, 120);
    c[ImGuiCol_ButtonActive] = Col(170, 132, 84);
    c[ImGuiCol_Header] = Col(200, 170, 120, 0.8f);
    c[ImGuiCol_HeaderHovered] = Col(214, 184, 130);
    c[ImGuiCol_HeaderActive] = Col(184, 150, 100);
    c[ImGuiCol_Separator] = Col(150, 110, 70, 0.8f);
    c[ImGuiCol_Tab] = Col(200, 170, 120);
    c[ImGuiCol_TabHovered] = Col(220, 190, 136);
    c[ImGuiCol_TabSelected] = Col(236, 214, 168);
    c[ImGuiCol_TableHeaderBg] = Col(206, 180, 132);
    c[ImGuiCol_TableBorderStrong] = Col(140, 104, 66);
    c[ImGuiCol_TableBorderLight] = Col(180, 150, 110);
    c[ImGuiCol_TableRowBg] = Col(0, 0, 0, 0);
    c[ImGuiCol_TableRowBgAlt] = Col(120, 80, 40, 0.07f);
    c[ImGuiCol_PlotHistogram] = Col(150, 60, 40);
    c[ImGuiCol_PlotLines] = Col(120, 50, 30);
    c[ImGuiCol_ModalWindowDimBg] = Col(20, 10, 0, 0.45f);
    c[ImGuiCol_NavCursor] = Col(130, 44, 32);
}

Fonts LoadUIFonts(const std::string& dataDir) {
    ImGuiIO& io = ImGui::GetIO();
    Fonts f;
    std::string fd = dataDir + "/assets/fonts/";
    ImFontConfig cfg;
    cfg.OversampleH = 2;
    f.body = io.Fonts->AddFontFromFileTTF((fd + "EBGaramond.ttf").c_str(), 19.f, &cfg);
    f.small = io.Fonts->AddFontFromFileTTF((fd + "EBGaramond.ttf").c_str(), 16.f, &cfg);
    f.heading = io.Fonts->AddFontFromFileTTF((fd + "Cinzel.ttf").c_str(), 20.f, &cfg);
    f.title = io.Fonts->AddFontFromFileTTF((fd + "Cinzel.ttf").c_str(), 30.f, &cfg);
    if (!f.body) f.body = io.Fonts->AddFontDefault();
    if (!f.small) f.small = f.body;
    if (!f.heading) f.heading = f.body;
    if (!f.title) f.title = f.heading;
    io.FontDefault = f.body;
    return f;
}

CountryId UI::Me() const { return w_->observerMode ? kNone : w_->player; }

void UI::Flag(const FlagSpec& f, float wdt, float hgt) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    auto C = [&](int i) { return f.colors.empty() ? IM_COL32_WHITE : U32(f.colors[std::min<int>(i, (int)f.colors.size() - 1)]); };
    auto R = [&](float x0, float y0, float x1, float y1, ImU32 c) { dl->AddRectFilled({p.x + x0 * wdt, p.y + y0 * hgt}, {p.x + x1 * wdt, p.y + y1 * hgt}, c); };
    const std::string& t = f.type;
    if (t == "v3") { R(0, 0, 0.34f, 1, C(0)); R(0.33f, 0, 0.67f, 1, C(1)); R(0.66f, 0, 1, 1, C(2)); }
    else if (t == "v2") { R(0, 0, 0.5f, 1, C(0)); R(0.5f, 0, 1, 1, C(1)); }
    else if (t == "h3") { R(0, 0, 1, 0.34f, C(0)); R(0, 0.33f, 1, 0.67f, C(1)); R(0, 0.66f, 1, 1, C(2)); }
    else if (t == "h2") { R(0, 0, 1, 0.5f, C(0)); R(0, 0.5f, 1, 1, C(1)); }
    else if (t == "nordic") { R(0, 0, 1, 1, C(0)); R(0.3f, 0, 0.44f, 1, C(1)); R(0, 0.42f, 1, 0.58f, C(1)); }
    else if (t == "cross") { R(0, 0, 1, 1, C(0)); R(0.43f, 0, 0.57f, 1, C(1)); R(0, 0.4f, 1, 0.6f, C(1)); }
    else if (t == "swiss") { R(0, 0, 1, 1, C(0)); R(0.42f, 0.2f, 0.58f, 0.8f, C(1)); R(0.28f, 0.4f, 0.72f, 0.6f, C(1)); }
    else if (t == "union") {
        R(0, 0, 1, 1, C(0));
        dl->AddLine(p, {p.x + wdt, p.y + hgt}, C(1), hgt * 0.2f);
        dl->AddLine({p.x, p.y + hgt}, {p.x + wdt, p.y}, C(1), hgt * 0.2f);
        dl->AddLine(p, {p.x + wdt, p.y + hgt}, C(2), hgt * 0.07f);
        dl->AddLine({p.x, p.y + hgt}, {p.x + wdt, p.y}, C(2), hgt * 0.07f);
        R(0.4f, 0, 0.6f, 1, C(1)); R(0, 0.35f, 1, 0.65f, C(1)); R(0.45f, 0, 0.55f, 1, C(2)); R(0, 0.42f, 1, 0.58f, C(2));
    } else if (t == "crescent") {
        R(0, 0, 1, 1, C(0));
        dl->AddCircleFilled({p.x + wdt * 0.45f, p.y + hgt * 0.5f}, hgt * 0.3f, C(1));
        dl->AddCircleFilled({p.x + wdt * 0.45f + hgt * 0.09f, p.y + hgt * 0.5f}, hgt * 0.25f, C(0));
    } else if (t == "lozenge") {
        for (int y = 0; y < 4; ++y)
            for (int x = 0; x < 6; ++x) R(x / 6.f, y / 4.f, (x + 1) / 6.f, (y + 1) / 4.f, ((x + y) % 2) ? C(1) : C(0));
    } else {
        R(0, 0, 1, 1, C(0));
        if (f.colors.size() > 1) dl->AddCircleFilled({p.x + wdt / 2, p.y + hgt / 2}, hgt * 0.25f, C(1));
    }
    dl->AddRect(p, {p.x + wdt, p.y + hgt}, IM_COL32(40, 25, 15, 220));
    ImGui::Dummy({wdt, hgt});
}

// procedural portrait: face, hair, bicorne and uniform collar coloured like the army
void UI::Portrait(const General& g, float size) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    uint32_t h = (uint32_t)g.portraitSeed * 2654435761u;
    auto rnd = [&](int n) { h = h * 1103515245u + 12345u; return (int)((h >> 16) % (uint32_t)n); };
    Color3 uni = w_->countries[g.country].uniform;
    dl->AddRectFilled(p, {p.x + size, p.y + size}, IM_COL32(210, 192, 150, 255), 3);
    float cx = p.x + size / 2, cy = p.y + size * 0.48f;
    // shoulders & coat
    dl->AddRectFilled({p.x + size * 0.12f, p.y + size * 0.74f}, {p.x + size * 0.88f, p.y + size}, U32(uni), 6);
    dl->AddRectFilled({cx - size * 0.1f, p.y + size * 0.72f}, {cx + size * 0.1f, p.y + size}, IM_COL32(235, 230, 220, 255));
    if (g.fieldMarshal || g.attack + g.defense > 7) {  // epaulettes
        dl->AddRectFilled({p.x + size * 0.12f, p.y + size * 0.74f}, {p.x + size * 0.3f, p.y + size * 0.8f}, IM_COL32(220, 180, 60, 255), 2);
        dl->AddRectFilled({p.x + size * 0.7f, p.y + size * 0.74f}, {p.x + size * 0.88f, p.y + size * 0.8f}, IM_COL32(220, 180, 60, 255), 2);
    }
    static const ImU32 skins[] = {IM_COL32(236, 200, 170, 255), IM_COL32(222, 184, 150, 255), IM_COL32(200, 160, 120, 255), IM_COL32(244, 210, 186, 255)};
    static const ImU32 hairs[] = {IM_COL32(60, 40, 25, 255), IM_COL32(110, 80, 50, 255), IM_COL32(200, 200, 200, 255), IM_COL32(30, 25, 20, 255), IM_COL32(150, 110, 70, 255)};
    ImU32 skin = skins[rnd(4)], hair = hairs[rnd(5)];
    dl->AddRectFilled({cx - size * 0.07f, cy + size * 0.12f}, {cx + size * 0.07f, cy + size * 0.28f}, skin);  // neck
    dl->AddCircleFilled({cx, cy}, size * 0.2f, skin);
    dl->AddCircleFilled({cx - size * 0.19f, cy + size * 0.02f}, size * 0.06f, hair);  // side hair
    dl->AddCircleFilled({cx + size * 0.19f, cy + size * 0.02f}, size * 0.06f, hair);
    dl->AddCircleFilled({cx - size * 0.07f, cy - size * 0.02f}, size * 0.022f, IM_COL32(40, 30, 25, 255));
    dl->AddCircleFilled({cx + size * 0.07f, cy - size * 0.02f}, size * 0.022f, IM_COL32(40, 30, 25, 255));
    dl->AddLine({cx - size * 0.05f, cy + size * 0.1f}, {cx + size * 0.05f, cy + size * 0.1f}, IM_COL32(140, 70, 60, 255), 1.5f);
    if (rnd(3) == 0) dl->AddRectFilled({cx - size * 0.08f, cy + size * 0.05f}, {cx + size * 0.08f, cy + size * 0.08f}, hair);  // moustache
    // bicorne
    ImVec2 hat[3] = {{cx - size * 0.32f, cy - size * 0.12f}, {cx + size * 0.32f, cy - size * 0.12f}, {cx, cy - size * 0.38f}};
    dl->AddTriangleFilled(hat[0], hat[1], hat[2], IM_COL32(25, 22, 22, 255));
    dl->AddCircleFilled({cx + size * 0.12f, cy - size * 0.2f}, size * 0.04f, U32(w_->countries[g.country].flag.colors.empty() ? uni : w_->countries[g.country].flag.colors[0]));
    if (g.fieldMarshal) dl->AddText({p.x + 3, p.y + 1}, IM_COL32(180, 120, 20, 255), "FM");
    dl->AddRect(p, {p.x + size, p.y + size}, IM_COL32(110, 70, 40, 255), 3);
    ImGui::Dummy({size, size});
}

void UI::EvalTooltip(const World::Evaluation& e) {
    if (!ImGui::BeginItemTooltip()) return;
    ImGui::TextColored(e.accept ? Col(40, 120, 40) : Col(160, 40, 30), "%s (%+.0f)", e.accept ? "They would accept" : "They would refuse", e.score);
    ImGui::Separator();
    for (auto& [k, v] : e.reasons) ImGui::TextColored(v >= 0 ? Col(40, 110, 40) : Col(150, 40, 30), "%+5.0f  %s", v, k.c_str());
    ImGui::EndTooltip();
}

bool UI::PopupActive() const { return !w_->popups.empty(); }

bool UI::BeginScreen(const char* title, UIState& st, float wdt, float hgt) {
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos({io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f + S(20)}, ImGuiCond_Appearing, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({std::min(S(wdt), io.DisplaySize.x - 40), std::min(S(hgt), io.DisplaySize.y - S(120))}, ImGuiCond_Appearing);
    bool open = true;
    ImGui::PushFont(fonts_.heading, 0);
    bool vis = ImGui::Begin(title, &open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopFont();
    if (!open) st.screen = Screen::None;
    return vis;
}
void UI::EndScreen() { ImGui::End(); }

// ---------------------------------------------------------------------------
void UI::Draw(UIState& st) {
    TopBar(st);
    MapModeBar(st);
    Outliner(st);
    if (!st.selectedArmies.empty()) ArmyPanel(st);
    else if (st.selectedProvince >= 0) ProvincePanel(st);
    MessageTicker(st);
    DrawScreens(st);
    if (st.peaceOpen) PeaceDialog(st);
    if (st.declareOpen) DeclareWarDialog(st);
    if (st.menuOpen) InGameMenu(st);
    if (st.settingsOpen) st.settingsOpen = DrawSettingsWindow();
    if (st.recruitOpen) RecruitWindow(st);
    Popups(st);
}

void UI::DrawScreens(UIState& st) {
    switch (st.screen) {
        case Screen::Military: MilitaryScreen(st); break;
        case Screen::Generals: GeneralsScreen(st); break;
        case Screen::Diplomacy: DiplomacyScreen(st); break;
        case Screen::Wars: WarsScreen(st); break;
        case Screen::Economy: EconomyScreen(st); break;
        case Screen::Production: ProductionScreen(st); break;
        case Screen::Research: ResearchScreen(st); break;
        case Screen::Population: PopulationScreen(st); break;
        case Screen::Ledger: LedgerScreen(st); break;
        case Screen::Messages: MessagesScreen(st); break;
        case Screen::Help: HelpScreen(st); break;
        default: break;
    }
}

// layout of the top rows, measured each frame (used by the panels below them)
static float gClockW = 0, gTopRowsBottom = 0;
static bool gClockCompact = false;

static void StatItem(Icon icon, const char* label, const char* value, const char* tip, ImVec4 col = ImVec4(0, 0, 0, 0)) {
    ImGui::BeginGroup();
    float y = ImGui::GetCursorPosY();
    ImGui::SetCursorPosY(y - 2);
    IconItem(icon, 22);
    ImGui::SameLine(0, S(5));
    ImGui::SetCursorPosY(y);
    if (col.w > 0) ImGui::TextColored(col, "%s", value);
    else ImGui::TextUnformatted(value);
    ImGui::EndGroup();
    if (ImGui::BeginItemTooltip()) {
        ImGui::TextColored(ImVec4(0.45f, 0.13f, 0.09f, 1), "%s", label);
        if (tip) { ImGui::PushTextWrapPos(S(380)); ImGui::TextUnformatted(tip); ImGui::PopTextWrapPos(); }
        ImGui::EndTooltip();
    }
    ImGui::SameLine(0, S(20));
}

void UI::TopBar(UIState& st) {
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize({io.DisplaySize.x, S(44)});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::Begin("##topbar", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar();
    CountryId me = Me();
    char buf[96];
    if (me >= 0) {
        Country& c = w_->countries[me];
        ImGui::SetCursorPosY(S(8));
        Flag(c.flag, S(42), S(28));
        if (ImGui::IsItemClicked()) st.screen = Screen::Ledger;
        ImGui::SameLine();
        ImGui::SetCursorPosY(S(10));
        ImGui::PushFont(fonts_.heading, 0);
        ImGui::TextUnformatted(c.name.c_str());
        ImGui::PopFont();
        ImGui::SameLine(0, S(22));
        ImGui::SetCursorPosY(S(11));
        double bal = c.budget.Income() - c.budget.Expenses();
        std::snprintf(buf, sizeof buf, "%.0f (%+.0f)", c.treasury, bal);
        StatItem(Icon::Coin, "Treasury", buf, "Gold in the treasury and last month's balance. Open the Economy screen for the budget.", c.treasury < 0 ? Col(170, 30, 20) : ImVec4(0, 0, 0, 0));
        std::snprintf(buf, sizeof buf, "%.0fk / %.0fk", c.manpower / 1000, c.maxManpower / 1000);
        std::string mpTip = std::string("Available manpower / current ceiling.\nConscription law: ") + kLaws[c.conscriptionLaw].name +
                            "\nRecruitable population: " + std::to_string((int)(c.recruitablePop / 1000)) + "k\nUnder arms: " +
                            std::to_string((int)(c.menInService / 1000)) + "k\nPermanently lost: " + std::to_string((int)(c.manpowerLost / 1000)) +
                            "k\nThe pool refills by 12% of the gap each month.";
        StatItem(Icon::Soldier, "Manpower", buf, mpTip.c_str());
        std::snprintf(buf, sizeof buf, "%.0f", c.prestige);
        StatItem(Icon::Prestige, "Prestige", buf, "Prestige from victories and status. Raises opinion and stability.");
        std::snprintf(buf, sizeof buf, "%.0f%%", c.stability);
        StatItem(Icon::Stability, "Stability", buf, "Low stability reduces taxes. Raised by low taxes and prestige, lowered by war exhaustion and harsh conscription.",
                 c.stability < 30 ? Col(170, 30, 20) : ImVec4(0, 0, 0, 0));
        std::snprintf(buf, sizeof buf, "%.0f%%", c.literacy * 100);
        StatItem(Icon::Literacy, "Literacy", buf, "Literacy speeds up research and raises taxes and manufactory output.");
        std::snprintf(buf, sizeof buf, "%.0f", c.researchPerMonth);
        StatItem(Icon::Research, "Research", buf, "Research points per month (population x literacy x education spending).");
        std::snprintf(buf, sizeof buf, "%.0f", c.warExhaustion);
        StatItem(Icon::WarExhaustion, "War exhaustion", buf, "Grows with casualties and lost battles. Lowers stability and makes the AI eager for peace.");
        std::snprintf(buf, sizeof buf, "%.0f", c.infamy);
        StatItem(Icon::Infamy, "Infamy", buf, "Aggressive expansion. Other nations distrust you.");
        std::snprintf(buf, sizeof buf, "%d", c.factories);
        StatItem(Icon::Factory, "Manufactories", buf, "Manufactories producing muskets, cannons, uniforms, gunpowder and remounts. Open the Production screen.");
        if (ImGui::IsItemClicked()) st.screen = Screen::Production;
        // battles our side is fighting (our own or our allies') - click to watch
        int ours = 0, firstBattle = -1;
        for (auto& b : w_->battles) {
            if (!b.active) continue;
            int side = w_->BattleSideFor(me, b);
            if (side < 0) continue;
            ++ours;
            bool mine = false;
            for (ArmyId a : b.side[side].armies) mine |= w_->armies[a].owner == me;
            if (firstBattle < 0 || mine) firstBattle = b.id;
        }
        if (ours > 0) {
            std::snprintf(buf, sizeof buf, "%d", ours);
            StatItem(Icon::Swords, "Battles", buf, "Battles fought by us or our allies. Click to watch one; armies nearby can march to join it.", Col(170, 30, 20));
            if (ImGui::IsItemClicked() && firstBattle >= 0) { st.wantBattleView = true; st.battleToOpen = firstBattle; }
        }
    } else {
        ImGui::SetCursorPosY(S(10));
        ImGui::PushFont(fonts_.heading, 0);
        ImGui::TextUnformatted("Observer mode");
        ImGui::PopFont();
        ImGui::SameLine(0, S(20));
    }
    // date & speed on the right - or in a second row when the bar is too narrow at large interface sizes
    float statsEnd = ImGui::GetCursorPosX();
    bool compact = statsEnd + S(500) > io.DisplaySize.x;
    if (compact) {
        ImGui::End();
        ImGui::SetNextWindowPos({io.DisplaySize.x, S(44)}, ImGuiCond_Always, {1, 0});
        ImGui::Begin("##clock", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                          ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoBringToFrontOnFocus);
    } else {
        ImGui::SetCursorPos({io.DisplaySize.x - S(500), S(9)});
    }
    float rowY = ImGui::GetCursorPosY();
    IconItem(Icon::Calendar, S(22));
    ImGui::SameLine(0, S(8));
    ImGui::SetCursorPosY(rowY);
    ImGui::PushFont(fonts_.heading, 0);
    std::snprintf(buf, sizeof buf, "%s", w_->date.ToString().c_str());
    ImGui::TextUnformatted(buf);
    float dateW = ImGui::CalcTextSize("30 SEPTEMBER 1888").x;   // keep the buttons from jumping as the date changes
    float dateEnd = ImGui::GetItemRectMin().x - ImGui::GetWindowPos().x + dateW;
    ImGui::PopFont();
    if (ImGui::BeginItemTooltip()) { ImGui::Text("%s", w_->SeasonName()); ImGui::EndTooltip(); }
    ImGui::SameLine(dateEnd + S(14));
    ImGui::SetCursorPosY(rowY - S(1));
    if (ImGui::Button(st.paused ? " > " : " || ", {S(36), 0})) st.paused = !st.paused;
    if (ImGui::BeginItemTooltip()) { ImGui::Text("Pause / resume (Space)"); ImGui::EndTooltip(); }
    for (int s = 1; s <= 5; ++s) {
        ImGui::SameLine(0, S(2));
        bool on = st.speed >= s;
        ImGui::PushStyleColor(ImGuiCol_Button, on ? Col(150, 70, 45) : Col(196, 164, 112));
        char lbl[8];
        std::snprintf(lbl, sizeof lbl, "%d##sp", s);
        if (ImGui::Button(lbl, {S(24), 0})) { st.speed = s; st.paused = false; }
        ImGui::PopStyleColor();
    }
    ImGui::SameLine(0, S(10));
    if (ImGui::Button("Menu")) st.menuOpen = true;
    gClockCompact = compact;
    if (compact) {
        gClockW = ImGui::GetWindowWidth();
        gTopRowsBottom = ImGui::GetWindowPos().y + ImGui::GetWindowHeight();
    } else {
        gTopRowsBottom = 0;
    }
    ImGui::End();

    // screen buttons below the top bar (they wrap when the clock shares their row)
    ImGui::SetNextWindowPos({0, S(44)});
    ImGui::Begin("##screens", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                        ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoBringToFrontOnFocus);
    struct B { const char* l; Screen s; const char* key; };
    static const B bs[] = {{"Military", Screen::Military, "F1"}, {"Generals", Screen::Generals, "F2"}, {"Diplomacy", Screen::Diplomacy, "F3"},
                           {"Wars", Screen::Wars, "F4"}, {"Economy", Screen::Economy, "F5"}, {"Production", Screen::Production, "F6"},
                           {"Research", Screen::Research, "F7"}, {"Population", Screen::Population, "F8"}, {"Ledger", Screen::Ledger, "F9"},
                           {"Messages", Screen::Messages, "F10"}, {"Help", Screen::Help, "F11"}};
    float maxX = gClockCompact ? io.DisplaySize.x - gClockW - S(12) : io.DisplaySize.x - S(8);
    ImGuiStyle& style = ImGui::GetStyle();
    bool firstInRow = true;
    for (auto& b : bs) {
        float bw = ImGui::CalcTextSize(b.l).x + style.FramePadding.x * 2;
        if (!firstInRow) {
            ImGui::SameLine(0, S(3));
            if (ImGui::GetCursorScreenPos().x + bw > maxX) ImGui::NewLine();
        }
        firstInRow = false;
        bool on = st.screen == b.s;
        if (on) ImGui::PushStyleColor(ImGuiCol_Button, Col(150, 70, 45));
        if (ImGui::Button(b.l)) st.screen = on ? Screen::None : b.s;
        if (on) ImGui::PopStyleColor();
        if (ImGui::BeginItemTooltip()) { ImGui::Text("%s", b.key); ImGui::EndTooltip(); }
    }
    gTopRowsBottom = std::max(gTopRowsBottom, ImGui::GetWindowPos().y + ImGui::GetWindowHeight());
    ImGui::End();
}

void UI::MapModeBar(UIState& st) {
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos({io.DisplaySize.x - 8, io.DisplaySize.y - 8}, ImGuiCond_Always, {1, 1});
    ImGui::Begin("##mapmodes", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings);
    ImGui::TextDisabled("Map mode");
    for (int m = 0; m < (int)MapMode::Count; ++m) {
        bool on = (int)st.mapMode == m;
        if (on) ImGui::PushStyleColor(ImGuiCol_Button, Col(150, 70, 45));
        if (ImGui::Button(MapModeName((MapMode)m), {S(96), 0})) st.mapMode = (MapMode)m;
        if (on) ImGui::PopStyleColor();
        if (m % 2 == 0) ImGui::SameLine(0, S(3));
    }
    ImGui::End();
}

void UI::Outliner(UIState& st) {
    CountryId me = Me();
    if (me < 0) return;
    ImGuiIO& io = ImGui::GetIO();
    float top = std::max(S(90), gTopRowsBottom + S(4));
    ImGui::SetNextWindowPos({io.DisplaySize.x - 8, top}, ImGuiCond_Always, {1, 0});
    // leave room for the map-mode box in the lower right corner
    ImGui::SetNextWindowSizeConstraints({S(230), 0}, {S(300), std::max(S(120), io.DisplaySize.y - top - S(250))});
    ImGui::Begin("##outliner", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PushFont(fonts_.heading, 0);
    ImGui::TextUnformatted("Armies");
    ImGui::PopFont();
    ImGui::Separator();
    for (auto& a : w_->armies) {
        if (!a.alive || a.owner != me || a.regiments.empty()) continue;
        bool sel = std::find(st.selectedArmies.begin(), st.selectedArmies.end(), a.id) != st.selectedArmies.end();
        char lbl[160];
        int men = w_->ArmyMen(a);
        const char* state = a.battle != kNone ? " [battle]" : a.retreatDays > 0 ? " [retreat]" : !a.path.empty() ? " [march]" : "";
        std::snprintf(lbl, sizeof lbl, "%s  %.1fk%s##o%d", a.name.c_str(), men / 1000.0, state, a.id);
        if (ImGui::Selectable(lbl, sel)) {
            if (ImGui::GetIO().KeyShift) { if (!sel) st.selectedArmies.push_back(a.id); }
            else st.selectedArmies = {a.id};
            st.focusRequest = {w_->provinces[a.location].cityX, w_->provinces[a.location].cityY};
            st.regSel.clear();
        }
        if (ImGui::BeginItemTooltip()) {
            ImGui::Text("%s in %s", a.name.c_str(), w_->provinces[a.location].name.c_str());
            ImGui::Text("%d regiments, %d men, morale %.0f%%", a.Size(), men, w_->ArmyMorale(a) * 100);
            if (a.general >= 0) ImGui::Text("Commander: %s", w_->generals[a.general].name.c_str());
            ImGui::EndTooltip();
        }
    }
    // wars
    bool anyWar = false;
    for (auto& wr : w_->wars) {
        if (!wr.active || wr.SideOf(me) < 0) continue;
        if (!anyWar) { ImGui::Spacing(); ImGui::PushFont(fonts_.heading, 0); ImGui::TextUnformatted("Wars"); ImGui::PopFont(); ImGui::Separator(); anyWar = true; }
        double ws = w_->WarScoreFor(wr, me);
        char lbl[160];
        std::snprintf(lbl, sizeof lbl, "%s  %+.0f%%##w%d", wr.name.c_str(), ws, wr.id);
        if (ImGui::Selectable(lbl)) st.screen = Screen::Wars;
    }
    // queue
    Country& c = w_->countries[me];
    if (!c.recruitQueue.empty()) {
        ImGui::Spacing();
        ImGui::PushFont(fonts_.heading, 0);
        ImGui::TextUnformatted("Recruiting");
        ImGui::PopFont();
        ImGui::Separator();
        for (size_t i = 0; i < c.recruitQueue.size() && i < 8; ++i) {
            auto& q = c.recruitQueue[i];
            char lbl[96];
            std::snprintf(lbl, sizeof lbl, "%s -> %s", w_->unitTypes[q.unitType].name.c_str(),
                          q.targetArmy >= 0 ? w_->armies[q.targetArmy].name.c_str() : w_->provinces[q.province].name.c_str());
            ImGui::ProgressBar(1.f - (float)q.daysLeft / std::max(1, q.totalDays), {-1, S(16)}, lbl);
        }
        if (c.recruitQueue.size() > 8) ImGui::TextDisabled("... and %d more", (int)c.recruitQueue.size() - 8);
    }
    ImGui::End();
}

void UI::ProvinceTooltip(UIState& st, ProvinceId pid) {
    if (pid < 0) return;
    const Province& p = w_->provinces[pid];
    ImGui::BeginTooltip();
    ImGui::PushFont(fonts_.heading, 0);
    ImGui::TextUnformatted(p.name.c_str());
    ImGui::PopFont();
    if (p.sea) { ImGui::TextDisabled("Sea zone"); ImGui::EndTooltip(); return; }
    if (p.owner >= 0) {
        ImGui::Text("%s", w_->countries[p.owner].name.c_str());
        if (p.controller != p.owner && p.controller >= 0) ImGui::TextColored(Col(160, 40, 30), "Occupied by %s", w_->countries[p.controller].name.c_str());
    }
    Season se = w_->SeasonAt(pid);
    ImGui::Text("%s, %s%s", w_->terrains[(int)p.terrain].name.c_str(), w_->SeasonName(), se.snow > 0.3f ? " (snow)" : se.mud > 0.3f ? " (mud)" : "");
    ImGui::Text("Population %.0fk  |  %s, %s", p.population / 1000, w_->cultures[p.culture].name.c_str(), w_->religions[p.religion].name.c_str());
    ImGui::Text("Resource: %s (%.1f)", w_->goods[p.resource].name.c_str(), p.resAmount);
    if (p.fort > 0) ImGui::Text("Fortress level %d", p.fort);
    if (p.siegeBy >= 0) ImGui::TextColored(Col(160, 40, 30), "Besieged by %s: %.0f%%", w_->countries[p.siegeBy].name.c_str(), p.siegeProgress);
    switch (st.mapMode) {
        case MapMode::Supply: {
            double lim = (8.0 + p.population / 100000.0 * 2.5) * w_->terrains[(int)p.terrain].supply * (1.0 - 0.55 * se.snow - 0.25 * se.mud);
            ImGui::Text("Supply limit about %.0f regiments", lim);
            break;
        }
        case MapMode::Diplomacy:
            if (Me() >= 0 && p.owner >= 0 && p.owner != Me()) ImGui::Text("Their opinion of us: %+.0f", w_->Opinion(p.owner, Me()));
            break;
        default: break;
    }
    auto here = w_->ArmiesAt(pid);
    for (ArmyId a : here) {
        const Army& ar = w_->armies[a];
        ImGui::Text("%s: %s (%.1fk)", w_->countries[ar.owner].adj.c_str(), ar.name.c_str(), w_->ArmyMen(ar) / 1000.0);
    }
    ImGui::EndTooltip();
}

void UI::ProvincePanel(UIState& st) {
    ImGuiIO& io = ImGui::GetIO();
    const Province& p = w_->provinces[st.selectedProvince];
    ImGui::SetNextWindowPos({8, io.DisplaySize.y - 8}, ImGuiCond_Always, {0, 1});
    ImGui::SetNextWindowSize({S(400), 0});
    bool open = true;
    ImGui::PushFont(fonts_.heading, 0);
    ImGui::Begin((p.name + "###prov").c_str(), &open, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PopFont();
    if (!open) st.selectedProvince = kNone;
    if (p.sea) { ImGui::TextDisabled("Sea zone. Armies cannot enter the sea; short straits can be crossed if the enemy navy is not much stronger."); ImGui::End(); return; }
    CountryId me = Me();
    if (p.owner >= 0) {
        const Country& o = w_->countries[p.owner];
        Flag(o.flag, S(36), S(24));
        ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::Text("%s", o.name.c_str());
        if (p.controller != p.owner && p.controller >= 0) ImGui::TextColored(Col(160, 40, 30), "Occupied by %s", w_->countries[p.controller].name.c_str());
        else ImGui::TextDisabled("%s", o.government.c_str());
        ImGui::EndGroup();
        if (p.owner != me && me >= 0 && ImGui::Button("Diplomacy")) { st.diploTarget = p.owner; st.screen = Screen::Diplomacy; }
    }
    ImGui::Separator();
    if (ImGui::BeginTable("pinfo", 2)) {
        auto row = [](const char* k, const std::string& v) { ImGui::TableNextColumn(); ImGui::TextDisabled("%s", k); ImGui::TableNextColumn(); ImGui::TextUnformatted(v.c_str()); };
        char b[96];
        Season se = w_->SeasonAt(p.id);
        row("Terrain", w_->terrains[(int)p.terrain].name + (se.snow > 0.3f ? " (snow)" : se.mud > 0.3f ? " (mud)" : ""));
        std::snprintf(b, sizeof b, "%.0f", p.population);
        row("Population", b);
        row("Culture", w_->cultures[p.culture].name);
        row("Religion", w_->religions[p.religion].name);
        std::snprintf(b, sizeof b, "%s, %.1f per month", w_->goods[p.resource].name.c_str(), p.resAmount);
        row("Resource", b);
        std::snprintf(b, sizeof b, "%d", p.fort);
        row("Fortress", b);
        if (p.owner >= 0) { std::snprintf(b, sizeof b, "%.1f gold", w_->ProvinceTax(p, w_->countries[p.owner])); row("Taxes", b); }
        std::snprintf(b, sizeof b, "%.0f%%", p.devastation * 100);
        row("Devastation", b);
        std::string cores;
        for (CountryId c : p.cores) cores += (cores.empty() ? "" : ", ") + w_->countries[c].tag;
        row("Cores", cores);
        ImGui::EndTable();
    }
    if (p.siegeBy >= 0) {
        char b[96];
        std::snprintf(b, sizeof b, "Siege by %s", w_->countries[p.siegeBy].adj.c_str());
        ImGui::ProgressBar(p.siegeProgress / 100.f, {-1, 0}, b);
    }
    // recruitment
    if (me >= 0 && p.owner == me && p.controller == me) {
        ImGui::Separator();
        ImGui::PushStyleColor(ImGuiCol_Button, Col(150, 70, 45));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Col(175, 90, 55));
        ImGui::PushStyleColor(ImGuiCol_Text, Col(255, 245, 225));
        if (ImGui::Button("+  Raise regiments here...  (R)", {-1, S(30)})) {
            st.recruitOpen = true;
            st.recruitTarget = kNone;
            for (ArmyId o : w_->ArmiesAt(p.id))
                if (w_->armies[o].owner == me && w_->armies[o].mergeInto == kNone) { st.recruitTarget = o; break; }
            st.recruitProvince = p.id;
        }
        ImGui::PopStyleColor(3);
        Country& c = w_->countries[me];
        for (auto& q : c.recruitQueue) {
            if (q.province != p.id) continue;
            char lbl[160];
            std::snprintf(lbl, sizeof lbl, "%s -> %s  (%d days)", w_->unitTypes[q.unitType].name.c_str(),
                          q.targetArmy >= 0 ? w_->armies[q.targetArmy].name.c_str() : "reserve", q.daysLeft);
            ImGui::ProgressBar(1.f - (float)q.daysLeft / std::max(1, q.totalDays), {-1, S(16)}, lbl);
        }
    }
    ImGui::End();
}

void UI::ArmyPanel(UIState& st) {
    ImGuiIO& io = ImGui::GetIO();
    // drop dead armies from the selection
    st.selectedArmies.erase(std::remove_if(st.selectedArmies.begin(), st.selectedArmies.end(),
                                           [&](ArmyId a) { return !w_->armies[a].alive || w_->armies[a].regiments.empty(); }),
                            st.selectedArmies.end());
    if (st.selectedArmies.empty()) return;
    CountryId me = Me();
    ImGui::SetNextWindowPos({8, io.DisplaySize.y - 8}, ImGuiCond_Always, {0, 1});
    ImGui::SetNextWindowSize({S(560), std::min(S(560), io.DisplaySize.y - S(140))});
    Army& a = w_->armies[st.selectedArmies.front()];
    bool mine = a.owner == me;
    bool open = true;
    std::string title = (st.selectedArmies.size() > 1 ? std::to_string(st.selectedArmies.size()) + " armies selected" : a.name) + "###army";
    ImGui::PushFont(fonts_.heading, 0);
    ImGui::Begin(title.c_str(), &open, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopFont();
    if (!open) { st.selectedArmies.clear(); st.regSel.clear(); }
    if (st.selectedArmies.size() > 1) {
        int men = 0;
        for (ArmyId id : st.selectedArmies) men += w_->ArmyMen(w_->armies[id]);
        ImGui::Text("Total: %d men. Right-click on the map to move all selected armies.", men);
        bool sameLoc = true;
        for (ArmyId id : st.selectedArmies) if (w_->armies[id].location != a.location) sameLoc = false;
        if (mine && sameLoc && ImGui::Button("Merge selected armies")) {
            for (size_t i = 1; i < st.selectedArmies.size(); ++i) w_->MergeArmies(st.selectedArmies[0], st.selectedArmies[i]);
            st.selectedArmies.resize(1);
        }
        for (ArmyId id : st.selectedArmies) {
            const Army& x = w_->armies[id];
            if (ImGui::Selectable((x.name + " (" + std::to_string(w_->ArmyMen(x)) + ")##s" + std::to_string(id)).c_str())) { st.selectedArmies = {id}; break; }
        }
        if (mine) {
            std::vector<ArmyId> own;
            for (ArmyId id : st.selectedArmies) if (w_->armies[id].owner == me) own.push_back(id);
            BattleJoinButtons(st, own);
        }
        ImGui::End();
        return;
    }
    const Country& owner = w_->countries[a.owner];
    Flag(owner.flag, S(30), S(20));
    ImGui::SameLine();
    int men = w_->ArmyMen(a), ideal = w_->ArmyIdealSize(a);
    ImGui::Text("%s  -  %d regiments, %d men", owner.adj.c_str(), a.Size(), men);
    ImGui::Text("Location: %s%s", w_->provinces[a.location].name.c_str(),
                a.path.empty() ? "" : ("  ->  " + w_->provinces[a.path.back()].name).c_str());
    float spd = w_->ArmySpeed(a);
    ImGui::Text("Speed %.0f km/day   Morale %.0f%%   Supply %.0f%%", spd, w_->ArmyMorale(a) * 100, a.supplied * 100);
    if (men > ideal) {
        ImGui::TextColored(Col(170, 60, 20), "Too large: %d men over the %d an army can feed and move with.", men - ideal, ideal);
        if (ImGui::BeginItemTooltip()) {
            ImGui::PushTextWrapPos(S(380));
            ImGui::Text("Napoleonic corps of 20-30,000 men could live off the land. Larger columns crawl along a single road and strip the countryside bare.");
            ImGui::Text("Speed x%.2f, supply use x%.2f. A field marshal and good logistics raise the limit.", w_->ArmySizeSpeedMult(a), w_->ArmySizeSupplyMult(a));
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
    } else {
        ImGui::TextDisabled("Size limit before penalties: %d men", ideal);
    }
    // general
    ImGui::Separator();
    if (a.general >= 0) {
        GeneralCard(w_->generals[a.general], st, true);
        if (mine) { ImGui::SameLine(); if (ImGui::Button("Relieve")) w_->UnassignGeneral(a.general); }
    } else {
        ImGui::TextDisabled("No commander (command limit 10 regiments, size limit 15,000)");
    }
    if (mine) {
        ImGui::SameLine();
        if (ImGui::BeginCombo("##assign", "Assign general...", ImGuiComboFlags_WidthFitPreview)) {
            for (GeneralId g : w_->countries[me].generals) {
                const General& ge = w_->generals[g];
                if (!ge.alive || ge.army == a.id) continue;
                char lbl[128];
                std::snprintf(lbl, sizeof lbl, "%s%s  A%.1f D%.1f M%d L%d%s", ge.fieldMarshal ? "FM " : "", ge.name.c_str(), ge.BattleAttack(), ge.BattleDefense(),
                              ge.maneuver, ge.logistics, ge.army >= 0 ? "  (commanding)" : "");
                if (ImGui::Selectable(lbl)) { if (ge.army >= 0) w_->UnassignGeneral(g); w_->AssignGeneral(g, a.id); }
            }
            ImGui::EndCombo();
        }
    }
    // reinforcements
    if (mine) {
        ImGui::Separator();
        Country& c = w_->countries[me];
        int training = 0, marching = 0;
        for (auto& q : c.recruitQueue) if (q.targetArmy == a.id) ++training;
        for (auto& d : w_->armies) if (d.alive && d.owner == me && d.mergeInto == a.id) marching += d.Size();
        if (a.mergeInto != kNone && w_->armies[a.mergeInto].alive) {
            ImGui::TextColored(Col(40, 110, 40), "Marching to join %s.", w_->armies[a.mergeInto].name.c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton("Stop")) { a.mergeInto = kNone; a.path.clear(); a.moveProgress = 0; }
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, Col(150, 70, 45));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Col(175, 90, 55));
            ImGui::PushStyleColor(ImGuiCol_Text, Col(255, 245, 225));
            if (ImGui::Button("+  Raise regiments for this army  (R)", {S(300), S(28)})) {
                st.recruitOpen = true;
                st.recruitTarget = a.id;
                st.recruitProvince = kNone;   // nearest province
            }
            ImGui::PopStyleColor(3);
            ImGui::SameLine();
            // small armies and reserves: send them to a bigger army
            std::vector<ArmyId> targets;
            for (auto& o : w_->armies)
                if (o.alive && o.owner == me && o.id != a.id && !o.regiments.empty() && o.mergeInto == kNone) targets.push_back(o.id);
            ImGui::BeginDisabled(targets.empty() || a.battle != kNone);
            ImGui::SetNextItemWidth(S(190));
            if (ImGui::BeginCombo("##sendto", "Send to army...", ImGuiComboFlags_HeightLarge)) {
                for (ArmyId o : targets) {
                    const Army& x = w_->armies[o];
                    char lbl[160];
                    std::snprintf(lbl, sizeof lbl, "%s (%d regiments, %s)##st%d", x.name.c_str(), x.Size(), w_->provinces[x.location].name.c_str(), o);
                    if (ImGui::Selectable(lbl)) w_->SendToArmy(a.id, o);
                }
                ImGui::EndCombo();
            }
            ImGui::EndDisabled();
            if (ImGui::BeginItemTooltip()) { ImGui::Text("The whole army marches to the chosen army and joins it."); ImGui::EndTooltip(); }
        }
        if (training || marching) {
            ImGui::TextColored(Col(40, 110, 40), "Coming:");
            if (training) { ImGui::SameLine(); ImGui::Text("%d in training", training); }
            if (marching) { ImGui::SameLine(); ImGui::Text("%s%d on the march", training ? " - " : "", marching); }
        }
    }
    // regiments
    ImGui::Separator();
    if (ImGui::BeginTable("regs", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerH, {0, mine ? -S(70) : -S(4)})) {
        ImGui::TableSetupColumn("Regiment", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Men", ImGuiTableColumnFlags_WidthFixed, S(110));
        ImGui::TableSetupColumn("Morale", ImGuiTableColumnFlags_WidthFixed, S(90));
        ImGui::TableSetupColumn("Exp.", ImGuiTableColumnFlags_WidthFixed, S(44));
        ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, S(70));
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        for (int i = 0; i < a.Size(); ++i) {
            const Regiment& r = a.regiments[i];
            const UnitType& t = w_->unitTypes[r.type];
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            bool sel = std::find(st.regSel.begin(), st.regSel.end(), i) != st.regSel.end();
            char lbl[96];
            std::snprintf(lbl, sizeof lbl, "%d. %s##rg%d", i + 1, t.name.c_str(), i);
            if (ImGui::Selectable(lbl, sel, ImGuiSelectableFlags_SpanAllColumns)) {
                if (sel) st.regSel.erase(std::find(st.regSel.begin(), st.regSel.end(), i));
                else st.regSel.push_back(i);
            }
            if (ImGui::BeginItemTooltip()) {
                ImGui::Text("Fire %.1f  Shock %.1f  Defence %.1f  Morale %.1f", t.fire, t.shock, t.defense, t.morale);
                ImGui::Text("Skirmish %.1f  Pursuit %.1f  Anti-cavalry %.1f  Discipline %.2f", t.skirmish, t.pursuit, t.antiCav, t.discipline);
                ImGui::Text("Speed %.0f  Supply %.1f  Siege %.1f", t.speed, t.supply, t.siege);
                ImGui::EndTooltip();
            }
            ImGui::TableNextColumn();
            char b[32];
            std::snprintf(b, sizeof b, "%.0f/%d", r.strength, t.men);
            ImGui::ProgressBar(r.strength / t.men, {-1, S(16)}, b);
            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, Col(60, 120, 50));
            ImGui::ProgressBar(r.morale, {-1, S(16)}, "");
            ImGui::PopStyleColor();
            ImGui::TableNextColumn();
            ImGui::Text("%.0f%%", r.experience * 100);
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%s", t.category == UnitCategory::Infantry ? "Infantry" : t.category == UnitCategory::Cavalry ? "Cavalry" : "Artillery");
        }
        ImGui::EndTable();
    }
    if (mine) {
        bool idle = a.battle == kNone;
        ImGui::BeginDisabled(!idle || st.regSel.empty() || (int)st.regSel.size() >= a.Size());
        if (ImGui::Button("Detach selected")) {
            ArmyId n = w_->SplitArmy(a.id, st.regSel);
            st.regSel.clear();
            if (n != kNone) st.selectedArmies = {n};
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!idle || a.Size() < 2);
        if (ImGui::Button("Split in half")) {
            std::vector<int> idx;
            for (int i = 0; i < a.Size(); i += 2) idx.push_back(i);
            w_->SplitArmy(a.id, idx);
            st.regSel.clear();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        // transfer / merge with co-located armies
        std::vector<ArmyId> others;
        for (ArmyId o : w_->ArmiesAt(a.location))
            if (o != a.id && w_->armies[o].owner == me && w_->armies[o].battle == kNone) others.push_back(o);
        ImGui::BeginDisabled(others.empty() || !idle);
        if (ImGui::BeginCombo("##merge", "Merge with...", ImGuiComboFlags_WidthFitPreview)) {
            for (ArmyId o : others)
                if (ImGui::Selectable((w_->armies[o].name + "##m" + std::to_string(o)).c_str())) w_->MergeArmies(a.id, o);
            ImGui::EndCombo();
        }
        if (!st.regSel.empty() && ImGui::BeginCombo("##transfer", "Transfer selected to...", ImGuiComboFlags_WidthFitPreview)) {
            for (ArmyId o : others)
                if (ImGui::Selectable((w_->armies[o].name + "##t" + std::to_string(o)).c_str())) { w_->TransferRegiments(a.id, o, st.regSel); st.regSel.clear(); }
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!idle);
        if (ImGui::Button("Disband")) ImGui::OpenPopup("disband");
        ImGui::EndDisabled();
        if (ImGui::BeginPopup("disband")) {
            ImGui::Text("Disband %s? 90%% of the men return to the manpower pool.", a.name.c_str());
            if (ImGui::Button("Disband")) { w_->DisbandArmy(a.id); st.selectedArmies.clear(); ImGui::CloseCurrentPopup(); }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        if (!a.path.empty()) {
            ImGui::SameLine();
            if (ImGui::Button("Halt")) { a.path.clear(); a.moveProgress = 0; }
        }
        if (a.battle != kNone) {
            ImGui::SameLine();
            if (ImGui::Button("Watch the battle")) { st.wantBattleView = true; st.battleToOpen = a.battle; }
        }
        ImGui::TextDisabled("Right-click a province to march there. Shift+click to select several armies.");
        BattleJoinButtons(st, {a.id});
    } else if (a.battle != kNone) {
        if (ImGui::Button("Watch the battle")) { st.wantBattleView = true; st.battleToOpen = a.battle; }
    }
    ImGui::End();
}

// battles in progress that the given armies could reinforce
void UI::BattleJoinButtons(UIState& st, const std::vector<ArmyId>& ids) {
    bool header = false;
    for (auto& b : w_->battles) {
        if (!b.active) continue;
        std::vector<ArmyId> able;
        float slowest = 0;
        bool needsWar = false;
        int side = -1;
        for (ArmyId id : ids) {
            float eta = 0;
            bool nw = false;
            int s = w_->CanJoinBattle(id, b.id, &eta, &nw);
            if (s < 0 || eta > 20) continue;
            able.push_back(id);
            slowest = std::max(slowest, eta);
            needsWar |= nw;
            side = s;
        }
        if (able.empty()) continue;
        if (!header) {
            ImGui::Spacing();
            ImGui::PushFont(fonts_.heading, 0);
            ImGui::TextColored(Col(110, 38, 28), "Battles nearby");
            ImGui::PopFont();
            ImGui::Separator();
            header = true;
        }
        ImGui::PushID(b.id);
        const Country& friendC = w_->countries[b.side[side].leader];
        const Country& foeC = w_->countries[b.side[1 - side].leader];
        float ours = w_->SideStrength(b, side), theirs = w_->SideStrength(b, 1 - side);
        ImVec2 p = ImGui::GetCursorScreenPos();
        DrawIcon(ImGui::GetWindowDrawList(), p, S(20), Icon::Swords);
        ImGui::Dummy({S(22), S(20)});
        ImGui::SameLine();
        ImGui::Text("%s: %s %.0fk vs %s %.0fk, day %d", w_->provinces[b.province].name.c_str(), friendC.name.c_str(), ours / 1000, foeC.name.c_str(),
                    theirs / 1000, b.day + 1);
        char lbl[96];
        if (slowest < 0.5f) std::snprintf(lbl, sizeof lbl, needsWar ? "Join the war and attack now" : "Join the battle now");
        else std::snprintf(lbl, sizeof lbl, needsWar ? "Join the war and march (%.0f days)" : "March to join (%.0f days)", std::ceil(slowest));
        if (needsWar) ImGui::PushStyleColor(ImGuiCol_Button, Col(170, 70, 50));
        if (ImGui::Button(lbl)) {
            if (needsWar) ImGui::OpenPopup("joinwar");
            else for (ArmyId id : able) w_->JoinBattle(id, b.id);
        }
        if (needsWar) ImGui::PopStyleColor();
        if (ImGui::BeginItemTooltip()) {
            ImGui::Text("Reinforce %s at %s with %d %s.", friendC.name.c_str(), w_->provinces[b.province].name.c_str(), (int)able.size(), able.size() == 1 ? "army" : "armies");
            ImGui::Text("Reinforcements enter the battle when they arrive; their fresh morale can turn the day.");
            if (needsWar) ImGui::TextColored(Col(150, 40, 30), "We are not at war with %s: we will join the war on the side of our ally.", foeC.name.c_str());
            ImGui::EndTooltip();
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Watch")) { st.wantBattleView = true; st.battleToOpen = b.id; }
        if (ImGui::BeginPopup("joinwar")) {
            ImGui::Text("Join the war against %s to help %s?", foeC.name.c_str(), friendC.name.c_str());
            if (ImGui::Button("Declare war and march")) { for (ArmyId id : able) w_->JoinBattle(id, b.id); ImGui::CloseCurrentPopup(); }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
}

void UI::GeneralCard(const General& g, UIState& st, bool compact) {
    Portrait(g, S(compact ? 54.f : 72.f));
    ImGui::SameLine();
    ImGui::BeginGroup();
    ImGui::Text("%s%s", g.fieldMarshal ? "Field Marshal " : "General ", g.name.c_str());
    ImGui::Text("Attack %.1f  Defence %.1f  Manoeuvre %d  Logistics %d", g.BattleAttack(), g.BattleDefense(), g.maneuver, g.logistics);
    if (ImGui::BeginItemTooltip()) {
        ImGui::Text("Battle attack and defence: base %.0f + half the skill (attack skill %.0f, defence skill %.0f).", General::kCommandBase, g.AttackValue(), g.DefenseValue());
        ImGui::Text("An army without a general fights at %.1f / %.1f.", General::kNoCommander, General::kNoCommander);
        ImGui::TextDisabled("Every officer corps had professional staff: a great commander helps, but cannot win a battle alone.");
        ImGui::EndTooltip();
    }
    std::string tr;
    for (int b = 0; b < 9; ++b)
        if (g.traits & (1u << b)) tr += (tr.empty() ? "" : ", ") + std::string(TraitName(1u << b));
    if (!tr.empty()) ImGui::TextDisabled("%s", tr.c_str());
    ImGui::EndGroup();
    if (ImGui::BeginItemTooltip()) {
        ImGui::Text("Speed +%.0f%%, organisation +%.0f%%, supply use -%.0f%%, morale +%.0f%%", g.SpeedBonus() * 100, g.OrgBonus() * 100, g.SupplyBonus() * 100, g.MoraleBonus() * 100);
        ImGui::Text("Command limit: %d regiments", g.CommandLimit());
        for (int b = 0; b < 9; ++b)
            if (g.traits & (1u << b)) ImGui::Text("%s: %s", TraitName(1u << b), TraitDesc(1u << b));
        ImGui::Text("Experience %.0f / 100   Battles won %d, lost %d", g.xp, g.battlesWon, g.battlesLost);
        ImGui::EndTooltip();
    }
    (void)st;
}

void UI::MessageTicker(UIState& st) {
    ImGuiIO& io = ImGui::GetIO();
    if (w_->messages.empty()) return;
    ImGui::SetNextWindowPos({io.DisplaySize.x * 0.5f, io.DisplaySize.y - 8}, ImGuiCond_Always, {0.5f, 1});
    ImGui::SetNextWindowBgAlpha(0.8f);
    ImGui::Begin("##ticker", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::PushFont(fonts_.small, 0);
    int shown = 0;
    for (int i = (int)w_->messages.size() - 1; i >= 0 && shown < 4; --i) {
        auto& m = w_->messages[i];
        if (w_->date.Serial() - m.date.Serial() > 40) break;
        ImVec4 col = m.type == MsgType::War ? Col(150, 30, 20) : m.type == MsgType::Battle ? Col(120, 50, 20) : m.type == MsgType::Event ? Col(40, 60, 120) : Col(60, 45, 30);
        std::string t = m.text.size() > 120 ? m.text.substr(0, 117) + "..." : m.text;
        ImGui::TextColored(col, "%s  %s", m.date.Short().c_str(), t.c_str());
        if (ImGui::IsItemClicked() && m.focus >= 0) st.focusRequest = {w_->provinces[m.focus].cityX, w_->provinces[m.focus].cityY};
        ++shown;
    }
    ImGui::PopFont();
    ImGui::End();
}

void UI::Popups(UIState& st) {
    if (w_->popups.empty()) return;
    Popup& p = w_->popups.front();
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos({io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.42f}, ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({S(520), 0});
    if (!ImGui::IsPopupOpen("##event")) ImGui::OpenPopup("##event");
    if (ImGui::BeginPopupModal("##event", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::PushFont(fonts_.title, 0);
        float tw = ImGui::CalcTextSize(p.title.c_str()).x;
        ImGui::SetCursorPosX(std::max(8.f, (ImGui::GetWindowWidth() - tw) * 0.5f));
        ImGui::TextColored(Col(110, 38, 28), "%s", p.title.c_str());
        ImGui::PopFont();
        ImGui::Separator();
        ImGui::PushTextWrapPos(S(500));
        ImGui::TextUnformatted(p.text.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        int choice = -1;
        for (size_t i = 0; i < p.options.size(); ++i)
            if (ImGui::Button(p.options[i].c_str(), {-1, 0})) choice = (int)i;
        if (p.options.empty() && ImGui::Button("OK", {-1, 0})) choice = 0;
        if (choice >= 0) {
            auto fn = p.onChoice;
            ProvinceId focus = p.focus;
            w_->popups.pop_front();
            ImGui::CloseCurrentPopup();
            if (fn) fn(choice);
            if (focus >= 0) st.focusRequest = {w_->provinces[focus].cityX, w_->provinces[focus].cityY};
        }
        ImGui::EndPopup();
    }
}

void UI::InGameMenu(UIState& st) {
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos({io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f}, ImGuiCond_Always, {0.5f, 0.5f});
    if (!ImGui::IsPopupOpen("Forlon Hope##menu")) ImGui::OpenPopup("Forlon Hope##menu");
    if (ImGui::BeginPopupModal("Forlon Hope##menu", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        if (ImGui::Button("Resume", {S(260), 0})) { st.menuOpen = false; ImGui::CloseCurrentPopup(); }
        if (ImGui::Button("How to play", {S(260), 0})) { st.menuOpen = false; st.screen = Screen::Help; ImGui::CloseCurrentPopup(); }
        if (ImGui::Button("Settings", {S(260), 0})) { st.menuOpen = false; st.settingsOpen = true; ImGui::CloseCurrentPopup(); }
        if (ImGui::Button("Return to the main menu", {S(260), 0})) { st.menuOpen = false; st.returnToMenu = true; ImGui::CloseCurrentPopup(); }
        if (ImGui::Button("Quit the game", {S(260), 0})) { st.quitRequested = true; ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
}

}  // namespace fh
