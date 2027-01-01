#pragma once
// The Noise finder's Bands: it goes once through the ham bands for the spectrum, then again, and then listens
// for the buzz of the mains. What that may be is in noise.hpp.
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "around.hpp"
#include "engine.hpp"
#include "kept.hpp"
#include "noise.hpp"
#include "receiver.hpp"

namespace ox::scanner {
class NoiseMeter : public Job {
public:
    NoiseMeter(Bus& bus, Receiver& receiver, Kept& kept, const Around& around, std::function<void()> changed);
    ~NoiseMeter() override;

    void start(bool by_mcp);
    void stop();  // and keeps what it found before
    void keep();  // to compare with from now on
    bool running() const { return receiver_.has(*this); }
    bool by_mcp() const { return by_mcp_; }
    json look() const;
    // The band with the most noise for that band, or empty before it has measured.
    std::string worst() const;

    void has_it() override;
    void lost(const std::string& why) override;
    void reading(double) override {}
    void picture(const Line& line) override;

private:
    struct Found {
        int64_t at = 0;  // UTC seconds
        std::vector<BandNoise> bands;
        NoiseKind kind;
        bool day = false;
    };
    void go_there();
    void tick();
    void listen_there();
    void heard_it(const std::string& file);
    void finish();
    void ends(const std::string& why);

    Loop& loop_;
    Receiver& receiver_;
    Kept& kept_;
    const Around& around_;
    Client sound_;
    std::function<void()> changed_;

    bool by_mcp_ = false;
    std::vector<NoisePlace> places_;
    std::vector<NoiseSeen> seen_;
    std::vector<BandNoise> loudest_;  // where it listens, after the pictures
    std::vector<NoiseHeard> heard_;
    size_t step_ = 0;  // through the places, twice
    Mean mean_;
    Ms tuned_ = 0, last_picture_ = 0;
    std::optional<Ms> recording_;  // since then
    std::optional<Found> found_;
    std::string why_;  // it ended too early
    Loop::Id ticking_ = 0;
};
}  // namespace ox::scanner
