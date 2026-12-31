#include "rows.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

#include "callsign.hpp"
#include "common/geo.hpp"

namespace ox::digital::contacts {
namespace {
constexpr size_t most = 500;
constexpr double kept_s = 60 * 60;

json word(const std::string& text) {
    return text.empty() ? json() : json(text);
}
double to_one_place(double x) {
    return std::round(x * 10) / 10;
}
}  // namespace

Placed place(const std::string& grid, const std::optional<Known>& known, const std::string& my_grid) {
    Placed p{grid, nullptr, nullptr, nullptr, nullptr};
    std::optional<Position> at = grid_position(grid);
    if (at) {
        p.by = "grid";
    } else if (known && !known->country.empty()) {
        at = Position{known->lat, known->lon};
        p.by = "country";
    }
    if (!at) return p;
    p.lat = at->lat;
    p.lon = at->lon;
    if (const auto me = grid_position(my_grid)) p.km = std::lround(km_between(*me, *at));
    return p;
}

json about(const std::string& grid, const std::optional<Known>& known, const std::string& my_grid) {
    const Placed p = place(grid, known, my_grid);
    json j{{"grid", word(p.grid)}, {"country", nullptr}, {"flag", nullptr}, {"lat", p.lat},
           {"lon", p.lon},         {"placed_by", p.by},  {"km", p.km},      {"tag", nullptr}};
    if (!known) return j;
    j["country"] = word(known->country);
    j["flag"] = word(known->flag);
    if (known->contacted)
        j["tag"] = "worked";
    else if (known->new_country)
        j["tag"] = "new";
    return j;
}

const Rows::Entry& Rows::add(const Row& row, const std::string& me) {
    Entry e{
        0,    {row.time, static_cast<int>(std::lround(row.snr_db)), {{}}}, row.text, {}, row.late_s, row.hz,
        false};
    if (row.sure) e.message.said = said(row.text);
    e.said = e.message.said.front();
    for (const Said& s : e.message.said) {
        if (same_station(s.to, me)) e.said = s;
        if (!s.from.empty() && !s.grid.empty()) grids_[base_call(s.from)] = s.grid;
    }
    push(std::move(e));
    return rows_.back();
}

void Rows::add_ours(const std::string& text, double turn, float hz) {
    push({0, {turn, 0, said(text)}, text, said(text).front(), 0, hz, true});
}

void Rows::push(Entry e) {
    e.id = next_++;
    rows_.push_back(std::move(e));
    if (rows_.size() > most) rows_.pop_front();
}

void Rows::drop_old(double now) {
    std::erase_if(rows_, [&](const Entry& e) { return e.message.time < now - kept_s; });
}

const Rows::Entry* Rows::find(int64_t id) const {
    for (const Entry& e : rows_)
        if (e.id == id) return &e;
    return nullptr;
}

// The last thing they sent us, unless they called for anybody since.
Rows::Choice Rows::choice(const Entry& pressed, const std::string& me) const {
    const std::string& call = pressed.said.from;
    const Entry* last = nullptr;
    for (auto e = rows_.rbegin(); e != rows_.rend(); ++e) {
        if (e->yours || !same_station(e->said.from, call)) continue;
        if (!last) last = &*e;
        if (e->said.what == Says::cq) break;
        if (same_station(e->said.to, me)) return {call, e->message};
    }
    return {call, last ? last->message : pressed.message};
}

std::string Rows::grid_of(const std::string& call) const {
    const auto g = grids_.find(base_call(call));
    return g == grids_.end() ? "" : g->second;
}

std::vector<std::string> Rows::calls() const {
    std::set<std::string> all;
    for (const Entry& e : rows_)
        if (!e.yours && !e.said.from.empty()) all.insert(e.said.from);
    return {all.begin(), all.end()};
}

bool Rows::anybody_at(float hz, float width_hz, double since) const {
    return std::any_of(rows_.begin(), rows_.end(), [&](const Entry& e) {
        return !e.yours && e.message.time >= since && std::abs(e.hz - hz) < width_hz;
    });
}

json Rows::look(const Order::Knows& knows, const std::string& me, const std::string& my_grid) const {
    json all = json::array();
    for (const Entry& e : rows_) {
        const Said& s = e.said;
        json row{{"id", e.id},
                 {"time", e.message.time},
                 {"text", e.text},
                 {"call", word(s.from)},
                 {"to", is_callsign(s.to) ? json(s.to) : json()},
                 {"snr_db", e.yours ? json() : json(e.message.db)},
                 {"late_s", e.yours ? json() : json(to_one_place(e.late_s))},
                 {"mark_hz", std::lround(e.hz)},
                 {"is", e.yours                  ? "yours"
                        : same_station(s.to, me) ? "to_you"
                        : s.what == Says::cq     ? "cq"
                                                 : "other"}};
        const bool theirs = !e.yours && !s.from.empty();
        row.update(about(theirs ? grid_of(s.from) : "", theirs ? knows(s.from) : std::nullopt, my_grid));
        all.push_back(std::move(row));
    }
    return all;
}
}  // namespace ox::digital::contacts
