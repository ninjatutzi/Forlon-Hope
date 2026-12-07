// Economy, population, research and the world market.
#include <algorithm>
#include <cmath>

#include "world/World.h"

namespace fh {

static const float kGrainTerrain[(int)Terrain::Count] = {1.25f, 0.7f, 0.85f, 0.5f, 0.65f, 0.95f};
static const double kStockTarget[GoodCount] = {60, 40, 40, 30, 40, 30, 20, 25, 300, 60, 300, 120};

bool World::IsAcceptedCulture(const Country& c, int culture) const {
    if (c.culture == culture) return true;
    return std::find(c.accepted.begin(), c.accepted.end(), culture) != c.accepted.end();
}

int World::CountryProvinceCount(CountryId c) const {
    int n = 0;
    for (auto& p : provinces) if (!p.sea && p.owner == c) ++n;
    return n;
}

double World::ProvinceValue(ProvinceId id) const {
    const Province& p = provinces[id];
    double v = 1.0 + p.population / 150000.0 + p.fort * 0.5;
    if (p.owner >= 0 && countries[p.owner].capital == id) v += 4.0;
    return v;
}

double World::CountryValue(CountryId c) const {
    double v = 0;
    for (auto& p : provinces) if (!p.sea && p.owner == c) v += ProvinceValue(p.id);
    return v;
}

double World::ProvinceTax(const Province& p, const Country& c) const {
    if (p.controller != p.owner) return 0;
    double t = p.population / 1e6 * 15.0 * c.taxRate * (0.5 + c.literacy) * (1.0 + c.mods.tax);
    t *= 0.75 + c.stability / 200.0;
    t *= 1.0 - p.devastation;
    if (!IsAcceptedCulture(c, p.culture)) t *= 0.7;
    return t;
}

double World::ArmyUpkeep(const Country& c) const {
    double u = 0;
    for (auto& a : armies) {
        if (!a.alive || a.owner != c.id) continue;
        for (auto& r : a.regiments) u += unitTypes[r.type].upkeep * (0.4 + 0.6 * r.strength / unitTypes[r.type].men);
    }
    return u * c.armyMaintenance;
}

void World::RecalcCountryTotals() {
    for (auto& c : countries) { c.population = 0; c.maxManpower = 0; }
    for (auto& p : provinces) {
        if (p.sea || p.owner < 0) continue;
        Country& c = countries[p.owner];
        c.population += p.population;
        if (p.controller == p.owner) {
            double share = IsAcceptedCulture(c, p.culture) ? 0.03 : 0.012;
            c.maxManpower += p.population * share;
        }
    }
    for (auto& c : countries) c.maxManpower *= 1.0 + c.mods.manpower;
}

void World::UpdateMarket() {
    for (int g = 0; g < GoodCount; ++g) {
        GoodInfo& gi = goods[g];
        double target = gi.basePrice * std::clamp((gi.worldDemand + 40.0) / (gi.worldSupply + 40.0), 0.5, 2.0);
        gi.price = (float)(0.75 * gi.price + 0.25 * target);
        gi.worldDemand = gi.worldSupply = 0;
    }
    // trade efficiency: agreements help, embargoes hurt (weighted by the embargoer's economic weight)
    double avgPop = 0;
    int alive = 0;
    for (auto& c : countries) if (c.alive) { avgPop += c.population; ++alive; }
    avgPop /= std::max(1, alive);
    for (auto& c : countries) {
        if (!c.alive) continue;
        double eff = 0.85 + c.mods.trade;
        for (auto& o : countries) {
            if (!o.alive || o.id == c.id) continue;
            if (Rel(c.id, o.id).trade) eff += 0.04;
            if (Rel(o.id, c.id).embargo) eff -= 0.05 * std::clamp(o.population / avgPop, 0.3, 2.5);
            if (AtWar(c.id, o.id)) eff -= 0.01 * std::clamp(o.population / avgPop, 0.3, 2.5);
        }
        c.tradeEfficiency = std::clamp(eff, 0.35, 1.25);
    }
}

void World::UpdateEconomy() {
    // reparations
    for (auto& r : reparations) {
        if (r.monthsLeft <= 0) continue;
        --r.monthsLeft;
        if (!countries[r.from].alive || !countries[r.to].alive) { r.monthsLeft = 0; continue; }
        countries[r.from].treasury -= r.perMonth;
        countries[r.from].accRepOut += r.perMonth;
        countries[r.to].treasury += r.perMonth;
        countries[r.to].accRepIn += r.perMonth;
    }
    reparations.erase(std::remove_if(reparations.begin(), reparations.end(), [](const Reparation& r) { return r.monthsLeft <= 0; }), reparations.end());

    for (auto& c : countries) {
        if (!c.alive) continue;
        MonthlyBudget b;
        b.reparations = c.accRepIn;
        b.paidTribute = c.accRepOut;
        b.tribute = c.accTribute;
        c.accRepIn = c.accRepOut = c.accTribute = 0;
        double produced[GoodCount] = {}, consumed[GoodCount] = {};

        // --- raw production & food consumption
        int provCount = 0;
        for (auto& p : provinces) {
            if (p.sea || p.owner != c.id) continue;
            ++provCount;
            if (p.controller != c.id) continue;
            double scale = (1.0 - p.devastation) * (1.0 + c.mods.production);
            double k = p.population / 100000.0;
            produced[p.resource] += (0.6 + k * 0.45) * (1.0 + c.mods.prod[p.resource]) * scale;
            produced[Grain] += k * 0.8 * kGrainTerrain[(int)p.terrain] * (1.0 + c.mods.prod[Grain]) * scale;
            consumed[Grain] += k * 0.72;
            consumed[Wine] += k * 0.04;
            b.tax += ProvinceTax(p, c);
        }
        // armies eat
        for (auto& a : armies) {
            if (!a.alive || a.owner != c.id) continue;
            double use = 0;
            for (auto& r : a.regiments) use += unitTypes[r.type].supply * 0.5;
            double gen = a.general >= 0 ? generals[a.general].SupplyBonus() : 0;
            use *= std::max(0.3, 1.0 + c.mods.supplyUse - gen);
            consumed[Grain] += use;
            if (AtWarAny(c.id)) consumed[Gunpowder] += a.Size() * 0.3;
        }
        for (int g = 0; g < GoodCount; ++g) {
            c.stock[g] += produced[g] - consumed[g];
            goods[g].worldSupply += produced[g];
            goods[g].worldDemand += consumed[g];
        }

        // --- workshops: turn raw goods into military goods
        c.industryCapacity = c.population / 1e6 * 7.0 * (1.0 + c.mods.industry) * (0.5 + c.literacy);
        double cap = c.industryCapacity;
        static const Good made[] = {Muskets, Uniforms, Gunpowder, Cannons};
        for (Good g : made) {
            double want = std::max(0.0, kStockTarget[g] * (c.rank == 0 ? 2.0 : 1.0) - c.stock[g]);
            double units = std::min(want, cap * (g == Cannons ? 0.3 : 0.6) * (g == Cannons ? 1.0 : 10.0));
            if (units <= 0) continue;
            // limit by inputs (buy missing inputs if affordable)
            for (int in = 0; in < kRawGoods; ++in) {
                double need = goods[g].inputs[in] * units;
                if (need <= 0) continue;
                double have = std::max(0.0, c.stock[in]);
                if (have < need) {
                    double buy = need - have;
                    double cost = buy * goods[in].price * (2.0 - c.tradeEfficiency);
                    double importBudget = std::max(0.0, std::min(c.treasury - 60.0, (c.budget.tax + c.budget.trade) * 0.2 - b.imports));
                    if (cost > importBudget) {  // buy what we can afford
                        buy *= importBudget / std::max(0.01, cost);
                        cost = importBudget;
                    }
                    if (buy > 0) { c.treasury -= cost; b.imports += cost; c.stock[in] += buy; goods[in].worldDemand += buy; }
                    units = std::min(units, std::max(0.0, c.stock[in]) / goods[g].inputs[in]);
                }
            }
            if (units <= 0) continue;
            for (int in = 0; in < kRawGoods; ++in) {
                c.stock[in] -= goods[g].inputs[in] * units;
                consumed[in] += goods[g].inputs[in] * units;
            }
            c.stock[g] += units;
            produced[g] += units;
            goods[g].worldSupply += units;
            cap -= units / (g == Cannons ? 1.0 : 10.0);
        }
        c.industryUsed = c.industryCapacity - cap;

        // --- trade: cover deficits, sell surplus
        c.famine = false;
        for (int g = 0; g < GoodCount; ++g) {
            double target = kStockTarget[g] * (c.rank == 0 ? 2.0 : 1.0);
            if (c.stock[g] < 0) {
                double buy = -c.stock[g];
                double cost = buy * goods[g].price * (2.0 - c.tradeEfficiency);
                if (c.treasury > cost || g != Grain) {
                    c.treasury -= cost; b.imports += cost; c.stock[g] = 0;
                    goods[g].worldDemand += buy;
                } else {
                    c.stock[g] = 0;
                    if (g == Grain) c.famine = true;
                }
            } else if (c.stock[g] > target) {
                double sell = (c.stock[g] - target) * 0.35;
                c.stock[g] -= sell;
                b.trade += sell * goods[g].price * c.tradeEfficiency;
            }
        }
        for (int g = 0; g < GoodCount; ++g) { c.lastProduction[g] = produced[g]; c.lastConsumption[g] = consumed[g]; }

        // --- expenses
        b.armyUpkeep = ArmyUpkeep(c);
        b.education = c.population / 1e6 * 4.0 * c.eduSpending;
        b.administration = provCount * 0.12 + c.population / 1e6 * 0.8;
        // imports, reparations and received tribute were already booked directly on the treasury
        c.treasury += b.tax + b.trade - b.armyUpkeep - b.education - b.administration;
        if (c.overlord != kNone && countries[c.overlord].alive) {
            double trib = b.tax * 0.25;
            b.paidTribute += trib;
            c.treasury -= trib;
            countries[c.overlord].treasury += trib;
            countries[c.overlord].accTribute += trib;
        }
        if (c.treasury < 0) {
            c.stability -= 1.0;
            c.treasury *= 1.01;  // interest on debt
        }
        c.budget = b;
    }
}

void World::UpdatePopulation() {
    for (auto& c : countries) {
        if (!c.alive) continue;
        double growth = c.birthRate + c.mods.birthRate - (c.mortality + c.mods.mortality);
        if (c.famine) growth -= 0.015;
        for (auto& p : provinces) {
            if (p.sea || p.owner != c.id) continue;
            double g = growth;
            if (p.controller != p.owner) g -= 0.01;
            p.population *= 1.0 + g / 12.0;
            p.devastation = std::max(0.f, p.devastation - 0.015f);
        }
        // literacy
        double lg = (0.0015 + 0.009 * c.eduSpending) * (1.0 + c.mods.literacyGrowth) * (1.0 - c.literacy);
        c.literacy = std::min(0.95, c.literacy + lg / 12.0);
        // stability drifts toward a target
        double target = 55 + (0.5 - c.taxRate) * 60 + c.mods.stability - c.warExhaustion * 0.4 + std::min(20.0, c.prestige * 0.08);
        if (c.famine) target -= 15;
        if (c.treasury < 0) target -= 10;
        c.stability += std::clamp(target - c.stability, -0.8, 0.8);
        c.stability = std::clamp(c.stability, 0.0, 100.0);
        // manpower
        c.manpower = std::min(c.maxManpower, c.manpower + c.maxManpower / 48.0);
        if (c.manpower < 0) c.manpower = 0;
        // prestige decays toward rank baseline
        double base = c.rank == 0 ? 50 : (c.rank == 1 ? 25 : 5);
        c.prestige += (base - c.prestige) * 0.01;
    }
}

bool World::CanResearch(const Country& c, int tech) const {
    if (tech < 0 || c.techs[tech]) return false;
    for (int r : techs[tech].prereqs) if (!c.techs[r]) return false;
    return true;
}

void World::UpdateResearch(Country& c) {
    double pts = 3.0 + c.population / 1e6 * c.literacy * 14.0 * (1.0 + c.mods.research) * (0.6 + c.eduSpending * 0.8);
    c.researchPerMonth = pts;
    c.researchProgress += pts;
    if (c.currentTech == kNone) {
        if (c.id == player && !observerMode) {
            c.researchProgress = std::min(c.researchProgress, 2000.0);  // bank a little
            return;
        }
        // AI: cheapest available, prefer army when at war
        double best = 1e18;
        for (size_t t = 0; t < techs.size(); ++t) {
            if (!CanResearch(c, (int)t)) continue;
            double score = techs[t].cost * (0.8 + 0.4 * RandF());
            if (techs[t].category == "army" && AtWarAny(c.id)) score *= 0.7;
            if (score < best) { best = score; c.currentTech = (int)t; }
        }
        if (c.currentTech == kNone) return;
    }
    Tech& t = techs[c.currentTech];
    if (c.researchProgress >= t.cost) {
        c.researchProgress -= t.cost;
        c.techs[c.currentTech] = true;
        if (c.id == player && !observerMode) Log(MsgType::Research, "Our scholars have completed research on " + t.name + ".");
        c.currentTech = kNone;
        RecomputeModifiers(c);
    }
}

double World::MilitaryStrength(CountryId c) const {
    double s = 0;
    for (auto& a : armies) if (a.alive && a.owner == c) s += ArmyStrength(a);
    return s;
}

double World::Score(CountryId c) const {
    const Country& co = countries[c];
    return co.prestige + co.industryCapacity * 4.0 + MilitaryStrength(c) * 0.15 + co.population / 1e6 * 3.0;
}

}  // namespace fh
