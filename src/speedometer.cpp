// Kerosene - Speedometer: the speed of the vehicle you're in, drawn on screen. On the engine (core.h + engine.h
// only, no hook code; see ENGINE.md).
//
// The number is the game's own physics speed (engine::entity::speed: GET_ENTITY_SPEED, m/s), read once a frame
// and only while the speedometer is on and you're in a vehicle. Two cheap reads a frame: speed and position.
//
// Accuracy: the vehicle's position over the last half second gives a second, independent speed. Menu > Vehicle
// Options > Speedometer > Speed Check shows both side by side, and ViceHook.log gets one averaged comparison per
// vehicle ("speedometer check"). If the game's speed ever reads 0 while the vehicle is plainly moving (a native
// that doesn't do what it did in 1.0.2.1), the speedometer switches to the measured speed and logs it once.
//
// Styles (Octane 1.1.0): the Octane Dial, a gauge whose ring lights up with the speed (pictures from Kerosene\dial, made
// by tools/gen_dial.py), and the Classic panel, also what's drawn when the pictures aren't there. The ring shows speed:
// no way to read the engine's revs is known in this build.
//
// Display: lightly smoothed (0.12 s) so the digits don't flicker at a steady speed, rounded to whole units.
// Peak: the highest smoothed speed in the current vehicle (for testing top speed changes); Reset Peak clears it.
#include "core.h"
#include "engine.h"

