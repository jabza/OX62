// SPDX-License-Identifier: GPL-3.0-only
// Which copy of a chart is kept and shown is from src/wefax/plan.c of OpenX6X00, under the LGPL 2.1 or later:
// see plan.hpp.
#include "charts.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ctime>

#include "../hostile.hpp"
#include "areas.hpp"

namespace ox::online::weather {
namespace {
constexpr int fewest_lines = 200;
constexpr double same_s = 16 * 3600, kept_s = 3 * 86400;
constexpr size_t most = 200;
constexpr int fair = 30;            // from this mark on it can be read
constexpr int64_t below_hz = 1500;  // the radio is so much below the station

std::string day_and_time(double utc) {
    const auto t = static_cast<std::time_t>(utc);
    std::tm d{};
    gmtime_r(&t, &d);
    char text[32];
    std::strftime(text, sizeof text, "%-d %b %H:%M UTC", &d);
    return text;
}

json row_of(const Chart& c) {
    return {{"id", c.id},     {"title", c.title}, {"station", c.station}, {"hz", c.hz},
            {"time", c.time}, {"mark", c.mark},   {"file", c.file},       {"lines", c.lines}};
}

size_t best_of(const std::vector<const Chart*>& charts) {
    for (size_t i = 0; i < charts.size(); ++i)
        if (charts[i]->mark >= fair) return i;
    return 0;
}

json row(const std::string& name, double next, const std::vector<const Chart*>& charts) {
    json list = json::array();
    for (const Chart* c : charts) list.push_back(row_of(*c));
    return {{"name", name}, {"next", next}, {"best", best_of(charts)}, {"charts", list}};
}
}  // namespace

std::optional<Chart> chart_from(const json& says) {
    if (!says.is_object()) return {};
    Chart c;
    c.file = text_of(says, "file", 80);
    c.time = number_of(says, "time").value_or(0);
    c.hz = static_cast<int64_t>(std::clamp(number_of(says, "hz").value_or(0), 0.0, 1e9)) + below_hz;
    c.mark = static_cast<int>(std::clamp(number_of(says, "mark").value_or(0), 0.0, 100.0));
    c.lines = static_cast<int>(std::clamp(number_of(says, "lines").value_or(0), 0.0, 1e5));
    if (c.file.empty() || c.file.find('/') != std::string::npos || c.time <= 0) return {};
    const Sender from = sender_on(c.hz);
    c.area = from.area;
    c.station = from.station;
    if (const Slot* slot = slot_of(c.hz, c.time)) {
        c.title = slot->title;
        c.kind = slot->kind;
    }
    return c;
}

bool Charts::add(Chart chart) {
    if (chart.file == last_ || find(chart.file)) return false;
    last_ = chart.file;
    if (chart.lines < fewest_lines) return false;
    if (!chart.title.empty()) {
        const auto copy = std::find_if(all_.begin(), all_.end(), [&](const Chart& c) {
            return c.title == chart.title && c.station == chart.station &&
                   std::abs(c.time - chart.time) < same_s;
        });
        if (copy != all_.end()) {
            if (copy->mark > chart.mark) return false;
            all_.erase(copy);
        }
    }
    chart.id = ++id_;
    all_.push_back(std::move(chart));
    std::stable_sort(all_.begin(), all_.end(),
                     [](const Chart& a, const Chart& b) { return a.time > b.time; });
    if (all_.size() > most) all_.pop_back();
    return true;
}

Chart* Charts::find(const std::string& file) {
    const auto it = std::find_if(all_.begin(), all_.end(), [&](const Chart& c) { return c.file == file; });
    return it == all_.end() ? nullptr : &*it;
}

bool Charts::forget(const std::string& file) {
    return std::erase_if(all_, [&](const Chart& c) { return c.file == file; }) > 0;
}

bool Charts::drop_old(double now) {
    return std::erase_if(all_, [&](const Chart& c) { return c.time < now - kept_s; }) > 0;
}

json Charts::rows(const std::string& area, double now) const {
    json rows = json::array();
    if (area != "Europe") {
        for (const Chart& c : all_)
            if (c.area == area) rows.push_back(row(day_and_time(c.time), 0, {&c}));
        return rows;
    }
    const auto of_kind = [&](int kind) {
        std::vector<const Chart*> charts;
        for (const Chart& c : all_)
            if (c.kind == kind && (c.area == area || c.area.empty())) charts.push_back(&c);
        return charts;
    };
    for (int kind = 0; const char* name : chart_kinds()) {
        rows.push_back(row(name, next_of(kind, now).time, of_kind(kind)));
        ++kind;
    }
    if (const auto others = of_kind(-1); !others.empty()) rows.push_back(row("Other charts", 0, others));
    return rows;
}

json Charts::kept() const {
    json list = json::array();
    for (const Chart& c : all_) {
        json j = row_of(c);
        j.update({{"area", c.area}, {"kind", c.kind}, {"name", c.name}, {"note", c.note}});
        list.push_back(std::move(j));
    }
    return {{"last", last_}, {"charts", list}};
}

void Charts::bring_back(const json& kept) {
    last_ = text_of(kept, "last", 80);
    for (const json& j : list_of(kept, "charts")) {
        Chart c;
        c.file = text_of(j, "file", 80);
        c.time = number_of(j, "time").value_or(0);
        c.hz = static_cast<int64_t>(number_of(j, "hz").value_or(0));
        c.mark = static_cast<int>(number_of(j, "mark").value_or(0));
        c.lines = static_cast<int>(number_of(j, "lines").value_or(0));
        c.id = static_cast<int>(number_of(j, "id").value_or(0));
        c.kind = static_cast<int>(number_of(j, "kind").value_or(-1));
        c.area = text_of(j, "area", 20);
        c.station = text_of(j, "station", 20);
        c.title = text_of(j, "title", 80);
        c.name = text_of(j, "name", 80);
        c.note = text_of(j, "note", 200);
        if (c.file.empty() || all_.size() >= most) continue;
        id_ = std::max(id_, c.id);
        all_.push_back(std::move(c));
    }
}
}  // namespace ox::online::weather
