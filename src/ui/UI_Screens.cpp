// Full screens: military, generals, diplomacy, wars & peace, economy, production, research, population, ledger, help.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

#include "imgui.h"
#include "ui/Settings.h"
#include "ui/UI.h"

namespace fh {

static ImVec4 Col(int r, int g, int b, float a = 1.f) { return ImVec4(r / 255.f, g / 255.f, b / 255.f, a); }
static void Heading(ImFont* f, const char* t) {
    ImGui::PushFont(f, 0);
    ImGui::TextColored(Col(110, 38, 28), "%s", t);
    ImGui::PopFont();
    ImGui::Separator();
}
static void Tip(const char* t) {
    if (ImGui::BeginItemTooltip()) { ImGui::PushTextWrapPos(S(400)); ImGui::TextUnformatted(t); ImGui::PopTextWrapPos(); ImGui::EndTooltip(); }
}

// ---------------------------------------------------------------------------
void UI::MilitaryScreen(UIState& st) {
    if (!BeginScreen("Military", st, 1000, 700)) { EndScreen(); return; }
    CountryId me = Me();
    if (me < 0) { ImGui::TextDisabled("Observer mode"); EndScreen(); return; }
    Country& c = w_->countries[me];
    Heading(fonts_.heading, "Mobilisation");
    ImGui::Text("Recruitable population %.0fk  -  under arms %.0fk  -  permanently lost %.0fk  -  available %.0fk (ceiling %.0fk)",
                c.recruitablePop / 1000, c.menInService / 1000, c.manpowerLost / 1000, c.manpower / 1000, c.maxManpower / 1000);
    ImGui::TextDisabled("Killed, crippled and captured soldiers never return. A new generation slowly replaces them (about 1%% per month).");
    for (int l = 0; l < kLawCount; ++l) {
        const ConscriptionLaw& L = kLaws[l];
        bool cur = c.conscriptionLaw == l;
        std::string why;
        bool can = w_->CanChangeLaw(c, l, &why);
        if (cur) ImGui::PushStyleColor(ImGuiCol_Button, Col(150, 70, 45));
        ImGui::BeginDisabled(!cur && !can);
        char lbl[96];
        std::snprintf(lbl, sizeof lbl, "%s##law%d", L.name, l);
        if (ImGui::Button(lbl, {S(190), 0}) && !cur) w_->SetConscriptionLaw(me, l);
        ImGui::EndDisabled();
        if (cur) ImGui::PopStyleColor();
        if (ImGui::BeginItemTooltip()) {
            ImGui::Text("%s", L.desc);
            ImGui::Text("Recruitable: %.1f%% of the population", L.share * 100);
            ImGui::Text("Lost taxes and production: %.0f%%", L.econPenalty * 100);
            ImGui::Text("Stability target: %+.0f", L.stability);
            if (L.needsWar) ImGui::Text("Only while at war");
            if (!cur && !can) ImGui::TextColored(Col(160, 40, 30), "%s", why.c_str());
            ImGui::EndTooltip();
        }
        if (l + 1 < kLawCount) ImGui::SameLine();
    }
    ImGui::Spacing();
    Heading(fonts_.heading, "Army upkeep");
    float maint = (float)c.armyMaintenance;
    ImGui::SetNextItemWidth(S(260));
    if (ImGui::SliderFloat("Maintenance", &maint, 0.5f, 1.0f, "%.2f")) c.armyMaintenance = maint;
    Tip("Lower maintenance saves gold but slows morale recovery.");
    ImGui::SameLine();
    ImGui::Text("Monthly upkeep: %.1f gold", w_->ArmyUpkeep(c));
    ImGui::Spacing();
    Heading(fonts_.heading, "Recruitment");
    ImGui::PushStyleColor(ImGuiCol_Button, Col(150, 70, 45));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Col(175, 90, 55));
    ImGui::PushStyleColor(ImGuiCol_Text, Col(255, 245, 225));
    if (ImGui::Button("+  Raise regiments...  (R)", {S(240), S(28)})) {
        st.recruitOpen = true;
        st.recruitProvince = kNone;
        st.screen = Screen::None;
    }
    ImGui::PopStyleColor(3);
    Tip("Choose an army, a province and the regiments. New regiments join their army on their own when trained.");
    ImGui::SameLine();
    ImGui::TextDisabled("%d regiments in training", (int)c.recruitQueue.size());
    if (!c.recruitQueue.empty() &&
        ImGui::BeginTable("queue", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerH,
                          {0, std::min(S(150), (c.recruitQueue.size() + 1) * ImGui::GetFrameHeightWithSpacing())})) {
        ImGui::TableSetupColumn("Regiment");
        ImGui::TableSetupColumn("For");
        ImGui::TableSetupColumn("Progress", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, S(30));
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        for (size_t i = 0; i < c.recruitQueue.size(); ++i) {
            auto& q = c.recruitQueue[i];
            ImGui::PushID((int)i);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::Text("%s (%s)", w_->unitTypes[q.unitType].name.c_str(), w_->provinces[q.province].name.c_str());
            ImGui::TableNextColumn();
            if (q.targetArmy >= 0) {
                if (ImGui::Selectable(w_->armies[q.targetArmy].name.c_str())) { st.recruitOpen = true; st.recruitTarget = q.targetArmy; st.recruitProvince = q.province; st.screen = Screen::None; }
            } else ImGui::TextDisabled("Reserve");
            ImGui::TableNextColumn();
            char b[32];
            std::snprintf(b, sizeof b, "%d days", q.daysLeft);
            ImGui::ProgressBar(1.f - (float)q.daysLeft / std::max(1, q.totalDays), {-1, S(16)}, b);
            ImGui::TableNextColumn();
            bool cancel = ImGui::SmallButton("x");
            Tip("Cancel: men and equipment return, 75% of the gold is refunded.");
            ImGui::PopID();
            if (cancel) { w_->CancelRecruit(me, i); break; }
        }
        ImGui::EndTable();
    }
    ImGui::Spacing();
    Heading(fonts_.heading, "Armies");
    if (ImGui::BeginTable("armies", 7, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerH, {0, -4})) {
        ImGui::TableSetupColumn("Army");
        ImGui::TableSetupColumn("Commander");
        ImGui::TableSetupColumn("Location");
        ImGui::TableSetupColumn("Regiments");
        ImGui::TableSetupColumn("Men");
        ImGui::TableSetupColumn("Morale");
        ImGui::TableSetupColumn("Speed");
        ImGui::TableHeadersRow();
        for (auto& a : w_->armies) {
            if (!a.alive || a.owner != me || a.regiments.empty()) continue;
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (ImGui::Selectable((a.name + "##ma" + std::to_string(a.id)).c_str(), false, ImGuiSelectableFlags_SpanAllColumns)) {
                st.selectedArmies = {a.id};
                st.focusRequest = {w_->provinces[a.location].cityX, w_->provinces[a.location].cityY};
            }
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(a.general >= 0 ? w_->generals[a.general].name.c_str() : "-");
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(w_->provinces[a.location].name.c_str());
            int inf = 0, cav = 0, art = 0;
            for (auto& r : a.regiments) {
                auto cat = w_->unitTypes[r.type].category;
                (cat == UnitCategory::Infantry ? inf : cat == UnitCategory::Cavalry ? cav : art)++;
            }
            ImGui::TableNextColumn();
            ImGui::Text("%d / %d / %d", inf, cav, art);
            ImGui::TableNextColumn();
            int men = w_->ArmyMen(a);
            if (men > w_->ArmyIdealSize(a)) ImGui::TextColored(Col(170, 60, 20), "%d", men);
            else ImGui::Text("%d", men);
            ImGui::TableNextColumn();
            ImGui::Text("%.0f%%", w_->ArmyMorale(a) * 100);
            ImGui::TableNextColumn();
            ImGui::Text("%.0f", w_->ArmySpeed(a));
        }
        ImGui::EndTable();
    }
    EndScreen();
}

