#pragma once
// The Noise finder's Hunt: a quiet spot between the stations, heard in AM, and how strong it is there while
// somebody walks around with the radio.
#include <functional>
#include <optional>
#include <string>

#include "around.hpp"
#include "hunt.hpp"
#include "noise.hpp"
#include "receiver.hpp"

namespace ox::scanner {
class NoiseWalk : public Job {
public:
    NoiseWalk(Bus& bus, Receiver& receiver, const Around& around, std::function<void()> changed);
    ~NoiseWalk() override;

    // On this ham band, or on the next one up with "higher". It can go to another one while it runs.
    void start(const std::string& band, bool by_mcp);
    void stop();
    void mark();
    void clear();
    bool running() const { return receiver_.has(*this); }
    bool by_mcp() const { return by_mcp_; }
    json look() const;

    void has_it() override;
    void lost(const std::string& why) override;
    void reading(double dbm) override;
    void picture(const Line& line) override;
    void person_tuned(const Spot& to) override;

private:
    void find_a_spot();
    void attenuate(double dbm);
    const NoisePlace* next_up() const;

    Loop& loop_;
    Receiver& receiver_;
    const Around& around_;
    std::function<void()> changed_;
    bool by_mcp_ = false, looking_ = false;
    NoisePlace place_;
    std::vector<NoisePlace> places_;  // the ham bands, lowest first
    int64_t hz_ = 0;
    Mean mean_;
    Hunt hunt_;
    bool att_ = false;
    Ms switched_ = 0, last_sign_ = 0, tuned_ = 0;
    std::string why_;
    Loop::Id ticking_ = 0;
};
}  // namespace ox::scanner
