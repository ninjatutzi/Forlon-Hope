#pragma once
// The complete game state of Forlon Hope plus the simulation that advances it.
// The implementation is split over several files in src/world/ and src/sim/.
#include <deque>
#include <functional>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/Types.h"

namespace fh {

// ---------------------------------------------------------------------------
enum class Terrain : uint8_t { Plains, Forest, Hills, Mountains, Marsh, Steppe, Count };
enum Good : int { Grain, Timber, Iron, Coal, Horses, Wool, Wine, Saltpeter, Muskets, Cannons, Uniforms, Gunpowder, Remounts, GoodCount };
constexpr int kRawGoods = 8;
constexpr int kEquipFirst = Muskets, kEquipCount = GoodCount - Muskets;  // military equipment, made in manufactories
// strategic resources are a monthly flow (not stockpiled), like in HOI4
inline bool IsStrategic(int g) { return g == Timber || g == Iron || g == Coal || g == Horses || g == Wool || g == Saltpeter; }

// Conscription laws (HOI4-style mobilisation levels)
struct ConscriptionLaw {
    const char* name;
    const char* desc;
    double share;        // share of the (accepted) population that may serve
    double econPenalty;  // lost tax and production
    double stability;    // shift of the stability target
    bool needsWar;
};
constexpr int kLawCount = 5;
extern const ConscriptionLaw kLaws[kLawCount];

struct Season {
    float snow = 0, mud = 0;  // 0..1
};

struct TerrainInfo {
    std::string id, name;
    Color3 color;
    float move = 1, defense = 0, supply = 1, attrition = 0;
    int width = 30;
};

struct GoodInfo {
    std::string id, name;
    float basePrice = 1, price = 1;
    bool raw = true;
    float inputs[GoodCount] = {};   // strategic resources needed per manufactory and month
    float output = 0;               // equipment produced per manufactory and month (at full efficiency)
    double worldSupply = 0, worldDemand = 0;
};

struct Culture {
    std::string id, name, group;
    Color3 color;
};
struct Religion {
    std::string id, name;
    Color3 color;
};

// Aggregated modifiers (from technologies, events...)
struct Modifiers {
    double research = 0, tax = 0, production = 0, industry = 0, trade = 0, manpower = 0;
    double literacyGrowth = 0, mortality = 0, birthRate = 0, stability = 0;
    double armySpeed = 0, org = 0, morale = 0, skirmish = 0, defense = 0, supplyUse = 0;
    double antiCav = 0, commandLimit = 0, generalXp = 0, diplomats = 0, opinionGain = 0;
    double supplyLimit = 0, moraleDamage = 0;
    double fire[3] = {}, shock[3] = {};
    double prod[GoodCount] = {};
    void Add(const std::string& key, double v);
};

struct Tech {
    std::string id, name, category, desc;
    double cost = 500;
    std::vector<int> prereqs;
    std::vector<std::pair<std::string, double>> effects;
    std::string unlock;  // unit type id
};

// ---------------------------------------------------------------------------
struct UnitType {
    std::string id, name;
    UnitCategory category = UnitCategory::Infantry;
    int men = 1000;
    float cost = 30, upkeep = 1;
    int days = 60;
    float goods[GoodCount] = {};
    float fire = 1, shock = 1, defense = 1, morale = 1, discipline = 1, skirmish = 0, pursuit = 0, antiCav = 0;
    float speed = 22, supply = 1, siege = 0.5f;
    float terrainMod[(int)Terrain::Count] = {};
    std::string tech;                      // required tech id
    std::vector<std::string> cultures;     // restricted to primary cultures
    std::vector<std::string> countries;    // restricted to tags
    int maxPerCountry = 0;
    bool greatPowerOnly = false;
};

struct Regiment {
    int type = 0;
    float strength = 1000;  // current men
    float morale = 1.0f;    // 0..1 of max morale
    float experience = 0;   // 0..1
    // battle bookkeeping
    bool routed = false;
};

enum GeneralTrait : uint32_t {
    TraitBrilliant = 1 << 0, TraitInspiring = 1 << 1, TraitOrganizer = 1 << 2, TraitAggressive = 1 << 3,
    TraitCautious = 1 << 4, TraitCavalryExpert = 1 << 5, TraitArtillerist = 1 << 6, TraitSkirmishMaster = 1 << 7,
    TraitSiegeExpert = 1 << 8,
};
const char* TraitName(uint32_t t);
const char* TraitDesc(uint32_t t);
uint32_t TraitFromString(const std::string& s);

struct General {
    GeneralId id = kNone;
    std::string name;
    CountryId country = kNone;
    int attack = 1, defense = 1, maneuver = 1, logistics = 1;
    uint32_t traits = 0;
    bool fieldMarshal = false;
    float xp = 0;
    ArmyId army = kNone;
    bool alive = true;
    int battlesWon = 0, battlesLost = 0;
    int portraitSeed = 0;

