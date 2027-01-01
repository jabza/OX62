#pragma once
// The sun's figures and the forecast, for whoever needs them: Bands, and Explore. The figures come from NOAA
// once a day, and once an hour while somebody looks at them. Nothing about the person is sent: the forecast
// is worked out here.
#include <functional>
#include <map>
#include <string>

#include "../clock.hpp"
#include "../fetch/fetcher.hpp"
#include "../store.hpp"
#include "../worker.hpp"
#include "sun.hpp"
#include "voacap.hpp"

namespace ox::online {
class Sky {
public:
    // card: where the figures are kept. changed is called when there are new ones.
    Sky(Loop& loop, const Clock& clock, Fetcher& fetcher, const Store& card, Voacap voacap,
        std::function<void()> changed);
    ~Sky();

    void watched(bool on);  // somebody looks at the figures

    // Each only as long as it's good: K for 6 hours, a flare for one. A flare only from M1 on, as nobody
    // notices a smaller one.
    std::optional<Figure> k() const;
    std::optional<Figure> flux() const;
    std::optional<Flare> flare() const;
    double sunspots() const;  // expected in this month, what the forecast counts with

    double fetched() const;     // the oldest of what is shown, UTC, 0 when nothing was ever fetched
    std::string state() const;  // "ok", "getting", "no_internet" or "no_answer"

    // deck's circuits and hours. The rest, this month and its sunspots, is filled in here. fn gets nothing
    // when it couldn't be worked out, and is never called before this is done.
    void forecast(Deck deck, std::function<void(std::optional<Signals>)> fn);
    bool can_forecast() const { return voacap_.is_there() && clock_.is_set(); }

private:
    struct File {
        const char *name, *path;
        double good_s;  // so long it isn't fetched again while somebody looks
        bool daily;     // otherwise once a day, or also only after good_s
        bool (*right)(const std::string& body);
        std::optional<Stored> kept{};
        bool asking = false, failed = false;
        double again = 0;  // UTC, not before
    };
    const File& file(const std::string& name) const;
    void look();
    void fetch(File& file);
    std::string body(const std::string& name) const;
    void read();

    Loop& loop_;
    const Clock& clock_;
    Fetcher& fetcher_;
    const Store& card_;
    Voacap voacap_;
    std::function<void()> changed_;
    std::vector<File> files_;
    bool watched_ = false;
    Loop::Id timer_ = 0;

    Sunspots sunspots_;
    std::optional<Figure> k_, flux_;
    std::optional<Flare> flare_;
    Worker worker_;
};
}  // namespace ox::online
