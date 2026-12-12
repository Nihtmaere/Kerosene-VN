// Kerosene-VN - Unlocks: what the game locks behind challenges, races and the story's rewards, unlocked for the shops.
//
// How the game does it (static analysis of game build 1.0.2.1, 2026-12-12; notes in research/unlocks/NOTES.md):
//   g_Unlocks (0x0A922F90) -> the unlock table: +0 u32 capacity (a power of two), +4 u32 count, +8 entries of 16 bytes
//   { u32 item, u32, u8* flags }, +28 its lock, +48 state bits. A flag byte (0x00609C10 turns the data's names into bits):
//   UF_NEW 1, UF_UNLOCKED 2, UF_VISIBLE 4, UF_PURCHASABLE 8, UF_LOOTABLE 0x10. The native 0xA690DB2A8556E584 asks for 8.
//   The first version set only 2 and 4: in game a gun then counted as unlocked and the store still showed its lock.
//   The items are the catalog's ids (g_Catalog 0x0ABB75A0: +58 entries of 0x68 bytes, id at +10, class at +18, +60 u16
//   count). A vehicle part's hash in the mod catalog (vehmods.cpp) is another number, and isn't in this table.
//   ApplyUnlock (0x0093E830): (table*, { u32 item, u8 flags, u32 }*, u32 reason). Every reward goes through it. When a save
//   loads, the game empties the table and replays every award the player holds through it, with reason 0x781E7A31, which
//   also keeps the "new" markers and messages quiet.
// So this calls ApplyUnlock for the items that are still locked, with the loading reason. No code is patched and no award
// is given: challenges, races and their progress stay as they are, and nothing of it is in the save. A load puts the
// game's own locks back, so the table is looked at again every few seconds while a switch is on.
//
// Only vehicle parts, weapons with their attachments, and wardrobe pieces are touched. The same table also holds the story's own unlocks (gadgets,
// features, shops): those are left alone. So is what belongs to a paid edition (the Ultimate Edition's shops, the
// pre-order pack): the game's own award list says which items those are (kPaidAwards), whatever edition you have.
#include "kerosene.h"

#include <algorithm>
#include <cstring>
#include <unordered_map>

#include "weapons_default.inc"