    // derived bonuses (fractions)
    float SpeedBonus() const { return 0.04f * maneuver + (fieldMarshal ? 0.05f : 0.f); }
    float OrgBonus() const { return 0.03f * logistics + ((traits & TraitOrganizer) ? 0.10f : 0.f) + (fieldMarshal ? 0.10f : 0.f); }
    float SupplyBonus() const { return 0.05f * logistics; }  // reduces consumption
    float MoraleBonus() const { return ((traits & TraitInspiring) ? 0.08f : 0.f) + ((traits & TraitBrilliant) ? 0.05f : 0.f) + (fieldMarshal ? 0.04f : 0.f); }
    int CommandLimit() const { return fieldMarshal ? 40 : 20; }
    float AttackValue() const { return attack + ((traits & TraitAggressive) ? 1.f : 0.f) + ((traits & TraitBrilliant) ? 1.f : 0.f) + (fieldMarshal ? 1.f : 0.f); }
    float DefenseValue() const { return defense + ((traits & TraitCautious) ? 1.f : 0.f) + ((traits & TraitBrilliant) ? 1.f : 0.f) + (fieldMarshal ? 1.f : 0.f); }
    // what the skills are worth on the battlefield: every commander has a solid professional base and
    // talent only adds half a point per level, so a great general tips a battle but cannot decide it alone
    float BattleAttack() const { return kCommandBase + 0.5f * AttackValue(); }
    float BattleDefense() const { return kCommandBase + 0.5f * DefenseValue(); }
    static constexpr float kCommandBase = 3.0f;
    static constexpr float kNoCommander = 3.0f;   // colonels leading on their own
};

struct Army {
    ArmyId id = kNone;
    CountryId owner = kNone;
    std::string name;
    GeneralId general = kNone;
    std::vector<Regiment> regiments;
    ProvinceId location = kNone;
    std::deque<ProvinceId> path;  // remaining provinces to walk through
    float moveProgress = 0;       // km walked toward path.front()
    int battle = kNone;
    int retreatDays = 0;          // >0: retreating, cannot be engaged / ordered
    float supplied = 1.0f;        // 0..1 last supply state
    bool alive = true;
    bool aiHold = false;          // AI: keep as garrison
    int aiTarget = kNone;
    ArmyId mergeInto = kNone;     // reinforcement detachment: marches to this army and joins it

    int Size() const { return (int)regiments.size(); }
};

struct RecruitOrder {
    int unitType = 0;
    ProvinceId province = kNone;
    int daysLeft = 0;
    int totalDays = 1;
    ArmyId targetArmy = kNone;   // join this army when trained (kNone: the reserve in the province)
};

struct FlagSpec {
    std::string type = "solid";
    std::vector<Color3> colors;
};

struct MonthlyBudget {
    double tax = 0, trade = 0, tribute = 0, reparations = 0;
    double armyUpkeep = 0, education = 0, administration = 0, imports = 0, paidTribute = 0;
    double Income() const { return tax + trade + tribute + reparations; }
    double Expenses() const { return armyUpkeep + education + administration + imports + paidTribute; }
};

struct Country {
    CountryId id = kNone;
    std::string tag, name, adj, government;
    Color3 color, uniform;
    FlagSpec flag;
    int culture = 0, religion = 0;
    std::vector<int> accepted;
    std::vector<int> coreCultures;
    int rank = 2;  // 0 great power, 1 major, 2 minor
    ProvinceId capital = kNone;
    bool alive = true, dormant = false;

