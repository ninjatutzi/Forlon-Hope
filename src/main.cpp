// Forlon Hope - a Napoleonic grand strategy game.
#include <cstdio>
#include <algorithm>
#include <cstring>
#include <string>

#include "game/Game.h"
#include "world/World.h"

#ifndef FH_DATA_DIR
#define FH_DATA_DIR "."
#endif

static std::string FindDataDir(const char* argv0) {
    // prefer the working directory, then the source tree the binary was built from
    FILE* f = std::fopen("data/countries.json", "rb");
    if (f) { std::fclose(f); return "."; }
    std::string exe = argv0;
    auto slash = exe.find_last_of("/\\");
    if (slash != std::string::npos) {
        std::string dir = exe.substr(0, slash);
        for (const char* up : {"/..", "/../..", ""}) {
            std::string d = dir + up;
            FILE* g = std::fopen((d + "/data/countries.json").c_str(), "rb");
            if (g) { std::fclose(g); return d; }
        }
    }
    return FH_DATA_DIR;
}

static int RunHeadless(const std::string& dataDir, const std::string& scenario, int days, unsigned seed) {
    fh::World w;
    std::string err;
    if (!w.Load(dataDir, scenario, err)) { std::fprintf(stderr, "load failed: %s\n", err.c_str()); return 1; }
    w.rng.seed(seed);
    w.observerMode = true;
    std::printf("Loaded %zu provinces, %zu countries, %zu armies. Start %s\n", w.provinces.size(), w.countries.size(),
                w.armies.size(), w.date.ToString().c_str());
    size_t msgShown = 0;
    for (int d = 0; d < days; ++d) {
        w.AdvanceDay();
        w.popups.clear();
        for (; msgShown < w.messages.size(); ++msgShown) {
            auto& m = w.messages[msgShown];
            if (m.type == fh::MsgType::War || m.type == fh::MsgType::Diplomacy || m.type == fh::MsgType::Event)
                std::printf("[%s] %s\n", m.date.Short().c_str(), m.text.c_str());
        }
        if (msgShown > w.messages.size()) msgShown = w.messages.size();
        if (w.date.day == 1 && w.date.month == 1) {
            std::printf("==== %d ====\n", w.date.year);
            for (auto& c : w.countries) {
                if (!c.alive || c.rank > 1) continue;
                int regs = 0, men = 0;
                for (auto& a : w.armies) if (a.alive && a.owner == c.id) { regs += a.Size(); men += w.ArmyMen(a); }
                std::printf("  %-4s prov %3d pop %5.1fM tre %7.0f inc %6.1f exp %6.1f regs %4d men %7d mp %7.0f lit %.2f stab %3.0f tech %d WE %.0f\n",
                            c.tag.c_str(), w.CountryProvinceCount(c.id), c.population / 1e6, c.treasury, c.budget.Income(),
                            c.budget.Expenses(), regs, men, c.manpower, c.literacy, c.stability,
                            (int)std::count(c.techs.begin(), c.techs.end(), true), c.warExhaustion);
                auto& b = c.budget;
                std::printf("       tax %.0f trade %.0f trib %.0f rep %.0f | army %.0f edu %.0f adm %.0f imp %.0f paid %.0f | eff %.2f ind %.0f\n",
                            b.tax, b.trade, b.tribute, b.reparations, b.armyUpkeep, b.education, b.administration, b.imports, b.paidTribute,
                            c.tradeEfficiency, c.industryCapacity);
                std::printf("       law %d att %.0f bat %.0f mp %.0f/%.0f lost %.0f service %.0f | fac %d lines %d/%d/%d/%d/%d | musk %.0f unif %.0f cann %.0f rem %.0f powder %.0f grain %.0f\n",
                            c.conscriptionLaw, c.lossesAttrition, c.lossesBattle, c.manpower, c.maxManpower, c.manpowerLost, c.menInService, c.factories, c.factoryLines[0], c.factoryLines[1],
                            c.factoryLines[2], c.factoryLines[3], c.factoryLines[4], c.stock[fh::Muskets], c.stock[fh::Uniforms], c.stock[fh::Cannons],
                            c.stock[fh::Remounts], c.stock[fh::Gunpowder], c.stock[fh::Grain]);
            }
        }
    }
    int battles = 0;
    for (auto& b : w.battles) if (!b.active) ++battles;
    std::printf("Finished %s, %d battles fought, %d reinforcements joined battles in progress\n", w.date.ToString().c_str(), battles, w.reinforcementsJoined);
    return 0;
}

int main(int argc, char** argv) {
    std::string dataDir = FindDataDir(argv[0]);
    fh::GameOptions opt;
    int simDays = -1;
    unsigned seed = 1805u;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--simulate") && i + 1 < argc) {
            simDays = std::atoi(argv[++i]);
            if (i + 1 < argc && argv[i + 1][0] != '-') seed = (unsigned)std::atoi(argv[++i]);
        } else if (!std::strcmp(argv[i], "--scenario") && i + 1 < argc) opt.scenario = argv[++i];
        else if (!std::strcmp(argv[i], "--data") && i + 1 < argc) dataDir = argv[++i];
        else if (!std::strcmp(argv[i], "--screenshot") && i + 1 < argc) opt.screenshotPath = argv[++i];
        else if (!std::strcmp(argv[i], "--country") && i + 1 < argc) opt.autoCountry = argv[++i];
        else if (!std::strcmp(argv[i], "--frames") && i + 1 < argc) opt.exitAfterFrames = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--days") && i + 1 < argc) opt.skipDays = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--zoom") && i + 3 < argc) {
            opt.camX = (float)std::atof(argv[++i]);
            opt.camY = (float)std::atof(argv[++i]);
            opt.camZoom = (float)std::atof(argv[++i]);
        } else if (!std::strcmp(argv[i], "--open") && i + 1 < argc) opt.openPanel = argv[++i];
        else if (!std::strcmp(argv[i], "--width") && i + 1 < argc) opt.width = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--height") && i + 1 < argc) opt.height = std::atoi(argv[++i]);
    }
    if (simDays >= 0) return RunHeadless(dataDir, opt.scenario.empty() ? "1805" : opt.scenario, simDays, seed);
    fh::Game game(dataDir, opt);
    return game.Run();
}
