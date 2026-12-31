// SSTV and its pictures, HFDL's aircraft, and what other services have read here: weather charts, ship
// warnings and the time stations.
#include <memory>
#include <string>

#include "chart_reader.hpp"
#include "common/paths.hpp"
#include "digital/digital.hpp"
#include "hfdl_mode.hpp"
#include "navtex_reader.hpp"
#include "sstv_mode.hpp"
#include "time_station.hpp"

namespace ox::digital {
namespace {
void only_system(const Caller& caller) {
    if (caller.user != "root") throw Refused("Only the clock in Settings asks for that.");
}

class Pictures : public Part {
public:
    explicit Pictures(Digital& digital)
        : digital_(digital),
          store_(digital.loop(), paths::data("pictures"),
                 [&digital] { digital.service().changed("pictures"); }),
          sstv_(digital, store_),
          hfdl_(digital),
          charts_(std::make_shared<Charts>(
              digital.loop(), store_, [this] { return hz_; },
              [&digital](const json& now) { digital.service().changed("chart", now); })),
          time_station_(digital,
                        [&digital](const json& now) { digital.service().changed("time_station", now); }) {
        Service& service = digital.service();
        service.look("chart", [this](const json&, const Caller&) { return charts_->now(); });
        service.look("warnings",
                     [this](const json&, const Caller&) { return warnings_.list(digital_.clock().now()); });
        service.look("time_station", [this](const json&, const Caller&) { return time_station_.now(); });
        digital.on_listen("time_station_start", [this](const json&, const Caller& caller) -> json {
            only_system(caller);
            time_station_.start(caller);
            return nullptr;
        });
        digital.on_listen("time_station_stop", [this](const json&, const Caller& caller) -> json {
            only_system(caller);
            time_station_.stop();
            return nullptr;
        });
    }

    std::vector<Mode> modes() override {
        std::vector<Mode> all{sstv_.mode(), hfdl_.mode()};
        // "now" joins a chart that is under way. Without it, one is drawn from its beginning.
        all.push_back(for_others("wefax", "Weather charts", [this](const Start& start) {
            return std::make_unique<ChartReader>(start.loop, start.kind == "now", charts_);
        }));
        all.back().kinds = {{}, {.name = "now"}};
        all.push_back(for_others("navtex", "Ship warnings", [this](const Start& start) {
            return std::make_unique<NavtexReader>(start.loop, [this](Warning w) {
                if (warnings_.add(std::move(w))) digital_.service().changed("warnings");
            });
        }));
        all.push_back(for_others("time_station", "Time station",
                                 [this](const Start& start) { return time_station_.reader(start); }));
        return all;
    }

    void opened() override { moved(); }
    void moved() override {
        hz_ = digital_.open_now()->hz;
        if (digital_.open_now()->mode->name == "hfdl") hfdl_.begins();
    }
    void closed() override {
        sstv_.closed();
        time_station_.closed();
    }
    void read(const Picture& picture) override { sstv_.read(picture); }

private:
    // Only another service opens these.
    template <class Fn>
    static Mode for_others(const std::string& name, const std::string& label, Fn reader) {
        Mode m;
        m.name = name;
        m.label = label;
        m.for_a_person = false;
        m.mark_hz = 0;
        m.reader = reader;
        return m;
    }

    Digital& digital_;
    int64_t hz_ = 0;  // where the open mode is, or the last one was
    Store store_;
    SstvMode sstv_;
    HfdlMode hfdl_;
    std::shared_ptr<Charts> charts_;
    Warnings warnings_;
    TimeStation time_station_;
};
}  // namespace

std::unique_ptr<Part> pictures_part(Digital& digital) {
    return std::make_unique<Pictures>(digital);
}
}  // namespace ox::digital
