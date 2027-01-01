#pragma once
// ox62-scanner: everything that listens by going from one frequency to the next. Scanner, CB channels, the
// search for birdies, the Noise finder and Watch are one service, as the radio can only do one of them.
//
// It can never send: it has no Send at any door, and the radio is borrowed with sending blocked. What is at
// its doors is in docs/services.md.
#include <map>
#include <set>
#include <string>

#include "around.hpp"
#include "birdie_finder.hpp"
#include "common/bus.hpp"
#include "common/settings.hpp"
#include "kept.hpp"
#include "noise_meter.hpp"
#include "noise_walk.hpp"
#include "receiver.hpp"
#include "scan.hpp"
#include "watcher.hpp"

namespace ox::scanner {
class Scanner {
public:
    explicit Scanner(Bus& bus);
    ~Scanner();

private:
    void offer_looks();
    void offer_scan();
    void offer_noise();
    void offer_watch();
    void open(const Caller& caller);
    void close(const std::string& caller);
    void make_way(const Caller& caller, const Job& for_this);
    void not_over_a_person(const Caller& caller) const;
    void noise_for(const Caller& caller);
    // Whoever follows it asks again. Not more than a few times a second.
    void tell(const std::string& what);

    Loop& loop_;
    Settings settings_;
    Receiver receiver_;
    Around around_;
    Kept kept_;
    Scan scan_;
    BirdieFinder birdies_;
    NoiseMeter meter_;
    NoiseWalk walk_;
    Watcher watcher_;
    Service service_;

    struct Opener {
        bool mcp = false;
        Bus::Watch gone;
    };
    std::map<std::string, Opener> open_;  // by D-Bus's name for who has the app open
    Bus::Watch noise_gone_;               // whoever started it
    std::set<std::string> to_tell_;
    Loop::Id telling_ = 0;
};
}  // namespace ox::scanner
