// Kerosene - Story Status: Jason and Lucia's relationship and their criminal profiles, read and held.
//
// Ported to C++ from worldsmith by worldsmithh and the worldsmith contributors (GPL-3.0-or-later,
// https://github.com/worldsmithh/WorldSmithTrainerVI, core/src/character.rs). The natives, the relationship
// state keys, the bound and flow-flag keys, the criminal-profile levels and the search that walks the score
// into a level's band are worldsmith's. See NOTICE.md: anything taken from here must keep crediting
// "worldsmith by worldsmithh". Because of that code, this file and the build that contains it are
// GPL-3.0-or-later (LICENSE); Kerosene's own code stays under its MIT notice (LICENSE-MIT).
//
// Both are held the way worldsmith holds them: the game's story scripts move these values, so a held value
// is put back every half second, and "The game decides" puts back the value from before you held it.
#include "kerosene.h"

namespace story {
namespace {

// ---- Relationship (one value the two of them share) ----
const char* const kBondStates[4] = {"Running on Empty", "Not So Hot", "Crazy in Love", "Hot Together"};
constexpr uint32_t kBondStateKeys[4] = {0x2948DE57u, 0x8D39A637u, 0x7B63028Au, 0xF1ACEF1Cu};  // each state's threshold stat
int g_bond = 0;               // menu index: 0 = the game decides, 1..4 = held at kBondStates[i - 1]
int g_bondWas = 0;            // g_bond as last applied
bool g_haveBondOrig = false;
float g_bondOrig = 0.f;       // the value before it was first held

int relStat(uint32_t key) { return PLAYER::_0x3BD829C2732F126A(int(key)); }   // relationship stat (int)
bool flowFlag(uint32_t name) { return _UNNAMED::_0xD0D3FDB70A5FEE95(Hash(name)) != FALSE; }
float bondValue() { return PLAYER::_0x90E741FD01D39097(); }
int bondState() { return int(uint32_t(PLAYER::_0x079CC8ACD422F8FD()) % 4); }

std::string bondLabel() {
    if (PLAYER::_0xD91F18C8268DCF73()) return "Breakdown";
    const int s = bondState();
    if (s == 1 && flowFlag(util::joaat("flowchapter1complete"))) return "Partners in Crime";
    return kBondStates[s];
}

void forceBond(int s) {
    _UNNAMED::_0x1801667A89FC9FD1();  // clear the upper bound
    _UNNAMED::_0x415CCE4D7FD22084();  // clear the lower bound
    PLAYER::_0xE511D254B392363D(relStat(kBondStateKeys[s]), 0);  // the level at the state's threshold
    PLAYER::_0x3F29BC097139E9E0(s);                               // and the state itself
}

// Hand the relationship back to the story: its bounds as the story has them, and the state its value is in.
void releaseBond() {
    if (!flowFlag(0xF5E93497u) && !flowFlag(0xFE86C6B5u)) PLAYER::_0xB73A05ABFF4ED420(relStat(0x6C5A40F2u));
    if (!flowFlag(util::joaat("flowchapter2complete"))) PLAYER::_0x2A5FB5EBF1CD7145(relStat(0x403BB5C0u));
    const float v = bondValue();
    int s = 0;
    for (int k = 1; k < 4; ++k)
        if (v >= float(relStat(kBondStateKeys[k]))) ++s;
    PLAYER::_0x3F29BC097139E9E0(s);
}

void bondChanged() {
    const int was = g_bondWas;
    g_bondWas = g_bond;
    if (g_bond != 0 && was == 0) { g_bondOrig = bondValue(); g_haveBondOrig = true; }
    if (g_bond == 0) {
        if (was != 0) {
            if (g_haveBondOrig) {
                _UNNAMED::_0x1801667A89FC9FD1();
                _UNNAMED::_0x415CCE4D7FD22084();
                PLAYER::_0xE511D254B392363D(int(std::lround(g_bondOrig)), 0);
                g_haveBondOrig = false;
            }
            releaseBond();
        }
        util::notify("Relationship: the game decides (%s)", bondLabel().c_str());
        return;
    }
    forceBond(g_bond - 1);
    util::notify("Relationship held at %s (reads %s)", kBondStates[g_bond - 1], bondLabel().c_str());
}

// ---- Criminal profile (one per character) ----
constexpr uint32_t kLeads[2] = {0x257E5BACu, 0x2FE5AF54u};  // joaat("jason"), joaat("lucia")
const char* const kLeadNames[2] = {"Jason", "Lucia"};
const char* const kTempers[4] = {"Psycho", "Violent", "Hardened", "Professional"};
constexpr int kLevels[4] = {2, 4, 5, 7};          // the game's level number for each of kTempers
float g_target[4] = {-86.f, -56.f, -26.f, 4.f};   // a score inside each level's band, refined as the search finds them
int g_temper[2] = {0, 0};                         // menu index per character: 0 = the game decides
struct Orig { bool have = false; float value = 0.f; int condition = 0; };
Orig g_temperOrig[2];

float tValue(uint32_t ch) { return PLAYER::_0xDBC5FD94E329B1B7(int(ch)); }
void tSetValue(uint32_t ch, float v) { PLAYER::_0x4FA3A918D3A62600(Hash(ch), v); }
int tLevel(uint32_t ch) { return PLAYER::_0x6FD083FFCF8D1155(Hash(ch)); }
int tCondition(uint32_t ch) { return PLAYER::_0x8E7E5529D775CC9F(int(ch)); }  // 3 = Irredeemable, 1 or 2 = cracked
void tSetCondition(uint32_t ch, int c) { PLAYER::_0xB99BA0E3611EFFBB(int(ch), c); }

int levelIndex(int lv) {
    for (int k = 0; k < 4; ++k)
        if (kLevels[k] == lv) return k;
    return -1;
}

std::string temperLabel(int c) {
    const uint32_t ch = kLeads[c];
    const int cond = tCondition(ch);
    if (cond == 3) return "Irredeemable";
    if (cond == 1 || cond == 2) return "Psycho (cracked)";
    const int k = levelIndex(tLevel(ch));
    return k < 0 ? "none" : kTempers[k];
}

// Walk the score in steps of 10 until the game reads the wanted level, and remember where it landed.
int forceTemper(int c, int k) {
    const uint32_t ch = kLeads[c];
    if (tCondition(ch) != 0) tSetCondition(ch, 0);
    float v = g_target[k];
    int lv = 6;
    for (int i = 0; i < 60; ++i) {
        tSetValue(ch, v);
        lv = tLevel(ch);
        const int r = levelIndex(lv);
        if (r == k) { g_target[k] = v; break; }
        if (r < 0) break;
        v += r > k ? -10.f : 10.f;
    }
    return lv;
}

void temperChanged(int c) {
    const uint32_t ch = kLeads[c];
    const int k = g_temper[c];
    if (k == 0) {
        if (g_temperOrig[c].have) {
            tSetValue(ch, g_temperOrig[c].value);
            tSetCondition(ch, g_temperOrig[c].condition);
            g_temperOrig[c].have = false;
        }
        util::notify("%s: the game decides (%s)", kLeadNames[c], temperLabel(c).c_str());
        return;
    }
    if (!g_temperOrig[c].have) g_temperOrig[c] = Orig{true, tValue(ch), tCondition(ch)};
    const int lv = forceTemper(c, k - 1);
    util::notify("%s: %s held (level %d, score %.0f)", kLeadNames[c], kTempers[k - 1], lv, tValue(ch));
}

std::vector<std::string> options(const char* const* names, int n) {
    std::vector<std::string> v{"The game decides"};
    for (int i = 0; i < n; ++i) v.push_back(names[i]);
    return v;
}

double g_next = 0;
}  // namespace

int buildMenu() {
    const int id = ui::create("Story Status", "story");
    ui::get(id)
        .info("Relationship", "Jason and Lucia's relationship as the game reads it now, and its value.", [] {
            return util::fmt("%s (%.0f)", bondLabel().c_str(), bondValue());
        }).exp()
        .list("Hold Relationship", &g_bond, options(kBondStates, 4),
              "Puts the relationship at this state and keeps it there, whatever the story does (re-applied every half second). "
              "The game decides gives it back to the story at the value it had before. From worldsmith by worldsmithh.",
              [] { bondChanged(); }).exp();
    for (int c = 0; c < 2; ++c) {
        ui::get(id)
            .info(util::fmt("%s's Criminal Profile", kLeadNames[c]), "The tier the law knows this character by, and the score behind it.", [c] {
                return util::fmt("%s (%.0f)", temperLabel(c).c_str(), tValue(kLeads[c]));
            }).exp()
            .list(util::fmt("Hold %s's Profile", kLeadNames[c]), &g_temper[c], options(kTempers, 4),
                  "Sets this character's criminal profile to the tier and keeps it there (re-applied every half second); also lifts "
                  "Irredeemable. The game decides puts back the score from before. From worldsmith by worldsmithh.",
                  [c] { temperChanged(c); }).exp();
    }
    return id;
}

void tick(double now) {
    if (g_bond == 0 && g_temper[0] == 0 && g_temper[1] == 0) return;
    if (now < g_next) return;
    g_next = now + 0.5;
    if (g_bond > 0 && bondState() != g_bond - 1) forceBond(g_bond - 1);
    for (int c = 0; c < 2; ++c) {
        const int k = g_temper[c];
        if (k > 0 && (tLevel(kLeads[c]) != kLevels[k - 1] || tCondition(kLeads[c]) != 0)) forceTemper(c, k - 1);
    }
}

void reset() {
    if (g_bond != 0 || g_bondWas != 0) { g_bond = 0; bondChanged(); }
    for (int c = 0; c < 2; ++c)
        if (g_temper[c] != 0) { g_temper[c] = 0; temperChanged(c); }
}

}  // namespace story
