#include "pages.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

#include "callsign.hpp"
#include "common/geo.hpp"
#include "wording.hpp"

namespace ox::digital::contacts {
namespace {
constexpr size_t longest_name = 30;

std::string capitals(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

std::string checked_call(const std::string& typed) {
    const std::string call = capitals(one_line(typed));
    if (call.empty()) throw Refused("Add their callsign first.");
    if (!is_callsign(call)) throw Refused("That isn't a callsign.");
    return call;
}

// "599", or "-12" from JS8.
std::string checked_report(const std::string& typed) {
    std::string r = one_line(typed);
    if (r.empty()) return r;
    const bool sign = r[0] == '-' || r[0] == '+';
    const std::string digits = r.substr(sign ? 1 : 0);
    const bool all_digits = !digits.empty() && std::all_of(digits.begin(), digits.end(),
                                                           [](unsigned char c) { return std::isdigit(c); });
    if (!all_digits || digits.size() > (sign ? 2 : 3))
        throw Refused("A report looks like 599, or in JS8 like -12.");
    if (sign && digits.size() == 1) r.insert(1, "0");
    return r;
}

std::string checked_grid(const std::string& typed) {
    const std::string grid = capitals(one_line(typed));
    if (!grid.empty() && !grid_position(grid))
        throw Refused("That isn't a grid square. It looks like IO91WM.");
    return grid;
}

std::string checked_name(const std::string& typed) {
    const std::string name = one_line(typed);
    if (name.size() > longest_name) throw Refused("That name is too long.");
    return name;
}

bool typed(const Page& p, const std::string& field) {
    return std::find(p.typed.begin(), p.typed.end(), field) != p.typed.end();
}
}  // namespace

// ---- Which pages there are

const Page* Pages::open() const {
    for (const Page& p : pages_)
        if (p.id == open_) return &p;
    return nullptr;
}

Page* Pages::by_id(int64_t id) {
    for (Page& p : pages_)
        if (p.id == id) return &p;
    return nullptr;
}

Page* Pages::find(const std::string& call) {
    for (Page& p : pages_)
        if (p.call == call) return &p;
    for (Page& p : pages_)  // "Q0ABC/P" says only "Q0ABC" now and then
        if (!p.call.empty() && same_station(p.call, call)) return &p;
    return nullptr;
}

std::vector<std::string> Pages::calls() const {
    std::vector<std::string> all;
    for (auto p = pages_.rbegin(); p != pages_.rend(); ++p)
        if (!p->call.empty()) all.push_back(p->call);
    return all;
}

// Moves it to the end, as the newest.
Page& Pages::page_for(const std::string& call) {
    if (const Page* there = find(call)) {
        const auto at = pages_.begin() + (there - pages_.data());
        std::rotate(at, at + 1, pages_.end());
        return pages_.back();
    }
    make_room();
    Page p;
    p.id = next_++;
    p.call = call;
    p.sent = usual_;
    pages_.push_back(std::move(p));
    return pages_.back();
}

// One that isn't saved is only dropped when all are like that.
void Pages::make_room() {
    if (pages_.size() < most) return;
    const auto can_go = [&](const Page& p) { return p.id != open_ && !p.saving && (p.saved || !p.begun()); };
    auto one = std::find_if(pages_.begin(), pages_.end(), can_go);
    if (one == pages_.end())
        one = std::find_if(pages_.begin(), pages_.end(), [&](const Page& p) { return p.id != open_; });
    if (!why_not_save(*one)) lost_.push_back(one->call);
    pages_.erase(one);
}

// One without a callsign, when there is none yet.
Page& Pages::current() {
    if (Page* p = by_id(open_)) return *p;
    Page& p = page_for("");
    turn_to(p);
    return p;
}

void Pages::went_away() {
    std::erase_if(pages_, [](const Page& p) { return !p.begun() && !p.saved; });
    for (Page& p : pages_) p.left = p.over = true;
    if (!open()) open_ = 0;
}

// Never in the middle of a contact. A callsign that wasn't for us only counts when nobody loses anything.
bool Pages::may_turn(bool to_us) const {
    const Page* p = open();
    if (!p) return true;
    if (!p->begun()) return to_us || !p->chosen;
    return p->over && (to_us || p->saved || p->left);
}

// ---- What was heard

void Pages::heard(const Remark& said, const Place& at, bool pick_up) {
    const Page* with = open();
    std::string from = said.from;
    // Their callsign didn't come through, but what they say is for us, and we're talking to somebody.
    if (from.empty() && said.to_us && with && with->begun() && !with->over) from = with->call;
    if (from.empty() || !(said.to_us || pick_up || find(from))) return;

    Page& p = page_for(from);
    p.heard_time = at.time;
    if (p.name.empty() && !typed(p, "name")) p.name = said.name;
    if (p.grid.empty() && !typed(p, "grid")) p.grid = said.grid;
    if (usual_.empty() && !p.reported && !p.begun() && !typed(p, "sent")) p.sent = said.strength;
    if (p.id != open_ && (said.to_us || pick_up) && may_turn(said.to_us)) turn_to(p);
    if (said.to_us && !said.report.empty()) confirmed(p, said, at);
    if (said.goodbye && (said.to_us || p.id == open_) && p.begun()) p.over = true;
}

// A message of theirs with our callsign and a report in it: they have heard us.
void Pages::confirmed(Page& p, const Remark& said, const Place& at) {
    // One in another mode is waiting to be saved, and nothing of this belongs to it.
    if (!p.saved && p.left && !p.received.empty() && p.mode != at.mode) return;
    const bool same_message = p.confirmed_by == said.message;
    p.confirmed_by = said.message;
    if (p.saved && p.afresh && !same_message && !said.goodbye) {
        p.saved = p.over = p.left = false;
        p.entry = 0;
        p.began = p.began_afresh ? p.began_afresh : at.time;
        p.received.clear();
        p.reported = !p.next_sent.empty();
        p.sent = p.reported ? p.next_sent : usual_.empty() ? said.strength : usual_;
        p.hz = at.hz, p.band = at.band, p.mode = at.mode;
        std::erase_if(p.typed, [](const std::string& f) { return f == "sent" || f == "received"; });
    }
    if (!same_message) p.afresh = false, p.began_afresh = 0, p.next_sent.clear();
    if (p.mode.empty()) p.hz = at.hz, p.band = at.band, p.mode = at.mode;
    if (!p.began) p.began = at.time;  // they came to us, before we sent them anything
    if (typed(p, "received") || p.received == said.report) return;
    p.received = said.report;
    tell_logbook(p, "rst_rcvd", p.received);
}

// ---- What went out

void Pages::answered_afresh(int64_t page) {
    if (Page* p = by_id(page); p && p->saved) p->afresh = true, p->began_afresh = 0;
}

void Pages::sent(int64_t page, const std::string& report, bool goodbye, const Place& at) {
    Page* p = by_id(page);
    if (!p || p->call.empty()) return;
    if (!p->began) p->began = at.time, p->hz = at.hz, p->band = at.band, p->mode = at.mode;
    if (goodbye) {
        p->over = p->afresh = true;
        p->began_afresh = 0;
        p->next_sent.clear();
        return;
    }
    if (p->over) p->afresh = true;
    p->over = p->left = false;
    if (p->saved && p->afresh) {
        if (!p->began_afresh) p->began_afresh = at.time;
        if (!report.empty()) p->next_sent = report;
    } else if (!report.empty()) {
        p->reported = true;
        if (report == p->sent) return;
        p->sent = report;
        tell_logbook(*p, "rst_sent", report);
    }
}

// Whoever answers it is somebody new.
void Pages::called_cq() {
    for (Page& p : pages_)
        if (p.begun()) p.over = p.afresh = true, p.began_afresh = 0;
    if (const Page* p = open(); p && !p->begun()) open_ = 0;
}

// ---- What the person does

void Pages::talk_to(const std::string& call) {
    Page& p = page_for(checked_call(call));
    p.chosen = true;
    turn_to(p);
}

void Pages::correct(const json& fields) {
    // All of it is looked at before anything changes.
    const auto given = [&](const char* name) { return fields.contains(name); };
    const auto value = [&](const char* name) { return fields.at(name).get<std::string>(); };
    const std::string call = given("call") ? checked_call(value("call")) : "";
    const std::string sent = given("sent") ? checked_report(value("sent")) : "";
    const std::string received = given("received") ? checked_report(value("received")) : "";
    const std::string name = given("name") ? checked_name(value("name")) : "";
    const std::string grid = given("grid") ? checked_grid(value("grid")) : "";

    if (!call.empty()) {
        if (const Page* p = open(); p && p->saved && p->over && p->call != call)
            talk_to(call);
        else
            rename(current(), call);
    }
    Page& p = current();
    const auto put = [&](const char* field, const char* in_logbook, std::string& to, const std::string& now) {
        if (!given(field)) return;
        if (!typed(p, field)) p.typed.push_back(field);
        if (to == now) return;
        to = now;
        tell_logbook(p, in_logbook, now);
    };
    put("sent", "rst_sent", p.sent, sent);
    put("received", "rst_rcvd", p.received, received);
    put("name", "name", p.name, name);
    put("grid", "gridsquare", p.grid, grid);
}

// A callsign that was read or typed wrong. It stays the same contact.
void Pages::rename(Page& p, const std::string& call) {
    p.chosen = true;
    if (p.call == call) return;
    if (Page* other = find(call); other && other != &p) {
        if (!p.begun()) return turn_to(*other);
        if (other->begun() && !other->saved)
            throw Refused("There is a page for " + call + " already, with a contact that isn't saved.");
        if (p.name.empty()) p.name = other->name;
        if (p.grid.empty()) p.grid = other->grid;
        const int64_t id = p.id, gone = other->id;
        std::erase_if(pages_, [&](const Page& one) { return one.id == gone; });
        Page& still = *by_id(id);
        still.call = call;
        return tell_logbook(still, "call", call);
    }
    p.call = call;
    tell_logbook(p, "call", call);
}

std::optional<std::string> Pages::why_not_save(const Page& p) {
    if (p.call.empty()) return "Add their callsign first.";
    if (p.saved || p.saving) return "That contact is saved already.";
    if (p.received.empty()) return "You can save it once they've sent you a report.";
    return {};
}

std::optional<std::pair<int64_t, json>> Pages::save(const Place& now) {
    Page* p = by_id(open_);
    if (!p) throw Refused("Add their callsign first.");
    if (p->saving) return {};
    if (const auto why = why_not_save(*p)) throw Refused(*why);
    if (!p->began)
        p->began = p->heard_time > 0 ? p->heard_time : now.time;  // they typed the report themselves
    if (p->mode.empty()) p->hz = now.hz, p->band = now.band, p->mode = now.mode;
    p->saving = true;
    p->given = contact_of(*p);
    return std::pair{p->id, p->given};
}

void Pages::saved(int64_t page, int64_t entry) {
    Page* p = by_id(page);
    if (!p) return;
    p->saving = false;
    p->saved = true;
    p->entry = entry;
    // What came in the meantime.
    const json now = contact_of(*p);
    for (const char* field : {"call", "rst_sent", "rst_rcvd", "name", "gridsquare"})
        if (now.at(field) != p->given.at(field)) tell_logbook(*p, field, now.at(field));
    p->given = nullptr;
}

void Pages::not_saved(int64_t page) {
    if (Page* p = by_id(page)) p->saving = false;
}

void Pages::tell_logbook(const Page& p, const char* field, const std::string& value) {
    if (p.saved && p.entry) corrections_.push_back({{"id", p.entry}, {field, value}});
}

json contact_of(const Page& p) {
    json c{{"call", p.call},     {"at", static_cast<int64_t>(p.began)},
           {"hz", p.hz},         {"mode", p.mode},
           {"rst_sent", p.sent}, {"rst_rcvd", p.received},
           {"name", p.name},     {"gridsquare", p.grid}};
    if (p.heard_time > p.began) c["at_off"] = static_cast<int64_t>(p.heard_time);
    return c;
}

// ---- Until the next time

std::vector<std::string> Pages::unsaved() const {
    std::vector<std::string> all;
    for (const Page& p : pages_)
        if (!why_not_save(p)) all.push_back(p.call);
    return all;
}

json Pages::to_keep() const {
    json all = json::array();
    for (const Page& p : pages_)
        if (!p.saved && !p.call.empty() && !p.received.empty())
            all.push_back({{"call", p.call},
                           {"sent", p.sent},
                           {"received", p.received},
                           {"name", p.name},
                           {"grid", p.grid},
                           {"began", p.began},
                           {"heard", p.heard_time},
                           {"hz", p.hz},
                           {"band", p.band},
                           {"mode", p.mode}});
    return all;
}

void Pages::from_kept(const json& kept) {
    for (const json& k : kept) {
        if (pages_.size() >= most || !k.is_object() || find(k.value("call", ""))) continue;
        Page& p = page_for(k.value("call", ""));
        p.sent = k.value("sent", "");
        p.received = k.value("received", "");
        p.name = k.value("name", "");
        p.grid = k.value("grid", "");
        p.began = k.value("began", 0.0);
        p.heard_time = k.value("heard", 0.0);
        p.hz = k.value("hz", int64_t{0});
        p.band = k.value("band", "");
        p.mode = k.value("mode", "");
        p.over = p.left = p.afresh = true;
        turn_to(p);
    }
}
}  // namespace ox::digital::contacts
