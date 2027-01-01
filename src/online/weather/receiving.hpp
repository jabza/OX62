#pragma once
// The radio borrowed for weather charts or ship warnings, as long as one of these exists. Digital reads them.
// A touch at the radio ends it, and so does whoever else takes the radio or Digital.
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "../borrow.hpp"
#include "common/bus.hpp"
#include "plan.hpp"

namespace ox::online::weather {
class Receiving {
public:
    // what: "charts" or "ships". hz: the station's own frequency, 0 to follow the timetable.
    // changed: hz() is another one. ended: why, and then this may be deleted from in there.
    Receiving(Online& online, std::string what, int64_t hz, std::function<void()> changed,
              std::function<void(const std::string&)> ended);
    ~Receiving();
    Receiving(const Receiving&) = delete;
    Receiving& operator=(const Receiving&) = delete;

    const std::string& what() const { return what_; }
    int64_t hz() const { return hz_; }
    void go_to(int64_t hz);  // another one, or 0 for the timetable

    // When the chart began that is coming in now. Nothing: none is.
    void chart_is_coming(std::optional<double> began) { coming_ = began; }

private:
    void borrow(const json& filter);
    void there();
    void follow();
    void tune(int64_t hz);
    void end(const std::string& why);

    Online& online_;
    Client digital_;
    std::string what_;
    int64_t hz_ = 0;
    std::function<void()> changed_;
    std::function<void(const std::string&)> ended_;
    std::unique_ptr<Borrow> borrow_;
    std::optional<Follow> plan_;
    std::optional<double> coming_;
    bool asked_ = false, opened_ = false, over_ = false;
    Loop::Id timer_ = 0;
    std::shared_ptr<void> alive_ = std::make_shared<char>();
};
}  // namespace ox::online::weather
