// Time advancement, modifiers and scripted events.
#include <algorithm>
#include <nlohmann/json.hpp>

#include "world/World.h"

using json = nlohmann::json;

namespace fh {

void World::RecomputeModifiers(Country& c) {
    c.mods = Modifiers{};
    for (size_t i = 0; i < techs.size(); ++i)
        if (c.techs[i])
            for (auto& [k, v] : techs[i].effects) c.mods.Add(k, v);
}

void World::AdvanceDay() {
    ++dayCounter;
    bool newMonth = date.Advance();

    UpdateArmies();
    UpdateDetachments();
    UpdateBattles();
    UpdateSieges();
    UpdateSupply();
    for (auto& c : countries)
        if (c.alive) UpdateRecruitment(c);
    AIUpdateDaily();
    RemoveDeadArmies();

    if (newMonth) {
        MonthlyUpdate();
        if (date.month == 1) YearlyUpdate();
    }
    ProcessEvents();
    CheckCountryDeaths();
}

void World::MonthlyUpdate() {
    for (auto& c : countries)
        if (c.alive) RecomputeModifiers(c);
    RecalcCountryTotals();
    UpdateMarket();
    UpdateEconomy();
    UpdatePopulation();
    for (auto& c : countries)
        if (c.alive) UpdateResearch(c);
    ReinforceArmies();
    UpdateDiplomacyMonthly();
    for (auto& c : countries)
        if (c.alive && (c.id != player || observerMode)) AIUpdateMonthly(c);
    for (auto& c : countries) {
        if (!c.alive) continue;
        c.historyTreasury.push_back((float)c.treasury);
        int men = 0;
        for (auto& a : armies) if (a.alive && a.owner == c.id) men += ArmyMen(a);
        c.historyArmy.push_back((float)men);
        if (c.historyTreasury.size() > 240) c.historyTreasury.erase(c.historyTreasury.begin());
        if (c.historyArmy.size() > 240) c.historyArmy.erase(c.historyArmy.begin());
    }
}

void World::YearlyUpdate() {
    // generals age out rarely; new talent appears
    for (auto& c : countries) {
        if (!c.alive) continue;
        int living = 0;
        for (int g : c.generals) if (generals[g].alive) ++living;
        if (living < c.generalCount) HireGeneral(c.id, true);
    }
}

// Effects shared by immediate events and accepted choices.
void World::ApplyEventEffects(const std::string& js) {
    json e = json::parse(js);
    if (e.contains("effects"))
        for (auto& [tag, eff] : e["effects"].items()) {
            int c = CountryByTag(tag);
            if (c < 0) continue;
            countries[c].prestige += eff.value("prestige", 0.0);
            countries[c].stability += eff.value("stability", 0.0);
            countries[c].treasury += eff.value("treasury", 0.0);
        }
    if (e.contains("transfer"))
        for (auto& t : e["transfer"]) {
            int p = ProvinceByName(t["province"]), to = CountryByTag(t["to"]);
            if (p < 0 || to < 0 || !countries[to].alive) continue;
            if (t.contains("from") && provinces[p].owner != CountryByTag(t["from"])) continue;
            CountryId old = provinces[p].owner;
            if (old >= 0 && AtWar(old, to)) {}  // a ceded province simply changes hands
            TransferProvince(p, to);
            if (!provinces[p].HasCore(to)) provinces[p].cores.push_back(to);
        }
    if (e.contains("annex"))
        for (auto& a : e["annex"]) {
            int c = CountryByTag(a[0]), by = CountryByTag(a[1]);
            if (c < 0 || by < 0 || !countries[c].alive || !countries[by].alive || c == player) continue;
            if (AtWar(c, by)) continue;
            for (auto& w : wars) if (w.active && w.SideOf(c) >= 0) LeaveWar(w, c);
            AnnexCountry(c, by);
        }
    if (e.contains("rename"))
        for (auto& [tag, r] : e["rename"].items()) {
            int c = CountryByTag(tag);
            if (c < 0) continue;
            if (r.contains("name")) countries[c].name = r["name"];
            if (r.contains("government")) countries[c].government = r["government"];
            if (r.contains("adj")) countries[c].adj = r["adj"];
            ++ownershipVersion;  // labels change
        }
    if (e.contains("embargo"))
        for (auto& pr : e["embargo"]) {
            int a = CountryByTag(pr[0]), b = CountryByTag(pr[1]);
            if (a >= 0 && b >= 0 && countries[a].alive && countries[b].alive && a != player) SetEmbargo(a, b, true);
        }
    if (e.contains("embargo_lift"))
        for (auto& pr : e["embargo_lift"]) {
            int a = CountryByTag(pr[0]), b = CountryByTag(pr[1]);
            if (a >= 0 && b >= 0 && a != player) SetEmbargo(a, b, false);
        }
    if (e.contains("peace"))
        for (auto& pr : e["peace"]) {
            int a = CountryByTag(pr[0]), b = CountryByTag(pr[1]);
            if (a < 0 || b < 0) continue;
            for (auto& w : wars) {
                if (!w.active) continue;
                int sa = w.SideOf(a), sb = w.SideOf(b);
                if (sa < 0 || sb < 0 || sa == sb) continue;
                LeaveWar(w, a);
                Log(MsgType::Diplomacy, countries[a].name + " has made peace with " + countries[b].name + ".");
            }
        }
}

static bool CheckCondition(World& W, const json& cond) {
    int c = W.CountryByTag(cond.value("country", ""));
    if (c < 0 || !W.countries[c].alive) return false;
    if (cond.contains("at_peace_with"))
        for (auto& t : cond["at_peace_with"]) {
            int o = W.CountryByTag(t);
            if (o >= 0 && (W.AtWar(c, o) || !W.countries[o].alive || W.countries[o].overlord != kNone)) return false;
        }
    if (cond.contains("at_war_with"))
        for (auto& t : cond["at_war_with"]) {
            int o = W.CountryByTag(t);
            if (o < 0 || !W.AtWar(c, o)) return false;
        }
    if (cond.contains("alive"))
        for (auto& t : cond["alive"]) {
            int o = W.CountryByTag(t);
            if (o < 0 || !W.countries[o].alive) return false;
        }
    return true;
}

void World::ProcessEvents() {
    for (auto& ev : events) {
        if (ev.fired || date < ev.date) continue;
        ev.fired = true;
        json e = json::parse(ev.json);
        if (e.contains("condition") && !CheckCondition(*this, e["condition"])) continue;

        Log(MsgType::Event, ev.title + ": " + ev.text);
        ApplyEventEffects(ev.json);

        auto scriptedWar = [this, &ev](const json& dw) {
            int att = CountryByTag(dw["attacker"]), def = CountryByTag(dw["defender"]);
            if (att < 0 || def < 0 || !countries[att].alive || !countries[def].alive) return;
            if (AtWar(att, def) || countries[att].overlord != kNone) return;
            if (Allied(att, def) || IsSubjectOf(def, att)) return;
            std::vector<std::string> joiners;
            if (dw.contains("join")) joiners = dw["join"].get<std::vector<std::string>>();
            std::string name = dw.value("name", "");
            auto go = [this, att, def, joiners, name]() {
                Rel(att, def).truceUntil = Rel(def, att).truceUntil = 0;
                int id = DeclareWar(att, def, WarGoal::Humiliate, kNone, name);
                if (id < 0) return;
                for (auto& t : joiners) {
                    int c = CountryByTag(t);
                    if (c < 0 || !countries[c].alive || wars[id].SideOf(c) >= 0 || countries[c].overlord != kNone) continue;
                    if (Allied(c, def) || IsSubjectOf(c, def)) continue;
                    if (c == player && !observerMode) {
                        Popup p;
                        p.title = wars[id].name;
                        p.text = countries[att].name + " goes to war against " + countries[def].name + ". Shall we join them?";
                        p.options = {"Join the war", "Stay out"};
                        p.onChoice = [this, id, c](int ch) { if (ch == 0 && wars[id].active) JoinWar(wars[id], c, 0); };
                        popups.push_back(p);
                    } else {
                        Rel(c, def).truceUntil = Rel(def, c).truceUntil = 0;
                        JoinWar(wars[id], c, 0);
                    }
                }
            };
            if (att == player && !observerMode) {
                Popup p;
                p.title = ev.title;
                p.text = ev.text + "\n\nDeclare war on " + countries[def].name + "?";
                p.options = {"Declare war", "Keep the peace"};
                p.onChoice = [go](int ch) { if (ch == 0) go(); };
                popups.push_back(p);
            } else {
                go();
            }
        };
        if (e.contains("declare_war")) scriptedWar(e["declare_war"]);

        if (e.contains("join_war")) {
            auto& jw = e["join_war"];
            War* war = nullptr;
            for (auto& w : wars) if (w.active && w.name == jw["war"].get<std::string>()) war = &w;
            if (!war && jw.contains("fallback")) scriptedWar(jw["fallback"]);
            if (war) {
                int side = jw["side"] == "attackers" ? 0 : 1;
                for (auto& t : jw["countries"]) {
                    int c = CountryByTag(t);
                    if (c < 0 || !countries[c].alive || war->SideOf(c) >= 0) continue;
                    bool conflict = false;
                    for (int o : side == 0 ? war->defenders : war->attackers)
                        if (Allied(c, o) || IsSubjectOf(c, o) || HasTruce(c, o)) conflict = true;
                    if (conflict) continue;
                    if (c == player && !observerMode) {
                        Popup p;
                        p.title = ev.title;
                        p.text = ev.text + "\n\nShall " + countries[c].name + " join the war?";
                        p.options = {"Join the coalition", "Stay neutral"};
                        int warId = war->id;
                        p.onChoice = [this, warId, c, side](int ch) {
                            if (ch == 0 && wars[warId].active) JoinWar(wars[warId], c, side);
                        };
                        popups.push_back(p);
                    } else {
                        JoinWar(*war, c, side);
                    }
                }
            }
        }

        if (e.contains("choice")) {
            auto& ch = e["choice"];
            int c = CountryByTag(ch["country"]);
            if (c < 0 || !countries[c].alive) continue;
            json chCopy = ch;
            auto apply = [this, chCopy, c]() {
                ApplyEventEffects(chCopy.dump());
                if (chCopy.contains("puppets"))
                    for (auto& t : chCopy["puppets"]) {
                        int s = CountryByTag(t);
                        if (s >= 0 && countries[s].alive && !AtWar(s, c) && countries[s].overlord == kNone && s != player)
                            MakePuppet(s, c);
                    }
                if (chCopy.contains("embargo") && chCopy["embargo"].is_object()) {
                    int target = CountryByTag(chCopy["embargo"]["target"]);
                    if (target >= 0) {
                        SetEmbargo(c, target, true);
                        for (int s : Subjects(c)) SetEmbargo(s, target, true);
                        for (auto& o : countries)
                            if (o.alive && o.id != c && Allied(o.id, c)) SetEmbargo(o.id, target, true);
                    }
                }
            };
            if (c == player && !observerMode) {
                Popup p;
                p.title = ev.title;
                p.text = ev.text;
                p.options = {ch["accept"].get<std::string>(), ch["decline"].get<std::string>()};
                p.onChoice = [apply](int choice) { if (choice == 0) apply(); };
                popups.push_back(p);
            } else if (RandF() < 0.85f) {
                apply();
            }
        } else if (!observerMode && !e.contains("join_war") && !e.contains("declare_war")) {
            Popup p;
            p.title = ev.title;
            p.text = ev.text;
            p.options = {"Indeed."};
            popups.push_back(p);
        }
    }
}

}  // namespace fh
