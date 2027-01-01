#include "stations.hpp"

#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>

#include "broadcasts.hpp"
#include "callsigns.hpp"
#include "common/bands.hpp"
#include "common/log.hpp"
#include "common/paths.hpp"
#include "common/releases.hpp"
#include "common/who.hpp"
#include "find.hpp"
#include "names.hpp"
#include "number.hpp"
#include "special.hpp"
#include "spots.hpp"

namespace ox::stations {
namespace {
constexpr size_t most_birdies = 2048, most_names = 100, most_asked = 200, most_calls = 100;
constexpr int64_t birdie_width = 150;  // two within this are one

std::string birdies_file() {
    return paths::data("stations/birdies.json");
}

json level_json(const Birdie& b) {
    return b.dbm ? json(*b.dbm) : json();
}

// {"birdies": [{"hz": 7100000, "dbm": -104}, ...]}. Throws when one of them is none.
std::vector<Birdie> birdies_in(const json& args) {
    std::vector<Birdie> out;
    for (const json& b : args.at("birdies")) {
        Birdie birdie{whole(b.at("hz")), {}};
        if (b.contains("dbm") && !b["dbm"].is_null()) birdie.dbm = b["dbm"].get<double>();
        if (birdie.hz > 0) out.push_back(birdie);
    }
    return out;
}

json name_json(const Name& n) {
    return {{"hz", n.kind == "band" ? json() : json(n.hz)},
            {"name", n.name},
            {"kind", n.kind},
            {"detail", n.detail},
            {"mode", n.mode}};
}

Kinds kinds_in(const json& args) {
    return args.contains("kinds") ? args["kinds"].get<Kinds>() : Kinds{};
}

// "AS GB GG": whether one of them is it.
bool has_word(const std::string& words, const std::string& word) {
    return !word.empty() && (" " + words + " ").find(" " + word + " ") != std::string::npos;
}

time_t date_time(const std::string& date) {
    tm t{};
    return strptime(date.c_str(), "%Y-%m-%d", &t) ? timegm(&t) : 0;
}
}  // namespace

Stations::Stations(Bus& bus)
    : service_(bus, "Stations"),
      settings_(bus),
      radio_(bus, "Radio"),
      memories_(bus, "Settings"),
      updater_(bus.loop()) {
    read_birdies();
    towns_ = open_towns(paths::share("towns.db"));
    open_lists();
    use_place();
    add_looks();
    add_changes();
    service_.start();
    follow_others();
    bus.loop().every(Millis(1000), [this] { every_second(); });
}

void Stations::open_lists() {
    sources_.timetable = {};
    list_ = {};
    list_ = open_newest(paths::share("stations.db"), paths::data("stations/stations.db"));
    if (list_.db) try {
            sources_.timetable = Timetable(*list_.db);
        } catch (const std::exception& e) {
            log_error(std::string("the station lists can't be read: ") + e.what());
            list_ = {};
        }
    else
        log_warning("there are no station lists");
    set_time(std::time(nullptr));
}

void Stations::follow_others() {
    settings_.on("me.", [this](const std::string&, const json&) { find_place(); });
    settings_.when_ready([this] { find_place(); });
    memories_.follow("memories", [this](const json& all) {
        sources_.memories.clear();
        for (const json& m : all)
            sources_.memories.push_back(
                {m.value("id", 0), whole(m, "hz", 0), m.value("name", ""), m.value("mode", "")});
        sources_changed();
    });
    radio_.follow("state", [this](const json& state) {
        hz_ = whole(state, "hz", 0);
        tell_here();
    });
}

// ---- What changes by itself

void Stations::every_second() {
    // Once a second, so that the minute is right within one, also after the clock was set.
    const time_t now = std::time(nullptr);
    if (now / 60 != minute_) new_minute(now);
}

void Stations::set_time(time_t now) {
    minute_ = now / 60;
    sources_.now.set(now / 60 * 60);
    sources_.timetable.set_time(sources_.now);
}

void Stations::new_minute(time_t now) {
    set_time(now);
    if (drop_old_spots(sources_.spots, now)) {
        sources_.gather();
        service_.changed("activity");
    }
    announce_lists();
    tell_here();
}

void Stations::announce_lists() {
    for (const char* list : {"local", "countries", "global", "special", "aircraft", "volmet"})
        service_.changed(list);
}

void Stations::find_place() {
    std::string grid = settings_.get<std::string>("me.grid", ""),
                country = settings_.get<std::string>("me.country", "auto");
    if (country == "auto") country.clear();
    if (grid == grid_ && country == country_) return;
    grid_ = grid;
    country_ = country;
    use_place();
    service_.changed("place", place());
    service_.changed("lists", lists());
    announce_lists();
}

void Stations::use_place() {
    try {
        place_ = stations::find_place(towns_.get(), grid_, country_);
    } catch (const BadFile& e) {
        // The names of the frequencies don't need the towns, and the square still says where this is.
        log_error(std::string("towns.db: ") + e.what());
        towns_.reset();
        place_ = stations::find_place(nullptr, grid_, country_);
    }
    sources_.region = place_.region;
    sources_.aircraft_area = aircraft_area(place_);
    sources_.cb = &own_cb_plan(place_.cc, place_.region);
    sources_.timetable.set_place(place_.at);
    sources_.local.clear();
    has_local_ = list_.db && has_word(info(*list_.db, "local"), place_.cc);
    // A country alone is no place: its capital's stations could be a thousand kilometres away.
    if (list_.db && place_.at && place_.grid_known)
        sources_.local = local_stations(*list_.db, *place_.at, place_.whole_square);
    sources_changed();
}

void Stations::sources_changed() {
    sources_.gather();
    tell_here();
}

void Stations::tell_here() {
    json now = here();
    if (now == here_) return;
    here_ = std::move(now);
    service_.changed("here", here_);
}

// ---- What others ask

json Stations::here() const {
    return hz_ ? name_json(name_at(hz_, sources_)) : json();
}

json Stations::place() const {
    json p{{"grid", place_.grid}, {"cc", place_.cc},     {"country", place_.country}, {"zone", place_.zone},
           {"town", place_.town}, {"area", place_.area}, {"region", place_.region},   {"sure", place_.sure},
           {"lat", nullptr},      {"lon", nullptr}};
    if (place_.at) p["lat"] = place_.at->lat, p["lon"] = place_.at->lon;
    return p;
}

json Stations::lists() const {
    const time_t end = sources_.timetable.season_end();
    return {{"made_time", list_.db ? json(date_time(list_.made)) : json()},
            {"season", list_.db ? info(*list_.db, "schedule") : ""},
            {"season_over", end && std::time(nullptr) >= end},
            {"from", !list_.db          ? "none"
                     : list_.downloaded ? "download"
                                        : "system"},
            {"local_here", has_local_},
            {"updating", updater_.running()},
            {"percent", percent_},
            {"message", message_},
            {"failed", failed_}};
}

json Stations::cb(const json& args) const {
    const std::string id = args.value("plan", "");
    const CbPlan* plan = id.empty() ? sources_.cb : cb_plan(id);
    if (!plan) throw Refused("There is no such plan.");
    json channels = json::array();
    for (const CbChannel& c : plan->channels)
        channels.push_back(
            {{"n", c.n}, {"hz", c.hz}, {"mode", c.mode}, {"modes", c.modes}, {"used_for", c.used_for}});
    return {{"plan", plan->id}, {"name", plan->name}, {"own", plan == sources_.cb}, {"channels", channels}};
}

json Stations::country_of(const json& args) const {
    json out = json::array();
    if (!list_.db) return out;
    const auto& calls = args.at("calls");
    for (size_t i = 0; i < std::min(calls.size(), most_calls); ++i) {
        const std::string call = calls[i];
        const auto c = stations::country_of(*list_.db, call);
        if (!c) {
            out.push_back({{"call", call}, {"name", ""}});
            continue;
        }
        out.push_back({{"call", call},
                       {"prefix", c->prefix},
                       {"name", c->name},
                       {"iso", c->iso},
                       {"continent", c->continent},
                       {"cq", c->cq},
                       {"itu", c->itu},
                       {"lat", c->middle.lat},
                       {"lon", c->middle.lon}});
    }
    return out;
}

void Stations::add_looks() {
    const auto look = [this](const char* what, auto fn) {
        service_.look(what, [fn](const json& args, const Caller&) -> json { return fn(args); });
    };
    look("here", [this](const json&) { return here(); });
    look("name", [this](const json& args) {
        const json& hz = args.at("hz");
        const Kinds kinds = kinds_in(args);
        if (!hz.is_array()) return name_json(name_at(whole(hz), sources_, kinds));
        json out = json::array();
        for (size_t i = 0; i < std::min(hz.size(), most_asked); ++i)
            out.push_back(name_json(name_at(whole(hz[i]), sources_, kinds)));
        return out;
    });
    look("names", [this](const json& args) {
        const size_t max = count(args, "max", most_names, most_names);
        json out = json::array();
        for (const Name& n :
             names_between(whole(args.at("from")), whole(args.at("to")), sources_, kinds_in(args), max))
            out.push_back({{"hz", n.hz}, {"name", n.name}, {"kind", n.kind}});
        return out;
    });
    look("find", [this](const json& args) { return find(args, sources_); });
    look("station", [this](const json& args) { return one_station(args, sources_); });
    look("global", [this](const json& args) { return global_list(args, sources_); });
    look("countries", [this](const json& args) { return country_list(args, sources_); });
    look("special", [this](const json& args) { return special_list(args, sources_); });
    look("aircraft", [this](const json& args) { return aircraft_list(args, sources_); });
    look("volmet", [this](const json&) {
        return volmet_list(sources_, place_.at && !sun_up(*place_.at, sources_.now.now()));
    });
    look("local", [this](const json& args) {
        json out = local_list(args, sources_);
        out["grid"] = grid_;
        out["has_list"] = has_local_;
        return out;
    });
    look("activity", [this](const json& args) { return spot_list(args, sources_.spots, sources_.region); });
    look("place", [this](const json&) { return place(); });
    look("find_town", [this](const json& args) {
        json out = json::array();
        if (!towns_) return out;
        for (const Town& t :
             find_towns(*towns_, args.at("text"), static_cast<int>(count(args, "max", 20, 20))))
            out.push_back({{"name", t.name},
                           {"area", t.area},
                           {"cc", t.cc},
                           {"country", t.country},
                           {"grid", t.grid},
                           {"zone", t.zone}});
        return out;
    });
    look("country_of", [this](const json& args) { return country_of(args); });
    look("birdies", [this](const json&) { return birdies(); });
    look("cb", [this](const json& args) { return cb(args); });
    look("cb_plans", [this](const json&) {
        json out = json::array();
        for (const CbPlan& p : cb_plans())
            out.push_back({{"plan", p.id}, {"name", p.name}, {"own", &p == sources_.cb}});
        return out;
    });
    look("lists", [this](const json&) { return lists(); });
}

// ---- What others tell

void Stations::add_changes() {
    service_.listen("spots", [this](const json& reports, const Caller& caller) -> json {
        only_from({"ox62-online"}, caller);
        add_spots(sources_.spots, reports, std::time(nullptr));
        sources_changed();
        service_.changed("activity");
        return {};
    });
    service_.change("add_birdies", [this](const json& args, const Caller&) -> json {
        add_birdies(args);
        return {};
    });
    service_.change("remove_birdie", [this](const json& args, const Caller&) -> json {
        remove_birdie(whole(args.at("hz")));
        return {};
    });
    service_.change("clear_birdies", [this](const json&, const Caller&) -> json {
        sources_.birdies.clear();
        searched_ = 0;
        birdies_changed();
        return {};
    });
    service_.change("update_lists", [this](const json&, const Caller&) -> json {
        update_lists();
        return lists();
    });
}

// Those of a new search come instead of all the others, or beside them.
void Stations::add_birdies(const json& args) {
    const std::vector<Birdie> found = birdies_in(args);
    auto& all = sources_.birdies;
    if (args.value("instead", false)) {
        all.clear();
        searched_ = std::time(nullptr);
    }
    for (const Birdie& b : found) {
        const bool known = std::any_of(all.begin(), all.end(), [&](const Birdie& other) {
            return std::abs(other.hz - b.hz) <= birdie_width;
        });
        if (!known && all.size() < most_birdies) all.push_back(b);
    }
    std::sort(all.begin(), all.end(), [](const Birdie& a, const Birdie& b) { return a.hz < b.hz; });
    birdies_changed();
}

void Stations::remove_birdie(int64_t hz) {
    const auto gone = std::erase_if(sources_.birdies,
                                    [hz](const Birdie& b) { return std::abs(b.hz - hz) <= birdie_width; });
    if (!gone) throw Refused("That one isn't in the list.");
    birdies_changed();
}

json Stations::birdies() const {
    json list = json::array();
    for (const Birdie& b : sources_.birdies)
        list.push_back({{"hz", b.hz}, {"band", band_title(b.hz, sources_.region)}, {"dbm", level_json(b)}});
    return {{"searched", searched_ ? json(searched_) : json()}, {"list", list}};
}

// After a file that can't be read the radio has none, and the next search brings them back.
void Stations::read_birdies() {
    std::ifstream in(birdies_file());
    const json all = json::parse(in, nullptr, false);
    if (!all.is_object()) return;
    try {
        sources_.birdies = birdies_in(all);
        searched_ = all.at("searched").get<time_t>();
    } catch (const std::exception& e) {
        log_warning(std::string("the birdies can't be read: ") + e.what());
    }
}

void Stations::save_birdies() {
    const std::string file = birdies_file();
    std::error_code error;
    std::filesystem::create_directories(std::filesystem::path(file).parent_path(), error);
    // On the card before it takes the old one's place: a power cut would leave neither.
    json list = json::array();
    for (const Birdie& b : sources_.birdies) list.push_back({{"hz", b.hz}, {"dbm", level_json(b)}});
    const std::string text = json{{"searched", searched_}, {"birdies", list}}.dump();
    FILE* out = std::fopen((file + ".new").c_str(), "w");
    bool written = out && std::fwrite(text.data(), 1, text.size(), out) == text.size() &&
                   std::fflush(out) == 0 && fsync(fileno(out)) == 0;
    if (out) written &= std::fclose(out) == 0;
    if (written) std::filesystem::rename(file + ".new", file, error);
    if (!written || error) throw Refused("The birdies couldn't be saved. The card may be full.");
}

void Stations::birdies_changed() {
    service_.changed("birdies");
    tell_here();
    save_birdies();
}

void Stations::update_lists() {
    const std::string address = release_file("stations", "stations.db");
    if (address.empty()) throw Refused("This OX62 doesn't know where its updates are.");
    if (updater_.running()) return;
    percent_ = 0;
    message_.clear();
    failed_ = false;
    const auto progress = [this](int percent) {
        percent_ = percent;
        service_.changed("lists", lists());
    };
    updater_.start({address, paths::keyring(), paths::data("stations/stations.db"), list_.made}, progress,
                   [this](bool newer, const std::string& error) { update_ended(newer, error); });
    service_.changed("lists", lists());
}

void Stations::update_ended(bool newer, const std::string& error) {
    failed_ = !error.empty();
    message_ = failed_ ? error
               : newer ? "The station lists are up to date now."
                       : "You already have the newest station lists.";
    if (newer) {
        open_lists();
        use_place();
        announce_lists();
    }
    service_.changed("lists", lists());
}
}  // namespace ox::stations