// ---------------------------------------------------------------------------
void UI::GeneralsScreen(UIState& st) {
    if (!BeginScreen("Generals", st, 900, 680)) { EndScreen(); return; }
    CountryId me = Me();
    if (me < 0) { ImGui::TextDisabled("Observer mode"); EndScreen(); return; }
    Country& c = w_->countries[me];
    int fm = w_->FieldMarshalCount(me);
    ImGui::Text("Field marshals: %d / %d    Generals: %d (typical for our rank: %d)", fm, w_->FieldMarshalLimit(c), (int)c.generals.size(), c.generalCount);
    ImGui::SameLine();
    ImGui::BeginDisabled(c.treasury < 60);
    if (ImGui::Button("Hire a general (60 gold)")) w_->HireGeneral(me, false);
    ImGui::EndDisabled();
    ImGui::TextDisabled("Generals gain experience in battle. At 100 experience they can be promoted to Field Marshal (costs 10 prestige):");
    ImGui::TextDisabled("command limit 40 regiments instead of 20, +15,000 men before size penalties, better attack, defence and morale.");
    ImGui::Separator();
    ImGui::BeginChild("gl", {0, 0});
    for (GeneralId g : c.generals) {
        General& ge = w_->generals[g];
        if (!ge.alive) continue;
        ImGui::PushID(g);
        ImGui::BeginGroup();
        GeneralCard(ge, st, false);
        ImGui::EndGroup();
        ImGui::SameLine(S(560));
        ImGui::BeginGroup();
        if (ge.army >= 0) {
            ImGui::Text("Commands %s", w_->armies[ge.army].name.c_str());
            if (ImGui::SmallButton("Show")) { st.selectedArmies = {ge.army}; auto& p = w_->provinces[w_->armies[ge.army].location]; st.focusRequest = {p.cityX, p.cityY}; }
            ImGui::SameLine();
            if (ImGui::SmallButton("Relieve")) w_->UnassignGeneral(g);
        } else {
            ImGui::TextDisabled("Unassigned");
            if (ImGui::BeginCombo("##as", "Assign to...", ImGuiComboFlags_WidthFitPreview)) {
                for (auto& a : w_->armies)
                    if (a.alive && a.owner == me && !a.regiments.empty())
                        if (ImGui::Selectable((a.name + (a.general >= 0 ? " (has commander)" : "") + "##a" + std::to_string(a.id)).c_str())) {
                            if (a.general >= 0) w_->UnassignGeneral(a.general);
                            w_->AssignGeneral(g, a.id);
                        }
                ImGui::EndCombo();
            }
        }
        if (!ge.fieldMarshal) {
            std::string why;
            ImGui::ProgressBar(std::min(1.f, ge.xp / 100.f), {S(150), S(14)}, "experience");
            ImGui::SameLine();
            if (ImGui::SmallButton("Promote")) {
                if (!w_->PromoteGeneral(g, &why)) w_->Log(MsgType::Info, "Cannot promote " + ge.name + ": " + why);
            }
        }
        ImGui::EndGroup();
        ImGui::Separator();
        ImGui::PopID();
    }
    ImGui::EndChild();
    EndScreen();
}

