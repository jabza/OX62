#pragma once
// Updating OX62: looks on GitHub for a newer version, brings it to the spare system copy with RAUC, and goes
// back. Nothing is ever installed, and the radio never restarted, unless somebody asks for it.
#include <memory>
#include <optional>
#include <string>

#include "fetch.hpp"
#include "kept.hpp"
#include "remote.hpp"
#include "screen.hpp"
#include "trial.hpp"
#include "units.hpp"

namespace ox::system {
// Whether version a comes after b: "1.10.0" after "1.9.2".
bool newer(const std::string& a, const std::string& b);

struct Release {
    std::string version, what, url;
    double bytes = 0;
};
// The newest version in GitHub's list of releases. The lists of stations are released there too, so not each
// has a version of OX62 in it.
std::optional<Release> newest_release(const std::string& text);

// Radio's word about the power, for those who mustn't run out of it.
struct Power {
    double percent = 0;
    bool plugged_in = false;
};

struct UpdateTimes {
    Millis first_look{120'000};
    Millis look_every{24 * 3'600'000};
    Millis again_after_failure{3'600'000};
    Millis go_on_after{5'000};  // a download that was cut off
};

class Updates {
public:
    // where: release_list(), or empty for a version that was made without one.
    Updates(Bus& bus, Kept& kept, Units& units, Screen& screen, Trial& trial, Remote& rauc,
            std::string version, std::string where, std::function<Power()> power,
            std::function<void()> changed, UpdateTimes times = {});

    json status() const;
    void check(bool asked);
    void install();
    void stop();
    void go_back();
    // This version starts from now on. Holding VOL while switching on starts the older one, but only that
    // once.
    void stay();

private:
    void look_later(Millis when);
    void on_release(const Fetched& f, bool asked);
    void download();
    void hand_over();
    bool installing() const;
    void on_progress(const json& changed);
    void on_completed(int result);
    void failed(const std::string& error);
    void finish(bool ok, const std::string& words);
    std::string file() const;
    void ask_what_starts_next();

    Loop& loop_;
    Kept& kept_;
    Units& units_;
    Screen& screen_;
    Trial& trial_;
    Remote& rauc_;
    std::string version_, where_;
    std::function<Power()> power_;
    std::function<void()> changed_;
    UpdateTimes times_;
    std::unique_ptr<Fetch> fetch_;
    std::optional<Release> ready_;
    bool looked_ = false;  // since the start
    Progress progress_;
    std::string written_over_;  // the version that was on the other copy until now
    std::string restart_to_;    // the version that was installed just now, and starts next
    std::string next_copy_;     // what starts by itself: not this one when VOL was held. Empty: nobody knows
    int tries_ = 0;
    double download_began_ = 0, had_ = 0;
    Loop::Id next_look_ = 0, again_ = 0;
    Bus::Watch installer_there_;
};
}  // namespace ox::system
