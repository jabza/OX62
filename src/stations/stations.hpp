#pragma once
// The Stations service: org.ox62.Stations. It has nothing on the Send door and asks nobody else to send.
#include <map>
#include <memory>
#include <string>

#include "common/bus.hpp"
#include "common/settings.hpp"
#include "lists.hpp"
#include "places.hpp"
#include "sources.hpp"
#include "update.hpp"

namespace ox::stations {
class Stations {
public:
    explicit Stations(Bus& bus);

private:
    void open_lists();
    void add_looks();
    void add_changes();
    void follow_others();

    void every_second();
    void set_time(time_t now);
    void new_minute(time_t now);
    void announce_lists();
    void find_place();
    void use_place();
    void
    sources_changed();  // Memories, reports, birdies or the place: the name on the screen can be another now
    void tell_here();

    json here() const;
    json place() const;
    json lists() const;
    json country_of(const json& args) const;
    json cb(const json& args) const;
    json birdies() const;
    void add_birdies(const json& args);
    void remove_birdie(int64_t hz);
    void read_birdies();
    void birdies_changed();
    void save_birdies();
    void update_lists();
    void update_ended(bool newer, const std::string& error);

    Service service_;
    Settings settings_;
    Client radio_, memories_;
    Updater updater_;

    ListFile list_;
    std::unique_ptr<Database> towns_;
    Sources sources_;
    time_t searched_ = 0;  // for birdies. 0: never, or they were cleared
    Place place_;
    std::string grid_, country_;  // as they were when place_ was found
    bool has_local_ = false;      // the list has local stations for this country

    int64_t hz_ = 0;  // where the radio is tuned. 0: not known yet
    json here_;       // what was sent last
    time_t minute_ = 0;
    int percent_ = 0;
    std::string message_;  // how the last update went
    bool failed_ = false;
};
}  // namespace ox::stations
