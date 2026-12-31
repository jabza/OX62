#pragma once
// What the double knob changes on the main screen: the outer ring goes through its own list, and a number on
// one of the five buttons can be given to it as well.
#include <optional>

#include "filter_knob.hpp"
#include "memory_steps.hpp"
#include "tuning.hpp"

namespace ox {
class KnobJobs {
public:
    // clang-format off
    enum class Job {
        zoom, width, rit, watts, memories, brightness,                      // its own list, in this order
        shift, nr_strength, nb_strength, speed, tone, tone_volume, break_in  // only from a button
    };
    // clang-format on
    KnobJobs(Services& services, const Known& known)
        : filter(services, known), services_(services), known_(known), memories_(services, known) {}
    void follow();  // before every picture
    bool moves() const { return filter.moves() || rit_.waits() || memories_.moves(); }

    KnobLook look() const { return {name(job()), value(job()), true}; }
    std::string name(Job job) const;
    std::string value(Job job) const;
    void turn(const Turn& turn);

    bool has(Job job) const { return picked_ == job; }
    void pick(Job job) { picked_ = job; }  // from a button
    void let_go() { picked_.reset(); }

    FilterKnob filter;

private:
    Job job() const { return picked_.value_or(listed_); }

    Services& services_;
    const Known& known_;
    Job listed_ = Job::zoom;
    std::optional<Job> picked_;
    Wished<int> rit_;
    MemorySteps memories_;
};
}  // namespace ox
