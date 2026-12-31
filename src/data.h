// What the job is made of: stations, uniforms, cars, weapons, ranks and shops. Included once, inside the plugin's namespace.

// Uniforms: the police models they come from, male and female (0: the department has none).
struct Crew { const char* name; uint64_t model[2]; };
const Crew kCrews[] = {
    {"Vice City Patrol", {0x905A787467808668ull, 0xD7514B926F90F07Dull}},
    {"Vice City Bike Unit", {0xB16CFC6294DBBBDCull, 0xDFF477347FAC5072ull}},
    {"Vice Beach Patrol", {0x94158A5F6B0C450Aull, 0x1A9F44711FCC6BCEull}},
    {"Vice Beach Patrol, alternate", {0x0BAF7D0D002F6FFEull, 0x104FC936332E200Bull}},
    {"Vice Beach Bike Unit", {0x7B01DF1013D9F4D7ull, 0xEF6B3FFB9C2FC569ull}},
    {"Vice Beach Shore Patrol", {0x5E3EA50245DD7619ull, 0xF9F15F93B83EE75Dull}},
    {"Vice-Dale Patrol", {0x201899B2A249F0FCull, 0x1DBEF8DDE258D670ull}},
    {"Vice-Dale Bike Unit", {0x72C8F87830F72363ull, 0x83D0A21E7FFBCD25ull}},
    {"Vice-Dale Airport", {0x0919D05FDCAF3819ull, 0x8D0AB576048238D2ull}},
    {"Hamlet Patrol", {0x14D45C85EF35F23Eull, 0xCD6DE0990EEE91C2ull}},
    {"Hamlet Patrol, alternate", {0xEAF0F93068C22048ull, 0x2B13D818F3E5E50Dull}},
    {"Port Gellhorn Patrol", {0xABF1E9208E7F21EAull, 0x21ADA89B44B3B02Cull}},
    {"Port Gellhorn Patrol, alternate", {0x9A48388B0AD1E29Full, 0x420981563ABB7F00ull}},
    {"Ambrosia Patrol", {0xFB38739E1536B27Full, 0xE0D227A44387B3E9ull}},
    {"Leonard Sheriff", {0xB626FC185E068812ull, 0x51E85DCDE2E476A1ull}},
    {"Leonard Sheriff, alternate", {0x95B5EA049863CC93ull, 0xC3710A826B814AD4ull}},
    {"Kelly County Patrol", {0x5F3CE8B799B5FDBDull, 0x3B070EE77EACCE7Eull}},
    {"Kelly County Patrol, alternate", {0x291D791AC94A7815ull, 0xCD43F95909C75EBEull}},
    {"Key Lento Patrol", {0x48FA43A3052A9F80ull, 0x36CB5213A45139F9ull}},
    {"Belville Patrol", {0xD958FF6A147A4DFCull, 0x6B3726AE056E0A24ull}},
    {"Capri Patrol", {0x350EEC4E368CD615ull, 0x9FE46B49F4D9A5EAull}},
};
constexpr int kCrewCount = int(std::size(kCrews)), kDefaultCrew = 0;

