#pragma once
// Antenna check: sends about one watt across a band, and says in words where the antenna works best.
//
// What is on D-Bus is in docs/services.md. Only Send `start` leads to a signal.
#include <map>
#include <string>

#include "asker.hpp"
#include "common/settings.hpp"
#include "kept.hpp"
#include "sweeping.hpp"

namespace ox::antenna {
class Antenna {
public:
    explicit Antenna(Bus& bus, const Pace& pace = {});

private:
    struct OfABand {
        std::optional<Sweep> last, before, kept;
    };

    void offer();
    void remember(const json& kept);
    void keep_it();
    void radio_says(const json& state);
    void settings_changed();

    void start(const json& args, const Caller& caller);
    json keep();
    void swept(const std::vector<Swept>& all);
    void changed();

    bool all_bands() const { return show_ == "all_bands"; }
    std::string cannot_start() const;
    Sweeping::Plan plan() const;
    json state() const;
    json sweeps() const;

    Service service_;
    Settings settings_;
    Client radio_;
    Asker asker_;
    Sweeping sweeping_;

    std::string show_ = "one_band", compare_ = "last";
    int width_hz_ = 0;
    bool repeat_ = false;
    std::map<std::string, OfABand> bands_;

    json radio_state_, told_;
    int64_t hz_ = 0;  // where the person is tuned, also while this has the radio
    bool chip_answers_ = false;
    Allowed allowed_;
    Kept kept_;  // the last, as it begins all of it
};
}  // namespace ox::antenna
