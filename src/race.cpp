// Octane - Street Races: drive a route once to record it, then race it against the clock. Checkpoints on the road and on
// the map, a countdown, splits against your best run, best times per vehicle and number of laps. The arithmetic
// (checkpoints, crossings, races.txt) is race_logic.h, checked by tests/race on every build.
//
//   - Recording reads the vehicle's position and nothing else. A checkpoint goes in every 160 m and after every corner;
//     ending close to the start, going the same way, makes it a circuit with laps.
//   - A race puts your vehicle on the start line with the teleport the saved locations use, and holds it there with the
//     call Vehicle > Performance > Stop makes (speed 0) until GO. Nothing is frozen, so nothing can stay frozen.
//   - Times come from the game's own clock (GET_GAME_TIMER), which stands while the game is paused, and are worked out
//     between two frames, so the frame rate doesn't change them.
//   - Leaving the vehicle, changing it, teleporting or Noclip ends the race without a time.
// Kept in Kerosene\races.txt. UI fiber only.
#include "kerosene.h"
#include "race_logic.h"

namespace race {
namespace {
using engine::Vec3;
using logic::Race;

enum class State { Idle, Recording, Placing, Countdown, Racing, Finished };
constexpr double kCountdown = 3.0;
constexpr double kShowSplit = 3.0, kShowGo = 1.0, kShowResult = 10.0;
constexpr double kAwayMax = 2.0;       // s out of the driver's seat before the race ends
constexpr float kPostHalf = 8.f;       // m from the middle of the road to each post (a wider pass still counts)
constexpr uint32_t kGreen = 0x3CF5BEFF, kRed = 0xFF4D6DFF, kWhite = 0xFFFFFFFF, kDim = 0xA59CBDFF, kPanel = 0x0A0713C8;

std::vector<Race> g_races;
State g_state = State::Idle;
int g_menu = -1, g_listMenu = -1, g_raceMenu = -1;
int g_sel = -1;             // the race its page shows
int g_current = -1;         // the race being run, or run last (Restart Race)
int g_laps = 1;             // the Laps row of the race page
double g_confirmUntil = 0;  // Delete / Clear Best Times: pressed once
int g_confirmWhat = 0;

logic::Recorder g_rec;
logic::Run g_run;
logic::Record g_before;     // the best time over these laps before this run (time 0: none)
Vehicle g_car;
Vec3 g_prev;
bool g_havePrev = false;
double g_prevReal = 0, g_prevClock = 0;
double g_awaySince = 0, g_since = 0;  // util::now() when you left the seat, and when this state began
double g_goAt = 0;                    // the game's clock at GO
double g_splitAt = 0, g_splitGap = 0; // the last checkpoint passed (util::now()) and the gap to the best run there
bool g_splitHasGap = false, g_newBest = false;
int g_blip = 0;

std::wstring path() { return util::dataDir() + L"races.txt"; }
void save() {
    if (!util::writeFile(path(), logic::write(g_races))) util::notify("Couldn't save races.txt");
}
bool valid(int i) { return i >= 0 && i < int(g_races.size()); }
double gameClock() { return double(MISC::GET_GAME_TIMER()) / 1000.0; }
bool running() { return g_state == State::Placing || g_state == State::Countdown || g_state == State::Racing; }
std::string lengthText(float m) { return m < 1000.f ? util::fmt("%.0f m", m) : util::fmt("%.2f km", m / 1000.f); }

std::string carName(const Vehicle& v) {
    const uint64_t key = game::modelOf(v);
    const models::Model* m = models::find(models::VEHICLES, key);
    return m ? models::prettyName(m->name) : util::fmt("0x%016llX", (unsigned long long)key);
}

void refreshPage() {
    const int id = ui::isOpen() ? ui::currentMenu() : -1;
    if (id >= 0 && (id == g_menu || id == g_listMenu || id == g_raceMenu)) ui::refresh();
}

void dropBlip() {
    if (g_blip) engine::blips::remove(g_blip);
    g_blip = 0;
}
void showBlip() {
    if (g_run.done()) return dropBlip();
    const Vec3 p = g_run.race->target(g_run.next()).p;
    if (g_blip && engine::blips::moveTo(g_blip, p)) return;
    dropBlip();
    if (engine::blips::available()) g_blip = engine::blips::addAt(p, util::joaat("blip_style_waypoint"));
}

void setState(State s) {
    g_state = s;
    g_since = util::now();
    g_awaySince = 0;
    g_havePrev = false;
}
void stop(const char* why) {  // ends a race without a time
    if (!running()) return;
    dropBlip();
    g_run = logic::Run();
    setState(State::Idle);
    if (why) util::notify("Race stopped: %s", i18n::tr(why).c_str());
    refreshPage();
}

// ---- recording ----
std::string freeName() {
    for (size_t n = g_races.size() + 1;; ++n) {
        const std::string name = util::fmt("Race %zu", n);
        if (std::none_of(g_races.begin(), g_races.end(), [&](const Race& r) { return r.name == name; })) return name;
    }
}
void finishRecording() {
    Race r;
    const Vec3 end = g_havePrev ? g_prev : Vec3();
    const bool ok = g_havePrev && g_rec.finish(end, &r);
    setState(State::Idle);
    if (!ok) {
        util::notify("Too short for a race: drive at least %d m", int(logic::kMinLength));
        return refreshPage();
    }
    r.name = freeName();
    g_races.push_back(r);
    save();  // kept before it's named, so nothing is lost if the name box is cancelled
    const int at = int(g_races.size()) - 1;
    util::log("race: recorded \"%s\": %.0f m, %zu checkpoints, %s", r.name.c_str(), r.length(), r.gates.size(),
              r.loop ? "circuit" : "point to point");
    util::notify(r.loop ? "Saved \"%s\": a circuit of %s" : "Saved \"%s\": point to point, %s", r.name.c_str(),
                 lengthText(r.length()).c_str());
    if (ui::isOpen())
        ui::textInput("Name this race:", r.name, [at](const std::string& s) {
            const std::string name = logic::cleanName(s);
            if (!valid(at) || name.empty()) return;
            g_races[size_t(at)].name = name;
            save();
            refreshPage();
        });
    refreshPage();
}
void toggleRecording() {
    if (g_state == State::Recording) return finishRecording();
    if (running()) return util::notify("Stop the race first");
    const Vehicle v = game::vehicle();
    if (!v.valid() || !game::driverSeat()) return util::notify("Get in the driver's seat first");
    if (teleport::busy()) return util::notify("Still teleporting");
    if (noclip::active()) return util::notify("Turn Noclip off first");
    setState(State::Recording);
    g_prev = toVec3(game::coords(v));
    g_havePrev = true;
    g_prevReal = util::now();
    g_rec.start(g_prev, game::heading(v));
    util::notify("Recording: drive your route, then press Start / Finish Recording again");
    refreshPage();
}
void discardRecording(const char* why) {
    if (g_state != State::Recording) return util::notify("Nothing is being recorded");
    setState(State::Idle);
    if (why) util::notify("Recording discarded: %s", i18n::tr(why).c_str());
    else util::notify("Recording discarded");
    refreshPage();
}

// ---- racing ----
void start(int index, bool again) {
    if (!valid(index)) return util::notify("Pick a race in My Races first");
    if (g_state == State::Recording) return util::notify("Finish the recording first");
    const Vehicle v = game::vehicle();
    if (!v.valid() || !game::driverSeat()) return util::notify("Get in the driver's seat first");
    if (noclip::active()) return util::notify("Turn Noclip off first");
    const Race& r = g_races[size_t(index)];
    teleport::Request q;
    q.to = toVector3(r.gates[0].p);
    q.mode = teleport::Mode::Exact;
    q.label = r.name;
    q.heading = true;
    q.headingRad = r.heading;
    q.remember = !again;  // Undo Last Teleport goes back to before the first try
    q.quiet = true;
    if (!teleport::go(q)) return;  // it said why
    dropBlip();
    g_current = index;
    g_car = v;
    g_run = logic::Run();
    g_run.race = &g_races[size_t(index)];  // the list doesn't change while a race runs (locked())
    g_run.laps = r.lapCount();
    g_before = logic::Record();
    if (const logic::Record* b = r.best(g_run.laps)) g_before = *b;
    g_splitAt = 0;
    g_newBest = false;
    setState(State::Placing);
    ui::close();
}
// Pages that change the list ask first: a running race points into it.
bool locked() {
    if (!running() && g_state != State::Recording) return false;
    util::notify(g_state == State::Recording ? "Finish the recording first" : "Stop the race first");
    return true;
}
void finishRace() {
    Race& r = g_races[size_t(g_current)];
    logic::Record rec;
    rec.laps = g_run.laps;
    rec.car = game::modelOf(g_car);
    rec.carName = carName(g_car);
    rec.splits = g_run.splits;
    rec.time = g_run.splits.back();
    g_newBest = g_before.time <= 0 || rec.time < g_before.time;
    if (r.put(rec)) save();
    dropBlip();
    const std::string t = logic::timeText(rec.time);
    util::log("race: \"%s\" finished in %s (%.3f s, %d lap(s), %s)%s", r.name.c_str(), t.c_str(), rec.time, rec.laps,
              rec.carName.c_str(), g_newBest ? ", the best so far" : "");
    if (g_newBest) util::notify("%s: %s, a new best time!", r.name.c_str(), t.c_str());
    else util::notify("%s: %s (best %s)", r.name.c_str(), t.c_str(), logic::timeText(g_before.time).c_str());
    setState(State::Finished);
    refreshPage();
}

// More than a vehicle can move in this long: a teleport.
bool jumped(Vec3 p, double now) { return g_havePrev && engine::dist(p, g_prev) > 30.f + 200.f * float(std::max(0.0, now - g_prevReal)); }

void tickRecording(double now) {
    const Vehicle v = game::vehicle();
    if (!v.valid() || !game::driverSeat()) {  // on foot for a moment: goes on when you drive again, from about there
        g_awaySince = now;
        return;
    }
    const Vec3 p = toVec3(game::coords(v));
    const bool back = g_awaySince > 0;
    g_awaySince = 0;
    if (back ? engine::dist(p, g_prev) > 100.f : jumped(p, now)) return discardRecording("you were moved somewhere else");
    g_prev = p;
    g_prevReal = now;
    g_rec.add(p);
    if (g_rec.full()) finishRecording();
}

void tickRun(double now) {
    if (noclip::active()) return stop("Noclip is on");
    const Vehicle v = game::vehicle();
    const bool driving = v.valid() && v == g_car && game::driverSeat();
    if (g_state == State::Placing) {
        if (teleport::busy() || now - g_since < 0.3) {
            if (now - g_since > 60.0) stop("the start didn't load");
            return;
        }
        if (!driving) return stop("you left the vehicle");
        if (engine::dist2d(toVec3(game::coords(v)), g_run.race->gates[0].p) > 15.f) return stop("the start didn't load");
        setState(State::Countdown);
        g_goAt = gameClock() + kCountdown;
        showBlip();
    }
    const double clock = gameClock();
    if (!driving) {
        if (g_awaySince == 0) g_awaySince = now;
        if (g_state == State::Countdown || now - g_awaySince > kAwayMax) stop("you left the vehicle");
        return;
    }
    g_awaySince = 0;
    const Vec3 p = toVec3(game::coords(v));
    if (teleport::busy() || jumped(p, now)) return stop("you were moved somewhere else");
    if (g_havePrev && clock < g_prevClock - 1.0) return stop("the game was loaded again");
    if (g_state == State::Countdown) {
        if (clock < g_goAt) {
            // In the air speed 0 would also stop the fall, so only on the wheels.
            if (!ENTITY::IS_ENTITY_IN_AIR(v) && ENTITY::GET_ENTITY_SPEED(v) > 0.2f) VEHICLE::SET_VEHICLE_FORWARD_SPEED(v, 0.f, FALSE);
        } else {
            g_run.go = g_goAt;
            setState(State::Racing);
        }
    } else if (g_havePrev && clock > g_prevClock) {
        if (g_run.step(g_prev, p, g_prevClock, clock) > 0) {
            const size_t i = g_run.splits.size() - 1;
            g_splitHasGap = g_before.splits.size() == size_t(g_run.race->total(g_run.laps));
            g_splitGap = g_splitHasGap ? g_run.splits[i] - g_before.splits[i] : 0;
            g_splitAt = now;
            if (g_run.done()) return finishRace();
            showBlip();
        }
    } else if (g_havePrev) {
        return;  // the game is paused
    }
    g_prev = p;
    g_prevClock = clock;
    g_prevReal = now;
    g_havePrev = true;
}

// ---- drawing ----
uint32_t alpha(uint32_t c, float a) { return (c & 0xFFFFFF00u) | uint32_t(float(c & 0xFFu) * std::max(0.f, std::min(1.f, a))); }
void shadowText(const std::string& s, float x, float cy, float size, uint32_t c, int align = 1) {
    ui::text(s, x + ui::PX(2), cy + ui::PY(2), size, alpha(0x000000C0, float(c & 0xFF) / 255.f), align);
    ui::text(s, x, cy, size, c, align);
}

// Two posts and a dotted line between their tops, across the road.
void drawGate(const logic::Gate& g, uint32_t c, float a, Vec3 me, bool label) {
    const float d = engine::dist(g.p, me);
    const float w = std::max(2.f, std::min(9.f, 500.f / std::max(20.f, d)));
    float tx[2], ty[2];
    bool top[2];
    for (int i = 0; i < 2; ++i) {
        const float s = i ? kPostHalf : -kPostHalf;
        const Vec3 base{g.p.x + g.dy * s, g.p.y - g.dx * s, g.p.z - 0.8f}, tip{base.x, base.y, base.z + 6.f};
        float bx, by;
        top[i] = engine::screen::project(tip, &tx[i], &ty[i]);
        if (!top[i] || !engine::screen::project(base, &bx, &by) || by <= ty[i]) continue;
        ui::rect(tx[i] - ui::PX(w * 0.5f + 1), ty[i], ui::PX(w + 2), by - ty[i], alpha(0x000000FF, 0.5f * a));
        ui::rect(tx[i] - ui::PX(w * 0.5f), ty[i], ui::PX(w), by - ty[i], alpha(c, a));
    }
    if (!top[0] || !top[1]) return;
    constexpr int kDots = 21;
    for (int i = 0; i < kDots; ++i) {
        const float f = float(i) / float(kDots - 1);
        ui::rect(tx[0] + (tx[1] - tx[0]) * f - ui::PX(w * 0.5f), ty[0] + (ty[1] - ty[0]) * f - ui::PY(w * 0.5f), ui::PX(w), ui::PY(w), alpha(c, a));
    }
    if (label) shadowText(lengthText(d), (tx[0] + tx[1]) * 0.5f, std::min(ty[0], ty[1]) - 0.018f, 0.018f, alpha(kWhite, a));
}

// Where the next checkpoint is from where the camera looks: the middle of the strip is straight ahead.
void drawHeading(Vec3 to, float y, float w) {
    const Vec3 cam = engine::screen::cameraPosition();
    const float yaw = engine::screen::cameraYaw(), dx = to.x - cam.x, dy = to.y - cam.y;
    const float ahead = -std::sin(yaw) * dx + std::cos(yaw) * dy, right = std::cos(yaw) * dx + std::sin(yaw) * dy;
    const float f = std::max(-1.f, std::min(1.f, std::atan2(right, ahead) / 1.5708f));
    ui::rect(0.5f - w * 0.5f, y, w, ui::PY(4), 0xFFFFFF30);
    ui::rect(0.5f - ui::PX(1), y - ui::PY(2), ui::PX(2), ui::PY(8), 0xFFFFFF80);
    ui::rect(0.5f + f * w * 0.5f - ui::PX(8), y - ui::PY(3), ui::PX(16), ui::PY(10), ui::accent2());
}

void panel(float w, float y, float h) {
    ui::rect(0.5f - w * 0.5f, y, w, h, kPanel);
    ui::rect(0.5f - w * 0.5f, y, w, ui::PY(2), ui::accent());
}
}  // namespace

void load() {
    if (running() || g_state == State::Recording) return;
    int dropped = 0;
    g_races = logic::read(util::readLines(path()), &dropped);
    g_sel = g_current = -1;
    if (!g_races.empty() || dropped) util::log("race: %zu race(s) loaded%s", g_races.size(), dropped ? util::fmt(", %d damaged entries left out", dropped).c_str() : "");
}

void reset() {  // Turn Everything Off, Unload: quietly, without a time
    stop(nullptr);
    if (g_state == State::Recording) discardRecording(nullptr);
    setState(State::Idle);
}

void tick(double now) {
    switch (g_state) {
    case State::Idle: return;
    case State::Recording: return tickRecording(now);
    case State::Finished:
        if (now - g_since > kShowResult) setState(State::Idle);
        return;
    default: tickRun(now);
    }
}

void draw() {
    if (g_state == State::Idle || g_state == State::Placing || ui::hidden()) return;
    const double now = util::now();
    const float aspect = ui::winAspect();
    const float w = 0.34f / aspect, y = 0.035f;

    if (g_state == State::Recording) {
        panel(w, y, 0.050f);
        if (std::fmod(now, 1.0) < 0.6) ui::rect(0.5f - w * 0.5f + 0.016f / aspect, y + 0.019f, 0.012f / aspect, 0.012f, kRed);
        ui::text(util::fmt(i18n::tr("RECORDING   %s").c_str(), lengthText(g_rec.length()).c_str()), 0.5f, y + 0.026f, 0.020f, kWhite, 1);
        return;
    }
    if (g_state == State::Countdown) {
        const double left = g_goAt - gameClock();
        const int n = std::max(1, std::min(int(kCountdown), int(std::ceil(left))));
        const float f = float(std::max(0.0, std::min(1.0, left - double(n - 1))));  // 1 -> 0 over each second
        shadowText(util::fmt("%d", n), 0.5f, 0.36f, 0.12f + 0.05f * f, alpha(n == 1 ? ui::accent2() : ui::accent(), 0.35f + 0.65f * f));
    }
    if (g_state == State::Racing && now - g_since < kShowGo)
        shadowText(i18n::tr("GO!"), 0.5f, 0.36f, 0.17f, alpha(kGreen, float(1.0 - (now - g_since) / kShowGo)));

    if (g_state == State::Finished) {
        const double t = g_run.splits.empty() ? 0 : g_run.splits.back();
        panel(w, y, 0.118f);
        ui::text(i18n::tr(g_newBest ? "NEW BEST TIME" : "FINISHED"), 0.5f, y + 0.022f, 0.018f, g_newBest ? kGreen : kDim, 1);
        ui::text(logic::timeText(t), 0.5f, y + 0.060f, 0.046f, kWhite, 1);
        if (g_before.time > 0)
            ui::text(logic::gapText(t - g_before.time) + "   " + util::fmt(i18n::tr("Best %s").c_str(), logic::timeText(g_before.time).c_str()), 0.5f,
                     y + 0.100f, 0.016f, t < g_before.time ? kGreen : kRed, 1);
        return;
    }
    if (g_run.done()) return;

    const Race& r = *g_run.race;
    const Vec3 me = toVec3(game::coords(g_car));
    const int next = g_run.next(), total = r.total(g_run.laps);
    if (next + 1 < total) drawGate(r.target(next + 1), ui::accent(), 0.35f, me, false);
    drawGate(r.target(next), next + 1 == total ? kGreen : ui::accent2(), 0.95f, me, true);

    panel(w, y, 0.098f);
    // Between frames of a paused game the clock stands, and so does this.
    ui::text(logic::timeText(g_state == State::Racing ? gameClock() - g_run.go : 0.0), 0.5f, y + 0.032f, 0.044f, kWhite, 1);
    std::string line = util::fmt(i18n::tr("CHECKPOINT %d / %d").c_str(), next % r.perLap() + 1, r.perLap());
    if (r.loop && g_run.laps > 1) line = util::fmt(i18n::tr("LAP %d / %d").c_str(), next / r.perLap() + 1, g_run.laps) + "     " + line;
    ui::text(line, 0.5f, y + 0.068f, 0.015f, kDim, 1);
    drawHeading(r.target(next).p, y + 0.086f, w * 0.86f);
    if (g_splitAt > 0 && now - g_splitAt < kShowSplit && !g_run.splits.empty()) {
        const float a = float(std::min(1.0, (kShowSplit - (now - g_splitAt)) * 2.0));
        shadowText(logic::timeText(g_run.splits.back()) + (g_splitHasGap ? "   " + logic::gapText(g_splitGap) : std::string()), 0.5f, y + 0.122f, 0.024f,
                   alpha(!g_splitHasGap ? kWhite : g_splitGap < 0 ? kGreen : kRed, a));
    }
}

int buildMenu() {
    g_menu = ui::create("Street Races", "street_races");
    g_listMenu = ui::create("My Races", "my_races");
    g_raceMenu = ui::create("Race", "race");
    ui::get(g_menu).newIn = "1.1.0";
    ui::get(g_listMenu).remember = ui::get(g_raceMenu).remember = false;

    ui::get(g_menu)
        .action("Start / Finish Recording", "Make a race by driving it: press this in the driver's seat at the start, drive the "
                "route, and press it again at the finish. Checkpoints go in by themselves. Finish where you started and it "
                "becomes a circuit with laps. Give it a key in Settings > Key Bindings to do it with the menu closed.",
                [] { toggleRecording(); })
        .val([] { return g_state == State::Recording ? lengthText(g_rec.length()) : std::string(); })
        .action("Discard Recording", "Stops recording without saving the route.", [] { discardRecording(nullptr); })
        .link("My Races", g_listMenu, "Every race you've recorded (races.txt), with its best time. Open one to race it.")
        .val([] { return g_races.empty() ? std::string() : util::fmt("%zu", g_races.size()); })
        .action("Restart Race", "Back to the start line of the race you're in, or of the last one. Worth a key or pad combo of its "
                "own: Settings > Key Bindings.", [] { start(g_current, true); })
        .val([] { return valid(g_current) ? g_races[size_t(g_current)].name : std::string(); })
        .action("Stop Race", "Ends the race without a time. Leaving the vehicle, teleporting and Noclip end it too.", [] {
            if (running()) stop(nullptr), util::notify("Race stopped");
            else util::notify("No race is running");
        });

    ui::get(g_listMenu).rebuild = [](ui::Menu& m) {
        if (g_races.empty())
            m.info("No races yet", "Record one with Start / Finish Recording on the page before this one.");
        for (size_t i = 0; i < g_races.size(); ++i) {
            const int idx = int(i);
            const Race& r = g_races[i];
            const logic::Record* b = r.best(r.lapCount());
            const std::string best = b ? logic::timeText(b->time) : std::string("-");
            m.link(r.name, g_raceMenu, util::fmt(i18n::tr(r.loop ? "Circuit, %s a lap, %d checkpoints." : "Point to point, %s, %d checkpoints.").c_str(),
                                                 lengthText(r.length()).c_str(), r.perLap()),
                   [idx] { g_sel = idx; g_laps = valid(idx) ? g_races[size_t(idx)].laps : 1; g_confirmUntil = 0; })
                .val([best] { return best; });
        }
    };

    ui::get(g_raceMenu).rebuild = [](ui::Menu& m) {
        if (!valid(g_sel)) return;
        const Race& r = g_races[size_t(g_sel)];
        m.title = r.name;
        auto confirm = [](int what, const char* text) {
            if (util::now() < g_confirmUntil && g_confirmWhat == what) { g_confirmUntil = 0; return true; }
            g_confirmUntil = util::now() + 3.0;
            g_confirmWhat = what;
            util::notify(text);
            return false;
        };
        m.action("Race", "Puts the vehicle you're driving on the start line and counts down from 3. Undo Last Teleport takes you back "
                 "afterwards.", [] { start(g_sel, false); });
        if (r.loop)
            m.integer("Laps", &g_laps, 1, 20, 1, "%d", "How many times around. Each number of laps has its own best times.", [] {
                if (!valid(g_sel)) return;
                if (running() && g_sel == g_current) util::notify("The race you're in keeps its %d laps", g_run.laps);
                g_races[size_t(g_sel)].laps = g_laps;
                save();
                ui::refresh();
            });
        std::vector<logic::Record> best;
        for (const logic::Record& x : r.records)
            if (x.laps == r.lapCount()) best.push_back(x);
        std::sort(best.begin(), best.end(), [](const logic::Record& a, const logic::Record& b) { return a.time < b.time; });
        if (best.empty()) m.info("No best time yet", "Finish it once, and your best time with each vehicle is kept here.");
        for (size_t i = 0; i < best.size() && i < 10; ++i) {
            const std::string t = logic::timeText(best[i].time);
            m.info(util::fmt("%zu. %s", i + 1, best[i].carName.c_str()), "Your best time with this vehicle.", [t] { return t; });
        }
        m.action("Rename...", "Give it a new name.", [] {
             if (!valid(g_sel)) return;
             ui::textInput("New name:", g_races[size_t(g_sel)].name, [](const std::string& s) {
                 const std::string name = logic::cleanName(s);
                 if (!valid(g_sel) || name.empty()) return;
                 g_races[size_t(g_sel)].name = name;
                 save();
                 refreshPage();
             });
         })
            .action("Clear Best Times", "Press twice: forgets every best time of this race, for every number of laps.", [confirm] {
                if (!valid(g_sel) || locked() || !confirm(1, "Press again to clear its best times")) return;
                g_races[size_t(g_sel)].records.clear();
                save();
                util::notify("Best times cleared");
                ui::refresh();
            })
            .action("Delete Race", "Press twice to delete this race and its best times.", [confirm] {
                if (!valid(g_sel) || locked() || !confirm(2, "Press again to delete this race")) return;
                const std::string n = g_races[size_t(g_sel)].name;
                setState(State::Idle);  // a result still on screen points at the list
                g_run = logic::Run();
                g_races.erase(g_races.begin() + g_sel);
                g_sel = g_current = -1;
                save();
                util::notify("Deleted \"%s\"", n.c_str());
                ui::pop();
            });
    };
    return g_menu;
}

bool active() { return g_state == State::Recording || running(); }
}  // namespace race