    double treasury = 0, literacy = 0.2, birthRate = 0.035, mortality = 0.03;
    double stability = 60, prestige = 10, warExhaustion = 0, infamy = 0, aggression = 0.2;
    double manpower = 0, maxManpower = 0;     // available pool and its current ceiling
    double recruitablePop = 0, menInService = 0, manpowerLost = 0;
    double lossesBattle = 0, lossesAttrition = 0;   // cumulative statistics
    int conscriptionLaw = 1;
    int lawChangedSerial = -100000;
    // manufactories & equipment lines (HOI4-style military factories)
    int factories = 1;
    int factoryLines[kEquipCount] = {};   // manufactories assigned per equipment type
    bool autoLines = true;
    int factoriesBuilding = 0;
    float factoryProgress = 0;            // days spent on the manufactory under construction
    double resProduced[GoodCount] = {}, resNeeded[GoodCount] = {}, resImported[GoodCount] = {}, resExported[GoodCount] = {};
    double lineEfficiency[kEquipCount] = {};
    bool autoImport = true;
    double population = 0;
    double researchProgress = 0;
    int currentTech = kNone;
    std::vector<bool> techs;
    double stock[GoodCount] = {};
    double lastProduction[GoodCount] = {}, lastConsumption[GoodCount] = {};
    double taxRate = 0.5, eduSpending = 0.3, armyMaintenance = 1.0;
    double tradeEfficiency = 1.0;
    double navy = 0;                    // naval strength: controls strait crossings
    double accTribute = 0, accRepIn = 0, accRepOut = 0, accImports = 0, accExports = 0;   // monthly accumulators
    bool famine = false;
    double industryCapacity = 0, industryUsed = 0;
    CountryId overlord = kNone;
    int puppetSinceSerial = 0;
    std::vector<GeneralId> generals;
    int generalCount = 4;
    std::vector<RecruitOrder> recruitQueue;
    std::vector<CountryId> improvingWith;
    MonthlyBudget budget;
    Modifiers mods;
    double researchPerMonth = 0;
    std::vector<float> historyTreasury, historyArmy;
    int monthsAtWar = 0;
    bool isPlayer = false;

    int Diplomats() const { return 2 + (rank == 0 ? 1 : 0) + (int)mods.diplomats; }
};

// ---------------------------------------------------------------------------
struct Province {
    ProvinceId id = kNone;
    std::string name;
    bool sea = false;
    float cityX = 0, cityY = 0;     // city location (map pixels)
    float cx = 0, cy = 0;           // centroid
    int minX = 0, minY = 0, maxX = 0, maxY = 0;
    int pixels = 0;
    std::vector<ProvinceId> neighbors;
    bool coastal = false;

    CountryId owner = kNone, controller = kNone;
    std::vector<CountryId> cores;
    Terrain terrain = Terrain::Plains;
    int culture = 0, religion = 0;
    double population = 0;
    Good resource = Grain;
    float resAmount = 2;    // deposit size of the province's resource
    int fort = 0;
    float devastation = 0;
    float siegeProgress = 0;
    CountryId siegeBy = kNone;

    bool HasCore(CountryId c) const;
};

struct Relation {
    float opinion = 0;        // dynamic part (decays)
    bool alliance = false, nap = false, trade = false, rival = false;
    bool embargo = false;     // [a][b]: a embargoes b
    bool access = false;      // [a][b]: a grants b military access
    bool guarantee = false;   // [a][b]: a guarantees b
    int truceUntil = 0;       // date serial
};

enum class WarGoal : uint8_t { Conquest, Puppet, Humiliate, Embargo, Liberate };
const char* WarGoalName(WarGoal g);

struct War {
    int id = kNone;
    std::string name;
    std::vector<CountryId> attackers, defenders;
    WarGoal goal = WarGoal::Conquest;
    CountryId goalTarget = kNone;
    ProvinceId goalProvince = kNone;
    Date start;
    double battleScore = 0;   // attacker perspective, -40..40
    double casualties[2] = {0, 0};
    bool active = true;
    int lastAIOffer = 0;      // date serial of last AI peace offer (anti-spam)