// Where a station's front desk is, where its patrol cars come out (the way they face in radians), its name on the map (one
// of the game's own labels, 0 for none) and its uniform. Positions as measured in the game by Leonida Dispatch's authors.
struct Station { const char* name; float x, y, z; float cx, cy, cz, ch; uint32_t label; int crew; };
const Station kStations[] = {
    {"Vice City PD", -1258.06f, -1411.74f, 5.77f, -1276.37f, -1424.07f, 3.74f, 0.984f, 0x6F84BD46u, 0},
    {"Vice Beach PD", 1365.71f, 2570.95f, 2.76f, 1361.40f, 2560.93f, 2.64f, 0.838f, 0x0BFA5526u, 2},
    {"Vice-Dale PD", -789.94f, 805.98f, 5.73f, -776.15f, 835.47f, 3.77f, 4.901f, 0x1AFC6C9Au, 6},
    {"Hamlet PD", -2662.40f, -3541.31f, 10.45f, -2674.47f, -3549.92f, 8.74f, 3.035f, 0x1A2BB80Fu, 9},
    {"Watson Bay PD", -4980.97f, -3367.13f, 4.10f, -5015.88f, -3376.81f, 3.32f, -2.391f, 0x2679067Bu, 0},
    {"Mariana County Sheriff", -3979.07f, -2426.96f, 26.52f, -3960.81f, -2442.65f, 25.79f, -0.401f, 0x998B0A34u, 14},
    {"Key Lento PD", -2770.49f, -6238.07f, 3.83f, -2744.37f, -6239.94f, 4.07f, -2.306f, 0x89928CB0u, 18},
    {"Southwind Coast Guard", -6233.28f, -6804.36f, 3.03f, -6256.46f, -6814.08f, 3.05f, 0.349f, 0xFD6F399Du, 16},
    {"Capri PD", -7016.44f, 198.65f, 9.41f, -7008.84f, 198.59f, 9.46f, 3.462f, 0x293960CFu, 20},
    {"Port Gellhorn PD", -6223.21f, 3121.08f, 6.24f, -6228.29f, 3090.63f, 6.24f, 3.394f, 0xBBCE07EBu, 11},
    {"Ambrosia PD", -2829.43f, 4280.30f, 23.83f, -2816.77f, 4264.58f, 23.63f, 3.648f, 0x6D169DCEu, 13},
    {"Leonard County Sheriff", 144.16f, 4118.10f, 4.77f, 149.27f, 4105.75f, 4.51f, 5.167f, 0x49D69AD9u, 14},
    {"Leonida Highway Patrol", -2528.60f, 7932.30f, 25.18f, -2525.13f, 7921.46f, 25.09f, 5.021f, 0xD3BDF462u, 16},
};
constexpr int kStationCount = int(std::size(kStations));

struct Rank { int calls; const char* name; };
// Finished calls it takes. One is about 8 minutes of patrol (measured in play), so the top is some 65 hours away.
const Rank kRanks[] = {{0, "Cadet"}, {3, "Officer"}, {15, "Senior Officer"}, {35, "Corporal"}, {65, "Sergeant"}, {110, "Lieutenant"}, {170, "Captain"},
                       {250, "Major"}, {350, "Deputy Chief"}, {500, "Chief of Police"}};
constexpr int kRankCount = int(std::size(kRanks));
constexpr int kSwatRank = 1;  // who may call the SWAT team

// Patrol cars: the game's own police versions ("presets") of each model. Ids from the game's files as VISE lists them (MIT).
struct Car { const char* name; const char* kind; uint64_t model; int rank; uint32_t looks[6]; };
const Car kCars[] = {
    {"Vapid Stanier G2", "Sedan", 0xBF0A70C52349C98Full, 0, {0x8BDE041Cu, 0x2CA274DEu, 0x7F8AE636u, 0xD75192A7u}},
    {"Bravado Buffalo Classic", "Muscle", 0x4A107770FE63D53Aull, 0, {0x1FD2CC6Cu}},
    {"Vapid Montagne", "SUV", 0xAB8A9425D879B1C4ull, 0, {0x38332F67u, 0x9C9F68DEu}},
    {"Declasse Granger", "SUV", 0x1226EFAFEE3CCE80ull, 0, {0xF6263CCAu}},
    {"Bravado Buffalo", "Muscle", 0x006FB8715D528CAEull, 1, {0x845C4327u, 0x84F29776u, 0x6FCFC207u}},
    {"Vapid Lowline", "Lowrider", 0xE72C86983FEF4C16ull, 1, {0x25A217E7u, 0xFEB8CA15u, 0xF8C7DE61u, 0xA8CE1EF9u, 0x8FAD92A8u, 0xAA183385u}},
    {"Dundreary Landstalker XL", "SUV", 0x0969E976D376E60Bull, 1, {0x82D4A58Cu}},
    {"Declasse Granger 3600LX", "SUV", 0xEAA63C6E490A96D5ull, 1, {0x09BB8533u}},
    {"Dinka Verus", "Off-road", 0x4B82320CC5293143ull, 1, {0xB129588Au}},
    {"Bravado Bison 1800", "Pickup", 0x090032E09079F6FEull, 2, {0x272B583Fu, 0x916E4C03u, 0x2F56BEA2u}},
    {"Mer-Can Blast", "Off-road", 0xFDA9BEA1D416F987ull, 2, {0x825481B7u}},
    {"Bravado Gauntlet Hellfire", "Muscle", 0x1E4C5B339626C217ull, 3, {0x087D0BC4u, 0x829DF565u}},
    {"Pegassi Tempesta", "Super", 0xC5DFEB180225A12Aull, 4, {0xAA5C6802u}},
    {"Invetero Coquette D10", "Sports", 0x96F79E5E3405B7E9ull, 5, {0x5E3E0034u, 0xA5088879u}},
};
constexpr int kCarCount = int(std::size(kCars));
int looksIn(const Car& c) { int n = 0; while (n < int(std::size(c.looks)) && c.looks[n]) ++n; return n; }

