// Battle resolution. Each day has three phases:
//   Skirmish (light troops & bombardment), Fire (volleys and artillery), Shock (bayonets and charges).
// Regiments are arranged in a front line (width depends on terrain) with cavalry on the flanks,
// artillery behind the line and everything else in reserve.
#include <algorithm>
#include <cmath>

#include "world/World.h"

namespace fh {

Regiment* World::RegAt(const RegRef& r) {
    if (r.army < 0 || r.army >= (int)armies.size()) return nullptr;
    Army& a = armies[r.army];
    if (r.index < 0 || r.index >= a.Size()) return nullptr;
    return &a.regiments[r.index];
}

static GeneralId SideGeneral(const World& w, const BattleSide& s) {
    GeneralId best = kNone;
    int bestSize = -1;
    for (ArmyId a : s.armies) {
        const Army& ar = w.armies[a];
        if (ar.general != kNone) {
            int sz = ar.Size() + (w.generals[ar.general].fieldMarshal ? 100 : 0);
            if (sz > bestSize) { bestSize = sz; best = ar.general; }
        }
    }
    return best;
}

void World::StartOrJoinBattle(ArmyId arriving, ProvinceId where) {
    Army& arr = armies[arriving];
    for (auto& b : battles) {
        if (!b.active || b.province != where) continue;
        int side = -1;
        for (int s = 0; s < 2 && side < 0; ++s)
            for (ArmyId o : b.side[s].armies)
                if (Hostile(armies[o].owner, arr.owner)) { side = 1 - s; break; }
        if (side < 0) return;
        b.side[side].armies.push_back(arriving);
        for (auto& r : arr.regiments) b.side[side].startStrength += r.strength;
        arr.battle = b.id;
        arr.path.clear();
        b.side[side].general = SideGeneral(*this, b.side[side]);
        if (PlayerInvolved(arr.owner))
            Log(MsgType::Battle, arr.name + " joins the battle of " + provinces[where].name + ".", where);
        return;
    }

    Battle b;
    b.id = (int)battles.size();
    b.province = where;
    b.side[0].armies.push_back(arriving);
    for (auto& o : armies) {
        if (!o.alive || o.location != where || o.id == arriving || o.retreatDays > 0) continue;
        if (Hostile(o.owner, arr.owner)) b.side[1].armies.push_back(o.id);
    }
    if (b.side[1].armies.empty()) return;
    // friendly armies standing in the province join the attacker
    for (auto& o : armies) {
        if (!o.alive || o.location != where || o.id == arriving || o.battle != kNone || o.retreatDays > 0) continue;
        if (Hostile(o.owner, armies[b.side[1].armies[0]].owner) && !Hostile(o.owner, arr.owner)) b.side[0].armies.push_back(o.id);
    }
    for (int s = 0; s < 2; ++s) {
        for (ArmyId a : b.side[s].armies) {
            armies[a].battle = b.id;
            armies[a].path.clear();
            armies[a].moveProgress = 0;
            for (auto& r : armies[a].regiments) { b.side[s].startStrength += r.strength; r.routed = false; }
        }
        b.side[s].general = SideGeneral(*this, b.side[s]);
        b.side[s].leader = armies[b.side[s].armies[0]].owner;
        b.side[s].dice = (float)RandI(1, 10);
    }
    b.width = terrains[(int)provinces[where].terrain].width;
    War* w = WarBetween(b.side[0].leader, b.side[1].leader);
    b.warId = w ? w->id : kNone;
    battles.push_back(b);
    if (PlayerInvolved(b.side[0].leader, b.side[1].leader) ||
        (!observerMode && w && w->SideOf(player) >= 0))
        Log(MsgType::Battle, "Battle of " + provinces[where].name + ": " + countries[b.side[0].leader].adj + " forces attack the " +
                                 countries[b.side[1].leader].adj + " army!", where);
}

void World::ArrangeLines(Battle& b, int s) {
    BattleSide& side = b.side[s];
    side.front.clear();
    side.back.clear();
    side.reserve.clear();
    std::vector<RegRef> inf, cav, art;
    for (ArmyId a : side.armies) {
        Army& ar = armies[a];
        for (int i = 0; i < ar.Size(); ++i) {
            Regiment& r = ar.regiments[i];
            if (r.routed || r.strength < 60) continue;
            switch (unitTypes[r.type].category) {
                case UnitCategory::Infantry: inf.push_back({a, i}); break;
                case UnitCategory::Cavalry: cav.push_back({a, i}); break;
                case UnitCategory::Artillery: art.push_back({a, i}); break;
            }
        }
    }
    auto power = [&](const RegRef& r) { Regiment* g = RegAt(r); return g->strength * (0.3f + g->morale); };
    auto byPower = [&](const RegRef& x, const RegRef& y) { return power(x) > power(y); };
    std::sort(inf.begin(), inf.end(), byPower);
    std::sort(cav.begin(), cav.end(), byPower);
    std::sort(art.begin(), art.end(), byPower);

    int W = b.width;
    int cavSlots = std::min((int)cav.size(), std::max(2, W / 4));
    int infSlots = std::min((int)inf.size(), W - cavSlots);
    if (infSlots + cavSlots < W) cavSlots = std::min((int)cav.size(), W - infSlots);
    std::vector<RegRef> leftCav, rightCav, center;
    for (int i = 0; i < cavSlots; ++i) (i % 2 == 0 ? leftCav : rightCav).push_back(cav[i]);
    for (int i = 0; i < infSlots; ++i) center.push_back(inf[i]);
    // artillery in the line only if nothing else is left
    int artInLine = 0;
    if (center.empty() && leftCav.empty() && rightCav.empty())
        while (artInLine < (int)art.size() && artInLine < W) center.push_back(art[artInLine++]);
    side.front.insert(side.front.end(), leftCav.rbegin(), leftCav.rend());
    side.front.insert(side.front.end(), center.begin(), center.end());
    side.front.insert(side.front.end(), rightCav.begin(), rightCav.end());
    int backSlots = std::max(4, W / 2);
    for (int i = artInLine; i < (int)art.size(); ++i) (backSlots-- > 0 ? side.back : side.reserve).push_back(art[i]);
    for (int i = infSlots; i < (int)inf.size(); ++i) side.reserve.push_back(inf[i]);
    for (int i = cavSlots; i < (int)cav.size(); ++i) side.reserve.push_back(cav[i]);
}

float World::SideMorale(const Battle& b, int s) {
    float m = 0, w = 0;
    for (ArmyId a : b.side[s].armies)
        for (auto& r : armies[a].regiments) {
            if (r.strength < 60) continue;
            m += (r.routed ? 0.f : r.morale) * r.strength;
            w += r.strength;
        }
    return w > 0 ? m / w : 0;
}

float World::SideStrength(const Battle& b, int s) {
    float w = 0;
    for (ArmyId a : b.side[s].armies)
        for (auto& r : armies[a].regiments)
            if (!r.routed) w += r.strength;
    return w;
}

void World::BattleTick(Battle& b) {
    ++b.day;
    const Terrain terr = provinces[b.province].terrain;
    for (int s = 0; s < 2; ++s) b.side[s].dice = (float)RandI(1, 10);

    for (int ph = 0; ph < 3; ++ph) {
        b.phase = (BattlePhase)ph;
        b.phaseTick = ph;
        for (int s = 0; s < 2; ++s) ArrangeLines(b, s);
        if (b.side[0].front.empty() || b.side[1].front.empty()) break;

        // damage accumulators: per side, per front/back regiment
        struct Hit { RegRef target; float casualties; float morale; };
        std::vector<Hit> hits;
        float sideDamage[2] = {0, 0};

        for (int s = 0; s < 2; ++s) {
            int e = 1 - s;
            BattleSide& S = b.side[s];
            BattleSide& E = b.side[e];
            const Country& C = countries[S.leader];
            const General* gS = S.general >= 0 ? &generals[S.general] : nullptr;
            const General* gE = E.general >= 0 ? &generals[E.general] : nullptr;
            float roll = S.dice + (gS ? gS->AttackValue() : 0) - (gE ? gE->DefenseValue() : 0);
            if (s == 0) roll -= terrains[(int)terr].defense;   // attacker fights into the terrain
            roll = std::max(1.f, roll);
            float commandPenalty = 1.f;
            for (ArmyId a : S.armies) {
                const Army& ar = armies[a];
                int lim = ar.general >= 0 ? generals[ar.general].CommandLimit() + (int)C.mods.commandLimit : 8;
                if (ar.Size() > lim) commandPenalty = std::min(commandPenalty, std::max(0.6f, 1.f - 0.02f * (ar.Size() - lim)));
            }

            auto attackWith = [&](const RegRef& ref, int slot, int slots, bool fromBack) {
                Regiment* r = RegAt(ref);
                const UnitType& t = unitTypes[r->type];
                int cat = (int)t.category;
                float stat = 0;
                switch (b.phase) {
                    case BattlePhase::Skirmish:
                        stat = t.skirmish * (1.f + (float)C.mods.skirmish) * (gS && (gS->traits & TraitSkirmishMaster) ? 1.25f : 1.f);
                        if (t.category == UnitCategory::Artillery) stat = t.fire * 0.45f;
                        break;
                    case BattlePhase::Fire:
                        stat = t.fire * (1.f + (float)C.mods.fire[cat]);
                        if (t.category == UnitCategory::Artillery && gS && (gS->traits & TraitArtillerist)) stat *= 1.2f;
                        break;
                    case BattlePhase::Shock:
                        stat = fromBack ? 0.f : t.shock * (1.f + (float)C.mods.shock[cat]);
                        if (t.category == UnitCategory::Cavalry && gS && (gS->traits & TraitCavalryExpert)) stat *= 1.2f;
                        break;
                }
                if (stat <= 0.01f) return;
                // pick the opposing regiment
                if (E.front.empty()) return;
                int ti = fromBack ? RandI(0, (int)E.front.size() - 1)
                                  : std::min((int)E.front.size() - 1, (int)((slot + 0.5f) * E.front.size() / std::max(1, slots)));
                RegRef tref = E.front[ti];
                Regiment* tr = RegAt(tref);
                const UnitType& tt = unitTypes[tr->type];
                const Country& TC = countries[armies[tref.army].owner];
                float mult = (r->strength / t.men) * (0.5f + 0.5f * r->morale) * t.discipline * (1.f + r->experience * 0.3f);
                mult *= 1.f + t.terrainMod[(int)terr];
                mult *= commandPenalty;
                if (b.phase == BattlePhase::Shock && t.category == UnitCategory::Cavalry) {
                    if (tt.category == UnitCategory::Infantry)
                        mult *= std::max(0.15f, 1.f - tt.antiCav * (1.f + (float)TC.mods.antiCav) * (0.4f + 0.6f * tr->morale));
                    else if (tt.category == UnitCategory::Artillery)
                        mult *= 1.5f;
                    // flanking: cavalry on the wings facing infantry
                    bool wing = slot < 2 || slot >= slots - 2;
                    if (wing && tt.category != UnitCategory::Cavalry) mult *= 1.2f;
                }
                if (fromBack && b.phase == BattlePhase::Fire) mult *= 1.0f;  // artillery fires over the line
                float def = tt.defense * (1.f + (float)TC.mods.defense) * (1.f + tr->experience * 0.2f);
                if (s == 0) def *= 1.f + 0.08f * provinces[b.province].fort;
                float cas = stat * mult * roll * 5.5f / def;
                float mor = (cas / tt.men * 4.2f + stat * mult * roll * 0.0035f) / tt.morale;
                mor *= 1.f + (float)C.mods.moraleDamage;
                const General* tg = armies[tref.army].general >= 0 ? &generals[armies[tref.army].general] : nullptr;
                float moraleMod = 1.f + (float)TC.mods.morale + (tg ? tg->MoraleBonus() : 0.f);
                mor /= moraleMod;
                hits.push_back({tref, cas, mor});
                sideDamage[s] += cas;
            };
            int slots = (int)S.front.size();
            for (int i = 0; i < slots; ++i) attackWith(S.front[i], i, slots, false);
            if (b.phase != BattlePhase::Shock)
                for (size_t i = 0; i < S.back.size(); ++i) attackWith(S.back[i], (int)i, (int)S.back.size(), true);
        }
        for (auto& h : hits) {
            Regiment* r = RegAt(h.target);
            if (!r) continue;
            float lost = std::min(r->strength, h.casualties);
            r->strength -= lost;
            r->morale = std::max(0.f, r->morale - h.morale);
            int s = (armies[h.target.army].battle == b.id && std::find(b.side[0].armies.begin(), b.side[0].armies.end(), h.target.army) != b.side[0].armies.end()) ? 0 : 1;
            b.side[s].losses += lost;
            if (r->morale <= 0.02f || r->strength < 60) r->routed = true;
        }
        b.lastDamage[0] = sideDamage[0];
        b.lastDamage[1] = sideDamage[1];
    }
    // experience
    for (int s = 0; s < 2; ++s)
        for (ArmyId a : b.side[s].armies)
            for (auto& r : armies[a].regiments) r.experience = std::min(1.f, r.experience + 0.006f);

    // decide
    float m0 = SideMorale(b, 0), m1 = SideMorale(b, 1);
    float st0 = SideStrength(b, 0) / std::max(1.f, b.side[0].startStrength);
    float st1 = SideStrength(b, 1) / std::max(1.f, b.side[1].startStrength);
    bool lose0 = m0 < 0.12f || st0 < 0.08f || b.side[0].front.empty();
    bool lose1 = m1 < 0.12f || st1 < 0.08f || b.side[1].front.empty();
    if (lose0 && lose1) { if (m0 + st0 < m1 + st1) lose1 = false; else lose0 = false; }
    if (!lose0 && !lose1 && b.day >= 12) lose0 = true;  // the defender holds the field
    if (lose0) EndBattle(b, 1);
    else if (lose1) EndBattle(b, 0);
}

ProvinceId World::FindRetreat(const Army& a, ProvinceId from) const {
    ProvinceId best = kNone;
    float bestScore = -1e9f;
    ProvinceId cap = countries[a.owner].capital;
    for (ProvinceId n : provinces[from].neighbors) {
        const Province& p = provinces[n];
        if (p.sea || !CanEnter(a.owner, n)) continue;
        bool enemy = false;
        for (auto& o : armies) if (o.alive && o.location == n && Hostile(o.owner, a.owner)) enemy = true;
        if (enemy) continue;
        float score = 0;
        if (p.controller == a.owner) score += 10;
        else if (!Hostile(p.controller, a.owner)) score += 6;
        if (cap >= 0) score -= EdgeKm(n, cap) * 0.01f;
        score += p.fort * 2.f;
        if (score > bestScore) { bestScore = score; best = n; }
    }
    return best;
}

static void DeductPopulation(World& w, CountryId c, float men) {
    double total = 0;
    for (auto& p : w.provinces) if (!p.sea && p.owner == c) total += p.population;
    if (total <= 0) return;
    for (auto& p : w.provinces)
        if (!p.sea && p.owner == c) p.population = std::max(1000.0, p.population - men * (p.population / total));
}

void World::EndBattle(Battle& b, int winner) {
    b.active = false;
    b.winner = winner;
    int loser = 1 - winner;
    BattleSide& W = b.side[winner];
    BattleSide& L = b.side[loser];

    // pursuit
    float pursuit = 0;
    for (ArmyId a : W.armies)
        for (auto& r : armies[a].regiments)
            if (!r.routed) pursuit += unitTypes[r.type].pursuit * r.strength / unitTypes[r.type].men;
    float pursuitLosses = pursuit * 55.f * (0.5f + 0.1f * W.dice);
    float loserMen = SideStrength(b, loser) + 1.f;
    for (ArmyId a : L.armies)
        for (auto& r : armies[a].regiments) {
            float share = r.strength / loserMen;
            float lost = std::min(r.strength, pursuitLosses * share + (r.routed ? r.strength * 0.08f : 0.f));
            r.strength -= lost;
            L.losses += lost;
        }

    // casualties hit the home population and war exhaustion
    std::vector<CountryId> owners[2];
    for (int s = 0; s < 2; ++s) {
        float men = 0;
        for (ArmyId a : b.side[s].armies) men += (float)ArmyMen(armies[a]);
        for (ArmyId a : b.side[s].armies) {
            CountryId o = armies[a].owner;
            if (std::find(owners[s].begin(), owners[s].end(), o) == owners[s].end()) owners[s].push_back(o);
        }
        for (CountryId o : owners[s]) {
            countries[o].warExhaustion += b.side[s].losses / 4000.0 / owners[s].size();
            RecordLosses(o, b.side[s].losses / owners[s].size());   // the dead and crippled never return
            countries[o].lossesBattle += b.side[s].losses / owners[s].size();
            DeductPopulation(*this, o, b.side[s].losses / owners[s].size());
        }
    }

    // generals
    float size = b.side[0].startStrength + b.side[1].startStrength;
    for (ArmyId a : W.armies)
        if (armies[a].general >= 0) {
            General& g = generals[armies[a].general];
            g.xp += size / 2500.f * (1.f + (float)countries[g.country].mods.generalXp);
            ++g.battlesWon;
        }
    for (ArmyId a : L.armies)
        if (armies[a].general >= 0) {
            General& g = generals[armies[a].general];
            g.xp += size / 6000.f;
            ++g.battlesLost;
            if (RandF() < 0.03f) {
                if (PlayerInvolved(g.country)) Log(MsgType::Battle, g.name + " has fallen in battle!", b.province);
                g.alive = false;
                UnassignGeneral(g.id);
            }
        }

    // prestige & war score
    float lossW = W.losses, lossL = L.losses;
    float swing = std::min(14.f, 0.5f + (lossW + lossL) / 3500.f);
    for (CountryId o : owners[winner]) countries[o].prestige += swing * 0.3;
    for (CountryId o : owners[loser]) countries[o].prestige -= swing * 0.2;
    if (b.warId != kNone) {
        War& w = wars[b.warId];
        int wSide = w.SideOf(W.leader);
        if (wSide >= 0) {
            w.battleScore += (wSide == 0 ? 1 : -1) * swing;
            w.battleScore = std::clamp(w.battleScore, -35.0, 35.0);
            w.casualties[wSide] += lossW;
            w.casualties[1 - wSide] += lossL;
        }
    }

    // retreat or surrender
    for (ArmyId a : L.armies) {
        Army& ar = armies[a];
        ar.battle = kNone;
        for (auto& r : ar.regiments) { r.routed = false; r.morale = std::min(r.morale, 0.2f); }
        ProvinceId to = FindRetreat(ar, b.province);
        if (to == kNone) {
            if (PlayerInvolved(ar.owner)) Log(MsgType::Battle, ar.name + " was surrounded and forced to surrender!", b.province);
            for (auto& r : ar.regiments) { L.losses += r.strength; r.strength = 0; }
            if (ar.general != kNone) UnassignGeneral(ar.general);
            ar.regiments.clear();
            ar.alive = false;
            continue;
        }
        ar.path.clear();
        ar.path.push_back(to);
        ar.moveProgress = 0;
        ar.retreatDays = 6;
    }
    for (ArmyId a : W.armies) {
        Army& ar = armies[a];
        ar.battle = kNone;
        for (auto& r : ar.regiments) r.routed = false;
    }

    char buf[512];
    std::snprintf(buf, sizeof buf, "%s victory at %s! %s losses: %d, %s losses: %d.",
                  countries[W.leader].adj.c_str(), provinces[b.province].name.c_str(), countries[b.side[0].leader].adj.c_str(),
                  (int)b.side[0].losses, countries[b.side[1].leader].adj.c_str(), (int)b.side[1].losses);
    bool playerSide = false;
    if (!observerMode)
        for (int s = 0; s < 2; ++s)
            for (ArmyId a : b.side[s].armies) if (armies[a].owner == player) playerSide = true;
    if (playerSide || (b.warId != kNone && !observerMode && wars[b.warId].SideOf(player) >= 0))
        Log(MsgType::Battle, buf, b.province);
    b.log.push_back(buf);
}

void World::UpdateBattles() {
    for (auto& b : battles) {
        if (!b.active) continue;
        // drop armies that died
        for (int s = 0; s < 2; ++s) {
            auto& v = b.side[s].armies;
            v.erase(std::remove_if(v.begin(), v.end(), [&](ArmyId a) { return !armies[a].alive; }), v.end());
        }
        if (b.side[0].armies.empty() || b.side[1].armies.empty()) {
            int winner = b.side[0].armies.empty() ? 1 : 0;
            if (b.side[winner].armies.empty()) { b.active = false; continue; }
            EndBattle(b, winner);
            continue;
        }
        BattleTick(b);
    }
}

}  // namespace fh
