#pragma once
// The 18 beacons of the NCDXF and the IARU: who is on the air where and when, and how well each was heard.
// They take turns of 10 seconds on five frequencies, by the clock: a callsign, then a second each with 100,
// 10, 1 and 0.1 watts. So one signal meter and the right time tell them apart, and how little power would do.
#include <array>
#include <cstdint>
#include <deque>
#include <nlohmann/json.hpp>
#include <vector>

namespace ox::online::bands {
struct Beacon {
    const char *call, *place, *grid;
};
constexpr int beacon_count = 18, beacon_band_count = 5;
extern const std::array<Beacon, beacon_count> beacons;

struct BeaconBand {
    const char* name;
    int64_t hz;
};
constexpr std::array<BeaconBand, beacon_band_count> beacon_bands{{{"20m", 14'100'000},
                                                                  {"17m", 18'110'000},
                                                                  {"15m", 21'150'000},
                                                                  {"12m", 24'930'000},
                                                                  {"10m", 28'200'000}}};
constexpr double beacon_turn_s = 10, beacon_round_s = 180;

int beacon_on(int band, double utc);         // who is on the air there
int beacon_band_of(int beacon, double utc);  // where this one is now, or -1
int beacon_band_at(int64_t hz);              // or -1

struct Heard {
    double when = 0;  // the turn that says so, UTC. 0: not listened for yet
    bool heard = false;
    int snr_db = 0;  // over the noise
};
double weakest_power_w(int snr_db);  // the weakest of its four that could still be heard

// Listens to the signal meter.
class Scores {
public:
    void sample(double utc, int band, float dbm);
    // The radio was turned, or sent. What is left of this turn doesn't count, unless it had just begun.
    void retuned(double utc);

    const Heard& of(int beacon, int band) const { return heard_.at(beacon).at(band); }

    // To go on where the service was when it has to start again.
    nlohmann::json kept() const;
    void take_kept(const nlohmann::json& kept);

private:
    enum class State { fresh, counting, spoilt };  // fresh: the band of its first sample counts
    struct Turn {
        int64_t number = -1;
        int band = -1;
        State state = State::fresh;
        std::vector<float> dbm;
    };
    void begin(int64_t number);
    void score();
    std::array<std::array<Heard, beacon_band_count>, beacon_count> heard_{};
    std::array<std::deque<float>, beacon_band_count> loud_;  // of each band's last turns
    Turn turn_;
};

// Where to listen now. choice: a band, or -1 for all in turn, a round on each. follow: a beacon that is
// listened to whenever it's on, or -1.
int band_to_hear(int choice, int follow, double utc);
}  // namespace ox::online::bands
