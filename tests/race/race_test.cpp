// Octane - checks of Street Races' arithmetic (src/race_logic.h). No game needed:
//   g++ -std=c++17 -Wall -Wextra -I src tests/race/race_test.cpp -o race_test && ./race_test
#include "race_logic.h"

using namespace race::logic;
static int g_bad = 0, g_ok = 0;
#define CHECK(c, what) do { if (c) ++g_ok; else { ++g_bad; printf("FAILED line %d: %s\n", __LINE__, what); } } while (0)

static Vec3 at(float x, float y, float z = 0) { Vec3 v; v.x = x; v.y = y; v.z = z; return v; }
static bool near(double a, double b, double e) { return std::fabs(a - b) <= e; }
static std::vector<std::string> linesOf(const std::string& s) { return cut(s, '\n'); }

// A 400 x 200 m rectangle of road driven from the middle of its first side, `m` metres along.
static Vec3 onBlock(float m) {
    m = std::fmod(m, 1200.f);
    if (m < 200) return at(200 + m, 0);
    if (m < 400) return at(400, m - 200);
    if (m < 800) return at(800 - m, 200);
    if (m < 1000) return at(0, 1000 - m);
    return at(m - 1000, 0);
}

int main() {
    // Crossing a line.
    Gate g;  // at 0,0 going +y
    float f = -1;
    CHECK(crosses(g, at(0, -1), at(0, 3), &f) && near(f, 0.25, 1e-5), "the right way, a quarter into the move");
    CHECK(!crosses(g, at(0, 3), at(0, -1), &f), "the wrong way doesn't count");
    CHECK(crosses(g, at(15, -1), at(15, 1), &f) && !crosses(g, at(17, -1), at(17, 1), &f), "16 m to the side, no more");
    CHECK(!crosses(g, at(0, -1, 12), at(0, 1, 12), &f), "a bridge 12 m above doesn't count");
    CHECK(!crosses(g, at(0, 0), at(0, 2), &f), "starting on the line isn't crossing it");

    // A straight road: point to point.
    Recorder rec;
    rec.start(at(0, 0), 0.5f);
    for (float y = 0; y <= 1000; y += 0.7f) rec.add(at(0, y));
    Race p2p;
    CHECK(rec.finish(at(0, 1000), &p2p) && !p2p.loop, "1 km straight: point to point");
    CHECK(near(rec.length(), 1000, 4) && near(p2p.length(), 1000, 1), "its length");
    CHECK(p2p.gates.size() == 8 && near(p2p.gates.back().p.y, 1000, 0.01) && near(p2p.heading, 0.5, 1e-6), "a line every ~160 m, start and finish");
    Recorder small;
    small.start(at(0, 0), 0);
    Race none;
    CHECK(!small.finish(at(0, 0), &none), "standing still: no race");
    for (float y = 0; y <= 150; y += 1) small.add(at(0, y));
    CHECK(!small.finish(at(0, 150), &none), "150 m: too short");

    // Around the block: a circuit, with a line after every corner.
    rec.start(onBlock(0), 0);
    for (float m = 0; m <= 1190; m += 0.9f) rec.add(onBlock(m));
    Race loop;
    CHECK(rec.finish(onBlock(1190), &loop) && loop.loop && loop.laps == 3, "back at the start: a circuit");
    CHECK(loop.gates.size() >= 6 && loop.gates.size() <= 12, "its lines");
    // The same road out and back ends where it started, but facing the other way.
    rec.start(at(0, 0), 0);
    for (float y = 0; y <= 500; y += 1) rec.add(at(0, y));
    for (float y = 500; y >= 5; y -= 1) rec.add(at(4, y));
    Race back;
    CHECK(rec.finish(at(4, 5), &back) && !back.loop, "there and back: point to point");

    // Racing the straight at 50 m/s, 60 frames a second: the time doesn't depend on the frames.
    for (double dt : {1 / 30.0, 1 / 60.0, 1 / 143.0}) {
        Run run;
        run.race = &p2p;
        run.go = 100;
        double t = 100;
        Vec3 a = p2p.gates[0].p;
        while (!run.done() && t < 200) {
            const Vec3 b = at(5, float((t + dt - 100) * 50));
            run.step(a, b, t, t + dt);
            a = b;
            t += dt;
        }
        CHECK(run.done() && int(run.splits.size()) == p2p.total(1) && near(run.splits.back(), 20.0, 0.002), "1 km at 50 m/s: 20.00 s");
    }
    // Three laps of the block, cutting no corner; and a car that skips a checkpoint isn't let through.
    {
        Run run;
        run.race = &loop;
        run.laps = 3;
        Vec3 a = onBlock(0);
        float m = 0;
        while (!run.done() && m < 5000) {
            const Vec3 b = onBlock(m + 0.5f);
            run.step(a, b, m / 25.0, (m + 0.5) / 25.0);
            a = b;
            m += 0.5f;
        }
        CHECK(run.done() && near(run.splits.back(), 3600 / 25.0, 0.2), "three laps: 3.6 km at 25 m/s");
        CHECK(std::is_sorted(run.splits.begin(), run.splits.end()), "the splits go up");
        Run skip;
        skip.race = &p2p;
        skip.step(at(0, 300), at(0, 400), 0, 1);
        CHECK(skip.next() == 0, "the second line doesn't count before the first");
    }

    // Best times: one per laps and vehicle.
    Record r;
    r.car = 0xABCDEF0123456789ull;
    r.carName = "Banshee | GT";
    for (int i = 1; i <= p2p.total(1); ++i) r.splits.push_back(i * 2.5);
    r.time = r.splits.back();
    CHECK(p2p.put(r) && p2p.best(1)->time == r.time && !p2p.best(2), "the first time is the best");
    Record slow = r;
    slow.time = slow.splits.back() = r.time + 1;
    CHECK(!p2p.put(slow) && p2p.records.size() == 1, "a slower one isn't kept");
    slow.car = 7;
    CHECK(p2p.put(slow) && p2p.records.size() == 2 && p2p.best(1)->car == r.car, "another vehicle has its own");

    // races.txt: out and in again.
    p2p.name = "Dock | Run";
    loop.name = "Block";
    const std::string text = write({p2p, loop});
    int dropped = -1;
    const std::vector<Race> in = read(linesOf(text), &dropped);
    CHECK(in.size() == 2 && dropped == 0 && in[0].name == "Dock   Run" && in[1].loop && in[1].laps == 3, "both races come back");
    CHECK(in.size() == 2 && in[0].gates.size() == p2p.gates.size() && in[0].records.size() == 2 && in[0].best(1)->car == r.car &&
              near(in[0].best(1)->time, r.time, 1e-3), "with their lines and times");
    CHECK(write(in) == text, "writing it again gives the same file");
    const std::vector<Race> odd = read({"", "gate|1|2|3|0|1", "race|Broken|0|0|1", "gate|nan|0|0|0|1", "gate|0|0|0|0|1", "gate|9|9|0|0|1",
                                        "race|One line|0|0|1", "gate|0|0|0|0|1", "race|Good|0|0|1", "gate|0|0|0|0|1", "gate|0|300|0|0|2",
                                        "best|1|1|X|3,nonsense", "best|1|1|X|12.5", "hello"}, &dropped);
    CHECK(odd.size() == 1 && odd[0].name == "Good" && odd[0].records.size() == 1 && dropped == 3, "damaged lines are left out, the rest stays");

    CHECK(timeText(83.456) == "1:23.45" && timeText(0) == "0:00.00" && timeText(3723.5) == "1:02:03.50", "times as text");
    CHECK(gapText(-0.314) == "-0.31" && gapText(1.2) == "+1.20", "gaps as text");
    printf("%d passed, %d failed\n", g_ok, g_bad);
    return g_bad ? 1 : 0;
}
