// Loading of all data files and the province map.
#include <algorithm>
#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>
#include <queue>
#include <set>

#include "raylib.h"
#include "world/World.h"

using json = nlohmann::json;

namespace fh {

static Color3 ReadColor(const json& j) {
    Color3 c;
    if (j.is_array() && j.size() >= 3) { c.r = j[0]; c.g = j[1]; c.b = j[2]; }
    return c;
}

static bool ReadJson(const std::string& path, json& out, std::string& error) {
    std::ifstream f(path);
    if (!f) { error = "cannot open " + path; return false; }
    try {
        out = json::parse(f, nullptr, true, true);
    } catch (const std::exception& e) {
        error = path + ": " + e.what();
        return false;
    }
    return true;
}

static Terrain TerrainFromString(const std::string& s) {
    if (s == "forest") return Terrain::Forest;
    if (s == "hills") return Terrain::Hills;
    if (s == "mountains") return Terrain::Mountains;
    if (s == "marsh") return Terrain::Marsh;
    if (s == "steppe") return Terrain::Steppe;
    return Terrain::Plains;
}

static int GoodFromString(const std::string& s) {
    static const char* ids[GoodCount] = {"grain", "timber", "iron", "coal", "horses", "wool",
                                         "wine", "saltpeter", "muskets", "cannons", "uniforms", "gunpowder", "remounts"};
    for (int i = 0; i < GoodCount; ++i)
        if (s == ids[i]) return i;
    return -1;
}

void Modifiers::Add(const std::string& k, double v) {
    if (k == "research") research += v;
    else if (k == "tax") tax += v;
    else if (k == "production") production += v;
    else if (k == "industry") industry += v;
    else if (k == "trade") trade += v;
    else if (k == "manpower") manpower += v;
    else if (k == "literacy_growth") literacyGrowth += v;
    else if (k == "mortality") mortality += v;
    else if (k == "birth_rate") birthRate += v;
    else if (k == "stability") stability += v;
    else if (k == "army_speed") armySpeed += v;
    else if (k == "org") org += v;
    else if (k == "morale") morale += v;
    else if (k == "skirmish") skirmish += v;
    else if (k == "defense") defense += v;
    else if (k == "supply_use") supplyUse += v;
    else if (k == "anti_cav") antiCav += v;
    else if (k == "command_limit") commandLimit += v;
    else if (k == "general_xp") generalXp += v;
    else if (k == "diplomats") diplomats += v;
    else if (k == "opinion_gain") opinionGain += v;
    else if (k == "supply_limit") supplyLimit += v;
    else if (k == "morale_damage") moraleDamage += v;
    else if (k == "fire_infantry") fire[0] += v;
    else if (k == "fire_cavalry") fire[1] += v;
    else if (k == "fire_artillery") fire[2] += v;
    else if (k == "shock_infantry") shock[0] += v;
    else if (k == "shock_cavalry") shock[1] += v;
    else if (k == "shock_artillery") shock[2] += v;
    else if (k.rfind("prod_", 0) == 0) {
        int g = GoodFromString(k.substr(5));
        if (g >= 0) prod[g] += v;
    }
}

uint32_t TraitFromString(const std::string& s) {
    if (s == "brilliant") return TraitBrilliant;
    if (s == "inspiring") return TraitInspiring;
    if (s == "organizer") return TraitOrganizer;
    if (s == "aggressive") return TraitAggressive;
    if (s == "cautious") return TraitCautious;
    if (s == "cavalry_expert") return TraitCavalryExpert;
    if (s == "artillerist") return TraitArtillerist;
    if (s == "skirmish_master") return TraitSkirmishMaster;
    if (s == "siege_expert") return TraitSiegeExpert;
    return 0;
}
const char* TraitName(uint32_t t) {
    switch (t) {
        case TraitBrilliant: return "Brilliant Strategist";
        case TraitInspiring: return "Inspiring Leader";
        case TraitOrganizer: return "Organizer";
        case TraitAggressive: return "Aggressive";
        case TraitCautious: return "Cautious";
        case TraitCavalryExpert: return "Cavalry Expert";
        case TraitArtillerist: return "Artillerist";
        case TraitSkirmishMaster: return "Skirmish Master";
        case TraitSiegeExpert: return "Siege Expert";
    }
    return "?";
}
const char* TraitDesc(uint32_t t) {
    switch (t) {
        case TraitBrilliant: return "+1 attack skill, +1 defence skill, +5% morale";
        case TraitInspiring: return "+8% morale";
        case TraitOrganizer: return "+10% organisation, faster recovery";
        case TraitAggressive: return "+1 attack skill";
        case TraitCautious: return "+1 defence skill";
        case TraitCavalryExpert: return "+20% cavalry shock";
        case TraitArtillerist: return "+20% artillery fire";
        case TraitSkirmishMaster: return "+25% skirmish";
        case TraitSiegeExpert: return "+50% siege speed";
    }
    return "";
}
const char* WarGoalName(WarGoal g) {
    switch (g) {
        case WarGoal::Conquest: return "Conquest";
        case WarGoal::Puppet: return "Make Puppet";
        case WarGoal::Humiliate: return "Humiliate";
        case WarGoal::Embargo: return "Enforce Embargo";
        case WarGoal::Liberate: return "Liberation";
    }
    return "?";
}

bool Province::HasCore(CountryId c) const { return std::find(cores.begin(), cores.end(), c) != cores.end(); }
bool War::OnSide(CountryId c, int side) const {
    auto& v = side == 0 ? attackers : defenders;
    return std::find(v.begin(), v.end(), c) != v.end();
}
int War::SideOf(CountryId c) const { return OnSide(c, 0) ? 0 : (OnSide(c, 1) ? 1 : -1); }

int World::CountryByTag(const std::string& tag) const {
    for (auto& c : countries) if (c.tag == tag) return c.id;
    return kNone;
}
int World::ProvinceByName(const std::string& name) const {
    for (auto& p : provinces) if (p.name == name) return p.id;
    return kNone;
}
int World::CultureById(const std::string& id) const {
    for (size_t i = 0; i < cultures.size(); ++i) if (cultures[i].id == id) return (int)i;
    return 0;
}
int World::UnitTypeById(const std::string& id) const {
    for (size_t i = 0; i < unitTypes.size(); ++i) if (unitTypes[i].id == id) return (int)i;
    return kNone;
}
int World::TechById(const std::string& id) const {
    for (size_t i = 0; i < techs.size(); ++i) if (techs[i].id == id) return (int)i;
    return kNone;
}
void World::Log(MsgType t, const std::string& text, ProvinceId focus) {
    messages.push_back({date, t, text, focus});
    if (messages.size() > 400) messages.erase(messages.begin(), messages.begin() + 100);
}

// ---------------------------------------------------------------------------
std::vector<ScenarioInfo> World::ListScenarios(const std::string& dir) {
    std::vector<ScenarioInfo> out;
    for (const char* id : {"1800", "1805"}) {
        json j;
        std::string err;
        if (!ReadJson(dir + "/data/scenarios/" + id + ".json", j, err)) continue;
        ScenarioInfo si;
        si.id = id;
        si.name = j.value("name", id);
        si.description = j.value("description", "");
        si.start = Date{j["start_date"][0], j["start_date"][1], j["start_date"][2]};
        out.push_back(si);
    }
    return out;
}

bool World::Load(const std::string& dir, const std::string& scenarioId, std::string& error) {
    dataDir = dir;
    scenarioIdLoaded = scenarioId;
    json jProv, jCult, jUnits, jTech, jCountries, jScen, jRules, jEvents;
    if (!ReadJson(dir + "/data/provinces.json", jProv, error)) return false;
    if (!ReadJson(dir + "/data/cultures.json", jCult, error)) return false;
    if (!ReadJson(dir + "/data/units.json", jUnits, error)) return false;
    if (!ReadJson(dir + "/data/techs.json", jTech, error)) return false;
    if (!ReadJson(dir + "/data/countries.json", jCountries, error)) return false;
    if (!ReadJson(dir + "/data/scenarios/" + scenarioId + ".json", jScen, error)) return false;
    if (!ReadJson(dir + "/data/rules.json", jRules, error)) return false;
    if (!ReadJson(dir + "/data/events.json", jEvents, error)) return false;
    // scenario overrides of country definitions are merged into the base definitions
    if (jScen.contains("countries"))
        for (auto& c : jCountries["countries"]) {
            std::string tag = c["tag"];
            if (!jScen["countries"].contains(tag)) continue;
            for (auto& [k, v] : jScen["countries"][tag].items()) {
                if (v.is_null()) c.erase(k);
                else c[k] = v;
            }
        }

    try {
        // --- scenario basics: terrain & goods
        scenarioName = jScen.value("name", "");
        scenarioDesc = jScen.value("description", "");
        auto sd = jScen["start_date"];
        date = Date{sd[0], sd[1], sd[2]};
        terrains.resize((int)Terrain::Count);
        for (auto& t : jRules["terrain"]) {
            TerrainInfo ti;
            ti.id = t["id"]; ti.name = t["name"]; ti.color = ReadColor(t["color"]);
            ti.move = t["move"]; ti.width = t["width"]; ti.defense = t["defense"];
            ti.supply = t["supply"]; ti.attrition = t["attrition"];
            terrains[(int)TerrainFromString(ti.id)] = ti;
        }
        for (auto& g : jRules["goods"]) {
            int id = GoodFromString(g["id"]);
            if (id < 0) continue;
            GoodInfo& gi = goods[id];
            gi.id = g["id"]; gi.name = g["name"]; gi.basePrice = gi.price = g["price"]; gi.raw = g["raw"];
            gi.output = g.value("output", 0.0);
            if (g.contains("inputs"))
                for (auto& [k, v] : g["inputs"].items()) {
                    int in = GoodFromString(k);
                    if (in >= 0) gi.inputs[in] = v;
                }
        }

        // --- cultures & religions
        for (auto& r : jCult["religions"]) religions.push_back({r["id"], r["name"], ReadColor(r["color"])});
        for (auto& c : jCult["cultures"]) cultures.push_back({c["id"], c["name"], c["group"], ReadColor(c["color"])});
        for (auto& [k, v] : jCult["name_pools"].items()) {
            namePoolFirst[k] = v["first"].get<std::vector<std::string>>();
            namePoolLast[k] = v["last"].get<std::vector<std::string>>();
        }
        auto religionIdx = [&](const std::string& s) {
            for (size_t i = 0; i < religions.size(); ++i) if (religions[i].id == s) return (int)i;
            return 0;
        };

        // --- units
        for (auto& u : jUnits["units"]) {
            UnitType t;
            t.id = u["id"]; t.name = u["name"];
            std::string cat = u["category"];
            t.category = cat == "cavalry" ? UnitCategory::Cavalry : (cat == "artillery" ? UnitCategory::Artillery : UnitCategory::Infantry);
            t.men = u["men"]; t.cost = u["cost"]; t.upkeep = u["upkeep"]; t.days = u["days"];
            for (auto& [k, v] : u["goods"].items()) {
                int g = GoodFromString(k);
                if (g >= 0) t.goods[g] = v;
            }
            t.fire = u["fire"]; t.shock = u["shock"]; t.defense = u["defense"]; t.morale = u["morale"];
            t.discipline = u["discipline"]; t.skirmish = u["skirmish"]; t.pursuit = u["pursuit"];
            t.antiCav = u["anti_cav"]; t.speed = u["speed"]; t.supply = u["supply"]; t.siege = u["siege"];
            for (auto& [k, v] : u["terrain"].items()) t.terrainMod[(int)TerrainFromString(k)] = v;
            t.tech = u.value("tech", "");
            if (u.contains("cultures")) t.cultures = u["cultures"].get<std::vector<std::string>>();
            if (u.contains("countries")) t.countries = u["countries"].get<std::vector<std::string>>();
            t.maxPerCountry = u.value("max_per_country", 0);
            t.greatPowerOnly = u.value("great_power", false);
            unitTypes.push_back(t);
        }

        // --- techs
        for (auto& t : jTech["techs"]) {
            Tech tech;
            tech.id = t["id"]; tech.name = t["name"]; tech.category = t["cat"]; tech.cost = t["cost"];
            tech.desc = t.value("desc", "");
            for (auto& [k, v] : t["effects"].items()) {
                if (k == "unlock") tech.unlock = v.get<std::string>();
                else tech.effects.push_back({k, v.get<double>()});
            }
            techs.push_back(tech);
        }
        for (size_t i = 0; i < techs.size(); ++i)
            for (auto& r : jTech["techs"][i]["requires"]) {
                int id = TechById(r);
                if (id >= 0) techs[i].prereqs.push_back(id);
            }

        // --- map image
        map.width = jProv["width"]; map.height = jProv["height"];
        map.landCount = jProv["land_count"]; map.seaCount = jProv["sea_count"];
        map.pxPerLon = jProv["px_per_lon"]; map.pxPerLat = jProv["px_per_lat"];
        map.lon0 = jProv["lon0"]; map.lat0 = jProv["lat0"];
        Image img = LoadImage((dir + "/assets/map/provinces.png").c_str());
        if (!img.data) { error = "cannot load assets/map/provinces.png"; return false; }
        ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        if (img.width != map.width || img.height != map.height) { error = "province map size mismatch"; UnloadImage(img); return false; }
        map.ids.resize((size_t)map.width * map.height);
        map.kind.resize(map.ids.size());
        const uint8_t* px = (const uint8_t*)img.data;
        for (size_t i = 0; i < map.ids.size(); ++i) {
            map.ids[i] = (uint16_t)(px[i * 4] | (px[i * 4 + 1] << 8));
            map.kind[i] = px[i * 4 + 2];
        }
        UnloadImage(img);

        // --- provinces
        for (auto& p : jProv["provinces"]) {
            Province pr;
            pr.id = p["id"]; pr.name = p["name"]; pr.sea = p["sea"];
            pr.cityX = p["x"]; pr.cityY = p["y"];
            if (!pr.sea) {
                pr.terrain = TerrainFromString(p["terrain"]);
                pr.culture = CultureById(p["culture"]);
                pr.religion = religionIdx(p["religion"]);
                pr.population = p["population"];
                int g = GoodFromString(p["resource"]);
                pr.resource = g >= 0 ? (Good)g : Grain;
            }
            provinces.push_back(pr);
        }

        // --- countries
        for (auto& c : jCountries["countries"]) {
            Country co;
            co.id = (int)countries.size();
            co.tag = c["tag"]; co.name = c["name"]; co.adj = c["adj"];
            co.color = ReadColor(c["color"]); co.uniform = ReadColor(c["uniform"]);
            co.flag.type = c["flag"]["type"];
            for (auto& fc : c["flag"]["colors"]) co.flag.colors.push_back(ReadColor(fc));
            co.culture = CultureById(c["culture"]);
            for (auto& a : c["accepted"]) co.accepted.push_back(CultureById(a));
            co.religion = religionIdx(c["religion"]);
            co.government = c["government"];
            std::string rank = c["rank"];
            co.rank = rank == "great" ? 0 : (rank == "major" ? 1 : 2);
            co.dormant = c.value("dormant", false);
            co.alive = !co.dormant;
            if (c.contains("core_cultures")) for (auto& cc : c["core_cultures"]) co.coreCultures.push_back(CultureById(cc));
            co.treasury = c.value("treasury", 50.0);
            co.literacy = c["literacy"]; co.birthRate = c["birth_rate"]; co.mortality = c["mortality"];
            co.stability = c["stability"]; co.prestige = c["prestige"]; co.aggression = c["aggression"];
            co.generalCount = c.value("general_count", 4);
            co.navy = c.value("navy", 0.0);
            co.techs.assign(techs.size(), false);
            if (c.contains("techs"))
                for (auto& t : c["techs"]) { int id = TechById(t); if (id >= 0) co.techs[id] = true; }
            countries.push_back(co);
        }
        relations.assign(countries.size() * countries.size(), Relation{});

        // owners, cores, capitals
        for (auto& p : jProv["provinces"]) {
            if (p["sea"]) continue;
            int id = p["id"];
            int owner = CountryByTag(p["owner"]);
            provinces[id].owner = provinces[id].controller = owner;
            if (owner >= 0) provinces[id].cores.push_back(owner);
        }
        // scenario specific ownership (the province database holds the 1805 borders)
        if (jScen.contains("owners"))
            for (auto& [name, tag] : jScen["owners"].items()) {
                int p = ProvinceByName(name), o = CountryByTag(tag);
                if (p < 0 || o < 0) continue;
                provinces[p].owner = provinces[p].controller = o;
                if (!provinces[p].HasCore(o)) provinces[p].cores.push_back(o);
            }
        if (jScen.contains("controllers"))
            for (auto& [name, tag] : jScen["controllers"].items()) {
                int p = ProvinceByName(name), o = CountryByTag(tag);
                if (p >= 0 && o >= 0) provinces[p].controller = o;
            }
        // a country exists in this scenario if it owns land; otherwise it is a dormant releasable
        for (auto& co : countries) {
            bool owns = false;
            for (auto& p : provinces) if (!p.sea && p.owner == co.id) { owns = true; break; }
            co.alive = owns;
            co.dormant = !owns;
        }
        for (auto& co : countries)
            for (int cc : co.coreCultures)
                for (auto& p : provinces)
                    if (!p.sea && p.culture == cc && !p.HasCore(co.id)) p.cores.push_back(co.id);
        for (size_t i = 0; i < countries.size(); ++i) {
            auto& c = jCountries["countries"][i];
            Country& co = countries[i];
            if (c.contains("capital")) co.capital = ProvinceByName(c["capital"]);
            if (co.capital == kNone) {
                for (auto& p : provinces) if (p.owner == co.id) { co.capital = p.id; break; }
            }
            if (c.contains("overlord")) {
                co.overlord = CountryByTag(c["overlord"]);
                co.puppetSinceSerial = date.Serial() - 365 * 3;
            }
        }
        for (auto& [name, lvl] : jRules["forts"].items()) {
            int p = ProvinceByName(name);
            if (p >= 0) provinces[p].fort = lvl;
        }

        // events
        for (auto& e : jEvents["events"]) {
            ScriptedEvent ev;
            ev.date = Date{e["date"][0], e["date"][1], e["date"][2]};
            if (ev.date < date) continue;  // happened before this scenario starts
            ev.id = e["id"]; ev.title = e["title"]; ev.text = e["text"];
            ev.json = e.dump();
            events.push_back(ev);
        }

        // --- generals
        for (size_t i = 0; i < countries.size(); ++i) {
            auto& c = jCountries["countries"][i];
            Country& co = countries[i];
            json gl = c.contains("generals") ? c["generals"] : json::array();
            if (c.contains("generals_remove"))
                for (auto& rm : c["generals_remove"])
                    for (size_t k = 0; k < gl.size(); ++k)
                        if (gl[k]["n"] == rm) { gl.erase(k); break; }
            if (c.contains("generals_add"))
            {
                size_t at = 0;
                for (auto& g : c["generals_add"]) gl.insert(gl.begin() + (at++), g);
            }
            {
                for (auto& g : gl) {
                    General ge;
                    ge.id = (int)generals.size();
                    ge.name = g["n"]; ge.country = co.id;
                    ge.attack = g["a"]; ge.defense = g["d"]; ge.maneuver = g["m"]; ge.logistics = g["l"];
                    for (auto& t : g["t"]) ge.traits |= TraitFromString(t);
                    ge.fieldMarshal = g.value("fm", false);
                    ge.xp = ge.fieldMarshal ? 120.f : (float)RandI(10, 60);
                    ge.portraitSeed = RandI(0, 1 << 20);
                    generals.push_back(ge);
                    co.generals.push_back(ge.id);
                }
            }
            if (!co.dormant)
                while ((int)co.generals.size() < co.generalCount) HireGeneral(co.id, true);
        }

        // --- starting armies
        for (size_t i = 0; i < countries.size(); ++i) {
            auto& c = jCountries["countries"][i];
            Country& co = countries[i];
            if (co.dormant || co.capital == kNone) continue;
            // explicitly placed armies first
            if (c.contains("armies"))
                for (auto& ja : c["armies"]) {
                    int loc = ProvinceByName(ja.value("at", ""));
                    if (loc < 0) loc = co.capital;
                    ArmyId id = CreateArmy(co.id, loc, ja.value("name", NextArmyName(co.id)));
                    for (auto& [k, v] : ja["units"].items()) {
                        int ut = UnitTypeById(k);
                        if (ut < 0) continue;
                        for (int n = 0; n < v.get<int>(); ++n) {
                            Regiment r;
                            r.type = ut;
                            r.strength = (float)unitTypes[ut].men;
                            r.experience = 0.15f + 0.2f * RandF();
                            armies[id].regiments.push_back(r);
                        }
                    }
                    std::string gname = ja.value("general", "");
                    for (int g : co.generals)
                        if (generals[g].name == gname && generals[g].army == kNone) { AssignGeneral(g, id); break; }
                }
            if (!c.contains("army")) continue;
            std::vector<int> regs;
            for (auto& [k, v] : c["army"].items()) {
                int ut = UnitTypeById(k);
                if (ut < 0) continue;
                for (int n = 0; n < v.get<int>(); ++n) regs.push_back(ut);
            }
            if (regs.empty()) continue;
            // owned provinces by population: capital first then most populous
            std::vector<int> owned;
            for (auto& p : provinces) if (p.owner == co.id) owned.push_back(p.id);
            std::sort(owned.begin(), owned.end(), [&](int a, int b) { return provinces[a].population > provinces[b].population; });
            owned.erase(std::remove(owned.begin(), owned.end(), co.capital), owned.end());
            owned.insert(owned.begin(), co.capital);
            int perArmy = co.rank == 0 ? 22 : 16;
            int armyCount = std::max(1, (int)std::ceil(regs.size() / (double)perArmy));
            // interleave unit types so armies are mixed
            std::vector<std::vector<int>> buckets(armyCount);
            for (size_t r = 0; r < regs.size(); ++r) buckets[r % armyCount].push_back(regs[r]);
            int genIdx = 0;
            for (int a = 0; a < armyCount; ++a) {
                ProvinceId loc = owned[(size_t)(a * 3) % owned.size()];
                ArmyId id = CreateArmy(co.id, loc, NextArmyName(co.id));
                for (int ut : buckets[a]) {
                    Regiment r;
                    r.type = ut;
                    r.strength = (float)unitTypes[ut].men;
                    r.experience = 0.1f + 0.2f * RandF();
                    armies[id].regiments.push_back(r);
                }
                // assign the best free generals to the first armies
                while (genIdx < (int)co.generals.size() && generals[co.generals[genIdx]].army != kNone) ++genIdx;
                if (genIdx < (int)co.generals.size()) AssignGeneral(co.generals[genIdx++], id);
            }
        }
        // --- starting diplomacy
        auto pairs = [&](const char* key, auto fn) {
            if (!jScen.contains(key)) return;
            for (auto& pr : jScen[key]) {
                int a = CountryByTag(pr[0]), b = CountryByTag(pr[1]);
                if (a >= 0 && b >= 0) fn(a, b);
            }
        };
        pairs("alliances", [&](int a, int b) { Rel(a, b).alliance = Rel(b, a).alliance = true; });
        pairs("rivalries", [&](int a, int b) { Rel(a, b).rival = Rel(b, a).rival = true; });
        pairs("trade_agreements", [&](int a, int b) { Rel(a, b).trade = Rel(b, a).trade = true; });
        pairs("guarantees", [&](int a, int b) { Rel(a, b).guarantee = true; });
        pairs("non_aggression", [&](int a, int b) { Rel(a, b).nap = Rel(b, a).nap = true; });
        for (auto& jw : jScen["wars"]) {
            War w;
            w.id = (int)wars.size();
            w.name = jw["name"];
            w.start = date;
            std::string goal = jw.value("goal", "conquest");
            w.goal = goal == "humiliate" ? WarGoal::Humiliate : goal == "puppet" ? WarGoal::Puppet : WarGoal::Conquest;
            w.goalTarget = CountryByTag(jw.value("target", ""));
            for (auto& t : jw["attackers"]) { int c = CountryByTag(t); if (c >= 0) w.attackers.push_back(c); }
            for (auto& t : jw["defenders"]) { int c = CountryByTag(t); if (c >= 0) w.defenders.push_back(c); }
            // subjects follow their overlords
            for (auto& co : countries) {
                if (co.overlord == kNone || !co.alive) continue;
                if (w.OnSide(co.overlord, 0) && !w.OnSide(co.id, 0)) w.attackers.push_back(co.id);
                if (w.OnSide(co.overlord, 1) && !w.OnSide(co.id, 1)) w.defenders.push_back(co.id);
            }
            wars.push_back(w);
        }
        RebuildWarMatrix();
    } catch (const std::exception& e) {
        error = std::string("data error: ") + e.what();
        return false;
    }

    // --- derive geometry: centroids, bounding boxes, adjacency, coasts
    const int W = map.width, H = map.height;
    std::vector<double> sx(provinces.size()), sy(provinces.size());
    for (auto& p : provinces) { p.minX = W; p.minY = H; p.maxX = 0; p.maxY = 0; p.pixels = 0; }
    std::vector<std::set<int>> adj(provinces.size());
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            int id = map.ids[(size_t)y * W + x];
            if (id >= (int)provinces.size()) continue;
            Province& p = provinces[id];
            ++p.pixels; sx[id] += x; sy[id] += y;
            p.minX = std::min(p.minX, x); p.maxX = std::max(p.maxX, x);
            p.minY = std::min(p.minY, y); p.maxY = std::max(p.maxY, y);
            if (x + 1 < W) {
                int n = map.ids[(size_t)y * W + x + 1];
                if (n != id && n < (int)provinces.size()) { adj[id].insert(n); adj[n].insert(id); }
            }
            if (y + 1 < H) {
                int n = map.ids[(size_t)(y + 1) * W + x];
                if (n != id && n < (int)provinces.size()) { adj[id].insert(n); adj[n].insert(id); }
            }
        }
    for (auto& p : provinces) {
        if (p.pixels > 0) { p.cx = (float)(sx[p.id] / p.pixels); p.cy = (float)(sy[p.id] / p.pixels); }
        else { p.cx = p.cityX; p.cy = p.cityY; }
        for (int n : adj[p.id]) {
            if (provinces[n].sea && !p.sea) p.coastal = true;
            p.neighbors.push_back(n);
        }
    }
    // straits: short sea crossings allowed for armies (connect land provinces across one sea zone)
    auto link = [&](const char* a, const char* b) {
        int pa = ProvinceByName(a), pb = ProvinceByName(b);
        if (pa < 0 || pb < 0) return;
        auto& na = provinces[pa].neighbors;
        if (std::find(na.begin(), na.end(), pb) == na.end()) { na.push_back(pb); provinces[pb].neighbors.push_back(pa); }
        straits.push_back({pa, pb});
    };
    link("Canterbury", "Lille"); link("Canterbury", "Amiens"); link("Copenhagen", "Malmo"); link("Odense", "Copenhagen");
    link("Odense", "Schleswig"); link("Odense", "Aarhus"); link("Messina", "Reggio"); link("Constantinople", "Bursa");
    link("Edirne", "Balikesir"); link("Ajaccio", "Sassari"); link("Tangier", "Cadiz"); link("Dublin", "Liverpool");
    link("Belfast", "Glasgow"); link("Helsinki", "Reval"); link("Turku", "Stockholm"); link("Simferopol", "Ekaterinodar");
    link("Palma", "Barcelona"); link("Visby", "Norrkoping"); link("Malta", "Agrigento"); link("Candia", "Tripolitsa");
    link("Cyprus", "Antalya"); link("Rhodes", "Aydin"); link("Kristiansand", "Aalborg"); link("Tunis", "Trapani");

