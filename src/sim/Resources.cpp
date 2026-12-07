// HOI4-style systems: conscription laws, strategic resources, manufactories, army size and seasons.
#include <algorithm>
#include <cmath>

#include "world/World.h"

namespace fh {

const ConscriptionLaw kLaws[kLawCount] = {
    {"Volunteer Army", "Only volunteers and long-service professionals fill the ranks.", 0.005, 0.00, 5, false},
    {"Limited Conscription", "A lottery draws a small share of young men each year.", 0.010, 0.03, 0, false},
    {"Extensive Conscription", "Most unmarried young men are liable for service.", 0.018, 0.08, -5, false},
    {"Levee en Masse", "The whole nation is requisitioned for the defence of the fatherland.", 0.030, 0.15, -12, true},
    {"Total Mobilisation", "Every able-bodied man may be called to the colours. The fields lie fallow.", 0.045, 0.25, -22, true},
};

// ---------------------------------------------------------------------------
// manpower
void World::RecordLosses(CountryId c, double men) {
    if (c < 0 || men <= 0) return;
    countries[c].manpowerLost += men;
}

bool World::CanChangeLaw(const Country& c, int law, std::string* why) const {
    auto fail = [&](const char* m) { if (why) *why = m; return false; };
    if (law < 0 || law >= kLawCount || law == c.conscriptionLaw) return fail("Already in effect");
    if (kLaws[law].needsWar && !AtWarAny(c.id)) return fail("Only possible while at war");
    if (date.Serial() - c.lawChangedSerial < 90) return fail("The law was changed less than 90 days ago");
    if (law > c.conscriptionLaw && c.stability < 15 + law * 5) return fail("Stability too low for harsher conscription");
    return true;
}

bool World::SetConscriptionLaw(CountryId cid, int law, std::string* why) {
    Country& c = countries[cid];
    if (!CanChangeLaw(c, law, why)) return false;
    if (law > c.conscriptionLaw) c.stability -= 3.0 * (law - c.conscriptionLaw);
    c.conscriptionLaw = law;
    c.lawChangedSerial = date.Serial();
    if (cid == player && !observerMode) Log(MsgType::Info, std::string("New conscription law: ") + kLaws[law].name + ".");
    return true;
}

// ---------------------------------------------------------------------------
// army size: Napoleonic corps of 20-30,000 men could live off the land; huge single
// columns (Grande Armee 1812) starved and crawled.
int World::ArmyIdealSize(const Army& a) const {
    int ideal = 30000;
    if (a.general >= 0) {
        const General& g = generals[a.general];
        ideal += g.logistics * 1500 + (g.fieldMarshal ? 15000 : 0) + ((g.traits & TraitOrganizer) ? 5000 : 0);
    } else {
        ideal = 15000;
    }
    ideal += (int)(countries[a.owner].mods.commandLimit * 1000);
    return ideal;
}

float World::ArmySizeSpeedMult(const Army& a) const {
    float over = std::max(0, ArmyMen(a) - ArmyIdealSize(a)) / 1000.f;
    return std::max(0.45f, 1.f - 0.009f * over);
}

float World::ArmySizeSupplyMult(const Army& a) const {
    float over = std::max(0, ArmyMen(a) - ArmyIdealSize(a)) / 1000.f;
    return 1.f + 0.018f * over;
}

// ---------------------------------------------------------------------------
// seasons
Season World::SeasonAt(ProvinceId pid) const {
    Season s;
    const Province& p = provinces[pid];
    static const float winterness[13] = {0, 1.0f, 0.9f, 0.45f, 0.1f, 0, 0, 0, 0, 0, 0.1f, 0.4f, 0.75f};
    float lat = ProvinceLat(p), lon = ProvinceLon(p);
    float cold = std::clamp((lat - 43.f) / 14.f, 0.f, 1.f) * 0.65f + std::clamp((lon - 12.f) / 25.f, 0.f, 1.f) * 0.55f;
    if (p.terrain == Terrain::Mountains) cold += 0.45f;
    else if (p.terrain == Terrain::Hills) cold += 0.12f;
    if (lat < 38.f) cold *= 0.4f;
    if (p.coastal) cold *= 0.8f;
    s.snow = std::clamp(winterness[date.month] * cold * 1.25f - 0.15f, 0.f, 1.f);
    // rasputitsa: spring thaw and autumn rains turn the eastern plains into mud
    float cont = std::clamp((lon - 18.f) / 15.f, 0.f, 1.f) * std::clamp((lat - 44.f) / 6.f, 0.f, 1.f);
    if (date.month == 3 || date.month == 4) s.mud = cont * (date.month == 4 ? 0.8f : 0.5f);
    if (date.month == 10 || date.month == 11) s.mud = cont * (date.month == 10 ? 0.6f : 0.4f);
    if (p.terrain == Terrain::Marsh) s.mud = std::min(1.f, s.mud + 0.25f * (s.mud > 0));
    s.mud = std::max(0.f, s.mud - s.snow);
    return s;
}

const char* World::SeasonName() const {
    switch (date.month) {
        case 12: case 1: case 2: return "Winter";
        case 3: case 4: case 5: return "Spring";
        case 6: case 7: case 8: return "Summer";
        default: return "Autumn";
    }
}

// ---------------------------------------------------------------------------
// manufactories and strategic resources
bool World::BuildFactory(CountryId cid, std::string* why) {
    Country& c = countries[cid];
    double cost = FactoryCost(c);
    if (c.factoriesBuilding >= 3) { if (why) *why = "At most three manufactories can be built at once"; return false; }
    if (c.treasury < cost) { if (why) *why = "Not enough gold"; return false; }
    c.treasury -= cost;
    c.factoriesBuilding++;
    return true;
}

void World::AutoAssignLines(Country& c) {
    // target stockpiles proportional to the size of the army
    int regs = 0, cav = 0, art = 0;
    for (auto& a : armies)
        if (a.alive && a.owner == c.id)
            for (auto& r : a.regiments) {
                ++regs;
                if (unitTypes[r.type].category == UnitCategory::Cavalry) ++cav;
                if (unitTypes[r.type].category == UnitCategory::Artillery) ++art;
            }
    double war = AtWarAny(c.id) ? 1.6 : 1.0;
    double want[kEquipCount];
    want[Muskets - kEquipFirst] = std::max(0.0, (regs * 1.5 + 60) * war - c.stock[Muskets]) + 30;
    want[Cannons - kEquipFirst] = (std::max(0.0, (art * 2.0 + 15) * war - c.stock[Cannons]) + 5) * 6.0;
    want[Uniforms - kEquipFirst] = std::max(0.0, (regs * 1.5 + 60) * war - c.stock[Uniforms]) + 30;
    want[Gunpowder - kEquipFirst] = std::max(0.0, (regs * 0.6 + 40) * war - c.stock[Gunpowder]) + regs * 0.3 * (war > 1 ? 1 : 0.2) + 10;
    want[Remounts - kEquipFirst] = std::max(0.0, (cav * 2.0 + 40) * war - c.stock[Remounts]) + 15;
    double total = 0;
    for (double w : want) total += w;
    int left = c.factories;
    for (int i = 0; i < kEquipCount; ++i) {
        c.factoryLines[i] = (int)std::floor(c.factories * want[i] / std::max(1.0, total));
        left -= c.factoryLines[i];
    }
    // distribute the remainder to the largest wishes
    while (left > 0) {
        int best = 0;
        double bw = -1;
        for (int i = 0; i < kEquipCount; ++i) {
            double w = want[i] / (c.factoryLines[i] + 1);
            if (w > bw) { bw = w; best = i; }
        }
        c.factoryLines[best]++;
        --left;
    }
}

bool World::CanTrade(CountryId a, CountryId b) const {
    if (a == b || !countries[a].alive || !countries[b].alive) return false;
    if (AtWar(a, b)) return false;
    if (Rel(a, b).embargo || Rel(b, a).embargo) return false;
    return true;
}

// Monthly: strategic resource production, imports/exports, manufactories and equipment output.
void World::UpdateResources() {
    const int N = (int)countries.size();
    // 1. production of every strategic resource (occupied provinces produce for the occupier)
    for (auto& c : countries) {
        for (int g = 0; g < GoodCount; ++g) { c.resProduced[g] = c.resNeeded[g] = c.resImported[g] = c.resExported[g] = 0; }
    }
    for (auto& p : provinces) {
        if (p.sea || p.controller < 0 || !IsStrategic(p.resource)) continue;
        Country& c = countries[p.controller];
        double amt = p.resAmount * (1.0 - p.devastation) * (1.0 + c.mods.prod[p.resource] + c.mods.production) * (1.0 - EconPenalty(c));
        if (p.controller != p.owner) amt *= 0.6;
        c.resProduced[p.resource] += amt;
    }
    // 2. construction and line assignment, then needs
    for (auto& c : countries) {
        if (!c.alive) continue;
        if (c.factoriesBuilding > 0) {
            c.factoryProgress += 30.f * (1.f + (float)c.mods.industry);
            if (c.factoryProgress >= 180.f) {
                c.factoryProgress -= 180.f;
                c.factoriesBuilding--;
                c.factories++;
                if (c.id == player && !observerMode) Log(MsgType::Info, "A new manufactory has been completed.");
            }
        }
        int assigned = 0;
        for (int i = 0; i < kEquipCount; ++i) assigned += c.factoryLines[i];
        if (c.autoLines || c.id != player || observerMode || assigned > c.factories) AutoAssignLines(c);
        for (int i = 0; i < kEquipCount; ++i)
            for (int g = 0; g < GoodCount; ++g)
                if (goods[kEquipFirst + i].inputs[g] > 0) c.resNeeded[g] += goods[kEquipFirst + i].inputs[g] * c.factoryLines[i];
    }
    // 3. trade: deficits are covered from other countries' surpluses (HOI4 style resource trade)
    std::vector<int> order;
    for (int i = 0; i < N; ++i) if (countries[i].alive) order.push_back(i);
    std::shuffle(order.begin(), order.end(), rng);
    for (int g = 0; g < GoodCount; ++g) {
        if (!IsStrategic(g)) continue;
        std::vector<double> surplus(N, 0);
        for (int i : order) surplus[i] = std::max(0.0, countries[i].resProduced[g] - countries[i].resNeeded[g]);
        for (int i : order) {
            Country& imp = countries[i];
            if (!imp.autoImport && i == player && !observerMode) continue;
            double deficit = imp.resNeeded[g] - imp.resProduced[g] - imp.resImported[g];
            if (deficit <= 0.01) continue;
            // exporters: trade partners first, then the largest surplus
            std::vector<int> ex;
            for (int j : order) if (surplus[j] > 0.01 && CanTrade(i, j)) ex.push_back(j);
            std::sort(ex.begin(), ex.end(), [&](int a, int b) {
                bool ta = Rel(i, a).trade, tb = Rel(i, b).trade;
                if (ta != tb) return ta;
                return surplus[a] > surplus[b];
            });
            double budget = std::max(0.0, imp.treasury * 0.05 + (imp.budget.tax + imp.budget.trade) * 0.25 - imp.accImports);
            for (int j : ex) {
                if (deficit <= 0.01) break;
                double price = goods[g].basePrice * (Rel(i, j).trade ? 0.85 : 1.0) * (2.0 - imp.tradeEfficiency);
                double qty = std::min(deficit, surplus[j]);
                qty = std::min(qty, budget / price);
                if (qty <= 0.01) break;
                double cost = qty * price;
                imp.treasury -= cost;
                imp.accImports += cost;
                budget -= cost;
                countries[j].treasury += cost * 0.9;
                countries[j].accExports += cost * 0.9;
                imp.resImported[g] += qty;
                countries[j].resExported[g] += qty;
                surplus[j] -= qty;
                deficit -= qty;
            }
        }
        // unsold surplus is sold abroad at a low price (overseas markets)
        for (int i : order) {
            Country& c = countries[i];
            if (surplus[i] <= 0.01) continue;
            double sell = surplus[i] * 0.4;
            double income = sell * goods[g].basePrice * 0.35 * c.tradeEfficiency;
            c.treasury += income;
            c.accExports += income;
        }
    }
    // 4. manufactories turn resources into equipment
    for (auto& c : countries) {
        if (!c.alive) continue;
        double avail[GoodCount];
        for (int g = 0; g < GoodCount; ++g) avail[g] = c.resProduced[g] + c.resImported[g] - c.resExported[g];
        double fill[GoodCount];
        for (int g = 0; g < GoodCount; ++g) fill[g] = c.resNeeded[g] > 0 ? std::clamp(avail[g] / c.resNeeded[g], 0.0, 1.0) : 1.0;
        double ind = (1.0 + c.mods.industry) * (0.75 + c.literacy * 0.5) * (1.0 - EconPenalty(c) * 0.5);
        for (int i = 0; i < kEquipCount; ++i) {
            const GoodInfo& gi = goods[kEquipFirst + i];
            double eff = 1.0;
            for (int g = 0; g < GoodCount; ++g)
                if (gi.inputs[g] > 0) eff = std::min(eff, fill[g]);
            eff = 0.1 + 0.9 * eff;  // artisans scrape along even without proper supplies
            c.lineEfficiency[i] = eff;
            double out = gi.output * c.factoryLines[i] * eff * ind;
            c.stock[kEquipFirst + i] += out;
            c.lastProduction[kEquipFirst + i] = out;
        }
        for (int g = 0; g < GoodCount; ++g)
            if (IsStrategic(g)) { c.lastProduction[g] = c.resProduced[g]; c.lastConsumption[g] = c.resNeeded[g]; }
    }
}

}  // namespace fh
