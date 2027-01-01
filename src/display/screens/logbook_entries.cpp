#include "logbook_entries.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <tuple>

#include "../moment.hpp"
#include "../words.hpp"
#include "common/geo.hpp"
#include "screens.hpp"

namespace ox::logbook {
constexpr int beside_width = 320;  // of its words
constexpr Box map_box{16, 173, 430, app_box().h},
    beside_box{map_box.x + map_box.w, map_box.y, app_box().w - map_box.w, map_box.h};

static void draw_beside(Canvas& c, const BesideLook& look) {
    using enum Colour;
    c.fill({c.box.x, c.box.y, 1, c.box.h}, list_border);
    // Room for eight lines in the middle of the box. The last one says what the marks are.
    constexpr float step = 25, x = beside_box.x + 10,
                    first = beside_box.y + float(beside_box.h - 7 * step) / 2;
    float y = first;
    for (const auto& line : look.lines) {
        c.words(line.text, Role::list, line.with, x, y, {Side::left, beside_width});
        y += step;
    }
    if (look.filled.empty()) return;
    y = first + 7 * step;
    c.dot(x + 4, y, 4, accent);
    c.words(look.filled, Role::small, text_dim, x + 14, y, {Side::left, 105});
    c.ring(x + 128, y, 4, 1.5f, accent);
    c.words(look.ring, Role::small, text_dim, x + 138, y, {Side::left, 170});
}

std::string place_words(const json& entry) {
    const std::string country = field(entry, "country", ""), grid = field(entry, "grid", "");
    if (country.empty() || grid.empty()) return country + grid;
    const std::string both = tr("{1}, {2}", {country, grid});
    return width_of(both, Role::list) > beside_width ? country : both;
}

Entries::Entries(Display& d, Page page, Names names, std::vector<Column> columns)
    : LogbookScreen(d),
      page_(page),
      names_(names),
      frame_(root),
      list_(root, std::move(columns), app_box(true)),
      map_(root, map_box),
      beside_(root, beside_box, draw_beside),
      second_(root),
      rows_(d.services, "Logbook", names.rows, [this] { take_rows(); }, {{"limit", 0}}),
      bands_(d.services, "Logbook", "bands", [this] { changed(); }, {{"list", names.rows}}),
      map_shown_(remembered(names.show) == "map") {
    if (place_in(page).id) place_in(page).go_there = true;
    ask_for_rows();
}

// ---- the rows

void Entries::ask_for_rows() {
    const Place& place = place_in(page_);
    json args{{"limit", window}};
    if (place.yours) args["source"] = "you";
    if (!place.band.empty()) args["band"] = place.band;
    if (place.go_there)
        args["around"] = place.id;
    else
        args["offset"] = asked_;
    if (args != question_) {
        question_ = args;
        rows_.ask(args);
    } else if (place.go_there && !map_shown_ && rows_.known()) {
        take_rows();
    }
}

void Entries::keep_place(const json& entry) {
    Place& place = place_in(page_);
    if (place.go_there) return;
    place.id = field(entry, "id", int64_t(0));
    place.call = field(entry, "call", "");
}

const json& Entries::entry_at(int row) const {
    static const json none;
    const json& rows = rows_[names_.rows];
    const int i = row - offset_;
    return rows.is_array() && i >= 0 && i < int(rows.size()) ? rows[size_t(i)] : none;
}

void Entries::take_rows() {
    if (!rows_.known()) return changed();
    const json& rows = rows_[names_.rows];
    total_ = std::max(rows_.get("total", 0), 0);
    offset_ = asked_ = std::max(rows_.get("offset", asked_), 0);
    Place& place = place_in(page_);
    // The chosen entry stays chosen when others come before it. When it's gone, the one in its place is.
    const bool asked_around_it = place.go_there && field(question_, "around", int64_t(0)) == place.id;
    int at = asked_around_it ? offset_ : list_.chosen();
    for (int i = 0; rows.is_array() && i < int(rows.size()); ++i)
        if (place.id && field(rows[size_t(i)], "id", int64_t(0)) == place.id) at = offset_ + i;
    at = std::clamp(at, 0, std::max(total_ - 1, 0));
    list_.choose(at);
    if (asked_around_it && !map_shown_) place.go_there = false;
    if (total_ && !place.go_there && entry_at(at).is_null()) {  // it was asked around one that's gone
        asked_ = std::max(at - window / 2, 0);
        ask_for_rows();
    }
    changed();
}

void Entries::take_places() {
    const double here = display.known.place.get("lon", 0.);
    std::vector<std::tuple<double, double, std::string, int>> order;
    for (int i = 0; i < places_->rows(); ++i) {
        const json& one = places_->row(i);
        if (nearby(one))
            order.emplace_back(std::fmod(field(one, "lon", 0.) - here + 900, 360), -field(one, "lat", 0.),
                               field(one, "call", ""), i);
    }
    std::sort(order.begin(), order.end());
    look_over(*places_);
    stations_.clear();
    marks_.clear();
    by_country_ = 0;
    for (const auto& [lon, lat, call, i] : order) {
        const json& one = places_->row(i);
        const bool roughly = field(one, "placed", "") == "country";
        by_country_ += roughly;
        stations_.push_back(i);
        marks_.push_back({{field(one, "lat", 0.), field(one, "lon", 0.)},
                          roughly ? Colour::text_mute : Colour::accent,
                          filled(one),
                          roughly});
    }
    // The chosen entry's, or the one that was chosen here, or else the nearest.
    Place& place = place_in(page_);
    station_ = stations_.empty() ? -1 : 0;
    double best = 1e9;
    for (int i = 0; i < int(stations_.size()); ++i) {
        const json& one = places_->row(stations_[size_t(i)]);
        const std::string call = field(one, "call", "");
        const double km = place.id && field(one, "id", int64_t(0)) == place.id ? -3
                          : !call.empty() && call == place.call                ? -2
                          : !call.empty() && call == station_call_             ? -1
                                                                   : std::max(field(one, "km", 1e8), 0.);
        if (km < best) best = km, station_ = i;
    }
    if (best <= -2) place.go_there = false;
    changed();
}

const json& Entries::chosen() const {
    static const json none;
    if (!map_shown_) return entry_at(list_.chosen());
    return station_ >= 0 && station_ < int(stations_.size()) ? places_->row(stations_[size_t(station_)])
                                                             : none;
}

bool Entries::nearby(const json& entry) const {
    const double lat = field(entry, "lat", 1000.), lon = field(entry, "lon", 1000.);
    return std::abs(lat) <= 90 && std::abs(lon) <= 180;
}

std::string Entries::far_away(const json& entry) const {
    if (!field(entry, "km").is_number()) return "";
    const std::string far = distance(field(entry, "km", 0.), in_miles());
    const bool here = field(entry, "km", 0.) < 1;  // in your own square no direction is right
    if (here || !nearby(entry) || !display.known.place["lat"].is_number()) return far;
    constexpr double rad = std::numbers::pi / 180;
    const double lat = display.known.place.get("lat", 0.) * rad, to = field(entry, "lat", 0.) * rad,
                 turn = (field(entry, "lon", 0.) - display.known.place.get("lon", 0.)) * rad;
    const double bearing =
        std::atan2(std::sin(turn) * std::cos(to),
                   std::cos(lat) * std::sin(to) - std::sin(lat) * std::cos(to) * std::cos(turn));
    static constexpr const char* ways[] = {"north", "north-east", "east", "south-east",
                                           "south", "south-west", "west", "north-west"};
    const auto way = size_t(std::lround(bearing / rad / 45) + 8) % 8;
    return tr("{1}, {2}", {far, tr(ways[way])});
}

// ---- what is on the screen

int Entries::zoom_km() const {
    const json& kept = remembered(names_.zoom);
    return kept.is_number_integer() && (kept == 8000 || kept == 2000) ? kept.get<int>() : 0;
}

void Entries::update() {
    if (place_in(page_).go_there) ask_for_rows();  // a form has saved one
    FrameLook look;
    look.title = tr("Logbook");
    look.part = place_in(page_).yours ? tr("{1}, added by you", {tr(names_.title)})
                : band().empty()      ? tr("{1}, all bands", {tr(names_.title)})
                                      : tr("{1}, {2}", {tr(names_.title), band()});
    if (display.known.sending()) before() = json::object();
    look.right = clock_now();
    look.status_colour = Colour::text;
    if (rows_.known()) fill(look);
    const bool map = map_shown_;
    map_.hide(!map);
    beside_.hide(!map);
    second_.hide(map);
    if (map)
        update_map(look);
    else
        update_list(look);
    frame_.show(std::move(look));
}

std::string Entries::new_adds(const std::string& with_digital) const {
    if (map_shown_) return "";
    return have_app("digital") ? with_digital : tr("New adds one.");
}

Entries::Nothing Entries::nothing_here() const {
    if (!rows_.known() && total_ == 0) return {tr("Starting Logbook..."), ""};
    if (map_shown_ && total_ && !places_->known()) return {};
    if (place_in(page_).yours && total_ == 0)
        return {tr("You haven't added any yourself yet."), new_adds(tr("New adds one."))};
    if (!band().empty() && total_ == 0)
        return {tr(page_ == Page::contacts ? "No contacts on {1}." : "No stations on {1}.", {band()}),
                tr("Turn the inner ring for other bands.")};
    return map_shown_ && total_ ? nothing_on_the_map() : nothing();
}

void Entries::update_list(FrameLook& look) {
    look.two_lines = true;
    const auto [what, help] = nothing_here();
    list_.empty(what, help);
    list_.show(total_, [this](int i) {
        const json& entry = entry_at(i);
        return entry.is_object() ? row(entry) : Row{};
    });
    list_.hide(false);
    const json& entry = chosen();
    Second more;
    if (entry.is_object()) {
        keep_place(entry);
        look.status = status(entry);
        more = second(entry);
        if (more.text.empty()) more.text = tr("Turn the inner ring for other bands.");
    }
    second_.show(more.text, more.with);
    if (total_)
        look.count = tr("{1} of {2}", {thousands(list_.chosen() + 1), thousands(total_)});
    else
        look.headings.clear();
}

void Entries::update_map(FrameLook& look) {
    look.headings.clear();
    json args = json::object();
    if (place_in(page_).yours) args["source"] = "you";
    if (!band().empty()) args["band"] = band();
    if (const int64_t from = since()) args["since"] = from;
    if (!places_)
        places_.emplace(display.services, "Logbook", names_.map, [this] { take_places(); }, args);
    else
        places_->ask(args);

    const Known& known = display.known;
    const bool have_place = !known.place.known() || known.place["lat"].is_number();
    const bool empty = stations_.empty() || !have_place;
    const auto [what, help] = have_place
                                  ? nothing_here()
                                  : Nothing(tr("The map needs to know where you are."),
                                            tr("Choose your town first, in Settings, System, Grid square."));
    list_.empty(what, help);
    list_.hide(!empty);
    list_.show(0, {});
    map_.hide(empty);
    beside_.hide(empty);
    if (empty) return;

    MapLook map;
    map.middle_lon = known.place.get("lon", 0.);
    map.you = Position{known.place.get("lat", 0.), known.place.get("lon", 0.)};
    map.sun = false;
    map.zoom_km = !in_miles() ? zoom_km() : zoom_km() == 8000 ? 8047 : zoom_km() == 2000 ? 1931 : 0;
    map.many = true;
    map.path = map.dashed = true;
    map.chosen = station_;
    map.marks = marks_;
    map_.show(std::move(map));

    const int by_grid = int(stations_.size()) - by_country_;
    look.status = !by_country_ ? tr("{1} placed by grid square.", {thousands(by_grid)})
                  : !by_grid   ? tr("{1} placed by country.", {thousands(by_country_)})
                               : tr("{1} placed by grid square, {2} by country.",
                                    {thousands(by_grid), thousands(by_country_)});
    look.count = tr("{1} of {2}", {thousands(station_ + 1), thousands(int64_t(stations_.size()))});
    if (const json& entry = chosen(); entry.is_object()) {
        keep_place(entry);
        station_call_ = field(entry, "call", "");
        beside_.show(beside(entry));
    }
}

// ---- the knobs, and the two buttons both have

bool Entries::turn(const Turn& turn) {
    Place& place = place_in(page_);
    if (turn.knob == Knob::inner) {
        const std::string by_you = "you";
        std::vector<std::string> bands{""};
        if (page_ == Page::heard) bands.push_back(by_you);
        for (int i = 0; i < bands_.rows(); ++i)
            if (bands_.row(i).is_string()) bands.push_back(bands_.row(i).get<std::string>());
        const std::string shown = place.yours ? by_you : place.band;
        const auto now = std::find(bands.begin(), bands.end(), shown) - bands.begin();
        const auto next =
            std::clamp<int64_t>(now % std::ssize(bands) + turn.clicks, 0, std::ssize(bands) - 1);
        const std::string& wanted = bands[size_t(next)];
        if (wanted == shown) return true;
        place.yours = wanted == by_you;
        place.band = place.yours ? "" : wanted;
        asked_ = 0;
        place.go_there = !map_shown_ && place.id != 0;  // when it's on this band too
        ask_for_rows();
        changed();
        return true;
    }
    if (turn.knob != Knob::outer) return false;
    changed();
    place.go_there = false;
    if (map_shown_) {
        station_ = std::clamp(station_ + turn.clicks, stations_.empty() ? -1 : 0, int(stations_.size()) - 1);
        return true;
    }
    list_.turn(turn);
    keep_place(chosen());
    constexpr int margin = 15;
    const int at = list_.chosen();
    if ((at < asked_ + margin && asked_ > 0) ||
        (at >= asked_ + window - margin && asked_ + window < total_)) {
        asked_ = std::max(at - window / 2, 0);
        ask_for_rows();
    }
    return true;
}

Button Entries::view_button() {
    return Button(tr("View"), map_shown_ ? tr("Map") : tr("List"), [this](const Press&) {
        Place& place = place_in(page_);
        map_shown_ = !map_shown_;
        remember(display, names_.show, map_shown_ ? "map" : "list");
        places_.reset();
        stations_.clear();
        station_ = -1;
        station_call_.clear();
        if (map_shown_) return;
        place.go_there = place.id != 0;
        ask_for_rows();
    });
}

Button Entries::zoom_button() {
    const bool miles = in_miles();
    const int now = zoom_km(), next = now == 0 ? 8000 : now == 8000 ? 2000 : 0;
    const std::string far = now == 0      ? tr("World")
                            : now == 8000 ? miles ? tr("5,000 miles") : tr("8,000 km")
                            : miles ? tr("1,200 miles")
                                          : tr("2,000 km");
    return Button(tr("Zoom"), far, [this, next](const Press&) { remember(display, names_.zoom, next); });
}
}  // namespace ox::logbook
