#pragma once
// WWV's date and time from several minutes laid on one another. Each minute alone may be unreadable; together
// they have to fit one moment, with the change of the hour, the day and the year in between.
#include <array>
#include <ctime>
#include <optional>
#include <vector>

#include "time_code.hpp"

namespace ox::digital {
class WwvDate {
public:
    void add(int minute, const MinuteLevels& levels);  // counted from the first one that was heard
    std::optional<std::time_t> look() const;           // the beginning of minute 0, when it stands out

private:
    struct Minute {
        int n;
        // How sure: + when it was still sounding there, - when not.
        std::array<float, 60> one;     // after 0.2 s: a 1 or a marker
        std::array<float, 60> marker;  // after 0.5 s
    };
    std::optional<double> noise() const;

    std::vector<Minute> all_;
};
}  // namespace ox::digital
