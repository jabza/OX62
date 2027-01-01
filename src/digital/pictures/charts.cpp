#include "charts.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace ox::digital {
namespace {
const About growing{"Weather chart", false, false};
}

int mark_of(float grain) {
    double mark = 0;
    if (grain <= 7)
        mark = 100 - 30 * grain / 7;
    else if (grain <= 14)
        mark = 70 - 40 * (grain - 7) / 7;
    else
        mark = 30 - 6 * (grain - 14);
    return static_cast<int>(std::lround(std::clamp(mark, 0.0, 100.0)));
}

Charts::Charts(Loop& loop, Store& store, std::function<int64_t()> hz,
               std::function<void(const json&)> changed)
    : store_(store), hz_(std::move(hz)), changed_(std::move(changed)), finisher_(loop) {}

void Charts::drawn(ChartNow chart) {
    if (now_.is_null() || chart.number != number_) {
        number_ = chart.number;
        now_ = {{"file", store_.begin(chart.time, hz_(), true)},
                {"time", chart.time},
                {"hz", hz_()},
                {"complete", false},
                {"mark", nullptr}};
    }
    now_["lines"] = chart.picture.h;
    now_["ended"] = false;
    const std::string file = now_["file"];
    if (chart.ended || !store_.busy()) store_.put(file, std::move(chart.picture), growing, false);
    changed_(now_);
    if (!chart.ended) return;
    finisher_.work([this, about = now_, sound = std::move(chart.sound)]() mutable {
        Chart done = finish_chart(std::move(sound), [this] { return finisher_.ending(); });
        finisher_.tell([this, about, done = std::move(done)]() mutable { finished(about, std::move(done)); });
    });
    number_ = 0;
}

// about is the one that has ended. Another one may be coming in by now.
void Charts::finished(const json& before, Chart chart) {
    json about = before;
    const std::string file = about["file"];
    const bool complete = chart.whole_beginning && chart.stopped;
    about.update({{"ended", true},
                  {"lines", chart.picture.h},
                  {"complete", complete},
                  {"mark", chart.picture.h ? mark_of(chart.grain) : 0}});
    const auto tell = [this, about, file] {
        if (now_.value("file", "") == file) now_ = about;
        changed_(about);
    };
    if (!chart.picture.h) {
        store_.drop(file);
        return tell();
    }
    // It's told once the file is what it says.
    store_.put(file, std::move(chart.picture), {"Weather chart", complete, false}, true,
               [tell](const std::string&) { tell(); });
}
}  // namespace ox::digital
