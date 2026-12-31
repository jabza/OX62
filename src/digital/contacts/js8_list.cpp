// How far apart the parts of one message may be is from OpenX6X00 (LGPL-2.1-or-later):
// src/js8/frame_joiner.cpp.
#include "js8_list.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

#include "callsign.hpp"
#include "common/geo.hpp"
#include "rows.hpp"

namespace ox::digital::contacts {
namespace {
constexpr size_t most = 500;
constexpr double kept_s = 60 * 60, silence_s = 60;
constexpr size_t longest = 2000;

float apart_hz(const std::string& speed) {
    return speed == "turbo" ? 32 : speed == "fast" ? 16 : 10;
}

bool is_report(const std::string& w) {
    return w.size() == 3 && (w[0] == '-' || w[0] == '+') && std::isdigit(static_cast<unsigned char>(w[1])) &&
           std::isdigit(static_cast<unsigned char>(w[2]));
}

bool is_grid(const std::string& w) {
    return w.size() >= 4 && w != "RR73" && grid_position(w).has_value();
}

void replace_beginning(std::string& text, const std::string& what, const std::string& with) {
    if (text.starts_with(what)) text.replace(0, what.size(), with);
}

int shown(const Js8Message& m) {
    return static_cast<int>(std::lround(static_cast<float>(m.snr_db) + m.reads_low_db));
}
}  // namespace

Js8Said js8_said(const std::string& text) {
    Js8Said s;
    s.text = text;
    if (const size_t colon = text.find(": ");
        colon != std::string::npos && is_callsign(text.substr(0, colon))) {
        s.from = text.substr(0, colon);
        s.text = text.substr(colon + 2);
    }
    std::istringstream in(s.text);
    std::vector<std::string> words;
    for (std::string w; in >> w;) words.push_back(w);
    if (!words.empty() && !s.from.empty() && (is_callsign(words[0]) || words[0].starts_with('@')))
        s.to = words[0];
    for (size_t i = 0; i < words.size(); ++i) {
        const std::string before = i ? words[i - 1] : "";
        s.cq |= words[i] == "CQ";
        s.heartbeat |= words[i] == "HEARTBEAT";
        s.goodbye |= words[i] == "73" || words[i] == "SK";
        if (before == "SNR" && is_report(words[i])) s.report = words[i];
        if ((before == "GRID" || s.cq || s.heartbeat) && is_grid(words[i])) s.grid = words[i];
    }
    replace_beginning(s.text, "@HB HEARTBEAT", "HB");
    replace_beginning(s.text, "@ALLCALL CQ", "CQ");
    s.text.erase(s.text.find_last_not_of(' ') + 1);
    return s;
}

void Js8List::clear() {
    messages_.clear();
    stations_.clear();
}

Js8Message& Js8List::begin(double time) {
    if (messages_.size() >= most) messages_.pop_front();
    Js8Message m;
    m.id = next_++;
    m.time = m.last_time = time;
    messages_.push_back(std::move(m));
    return messages_.back();
}

// The message that this is the next part of. Two at the same place at once is nobody's message.
Js8Message* Js8List::growing(const Row& row, double turn_s) {
    for (auto m = messages_.rbegin(); m != messages_.rend(); ++m)
        if (m->growing && !m->yours && m->speed == row.speed &&
            std::abs(m->hz - row.hz) < apart_hz(row.speed) && row.time > m->last_time &&
            row.time - m->last_time <= std::max(silence_s, 2.5 * turn_s))
            return &*m;
    return nullptr;
}

const Js8Message& Js8List::read(const Row& row, double turn_s, const std::string& me) {
    Js8Message* m = growing(row, turn_s);
    if (m && row.first) m->growing = m->whole = false;  // its end never came
    if (!m || row.first) {
        m = &begin(row.time);
        m->whole = row.first;
        m->speed = row.speed;
        if (!row.first) m->text = "... ";
    } else if (row.time - m->last_time > 1.5 * turn_s) {
        m->whole = false;
        m->text += m->text.ends_with(' ') ? "... " : " ... ";
    }
    if (!row.sure) m->doubt = true, m->nobody |= m->said.from.empty();
    if (m->text.size() < longest) m->text += row.text;
    m->said = js8_said(m->text);
    if (m->nobody) m->said.from.clear();
    m->last_time = row.time;
    m->snr_db = static_cast<int>(std::lround(row.snr_db));
    m->reads_low_db = row.reads_low_db;
    m->late_s = row.late_s;
    m->hz = row.hz;
    m->growing = !row.last;
    take_in(*m, me);
    return *m;
}

void Js8List::take_in(const Js8Message& m, const std::string& me) {
    if (m.said.from.empty() || same_station(m.said.from, me)) return;
    Station& s = stations_[base_call(m.said.from)];
    s.last = m;
    if (!m.said.grid.empty()) s.grid = m.said.grid;
    if (m.said.report.empty() || m.doubt || !same_station(m.said.to, me)) return;
    // Their radio's strengths are too low as well.
    s.hears_you_db =
        static_cast<int>(std::lround(static_cast<float>(std::stoi(m.said.report)) + m.reads_low_db));
    s.hears_you_time = m.last_time;
}

void Js8List::add_ours(const std::string& part, double turn, float hz, const std::string& speed) {
    Js8Message* m = messages_.empty() ? nullptr : &messages_.back();
    for (Js8Message& one : messages_)
        if (one.yours && one.growing) m = &one;
    if (!m || !m->yours || !m->growing) {
        m = &begin(turn);
        m->yours = true;
        m->hz = hz;
        m->speed = speed;
    }
    m->text += part;
    m->said = js8_said(m->text);
    m->last_time = turn;
}

void Js8List::ours_ended(bool whole) {
    for (Js8Message& m : messages_)
        if (m.yours && m.growing) m.growing = false, m.whole = whole;
}

void Js8List::drop_old(double now) {
    std::erase_if(messages_, [&](const Js8Message& m) { return m.last_time < now - kept_s; });
    std::erase_if(stations_, [&](const auto& s) { return s.second.last.last_time < now - kept_s; });
}

std::vector<std::string> Js8List::calls() const {
    std::vector<std::string> all;
    for (const auto& [base, s] : stations_) all.push_back(s.last.said.from);
    return all;
}

std::optional<int> Js8List::report_for(const std::string& call) const {
    const auto s = stations_.find(base_call(call));
    return s == stations_.end() ? std::nullopt : std::optional(s->second.last.snr_db);
}

// ---- For the lists

json Js8List::row(const Js8Message& m, const Knows& knows, const std::string& me,
                  const std::string& my_grid) const {
    const bool theirs = !m.yours && !m.said.from.empty();
    const auto station = stations_.find(theirs ? base_call(m.said.from) : "");
    json j{{"id", m.id},
           {"time", m.time},
           {"text", m.said.text},
           {"call", m.said.from.empty() ? json() : json(m.said.from)},
           {"to", is_callsign(m.said.to) ? json(m.said.to) : json()},
           {"snr_db", m.yours ? json() : json(shown(m))},
           {"late_s", m.yours ? json() : json(std::round(m.late_s * 10) / 10)},
           {"mark_hz", std::lround(m.hz)},
           {"speed", m.speed},
           {"complete", m.whole && !m.growing},
           {"yours", m.yours},
           {"is", m.yours                       ? "yours"
                  : same_station(m.said.to, me) ? "to_you"
                  : m.said.cq                   ? "cq"
                                                : "other"}};
    j.update(about(station == stations_.end() ? "" : station->second.grid,
                   theirs ? knows(m.said.from) : std::nullopt, my_grid));
    return j;
}

json Js8List::messages(const Knows& knows, const std::string& me, const std::string& my_grid) const {
    json all = json::array();
    for (const Js8Message& m : messages_) all.push_back(row(m, knows, me, my_grid));
    return all;
}

json Js8List::stations(const Knows& knows, const std::string& me, const std::string& my_grid) const {
    std::vector<const Station*> newest;
    for (const auto& [base, s] : stations_) newest.push_back(&s);
    std::sort(newest.begin(), newest.end(), [](const Station* a, const Station* b) {
        return std::pair(a->last.last_time, a->last.id) > std::pair(b->last.last_time, b->last.id);
    });
    json all = json::array();
    for (const Station* s : newest) {
        json j = row(s->last, knows, me, my_grid);
        j["time"] = s->last.last_time;
        j["hears_you_db"] = s->hears_you_db ? json(*s->hears_you_db) : json();
        j["hears_you_time"] = s->hears_you_db ? json(s->hears_you_time) : json();
        all.push_back(std::move(j));
    }
    return all;
}
}  // namespace ox::digital::contacts