struct Gun { const char* name; const char* kind; uint32_t key; int ammo; int rank; bool item; bool standard; };  // item: given as an inventory item
const Gun kGuns[] = {
    {"Klose K17", "Sidearm", 0x5875B5DCu, 120, 0, false, true},
    {"Coil Shocker", "Stun gun", 0xF591E1D5u, 20, 0, true, true},
    {"Baton", "Melee", 0x304358EDu, 0, 0, false, true},
    {"Girardi AZ1200", "Shotgun", 0x2E40179Cu, 60, 1, false, false},
    {"Vom Feuer VF5", "Submachine gun", 0x9B877501u, 180, 2, false, false},
    {"Duke 556", "Rifle", 0x298D4E30u, 180, 3, false, false},
};
constexpr int kGunCount = int(std::size(kGuns));
constexpr uint32_t kUnarmed = 0x5595784Fu, kPistol = 0x5875B5DCu;

struct Store { float x, y; const char* name; const char* area; const char* voice; };
const Store kStores[] = {
#include "stores.inc"
};

// Passers-by used as suspects (no story characters). From the EMS mod's list.
const uint64_t kSuspects[] = {
    0x6F4A92E77592F563ull, 0x359C45C3DC9C9E9Cull, 0x1DAA0FB76A94FC2Cull, 0x2BCA866CE8670F3Eull, 0xCDE2077F65E4A194ull,
    0x34AC974D6DDD663Eull, 0x96826311FB061B98ull, 0x9824348C99DA94E6ull, 0x09F52475B7518AE5ull, 0xB18C7DFA250214B5ull,
};

struct VoiceLine { const char* id; const char* text; const char* who = nullptr; };  // who: for the subtitle; none is dispatch
const VoiceLine kVoice[] = {
#include "voice.inc"
};
const VoiceLine kReplies[] = {  // other officers, about the player's own work
#include "replies.inc"
};
struct TalkLine { int talk; bool after; VoiceLine line; };  // after: follows up on the talk before it
const TalkLine kTalk[] = {  // other officers, about everything else
#include "chatter.inc"
};

struct Settings {
    int menuKey = VK_F6;
    bool padCombo = true;      // LB + d-pad right opens the menu
    bool autoCall = true, protect = true, autoUniform = true, autoGuns = true, hud = true, subtitles = true, blips = true, unlocked = false, reader = true;
    int distance = 1;          // index into kRanges
    int pay = 1;               // index into kPayMults
    int radio = 3, sound = 2;  // indexes into kVolumes
    int chatter = 3;           // index into kChatter
    int uniform = -1;          // index into kCrews; -1 is the station's own
    int look[2] = {0, 0};      // index into U.looks, for each lead
    int guns = 0;              // a bit for each of kGuns; set from `standard` when the file has none
    int car = 0, livery = 0;   // the last one taken
    bool right = false;        // which side the menu is on
    int size = 100;            // the menu's, in percent
    bool street = true;        // things happen on patrol without a call
    bool access = true;        // police gates open, police cars are unlocked
    bool radar = true, partner = false;  // the speed of the car ahead; a partner at every shift
} S;
struct Career { int calls = 0, arrests = 0, lost = 0, down = 0, stops = 0, tickets = 0, warnings = 0, complaints = 0; long long earned = 0; int solved = 0, served = 0, delivered = 0; } C;
Career g_shift;  // the record when the shift began

struct Range { const char* name; float lo, hi; };
const Range kRanges[] = {{"Close", 200, 1000}, {"Normal", 400, 2200}, {"Far", 1200, 5000}};
const float kPayMults[] = {0.5f, 1, 2, 5};
const float kVolumes[] = {0, 0.3f, 0.6f, 1.0f};
const char* const kVolumeNames[] = {"Off", "Low", "Medium", "High"};
const float kChatter[] = {0, 0.13f, 0.27f, 0.5f};  // the other officers, next to dispatch
const char* const kChatterNames[] = {"Off", "Really quiet", "Quiet", "Normal"};
int g_stationCrew = kDefaultCrew;  // the uniform of the station the player signed on at