namespace speedometer {
namespace {
namespace ent = engine::entity;

enum Units { MPH, KMH, MPS, UNIT_COUNT };
const char* const kUnitNames[] = {"mph", "km/h", "m/s"};
const char* const kUnitLabels[] = {"MPH", "KM/H", "M/S"};
const float kPerMps[] = {2.2369363f, 3.6f, 1.0f};  // display units per m/s (exact: 1 mph = 0.44704 m/s)

enum Place { BOTTOM_RIGHT, BOTTOM_CENTRE, TOP_RIGHT, PLACE_COUNT };
const char* const kPlaceNames[] = {"Bottom Right", "Bottom Centre", "Top Right"};

enum Style { DIAL, CLASSIC, STYLE_COUNT };
const char* const kStyleNames[] = {"Octane Dial", "Classic"};
const char* const kSizeNames[] = {"Small", "Medium", "Large"};
const float kDialSize[] = {0.17f, 0.21f, 0.26f};   // of the window's height
const int kDialStep[] = {25, 40, 10};              // between two numbers, per unit: 200 mph, 320 km/h, 80 m/s at the end
// As in tools/gen_dial.py: the ring's segments, where it starts and how far it goes (clockwise from the right), its
// radius and a segment's picture in parts of the dial's size.
constexpr int kDialSegs = 54, kDialMarks = 8;
constexpr float kDialStart = 135.f, kDialSweep = 270.f, kDialRing = 0.425f, kDialBox = 0.125f;

// ---- settings (settings.ini: speedo_on, speedo_units, speedo_pos, speedo_style, speedo_size) ----
bool g_on = false;
int g_units = MPH;
int g_place = BOTTOM_RIGHT;
int g_style = DIAL;
int g_size = 1;

// ---- per frame ----
constexpr float kSmooth = 0.12f;      // display time constant, seconds
constexpr double kWindow = 0.5;       // position check window, seconds
constexpr float kMaxSane = 500.f;     // m/s; anything above (or NaN) is not a real speed
constexpr float kTeleport = 250.f;    // m/s between two frames: a teleport, not driving
engine::Handle g_veh;                 // the vehicle being measured
bool g_have = false;                  // in a vehicle this frame (draw() shows the panel)
double g_last = 0;
float g_shown = 0, g_peak = 0;        // m/s
float g_game = 0;                     // the game's speed this frame, m/s (-1: not a usable number)

struct Sample { double t; engine::Vec3 p; float s; };
Sample g_ring[128];
int g_head = 0, g_count = 0;
float g_measured = -1, g_gameAvg = -1;  // over the window; -1 until there's half a second of samples

bool g_fromPos = false, g_loggedFallback = false;
double g_badSince = 0;
double g_checkTime = 0, g_sumGame = 0, g_sumPos = 0;
bool g_loggedCheck = false;

std::wstring iniPath() { return util::dataDir() + L"settings.ini"; }
void save() {
    util::Ini ini;
    ini.load(iniPath());  // keep everything else in settings.ini
    ini.seti("speedo_on", g_on);
    ini.set("speedo_units", kUnitNames[g_units]);
    ini.seti("speedo_pos", g_place);
    ini.set("speedo_style", g_style == CLASSIC ? "classic" : "dial");
    ini.seti("speedo_size", g_size);
    ini.save(iniPath(), nullptr);
}

std::string vehicleName(const engine::Handle& v) {
    const uint64_t key = ent::model(v);
    const models::Model* m = models::find(models::VEHICLES, key);
    return m ? models::prettyName(m->name) : util::fmt("0x%016llX", (unsigned long long)key);
}

void resetVehicle(const engine::Handle& v) {
    g_veh = v;
    g_count = 0;
    g_shown = g_peak = 0;
    g_measured = g_gameAvg = -1;
    g_fromPos = g_loggedFallback = false;
    g_badSince = 0;
    g_checkTime = g_sumGame = g_sumPos = 0;
    g_loggedCheck = false;
}

// The half-second position window: measured speed (straight-line distance / time) and the game's average
// speed over the same samples, so acceleration doesn't make them disagree.
void sample(double now, const engine::Vec3& p, float s) {
    if (g_count > 0) {
        const Sample& prev = g_ring[(g_head + 127) % 128];
        const double fdt = now - prev.t;
        if (fdt > 0 && engine::dist(p, prev.p) / fdt > kTeleport) g_count = 0;
    }
    g_ring[g_head] = Sample{now, p, s};
    g_head = (g_head + 1) % 128;
    if (g_count < 128) ++g_count;
    // Drop samples older than the window, keeping the newest one that's just outside it.
    while (g_count > 2 && now - g_ring[(g_head - g_count + 1 + 256) % 128].t >= kWindow) --g_count;
    const Sample& first = g_ring[(g_head - g_count + 256) % 128];
    const double span = now - first.t;
    if (g_count < 2 || span < kWindow * 0.6) {
        g_measured = g_gameAvg = -1;
        return;
    }
    g_measured = float(engine::dist(p, first.p) / span);
    double sum = 0;
    int n = 0;
    for (int i = 0; i < g_count; ++i) {
        const float v = g_ring[(g_head - g_count + i + 256) % 128].s;
        if (v >= 0) { sum += v; ++n; }
    }
    g_gameAvg = n ? float(sum / n) : -1;
}

std::string inUnits(float mps) { return util::fmt(g_units == MPS ? "%.1f" : "%.0f", mps * kPerMps[g_units]); }

std::string checkText() {
    if (!g_on) return "speedometer off";
    if (!g_have) return "get in a vehicle";
    if (g_measured < 3.f || g_gameAvg < 0) return "drive above 10 km/h";
    const float f = kPerMps[g_units];
    return util::fmt("game %.1f / moved %.1f %s (%.0f%%)", g_gameAvg * f, g_measured * f, kUnitNames[g_units],
                     g_measured > 0 ? 100.f * g_gameAvg / g_measured : 0.f);
}
}  // namespace

bool enabled() { return g_on; }

void load() {
    util::Ini ini;
    if (!ini.load(iniPath())) return;
    g_on = ini.geti("speedo_on", g_on) != 0;
    const std::string u = util::lower(util::trim(ini.get("speedo_units", kUnitNames[g_units])));
    for (int i = 0; i < UNIT_COUNT; ++i)
        if (u == kUnitNames[i]) g_units = i;
    g_place = std::max(0, std::min(PLACE_COUNT - 1, ini.geti("speedo_pos", g_place)));
    g_style = util::lower(util::trim(ini.get("speedo_style", "dial"))) == "classic" ? CLASSIC : DIAL;
    g_size = std::max(0, std::min(2, ini.geti("speedo_size", g_size)));
}

int buildMenu() {
    const int id = ui::create("Speedometer", "speedometer");
    ui::get(id)
        .toggle("Show Speedometer", &g_on, "Your vehicle's speed on screen while you drive. Saved automatically.", [] {
            if (!g_on) g_have = false;
            save();
        })
        .list("Style", &g_style, std::vector<std::string>(kStyleNames, kStyleNames + STYLE_COUNT),
              "Octane Dial: a round gauge that lights up with your speed. Classic: the small panel with the number.", [] { save(); })
        .markNew("1.1.0")
        .list("Dial Size", &g_size, std::vector<std::string>(kSizeNames, kSizeNames + 3), "How large the Octane Dial is.", [] { save(); })
        .markNew("1.1.0")
        .list("Units", &g_units, std::vector<std::string>(kUnitNames, kUnitNames + UNIT_COUNT),
              "Miles per hour, kilometres per hour or metres per second.", [] { save(); })
        .list("Position", &g_place, std::vector<std::string>(kPlaceNames, kPlaceNames + PLACE_COUNT),
              "Where the speedometer sits on screen.", [] { save(); })
        .info("Peak Speed", "The highest speed in the vehicle you're in. Starts again when you change vehicles.",
              [] { return g_have ? inUnits(g_peak) + " " + kUnitNames[g_units] : std::string("-"); })
        .action("Reset Peak Speed", "Start the peak again, e.g. before testing a top speed change.", [] {
            g_peak = 0;
            util::notify("Peak speed reset");
        })
        .info("Speed Check",
              "The game's speed next to the speed measured from how far the vehicle actually moved in the last half "
              "second. On a straight road they match within a few percent; corners and bumps read a little low. "
              "Slow motion makes 'moved' read low too (the game's speed is per game second).",
              [] { return checkText(); });
    return id;
}

void tick(double now) {
    const double dt = g_last > 0 ? std::min(0.25, std::max(0.0, now - g_last)) : 0.0;
    g_last = now;
    g_have = false;
    if (!g_on) return;  // nothing is read from the game while it's off
    const engine::Handle v = engine::world::playerVehicle();
    if (!v.valid() || !ent::exists(v)) return;
    if (v != g_veh) resetVehicle(v);
    g_have = true;

    const float raw = ent::speed(v);
    const bool usable = std::isfinite(raw) && raw >= 0.f && raw < kMaxSane;
    g_game = usable ? raw : -1.f;
    sample(now, ent::position(v), g_game);

    // A game speed of 0 (or garbage) for a second while the vehicle is plainly moving: show the measured one.
    if (!usable || (raw < 0.5f && g_measured > 3.f)) {
        if (g_badSince == 0) g_badSince = now;
        if (now - g_badSince > 1.0) g_fromPos = true;
    } else {
        g_badSince = 0;
        g_fromPos = false;
    }
    if (g_fromPos && !g_loggedFallback) {
        g_loggedFallback = true;
        util::log("speedometer: the game's speed reads %.2f while %s moves at %.2f m/s; showing the measured speed",
                  raw, vehicleName(v).c_str(), g_measured);
    }
    const float speed = g_fromPos ? std::max(0.f, g_measured) : (usable ? raw : 0.f);

    if (dt <= 0) g_shown = speed;
    else g_shown += (speed - g_shown) * (1.f - std::exp(-float(dt) / kSmooth));
    if (g_shown < 0.05f) g_shown = 0;
    g_peak = std::max(g_peak, g_shown);

    // One averaged comparison per vehicle in ViceHook.log: 3 s of driving above ~30 km/h.
    if (!g_loggedCheck && !g_fromPos && g_measured > 8.f && g_gameAvg > 8.f) {
        g_sumGame += g_gameAvg * dt;
        g_sumPos += g_measured * dt;
        g_checkTime += dt;
        if (g_checkTime >= 3.0) {
            g_loggedCheck = true;
            util::log("speedometer check (%s): game speed %.2f m/s, measured from position %.2f m/s, ratio %.3f",
                      vehicleName(v).c_str(), g_sumGame / g_checkTime, g_sumPos / g_checkTime,
                      g_sumPos > 0 ? g_sumGame / g_sumPos : 0.0);
        }
    }
}

namespace {
int g_face = -2, g_seg[kDialSegs];  // pictures; -2: not looked for yet, -1: not there
bool dialReady() {
    if (g_face == -2) {
        g_face = ui::loadImage("dial\\face.png");
        for (int i = 0; i < kDialSegs; ++i) {
            g_seg[i] = ui::loadImage(util::fmt("dial\\seg_%02d.png", i));
            if (g_seg[i] < 0) g_face = -1;
        }
        if (g_face < 0) util::log("Kerosene\\dial\\ pictures missing: the speedometer uses the Classic style");
    }
    return g_face >= 0;
}

void drawDial() {
    const float aspect = ui::winAspect(), size = kDialSize[g_size], w = size / aspect;
    float x = 1.f - w - 0.026f / aspect, y = 0.955f - size;
    if (g_place == BOTTOM_CENTRE) x = 0.5f - w * 0.5f;
    if (g_place == TOP_RIGHT) y = 0.045f;
    auto X = [&](float f) { return x + f * w; };
    auto Y = [&](float f) { return y + f * size; };
    auto angle = [](float f) { return (kDialStart + kDialSweep * f) * 0.01745329252f; };

    // Faster than the scale (aircraft, Top Speed Boost): twice the scale, until you change vehicles or reset the peak.
    int step = kDialStep[g_units];
    while (g_peak * kPerMps[g_units] > float(step * kDialMarks) && step < 1000) step *= 2;
    const float speed = g_shown * kPerMps[g_units], lit = speed / float(step * kDialMarks) * float(kDialSegs);

    ui::image(g_face, x, y, w, size, 1.f);
    for (int i = 0; i < kDialSegs && float(i) < lit; ++i) {
        const float a = angle((float(i) + 0.5f) / float(kDialSegs));
        ui::image(g_seg[i], X(0.5f + kDialRing * std::cos(a) - kDialBox * 0.5f), Y(0.5f + kDialRing * std::sin(a) - kDialBox * 0.5f), kDialBox * w,
                  kDialBox * size, std::min(1.f, lit - float(i)));
    }
    for (int k = 0; k <= kDialMarks; ++k) {
        const float a = angle(float(k) / float(kDialMarks));
        ui::text(util::fmt("%d", step * k), X(0.5f + 0.295f * std::cos(a)), Y(0.5f + 0.295f * std::sin(a)), 0.050f * size, 0xA59CBDFF, 1);
    }
    ui::text(util::fmt("%d", int(speed + 0.5f)), X(0.5f), Y(0.49f), 0.190f * size, 0xFFFFFFFF, 1);
    ui::text(kUnitLabels[g_units], X(0.5f), Y(0.625f), 0.056f * size, 0x19F0FFFF, 1);
    ui::text(util::fmt("PEAK %s", inUnits(g_peak).c_str()), X(0.5f), Y(0.86f), 0.050f * size, 0xA59CBDFF, 1);
}
}  // namespace

void draw() {
    if (!g_on || !g_have || ui::hidden()) return;
    if (g_style == DIAL && dialReady()) return drawDial();
    // Everything in fractions of the window height (W() turns a height fraction into a width), so the panel
    // keeps its shape and scale at any resolution.
    const float aspect = ui::winAspect();
    auto W = [aspect](float f) { return f / aspect; };
    const float h = 0.074f, w = W(0.170f);
    float x = 1.f - w - W(0.030f), y = 0.925f - h;
    if (g_place == BOTTOM_CENTRE) { x = 0.5f - w * 0.5f; y = 0.940f - h; }
    if (g_place == TOP_RIGHT) y = 0.050f;

    ui::rect(x, y, w, h, 0x0A0713C8);
    ui::rect(x, y, w, ui::PY(2), ui::accent());

    const float big = 0.044f, cy = y + 0.033f, xr = x + w * 0.60f;
    const std::string num = util::fmt("%d", int(g_shown * kPerMps[g_units] + 0.5f));
    ui::text(num, xr + ui::PX(1), cy + ui::PY(1), big, 0x000000B0, 2);
    ui::text(num, xr, cy, big, 0xFFFFFFFF, 2);
    // Unit label sits on the number's baseline.
    ui::text(kUnitLabels[g_units], xr + W(0.008f), y + 0.0437f, 0.0135f, ui::accent2(), 0);
    ui::text(util::fmt("PEAK %s", inUnits(g_peak).c_str()), x + W(0.012f), y + 0.062f, 0.0125f, 0xA59CBDFF, 0);
}

}  // namespace speedometer
