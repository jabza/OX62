#pragma once
// Fault reports: what a service said before it stopped, without anything that says who or where you are. They
// stay on the radio. Only you can take one off, on the web page.
#include <functional>
#include <string>
#include <vector>

#include "common/bus.hpp"
#include "common/loop.hpp"
#include "screen.hpp"

namespace ox::system {
// Each of the words becomes [removed], in capitals or not, as it is or as JSON writes it. Words of up to 3
// letters only where they stand alone. A long grid square goes in its short form too.
std::string without_words(const std::string& text, const std::vector<std::string>& words);

// The words of this radio's owner, for reports that are made while nothing may be running any more. They stay
// on the card, where only root can read them, because the likeliest time for a crash is before anybody can be
// asked.
void keep_private_words(const std::vector<std::string>& words);

struct LogLine {
    std::string start;  // which switching on it belongs to
    double seconds;     // since then
    int64_t time;
    std::string from, text;
};
// As a report shows it: every start with its lines, the newest start first. The lines come newest first.
std::string as_text(const std::vector<LogLine>& newest_first);

// `ox62-system --fault-report UNIT`, which systemd runs each time a service stops when it shouldn't.
int report_fault(const std::string& unit);

// The newest reports, and a word on the screen about each new one that a service left.
class Faults {
public:
    Faults(Loop& loop, Screen& screen, std::function<void()> changed);
    ~Faults();
    json list() const { return reports_; }  // [{id, time, part, version, why, bytes}]
    std::string text(const std::string& id) const;
    // For what isn't a crash: the latest log of everything, also of earlier starts. Its id comes back.
    std::string save(const std::string& note);

private:
    void look();
    Loop& loop_;
    Screen& screen_;
    std::function<void()> changed_;
    json reports_ = json::array();
    int notify_ = -1;
};
}  // namespace ox::system
