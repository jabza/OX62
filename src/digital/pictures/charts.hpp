#pragma once
// Weather charts as files, and what the Look `chart` says of the last one. While a chart comes in, its file
// grows. Once all of it is here it is drawn again from its sound, better, and gets a mark. That takes
// seconds, on a thread of its own, and goes on when the mode has been closed.
#include <functional>
#include <memory>

#include "chart_finder.hpp"
#include "common/bus.hpp"
#include "digital/worker.hpp"
#include "store.hpp"

namespace ox::digital {
// How good a chart is, by its grain: 0 to 100. From 70 it's good, from 30 fair.
int mark_of(float grain);

class Charts {
public:
    // hz: where the radio is. changed gets what `chart` says now, or something newer about an earlier one:
    // its `file` says which it is.
    Charts(Loop& loop, Store& store, std::function<int64_t()> hz, std::function<void(const json&)> changed);

    void drawn(ChartNow chart);
    const json& now() const { return now_; }  // null: none yet

private:
    void finished(const json& about, Chart chart);

    Store& store_;
    std::function<int64_t()> hz_;
    std::function<void(const json&)> changed_;
    int number_ = 0;
    json now_;
    Worker finisher_;
};
}  // namespace ox::digital
