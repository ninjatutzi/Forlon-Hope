// Recruitment window: raise regiments for a chosen army (or as a reserve) in a chosen province.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "imgui.h"
#include "ui/Icons.h"
#include "ui/Settings.h"
#include "ui/UI.h"

namespace fh {

static ImVec4 RCol(int r, int g, int b, float a = 1.f) { return ImVec4(r / 255.f, g / 255.f, b / 255.f, a); }
static ImU32 RU32(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

static Icon CategoryIcon(UnitCategory c) {
    return c == UnitCategory::Infantry ? Icon::Infantry : c == UnitCategory::Cavalry ? Icon::Cavalry : Icon::Artillery;
}
static ImU32 CategoryColor(UnitCategory c) {
    return c == UnitCategory::Infantry ? RU32(70, 95, 150) : c == UnitCategory::Cavalry ? RU32(150, 110, 50) : RU32(120, 60, 50);
}

// a labelled horizontal bar, value relative to the best unit type
static void StatBar(const char* label, float v, float maxv, float w) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float lw = S(62), h = S(9);
    dl->AddText(p, ImGui::GetColorU32(ImGuiCol_TextDisabled), label);
    float th = ImGui::GetTextLineHeight();
    ImVec2 b0{p.x + lw, p.y + (th - h) * 0.5f}, b1{p.x + w, b0.y + h};
    dl->AddRectFilled(b0, b1, RU32(0, 0, 0, 40), S(2));
    float f = maxv > 0 ? std::clamp(v / maxv, 0.f, 1.f) : 0.f;
    if (f > 0) dl->AddRectFilled(b0, {b0.x + (b1.x - b0.x) * f, b1.y}, RU32(150, 70, 45), S(2));
    ImGui::Dummy({w, th});
}

static bool HiddenReason(const std::string& why) {
    return why == "Not available to our nation" || why == "Requires a suitable culture" || why == "Only great powers may raise a Guard" ||
           why == "Requires technology";
}

static int CommandLimitOf(const World& w, const Army& a) {
    if (a.general < 0) return 10;
    return w.generals[a.general].CommandLimit() + (int)w.countries[a.owner].mods.commandLimit;
}

void UI::RecruitCard(UIState& st, int u, ProvinceId where, float cw) {
    CountryId me = Me();
    Country& c = w_->countries[me];
    const UnitType& t = w_->unitTypes[u];
    std::string why;
    bool ok = w_->CanRecruit(c, u, where, &why);

    // best values for the bars
    float mx[5] = {0, 0, 0, 0, 0};
    for (auto& o : w_->unitTypes) {
        mx[0] = std::max(mx[0], o.fire);
        mx[1] = std::max(mx[1], o.shock);
        mx[2] = std::max(mx[2], o.defense);
        mx[3] = std::max(mx[3], o.morale);
        mx[4] = std::max(mx[4], o.speed);
    }

    ImGui::PushID(u);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ok ? RCol(255, 250, 235, 0.55f) : RCol(120, 100, 80, 0.12f));
    ImGui::BeginChild("card", {cw, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // coloured stripe on the left
    ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
    dl->AddRectFilled(wp, {wp.x + S(4), wp.y + ws.y}, CategoryColor(t.category));

    IconItem(CategoryIcon(t.category), S(30));
    ImGui::SameLine();
    ImGui::BeginGroup();
    ImGui::PushFont(fonts_.heading, 0);
    ImGui::TextUnformatted(t.name.c_str());
    ImGui::PopFont();
    ImGui::TextDisabled("%d men  -  %d days", t.men, t.days);
    ImGui::EndGroup();

    // cost line
    ImGui::TextColored(c.treasury < t.cost ? RCol(170, 40, 30) : ImGui::GetStyleColorVec4(ImGuiCol_Text), "%.0f gold", t.cost);
    ImGui::SameLine();
    ImGui::TextDisabled("(upkeep %.1f/month)", t.upkeep);
    std::string eq;
    bool eqShort = false;
    for (int g = kEquipFirst; g < GoodCount; ++g)
        if (t.goods[g] > 0) {
            char e[64];
            std::snprintf(e, sizeof e, "%s%.0f %s", eq.empty() ? "" : ", ", t.goods[g], w_->goods[g].name.c_str());
            eq += e;
            if (c.stock[g] < t.goods[g]) eqShort = true;
        }
    if (!eq.empty()) {
        if (eqShort) ImGui::TextColored(RCol(170, 40, 30), "%s", eq.c_str());
        else ImGui::TextDisabled("%s", eq.c_str());
    }

    float bw = ImGui::GetContentRegionAvail().x;
    StatBar("Fire", t.fire, mx[0], bw);
    StatBar("Shock", t.shock, mx[1], bw);
    StatBar("Defence", t.defense, mx[2], bw);
    StatBar("Morale", t.morale, mx[3], bw);
    StatBar("Speed", t.speed, mx[4], bw);

    ImGui::BeginDisabled(!ok);
    ImGui::PushStyleColor(ImGuiCol_Button, RCol(150, 70, 45));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, RCol(175, 90, 55));
    ImGui::PushStyleColor(ImGuiCol_Text, RCol(255, 245, 225));
    if (ImGui::Button("Raise", {S(90), 0})) w_->Recruit(me, u, where, st.recruitTarget);
    ImGui::PopStyleColor(3);
    ImGui::SameLine();
    if (ImGui::Button("x3", {S(44), 0}))
        for (int i = 0; i < 3; ++i) w_->Recruit(me, u, where, st.recruitTarget);
    ImGui::SameLine();
    if (ImGui::Button("x5", {S(44), 0}))
        for (int i = 0; i < 5; ++i) w_->Recruit(me, u, where, st.recruitTarget);
    ImGui::EndDisabled();
    if (!ok) {
        ImGui::SameLine();
        ImGui::TextColored(RCol(170, 40, 30), "%s", why.c_str());
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    if (ImGui::BeginItemTooltip()) {
        ImGui::Text("Fire %.1f  Shock %.1f  Defence %.1f  Morale %.1f  Discipline %.2f", t.fire, t.shock, t.defense, t.morale, t.discipline);
        ImGui::Text("Skirmish %.1f  Pursuit %.1f  Anti-cavalry %.1f", t.skirmish, t.pursuit, t.antiCav);
        ImGui::Text("Speed %.0f km/day  Supply %.1f  Siege %.1f", t.speed, t.supply, t.siege);
        ImGui::EndTooltip();
    }
    ImGui::PopID();
}

// inf / cav / art bar of the target army including the regiments still in training
void UI::ArmyComposition(const Army* a, ArmyId target) {
    CountryId me = Me();
    const Country& c = w_->countries[me];
    int now[3] = {0, 0, 0}, add[3] = {0, 0, 0};
    float men = 0, addMen = 0;
    if (a) {
        for (auto& r : a->regiments) { now[(int)w_->unitTypes[r.type].category]++; men += r.strength; }
        for (auto& d : w_->armies)
            if (d.alive && d.owner == me && d.mergeInto == target)
                for (auto& r : d.regiments) { add[(int)w_->unitTypes[r.type].category]++; addMen += r.strength; }
    }
    for (auto& q : c.recruitQueue)
        if (q.targetArmy == target) { add[(int)w_->unitTypes[q.unitType].category]++; addMen += w_->unitTypes[q.unitType].men; }
    int total = now[0] + now[1] + now[2] + add[0] + add[1] + add[2];

    // the bar
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x, h = S(18);
    dl->AddRectFilled(p, {p.x + w, p.y + h}, RU32(0, 0, 0, 35), S(3));
    if (total > 0) {
        float x = p.x;
        const UnitCategory cats[3] = {UnitCategory::Infantry, UnitCategory::Cavalry, UnitCategory::Artillery};
        for (int k = 0; k < 3; ++k) {
            float fw = w * now[k] / total, fa = w * add[k] / total;
            ImU32 col = CategoryColor(cats[k]);
            if (fw > 0) dl->AddRectFilled({x, p.y}, {x + fw, p.y + h}, col);
            x += fw;
            if (fa > 0) {
                // regiments in training / on the march: lighter and hatched
                ImU32 light = (col & 0x00FFFFFF) | 0x70000000;
                dl->AddRectFilled({x, p.y}, {x + fa, p.y + h}, light);
                for (float hx = x - h; hx < x + fa; hx += S(6))
                    dl->AddLine({std::max(x, hx), p.y + h - std::max(0.f, x - hx)}, {std::min(x + fa, hx + h), p.y + std::max(0.f, hx + h - x - fa)},
                                RU32(255, 255, 255, 90));
                x += fa;
            }
        }
        dl->AddRect(p, {p.x + w, p.y + h}, RU32(60, 40, 30, 160), S(3));
    }
    ImGui::Dummy({w, h});
    const UnitCategory cats[3] = {UnitCategory::Infantry, UnitCategory::Cavalry, UnitCategory::Artillery};
    const char* names[3] = {"Infantry", "Cavalry", "Artillery"};
    for (int k = 0; k < 3; ++k) {
        if (k) ImGui::SameLine(0, S(16));
        ImGui::BeginGroup();
        IconItem(CategoryIcon(cats[k]), S(18));
        ImGui::SameLine();
        ImGui::Text("%d", now[k]);
        if (add[k]) {
            ImGui::SameLine(0, S(3));
            ImGui::TextColored(RCol(40, 110, 40), "+%d", add[k]);
        }
        ImGui::EndGroup();
        if (ImGui::BeginItemTooltip()) {
            ImGui::Text("%s: %d regiments now, %d more in training or on the march", names[k], now[k], add[k]);
            ImGui::EndTooltip();
        }
    }
    if (a) {
        int ideal = w_->ArmyIdealSize(*a);
        int lim = CommandLimitOf(*w_, *a);
        int regs = a->Size() + add[0] + add[1] + add[2];
        float after = men + addMen;
        ImVec4 bad = RCol(170, 60, 20);
        if (after > ideal) ImGui::TextColored(bad, "%.0f men after training - %d over the size limit of %d", after, (int)(after - ideal), ideal);
        else ImGui::Text("%.0f men after training (size limit %d)", after, ideal);
        if (regs > lim)
            ImGui::TextColored(bad, "%d regiments - command limit is %d (%s)", regs, lim,
                               a->general >= 0 ? "assign a field marshal or split the army" : "assign a general");
        else ImGui::Text("%d of %d regiments the commander can lead", regs, lim);
    }
}

void UI::RecruitWindow(UIState& st) {
    CountryId me = Me();
    if (me < 0) { st.recruitOpen = false; return; }
    Country& c = w_->countries[me];
    ImGuiIO& io = ImGui::GetIO();

    // the target must be one of our living armies
    if (st.recruitTarget != kNone) {
        if (st.recruitTarget < 0 || st.recruitTarget >= (int)w_->armies.size() || !w_->armies[st.recruitTarget].alive ||
            w_->armies[st.recruitTarget].owner != me || w_->armies[st.recruitTarget].regiments.empty())
            st.recruitTarget = kNone;
    }
    const Army* target = st.recruitTarget != kNone ? &w_->armies[st.recruitTarget] : nullptr;

    // provinces we can raise troops in, nearest to the army first
    ProvinceId loc = target ? target->location : kNone;
    if (recruitProvsFor_ != st.recruitTarget || recruitProvsLoc_ != loc || ImGui::GetFrameCount() - recruitProvsFrame_ > 240) {
        recruitProvs_.clear();
        if (target) recruitProvs_ = w_->RecruitProvincesFor(st.recruitTarget);
        else {
            for (auto& p : w_->provinces)
                if (!p.sea && p.owner == me && p.controller == me) recruitProvs_.push_back({p.id, 0.f});
            std::sort(recruitProvs_.begin(), recruitProvs_.end(),
                      [&](auto& a, auto& b) { return w_->provinces[a.first].name < w_->provinces[b.first].name; });
        }
        recruitProvsFor_ = st.recruitTarget;
        recruitProvsLoc_ = loc;
        recruitProvsFrame_ = ImGui::GetFrameCount();
    }
    float marchDays = -1;
    for (auto& pr : recruitProvs_) if (pr.first == st.recruitProvince) marchDays = pr.second;
    if (marchDays < 0) {
        // keep the province if it is still ours, otherwise take the nearest / capital
        st.recruitProvince = kNone;
        if (!recruitProvs_.empty()) {
            st.recruitProvince = recruitProvs_[0].first;
            marchDays = recruitProvs_[0].second;
            if (!target)
                for (auto& pr : recruitProvs_) if (pr.first == c.capital) st.recruitProvince = c.capital;
        }
    }

    ImGui::SetNextWindowSize({S(820), std::min(S(720), io.DisplaySize.y - S(120))}, ImGuiCond_Appearing);
    ImGui::SetNextWindowPos({io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.52f}, ImGuiCond_Appearing, {0.5f, 0.5f});
    bool open = true;
    if (!ImGui::Begin("Raise Regiments", &open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::End();
        if (!open) st.recruitOpen = false;
        return;
    }
    if (!open) st.recruitOpen = false;

    // ---- step 1: for which army ---------------------------------------------------------------
    ImGui::PushFont(fonts_.heading, 0);
    ImGui::TextColored(RCol(110, 38, 28), "1. For which army?");
    ImGui::PopFont();
    std::string preview = target ? target->name : std::string("Reserve - no army");
    if (target) preview += "  (" + std::to_string(target->Size()) + " regiments, " + w_->provinces[target->location].name + ")";
    ImGui::SetNextItemWidth(S(470));
    if (ImGui::BeginCombo("##target", preview.c_str())) {
        if (ImGui::Selectable("Reserve - no army (the regiments wait where they were raised)", st.recruitTarget == kNone)) st.recruitTarget = kNone;
        ImGui::Separator();
        for (auto& a : w_->armies) {
            if (!a.alive || a.owner != me || a.regiments.empty() || a.mergeInto != kNone) continue;
            char lbl[200];
            std::snprintf(lbl, sizeof lbl, "%s  -  %d regiments, %s%s##ta%d", a.name.c_str(), a.Size(), w_->provinces[a.location].name.c_str(),
                          a.general >= 0 ? ("  -  " + w_->generals[a.general].name).c_str() : "", a.id);
            if (ImGui::Selectable(lbl, st.recruitTarget == a.id)) st.recruitTarget = a.id;
        }
        ImGui::EndCombo();
    }
    if (target) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Show on map")) {
            st.selectedArmies = {target->id};
            st.focusRequest = {w_->provinces[target->location].cityX, w_->provinces[target->location].cityY};
        }
    }

    // ---- step 2: where -----------------------------------------------------------------------
    ImGui::Spacing();
    ImGui::PushFont(fonts_.heading, 0);
    ImGui::TextColored(RCol(110, 38, 28), "2. Raise them in");
    ImGui::PopFont();
    auto provLabel = [&](ProvinceId p, float d) {
        std::string s = w_->provinces[p].name;
        if (target) {
            if (p == target->location) s += "  -  joins at once";
            else { char b[48]; std::snprintf(b, sizeof b, "  -  %.0f days march", d); s += b; }
        } else if (p == c.capital) s += "  (capital)";
        return s;
    };
    ImGui::SetNextItemWidth(S(470));
    if (ImGui::BeginCombo("##prov", st.recruitProvince >= 0 ? provLabel(st.recruitProvince, marchDays).c_str() : "No province available",
                          ImGuiComboFlags_HeightLarge)) {
        for (auto& pr : recruitProvs_)
            if (ImGui::Selectable((provLabel(pr.first, pr.second) + "##p" + std::to_string(pr.first)).c_str(), pr.first == st.recruitProvince))
                st.recruitProvince = pr.first;
        ImGui::EndCombo();
    }
    if (st.recruitProvince >= 0) {
        ImGui::SameLine();
        if (target && marchDays > 0) ImGui::TextDisabled("The new regiments march to the army and join it on their own.");
        else if (target) ImGui::TextColored(RCol(40, 110, 40), "The army is here: regiments join as soon as they are trained.");
        else ImGui::TextDisabled("They wait as a reserve; send them to an army later.");
    }

    // resources
    ImGui::Spacing();
    ImGui::Separator();
    char buf[64];
    IconItem(Icon::Coin, S(18));
    ImGui::SameLine();
    ImGui::Text("%.0f gold", c.treasury);
    ImGui::SameLine(0, S(18));
    IconItem(Icon::Soldier, S(18));
    ImGui::SameLine();
    std::snprintf(buf, sizeof buf, "%.1fk manpower", c.manpower / 1000);
    ImGui::TextUnformatted(buf);
    for (int g = kEquipFirst; g < GoodCount; ++g) {
        ImGui::SameLine(0, S(18));
        ImGui::TextDisabled("%s", w_->goods[g].name.c_str());
        ImGui::SameLine(0, S(4));
        ImGui::Text("%.0f", c.stock[g]);
    }
    ImGui::Separator();

    // ---- main area: cards on the left, army preview and queue on the right ---------------------
    float rightW = S(300);
    ImGui::BeginChild("cards", {-rightW - ImGui::GetStyle().ItemSpacing.x, 0});
    ImGui::PushFont(fonts_.heading, 0);
    ImGui::TextColored(RCol(110, 38, 28), "3. Choose regiments");
    ImGui::PopFont();
    if (st.recruitProvince < 0) ImGui::TextDisabled("We control no province to raise troops in.");
    else {
        const UnitCategory cats[3] = {UnitCategory::Infantry, UnitCategory::Cavalry, UnitCategory::Artillery};
        for (UnitCategory cat : cats) {
            std::vector<int> list;
            for (size_t u = 0; u < w_->unitTypes.size(); ++u) {
                if (w_->unitTypes[u].category != cat) continue;
                std::string why;
                if (!w_->CanRecruit(c, (int)u, st.recruitProvince, &why) && HiddenReason(why)) continue;
                list.push_back((int)u);
            }
            if (list.empty()) continue;
            ImGui::Spacing();
            IconItem(CategoryIcon(cat), S(20));
            ImGui::SameLine();
            ImGui::TextUnformatted(CategoryName(cat));
            ImGui::Separator();
            float cw = std::floor((ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f);
            for (size_t i = 0; i < list.size(); ++i) {
                if (i % 2) ImGui::SameLine();
                RecruitCard(st, list[i], st.recruitProvince, cw);
            }
        }
    }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("side", {rightW, 0}, ImGuiChildFlags_Borders);
    ImGui::PushFont(fonts_.heading, 0);
    ImGui::TextUnformatted(target ? "The army after training" : "Reserve in training");
    ImGui::PopFont();
    ImGui::PushTextWrapPos(0);
    ArmyComposition(target, st.recruitTarget);
    ImGui::PopTextWrapPos();

    ImGui::Spacing();
    ImGui::PushFont(fonts_.heading, 0);
    ImGui::TextUnformatted("In training");
    ImGui::PopFont();
    ImGui::Separator();
    int shown = 0;
    for (size_t i = 0; i < c.recruitQueue.size(); ++i) {
        auto& q = c.recruitQueue[i];
        if (q.targetArmy != st.recruitTarget) continue;
        ++shown;
        ImGui::PushID((int)i);
        const UnitType& t = w_->unitTypes[q.unitType];
        IconItem(CategoryIcon(t.category), S(16));
        ImGui::SameLine();
        char lbl[128];
        std::snprintf(lbl, sizeof lbl, "%s, %s - %d d", t.name.c_str(), w_->provinces[q.province].name.c_str(), q.daysLeft);
        ImGui::ProgressBar(1.f - (float)q.daysLeft / std::max(1, q.totalDays), {-S(28), S(18)}, lbl);
        ImGui::SameLine();
        if (ImGui::SmallButton("x")) { w_->CancelRecruit(me, i); ImGui::PopID(); break; }
        if (ImGui::BeginItemTooltip()) { ImGui::Text("Cancel: men and equipment return, 75%% of the gold is refunded."); ImGui::EndTooltip(); }
        ImGui::PopID();
    }
    if (!shown) ImGui::TextDisabled("Nothing yet. Click \"Raise\" on a regiment.");
    if (target) {
        bool head = false;
        for (auto& d : w_->armies) {
            if (!d.alive || d.owner != me || d.mergeInto != st.recruitTarget) continue;
            if (!head) {
                ImGui::Spacing();
                ImGui::PushFont(fonts_.heading, 0);
                ImGui::TextUnformatted("On the march");
                ImGui::PopFont();
                ImGui::Separator();
                head = true;
            }
            float eta = w_->EstimateTravelDays(d, target->location);
            ImGui::Text("%d regiments from %s", d.Size(), w_->provinces[d.location].name.c_str());
            if (eta >= 0) { ImGui::SameLine(); ImGui::TextDisabled("~%.0f days", eta); }
        }
    }
    ImGui::EndChild();
    ImGui::End();
}

}  // namespace fh