    bool OnSide(CountryId c, int side) const;
    int SideOf(CountryId c) const;  // 0 attacker, 1 defender, -1 none
    CountryId Leader(int side) const { auto& v = side == 0 ? attackers : defenders; return v.empty() ? kNone : v.front(); }
};

// --- battles ---------------------------------------------------------------
enum class BattlePhase : uint8_t { Skirmish, Fire, Shock };
struct RegRef {
    ArmyId army = kNone;
    int index = -1;
};
struct BattleSide {
    std::vector<ArmyId> armies;
    std::vector<RegRef> front, back, reserve;   // recomputed each phase
    float startStrength = 0, losses = 0;
    float dice = 5;
    GeneralId general = kNone;
    CountryId leader = kNone;
};
struct Battle {
    int id = kNone;
    ProvinceId province = kNone;
    BattleSide side[2];  // 0 = attacker (arriving), 1 = defender
    int day = 0;
    int phaseTick = 0;
    BattlePhase phase = BattlePhase::Skirmish;
    int width = 30;
    bool active = true;
    int winner = -1;
    int warId = kNone;
    float lastDamage[2] = {0, 0};
    std::vector<std::string> log;
};

// --- peace ------------------------------------------------------------------
enum class TermType : uint8_t { Province, Puppet, Release, Reparations, Humiliate, Embargo, BreakAlliances, AnnexAll };
struct PeaceTerm {
    TermType type;
    int target = kNone;  // province id / country id depending on type
};
struct PeaceOffer {
    int warId = kNone;
    CountryId from = kNone, to = kNone;  // from = winner side making demands (or giving)
    bool fromIsWinner = true;           // demands made by 'from' on 'to'
    std::vector<PeaceTerm> terms;
};

// --- messages / popups -----------------------------------------------------
enum class MsgType : uint8_t { Info, War, Battle, Diplomacy, Economy, Research, Event };
struct Message {
    Date date;
    MsgType type = MsgType::Info;
    std::string text;
    ProvinceId focus = kNone;
};
struct Popup {
    std::string title, text;
    std::vector<std::string> options;
    std::function<void(int)> onChoice;
    ProvinceId focus = kNone;
};

struct Reparation {
    CountryId from = kNone, to = kNone;
    double perMonth = 0;
    int monthsLeft = 0;
};

struct ScriptedEvent {
    Date date;
    std::string id, title, text;
    std::string json;  // remainder parsed lazily
    bool fired = false;
};

// ---------------------------------------------------------------------------
struct MapData {
    int width = 0, height = 0;
    std::vector<uint16_t> ids;   // per pixel province id or 0xFFFF
    std::vector<uint8_t> kind;   // 0 land 1 sea 2 waste
    int landCount = 0, seaCount = 0;
    double pxPerLon = 1, pxPerLat = 1, lon0 = 0, lat0 = 0;
    int At(int x, int y) const {
        if (x < 0 || y < 0 || x >= width || y >= height) return 0xFFFF;
        return ids[(size_t)y * width + x];
    }
};

struct ScenarioInfo {
    std::string id, name, description;
    Date start;
};

// ---------------------------------------------------------------------------
class World {
public:
    // data
    std::string dataDir;
    MapData map;
    std::vector<Province> provinces;
    std::vector<Country> countries;
    std::vector<Culture> cultures;
    std::vector<Religion> religions;
    std::vector<TerrainInfo> terrains;
    GoodInfo goods[GoodCount];
    std::vector<UnitType> unitTypes;
    std::vector<Tech> techs;
    std::vector<General> generals;
    std::vector<Army> armies;
    std::vector<Battle> battles;
    std::vector<War> wars;
    std::vector<Relation> relations;  // n*n
    std::vector<uint8_t> warMatrix;   // n*n cache: at war?
    std::vector<Message> messages;
    std::deque<Popup> popups;
    std::vector<ScriptedEvent> events;
    std::vector<Reparation> reparations;
    std::vector<std::pair<ProvinceId, ProvinceId>> straits;
    std::unordered_map<std::string, std::vector<std::string>> namePoolFirst, namePoolLast;
    std::string scenarioName, scenarioDesc;

