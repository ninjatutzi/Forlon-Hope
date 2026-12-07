// Diplomacy: opinion, treaties, embargoes, wars, peace treaties and puppet states.
#include <algorithm>
#include <cmath>
#include <set>

#include "world/World.h"

namespace fh {

// ---------------------------------------------------------------------------
// basic queries
void World::RebuildWarMatrix() {
    size_t n = countries.size();
    warMatrix.assign(n * n, 0);
    for (auto& w : wars) {
        if (!w.active) continue;
        for (CountryId a : w.attackers)
            for (CountryId d : w.defenders) { warMatrix[a * n + d] = 1; warMatrix[d * n + a] = 1; }
    }
}

bool World::AtWar(CountryId a, CountryId b) const {
    if (a < 0 || b < 0 || warMatrix.empty()) return false;
    return warMatrix[(size_t)a * countries.size() + b] != 0;
}

bool World::AtWarAny(CountryId a) const {
    for (auto& w : wars) if (w.active && w.SideOf(a) >= 0) return true;
    return false;
}

War* World::WarBetween(CountryId a, CountryId b) {
    for (auto& w : wars) {
        if (!w.active) continue;
        int sa = w.SideOf(a), sb = w.SideOf(b);
        if (sa >= 0 && sb >= 0 && sa != sb) return &w;
    }
    return nullptr;
}

bool World::Allied(CountryId a, CountryId b) const { return a >= 0 && b >= 0 && a != b && Rel(a, b).alliance; }
bool World::IsSubjectOf(CountryId sub, CountryId over) const { return sub >= 0 && over >= 0 && countries[sub].overlord == over; }
bool World::HasTruce(CountryId a, CountryId b) const { return Rel(a, b).truceUntil > date.Serial(); }
bool World::HasAccess(CountryId who, CountryId owner) const { return who >= 0 && owner >= 0 && Rel(owner, who).access; }

std::vector<CountryId> World::Subjects(CountryId c) const {
    std::vector<CountryId> out;
    for (auto& o : countries) if (o.alive && o.overlord == c) out.push_back(o.id);
    return out;
}

std::vector<CountryId> World::Neighbors(CountryId c) const {
    std::set<CountryId> s;
    for (auto& p : provinces) {
        if (p.sea || p.owner != c) continue;
        for (int n : p.neighbors) {
            int o = provinces[n].owner;
            if (o >= 0 && o != c && !provinces[n].sea) s.insert(o);
        }
    }
    return {s.begin(), s.end()};
}

bool World::HasClaim(CountryId a, CountryId b) const {
    for (auto& p : provinces) if (!p.sea && p.owner == b && p.HasCore(a)) return true;
    return false;
}

std::vector<std::pair<std::string, float>> World::OpinionBreakdown(CountryId a, CountryId b) const {
    std::vector<std::pair<std::string, float>> r;
    if (a == b) return r;
    const Country& A = countries[a];
    const Country& B = countries[b];
    const Relation& ab = Rel(a, b);
    const Relation& ba = Rel(b, a);
    if (std::fabs(ab.opinion) > 0.5f) r.push_back({"Relations", ab.opinion});
    if (A.religion == B.religion) r.push_back({"Same religion", 10});
    else if (religions[A.religion].id == "sunni" || religions[B.religion].id == "sunni") r.push_back({"Heathens", -25});
    else r.push_back({"Different faith", -8});
    if (cultures[A.culture].group == cultures[B.culture].group) r.push_back({"Kindred culture", 10});
    if (ab.alliance) r.push_back({"Alliance", 40});
    if (ab.nap) r.push_back({"Non-aggression pact", 15});
    if (ab.trade) r.push_back({"Trade agreement", 15});
    if (ab.guarantee || ba.guarantee) r.push_back({"Guarantee", 20});
    if (ab.rival) r.push_back({"Rival", -60});
    if (ba.embargo) r.push_back({"Embargo against us", -40});
    if (ab.embargo) r.push_back({"We embargo them", -15});
    if (AtWar(a, b)) r.push_back({"At war", -100});
    if (HasTruce(a, b)) r.push_back({"Recent war", -25});
    if (A.overlord == b) r.push_back({"Our overlord", 15});
    if (B.overlord == a) r.push_back({"Our subject", 30});
    if (B.infamy > 1) r.push_back({"Infamy", -(float)B.infamy * 2.f});
    // common enemies
    bool common = false;
    for (auto& w : wars) {
        if (!w.active) continue;
        int sa = w.SideOf(a), sb = w.SideOf(b);
        if (sa >= 0 && sa == sb) common = true;
    }
    if (common) r.push_back({"Brothers in arms", 25});
    bool commonRival = false;
    for (auto& o : countries)
        if (o.alive && o.id != a && o.id != b && Rel(a, o.id).rival && Rel(b, o.id).rival) commonRival = true;
    if (commonRival) r.push_back({"Common rival", 20});
    return r;
}

float World::Opinion(CountryId a, CountryId b) const {
    float s = 0;
    for (auto& [k, v] : OpinionBreakdown(a, b)) s += v;
    return std::clamp(s, -200.f, 200.f);
}

// ---------------------------------------------------------------------------
// evaluations (the receiving AI's point of view)
static void Add(World::Evaluation& e, const char* why, float v) {
    if (std::fabs(v) < 0.5f) return;
    e.reasons.push_back({why, v});
    e.score += v;
}

World::Evaluation World::EvaluateAlliance(CountryId from, CountryId to) const {
    Evaluation e;
    const Country& T = countries[to];
    Add(e, "Opinion", Opinion(to, from) * 0.6f);
    Add(e, "Base reluctance", -25);
    bool sharedRival = false;
    for (auto& o : countries)
        if (o.alive && o.id != from && o.id != to && (Rel(to, o.id).rival || AtWar(to, o.id)) && (Rel(from, o.id).rival || AtWar(from, o.id)))
            sharedRival = true;
    if (sharedRival) Add(e, "Common enemy", 35);
    double sf = MilitaryStrength(from), st = MilitaryStrength(to);
    Add(e, "Military strength", (float)std::clamp((sf / std::max(1.0, st) - 0.5) * 15.0, -15.0, 25.0));
    if (AtWarAny(from)) Add(e, "Would drag us into war", -30);
    int allies = 0;
    for (auto& o : countries) if (o.alive && Rel(to, o.id).alliance) ++allies;
    if (allies >= 3) Add(e, "Too many alliances", -15.f * (allies - 2));
    if (T.overlord != kNone) Add(e, "Is a subject", -1000);
    if (AtWar(from, to)) Add(e, "At war", -1000);
    if (Rel(to, from).rival) Add(e, "Rival", -100);
    e.accept = e.score > 0;
    return e;
}

World::Evaluation World::EvaluateNAP(CountryId from, CountryId to) const {
    Evaluation e;
    Add(e, "Opinion", Opinion(to, from) * 0.5f);
    Add(e, "Base", 15);
    double sf = MilitaryStrength(from), st = MilitaryStrength(to);
    if (sf > st * 1.5) Add(e, "They are stronger", 20);
    if (countries[to].overlord != kNone) Add(e, "Is a subject", -1000);
    if (AtWar(from, to)) Add(e, "At war", -1000);
    e.accept = e.score > 0;
    return e;
}

World::Evaluation World::EvaluateAccess(CountryId from, CountryId to) const {
    Evaluation e;
    Add(e, "Opinion", Opinion(to, from) * 0.6f);
    Add(e, "Base", -5);
    bool helps = false, hurts = false;
    for (auto& w : wars) {
        if (!w.active) continue;
        int sf = w.SideOf(from);
        if (sf < 0) continue;
        for (CountryId enemy : (sf == 0 ? w.defenders : w.attackers)) {
            if (AtWar(to, enemy) || Rel(to, enemy).rival) helps = true;
            if (Allied(to, enemy) || Opinion(to, enemy) > 50) hurts = true;
        }
    }
    if (helps) Add(e, "Fights our enemies", 40);
    if (hurts) Add(e, "Fights our friends", -60);
    if (countries[to].overlord != kNone && countries[to].overlord != from) Add(e, "Is a subject", -1000);
    e.accept = e.score > 0;
    return e;
}

World::Evaluation World::EvaluateTrade(CountryId from, CountryId to) const {
    Evaluation e;
    Add(e, "Opinion", Opinion(to, from) * 0.4f);
    Add(e, "Mutual profit", 20);
    if (Rel(to, from).embargo || Rel(from, to).embargo) Add(e, "Embargo", -1000);
    if (AtWar(from, to)) Add(e, "At war", -1000);
    e.accept = e.score > 0;
    return e;
}

World::Evaluation World::EvaluateCallToArms(CountryId caller, CountryId ally, const War& w) const {
    Evaluation e;
    const Country& A = countries[ally];
    if (A.overlord == caller) { Add(e, "Subject", 1000); e.accept = true; return e; }
    Add(e, "Opinion", Opinion(ally, caller) * 0.4f);
    Add(e, "Alliance", 25);
    int side = w.SideOf(caller);
    if (side == 1) Add(e, "Defensive war", 25);
    CountryId enemy = w.Leader(1 - side);
    if (enemy >= 0) {
        if (Rel(ally, enemy).rival) Add(e, "Rival of the enemy", 30);
        double se = 0, sa = 0;
        for (CountryId c : (side == 0 ? w.defenders : w.attackers)) se += MilitaryStrength(c);
        for (CountryId c : (side == 0 ? w.attackers : w.defenders)) sa += MilitaryStrength(c);
        sa += MilitaryStrength(ally);
        if (se > sa * 1.4) Add(e, "Enemy too strong", -35);
        if (Allied(ally, enemy) || HasTruce(ally, enemy)) Add(e, "Treaty with the enemy", -1000);
        if (Opinion(ally, enemy) > 60) Add(e, "Friends with the enemy", -40);
    }
    Add(e, "War exhaustion", -(float)A.warExhaustion * 0.5f);
    Add(e, "Temperament", (float)(A.aggression * 25.0 - 8.0));
    e.accept = e.score > 5;
    return e;
}

// ---------------------------------------------------------------------------
// simple treaties
static void Popup2(World& w, const std::string& title, const std::string& text, std::function<void(int)> f,
                   const char* yes = "Accept", const char* no = "Decline") {
    Popup p;
    p.title = title;
    p.text = text;
    p.options = {yes, no};
    p.onChoice = std::move(f);
    w.popups.push_back(std::move(p));
}

bool World::ProposeAlliance(CountryId from, CountryId to) {
    if (Allied(from, to) || AtWar(from, to)) return false;
    auto apply = [this, from, to]() {
        Rel(from, to).alliance = Rel(to, from).alliance = true;
        Log(MsgType::Diplomacy, countries[from].name + " and " + countries[to].name + " have formed an alliance.");
    };
    if (to == player && !observerMode) {
        Popup2(*this, "Alliance Offer", countries[from].name + " proposes a defensive and offensive alliance.",
               [apply](int c) { if (c == 0) apply(); });
        return false;
    }
    if (!EvaluateAlliance(from, to).accept) return false;
    apply();
    return true;
}

bool World::ProposeNAP(CountryId from, CountryId to) {
    if (Rel(from, to).nap || AtWar(from, to)) return false;
    auto apply = [this, from, to]() { Rel(from, to).nap = Rel(to, from).nap = true; };
    if (to == player && !observerMode) {
        Popup2(*this, "Non-Aggression Pact", countries[from].name + " proposes a pact of non-aggression.",
               [apply](int c) { if (c == 0) apply(); });
        return false;
    }
    if (!EvaluateNAP(from, to).accept) return false;
    apply();
    return true;
}

bool World::RequestAccess(CountryId from, CountryId to) {
    if (HasAccess(from, to)) return true;
    auto apply = [this, from, to]() { Rel(to, from).access = true; };
    if (to == player && !observerMode) {
        Popup2(*this, "Military Access", countries[from].name + " requests military access through our lands.",
               [apply](int c) { if (c == 0) apply(); }, "Grant", "Refuse");
        return false;
    }
    if (!EvaluateAccess(from, to).accept) return false;
    apply();
    return true;
}

bool World::ProposeTrade(CountryId from, CountryId to) {
    if (Rel(from, to).trade) return false;
    auto apply = [this, from, to]() { Rel(from, to).trade = Rel(to, from).trade = true; };
    if (to == player && !observerMode) {
        Popup2(*this, "Trade Agreement", countries[from].name + " proposes a trade agreement.",
               [apply](int c) { if (c == 0) apply(); });
        return false;
    }
    if (!EvaluateTrade(from, to).accept) return false;
    apply();
    return true;
}

void World::BreakAlliance(CountryId a, CountryId b) {
    if (!Allied(a, b)) return;
    Rel(a, b).alliance = Rel(b, a).alliance = false;
    Rel(b, a).opinion -= 40;
    Log(MsgType::Diplomacy, "The alliance between " + countries[a].name + " and " + countries[b].name + " has ended.");
}

void World::SetEmbargo(CountryId a, CountryId b, bool on) {
    if (a == b || Rel(a, b).embargo == on) return;
    Rel(a, b).embargo = on;
    if (on) {
        Rel(a, b).trade = Rel(b, a).trade = false;
        Rel(b, a).opinion -= 20;
        if (PlayerInvolved(a, b)) Log(MsgType::Economy, countries[a].name + " has declared an embargo on " + countries[b].name + ".");
    } else if (PlayerInvolved(a, b)) {
        Log(MsgType::Economy, countries[a].name + " has lifted the embargo on " + countries[b].name + ".");
    }
}

void World::SetGuarantee(CountryId a, CountryId b, bool on) {
    Rel(a, b).guarantee = on;
    if (on) Rel(b, a).opinion += 15;
}

void World::SendGift(CountryId from, CountryId to, double amount) {
    Country& F = countries[from];
    if (F.treasury < amount || amount <= 0) return;
    F.treasury -= amount;
    countries[to].treasury += amount;
    double rel = amount / std::max(5.0, countries[to].budget.Income() + 5.0) * 25.0;
    Rel(to, from).opinion += (float)std::min(60.0, rel);
}

bool World::StartImproveRelations(CountryId from, CountryId to) {
    Country& F = countries[from];
    if (std::find(F.improvingWith.begin(), F.improvingWith.end(), to) != F.improvingWith.end()) return true;
    if ((int)F.improvingWith.size() >= F.Diplomats()) return false;
    F.improvingWith.push_back(to);
    return true;
}

void World::StopImproveRelations(CountryId from, CountryId to) {
    auto& v = countries[from].improvingWith;
    v.erase(std::remove(v.begin(), v.end(), to), v.end());
}

// ---------------------------------------------------------------------------
// war
bool World::CanDeclareWar(CountryId a, CountryId b, std::string* why) const {
    auto fail = [&](const char* m) { if (why) *why = m; return false; };
    if (a == b) return fail("Cannot declare war on ourselves");
    if (!countries[a].alive || !countries[b].alive) return fail("Country does not exist");
    if (countries[a].overlord != kNone) return fail("Subjects cannot declare wars");
    if (AtWar(a, b)) return fail("Already at war");
    if (countries[b].overlord == a) return fail("They are our subject");
    if (Allied(a, b)) return fail("Break the alliance first");
    if (HasTruce(a, b)) return fail("We have a truce");
    return true;
}

int World::DeclareWar(CountryId a, CountryId b, WarGoal goal, ProvinceId goalProvince, const std::string& nameIn) {
    if (!CanDeclareWar(a, b)) return kNone;
    Country& A = countries[a];
    CountryId target = b;
    // war against a puppet is a war against its overlord
    if (countries[b].overlord != kNone && countries[b].overlord != a) target = countries[b].overlord;
    if (Rel(a, b).nap || Rel(a, target).nap) {
        A.stability -= 15; A.prestige -= 10;
        Rel(a, b).nap = Rel(b, a).nap = Rel(a, target).nap = Rel(target, a).nap = false;
    }
    bool claim = HasClaim(a, b);
    if (goal == WarGoal::Conquest) A.infamy += claim ? 2 : 5;
    if (goal == WarGoal::Puppet) A.infamy += 7;
    if (goal == WarGoal::Humiliate) A.infamy += 1;
    if (!claim && goal == WarGoal::Conquest) A.stability -= 5;
    Rel(a, b).access = Rel(b, a).access = false;

    War w;
    w.id = (int)wars.size();
    w.name = nameIn.empty() ? (countries[a].adj + "-" + countries[target].adj + " War") : nameIn;
    w.goal = goal;
    w.goalTarget = b;
    w.goalProvince = goalProvince;
    w.start = date;
    w.attackers.push_back(a);
    w.defenders.push_back(target);
    if (target != b) w.defenders.push_back(b);
    for (CountryId s : Subjects(a)) if (std::find(w.attackers.begin(), w.attackers.end(), s) == w.attackers.end()) w.attackers.push_back(s);
    for (CountryId s : Subjects(target)) if (std::find(w.defenders.begin(), w.defenders.end(), s) == w.defenders.end()) w.defenders.push_back(s);
    wars.push_back(w);
    RebuildWarMatrix();
    Log(MsgType::War, countries[a].name + " has declared war on " + countries[target].name + "! (" + WarGoalName(goal) + ")",
        countries[target].capital);
    if (target == player && !observerMode) {
        Popup p;
        p.title = "War!";
        p.text = countries[a].name + " has declared war on us!\nWar goal: " + WarGoalName(goal) + ".";
        p.options = {"To arms!"};
        p.focus = countries[a].capital;
        popups.push_back(p);
    }
    War& ref = wars.back();
    int id = ref.id;
    CallAllies(wars[id], 1);
    CallAllies(wars[id], 0);
    // breaking alliances with the enemy
    for (CountryId x : wars[id].attackers)
        for (CountryId y : wars[id].defenders)
            if (Allied(x, y)) BreakAlliance(x, y);
    return id;
}

void World::JoinWar(War& w, CountryId c, int side) {
    if (!countries[c].alive || w.SideOf(c) >= 0) return;
    auto& v = side == 0 ? w.attackers : w.defenders;
    v.push_back(c);
    for (CountryId s : Subjects(c))
        if (w.SideOf(s) < 0) v.push_back(s);
    for (CountryId e : (side == 0 ? w.defenders : w.attackers)) {
        if (Allied(c, e)) BreakAlliance(c, e);
        Rel(c, e).access = Rel(e, c).access = false;
        Rel(c, e).nap = Rel(e, c).nap = false;
    }
    RebuildWarMatrix();
    Log(MsgType::War, countries[c].name + " joins the " + w.name + " on the side of " + countries[w.Leader(side)].name + ".");
}

void World::CallAllies(War& w, int side) {
    CountryId leader = w.Leader(side);
    if (leader < 0) return;
    std::vector<CountryId> candidates;
    for (auto& o : countries) {
        if (!o.alive || o.id == leader || w.SideOf(o.id) >= 0) continue;
        bool allied = Allied(leader, o.id);
        bool guarantor = side == 1 && (Rel(o.id, leader).guarantee || (w.goalTarget >= 0 && Rel(o.id, w.goalTarget).guarantee));
        if (allied || guarantor) candidates.push_back(o.id);
    }
    int warId = w.id;
    for (CountryId c : candidates) {
        if (c == player && !observerMode) {
            Popup p;
            p.title = "Call to Arms";
            p.text = countries[leader].name + " calls upon us to honour our obligations in the " + w.name + ".\n"
                     "Refusing will end our alliance and cost prestige.";
            p.options = {"Honour the alliance", "Refuse"};
            p.onChoice = [this, warId, c, side, leader](int ch) {
                if (!wars[warId].active) return;
                if (ch == 0) JoinWar(wars[warId], c, side);
                else {
                    countries[c].prestige -= 15;
                    BreakAlliance(c, leader);
                    SetGuarantee(c, leader, false);
                }
            };
            popups.push_back(p);
        } else {
            AIHandleCallToArms(leader, c, wars[warId]);
        }
    }
}

void World::LeaveWar(War& w, CountryId c) {
    auto rm = [&](std::vector<CountryId>& v, CountryId x) { v.erase(std::remove(v.begin(), v.end(), x), v.end()); };
    std::vector<CountryId> leaving = {c};
    for (CountryId s : Subjects(c)) leaving.push_back(s);
    int side = w.SideOf(c);
    for (CountryId x : leaving) {
        rm(w.attackers, x);
        rm(w.defenders, x);
        if (side >= 0)
            for (CountryId e : (side == 0 ? w.defenders : w.attackers)) Rel(x, e).truceUntil = Rel(e, x).truceUntil = date.Serial() + 365 * 5;
    }
    if (w.attackers.empty() || w.defenders.empty()) w.active = false;
    RebuildWarMatrix();
    // provinces occupied between parties now at peace return to their owners
    for (auto& p : provinces) {
        if (p.sea || p.owner < 0 || p.controller == p.owner) continue;
        if (!AtWar(p.owner, p.controller)) SetController(p.id, p.owner);
    }
    for (auto& b : battles) {
        if (!b.active) continue;
        if (!Hostile(b.side[0].leader, b.side[1].leader)) {
            b.active = false;
            for (int s = 0; s < 2; ++s) for (ArmyId a : b.side[s].armies) armies[a].battle = kNone;
        }
    }
    RelocateForeignArmies();
}

double World::OccupationScore(const War& w, int side) const {
    const auto& enemies = side == 0 ? w.defenders : w.attackers;
    double total = 0, occ = 0;
    for (auto& p : provinces) {
        if (p.sea || p.owner < 0) continue;
        if (std::find(enemies.begin(), enemies.end(), p.owner) == enemies.end()) continue;
        double v = ProvinceValue(p.id);
        total += v;
        if (w.SideOf(p.controller) == side) occ += v;
    }
    return total > 0 ? occ / total * 100.0 : 0.0;
}

double World::WarScore(const War& w) const {
    double s = OccupationScore(w, 0) - OccupationScore(w, 1) + w.battleScore;
    return std::clamp(s, -100.0, 100.0);
}

double World::WarScoreFor(const War& w, CountryId c) const {
    int side = w.SideOf(c);
    double s = WarScore(w);
    return side == 1 ? -s : s;
}

// ---------------------------------------------------------------------------
// peace
double World::TermCost(const PeaceOffer& o, const PeaceTerm& t) const {
    const War& w = wars[o.warId];
    CountryId winner = o.fromIsWinner ? o.from : o.to;
    int winSide = w.SideOf(winner);
    switch (t.type) {
        case TermType::Province: {
            const Province& p = provinces[t.target];
            double cv = std::max(1.0, CountryValue(p.owner));
            double c = std::min(60.0, 100.0 * ProvinceValue(t.target) / cv * 0.75 + 2.0);
            if (w.SideOf(p.controller) != winSide) c *= 1.6;
            if (p.HasCore(winner)) c *= 0.75;
            if (w.goal == WarGoal::Conquest && w.goalProvince == t.target) c *= 0.75;
            return c;
        }
        case TermType::Puppet: {
            double tv = CountryValue(t.target), wv = CountryValue(winner);
            double c = 25.0 + 70.0 * tv / (tv + wv + 1.0);
            if (countries[t.target].rank == 0) c += 20;
            if (w.goal == WarGoal::Puppet && w.goalTarget == t.target) c *= 0.75;
            return std::min(100.0, c);
        }
        case TermType::AnnexAll: {
            double c = 0;
            for (auto& p : provinces) if (!p.sea && p.owner == t.target) {
                PeaceTerm pt{TermType::Province, p.id};
                c += TermCost(o, pt);
            }
            return std::min(100.0, c + 10.0);
        }
        case TermType::Release: {
            CountryId loser = o.fromIsWinner ? o.to : o.from;
            double c = 0;
            for (auto& p : provinces)
                if (!p.sea && p.owner == loser && p.HasCore(t.target)) {
                    PeaceTerm pt{TermType::Province, p.id};
                    c += TermCost(o, pt) * 0.6;
                }
            return std::min(80.0, c + 5.0);
        }
        case TermType::Reparations: return 10;
        case TermType::Humiliate: return w.goal == WarGoal::Humiliate ? 5 : 8;
        case TermType::Embargo: return w.goal == WarGoal::Embargo ? 6 : 10;
        case TermType::BreakAlliances: return 8;
    }
    return 0;
}

double World::OfferCost(const PeaceOffer& o) const {
    double c = 0;
    for (auto& t : o.terms) c += TermCost(o, t);
    return c;
}

World::Evaluation World::EvaluatePeace(const PeaceOffer& o) const {
    Evaluation e;
    const War& w = wars[o.warId];
    CountryId loser = o.fromIsWinner ? o.to : o.from;
    CountryId receiver = o.to;
    double ws = WarScoreFor(w, o.fromIsWinner ? o.from : o.to);  // winner's point of view
    double cost = OfferCost(o);
    const Country& R = countries[receiver];
    if (o.fromIsWinner) {
        Add(e, "War score", (float)ws);
        Add(e, "Demands", (float)-cost);
        Add(e, "War exhaustion", (float)std::min(25.0, R.warExhaustion * 0.4));
        int months = (date.Serial() - w.start.Serial()) / 30;
        if (months > 30) Add(e, "Long war", (float)std::min(15, (months - 30) / 4));
        ProvinceId cap = countries[loser].capital;
        if (cap >= 0 && provinces[cap].controller != loser) Add(e, "Capital occupied", 10);
        if (o.terms.empty()) Add(e, "White peace", 5);
        // still has hope?
        double myStr = 0, theirStr = 0;
        int side = w.SideOf(loser);
        for (CountryId c : (side == 0 ? w.attackers : w.defenders)) myStr += MilitaryStrength(c);
        for (CountryId c : (side == 0 ? w.defenders : w.attackers)) theirStr += MilitaryStrength(c);
        if (myStr > theirStr * 1.3) Add(e, "Our armies are stronger", -15);
        // a nation whose own heartland is untouched does not give in easily
        double ownTotal = 0, ownOcc = 0;
        for (auto& p : provinces) {
            if (p.sea || p.owner != loser) continue;
            ownTotal += ProvinceValue(p.id);
            if (p.controller != loser) ownOcc += ProvinceValue(p.id);
        }
        if (ownTotal > 0 && ownOcc / ownTotal < 0.1 && !o.terms.empty())
            Add(e, "Our heartland is unbowed", ownOcc / ownTotal < 0.03 ? -25.f : -15.f);
        if (months < 10) Add(e, "The war has only begun", -10);
        e.accept = e.score >= 0;
    } else {
        // 'from' (loser) offers concessions to 'to' (winner)
        double myWs = WarScoreFor(w, receiver);
        Add(e, "Offered", (float)cost);
        Add(e, "War score", (float)-myWs * 0.8f);
        Add(e, "War exhaustion", (float)std::min(20.0, R.warExhaustion * 0.3));
        if (o.terms.empty()) Add(e, "White peace", -5);
        e.accept = e.score >= 0;
    }
    return e;
}

void World::TransferProvince(ProvinceId pid, CountryId to) {
    Province& p = provinces[pid];
    CountryId old = p.owner;
    if (old == to) return;
    p.owner = to;
    p.controller = to;
    p.siegeProgress = 0;
    p.siegeBy = kNone;
    if (!p.HasCore(to) && !p.HasCore(old)) {}
    if (old >= 0 && countries[old].capital == pid) {
        ProvinceId best = kNone;
        for (auto& q : provinces)
            if (!q.sea && q.owner == old && (best < 0 || q.population > provinces[best].population)) best = q.id;
        countries[old].capital = best;
    }
    // queued recruits there are lost
    if (old >= 0) {
        auto& qv = countries[old].recruitQueue;
        qv.erase(std::remove_if(qv.begin(), qv.end(), [&](const RecruitOrder& r) { return r.province == pid; }), qv.end());
    }
    ++ownershipVersion;
    if (onOwnershipChanged) onOwnershipChanged(pid);
}

void World::MakePuppet(CountryId sub, CountryId over) {
    Country& S = countries[sub];
    if (!S.alive || sub == over) return;
    // break the subject's alliances and treaties
    for (auto& o : countries) {
        if (o.id == sub) continue;
        if (Allied(sub, o.id)) { Rel(sub, o.id).alliance = Rel(o.id, sub).alliance = false; }
        Rel(sub, o.id).guarantee = false;
    }
    for (CountryId s2 : Subjects(sub)) countries[s2].overlord = over;
    S.overlord = over;
    S.puppetSinceSerial = date.Serial();
    // leave wars against the overlord, join the overlord's wars
    for (auto& w : wars) {
        if (!w.active) continue;
        int so = w.SideOf(over), ss = w.SideOf(sub);
        if (ss >= 0 && ss != so) LeaveWar(w, sub);
    }
    for (auto& w : wars) {
        if (!w.active) continue;
        int so = w.SideOf(over);
        if (so >= 0 && w.SideOf(sub) < 0) JoinWar(w, sub, so);
    }
    Log(MsgType::Diplomacy, S.name + " has become a puppet state of " + countries[over].name + ".", S.capital);
    RebuildWarMatrix();
}

void World::ReleasePuppet(CountryId sub) {
    countries[sub].overlord = kNone;
}

void World::KillCountry(CountryId c) {
    Country& C = countries[c];
    if (!C.alive) return;
    C.alive = false;
    for (auto& a : armies)
        if (a.alive && a.owner == c) {
            if (a.general != kNone) UnassignGeneral(a.general);
            a.regiments.clear();
            a.alive = false;
            if (a.battle != kNone) {
                Battle& b = battles[a.battle];
                for (int s = 0; s < 2; ++s) {
                    auto& v = b.side[s].armies;
                    v.erase(std::remove(v.begin(), v.end(), a.id), v.end());
                }
                a.battle = kNone;
            }
        }
    for (auto& w : wars) if (w.active && w.SideOf(c) >= 0) LeaveWar(w, c);
    for (auto& o : countries) {
        if (o.overlord == c) o.overlord = kNone;
        if (o.id == c) continue;
        Rel(c, o.id) = Relation{};
        Rel(o.id, c) = Relation{};
        auto& iw = o.improvingWith;
        iw.erase(std::remove(iw.begin(), iw.end(), c), iw.end());
    }
    C.overlord = kNone;
    C.recruitQueue.clear();
    C.improvingWith.clear();
    RebuildWarMatrix();
    Log(MsgType::War, C.name + " has ceased to exist.");
}

void World::AnnexCountry(CountryId c, CountryId by) {
    for (auto& p : provinces) if (!p.sea && p.owner == c) TransferProvince(p.id, by);
    KillCountry(c);
}

std::vector<CountryId> World::Releasables(CountryId from) const {
    std::vector<CountryId> out;
    for (auto& n : countries) {
        if (n.alive || n.id == from) continue;
        bool any = false;
        for (auto& p : provinces)
            if (!p.sea && p.owner == from && p.HasCore(n.id) && !p.HasCore(from)) any = true;
        // dormant nations: a core that is not the owner's own primary culture
        if (!any)
            for (auto& p : provinces)
                if (!p.sea && p.owner == from && p.HasCore(n.id) && p.culture != countries[from].culture) any = true;
        if (any) out.push_back(n.id);
    }
    return out;
}

void World::ReleaseNation(CountryId nation, CountryId from, CountryId overlord) {
    Country& N = countries[nation];
    int count = 0;
    for (auto& p : provinces)
        if (!p.sea && p.owner == from && p.HasCore(nation) && p.id != countries[from].capital) { TransferProvince(p.id, nation); ++count; }
    if (count == 0) return;
    N.alive = true;
    N.dormant = false;
    N.capital = kNone;
    for (auto& p : provinces)
        if (!p.sea && p.owner == nation && (N.capital < 0 || p.population > provinces[N.capital].population)) N.capital = p.id;
    N.treasury = 50;
    N.techs.assign(techs.size(), false);
    N.overlord = overlord;
    N.puppetSinceSerial = date.Serial();
    RecalcCountryTotals();
    N.manpower = N.maxManpower * 0.5;
    while ((int)N.generals.size() < N.generalCount) HireGeneral(nation, true);
    // a small starting army
    ArmyId a = CreateArmy(nation, N.capital, NextArmyName(nation));
    int line = UnitTypeById("line_infantry"), mil = UnitTypeById("militia");
    for (int i = 0; i < std::max(2, count); ++i) {
        Regiment r;
        r.type = i % 2 ? mil : line;
        r.strength = (float)unitTypes[r.type].men;
        armies[a].regiments.push_back(r);
    }
    for (GeneralId g : N.generals) if (generals[g].army == kNone && generals[g].alive) { AssignGeneral(g, a); break; }
    Log(MsgType::Diplomacy, N.name + " has been re-established" + (overlord >= 0 ? " under the protection of " + countries[overlord].name : "") + "!", N.capital);
}

void World::ApplyPeace(const PeaceOffer& o) {
    War& w = wars[o.warId];
    if (!w.active) return;
    CountryId winner = o.fromIsWinner ? o.from : o.to;
    CountryId loser = o.fromIsWinner ? o.to : o.from;
    std::string summary;
    for (auto& t : o.terms) {
        switch (t.type) {
            case TermType::Province: {
                if (provinces[t.target].owner < 0) break;
                Province& p = provinces[t.target];
                if (!p.HasCore(winner)) countries[winner].infamy += ProvinceValue(p.id) * 0.8;
                summary += "\n - " + p.name + " is ceded to " + countries[winner].name;
                TransferProvince(t.target, winner);
                break;
            }
            case TermType::Puppet:
                summary += "\n - " + countries[t.target].name + " becomes a puppet of " + countries[winner].name;
                countries[winner].infamy += 6;
                MakePuppet(t.target, winner);
                break;
            case TermType::AnnexAll:
                summary += "\n - " + countries[t.target].name + " is annexed";
                countries[winner].infamy += 10;
                AnnexCountry(t.target, winner);
                break;
            case TermType::Release:
                summary += "\n - " + countries[t.target].name + " is released";
                ReleaseNation(t.target, loser, winner);
                break;
            case TermType::Reparations: {
                double per = std::max(2.0, countries[loser].budget.tax * 0.25);
                reparations.push_back({loser, winner, per, 60});
                summary += "\n - War reparations for five years";
                break;
            }
            case TermType::Humiliate:
                countries[loser].prestige -= 30;
                countries[loser].stability -= 8;
                countries[winner].prestige += 25;
                summary += "\n - " + countries[loser].name + " is humiliated";
                break;
            case TermType::Embargo:
                if (t.target >= 0) SetEmbargo(loser, t.target, true);
                summary += "\n - " + countries[loser].name + " must embargo " + (t.target >= 0 ? countries[t.target].name : std::string("?"));
                break;
            case TermType::BreakAlliances:
                for (auto& c : countries) if (Allied(loser, c.id)) BreakAlliance(loser, c.id);
                summary += "\n - " + countries[loser].name + " renounces its alliances";
                break;
        }
    }
    countries[winner].prestige += 10;
    countries[loser].prestige -= 10;
    // full peace if a war leader signs, otherwise a separate peace
    int ls = w.SideOf(loser);
    bool full = ls >= 0 && (w.Leader(ls) == loser || w.Leader(1 - ls) == loser);
    std::string title = "Peace treaty in the " + w.name;
    if (full || !w.active) EndWar(w);
    else LeaveWar(w, loser);
    Log(MsgType::Diplomacy, title + ": " + countries[winner].name + " and " + countries[loser].name + " sign a peace." + summary);
    if (!observerMode && (winner == player || loser == player || w.SideOf(player) >= 0 || full)) {
        Popup p;
        p.title = "Peace!";
        p.text = countries[winner].name + " and " + countries[loser].name + " have signed a treaty." +
                 (summary.empty() ? std::string("\n(White peace)") : summary);
        p.options = {"So be it."};
        popups.push_back(p);
    }
    CheckCountryDeaths();
}

void World::EndWar(War& w) {
    if (!w.active) return;
    for (CountryId a : w.attackers)
        for (CountryId d : w.defenders) Rel(a, d).truceUntil = Rel(d, a).truceUntil = date.Serial() + 365 * 5;
    for (CountryId c : w.attackers) countries[c].warExhaustion *= 0.6;
    for (CountryId c : w.defenders) countries[c].warExhaustion *= 0.6;
    w.active = false;
    RebuildWarMatrix();
    for (auto& p : provinces) {
        if (p.sea || p.owner < 0 || p.controller == p.owner) continue;
        if (!AtWar(p.owner, p.controller)) SetController(p.id, p.owner);
    }
    for (auto& b : battles) {
        if (!b.active) continue;
        if (!Hostile(b.side[0].leader, b.side[1].leader)) {
            b.active = false;
            for (int s = 0; s < 2; ++s) for (ArmyId a : b.side[s].armies) armies[a].battle = kNone;
        }
    }
    RelocateForeignArmies();
}

void World::CheckCountryDeaths() {
    for (auto& c : countries) {
        if (!c.alive) continue;
        bool any = false;
        for (auto& p : provinces) if (!p.sea && p.owner == c.id) { any = true; break; }
        if (!any) KillCountry(c.id);
        else if (c.capital < 0 || provinces[c.capital].owner != c.id) {
            for (auto& p : provinces) if (!p.sea && p.owner == c.id) { c.capital = p.id; break; }
        }
    }
}

void World::UpdateDiplomacyMonthly() {
    for (auto& a : countries) {
        if (!a.alive) continue;
        for (auto& b : countries) {
            if (!b.alive || a.id == b.id) continue;
            Relation& r = Rel(a.id, b.id);
            r.opinion *= 0.985f;
        }
        for (CountryId t : a.improvingWith) {
            Relation& r = Rel(t, a.id);
            r.opinion = std::min(100.f, r.opinion + 4.f * (1.f + (float)a.mods.opinionGain));
        }
        bool war = AtWarAny(a.id);
        if (war) { a.warExhaustion = std::min(100.0, a.warExhaustion + 0.25); ++a.monthsAtWar; }
        else { a.warExhaustion *= 0.92; a.monthsAtWar = 0; }
        a.infamy = std::max(0.0, a.infamy - 0.12);
        a.prestige = std::max(-50.0, a.prestige);
    }
}

}  // namespace fh
