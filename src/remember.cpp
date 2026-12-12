// Kerosene-VN - Remember My Options: the cheats you switch on come back at the next game start.
//
// The fork's own version, back in place of 0.11.0's Remember Options. Settings > Remember My Options (on by default).
//   - Only rows marked for it are remembered: Menu::keep("key") on the row, or remember::keep() where the page is built
//     each time it's opened (a row made then would come too late for the start). Each is one line of settings.ini,
//     keep_<key>=<value>, written as soon as it changes.
//   - At the start the values are set back at once, right after the menus are built, and nothing else is run: each one is
//     a value its feature's own tick applies. So there's no wait, and no change code that expects the player to be there.
//   - The locks (Criminal Profile, Relationship) are the exception: they hold what the game has at that moment, so they
//     go on through remember::keepLater(), once you have been Jason or Lucia in the story for a few seconds. Until then their line
//     in settings.ini stays as it is.
//   - Lines of 0.11.0's Remember Options (remember.<page>.<row>, remember_options) are dropped at the next write.
// UI fiber only.
#include "kerosene.h"

#include <algorithm>
#include <cmath>

extern bool g_unloaded;  // main.cpp

namespace remember {
namespace {
constexpr double kSettle = 5.0;  // seconds in the game before the locks go on
constexpr double kEvery = 1.0;   // how often values changed outside the menu are looked for, and a lock is tried again

struct Kept {
    std::string key;
    bool* b = nullptr;
    int* i = nullptr;
    float* f = nullptr;
    int imin = 0, imax = 0;
    float fmin = 0, fmax = 0;
    std::function<bool()> start;  // keepLater: puts it on; false: not possible yet
    bool waiting = false;         // keepLater: on in settings.ini, not on yet
    std::string written;          // what settings.ini has
};
std::vector<Kept> g_kept;
bool g_on = true;
bool g_loaded = false;  // until load() ran, a save leaves the keep_ lines in the file alone
double g_inGameSince = -1, g_next = 0;
Ped g_lastMe;

std::string valueOf(const Kept& k) {
    if (k.b) return *k.b ? "1" : "0";
    if (k.i) return std::to_string(*k.i);
    return util::fmt("%.4f", *k.f);
}

void add(Kept k) {
    for (const Kept& o : g_kept)
        if (o.key == k.key) return;  // the same option on a second page
    g_kept.push_back(std::move(k));
}

void startWaiting(double now) {
    const bool any = std::any_of(g_kept.begin(), g_kept.end(), [](const Kept& k) { return k.waiting; });
    if (!any) return;
    const Ped p = game::me();
    // In the story as Jason or Lucia, never on the title screen: a lock put on there would hold (and then write into your
    // save) what the game has before the save is loaded.
    if (!p.valid() || game::lead() < 0 || CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) {
        g_inGameSince = -1;
        return;
    }
    if (g_inGameSince < 0 || p != g_lastMe) { g_inGameSince = now; g_lastMe = p; }
    if (now - g_inGameSince < kSettle) return;
    for (Kept& k : g_kept) {
        if (!k.waiting) continue;
        if (!*k.b && !k.start()) continue;  // tried again in a second
        k.waiting = false;
        util::log("remembered: %s is on again", k.key.c_str());
    }
}
}  // namespace

bool& enabled() { return g_on; }

void keep(const char* key, bool* b) {
    Kept k;
    k.key = key;
    k.b = b;
    add(std::move(k));
}
void keep(const char* key, int* i, int mn, int mx) {
    Kept k;
    k.key = key;
    k.i = i;
    k.imin = mn;
    k.imax = std::max(mn, mx);
    add(std::move(k));
}
void keep(const char* key, float* f, float mn, float mx) {
    Kept k;
    k.key = key;
    k.f = f;
    k.fmin = mn;
    k.fmax = std::max(mn, mx);
    add(std::move(k));
}
void keepLater(const char* key, bool* b, std::function<bool()> start) {
    Kept k;
    k.key = key;
    k.b = b;
    k.start = std::move(start);
    add(std::move(k));
}

void load() {
    util::Ini ini;
    ini.load(util::dataDir() + L"settings.ini");
    g_on = ini.geti("remember_toggles", ini.geti("remember_options", 1)) != 0;  // 0.11.0's switch, if only that was set
    g_loaded = true;
    std::string back;
    for (Kept& k : g_kept) {
        const std::string def = valueOf(k), name = "keep_" + k.key;
        if (g_on) {
            if (k.start) k.waiting = ini.geti(name, 0) != 0;
            else if (k.b) *k.b = ini.geti(name, *k.b) != 0;
            else if (k.i) *k.i = std::max(k.imin, std::min(k.imax, ini.geti(name, *k.i)));
            else {
                const float f = ini.getf(name, *k.f);
                if (std::isfinite(f)) *k.f = std::max(k.fmin, std::min(k.fmax, f));
            }
        }
        k.written = valueOf(k);
        if (k.waiting) back += " " + k.key + " (in a few seconds)";
        else if (k.written != def) back += " " + k.key + "=" + k.written;
    }
    util::log("remembered: %s;%s", g_on ? "on" : "off", back.empty() ? " nothing to bring back" : back.c_str());
}

void write(util::Ini& ini) {
    if (!g_loaded || g_unloaded) return;  // after Unload everything is off: what's in the file stays for the next start
    ini.kv.erase(std::remove_if(ini.kv.begin(), ini.kv.end(), [](const std::pair<std::string, std::string>& kv) {
        return kv.first.rfind("remember.", 0) == 0 || kv.first == "remember_options";
    }), ini.kv.end());
    ini.seti("remember_toggles", g_on ? 1 : 0);
    for (Kept& k : g_kept) {
        if (k.waiting && !*k.b) continue;  // not on yet: its line stays
        k.waiting = false;
        k.written = valueOf(k);
        ini.set("keep_" + k.key, k.written);
    }
}

void changed() {
    if (!g_loaded || g_unloaded) return;
    for (const Kept& k : g_kept)
        if (valueOf(k) != k.written) return settingsm::save();  // calls write()
}

void tick(double now) {
    if (!g_loaded || now < g_next) return;
    g_next = now + kEvery;
    startWaiting(now);
    changed();  // a value changed outside the menu
}

}  // namespace remember