    Date date;
    CountryId player = kNone;
    std::mt19937 rng{1805};
    int dayCounter = 0;
    bool observerMode = false;   // no player country (AI vs AI)
    std::function<void(ProvinceId)> onOwnershipChanged;  // renderer hook
    int ownershipVersion = 0;
    int reinforcementsJoined = 0;   // statistics: armies that joined battles in progress

    // --- loading (World_Load.cpp)
    bool Load(const std::string& dir, const std::string& scenarioId, std::string& error);
    static std::vector<ScenarioInfo> ListScenarios(const std::string& dir);
    std::string scenarioIdLoaded;

    // --- lookup helpers
    int CountryByTag(const std::string& tag) const;
    int ProvinceByName(const std::string& name) const;
    int CultureById(const std::string& id) const;
    int UnitTypeById(const std::string& id) const;
    int TechById(const std::string& id) const;
    Relation& Rel(CountryId a, CountryId b) { return relations[(size_t)a * countries.size() + b]; }
    const Relation& Rel(CountryId a, CountryId b) const { return relations[(size_t)a * countries.size() + b]; }
    float RandF() { return std::uniform_real_distribution<float>(0.f, 1.f)(rng); }
    int RandI(int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); }
    void Log(MsgType t, const std::string& text, ProvinceId focus = kNone);
    bool PlayerInvolved(CountryId a, CountryId b = kNone) const { return !observerMode && (a == player || b == player); }

    // --- time (World_Sim.cpp)
    void AdvanceDay();
    void MonthlyUpdate();
    void YearlyUpdate();
    void RecomputeModifiers(Country& c);
    void ProcessEvents();
    void ApplyEventEffects(const std::string& json);

    // --- economy & population (World_Economy.cpp)
    void UpdateEconomy();
    void UpdatePopulation();
    void UpdateResearch(Country& c);
    void UpdateMarket();
    double ProvinceTax(const Province& p, const Country& c) const;
    double ProvinceValue(ProvinceId p) const;
    double CountryValue(CountryId c) const;
    double ArmyUpkeep(const Country& c) const;
    bool IsAcceptedCulture(const Country& c, int culture) const;
    void RecalcCountryTotals();
    int CountryProvinceCount(CountryId c) const;
    double MilitaryStrength(CountryId c) const;
    double Score(CountryId c) const;
    bool CanResearch(const Country& c, int tech) const;