// ---------------------------------------------------------------------------
void UI::DiplomacyScreen(UIState& st) {
    if (!BeginScreen("Diplomacy", st, 1100, 720)) { EndScreen(); return; }
    CountryId me = Me();
    if (me < 0) { ImGui::TextDisabled("Observer mode"); EndScreen(); return; }
    Country& M = w_->countries[me];
    ImGui::BeginChild("clist", {S(300), 0}, ImGuiChildFlags_Borders);
    std::vector<CountryId> list;
    for (auto& c : w_->countries) if (c.alive && c.id != me) list.push_back(c.id);
    std::sort(list.begin(), list.end(), [&](CountryId a, CountryId b) {
        if (w_->countries[a].rank != w_->countries[b].rank) return w_->countries[a].rank < w_->countries[b].rank;
        return w_->countries[a].name < w_->countries[b].name;
    });
    for (CountryId id : list) {
        const Country& c = w_->countries[id];
        Flag(c.flag, S(24), S(16));
        ImGui::SameLine();
        std::string tag;
        if (w_->AtWar(me, id)) tag = "  [war]";
        else if (w_->Allied(me, id)) tag = "  [ally]";
        else if (w_->IsSubjectOf(id, me)) tag = "  [subject]";
        if (ImGui::Selectable((c.name + tag + "##d" + std::to_string(id)).c_str(), st.diploTarget == id)) st.diploTarget = id;
    }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("cdetail", {0, 0});
    CountryId t = st.diploTarget;
    if (t < 0 || !w_->countries[t].alive) { ImGui::TextDisabled("Select a nation on the left or on the map."); ImGui::EndChild(); EndScreen(); return; }
    Country& T = w_->countries[t];
    Flag(T.flag, S(60), S(40));
    ImGui::SameLine();
    ImGui::BeginGroup();
    ImGui::PushFont(fonts_.heading, 0);
    ImGui::TextUnformatted(T.name.c_str());
    ImGui::PopFont();
    ImGui::Text("%s  -  %s  -  %s", T.government.c_str(), T.rank == 0 ? "Great Power" : T.rank == 1 ? "Major Power" : "Minor Power", w_->cultures[T.culture].name.c_str());
    if (T.overlord >= 0) ImGui::TextColored(Col(140, 90, 20), "Puppet of %s", w_->countries[T.overlord].name.c_str());
    ImGui::EndGroup();
    ImGui::Text("Population %.1fM   Provinces %d   Army %.0fk men   Manufactories %d   Treasury %.0f", T.population / 1e6, w_->CountryProvinceCount(t),
                w_->MilitaryStrength(t) > 0 ? [&] { double m = 0; for (auto& a : w_->armies) if (a.alive && a.owner == t) m += w_->ArmyMen(a); return m / 1000; }() : 0.0,
                T.factories, T.treasury);
    ImGui::Separator();
    // opinion
    float op = w_->Opinion(t, me);
    ImGui::Text("Their opinion of us: %+.0f", op);
    if (ImGui::BeginItemTooltip()) {
        for (auto& [k, v] : w_->OpinionBreakdown(t, me)) ImGui::TextColored(v >= 0 ? Col(40, 110, 40) : Col(150, 40, 30), "%+5.0f  %s", v, k.c_str());
        ImGui::EndTooltip();
    }
    Relation& r = w_->Rel(me, t);
    Relation& rt = w_->Rel(t, me);
    std::string status;
    if (w_->AtWar(me, t)) status += "At war. ";
    if (r.alliance) status += "Allied. ";
    if (r.nap) status += "Non-aggression pact. ";
    if (r.trade) status += "Trade agreement. ";
    if (r.rival) status += "Rivals. ";
    if (r.embargo) status += "We embargo them. ";
    if (rt.embargo) status += "They embargo us. ";
    if (rt.access) status += "We have military access. ";
    if (r.access) status += "They have military access. ";
    if (r.guarantee) status += "We guarantee them. ";
    if (rt.guarantee) status += "They guarantee us. ";
    if (w_->HasTruce(me, t)) status += "Truce until " + Date::FromSerial(r.truceUntil).Short() + ". ";
    ImGui::TextWrapped("%s", status.empty() ? "No special relations." : status.c_str());
    ImGui::Spacing();
    Heading(fonts_.heading, "Actions");
    bool atWar = w_->AtWar(me, t);
    auto action = [&](const char* label, bool enabled, const World::Evaluation* ev, auto fn) {
        ImGui::BeginDisabled(!enabled);
        if (ImGui::Button(label, {S(250), 0})) fn();
        ImGui::EndDisabled();
        if (ev) EvalTooltip(*ev);
    };
    ImGui::BeginGroup();
    {
        auto e = w_->EvaluateAlliance(me, t);
        if (!r.alliance) action("Propose alliance", !atWar && M.overlord < 0, &e, [&] { w_->ProposeAlliance(me, t); });
        else action("Break alliance", true, nullptr, [&] { w_->BreakAlliance(me, t); });
        auto n = w_->EvaluateNAP(me, t);
        action("Propose non-aggression pact", !atWar && !r.nap, &n, [&] { w_->ProposeNAP(me, t); });
        auto tr = w_->EvaluateTrade(me, t);
        action("Propose trade agreement", !atWar && !r.trade, &tr, [&] { w_->ProposeTrade(me, t); });
        Tip("Trade partners sell us strategic resources first and 15% cheaper.");
        auto ac = w_->EvaluateAccess(me, t);
        action("Request military access", !atWar && !rt.access, &ac, [&] { w_->RequestAccess(me, t); });
    }
    ImGui::EndGroup();
    ImGui::SameLine();
    ImGui::BeginGroup();
    {
        bool improving = std::find(M.improvingWith.begin(), M.improvingWith.end(), t) != M.improvingWith.end();
        char lbl[64];
        std::snprintf(lbl, sizeof lbl, "%s (%d/%d diplomats)", improving ? "Stop improving relations" : "Improve relations", (int)M.improvingWith.size(), M.Diplomats());
        action(lbl, !atWar, nullptr, [&] { if (improving) w_->StopImproveRelations(me, t); else w_->StartImproveRelations(me, t); });
        double gift = std::max(10.0, std::round(M.budget.Income() * 0.5));
        std::snprintf(lbl, sizeof lbl, "Send a gift (%.0f gold)", gift);
        action(lbl, !atWar && M.treasury >= gift, nullptr, [&] { w_->SendGift(me, t, gift); });
        action(r.embargo ? "Lift embargo" : "Declare embargo", !atWar, nullptr, [&] { w_->SetEmbargo(me, t, !r.embargo); });
        Tip("An embargo blocks all resource trade between our nations and hurts their trade efficiency.");
        action(r.guarantee ? "Revoke guarantee" : "Guarantee independence", !atWar, nullptr, [&] { w_->SetGuarantee(me, t, !r.guarantee); });
    }
    ImGui::EndGroup();
    ImGui::Spacing();
    std::string why;
    if (!atWar) {
        bool can = w_->CanDeclareWar(me, t, &why);
        ImGui::PushStyleColor(ImGuiCol_Button, Col(170, 70, 50));
        ImGui::BeginDisabled(!can);
        if (ImGui::Button("Declare war...", {S(250), 0})) { st.declareOpen = true; st.declareTarget = t; st.declareGoal = 0; st.declareProvince = kNone; }
        ImGui::EndDisabled();
        ImGui::PopStyleColor();
        if (!can) { ImGui::SameLine(); ImGui::TextColored(Col(150, 40, 30), "%s", why.c_str()); }
    } else {
        War* wr = w_->WarBetween(me, t);
        if (wr && ImGui::Button("Negotiate peace...", {S(250), 0})) {
            st.peaceOpen = true;
            st.peace = PeaceOffer{};
            st.peace.warId = wr->id;
            st.peace.from = me;
            st.peace.to = wr->Leader(1 - wr->SideOf(me)) == t || wr->SideOf(t) >= 0 ? t : wr->Leader(1 - wr->SideOf(me));
            st.peace.fromIsWinner = w_->WarScoreFor(*wr, me) >= 0;
        }
    }
    ImGui::EndChild();
    EndScreen();
}

