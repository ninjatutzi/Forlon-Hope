// Computer opponents: economy, recruitment, army control, diplomacy, war and peace.
#include <algorithm>
#include <cmath>

#include "world/World.h"

namespace fh {

static float Dist(const World& w, ProvinceId a, ProvinceId b) {
    float dx = w.provinces[a].cityX - w.provinces[b].cityX, dy = w.provinces[a].cityY - w.provinces[b].cityY;
    return std::sqrt(dx * dx + dy * dy);
}

static bool Friendly(const World& w, CountryId me, CountryId other) {
    return other == me || w.Allied(me, other) || w.IsSubjectOf(other, me) || w.IsSubjectOf(me, other);
}

void World::AIUpdateDaily() {
    for (auto& c : countries) {
        if (!c.alive || (c.id == player && !observerMode)) continue;
        if ((c.id + dayCounter) % 3 != 0) continue;
        AIMilitary(c);
    }
}

void World::AIUpdateMonthly(Country& c) {
    // finances
    double income = c.budget.tax + c.budget.trade + c.budget.tribute;
    if (c.treasury < 0 || income < c.budget.Expenses() * 0.9) c.taxRate = std::min(0.75, c.taxRate + 0.05);
    else if (c.stability < 35) c.taxRate = std::max(0.25, c.taxRate - 0.05);
    else if (c.treasury > income * 12) c.taxRate = std::max(0.35, c.taxRate - 0.02);
    c.eduSpending = c.treasury > 100 ? 0.4 : 0.15;
    c.armyMaintenance = (AtWarAny(c.id) || c.treasury > 50) ? 1.0 : 0.75;
    if (c.treasury < 0) { c.eduSpending = 0.05; c.armyMaintenance = AtWarAny(c.id) ? 0.85 : 0.6; }

    // mobilisation: raise conscription when the pool runs dry in war, relax it in peace
    {
        bool war = AtWarAny(c.id);
        int want = c.conscriptionLaw;
        if (war && c.manpower < 4000 + c.population * 0.0005 && c.stability > 35) want = std::min(c.conscriptionLaw + 1, 3);
        if (war && c.warExhaustion > 25 && c.manpower < 2000 && c.stability > 45) want = std::max(want, 4);
        if (!war && c.conscriptionLaw > 1 && c.manpower > c.maxManpower * 0.6 && c.manpower > 10000) want = c.conscriptionLaw - 1;
        if (!war && c.conscriptionLaw < 1) want = 1;
        if (want != c.conscriptionLaw) SetConscriptionLaw(c.id, want);
    }
    // manufactories
    if (c.factoriesBuilding == 0 && c.treasury > FactoryCost(c) * 2.5 + 100) BuildFactory(c.id);

    AIRecruit(c);
    AIDiplomacy(c);
    AIPeace(c);
    AIWarDeclaration(c);

    // promote and hire generals
    for (GeneralId g : c.generals)
        if (generals[g].alive && !generals[g].fieldMarshal && generals[g].xp >= 100) PromoteGeneral(g);
}

// ---------------------------------------------------------------------------
void World::AIRecruit(Country& c) {
    if (c.overlord != kNone && c.treasury < 30) return;
    double income = c.budget.tax + c.budget.trade + c.budget.tribute + c.budget.reparations;
    bool war = AtWarAny(c.id);
    double upkeep = ArmyUpkeep(c);
    double budgetShare = war ? 0.8 : 0.55;
    if (c.aggression > 0.6) budgetShare += 0.1;
    double maxUpkeep = income * budgetShare;

    // too expensive: disband weak reserves
    if (upkeep > income * 0.95 && c.treasury < 0) {
        for (auto& a : armies) {
            if (!a.alive || a.owner != c.id || a.battle != kNone) continue;
            if (a.general == kNone && a.name.rfind("Reserve", 0) == 0) { DisbandArmy(a.id); break; }
        }
        return;
    }
    int queueCap = (c.rank == 0 ? 8 : c.rank == 1 ? 5 : 3) + (war ? 3 : 0);
    if ((int)c.recruitQueue.size() >= queueCap) return;
    // reinforce existing regiments before raising new ones
    double men = 0, full = 0;
    for (auto& a : armies)
        if (a.alive && a.owner == c.id)
            for (auto& r : a.regiments) { men += r.strength; full += unitTypes[r.type].men; }
    if (full > 0 && men / full < 0.8 && c.manpower > 1000) return;
    if (upkeep > maxUpkeep) return;

    // composition targets
    int inf = 0, cav = 0, art = 0;
    for (auto& a : armies)
        if (a.alive && a.owner == c.id)
            for (auto& r : a.regiments) {
                auto cat = unitTypes[r.type].category;
                (cat == UnitCategory::Infantry ? inf : cat == UnitCategory::Cavalry ? cav : art)++;
            }
    int total = std::max(1, inf + cav + art);
    std::vector<int> wish;
    if (art < total * 0.14) wish = {UnitTypeById("horse_artillery"), UnitTypeById("foot_artillery")};
    else if (cav < total * 0.2) wish = {UnitTypeById("cossacks"), UnitTypeById("sipahi"), UnitTypeById(RandF() < 0.3f ? "cuirassiers" : "hussars"),
                                        UnitTypeById("dragoons"), UnitTypeById("lancers")};
    else {
        float r = RandF();
        if (r < 0.1f) wish = {UnitTypeById("guard_infantry"), UnitTypeById("grenadiers")};
        else if (r < 0.25f) wish = {UnitTypeById("riflemen"), UnitTypeById("light_infantry")};
        else if (r < 0.4f) wish = {UnitTypeById("janissaries"), UnitTypeById("grenadiers")};
        else wish = {UnitTypeById("line_infantry")};
        if (c.treasury < 80 || (war && c.manpower < c.maxManpower * 0.2)) wish.push_back(UnitTypeById("militia"));
    }
    wish.push_back(UnitTypeById("line_infantry"));
    wish.push_back(UnitTypeById("militia"));

    // recruitment province: capital, or a populous one near the front when at war
    std::vector<ProvinceId> cands;
    for (auto& p : provinces)
        if (!p.sea && p.owner == c.id && p.controller == c.id) cands.push_back(p.id);
    if (cands.empty()) return;
    std::sort(cands.begin(), cands.end(), [&](int a, int b) { return provinces[a].population > provinces[b].population; });
    int tries = war ? 3 : 1;
    if (upkeep < maxUpkeep * 0.6) tries += c.rank == 0 ? 4 : 2;
    tries = std::min(tries, queueCap - (int)c.recruitQueue.size());
    for (int t = 0; t < tries; ++t) {
        ProvinceId where = (RandF() < 0.5f && provinces[c.capital].controller == c.id) ? c.capital : cands[RandI(0, std::min(4, (int)cands.size() - 1))];
        for (int ut : wish) {
            if (ut < 0) continue;
            if (c.treasury < unitTypes[ut].cost + (war ? 10 : 40)) continue;
            if (Recruit(c.id, ut, where)) break;
        }
    }
}

// ---------------------------------------------------------------------------
void World::AIOrganizeArmies(Country& c) {
    std::vector<ArmyId> mine;
    for (auto& a : armies)
        if (a.alive && a.owner == c.id && a.battle == kNone && a.retreatDays <= 0) mine.push_back(a.id);
    // free generals go to the largest armies without a commander
    std::vector<GeneralId> freeGen;
    for (GeneralId g : c.generals) if (generals[g].alive && generals[g].army == kNone) freeGen.push_back(g);
    std::sort(freeGen.begin(), freeGen.end(), [&](int a, int b) {
        return generals[a].AttackValue() + generals[a].DefenseValue() + generals[a].fieldMarshal * 3 >
               generals[b].AttackValue() + generals[b].DefenseValue() + generals[b].fieldMarshal * 3;
    });
    std::sort(mine.begin(), mine.end(), [&](int a, int b) { return armies[a].Size() > armies[b].Size(); });
    for (ArmyId a : mine) {
        if (armies[a].general != kNone || freeGen.empty() || armies[a].Size() < 4) continue;
        AssignGeneral(freeGen.front(), a);
        freeGen.erase(freeGen.begin());
    }
    // reserves: merge into a commanded army in the same province, or march to the nearest one
    for (ArmyId r : mine) {
        Army& res = armies[r];
        if (!res.alive || res.general != kNone || !res.path.empty() || res.mergeInto != kNone) continue;
        ArmyId best = kNone;
        float bestD = 1e9f;
        for (ArmyId a : mine) {
            const Army& t = armies[a];
            if (a == r || !t.alive || t.general == kNone) continue;
            int lim = generals[t.general].CommandLimit() + (int)c.mods.commandLimit;
            if (t.Size() + res.Size() > lim) continue;
            float d = Dist(*this, res.location, t.location);
            if (d < bestD) { bestD = d; best = a; }
        }
        if (best == kNone) continue;
        if (armies[best].location == res.location) MergeArmies(best, r);
        else if (armies[best].path.empty() && armies[best].aiTarget == kNone) {
            // the commanded army is idle: let the reserve walk there
            MoveArmy(r, armies[best].location);
        } else if (bestD < 200) {
            MoveArmy(r, armies[best].location);
        }
    }
    // merge co-located commanded armies that are small
    for (ArmyId a : mine)
        for (ArmyId b : mine) {
            if (a >= b || !armies[a].alive || !armies[b].alive) continue;
            if (armies[a].location != armies[b].location || !armies[a].path.empty() || !armies[b].path.empty()) continue;
            int lim = armies[a].general >= 0 ? generals[armies[a].general].CommandLimit() : 10;
            if (armies[a].Size() + armies[b].Size() <= lim && (armies[a].Size() < 6 || armies[b].Size() < 6)) MergeArmies(a, b);
        }
}

void World::AIMilitary(Country& c) {
    AIOrganizeArmies(c);
    bool war = AtWarAny(c.id);
    std::vector<ArmyId> mine;
    for (auto& a : armies)
        if (a.alive && a.owner == c.id && a.battle == kNone && a.retreatDays <= 0) mine.push_back(a.id);
    if (mine.empty()) return;

    if (!war) {
        // peacetime: return home, sit near the capital or the border with a rival
        for (ArmyId id : mine) {
            Army& a = armies[id];
            a.aiTarget = kNone;
            if (!a.path.empty()) continue;
            const Province& here = provinces[a.location];
            if (here.owner != c.id && !(c.overlord >= 0 && here.owner == c.overlord)) MoveArmy(id, c.capital);
        }
        return;
    }

    // enemy armies
    struct Enemy { ArmyId id; ProvinceId loc; double str; bool inOurLand; };
    std::vector<Enemy> enemies;
    for (auto& e : armies) {
        if (!e.alive || !Hostile(e.owner, c.id)) continue;
        const Province& p = provinces[e.location];
        bool ours = Friendly(*this, c.id, p.owner);
        enemies.push_back({e.id, e.location, ArmyStrength(e), ours});
    }
    auto enemyStrAt = [&](ProvinceId p, float radius) {
        double s = 0;
        for (auto& e : enemies) if (Dist(*this, e.loc, p) <= radius) s += e.str;
        return s;
    };

    for (ArmyId id : mine) {
        Army& a = armies[id];
        if (!a.alive || a.regiments.empty() || a.mergeInto != kNone) continue;
        double myStr = ArmyStrength(a);
        float morale = ArmyMorale(a);
        int men = ArmyMen(a);
        int maxMen = 0;
        for (auto& r : a.regiments) maxMen += unitTypes[r.type].men;
        bool weak = morale < 0.45f || men < maxMen * 0.45 || a.Size() < 3;

        // reserves without a general: stay put unless in danger
        if (a.general == kNone && a.name.rfind("Reserve", 0) == 0) {
            if (enemyStrAt(a.location, 60) > myStr) MoveArmy(id, c.capital);
            continue;
        }
        // keep sieging if not threatened
        const Province& here = provinces[a.location];
        bool sieging = Hostile(c.id, here.controller) && a.path.empty();
        double localThreat = enemyStrAt(a.location, 90);
        if (sieging && localThreat < myStr * 1.1 && !weak) continue;

        if (weak) {
            // fall back to the nearest safe own province
            ProvinceId best = kNone;
            float bd = 1e9f;
            for (auto& p : provinces) {
                if (p.sea || p.controller != c.id) continue;
                if (enemyStrAt(p.id, 70) > myStr * 0.8) continue;
                float d = Dist(*this, a.location, p.id) - p.fort * 30.f;
                if (d < bd) { bd = d; best = p.id; }
            }
            if (best != kNone && best != a.location) MoveArmy(id, best);
            a.aiTarget = kNone;
            continue;
        }

        // still walking to a valid target?
        if (!a.path.empty() && a.aiTarget != kNone && (dayCounter + id) % 15 != 0) {
            const Province& tp = provinces[a.aiTarget];
            if (Hostile(c.id, tp.controller) || enemyStrAt(a.aiTarget, 5) > 0) continue;
        }

        // choose a target
        ProvinceId best = kNone;
        double bestScore = -1e18;
        int battleChoice = -1;
        // 0) reinforce battles fought by us or our allies nearby, above all ones our side is losing
        for (auto& b : battles) {
            if (!b.active || Dist(*this, a.location, b.province) > 260) continue;
            float eta = 0;
            int side = CanJoinBattle(id, b.id, &eta);
            if (side < 0 || eta > 9) continue;
            float ours = SideStrength(b, side), theirs = SideStrength(b, 1 - side);
            bool losing = ours < theirs * 1.1f || SideMorale(b, side) < SideMorale(b, 1 - side);
            bool own = false;
            for (ArmyId o : b.side[side].armies) own |= armies[o].owner == c.id;
            double score = 520.0 + (losing ? 260.0 : 0.0) + (own ? 120.0 : 0.0) - eta * 45.0;
            if (theirs > (ours + myStr) * 2.5f) score -= 600;   // hopeless: do not throw the army away
            if (score > bestScore) { bestScore = score; best = b.province; battleChoice = b.id; }
        }
        // 1) enemy armies we can beat (priority if they are in our land)
        for (auto& e : enemies) {
            double localEnemy = enemyStrAt(e.loc, 40);
            if (localEnemy > myStr * 0.95) continue;
            float d = Dist(*this, a.location, e.loc);
            double score = (e.inOurLand ? 400.0 : 150.0) + e.str * 2.0 - d * 0.9;
            if (score > bestScore) { bestScore = score; best = e.loc; }
        }
        // 2) enemy-held provinces to besiege
        for (auto& p : provinces) {
            if (p.sea || p.owner < 0 || !Hostile(c.id, p.controller)) continue;
            float d = Dist(*this, a.location, p.id);
            if (d > 450) continue;
            double danger = enemyStrAt(p.id, 70);
            if (danger > myStr * 0.9) continue;
            double score = ProvinceValue(p.id) * 12.0 - d * 0.8 - p.fort * 25.0;
            if (p.owner == c.id || p.HasCore(c.id)) score += 120;         // liberate our land
            if (countries[p.owner].capital == p.id) score += 60;
            // spread out: avoid targets other armies already go to
            for (ArmyId o : mine) if (o != id && armies[o].aiTarget == p.id) score -= 150;
            if (score > bestScore) { bestScore = score; best = p.id; }
        }
        if (battleChoice >= 0 && best == battles[battleChoice].province) {
            if (JoinBattle(id, battleChoice)) continue;
        }
        if (best == kNone) {
            // defend the capital
            if (a.location != c.capital) MoveArmy(id, c.capital);
            a.aiTarget = kNone;
            continue;
        }
        if (best == a.location) { a.aiTarget = best; continue; }
        if (MoveArmy(id, best)) a.aiTarget = best;
        else a.aiTarget = kNone;
    }
}

// ---------------------------------------------------------------------------
bool World::AIHandleCallToArms(CountryId caller, CountryId ally, War& w) {
    int side = w.SideOf(caller);
    if (side < 0) return false;
    Evaluation e = EvaluateCallToArms(caller, ally, w);
    if (e.accept) {
        JoinWar(w, ally, side);
        return true;
    }
    if (Allied(caller, ally)) {
        BreakAlliance(ally, caller);
        countries[ally].prestige -= 10;
    }
    Rel(ally, caller).guarantee = false;
    if (PlayerInvolved(caller))
        Log(MsgType::Diplomacy, countries[ally].name + " has refused our call to arms!");
    return false;
}

void World::AIDiplomacy(Country& c) {
    if (c.overlord != kNone) return;
    // embargo enemies, lift embargoes after peace
    for (auto& o : countries) {
        if (!o.alive || o.id == c.id) continue;
        if (AtWar(c.id, o.id) && !Rel(c.id, o.id).embargo && RandF() < 0.5f) SetEmbargo(c.id, o.id, true);
        else if (!AtWar(c.id, o.id) && Rel(c.id, o.id).embargo && !Rel(c.id, o.id).rival && RandF() < 0.08f) {
            // keep embargoes imposed by the overlord's policy (continental system) for a while
            bool overlordWants = false;
            for (CountryId s : Subjects(c.id)) (void)s;
            if (!overlordWants) SetEmbargo(c.id, o.id, false);
        }
    }
    // subjects follow the overlord's embargoes
    for (CountryId s : Subjects(c.id))
        for (auto& o : countries)
            if (o.alive && Rel(c.id, o.id).embargo && s != o.id) Rel(s, o.id).embargo = true;

    if (RandF() > 0.4f) return;
    // improve relations with useful partners
    if ((int)c.improvingWith.size() < c.Diplomats()) {
        CountryId best = kNone;
        float bs = -1e9f;
        for (auto& o : countries) {
            if (!o.alive || o.id == c.id || o.overlord != kNone || AtWar(c.id, o.id)) continue;
            if (std::find(c.improvingWith.begin(), c.improvingWith.end(), o.id) != c.improvingWith.end()) continue;
            float op = Opinion(o.id, c.id);
            if (op > 90) continue;
            float s = (float)MilitaryStrength(o.id) * 0.05f - std::fabs(op) * 0.1f + RandF() * 10.f;
            for (auto& r : countries)
                if (r.alive && Rel(c.id, r.id).rival && Rel(o.id, r.id).rival) s += 25;
            if (Rel(c.id, o.id).rival) s -= 100;
            if (s > bs) { bs = s; best = o.id; }
        }
        if (best != kNone) StartImproveRelations(c.id, best);
    }
    for (CountryId t : std::vector<CountryId>(c.improvingWith))
        if (Opinion(t, c.id) > 90 || !countries[t].alive) StopImproveRelations(c.id, t);

    // alliances
    for (auto& o : countries) {
        if (!o.alive || o.id == c.id || o.overlord != kNone || Allied(c.id, o.id)) continue;
        if (Opinion(c.id, o.id) < 20) continue;
        if (!EvaluateAlliance(o.id, c.id).accept) continue;   // would we want it?
        if (o.id == player && !observerMode) {
            if (RandF() < 0.04f) ProposeAlliance(c.id, o.id);
        } else if (EvaluateAlliance(c.id, o.id).accept && RandF() < 0.3f) {
            ProposeAlliance(c.id, o.id);
        }
    }
    // trade agreements
    for (auto& o : countries) {
        if (!o.alive || o.id == c.id || Rel(c.id, o.id).trade || o.id == player) continue;
        if (Opinion(c.id, o.id) > 35 && RandF() < 0.1f) ProposeTrade(c.id, o.id);
    }
    // break bad alliances
    for (auto& o : countries)
        if (o.alive && Allied(c.id, o.id) && Opinion(c.id, o.id) < -30 && !AtWarAny(c.id)) BreakAlliance(c.id, o.id);
    // great powers guarantee friendly minors nearby
    if (c.rank == 0)
        for (CountryId n : Neighbors(c.id)) {
            Country& o = countries[n];
            if (o.rank == 2 && o.overlord == kNone && !Rel(c.id, n).guarantee && Opinion(c.id, n) > 60 && RandF() < 0.1f)
                SetGuarantee(c.id, n, true);
        }
}

// ---------------------------------------------------------------------------
PeaceOffer World::AIBuildPeaceOffer(const War& w, CountryId winner, CountryId loser, double budget) const {
    PeaceOffer o;
    o.warId = w.id;
    o.from = winner;
    o.to = loser;
    o.fromIsWinner = true;
    const Country& W = countries[winner];
    int winSide = w.SideOf(winner);
    double spent = 0;
    auto tryAdd = [&](PeaceTerm t) {
        double c = TermCost(o, t);
        if (spent + c > budget) return false;
        o.terms.push_back(t);
        spent += c;
        return true;
    };
    int loserProvs = CountryProvinceCount(loser);
    bool adjacent = false;
    for (CountryId n : Neighbors(winner)) if (n == loser) adjacent = true;
    // small adjacent loser: annex outright
    if (adjacent && loserProvs <= 2 && W.aggression > 0.3 && tryAdd({TermType::AnnexAll, loser})) return o;
    // puppet
    if (countries[loser].overlord == kNone && (W.aggression > 0.6 || w.goal == WarGoal::Puppet) && countries[loser].rank != 0 &&
        tryAdd({TermType::Puppet, loser}))
        return o;
    // weaken a rival by releasing nations
    if (Rel(winner, loser).rival && W.aggression > 0.5)
        for (CountryId n : Releasables(loser)) {
            bool occupied = false;
            for (auto& p : provinces) if (!p.sea && p.owner == loser && p.HasCore(n) && w.SideOf(p.controller) == winSide) occupied = true;
            if (occupied && tryAdd({TermType::Release, n})) break;
        }
    // occupied provinces bordering our land
    std::vector<ProvinceId> cands;
    for (auto& p : provinces) {
        if (p.sea || p.owner != loser || w.SideOf(p.controller) != winSide) continue;
        if (countries[loser].capital == p.id && loserProvs > 1) continue;
        bool border = p.HasCore(winner);
        for (int n : p.neighbors) if (provinces[n].owner == winner) border = true;
        if (border) cands.push_back(p.id);
    }
    std::sort(cands.begin(), cands.end(), [&](int a, int b) { return ProvinceValue(a) > ProvinceValue(b); });
    for (ProvinceId p : cands) tryAdd({TermType::Province, p});
    if (budget - spent >= 10) tryAdd({TermType::Reparations, loser});
    if (budget - spent >= 8) tryAdd({TermType::Humiliate, loser});
    if (W.tag == "FRA" && budget - spent >= 10) {
        int gbr = CountryByTag("GBR");
        if (gbr >= 0 && gbr != loser && countries[gbr].alive && AtWar(winner, gbr)) tryAdd({TermType::Embargo, gbr});
    }
    return o;
}

void World::AIPeace(Country& c) {
    for (auto& w : wars) {
        if (!w.active) continue;
        int side = w.SideOf(c.id);
        if (side < 0) continue;
        CountryId enemy = w.Leader(1 - side);
        if (enemy < 0) continue;
        bool leader = w.Leader(side) == c.id;
        double ws = WarScoreFor(w, c.id);
        int months = (date.Serial() - w.start.Serial()) / 30;
        bool toPlayer = enemy == player && !observerMode;
        if (toPlayer && date.Serial() - w.lastAIOffer < 180) continue;

        if (!leader) {
            // minor participants make a separate peace when crushed
            if (ws < -60 || c.warExhaustion > 60) {
                PeaceOffer o = AIBuildPeaceOffer(w, enemy, c.id, std::max(0.0, -ws));
                if (toPlayer) continue;  // the player negotiates with leaders only via the peace screen
                o.from = c.id; o.to = enemy; o.fromIsWinner = false;
                if (EvaluatePeace(o).accept) { ApplyPeace(o); return; }
            }
            continue;
        }
        if (RandF() > 0.5f) continue;
        if (ws >= 20 || (months > 18 && ws >= 8)) {
            PeaceOffer o = AIBuildPeaceOffer(w, c.id, enemy, ws + c.warExhaustion * 0.1);
            if (o.terms.empty()) continue;
            if (toPlayer) {
                w.lastAIOffer = date.Serial();
                std::string text = c.name + " demands peace on the following terms:";
                for (auto& t : o.terms) {
                    switch (t.type) {
                        case TermType::Province: text += "\n - Cede " + provinces[t.target].name; break;
                        case TermType::Puppet: text += "\n - Become a puppet of " + c.name; break;
                        case TermType::AnnexAll: text += "\n - Full annexation"; break;
                        case TermType::Release: text += "\n - Release " + countries[t.target].name; break;
                        case TermType::Reparations: text += "\n - Pay reparations for five years"; break;
                        case TermType::Humiliate: text += "\n - Public humiliation"; break;
                        case TermType::Embargo: text += "\n - Embargo " + countries[t.target].name; break;
                        case TermType::BreakAlliances: text += "\n - Renounce all alliances"; break;
                    }
                }
                Popup p;
                p.title = "Peace Offer";
                p.text = text;
                p.options = {"Accept these terms", "Fight on"};
                p.onChoice = [this, o](int ch) { if (ch == 0 && wars[o.warId].active) ApplyPeace(o); };
                popups.push_back(p);
            } else if (EvaluatePeace(o).accept) {
                ApplyPeace(o);
                return;
            }
        } else if (ws <= -25 || (c.warExhaustion > 35 && ws < 5) || (months > 36 && std::fabs(ws) < 10)) {
            // offer concessions (or a white peace) to the enemy
            double give = std::max(0.0, -ws * 0.8);
            PeaceOffer o = AIBuildPeaceOffer(w, enemy, c.id, give);
            o.from = c.id; o.to = enemy; o.fromIsWinner = false;
            if (toPlayer) {
                w.lastAIOffer = date.Serial();
                std::string text = c.name + " sues for peace" + (o.terms.empty() ? std::string(" (white peace).") : " and offers:");
                for (auto& t : o.terms) {
                    if (t.type == TermType::Province) text += "\n - " + provinces[t.target].name;
                    else if (t.type == TermType::Puppet) text += "\n - To become our puppet";
                    else if (t.type == TermType::AnnexAll) text += "\n - Annexation of " + c.name;
                    else if (t.type == TermType::Reparations) text += "\n - War reparations";
                    else if (t.type == TermType::Humiliate) text += "\n - Recognition of our superiority";
                    else if (t.type == TermType::Release) text += "\n - Release of " + countries[t.target].name;
                    else if (t.type == TermType::Embargo) text += "\n - An embargo on " + countries[t.target].name;
                }
                Popup p;
                p.title = "Peace Offer";
                p.text = text;
                p.options = {"Accept", "Refuse"};
                p.onChoice = [this, o](int ch) { if (ch == 0 && wars[o.warId].active) ApplyPeace(o); };
                popups.push_back(p);
            } else if (EvaluatePeace(o).accept) {
                ApplyPeace(o);
                return;
            }
        }
    }
}

void World::AIWarDeclaration(Country& c) {
    if (c.overlord != kNone || AtWarAny(c.id) || c.stability < 40 || c.warExhaustion > 8) return;
    if (date.Serial() - Date{1805, 1, 1}.Serial() < 365) return;  // grace period at game start
    if (RandF() > c.aggression * 0.06) return;
    double myStr = MilitaryStrength(c.id);
    for (CountryId s : Subjects(c.id)) myStr += MilitaryStrength(s) * 0.7;
    for (auto& o : countries) if (o.alive && Allied(c.id, o.id)) myStr += MilitaryStrength(o.id) * 0.4;

    CountryId best = kNone;
    double bestScore = 0;
    for (CountryId n : Neighbors(c.id)) {
        Country& t = countries[n];
        if (!CanDeclareWar(c.id, n)) continue;
        if (Rel(c.id, n).nap && c.aggression < 0.8) continue;
        CountryId realTarget = t.overlord != kNone ? t.overlord : n;
        double theirStr = MilitaryStrength(realTarget);
        for (CountryId s : Subjects(realTarget)) theirStr += MilitaryStrength(s);
        for (auto& o : countries)
            if (o.alive && (Allied(realTarget, o.id) || Rel(o.id, realTarget).guarantee || Rel(o.id, n).guarantee)) theirStr += MilitaryStrength(o.id) * 0.8;
        if (myStr < theirStr * 1.4) continue;
        double score = myStr / std::max(1.0, theirStr);
        if (HasClaim(c.id, n)) score += 2;
        if (Rel(c.id, n).rival) score += 1.5;
        score -= Opinion(c.id, n) * 0.02;
        if (score > bestScore) { bestScore = score; best = n; }
    }
    if (best == kNone) return;
    WarGoal goal = WarGoal::Conquest;
    ProvinceId gp = kNone;
    for (auto& p : provinces) if (!p.sea && p.owner == best && p.HasCore(c.id)) { gp = p.id; break; }
    if (gp == kNone) {
        if (c.rank == 0 && countries[best].rank == 2 && countries[best].overlord == kNone) goal = WarGoal::Puppet;
        else
            for (auto& p : provinces) {
                if (p.sea || p.owner != best) continue;
                for (int n : p.neighbors) if (provinces[n].owner == c.id) { gp = p.id; break; }
                if (gp != kNone) break;
            }
    }
    DeclareWar(c.id, best, goal, gp);
}

}  // namespace fh