    // --- military (World_Military.cpp)
    bool CanRecruit(const Country& c, int unitType, ProvinceId where, std::string* why = nullptr) const;
    bool Recruit(CountryId c, int unitType, ProvinceId where, ArmyId targetArmy = kNone);
    void CancelRecruit(CountryId c, size_t queueIndex);          // refunds the men, equipment and 75% of the gold
    void SendToArmy(ArmyId detachment, ArmyId target);           // detachment marches to the army and merges
    void UpdateDetachments();
    // own provinces sorted by marching days to the army (where new regiments for it should be raised)
    std::vector<std::pair<ProvinceId, float>> RecruitProvincesFor(ArmyId target) const;
    void UpdateRecruitment(Country& c);
    ArmyId CreateArmy(CountryId owner, ProvinceId where, const std::string& name);
    std::string NextArmyName(CountryId owner) const;
    bool MoveArmy(ArmyId a, ProvinceId target);
    std::vector<ProvinceId> FindPath(CountryId who, ProvinceId from, ProvinceId to) const;
    bool CanEnter(CountryId who, ProvinceId p) const;
    float EdgeKm(ProvinceId a, ProvinceId b) const;
    bool IsStrait(ProvinceId a, ProvinceId b) const;
    bool CanCrossStrait(CountryId who) const;
    float ArmySpeed(const Army& a) const;
    int ArmyIdealSize(const Army& a) const;      // men before size penalties start
    float ArmySizeSpeedMult(const Army& a) const;
    float ArmySizeSupplyMult(const Army& a) const;
    Season SeasonAt(ProvinceId p) const;
    const char* SeasonName() const;
    float ProvinceLat(const Province& p) const { return (float)(map.lat0 - p.cityY / map.pxPerLat); }
    float ProvinceLon(const Province& p) const { return (float)(map.lon0 + p.cityX / map.pxPerLon); }
    void RecordLosses(CountryId c, double men);
    bool SetConscriptionLaw(CountryId c, int law, std::string* why = nullptr);
    bool CanChangeLaw(const Country& c, int law, std::string* why = nullptr) const;
    double EconPenalty(const Country& c) const { return kLaws[c.conscriptionLaw].econPenalty; }
    bool BuildFactory(CountryId c, std::string* why = nullptr);
    double FactoryCost(const Country& c) const { return 120.0 + c.factories * 4.0; }
    void AutoAssignLines(Country& c);
    void UpdateResources();
    bool CanTrade(CountryId a, CountryId b) const;
    void UpdateArmies();
    void UpdateSieges();
    void UpdateSupply();
    void MergeArmies(ArmyId into, ArmyId from);
    ArmyId SplitArmy(ArmyId a, const std::vector<int>& regimentIndices);
    void TransferRegiments(ArmyId from, ArmyId to, const std::vector<int>& regimentIndices);
    bool AssignGeneral(GeneralId g, ArmyId a);
    void UnassignGeneral(GeneralId g);
    bool PromoteGeneral(GeneralId g, std::string* why = nullptr);
    GeneralId HireGeneral(CountryId c, bool free = false);
    int FieldMarshalLimit(const Country& c) const { return c.rank == 0 ? 3 : (c.rank == 1 ? 2 : 1); }
    int FieldMarshalCount(CountryId c) const;
    double ArmyStrength(const Army& a) const;   // combat power estimate
    int ArmyMen(const Army& a) const;
    float ArmyMorale(const Army& a) const;
    void DisbandArmy(ArmyId a);
    void RemoveDeadArmies();
    void ReinforceArmies();
    std::vector<ArmyId> ArmiesAt(ProvinceId p) const;
    bool Hostile(CountryId a, CountryId b) const;   // at war with each other
    void SetController(ProvinceId p, CountryId c);
    void RelocateForeignArmies();

    // --- battles (World_Battle.cpp)
    void StartOrJoinBattle(ArmyId arriving, ProvinceId where);
    // which side of battle b country c fights on (-1: neither). With needsWar given, allies of a side that are not
    // yet in the war are offered that side too (*needsWar = true: joining means joining the war).
    int BattleSideFor(CountryId c, const Battle& b, bool* needsWar = nullptr) const;
    // can army a reinforce battle battleId? Returns the side (-1 if not) and the days needed to get there.
    int CanJoinBattle(ArmyId a, int battleId, float* etaDays = nullptr, bool* needsWar = nullptr, std::string* why = nullptr) const;
    // joins at once if the army stands in the province, otherwise marches there (and joins the war if needed)
    bool JoinBattle(ArmyId a, int battleId, std::string* why = nullptr);
    float EstimateTravelDays(const Army& a, ProvinceId target) const;
    void NotifyAlliedBattle(const Battle& b);
    void UpdateBattles();
    void BattleTick(Battle& b);
    void EndBattle(Battle& b, int winnerSide);
    void ArrangeLines(Battle& b, int side);
    Regiment* RegAt(const RegRef& r);
    float SideMorale(const Battle& b, int side);
    float SideStrength(const Battle& b, int side);
    ProvinceId FindRetreat(const Army& a, ProvinceId from) const;