void UI::DeclareWarDialog(UIState& st) {
    CountryId me = Me();
    if (me < 0 || st.declareTarget < 0) { st.declareOpen = false; return; }
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos({io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f}, ImGuiCond_Appearing, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({S(520), 0});
    bool open = true;
    ImGui::Begin("Declare war", &open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
    const Country& T = w_->countries[st.declareTarget];
    ImGui::Text("War against %s", T.name.c_str());
    if (T.overlord >= 0) ImGui::TextColored(Col(150, 40, 30), "They are a puppet: we will fight their overlord %s.", w_->countries[T.overlord].name.c_str());
    static const char* goals[] = {"Conquest (take a province)", "Make them our puppet", "Humiliate them", "Force an embargo"};
    ImGui::Combo("War goal", &st.declareGoal, goals, 4);
    if (st.declareGoal == 0) {
        std::string cur = st.declareProvince >= 0 ? w_->provinces[st.declareProvince].name : "Choose a province";
        if (ImGui::BeginCombo("Target", cur.c_str())) {
            for (auto& p : w_->provinces)
                if (!p.sea && p.owner == st.declareTarget)
                    if (ImGui::Selectable((p.name + (p.HasCore(me) ? " (our core)" : "")).c_str(), st.declareProvince == p.id)) st.declareProvince = p.id;
            ImGui::EndCombo();
        }
    }
    // allies that would join
    std::string joiners;
    for (auto& c : w_->countries)
        if (c.alive && c.id != st.declareTarget && (w_->Allied(c.id, st.declareTarget) || w_->Rel(c.id, st.declareTarget).guarantee || w_->IsSubjectOf(c.id, st.declareTarget)))
            joiners += (joiners.empty() ? "" : ", ") + c.name;
    ImGui::TextWrapped("Likely to defend them: %s", joiners.empty() ? "nobody" : joiners.c_str());
    if (!w_->HasClaim(me, st.declareTarget)) ImGui::TextColored(Col(150, 70, 20), "We have no claim: infamy and opinion penalties will be higher.");
    if (w_->Rel(me, st.declareTarget).nap) ImGui::TextColored(Col(150, 40, 30), "Breaking our non-aggression pact will cost stability and prestige.");
    ImGui::Separator();
    bool ok = st.declareGoal != 0 || st.declareProvince >= 0;
    ImGui::BeginDisabled(!ok);
    if (ImGui::Button("Declare war!", {S(200), 0})) {
        WarGoal g = st.declareGoal == 0 ? WarGoal::Conquest : st.declareGoal == 1 ? WarGoal::Puppet : st.declareGoal == 2 ? WarGoal::Humiliate : WarGoal::Embargo;
        w_->DeclareWar(me, st.declareTarget, g, st.declareProvince);
        st.declareOpen = false;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel", {S(120), 0})) st.declareOpen = false;
    ImGui::End();
    if (!open) st.declareOpen = false;
}

// ---------------------------------------------------------------------------
void UI::WarsScreen(UIState& st) {
    if (!BeginScreen("Wars", st, 1000, 640)) { EndScreen(); return; }
    CountryId me = Me();
    bool any = false;
    for (auto& wr : w_->wars) {
        if (!wr.active) continue;
        bool ours = me >= 0 && wr.SideOf(me) >= 0;
        if (me >= 0 && !ours && !ImGui::GetIO().KeyCtrl) continue;
        any = true;
        ImGui::PushID(wr.id);
        Heading(fonts_.heading, wr.name.c_str());
        double ws = w_->WarScore(wr);
        ImGui::Text("Goal: %s%s   Started %s   Battle score %+.0f", WarGoalName(wr.goal), wr.goalTarget >= 0 ? (" (" + w_->countries[wr.goalTarget].name + ")").c_str() : "",
                    wr.start.Short().c_str(), wr.battleScore);
        // war score bar
        ImVec2 p = ImGui::GetCursorScreenPos();
        float wdt = ImGui::GetContentRegionAvail().x, h = 18;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p, {p.x + wdt, p.y + h}, IM_COL32(200, 180, 140, 255));
        float mid = p.x + wdt * 0.5f, x = mid + (float)ws / 100.f * wdt * 0.5f;
        dl->AddRectFilled({std::min(mid, x), p.y}, {std::max(mid, x), p.y + h}, ws >= 0 ? IM_COL32(60, 120, 60, 255) : IM_COL32(160, 50, 40, 255));
        dl->AddLine({mid, p.y}, {mid, p.y + h}, IM_COL32(40, 30, 20, 255), 2);
        char b[64];
        std::snprintf(b, sizeof b, "War score %+.0f%% (attackers)", ws);
        dl->AddText({p.x + 6, p.y + 1}, IM_COL32(30, 20, 10, 255), b);
        ImGui::Dummy({wdt, h});
        if (ImGui::BeginTable("sides", 2, ImGuiTableFlags_BordersInnerV)) {
            for (int s = 0; s < 2; ++s) {
                ImGui::TableNextColumn();
                ImGui::TextDisabled("%s  (losses %.0f)", s == 0 ? "Attackers" : "Defenders", wr.casualties[s]);
                for (CountryId c : s == 0 ? wr.attackers : wr.defenders) {
                    Flag(w_->countries[c].flag, S(22), S(14));
                    ImGui::SameLine();
                    ImGui::Text("%s%s", w_->countries[c].name.c_str(), c == wr.Leader(s) ? " (leader)" : "");
                }
            }
            ImGui::EndTable();
        }
        if (ours) {
            int mySide = wr.SideOf(me);
            CountryId enemyLeader = wr.Leader(1 - mySide);
            if (ImGui::Button("Negotiate peace...")) {
                st.peaceOpen = true;
                st.peace = PeaceOffer{};
                st.peace.warId = wr.id;
                st.peace.from = me;
                st.peace.to = enemyLeader;
                st.peace.fromIsWinner = w_->WarScoreFor(wr, me) >= 0;
            }
            if (wr.Leader(mySide) != me) {
                ImGui::SameLine();
                if (ImGui::Button("Leave the war")) ImGui::OpenPopup("leave");
                if (ImGui::BeginPopup("leave")) {
                    ImGui::Text("Abandon our allies? This costs prestige and their trust.");
                    if (ImGui::Button("Leave")) { w_->countries[me].prestige -= 10; w_->LeaveWar(wr, me); ImGui::CloseCurrentPopup(); }
                    ImGui::EndPopup();
                }
            }
        }
        ImGui::Spacing();
        ImGui::PopID();
    }
    if (!any) ImGui::TextDisabled("We are at peace. (Hold Ctrl to see all wars in the world.)");
    else ImGui::TextDisabled("Hold Ctrl to see all wars in the world.");
    EndScreen();
}

void UI::PeaceDialog(UIState& st) {
    CountryId me = Me();
    if (me < 0 || st.peace.warId < 0 || !w_->wars[st.peace.warId].active) { st.peaceOpen = false; return; }
    War& wr = w_->wars[st.peace.warId];
    PeaceOffer& o = st.peace;
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos({io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f}, ImGuiCond_Appearing, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({S(820), S(620)}, ImGuiCond_Appearing);
    bool open = true;
    ImGui::PushFont(fonts_.heading, 0);
    ImGui::Begin("Peace negotiations", &open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopFont();
    double ws = w_->WarScoreFor(wr, me);
    ImGui::Text("%s  -  our war score: %+.0f%%", wr.name.c_str(), ws);
    // negotiating partner: any enemy (separate peace) or their leader
    int mySide = wr.SideOf(me);
    std::vector<CountryId> enemies = mySide == 0 ? wr.defenders : wr.attackers;
    if (ImGui::BeginCombo("Negotiate with", w_->countries[o.to].name.c_str())) {
        for (CountryId e : enemies)
            if (w_->countries[e].overlord < 0 || std::find(enemies.begin(), enemies.end(), w_->countries[e].overlord) == enemies.end())
                if (ImGui::Selectable(w_->countries[e].name.c_str(), o.to == e)) { o.to = e; o.terms.clear(); }
        ImGui::EndCombo();
    }
    bool demand = o.fromIsWinner;
    if (ImGui::RadioButton("Demand concessions", demand)) { o.fromIsWinner = true; o.terms.clear(); }
    ImGui::SameLine();
    if (ImGui::RadioButton("Offer concessions", !demand)) { o.fromIsWinner = false; o.terms.clear(); }
    CountryId loser = o.fromIsWinner ? o.to : me;
    CountryId winner = o.fromIsWinner ? me : o.to;
    ImGui::Separator();
    auto has = [&](TermType t, int target) {
        for (auto& x : o.terms) if (x.type == t && x.target == target) return true;
        return false;
    };
    auto toggle = [&](TermType t, int target) {
        for (size_t i = 0; i < o.terms.size(); ++i)
            if (o.terms[i].type == t && o.terms[i].target == target) { o.terms.erase(o.terms.begin() + i); return; }
        o.terms.push_back({t, target});
    };
    ImGui::BeginChild("terms", {S(480), -S(80)}, ImGuiChildFlags_Borders);
    ImGui::TextDisabled("Provinces of %s", w_->countries[loser].name.c_str());
    // provinces of the loser and its subjects
    std::vector<CountryId> losers = {loser};
    for (CountryId s : w_->Subjects(loser)) losers.push_back(s);
    for (auto& p : w_->provinces) {
        if (p.sea || std::find(losers.begin(), losers.end(), p.owner) == losers.end()) continue;
        bool sel = has(TermType::Province, p.id);
        PeaceTerm pt{TermType::Province, p.id};
        char lbl[128];
        std::snprintf(lbl, sizeof lbl, "%s%s%s  (%.0f)##pv%d", p.name.c_str(), p.controller != p.owner ? " [occupied]" : "", p.HasCore(winner) ? " [core]" : "",
                      w_->TermCost(o, pt), p.id);
        if (ImGui::Selectable(lbl, sel)) toggle(TermType::Province, p.id);
    }
    ImGui::Spacing();
    ImGui::TextDisabled("Other terms");
    auto term = [&](const char* name, TermType t, int target, const char* tip) {
        PeaceTerm pt{t, target};
        char lbl[160];
        std::snprintf(lbl, sizeof lbl, "%s  (%.0f)##t%d_%d", name, w_->TermCost(o, pt), (int)t, target);
        if (ImGui::Selectable(lbl, has(t, target))) toggle(t, target);
        if (tip) Tip(tip);
    };
    if (w_->countries[loser].overlord < 0) term(("Make " + w_->countries[loser].name + " our puppet").c_str(), TermType::Puppet, loser,
                                               "A puppet state follows our foreign policy, joins our wars and pays a quarter of its taxes as tribute.");
    for (CountryId r : w_->Releasables(loser))
        term(("Release " + w_->countries[r].name + " as our puppet").c_str(), TermType::Release, r, "Carve a new nation from their lands; it becomes our puppet.");
    term("War reparations", TermType::Reparations, loser, "They pay part of their income for five years.");
    term("Humiliate", TermType::Humiliate, loser, "Prestige for us, shame for them.");
    term("Join our embargo", TermType::Embargo, loser, "They must embargo our enemies.");
    term("Break their alliances", TermType::BreakAlliances, loser, nullptr);
    term(("Annex " + w_->countries[loser].name + " entirely").c_str(), TermType::AnnexAll, loser, nullptr);
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("summary", {0, -S(80)}, ImGuiChildFlags_Borders);
    double cost = w_->OfferCost(o);
    ImGui::Text("Value of the terms: %.0f", cost);
    if (o.fromIsWinner) ImGui::Text("Our war score: %+.0f", ws);
    ImGui::Separator();
    for (auto& t : o.terms) {
        std::string d;
        switch (t.type) {
            case TermType::Province: d = "Cede " + w_->provinces[t.target].name; break;
            case TermType::Puppet: d = "Puppet " + w_->countries[t.target].name; break;
            case TermType::Release: d = "Release " + w_->countries[t.target].name; break;
            case TermType::Reparations: d = "Reparations"; break;
            case TermType::Humiliate: d = "Humiliation"; break;
            case TermType::Embargo: d = "Embargo"; break;
            case TermType::BreakAlliances: d = "Break alliances"; break;
            case TermType::AnnexAll: d = "Annex " + w_->countries[t.target].name; break;
        }
        ImGui::BulletText("%s (%.0f)", d.c_str(), w_->TermCost(o, t));
    }
    ImGui::EndChild();
    auto ev = w_->EvaluatePeace(o);
    ImGui::TextColored(ev.accept ? Col(40, 120, 40) : Col(160, 40, 30), "%s (%+.0f)", ev.accept ? "They are likely to accept." : "They will refuse.", ev.score);
    EvalTooltip(ev);
    if (ImGui::Button("Send the offer", {S(200), 0})) {
        if (ev.accept) { w_->ApplyPeace(o); st.peaceOpen = false; }
        else w_->Log(MsgType::Diplomacy, w_->countries[o.to].name + " has rejected our peace offer.");
    }
    ImGui::SameLine();
    if (ImGui::Button("White peace terms", {S(200), 0})) o.terms.clear();
    ImGui::SameLine();
    if (ImGui::Button("Close", {S(120), 0})) st.peaceOpen = false;
    ImGui::End();
    if (!open) st.peaceOpen = false;
}

// ---------------------------------------------------------------------------
static void Plot(const char* label, const std::vector<float>& v, float h) {
    if (v.empty()) { ImGui::TextDisabled("%s: no data yet", label); return; }
    float mn = *std::min_element(v.begin(), v.end()), mx = *std::max_element(v.begin(), v.end());
    ImGui::PlotLines(label, v.data(), (int)v.size(), 0, nullptr, std::min(0.f, mn), mx * 1.1f + 1, {-1, h});
}

void UI::EconomyScreen(UIState& st) {
    if (!BeginScreen("Economy", st, 900, 680)) { EndScreen(); return; }
    CountryId me = Me();
    if (me < 0) { ImGui::TextDisabled("Observer mode"); EndScreen(); return; }
    Country& c = w_->countries[me];
    const MonthlyBudget& b = c.budget;
    if (ImGui::BeginTable("budget", 2, ImGuiTableFlags_BordersInnerV)) {
        ImGui::TableNextColumn();
        Heading(fonts_.heading, "Income (last month)");
        ImGui::Text("Taxes             %8.1f", b.tax);
        Tip("Population x literacy x tax rate, reduced by low stability, devastation, occupation and harsh conscription.");
        ImGui::Text("Trade & exports   %8.1f", b.trade);
        ImGui::Text("Tribute           %8.1f", b.tribute);
        ImGui::Text("Reparations       %8.1f", b.reparations);
        ImGui::Separator();
        ImGui::Text("Total             %8.1f", b.Income());
        ImGui::TableNextColumn();
        Heading(fonts_.heading, "Expenses");
        ImGui::Text("Army upkeep       %8.1f", b.armyUpkeep);
        ImGui::Text("Education         %8.1f", b.education);
        ImGui::Text("Administration    %8.1f", b.administration);
        ImGui::Text("Imports           %8.1f", b.imports);
        ImGui::Text("Tribute paid      %8.1f", b.paidTribute);
        ImGui::Separator();
        ImGui::Text("Total             %8.1f", b.Expenses());
        ImGui::EndTable();
    }
    ImGui::Text("Balance %+.1f per month   Treasury %.0f   Trade efficiency %.0f%%", b.Income() - b.Expenses(), c.treasury, c.tradeEfficiency * 100);
    Heading(fonts_.heading, "Policy");
    float tax = (float)c.taxRate, edu = (float)c.eduSpending;
    ImGui::SetNextItemWidth(S(300));
    if (ImGui::SliderFloat("Tax rate", &tax, 0.1f, 0.9f, "%.2f")) c.taxRate = tax;
    Tip("Higher taxes bring gold but lower stability.");
    ImGui::SetNextItemWidth(S(300));
    if (ImGui::SliderFloat("Education spending", &edu, 0.0f, 1.0f, "%.2f")) c.eduSpending = edu;
    Tip("Education raises literacy, which speeds up research, raises taxes and makes manufactories more productive.");
    ImGui::Text("Literacy %.1f%%   Birth rate %.1f%%   Mortality %.1f%%   Population %.2fM", c.literacy * 100, (c.birthRate + c.mods.birthRate) * 100,
                (c.mortality + c.mods.mortality) * 100, c.population / 1e6);
    Heading(fonts_.heading, "Food");
    ImGui::Text("Grain: produced %.1f, consumed %.1f, granaries %.0f%s", c.lastProduction[Grain], c.lastConsumption[Grain], c.stock[Grain], c.famine ? "  -  FAMINE!" : "");
    ImGui::Text("Wine: produced %.1f, consumed %.1f, cellars %.0f", c.lastProduction[Wine], c.lastConsumption[Wine], c.stock[Wine]);
    Heading(fonts_.heading, "History (last 20 years)");
    Plot("Treasury", c.historyTreasury, 90);
    Plot("Men under arms", c.historyArmy, 90);
    EndScreen();
}

void UI::ProductionScreen(UIState& st) {
    if (!BeginScreen("Production & Resources", st, 980, 700)) { EndScreen(); return; }
    CountryId me = Me();
    if (me < 0) { ImGui::TextDisabled("Observer mode"); EndScreen(); return; }
    Country& c = w_->countries[me];
    Heading(fonts_.heading, "Manufactories");
    ImGui::Text("Manufactories: %d   Under construction: %d (%.0f/180 days)", c.factories, c.factoriesBuilding, c.factoryProgress);
    ImGui::SameLine();
    std::string why;
    char lbl[64];
    std::snprintf(lbl, sizeof lbl, "Build a manufactory (%.0f gold)", w_->FactoryCost(c));
    ImGui::BeginDisabled(c.treasury < w_->FactoryCost(c) || c.factoriesBuilding >= 3);
    if (ImGui::Button(lbl)) w_->BuildFactory(me, &why);
    ImGui::EndDisabled();
    ImGui::Checkbox("Assign production lines automatically", &c.autoLines);
    ImGui::SameLine();
    ImGui::Checkbox("Import missing resources automatically", &c.autoImport);
    int used = 0;
    for (int i = 0; i < kEquipCount; ++i) used += c.factoryLines[i];
    if (ImGui::BeginTable("lines", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
        ImGui::TableSetupColumn("Equipment");
        ImGui::TableSetupColumn("Manufactories", ImGuiTableColumnFlags_WidthFixed, S(150));
        ImGui::TableSetupColumn("Needs per manufactory");
        ImGui::TableSetupColumn("Efficiency", ImGuiTableColumnFlags_WidthFixed, S(90));
        ImGui::TableSetupColumn("Output / month", ImGuiTableColumnFlags_WidthFixed, S(110));
        ImGui::TableSetupColumn("Stockpile", ImGuiTableColumnFlags_WidthFixed, S(90));
        ImGui::TableHeadersRow();
        for (int i = 0; i < kEquipCount; ++i) {
            const GoodInfo& g = w_->goods[kEquipFirst + i];
            ImGui::PushID(i);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(g.name.c_str());
            ImGui::TableNextColumn();
            ImGui::BeginDisabled(c.autoLines);
            if (ImGui::SmallButton("-") && c.factoryLines[i] > 0) c.factoryLines[i]--;
            ImGui::SameLine();
            ImGui::Text("%2d", c.factoryLines[i]);
            ImGui::SameLine();
            if (ImGui::SmallButton("+") && used < c.factories) c.factoryLines[i]++;
            ImGui::EndDisabled();
            ImGui::TableNextColumn();
            std::string need;
            for (int r = 0; r < GoodCount; ++r)
                if (g.inputs[r] > 0) { char b[48]; std::snprintf(b, sizeof b, "%s%.1f %s", need.empty() ? "" : ", ", g.inputs[r], w_->goods[r].name.c_str()); need += b; }
            ImGui::TextUnformatted(need.c_str());
            ImGui::TableNextColumn();
            ImGui::TextColored(c.lineEfficiency[i] < 0.75 ? Col(160, 50, 30) : Col(40, 110, 40), "%.0f%%", c.lineEfficiency[i] * 100);
            ImGui::TableNextColumn();
            ImGui::Text("%.1f", c.lastProduction[kEquipFirst + i]);
            ImGui::TableNextColumn();
            ImGui::Text("%.0f", c.stock[kEquipFirst + i]);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (!c.autoLines && used < c.factories) ImGui::TextColored(Col(150, 70, 20), "%d manufactories are idle.", c.factories - used);
    ImGui::TextDisabled("Regiments need equipment when raised and when reinforced; muskets, coats, guns and horses also wear out every month.");
    Heading(fonts_.heading, "Strategic resources (per month)");
    ImGui::TextDisabled("Resources are not stockpiled (as in HOI4): what is produced is used, traded or lost. Shortages slow the manufactories.");
    if (ImGui::BeginTable("res", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
        ImGui::TableSetupColumn("Resource");
        ImGui::TableSetupColumn("Produced");
        ImGui::TableSetupColumn("Needed");
        ImGui::TableSetupColumn("Imported");
        ImGui::TableSetupColumn("Exported");
        ImGui::TableSetupColumn("Balance");
        ImGui::TableHeadersRow();
        for (int g = 0; g < GoodCount; ++g) {
            if (!IsStrategic(g)) continue;
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(w_->goods[g].name.c_str());
            ImGui::TableNextColumn(); ImGui::Text("%.1f", c.resProduced[g]);
            ImGui::TableNextColumn(); ImGui::Text("%.1f", c.resNeeded[g]);
            ImGui::TableNextColumn(); ImGui::Text("%.1f", c.resImported[g]);
            ImGui::TableNextColumn(); ImGui::Text("%.1f", c.resExported[g]);
            double bal = c.resProduced[g] + c.resImported[g] - c.resExported[g] - c.resNeeded[g];
            ImGui::TableNextColumn(); ImGui::TextColored(bal < -0.05 ? Col(160, 50, 30) : Col(40, 110, 40), "%+.1f", bal);
        }
        ImGui::EndTable();
    }
    EndScreen();
}

// ---------------------------------------------------------------------------
void UI::ResearchScreen(UIState& st) {
    if (!BeginScreen("Research", st, 1100, 720)) { EndScreen(); return; }
    CountryId me = Me();
    if (me < 0) { ImGui::TextDisabled("Observer mode"); EndScreen(); return; }
    Country& c = w_->countries[me];
    if (c.currentTech >= 0) {
        const Tech& t = w_->techs[c.currentTech];
        char b[128];
        std::snprintf(b, sizeof b, "%s  %.0f / %.0f", t.name.c_str(), c.researchProgress, t.cost);
        ImGui::ProgressBar((float)(c.researchProgress / t.cost), {-1, 0}, b);
    } else {
        ImGui::TextColored(Col(150, 70, 20), "No research selected! %.0f points stored.", c.researchProgress);
    }
    ImGui::Text("%.0f research points per month (literacy %.0f%%, education %.0f%%)", c.researchPerMonth, c.literacy * 100, c.eduSpending * 100);
    ImGui::Separator();
    if (ImGui::BeginTable("cats", 3, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY, {0, -4})) {
        const char* cats[3] = {"army", "economy", "society"};
        const char* names[3] = {"Army", "Economy", "Society"};
        for (int k = 0; k < 3; ++k) ImGui::TableSetupColumn(names[k]);
        ImGui::TableHeadersRow();
        ImGui::TableNextRow();
        for (int k = 0; k < 3; ++k) {
            ImGui::TableNextColumn();
            for (size_t i = 0; i < w_->techs.size(); ++i) {
                const Tech& t = w_->techs[i];
                if (t.category != cats[k]) continue;
                bool done = c.techs[i], can = w_->CanResearch(c, (int)i), cur = c.currentTech == (int)i;
                ImGui::PushID((int)i);
                ImVec4 bc = done ? Col(150, 180, 120) : cur ? Col(214, 160, 90) : can ? Col(214, 196, 150) : Col(190, 180, 160);
                ImGui::PushStyleColor(ImGuiCol_Button, bc);
                char lbl[96];
                std::snprintf(lbl, sizeof lbl, "%s%s\n%.0f points", done ? "[done] " : cur ? "> " : "", t.name.c_str(), t.cost);
                if (ImGui::Button(lbl, {-1, S(46)}) && can) c.currentTech = (int)i;
                ImGui::PopStyleColor();
                if (ImGui::BeginItemTooltip()) {
                    ImGui::PushTextWrapPos(S(380));
                    ImGui::TextUnformatted(t.desc.c_str());
                    for (auto& [k2, v] : t.effects) ImGui::BulletText("%s %+.2f", k2.c_str(), v);
                    if (!t.unlock.empty()) ImGui::BulletText("Unlocks %s", t.unlock.c_str());
                    if (!t.prereqs.empty()) {
                        std::string pr;
                        for (int p : t.prereqs) pr += (pr.empty() ? "" : ", ") + w_->techs[p].name;
                        ImGui::Text("Requires: %s", pr.c_str());
                    }
                    ImGui::PopTextWrapPos();
                    ImGui::EndTooltip();
                }
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }
    EndScreen();
}

void UI::PopulationScreen(UIState& st) {
    if (!BeginScreen("Population", st, 900, 640)) { EndScreen(); return; }
    CountryId me = Me();
    CountryId who = me >= 0 ? me : (st.selectedProvince >= 0 ? w_->provinces[st.selectedProvince].owner : kNone);
    if (who < 0) { ImGui::TextDisabled("Select a province."); EndScreen(); return; }
    Country& c = w_->countries[who];
    std::map<int, double> cul, rel;
    double total = 0;
    for (auto& p : w_->provinces)
        if (!p.sea && p.owner == who) { cul[p.culture] += p.population; rel[p.religion] += p.population; total += p.population; }
    ImGui::Text("%s: %.2f million people", c.name.c_str(), total / 1e6);
    ImGui::Text("Primary culture: %s%s", w_->cultures[c.culture].name.c_str(), c.accepted.empty() ? "" : "  (accepted cultures pay full taxes and give full manpower)");
    ImGui::Text("Literacy %.1f%%  Birth rate %.1f%%  Mortality %.1f%%  Stability %.0f", c.literacy * 100, (c.birthRate + c.mods.birthRate) * 100,
                (c.mortality + c.mods.mortality) * 100, c.stability);
    if (ImGui::BeginTable("pop", 2, ImGuiTableFlags_BordersInnerV)) {
        ImGui::TableNextColumn();
        Heading(fonts_.heading, "Cultures");
        std::vector<std::pair<double, int>> v;
        for (auto& [k, n] : cul) v.push_back({n, k});
        std::sort(v.rbegin(), v.rend());
        for (auto& [n, k] : v) {
            const Culture& cu = w_->cultures[k];
            bool acc = w_->IsAcceptedCulture(c, k);
            ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + S(14), p.y + S(14)}, IM_COL32(cu.color.r, cu.color.g, cu.color.b, 255));
            ImGui::Dummy({S(16), S(14)});
            ImGui::SameLine();
            ImGui::Text("%-16s %5.1f%%  %s", cu.name.c_str(), n / total * 100, acc ? "" : "(not accepted)");
        }
        ImGui::TableNextColumn();
        Heading(fonts_.heading, "Religions");
        for (auto& [k, n] : rel) ImGui::Text("%-12s %5.1f%%", w_->religions[k].name.c_str(), n / total * 100);
        ImGui::EndTable();
    }
    ImGui::TextDisabled("The German people are divided into North Germans (mostly Protestant) and South Germans (mostly Catholic).");
    EndScreen();
}

void UI::LedgerScreen(UIState& st) {
    if (!BeginScreen("Ledger", st, 1100, 680)) { EndScreen(); return; }
    if (ImGui::BeginTable("ledger", 10, ImGuiTableFlags_RowBg | ImGuiTableFlags_Sortable | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerH, {0, -4})) {
        ImGui::TableSetupColumn("Nation");
        ImGui::TableSetupColumn("Provinces");
        ImGui::TableSetupColumn("Population");
        ImGui::TableSetupColumn("Army");
        ImGui::TableSetupColumn("Manpower");
        ImGui::TableSetupColumn("Treasury");
        ImGui::TableSetupColumn("Income");
        ImGui::TableSetupColumn("Factories");
        ImGui::TableSetupColumn("Literacy");
        ImGui::TableSetupColumn("Prestige");
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        std::vector<CountryId> ids;
        for (auto& c : w_->countries) if (c.alive) ids.push_back(c.id);
        auto armyMen = [&](CountryId id) { double m = 0; for (auto& a : w_->armies) if (a.alive && a.owner == id) m += w_->ArmyMen(a); return m; };
        if (ImGuiTableSortSpecs* ss = ImGui::TableGetSortSpecs())
            if (ss->SpecsCount > 0) {
                int col = ss->Specs[0].ColumnIndex;
                bool asc = ss->Specs[0].SortDirection == ImGuiSortDirection_Ascending;
                auto key = [&](CountryId id) -> double {
                    const Country& c = w_->countries[id];
                    switch (col) {
                        case 1: return w_->CountryProvinceCount(id);
                        case 2: return c.population;
                        case 3: return armyMen(id);
                        case 4: return c.manpower;
                        case 5: return c.treasury;
                        case 6: return c.budget.Income();
                        case 7: return c.factories;
                        case 8: return c.literacy;
                        case 9: return c.prestige;
                        default: return -id;
                    }
                };
                std::sort(ids.begin(), ids.end(), [&](CountryId a, CountryId b) { return asc ? key(a) < key(b) : key(a) > key(b); });
            }
        for (CountryId id : ids) {
            const Country& c = w_->countries[id];
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            Flag(c.flag, S(22), S(14));
            ImGui::SameLine();
            if (ImGui::Selectable((c.name + "##l" + std::to_string(id)).c_str(), false, ImGuiSelectableFlags_SpanAllColumns) && id != Me()) {
                st.diploTarget = id;
                st.screen = Screen::Diplomacy;
            }
            ImGui::TableNextColumn(); ImGui::Text("%d", w_->CountryProvinceCount(id));
            ImGui::TableNextColumn(); ImGui::Text("%.2fM", c.population / 1e6);
            ImGui::TableNextColumn(); ImGui::Text("%.0fk", armyMen(id) / 1000);
            ImGui::TableNextColumn(); ImGui::Text("%.0fk", c.manpower / 1000);
            ImGui::TableNextColumn(); ImGui::Text("%.0f", c.treasury);
            ImGui::TableNextColumn(); ImGui::Text("%.0f", c.budget.Income());
            ImGui::TableNextColumn(); ImGui::Text("%d", c.factories);
            ImGui::TableNextColumn(); ImGui::Text("%.0f%%", c.literacy * 100);
            ImGui::TableNextColumn(); ImGui::Text("%.0f", c.prestige);
        }
        ImGui::EndTable();
    }
    EndScreen();
}

void UI::MessagesScreen(UIState& st) {
    if (!BeginScreen("Messages", st, 900, 640)) { EndScreen(); return; }
    ImGui::BeginChild("msgs");
    for (int i = (int)w_->messages.size() - 1; i >= 0; --i) {
        auto& m = w_->messages[i];
        ImGui::TextDisabled("%s", m.date.Short().c_str());
        ImGui::SameLine();
        ImGui::PushTextWrapPos(0);
        ImGui::TextUnformatted(m.text.c_str());
        ImGui::PopTextWrapPos();
        if (ImGui::IsItemClicked() && m.focus >= 0) st.focusRequest = {w_->provinces[m.focus].cityX, w_->provinces[m.focus].cityY};
    }
    ImGui::EndChild();
    EndScreen();
}

void UI::HelpScreen(UIState& st) {
    if (!BeginScreen("How to play", st, 900, 680)) { EndScreen(); return; }
    ImGui::BeginChild("help");
    ImGui::PushTextWrapPos(0);
    Heading(fonts_.heading, "Controls");
    ImGui::TextUnformatted(
        "Mouse wheel: zoom (towards the cursor)    WASD / arrow keys / middle mouse: move the map\n"
        "Left click: select a province or army    Shift + click: add armies to the selection    Drag: box-select your armies\n"
        "Right click: march the selected armies    Space: pause    1-5: game speed    Q / E: cycle map modes\n"
        "F1-F11: screens    Esc: close windows / menu    Zoom in on a battle or click its crossed swords to watch it.");
    Heading(fonts_.heading, "Armies & regiments");
    ImGui::TextUnformatted(
        "Raise regiments (line infantry, grenadiers, light infantry, riflemen, guards, militia, hussars, dragoons, lancers, cuirassiers, "
        "cossacks, artillery...) in your provinces. Completed regiments gather in a reserve; merge them into armies and appoint a general. "
        "Every regiment type has its own fire, shock, defence, morale, discipline, skirmish, pursuit and anti-cavalry values, so composition "
        "matters more than raw numbers: squares of infantry stop cavalry, artillery dominates the fire phase, light troops win the skirmish "
        "and cavalry pursues a beaten enemy.\n\n"
        "Army size: corps of 20-30,000 men can live off the land. Bigger armies march slower and need far more supplies; "
        "a field marshal and good logistics raise the limit. Split your forces and unite them for battle!\n"
        "Battles have three phases per day: skirmish, fire and shock. Terrain limits the frontage; the defender gets terrain and fortress bonuses.");
    Heading(fonts_.heading, "Manpower (HOI4 style)");
    ImGui::TextUnformatted(
        "Your conscription law decides which share of the population may serve (Volunteer Army 0.5% up to Total Mobilisation 4.5%). "
        "Men under arms and men lost in battle, to disease and cold are subtracted from that pool. The available pool refills by a "
        "percentage of the gap every month - never by a fixed amount. Harsher laws cost taxes, production and stability.");
    Heading(fonts_.heading, "Resources & production (HOI4 style)");
    ImGui::TextUnformatted(
        "Provinces produce strategic resources (iron, timber, coal, horses, wool, saltpetre) every month. Manufactories are assigned to "
        "production lines (muskets, cannons, uniforms, gunpowder, remounts); each line needs resources and slows down when they are missing. "
        "Deficits are imported from other nations if you are not at war with them and no embargo stands between you. "
        "Grain and wine feed your people and armies.");
    Heading(fonts_.heading, "Seasons");
    ImGui::TextUnformatted(
        "Winter brings snow to the north, the east and the mountains: armies march slower, supply limits shrink and frostbite thins the ranks. "
        "In spring and autumn the roads of Eastern Europe turn to mud. Plan your campaigns for the summer.");
    Heading(fonts_.heading, "Diplomacy & peace");
    ImGui::TextUnformatted(
        "Form alliances, non-aggression pacts, trade agreements, guarantees and embargoes. Opinion depends on culture, religion, rivalries, "
        "infamy and your efforts. Wars end with peace treaties: take provinces, demand reparations, humiliate, release nations or turn the "
        "enemy into a puppet state that follows your lead and pays tribute.");
    ImGui::PopTextWrapPos();
    ImGui::EndChild();
    EndScreen();
}

}  // namespace fh
