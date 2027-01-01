#pragma once
// Where the radio is tuned, and everything that moves it. The person's own place and what a borrower laid
// over it are kept apart, so giving the radio back is only forgetting the second.
#include <chrono>

#include "options.hpp"
#include "place.hpp"
#include "wr12.hpp"

namespace ox::radio {
// A transverter that is on and covers this frequency.
struct Transverter {
    int64_t from_hz, to_hz, shift_hz;
    double max_watts;
};

class Tuning {
public:
    enum class Who { person, borrower };

    explicit Tuning(const Options& options) : options_(&options) {}

    Place place;
    int region = 1;     // of the world's band plans
    bool wr12 = false;  // one is there, so the dial goes up to 1 GHz

    // What the radio does now.
    int vfo() const { return over_.vfo.value_or(place.vfo); }
    int64_t hz() const { return over_.hz.value_or(place.vfos[at()].hz); }
    Mode mode() const { return over_.mode.value_or(place.vfos[at()].mode); }
    Group group() const { return group_of(mode()); }
    Edges edges() const { return edges_of(filter(), group(), *options_); }
    int preset() const { return filter().preset; }
    int rit_hz() const { return over_.hz ? 0 : rit_hz_; }
    int step_hz() const;
    // The settings hold one step for each group of modes, and airband one of its own.
    std::string step_name() const;
    const Band* band() const { return band_at(hz(), region); }
    // All the BAND buttons can stop at now, lowest first.
    std::vector<const Band*> all_bands() const;
    std::vector<Range> ranges() const;  // where the dial goes, lowest first
    // Split and XIT are the person's, so they don't count at a frequency a borrower chose.
    bool moved_by_borrower() const { return over_.hz.has_value(); }

    std::vector<Transverter> transverters() const;  // those that are on
    std::optional<Transverter> transverter(int64_t hz) const;
    bool on_wr12(int64_t hz) const;     // whether only a WR12 hears this
    int64_t chip_hz(int64_t hz) const;  // what the chip has to tune to

    // Each refuses with a sentence what the radio can't do. With a vfo, tune() changes that one without
    // switching to it.
    void tune(Who who, int64_t hz, std::optional<Mode> mode = {}, std::optional<int> vfo = {});
    // Whole steps, landing on a multiple of the step. fast: more steps the quicker the clicks come.
    void nudge(Who who, int clicks, bool fast, std::chrono::steady_clock::time_point now);
    void rit(int hz);
    void set_mode(Who who, Mode mode);
    void next_band(Who who, int by);
    void go_to_band(Who who, const std::string& name);
    void use_vfo(Who who, int vfo);
    void copy_vfo();  // makes the other one the same as the one in use
    void set_preset(Who who, int preset);
    void set_edges(Who who, Edges edges);
    // The step before or after the one in use, as a value for step_name().
    int next_step(int by) const;

    // A borrower begins, perhaps on another VFO, or is done. stay keeps where it went.
    void lend(std::optional<int> vfo);
    void give_back(bool stay);
    // The WR12 is gone: whatever is where only that one hears goes back to where it was before.
    void leave_wr12();

private:
    struct Over {
        std::optional<int> vfo;
        std::optional<int64_t> hz;
        std::optional<Mode> mode;
        std::optional<Filter> filter;  // for the group of modes it was set in
        Group filter_group = Group::voice;
    };

    size_t at() const { return static_cast<size_t>(vfo()); }
    const Filter& filter() const;
    void set_filter(Who who, const Filter& f);
    void leave(const Spot& own);
    void remember_without_wr12(size_t vfo, int64_t hz);
    void move(Who who, Spot to, bool new_mode);
    void tune_other(int64_t hz, std::optional<Mode> mode);
    void go(Who who, const Band& band);
    int speed_up(int clicks, std::chrono::steady_clock::time_point now);
    void check(int64_t hz) const;
    bool hears(int64_t hz) const;
    int64_t past_the_gap(int64_t hz, int64_t from) const;

    const Options* options_;
    Over over_;
    UsualMode usual_;
    int rit_hz_ = 0;
    std::chrono::steady_clock::time_point last_click_;
};
}  // namespace ox::radio
