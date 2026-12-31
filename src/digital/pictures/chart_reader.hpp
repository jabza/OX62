#pragma once
// The mode wefax: hands what the radio hears to a ChartFinder on a thread, and its charts to Charts.
#include <memory>

#include "charts.hpp"
#include "digital/reader.hpp"

namespace ox::digital {
class ChartReader : public Reader {
public:
    ChartReader(Loop& loop, bool under_way, const std::shared_ptr<Charts>& charts);
    ~ChartReader() override;  // what has come of a chart is finished all the same

    void hear(const Sound& piece) override;
    void moved() override;

private:
    struct Inside;
    std::unique_ptr<Inside> inside_;
};
}  // namespace ox::digital