    // --- diplomacy (World_Diplomacy.cpp)
    void RebuildWarMatrix();
    float Opinion(CountryId a, CountryId b) const;    // a's opinion of b
    std::vector<std::pair<std::string, float>> OpinionBreakdown(CountryId a, CountryId b) const;
    bool AtWar(CountryId a, CountryId b) const;
    bool AtWarAny(CountryId a) const;
    War* WarBetween(CountryId a, CountryId b);
    bool Allied(CountryId a, CountryId b) const;
    bool IsSubjectOf(CountryId sub, CountryId over) const;
    bool HasTruce(CountryId a, CountryId b) const;
    std::vector<CountryId> Subjects(CountryId c) const;
    bool HasAccess(CountryId who, CountryId owner) const;
    // actions; return accepted
    struct Evaluation { bool accept = false; float score = 0; std::vector<std::pair<std::string, float>> reasons; };
    Evaluation EvaluateAlliance(CountryId from, CountryId to) const;
    Evaluation EvaluateNAP(CountryId from, CountryId to) const;
    Evaluation EvaluateAccess(CountryId from, CountryId to) const;
    Evaluation EvaluateTrade(CountryId from, CountryId to) const;
    Evaluation EvaluateCallToArms(CountryId caller, CountryId ally, const War& w) const;
    Evaluation EvaluatePeace(const PeaceOffer& o) const;
    bool ProposeAlliance(CountryId from, CountryId to);
    bool ProposeNAP(CountryId from, CountryId to);
    bool RequestAccess(CountryId from, CountryId to);
    bool ProposeTrade(CountryId from, CountryId to);
    void BreakAlliance(CountryId a, CountryId b);
    void SetEmbargo(CountryId a, CountryId b, bool on);
    void SetGuarantee(CountryId a, CountryId b, bool on);
    void SendGift(CountryId from, CountryId to, double amount);
    bool StartImproveRelations(CountryId from, CountryId to);
    void StopImproveRelations(CountryId from, CountryId to);
    bool CanDeclareWar(CountryId a, CountryId b, std::string* why = nullptr) const;
    bool HasClaim(CountryId a, CountryId b) const;
    int DeclareWar(CountryId a, CountryId b, WarGoal goal, ProvinceId goalProvince = kNone, const std::string& name = "");
    void JoinWar(War& w, CountryId c, int side);
    void CallAllies(War& w, int side);
    void LeaveWar(War& w, CountryId c);
    double WarScore(const War& w) const;   // attacker perspective -100..100
    double WarScoreFor(const War& w, CountryId c) const;
    double OccupationScore(const War& w, int side) const;
    double TermCost(const PeaceOffer& o, const PeaceTerm& t) const;
    double OfferCost(const PeaceOffer& o) const;
    void ApplyPeace(const PeaceOffer& o);
    void EndWar(War& w);
    void TransferProvince(ProvinceId p, CountryId to);
    void MakePuppet(CountryId sub, CountryId over);
    void ReleasePuppet(CountryId sub);
    void AnnexCountry(CountryId c, CountryId by);
    void KillCountry(CountryId c);
    std::vector<CountryId> Releasables(CountryId from) const;
    void ReleaseNation(CountryId nation, CountryId from, CountryId overlord);
    void UpdateDiplomacyMonthly();
    void CheckCountryDeaths();
    std::vector<CountryId> Neighbors(CountryId c) const;

    // --- AI (World_AI.cpp)
    void AIUpdateDaily();
    void AIUpdateMonthly(Country& c);
    void AIMilitary(Country& c);
    void AIRecruit(Country& c);
    void AIOrganizeArmies(Country& c);
    void AIDiplomacy(Country& c);
    void AIPeace(Country& c);
    void AIWarDeclaration(Country& c);
    bool AIHandleCallToArms(CountryId caller, CountryId ally, War& w);
    PeaceOffer AIBuildPeaceOffer(const War& w, CountryId winner, CountryId loser, double score) const;
};

}  // namespace fh
