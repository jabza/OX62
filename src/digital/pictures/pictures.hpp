#pragma once
// This part: SSTV and its pictures, HFDL's aircraft, and what other services have read here: weather charts,
// ship warnings and the time stations.
#include <memory>
#include <vector>

#include "charts.hpp"
#include "digital/digital.hpp"
#include "hfdl_mode.hpp"
#include "sstv_mode.hpp"
#include "store.hpp"
#include "time_station.hpp"
#include "warnings.hpp"

namespace ox::digital {
class Pictures : public Part {
public:
    explicit Pictures(Digital& digital);

    std::vector<Mode> modes() override;
    void opened() override { moved(); }
    void moved() override;
    void closed() override;
    void read(const Picture& picture) override { sstv_.read(picture); }

private:
    Digital& digital_;
    int64_t hz_ = 0;  // where the open mode is, or the last one was
    Store store_;
    SstvMode sstv_;
    HfdlMode hfdl_;
    std::shared_ptr<Charts> charts_;
    Warnings warnings_;
    TimeStation time_station_;
};
}  // namespace ox::digital
