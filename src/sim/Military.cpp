// Armies, regiments, generals, movement, supply and sieges.
#include <algorithm>
#include <cmath>
#include <queue>

#include "world/World.h"

namespace fh {

static constexpr float kKmPerPixel = 111.0f / 56.25f;

// ---------------------------------------------------------------------------
// recruitment
bool World::CanRecruit(const Country& c, int ut, ProvinceId where, std::string* why) const {
    auto fail = [&](const char* m) { if (why) *why = m; return false; };
    if (ut < 0 || ut >= (int)unitTypes.size()) return fail("Unknown unit type");
    const UnitType& t = unitTypes[ut];
    if (where < 0 || provinces[where].sea) return fail("Select a province");
    const Province& p = provinces[where];
    if (p.owner != c.id) return fail("Province is not ours");
    if (p.controller != c.id) return fail("Province is occupied");
    for (auto& a : armies)
        if (a.alive && a.location == where && Hostile(a.owner, c.id)) return fail("Enemy troops in province");
    if (!t.tech.empty()) {
        int tid = TechById(t.tech);
        if (tid >= 0 && !c.techs[tid]) return fail("Requires technology");
    }
    if (!t.countries.empty() && std::find(t.countries.begin(), t.countries.end(), c.tag) == t.countries.end())
        return fail("Not available to our nation");
    if (!t.cultures.empty()) {
        bool ok = false;
        for (auto& cu : t.cultures) if (cultures[c.culture].id == cu || cultures[p.culture].id == cu) ok = true;
        if (!ok) return fail("Requires a suitable culture");
    }
    if (t.greatPowerOnly && c.rank != 0) return fail("Only great powers may raise a Guard");
    if (t.maxPerCountry > 0) {
        int n = 0;
        for (auto& a : armies) if (a.alive && a.owner == c.id) for (auto& r : a.regiments) if (r.type == ut) ++n;
        for (auto& o : c.recruitQueue) if (o.unitType == ut) ++n;
        if (n >= t.maxPerCountry) return fail("Maximum number reached");
    }
    if (c.treasury < t.cost) return fail("Not enough money");
    if (c.manpower < t.men) return fail("Not enough manpower");
    for (int g = 0; g < GoodCount; ++g)
        if (t.goods[g] > 0 && c.stock[g] < t.goods[g]) {
            if (why) *why = "Not enough " + goods[g].name;
            return false;
        }
    return true;
}

bool World::Recruit(CountryId cid, int ut, ProvinceId where) {
    Country& c = countries[cid];
    if (!CanRecruit(c, ut, where)) return false;
    const UnitType& t = unitTypes[ut];
    c.treasury -= t.cost;
    c.manpower -= t.men;
    for (int g = 0; g < GoodCount; ++g) c.stock[g] -= t.goods[g];
    int days = std::max(10, (int)(t.days * (c.recruitQueue.size() > 6 ? 1.25 : 1.0)));
    c.recruitQueue.push_back({ut, where, days, days});
    return true;
}

void World::UpdateRecruitment(Country& c) {
    for (auto& o : c.recruitQueue) --o.daysLeft;
    for (auto it = c.recruitQueue.begin(); it != c.recruitQueue.end();) {
        if (it->daysLeft > 0) { ++it; continue; }
        // find or create the reserve depot in that province
        ProvinceId loc = it->province;
        if (provinces[loc].controller != c.id) loc = c.capital;
        ArmyId depot = kNone;
        for (auto& a : armies)
            if (a.alive && a.owner == c.id && a.location == loc && a.general == kNone && a.battle == kNone &&
                a.path.empty() && a.name.rfind("Reserve", 0) == 0) { depot = a.id; break; }
        if (depot == kNone) depot = CreateArmy(c.id, loc, "Reserve of " + provinces[loc].name);
        Regiment r;
        r.type = it->unitType;
        r.strength = (float)unitTypes[r.type].men;
        r.morale = 0.7f;
        armies[depot].regiments.push_back(r);
        if (c.id == player && !observerMode)
            Log(MsgType::Info, "A new regiment of " + unitTypes[r.type].name + " has been raised in " + provinces[loc].name + ".", loc);
        it = c.recruitQueue.erase(it);
    }
}

// ---------------------------------------------------------------------------
// armies
std::string World::NextArmyName(CountryId owner) const {
    static const char* ord[] = {"1st", "2nd", "3rd", "4th", "5th", "6th", "7th", "8th", "9th", "10th",
                                "11th", "12th", "13th", "14th", "15th", "16th", "17th", "18th", "19th", "20th"};
    const Country& c = countries[owner];
    const char* word = c.tag == "FRA" ? "Corps" : "Army";
    for (int i = 0; i < 40; ++i) {
        std::string n = (i < 20 ? std::string(ord[i]) : std::to_string(i + 1) + "th") + " " + word;
        bool used = false;
        for (auto& a : armies) if (a.alive && a.owner == owner && a.name == n) used = true;
        if (!used) return n;
    }
    return "Army";
}

ArmyId World::CreateArmy(CountryId owner, ProvinceId where, const std::string& name) {
    Army a;
    a.id = (int)armies.size();
    a.owner = owner;
    a.location = where;
    a.name = name;
    armies.push_back(a);
    return a.id;
}

std::vector<ArmyId> World::ArmiesAt(ProvinceId p) const {
    std::vector<ArmyId> out;
    for (auto& a : armies) if (a.alive && a.location == p) out.push_back(a.id);
    return out;
}

int World::ArmyMen(const Army& a) const {
    float m = 0;
    for (auto& r : a.regiments) m += r.strength;
    return (int)m;
}

float World::ArmyMorale(const Army& a) const {
    if (a.regiments.empty()) return 0;
    float m = 0, w = 0;
    for (auto& r : a.regiments) { m += r.morale * r.strength; w += r.strength; }
    return w > 0 ? m / w : 0;
}

double World::ArmyStrength(const Army& a) const {
    double s = 0;
    for (auto& r : a.regiments) {
        const UnitType& t = unitTypes[r.type];
        s += (t.fire * 0.9 + t.shock + t.defense * 0.8) / 2.7 * r.strength / 1000.0 * (0.4 + 0.6 * r.morale) * t.discipline;
    }
    if (a.general >= 0) {
        const General& g = generals[a.general];
        s *= 1.0 + 0.05 * (g.BattleAttack() + g.BattleDefense() - 2 * General::kNoCommander) + g.MoraleBonus();
        if (a.Size() > g.CommandLimit() + (int)countries[a.owner].mods.commandLimit) s *= 0.85;
    } else if (a.Size() > 8) {
        s *= 0.85;
    }
    return s;
}

float World::ArmySpeed(const Army& a) const {
    if (a.regiments.empty()) return 25;
    float sp = 1000;
    for (auto& r : a.regiments) sp = std::min(sp, unitTypes[r.type].speed);
    float bonus = (float)countries[a.owner].mods.armySpeed;
    if (a.general >= 0) bonus += generals[a.general].SpeedBonus();
    if (a.retreatDays > 0) bonus += 0.25f;
    if (a.supplied < 0.5f) bonus -= 0.15f;
    // weather of the province the army is marching through
    ProvinceId wp = a.path.empty() ? a.location : a.path.front();
    Season se = SeasonAt(wp);
    float weather = 1.0f - 0.45f * se.snow - 0.4f * se.mud;
    return sp * std::max(0.3f, 1.0f + bonus) * ArmySizeSpeedMult(a) * weather;
}

bool World::Hostile(CountryId a, CountryId b) const { return a != b && a >= 0 && b >= 0 && AtWar(a, b); }

bool World::CanEnter(CountryId who, ProvinceId pid) const {
    const Province& p = provinces[pid];
    if (p.sea) return false;
    if (p.owner < 0) return false;
    if (p.owner == who || p.controller == who) return true;
    if (Hostile(who, p.owner) || Hostile(who, p.controller)) return true;
    if (Allied(who, p.owner) || IsSubjectOf(who, p.owner) || IsSubjectOf(p.owner, who)) return true;
    if (HasAccess(who, p.owner)) return true;
    // co-belligerents
    for (auto& w : wars) {
        if (!w.active) continue;
        int s1 = w.SideOf(who), s2 = w.SideOf(p.owner);
        if (s1 >= 0 && s1 == s2) return true;
    }
    return false;
}

float World::EdgeKm(ProvinceId a, ProvinceId b) const {
    float dx = provinces[a].cityX - provinces[b].cityX, dy = provinces[a].cityY - provinces[b].cityY;
    return std::sqrt(dx * dx + dy * dy) * kKmPerPixel;
}

bool World::IsStrait(ProvinceId a, ProvinceId b) const {
    for (auto& s : straits)
        if ((s.first == a && s.second == b) || (s.first == b && s.second == a)) return true;
    return false;
}

bool World::CanCrossStrait(CountryId who) const {
    // the strongest hostile navy must not dominate ours (the Royal Navy keeps Napoleon out of England)
    double mine = std::max(1.0, countries[who].navy);
    for (auto& o : countries)
        if (o.alive && AtWar(who, o.id) && o.navy > mine * 1.5) return false;
    return true;
}

std::vector<ProvinceId> World::FindPath(CountryId who, ProvinceId from, ProvinceId to) const {
    if (from == to || to < 0 || from < 0) return {};
    if (!CanEnter(who, to)) return {};
    const int n = (int)provinces.size();
    std::vector<float> dist(n, 1e30f);
    std::vector<int> prev(n, -1);
    using QE = std::pair<float, int>;
    std::priority_queue<QE, std::vector<QE>, std::greater<QE>> pq;
    auto h = [&](int p) { return EdgeKm(p, to) * 0.9f; };
    const bool canCross = CanCrossStrait(who);
    dist[from] = 0;
    pq.push({h(from), from});
    while (!pq.empty()) {
        auto [f, u] = pq.top();
        pq.pop();
        if (u == to) break;
        if (f - h(u) > dist[u] + 1e-3f) continue;
        for (int v : provinces[u].neighbors) {
            if (provinces[v].sea || !CanEnter(who, v)) continue;
            if (!canCross && IsStrait(u, v)) continue;
            float cost = EdgeKm(u, v) * terrains[(int)provinces[v].terrain].move;
            if (dist[u] + cost < dist[v]) {
                dist[v] = dist[u] + cost;
                prev[v] = u;
                pq.push({dist[v] + h(v), v});
            }
        }
    }
    if (prev[to] < 0) return {};
    std::vector<ProvinceId> path;
    for (int p = to; p != from; p = prev[p]) path.push_back(p);
    std::reverse(path.begin(), path.end());
    return path;
}

bool World::MoveArmy(ArmyId id, ProvinceId target) {
    Army& a = armies[id];
    if (!a.alive || a.battle != kNone || a.retreatDays > 0) return false;
    if (target == a.location) { a.path.clear(); a.moveProgress = 0; return true; }
    auto path = FindPath(a.owner, a.location, target);
    if (path.empty()) return false;
    // keep progress if continuing toward the same next province
    if (a.path.empty() || a.path.front() != path.front()) a.moveProgress = 0;
    a.path.assign(path.begin(), path.end());
    return true;
}

void World::UpdateArmies() {
    for (size_t i = 0; i < armies.size(); ++i) {
        Army& a = armies[i];
        if (!a.alive || a.battle != kNone) continue;
        if (a.retreatDays > 0) --a.retreatDays;
        if (a.path.empty()) continue;
        ProvinceId next = a.path.front();
        if (!CanEnter(a.owner, next) || (IsStrait(a.location, next) && !CanCrossStrait(a.owner))) {
            a.path.clear(); a.moveProgress = 0; continue;
        }
        a.moveProgress += ArmySpeed(a) / terrains[(int)provinces[next].terrain].move;
        if (a.moveProgress < EdgeKm(a.location, next)) continue;
        a.moveProgress = 0;
        a.location = next;
        a.path.pop_front();
        // a battle in progress here?
        bool fought = false;
        for (auto& b : battles) {
            if (!b.active || b.province != next) continue;
            StartOrJoinBattle(a.id, next);
            fought = true;
            break;
        }
        if (!fought && a.retreatDays <= 0) {
            for (auto& o : armies)
                if (o.alive && o.location == next && o.id != a.id && Hostile(o.owner, a.owner) && o.retreatDays <= 0) {
                    StartOrJoinBattle(a.id, next);
                    break;
                }
        }
        if (armies[i].battle != kNone) armies[i].path.clear();
    }
}

void World::SetController(ProvinceId pid, CountryId c) {
    Province& p = provinces[pid];
    if (p.controller == c) return;
    p.controller = c;
    p.siegeProgress = 0;
    p.siegeBy = kNone;
    ++ownershipVersion;
    if (onOwnershipChanged) onOwnershipChanged(pid);
}

void World::UpdateSieges() {
    for (auto& p : provinces) {
        if (p.sea || p.owner < 0) continue;
        // who is present?
        CountryId besieger = kNone;
        float power = 0;
        bool defenderPresent = false, battle = false;
        for (auto& b : battles) if (b.active && b.province == p.id) battle = true;
        if (battle) continue;
        for (auto& a : armies) {
            if (!a.alive || a.location != p.id || !a.path.empty() || a.retreatDays > 0) continue;
            if (Hostile(a.owner, p.controller)) {
                if (besieger == kNone) besieger = a.owner;
                float pw = 0;
                for (auto& r : a.regiments) pw += unitTypes[r.type].siege * r.strength / unitTypes[r.type].men;
                if (a.general >= 0 && (generals[a.general].traits & TraitSiegeExpert)) pw *= 1.5f;
                power += pw;
            } else if (a.owner == p.controller || Allied(a.owner, p.controller) || IsSubjectOf(a.owner, p.controller) ||
                       IsSubjectOf(p.controller, a.owner)) {
                defenderPresent = true;
            }
        }
        // liberation: our own (or ally's) province occupied by an enemy, we stand there unopposed
        if (besieger == kNone || defenderPresent) {
            if (p.siegeBy != kNone) { p.siegeProgress = std::max(0.f, p.siegeProgress - 2.f); if (p.siegeProgress <= 0) p.siegeBy = kNone; }
            continue;
        }
        if (p.siegeBy != besieger) { p.siegeBy = besieger; p.siegeProgress = 0; }
        float rate = (2.5f + power) / (1.0f + p.fort * p.fort * 1.6f);
        p.siegeProgress += rate;
        if (p.siegeProgress >= 100.f) {
            // a province of an ally returns to its owner; otherwise the besieger controls it
            CountryId newController = besieger;
            if (p.owner != p.controller && !Hostile(besieger, p.owner)) newController = p.owner;
            CountryId oldController = p.controller;
            SetController(p.id, newController);
            p.devastation = std::min(1.f, p.devastation + 0.25f);
            countries[p.owner].warExhaustion += 0.5 + ProvinceValue(p.id) * 0.15;
            if (PlayerInvolved(besieger, oldController) || PlayerInvolved(p.owner))
                Log(MsgType::War, p.name + " has fallen to the " + countries[besieger].adj + " army.", p.id);
        }
    }
}

void World::UpdateSupply() {
    // count regiments per province per "side" (owner + friends)
    std::vector<double> loadIn(provinces.size(), 0);
    for (auto& a : armies) {
        if (!a.alive) continue;
        double l = 0;
        for (auto& r : a.regiments) l += unitTypes[r.type].supply;
        loadIn[a.location] += l * ArmySizeSupplyMult(a);
    }
    for (auto& a : armies) {
        if (!a.alive || a.regiments.empty()) continue;
        Country& c = countries[a.owner];
        const Province& p = provinces[a.location];
        bool friendly = p.controller == a.owner || Allied(p.controller, a.owner) || IsSubjectOf(p.controller, a.owner) ||
                        IsSubjectOf(a.owner, p.controller) || HasAccess(a.owner, p.controller);
        double limit = (8.0 + p.population / 100000.0 * 2.5) * terrains[(int)p.terrain].supply * (1.0 + c.mods.supplyLimit);
        if (!friendly) limit *= 0.7;
        else if (p.controller == a.owner && !AtWarAny(a.owner)) limit *= 1.6;  // garrisons and barracks in peacetime
        Season se = SeasonAt(a.location);
        limit *= 1.0 - 0.55 * se.snow - 0.25 * se.mud;   // frozen roads, empty barns
        if (date.month >= 7 && date.month <= 9) limit *= 1.15;  // after the harvest
        double gen = a.general >= 0 ? generals[a.general].SupplyBonus() : 0;
        double load = loadIn[a.location] * std::max(0.4, 1.0 + c.mods.supplyUse - gen);
        double over = std::max(0.0, (load - limit) / std::max(1.0, limit));
        double monthly = std::min(0.05, over * 0.025) + terrains[(int)p.terrain].attrition * 0.01 + (friendly ? 0.0 : 0.01) + (c.famine ? 0.02 : 0.0);
        monthly += se.snow * (friendly ? 0.006 : 0.035);  // frostbite and sickness
        a.supplied = (float)std::clamp(1.0 - over, 0.0, 1.0);
        double daily = monthly / 30.0;
        float orgBonus = (float)c.mods.org + (a.general >= 0 ? generals[a.general].OrgBonus() : 0.f);
        for (auto& r : a.regiments) {
            float lost = (float)(r.strength * daily);
            r.strength -= lost;
            RecordLosses(a.owner, lost);
            c.lossesAttrition += lost;
            if (a.battle == kNone) {
                float rec = 0.025f * (1.0f + orgBonus) * (float)c.armyMaintenance * (0.5f + 0.5f * a.supplied);
                r.morale = std::min(1.0f, r.morale + rec);
            }
        }
    }
}

void World::ReinforceArmies() {
    for (auto& a : armies) {
        if (!a.alive || a.battle != kNone) continue;
        Country& c = countries[a.owner];
        const Province& p = provinces[a.location];
        bool home = p.controller == a.owner || Allied(p.controller, a.owner) || IsSubjectOf(a.owner, p.controller) || IsSubjectOf(p.controller, a.owner);
        if (!home) continue;
        for (auto& r : a.regiments) {
            float maxMen = (float)unitTypes[r.type].men;
            float need = maxMen - r.strength;
            if (need <= 1) continue;
            float add = std::min(need, maxMen * 0.15f);
            add = std::min(add, (float)c.manpower);
            if (add <= 0) break;
            double cost = add / 1000.0 * unitTypes[r.type].cost * 0.15;
            if (c.treasury < cost) break;
            // replacements need equipment too
            const UnitType& ut = unitTypes[r.type];
            float frac = add / maxMen;
            bool equip = true;
            for (int g = kEquipFirst; g < GoodCount; ++g)
                if (ut.goods[g] > 0 && c.stock[g] < ut.goods[g] * frac) equip = false;
            if (!equip) break;
            for (int g = kEquipFirst; g < GoodCount; ++g) c.stock[g] -= ut.goods[g] * frac;
            c.treasury -= cost;
            c.manpower -= add;
            r.experience *= r.strength / (r.strength + add);
            r.strength += add;
        }
    }
}

void World::MergeArmies(ArmyId into, ArmyId from) {
    Army& a = armies[into];
    Army& b = armies[from];
    if (into == from || !a.alive || !b.alive || a.owner != b.owner || a.location != b.location) return;
    if (a.battle != kNone || b.battle != kNone) return;
    a.regiments.insert(a.regiments.end(), b.regiments.begin(), b.regiments.end());
    b.regiments.clear();
    if (a.general == kNone && b.general != kNone) {
        GeneralId g = b.general;
        UnassignGeneral(g);
        AssignGeneral(g, into);
    }
    if (b.general != kNone) UnassignGeneral(b.general);
    b.alive = false;
    if (a.name.rfind("Reserve", 0) == 0 && a.general != kNone) a.name = NextArmyName(a.owner);
}

void World::TransferRegiments(ArmyId from, ArmyId to, const std::vector<int>& idx) {
    Army& a = armies[from];
    Army& b = armies[to];
    if (!a.alive || !b.alive || a.owner != b.owner || a.location != b.location || a.battle != kNone || b.battle != kNone) return;
    std::vector<int> sorted = idx;
    std::sort(sorted.rbegin(), sorted.rend());
    for (int i : sorted) {
        if (i < 0 || i >= a.Size()) continue;
        b.regiments.push_back(a.regiments[i]);
        a.regiments.erase(a.regiments.begin() + i);
    }
    if (a.regiments.empty()) {
        if (a.general != kNone) UnassignGeneral(a.general);
        a.alive = false;
    }
}

ArmyId World::SplitArmy(ArmyId id, const std::vector<int>& idx) {
    Army& a = armies[id];
    if (!a.alive || a.battle != kNone || idx.empty()) return kNone;
    ArmyId n = CreateArmy(a.owner, a.location, NextArmyName(a.owner));
    TransferRegiments(id, n, idx);
    return n;
}

void World::DisbandArmy(ArmyId id) {
    Army& a = armies[id];
    if (!a.alive || a.battle != kNone) return;
    Country& c = countries[a.owner];
    for (auto& r : a.regiments) c.manpower += r.strength * 0.9;  // veterans return home
    a.regiments.clear();
    if (a.general != kNone) UnassignGeneral(a.general);
    a.alive = false;
}

void World::RemoveDeadArmies() {
    for (auto& a : armies) {
        if (!a.alive) continue;
        if (a.battle == kNone) {
            a.regiments.erase(std::remove_if(a.regiments.begin(), a.regiments.end(), [](const Regiment& r) { return r.strength < 60.f; }),
                              a.regiments.end());
        }
        if (a.regiments.empty() && a.battle == kNone) {
            if (a.general != kNone) UnassignGeneral(a.general);
            a.alive = false;
        }
    }
}

void World::RelocateForeignArmies() {
    for (auto& a : armies) {
        if (!a.alive || a.battle != kNone) continue;
        if (!CanEnter(a.owner, a.location)) {
            ProvinceId cap = countries[a.owner].capital;
            if (cap >= 0 && provinces[cap].owner == a.owner) a.location = cap;
            else {
                for (auto& p : provinces) if (!p.sea && p.owner == a.owner) { a.location = p.id; break; }
            }
            a.path.clear();
            a.moveProgress = 0;
        }
        if (!a.path.empty()) {
            // re-validate path
            ProvinceId dest = a.path.back();
            a.path.clear();
            if (CanEnter(a.owner, dest)) MoveArmy(a.id, dest);
        }
    }
}

// ---------------------------------------------------------------------------
// generals
bool World::AssignGeneral(GeneralId gid, ArmyId aid) {
    if (gid < 0 || aid < 0) return false;
    General& g = generals[gid];
    Army& a = armies[aid];
    if (!g.alive || g.country != a.owner || !a.alive) return false;
    if (g.army == aid) return true;
    if (g.army != kNone) UnassignGeneral(gid);
    if (a.general != kNone) UnassignGeneral(a.general);
    g.army = aid;
    a.general = gid;
    if (a.name.rfind("Reserve", 0) == 0) a.name = NextArmyName(a.owner);
    return true;
}

void World::UnassignGeneral(GeneralId gid) {
    if (gid < 0) return;
    General& g = generals[gid];
    if (g.army != kNone && g.army < (int)armies.size() && armies[g.army].general == gid) armies[g.army].general = kNone;
    g.army = kNone;
}

int World::FieldMarshalCount(CountryId c) const {
    int n = 0;
    for (auto& g : generals) if (g.alive && g.country == c && g.fieldMarshal) ++n;
    return n;
}

bool World::PromoteGeneral(GeneralId gid, std::string* why) {
    General& g = generals[gid];
    Country& c = countries[g.country];
    auto fail = [&](const char* m) { if (why) *why = m; return false; };
    if (!g.alive) return fail("General is dead");
    if (g.fieldMarshal) return fail("Already a Field Marshal");
    if (g.xp < 100) return fail("Needs 100 experience");
    if (FieldMarshalCount(c.id) >= FieldMarshalLimit(c)) return fail("Field Marshal limit reached");
    if (c.prestige < 10) return fail("Needs 10 prestige");
    c.prestige -= 10;
    g.fieldMarshal = true;
    if (c.id == player && !observerMode) Log(MsgType::Info, g.name + " has been promoted to Field Marshal!");
    return true;
}

GeneralId World::HireGeneral(CountryId cid, bool free) {
    Country& c = countries[cid];
    if (!free) {
        if (c.treasury < 60) return kNone;
        c.treasury -= 60;
    }
    std::string pool = cultures[c.culture].id;
    if (!namePoolFirst.count(pool)) {
        if (pool == "scottish" || pool == "irish") pool = "english";
        else if (pool == "south_german" && namePoolFirst.count("south_german")) pool = "south_german";
        else if (pool == "ruthenian") pool = "russian";
        else if (pool == "catalan") pool = "spanish";
        else if (pool == "arab" || pool == "tatar") pool = "turkish";
        else pool = "default";
    }
    auto& F = namePoolFirst[pool];
    auto& L = namePoolLast[pool];
    General g;
    g.id = (int)generals.size();
    for (int tries = 0; tries < 20; ++tries) {
        g.name = F[RandI(0, (int)F.size() - 1)] + " " + L[RandI(0, (int)L.size() - 1)];
        bool dup = false;
        for (auto& o : generals) if (o.name == g.name) dup = true;
        if (!dup) break;
    }
    g.country = cid;
    g.attack = RandI(1, 3);
    g.defense = RandI(1, 3);
    g.maneuver = RandI(1, 3);
    g.logistics = RandI(1, 3);
    if (RandF() < 0.35f) {
        static const uint32_t pool2[] = {TraitAggressive, TraitCautious, TraitCavalryExpert, TraitArtillerist,
                                         TraitSkirmishMaster, TraitOrganizer, TraitSiegeExpert, TraitInspiring};
        g.traits |= pool2[RandI(0, 7)];
    }
    g.xp = (float)RandI(0, 30);
    g.portraitSeed = RandI(0, 1 << 20);
    generals.push_back(g);
    c.generals.push_back(g.id);
    return g.id;
}

}  // namespace fh
