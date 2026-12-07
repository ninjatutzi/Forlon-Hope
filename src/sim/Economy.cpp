// Economy, population, research and the world market.
#include <algorithm>
#include <cmath>

#include "world/World.h"

namespace fh {

static const float kGrainTerrain[(int)Terrain::Count] = {1.25f, 0.7f, 0.85f, 0.5f, 0.65f, 0.95f};
static const double kStockTarget[GoodCount] = {60, 40, 40, 30, 40, 30, 20, 25, 300, 60, 300, 120, 200};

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
    t *= 1.0 - EconPenalty(c);   // conscripts do not pay taxes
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

// Manpower works like in HOI4: a conscription law defines which share of the population may serve.
// Men under arms and men lost (killed, crippled, captured) are subtracted from that pool.
void World::RecalcCountryTotals() {
    for (auto& c : countries) { c.population = 0; c.recruitablePop = 0; c.menInService = 0; }
    for (auto& p : provinces) {
        if (p.sea || p.owner < 0) continue;
        Country& c = countries[p.owner];
        c.population += p.population;
        if (p.controller == p.owner) {
            double share = kLaws[c.conscriptionLaw].share * (IsAcceptedCulture(c, p.culture) ? 1.0 : 0.4);
            c.recruitablePop += p.population * share;
        }
    }
    for (auto& a : armies)
        if (a.alive)
            for (auto& r : a.regiments) countries[a.owner].menInService += r.strength;
    for (auto& c : countries) {
        for (auto& q : c.recruitQueue) c.menInService += unitTypes[q.unitType].men;
        c.recruitablePop *= 1.0 + c.mods.manpower;
        c.maxManpower = std::max(0.0, c.recruitablePop - c.menInService - c.manpowerLost);
        if (c.manpower > c.maxManpower) c.manpower = c.maxManpower;
    }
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

    UpdateResources();

    for (auto& c : countries) {
        if (!c.alive) continue;
        MonthlyBudget b;
        b.reparations = c.accRepIn;
        b.paidTribute = c.accRepOut;
        b.tribute = c.accTribute;
        b.imports = c.accImports;
        b.trade = c.accExports;
        c.accRepIn = c.accRepOut = c.accTribute = c.accImports = c.accExports = 0;

        // --- food: grain and wine (stockpiled in granaries and cellars)
        double grainProd = 0, grainUse = 0, wineProd = 0, wineUse = 0;
        int provCount = 0;
        for (auto& p : provinces) {
            if (p.sea || p.owner != c.id) continue;
            ++provCount;
            if (p.controller != c.id) continue;
            double scale = (1.0 - p.devastation) * (1.0 + c.mods.production) * (1.0 - EconPenalty(c) * 0.6);
            double k = p.population / 100000.0;
            grainProd += k * 0.8 * kGrainTerrain[(int)p.terrain] * (1.0 + c.mods.prod[Grain]) * scale;
            if (p.resource == Grain) grainProd += p.resAmount * 0.6 * scale;
            if (p.resource == Wine) wineProd += p.resAmount * scale;
            grainUse += k * 0.72;
            wineUse += k * 0.04;
            b.tax += ProvinceTax(p, c);
        }
        // armies eat and burn powder
        for (auto& a : armies) {
            if (!a.alive || a.owner != c.id) continue;
            double use = 0;
            for (auto& r : a.regiments) use += unitTypes[r.type].supply * 0.5;
            double gen = a.general >= 0 ? generals[a.general].SupplyBonus() : 0;
            use *= std::max(0.3, 1.0 + c.mods.supplyUse - gen) * ArmySizeSupplyMult(a);
            grainUse += use;
            bool war = AtWarAny(c.id);
            if (war) c.stock[Gunpowder] = std::max(0.0, c.stock[Gunpowder] - a.Size() * 0.3);
            // wear and tear of muskets, coats, guns and horses
            for (auto& r : a.regiments)
                for (int g = kEquipFirst; g < GoodCount; ++g)
                    if (g != Gunpowder) c.stock[g] = std::max(0.0, c.stock[g] - unitTypes[r.type].goods[g] * (war ? 0.035 : 0.012));
        }
        c.stock[Grain] += grainProd - grainUse;
        c.stock[Wine] += wineProd - wineUse;
        goods[Grain].worldSupply += grainProd; goods[Grain].worldDemand += grainUse;
        goods[Wine].worldSupply += wineProd; goods[Wine].worldDemand += wineUse;
        c.lastProduction[Grain] = grainProd; c.lastConsumption[Grain] = grainUse;
        c.lastProduction[Wine] = wineProd; c.lastConsumption[Wine] = wineUse;

        c.famine = false;
        for (int g : {Grain, Wine}) {
            double target = kStockTarget[g] * (c.rank == 0 ? 2.0 : 1.0);
            if (c.stock[g] < 0) {
                double buy = -c.stock[g];
                double cost = buy * goods[g].price * (2.0 - c.tradeEfficiency);
                if (c.treasury > cost) {
                    c.treasury -= cost; b.imports += cost;
                    goods[g].worldDemand += buy;
                } else if (g == Grain) {
                    c.famine = true;
                }
                c.stock[g] = 0;
            } else if (c.stock[g] > target) {
                double sell = (c.stock[g] - target) * 0.35;
                c.stock[g] -= sell;
                b.trade += sell * goods[g].price * c.tradeEfficiency;
            }
        }
        c.industryCapacity = c.factories;
        c.industryUsed = c.factories;

        // --- expenses
        b.armyUpkeep = ArmyUpkeep(c);
        b.education = c.population / 1e6 * 4.0 * c.eduSpending;
        b.administration = provCount * 0.12 + c.population / 1e6 * 0.8 + c.factories * 0.15;
        // imports, exports, reparations and received tribute were already booked directly on the treasury
        c.treasury += b.tax - b.armyUpkeep - b.education - b.administration;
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
        double target = 55 + kLaws[c.conscriptionLaw].stability + (0.5 - c.taxRate) * 60 + c.mods.stability - c.warExhaustion * 0.4 + std::min(20.0, c.prestige * 0.08);
        if (c.famine) target -= 15;
        if (c.treasury < 0) target -= 10;
        c.stability += std::clamp(target - c.stability, -0.8, 0.8);
        c.stability = std::clamp(c.stability, 0.0, 100.0);
        // manpower: the pool fills by a share of the gap to its ceiling each month
        if (c.manpower < c.maxManpower) c.manpower += (c.maxManpower - c.manpower) * 0.12;
        c.manpower = std::clamp(c.manpower, 0.0, c.maxManpower);
        // a new generation slowly comes of age and replaces the fallen
        c.manpowerLost *= 0.99;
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
    return co.prestige + co.factories * 4.0 + MilitaryStrength(c) * 0.15 + co.population / 1e6 * 3.0;
}

}  // namespace fh