namespace unlocks {
namespace {
enum Kind : uint8_t { kParts, kWeapons, kClothes, kKinds };
const char* const kKindNames[kKinds] = {"vehicle parts", "weapons", "clothes"};
bool g_on[kKinds] = {};

constexpr uint8_t kUnlocked = 2, kVisible = 4, kPurchasable = 8, kOpen = kUnlocked | kVisible | kPurchasable;
// The catalog's classes (joaat of the names).
constexpr uint32_t kClassPart = 0x7A5E4819u, kClassWeapon = 0xE68A4A98u, kClassAttachment = 0xC38FD3EFu;  // vehiclemod, weapon, weapon_mod
constexpr int kMaxCatalog = 65535;
// The awards that lock or grant a paid edition's items, read from the game's award catalog. The wardrobe's data shows what
// they are: 370622CB locks, and 001414A1 unlocks, the Ultimate Edition shops' stock; 90EE1CD2 and 612037F0 do the same
// for a small set of 80s pieces (the pre-order pack, by its look).
constexpr uint32_t kPaidAwards[] = {0x370622CBu, 0x001414A1u, 0x90EE1CD2u, 0x612037F0u};
constexpr double kEvery = 5.0;      // seconds between looks at the table while a switch is on
constexpr size_t kPerFrame = 300;   // items changed in one frame
constexpr uint32_t kMaxTable = 1u << 18;

struct Row { uint32_t item; uint8_t flags; };
struct Job { uint32_t item; uint8_t flags; };
struct CatalogItem { uint32_t item, cls; };

std::vector<std::pair<uint32_t, uint8_t>> g_known;  // item -> Kind, sorted by item
std::vector<std::pair<uint32_t, uint32_t>> g_classes;  // every catalog item -> its class, sorted by item
std::vector<uint32_t> g_paid;                        // a paid edition's items, sorted: never touched
bool g_knownDone = false;
int g_knownTries = 0, g_paidTries = 0;
constexpr int kPaidTries = 12;                       // a look every 5 s: a minute
std::unordered_map<uint32_t, uint8_t> g_before;     // items unlocked here -> their flags before
std::vector<Job> g_jobs;
size_t g_nextJob = 0;
double g_nextLook = 0;
bool g_look = false;                                 // a switch moved: look now
bool g_told = false;                                 // the result is told once after a switch moves
int g_inTable[kKinds] = {}, g_locked[kKinds] = {};   // at the last look
bool g_looked = false;

#if defined(_WIN32) && defined(_MSC_VER)
constexpr uint32_t kImageSize = 0x0B06D000u;
constexpr uint64_t kTableRva = 0x0A922F90;
constexpr uint64_t kApplyRva = 0x0093E830;
constexpr uint64_t kCatalogRva = 0x0ABB75A0;
constexpr uint64_t kAwardsRva = 0x0ABB81F8;
constexpr uint32_t kReasonLoading = 0x781E7A31u;
const uint8_t kApplySig[] = {0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x44, 0x89, 0xC3, 0x48, 0x89, 0xD7,
                             0x48, 0x89, 0xCE, 0xE8, 0xCA, 0x00, 0x00, 0x00, 0x84, 0xC0, 0x0F, 0x85, 0x91, 0x00};
struct Change { uint32_t item; uint8_t flags; uint8_t pad[3]; uint32_t unused; };
static_assert(sizeof(Change) == 12, "the game's unlock record is 12 bytes");
using ApplyFn = void(__fastcall*)(uint64_t table, const Change* change, uint32_t reason);

uint64_t g_base = 0;
int g_state = 0;  // 0 unchecked, 1 usable, -1 not

bool pointerLike(uint64_t p) { return p >= 0x10000ull && (p >> 47) == 0; }
bool peek(uint64_t p, void* out, size_t n) {
    __try {
        memcpy(out, reinterpret_cast<const void*>(p), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool check() {
    if (g_state) return g_state > 0;
    g_state = -1;
    g_base = reinterpret_cast<uint64_t>(getGameBase());
    uint32_t pe = 0, stamp = 0, size = 0;
    uint8_t got[sizeof kApplySig] = {};
    if (!g_base || !peek(g_base + 0x3C, &pe, 4) || pe < 0x40 || pe > 0x1000 || !peek(g_base + pe + 8, &stamp, 4) ||
        !peek(g_base + pe + 0x18 + 0x38, &size, 4) || stamp != KEROSENE_GAME_BUILD || size != kImageSize) {
        util::log("unlocks: off: not game build 1.0.2.1");
        return false;
    }
    if (!peek(g_base + kApplyRva, got, sizeof got) || memcmp(got, kApplySig, sizeof got) != 0) {
        util::log("unlocks: off: the game's unlock routine isn't what 1.0.2.1 has (another mod may hook it)");
        return false;
    }
    g_state = 1;
    return true;
}
// The whole table in one guarded pass (no C++ objects here: __try can't unwind them). -1: not there or unreadable.
int guardedRead(Row* out, int cap) {
    __try {
        const uint64_t t = *reinterpret_cast<const uint64_t*>(g_base + kTableRva);
        if (!pointerLike(t)) return -1;
        const uint32_t size = *reinterpret_cast<const uint32_t*>(t);
        const uint32_t count = *reinterpret_cast<const uint32_t*>(t + 4);
        const uint64_t rows = *reinterpret_cast<const uint64_t*>(t + 8);
        if (!size || size > kMaxTable || (size & (size - 1)) || !count || count > size || !pointerLike(rows)) return -1;
        int n = 0;
        for (uint32_t i = 0; i < size && n < cap; ++i) {
            const uint32_t item = *reinterpret_cast<const uint32_t*>(rows + uint64_t(i) * 16);
            if (!item) continue;
            const uint64_t f = *reinterpret_cast<const uint64_t*>(rows + uint64_t(i) * 16 + 8);
            if (!pointerLike(f)) continue;
            out[n].item = item;
            out[n].flags = *reinterpret_cast<const uint8_t*>(f);
            ++n;
        }
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
// The item catalog: every item's id and class. -1: not loaded yet or unreadable.
int guardedCatalog(CatalogItem* out, int cap) {
    __try {
        const uint64_t cat = *reinterpret_cast<const uint64_t*>(g_base + kCatalogRva);
        if (!pointerLike(cat)) return -1;
        const uint64_t at = *reinterpret_cast<const uint64_t*>(cat + 0x58);
        const int count = *reinterpret_cast<const uint16_t*>(cat + 0x60);
        if (!count || count > cap || !pointerLike(at)) return -1;
        for (int i = 0; i < count; ++i) {
            out[i].item = *reinterpret_cast<const uint32_t*>(at + uint64_t(i) * 0x68 + 0x10);
            out[i].cls = *reinterpret_cast<const uint32_t*>(at + uint64_t(i) * 0x68 + 0x18);
        }
        return count;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
// The items one award locks or unlocks (0x00312600 finds an award, 0x02EBF6E0 walks its list). The award catalog: +18
// rows of 0x70 bytes sorted by id, +20 u16 count; a row: +0 u32 id, +30 its list (0x18 bytes each, +0 u32 item), +38 u16
// count. -1: not loaded yet or unreadable, -2: no such award.
int guardedAward(uint32_t award, uint32_t* out, int cap) {
    __try {
        const uint64_t cat = *reinterpret_cast<const uint64_t*>(g_base + kAwardsRva);
        if (!pointerLike(cat)) return -1;
        const uint64_t rows = *reinterpret_cast<const uint64_t*>(cat + 0x18);
        const int count = *reinterpret_cast<const uint16_t*>(cat + 0x20);
        if (!count || !pointerLike(rows)) return -1;
        for (int i = 0; i < count; ++i) {
            const uint64_t row = rows + uint64_t(i) * 0x70;
            if (*reinterpret_cast<const uint32_t*>(row) != award) continue;
            const uint64_t list = *reinterpret_cast<const uint64_t*>(row + 0x30);
            const int n = *reinterpret_cast<const uint16_t*>(row + 0x38);
            if (n > cap || (n && !pointerLike(list))) return -1;
            for (int k = 0; k < n; ++k) out[k] = *reinterpret_cast<const uint32_t*>(list + uint64_t(k) * 0x18);
            return n;
        }
        return -2;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
bool guardedApply(uint32_t item, uint8_t flags) {
    Change c = {};
    c.item = item;
    c.flags = flags;
    __try {
        const uint64_t t = *reinterpret_cast<const uint64_t*>(g_base + kTableRva);
        if (!pointerLike(t)) return true;  // gone for now (a load): looked at again later
        reinterpret_cast<ApplyFn>(g_base + kApplyRva)(t, &c, kReasonLoading);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
#else
int g_state = -1;
bool check() { return false; }
int guardedRead(Row*, int) { return -1; }
int guardedCatalog(CatalogItem*, int) { return -1; }
int guardedAward(uint32_t, uint32_t*, int) { return -1; }
bool guardedApply(uint32_t, uint8_t) { return false; }
#endif

// Lists the paid editions' items. False: not all of it could be read, so nothing can be told apart.
bool buildPaid() {
    std::vector<uint32_t> list(size_t(65535));
    std::string counts;
    g_paid.clear();
    for (uint32_t award : kPaidAwards) {
        const int n = guardedAward(award, list.data(), int(list.size()));
        if (n < 0) {
            if (!g_paidTries) util::log("unlocks: award %08X %s", award, n == -2 ? "isn't in the award list" : "can't be read yet");
            return false;
        }
        counts += util::fmt(" %08X:%d", award, n);
        g_paid.insert(g_paid.end(), list.begin(), list.begin() + n);
    }
    std::sort(g_paid.begin(), g_paid.end());
    g_paid.erase(std::unique(g_paid.begin(), g_paid.end()), g_paid.end());
    if (g_paid.empty()) return false;
    util::log("unlocks: %zu items of paid editions, never touched (by award:%s)", g_paid.size(), counts.c_str());
    return true;
}
bool paid(uint32_t item) { return std::binary_search(g_paid.begin(), g_paid.end(), item); }

// Which items are vehicle parts, weapons or wardrobe pieces, without the paid editions' ones. False: the game's catalogs
// aren't readable yet.
bool buildKnown() {
    if (g_knownDone) return true;
    if (!buildPaid()) {
        if (++g_paidTries == kPaidTries) {  // never without the list: a paid item could be opened
            g_state = -1;
            g_on[kParts] = g_on[kWeapons] = g_on[kClothes] = false;
            util::log("unlocks: off: the paid editions' items couldn't be read");
            util::notify("Unlocks: couldn't read which items to leave alone, switched off");
        }
        return false;
    }
    std::vector<CatalogItem> items(static_cast<size_t>(kMaxCatalog));
    const int n = guardedCatalog(items.data(), kMaxCatalog);
    if (n < 0 && ++g_knownTries < 5) return false;
    items.resize(n > 0 ? size_t(n) : 0);
    g_known.clear();
    g_classes.clear();
    for (const CatalogItem& c : items) {
        g_classes.emplace_back(c.item, c.cls);
        if (c.cls == kClassPart) g_known.emplace_back(c.item, uint8_t(kParts));
    }
    std::sort(g_classes.begin(), g_classes.end());
    const size_t nParts = g_known.size();
    for (const CatalogItem& c : items)
        if (c.cls == kClassWeapon || c.cls == kClassAttachment) g_known.emplace_back(c.item, uint8_t(kWeapons));
    for (const auto& w : kWeaponTable) g_known.emplace_back(w.hash, uint8_t(kWeapons));
    const size_t nWeapons = g_known.size() - nParts;
    for (uint32_t h : wardrobe::unlockableItems()) g_known.emplace_back(h, uint8_t(kClothes));
    const size_t nClothes = g_known.size() - nParts - nWeapons;
    const size_t all = g_known.size();
    int skipped[kKinds] = {};
    g_known.erase(std::remove_if(g_known.begin(), g_known.end(), [&](const std::pair<uint32_t, uint8_t>& k) {
        if (!paid(k.first)) return false;
        ++skipped[k.second];
        return true;
    }), g_known.end());
    util::log("unlocks: left out as paid: %zu (%d vehicle parts, %d weapons and attachments, %d wardrobe pieces)",
              all - g_known.size(), skipped[kParts], skipped[kWeapons], skipped[kClothes]);
    std::sort(g_known.begin(), g_known.end());
    g_knownDone = true;
    util::log("unlocks: items known: catalog %d, %zu vehicle parts, %zu weapons and attachments, %zu wardrobe pieces", n, nParts, nWeapons,
              nClothes);
    return true;
}
uint32_t classOf(uint32_t item) {
    const auto it = std::lower_bound(g_classes.begin(), g_classes.end(), std::make_pair(item, uint32_t(0)));
    return it != g_classes.end() && it->first == item ? it->second : 0;  // 0: no catalog item (a feature, a shop, an award)
}
int kindOf(uint32_t item) {
    const auto it = std::lower_bound(g_known.begin(), g_known.end(), std::make_pair(item, uint8_t(0)));
    return it != g_known.end() && it->first == item ? it->second : -1;
}
bool anyOn() { return g_on[kParts] || g_on[kWeapons] || g_on[kClothes]; }

// Reads the table and lists what has to change: locked items of the kinds switched on, and the ones unlocked here whose
// switch is off again.
bool look() {
    static std::vector<Row> rows;
    rows.resize(kMaxTable);
    const int n = guardedRead(rows.data(), int(rows.size()));
    if (n <= 0) return false;
    int inTable[kKinds] = {}, locked[kKinds] = {}, others = 0, othersLocked = 0;
    const bool first = !g_looked;
    std::unordered_map<uint32_t, int> classes;        // first look: what the locked items left alone are
    int byFlags[kKinds][16] = {};                     // first look: how many of each kind have which of the bits 1 to 8
    g_jobs.clear();
    g_nextJob = 0;
    for (int i = 0; i < n; ++i) {
        const Row& r = rows[size_t(i)];
        const int k = kindOf(r.item);
        const bool open = (r.flags & kOpen) == kOpen;
        if (k < 0) {
            ++others;
            othersLocked += !(r.flags & kUnlocked);
            if (first && !(r.flags & kUnlocked)) ++classes[classOf(r.item)];
            continue;
        }
        ++inTable[k];
        locked[k] += !open;
        if (first) ++byFlags[k][r.flags & 15];
        if (g_on[k]) {
            if (open) continue;
            g_before[r.item] = r.flags;
            g_jobs.push_back({r.item, uint8_t(r.flags | kOpen)});
        } else {
            const auto b = g_before.find(r.item);
            if (b == g_before.end()) continue;
            if (open) g_jobs.push_back({r.item, b->second});  // not open: a load has put the game's own lock back already
            g_before.erase(b);
        }
    }
    g_looked = true;
    for (int k = 0; k < kKinds; ++k) g_inTable[k] = inTable[k], g_locked[k] = locked[k];
    if (first || !g_jobs.empty())
        util::log("unlocks: table %d items: vehicle parts %d (%d locked), weapons %d (%d locked), clothes %d (%d locked), others "
                  "%d (%d locked, left alone); %zu to change", n, inTable[kParts], locked[kParts], inTable[kWeapons],
                  locked[kWeapons], inTable[kClothes], locked[kClothes], others, othersLocked, g_jobs.size());
    if (first) {
        std::string s;
        for (const auto& c : classes) s += util::fmt(" %08X:%d", c.first, c.second);
        util::log("unlocks: locked and left alone, by class (00000000: no catalog item):%s", s.c_str());
        for (int k = 0; k < kKinds; ++k) {
            s.clear();
            for (int f = 0; f < 16; ++f)
                if (byFlags[k][f]) s += util::fmt(" %d:%d", f, byFlags[k][f]);
            util::log("unlocks: %s by flags (1 new, 2 unlocked, 4 visible, 8 purchasable):%s", kKindNames[k], s.c_str());
        }
    }
    return true;
}
void switched() {
    g_look = true;
    g_told = false;
}
std::string lockedText(int k) {
    if (g_state < 0) return i18n::tr("Needs build 1.0.2.1");
    if (!g_looked) return "...";
    return util::fmt("%d / %d", g_locked[k], g_inTable[k]);
}
}  // namespace

int buildMenu() {
    const int id = ui::create("Unlocks");
    ui::get(id)
        .toggle("Vehicle Parts", &g_on[kParts], "Underglow, wheels and every other vehicle part the game keeps for a challenge, a "
                "race or the story: unlocked in the mod shops. Open the shop's menu again after switching it.", switched).keep("unlock_parts")
        .exp()
        .toggle("Weapons", &g_on[kWeapons], "Weapons and attachments the game keeps for a challenge or the story: unlocked in the gun "
                "stores. To have a weapon at once, use Weapons > Loadouts.", switched).keep("unlock_weapons")
        .exp()
        .toggle("Clothes & Looks", &g_on[kClothes], "Clothes, hair, tattoos and accessories kept for a challenge or the story: "
                "unlocked in their shops. Pieces the game never hands out (probably cut) stay as they are.", switched).keep("unlock_clothes")
        .exp()
        .info("Parts Still Locked", "Vehicle parts locked now, of all the game's unlock list has.", [] { return lockedText(kParts); })
        .info("Weapons Still Locked", "Weapons locked now, of all the game's unlock list has.", [] { return lockedText(kWeapons); })
        .info("Clothes Still Locked", "Wardrobe pieces locked now, of all the game's unlock list has.", [] { return lockedText(kClothes); })
        .info("How It Works", "Your challenges and races aren't completed and keep their progress: only the lock on the item goes, while "
              "its switch is on. Switched off, the locks come back. Story unlocks (gadgets, features) and the paid editions' items are never touched.");
    return id;
}

void tick(double now) {  // UI fiber
    if (g_state < 0 || (!anyOn() && !g_look && g_jobs.empty())) return;
    if (!check()) {
        if (anyOn()) util::notify("Unlocks need game build 1.0.2.1");
        g_on[kParts] = g_on[kWeapons] = g_on[kClothes] = false;
        return;
    }
    if (!game::me().valid()) return;
    if (g_nextJob < g_jobs.size()) {
        const size_t end = std::min(g_jobs.size(), g_nextJob + kPerFrame);
        for (; g_nextJob < end; ++g_nextJob) {
            if (guardedApply(g_jobs[g_nextJob].item, g_jobs[g_nextJob].flags)) continue;
            g_state = -1;  // never again this session
            g_on[kParts] = g_on[kWeapons] = g_on[kClothes] = false;
            g_jobs.clear();
            util::log("unlocks: the game's unlock routine faulted: switched off for this session");
            util::notify("Unlocks: the game refused, switched off for this session");
            return;
        }
        if (g_nextJob < g_jobs.size()) return;
        g_jobs.clear();
        g_nextJob = 0;
        g_nextLook = now + 0.5;  // and read back what it did
        return;
    }
    if (!g_look && now < g_nextLook) return;
    g_nextLook = now + kEvery;
    if (!buildKnown() || !look()) return;  // not loaded yet: again in a few seconds
    g_look = false;
    if (g_jobs.empty() && !g_told) {
        g_told = true;
        int left = 0;
        for (int k = 0; k < kKinds; ++k) {
            if (!g_on[k]) continue;
            left += g_locked[k];
            util::log("unlocks: %s: %d of %d still locked", kKindNames[k], g_locked[k], g_inTable[k]);
        }
        if (anyOn()) util::notify(left ? "Unlocks: some items stayed locked (see ViceHook.log)" : "Unlocks: done. Open the shop menu again");
    }
}

}  // namespace unlocks