    // initial derived state
    for (auto& c : countries) RecomputeModifiers(c);
    RecalcCountryTotals();
    // resource deposits
    for (auto& p : provinces) {
        if (p.sea) continue;
        float a = 1.5f + (float)(p.population / 250000.0);
        if (p.resource == Iron && p.terrain == Terrain::Mountains) a *= 1.4f;
        if (p.resource == Horses && p.terrain == Terrain::Steppe) a *= 1.5f;
        if (p.resource == Timber && p.terrain == Terrain::Forest) a *= 1.3f;
        p.resAmount = std::clamp(a, 1.0f, 7.0f);
    }
    for (auto& c : countries) {
        if (!c.alive) continue;
        c.factories = std::max(1, (int)std::lround(c.population / 1e6 * 1.1 * (0.5 + c.literacy)));
        c.conscriptionLaw = AtWarAny(c.id) ? 2 : 1;
    }
    RecalcCountryTotals();
    for (auto& c : countries) {
        c.manpower = c.maxManpower * 0.5;
        for (int g = 0; g < GoodCount; ++g) c.stock[g] = 0;
        c.stock[Grain] = 60.0 * (c.rank == 0 ? 2.0 : 1.0);
        // a starting arsenal: enough equipment for some regiments
        double k = c.rank == 0 ? 2.0 : (c.rank == 1 ? 1.2 : 0.6);
        c.stock[Muskets] = 200 * k; c.stock[Uniforms] = 200 * k; c.stock[Gunpowder] = 150 * k;
        c.stock[Cannons] = 40 * k; c.stock[Remounts] = 120 * k;
        AutoAssignLines(c);
    }
    UpdateMarket();
    return true;
}

}  // namespace fh
