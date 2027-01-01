#include "contact.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "common/geo.hpp"
#include "common/log.hpp"
#include "digital/contacts/callsign.hpp"
#include "hearing.hpp"

namespace ox::morse {
namespace {
using digital::contacts::Known;
using digital::contacts::Pages;
using digital::contacts::Place;
using digital::contacts::same_station;

constexpr int64_t elsewhere_hz = 300, elsewhere_chosen_hz = 1000;  // as MSG's Morse buttons have it
constexpr Millis together(50);

json word(const std::string& text) {
    return text.empty() ? json() : json(text);
}
json moment(double time) {
    return time > 0 ? json(time) : json();
}
}  // namespace

bool is_cq(const std::string& text) {
    return text.starts_with("CQ ") || text.starts_with("TEST ") || text == "CQ" || text == "<CQ>";
}

Contact::Contact(Service& service, Settings& settings, Kept& kept, News& news, std::function<void()> changed)
    : service_(service),
      settings_(settings),
      kept_(kept),
      news_(news),
      changed_(std::move(changed)),
      logging_(service.bus()),
      people_(service.bus(), clock_, [this] { after(); }),
      logbook_(service.bus(), "Logbook") {
    offer();
    pages_.usual_report("599");
    logbook_.follow("contacts", [this](const json&) { look_before(); }, [] { return json{{"limit", 1}}; });
    settings_.on("me.", [this](const std::string& name, const json&) {
        if (name != "me.call") return after();
        people_.me(my_call());
        running_.begin(my_call());
    });
}

Contact::~Contact() {
    service_.loop().cancel(telling_);
}

void Contact::offer() {
    service_.look("contact", [this](const json&, const Caller&) { return look(); });
    const auto add = [this](const char* action, std::function<void(const json&)> what) {
        service_.change(action, [this, what](const json& a, const Caller&) -> json {
            if (!open_) throw Refused("Open Chat first.");
            what(a);
            after();
            return nullptr;
        });
    };
    add("talk_to", [this](const json& a) {
        pages_.talk_to(a.at("call").get<std::string>());
        here_hz_ = place().hz;
        last_call_ = call();  // they know whom they chose
    });
    add("contact", [this](const json& a) {
        pages_.correct(a);
        here_hz_ = place().hz;
        last_call_ = call();
    });
    add("contact_save", [this](const json&) { save(); });
}

std::string Contact::call() const {
    const Page* p = pages_.open();
    return p ? p->call : "";
}

std::string Contact::my_call() const {
    const std::string call = settings_.get("me.call", std::string());
    return call.empty() ? "" : call + settings_.get("me.ending", std::string());
}

Place Contact::place() const {
    if (!radio_.is_object()) return {clock_.now(), here_hz_, "", "CW"};
    return {clock_.now(), radio_.value("hz", int64_t{0}), radio_.value("band", ""), "CW"};
}

// ---- Opening and closing

// What wasn't saved when the radio was switched off.
void Contact::known() {
    try {
        pages_.from_kept(kept_.get("unsaved"));
    } catch (const json::exception& e) {
        log_error(std::string("The contact that wasn't saved can't be read: ") + e.what());
    }
    known_ = true;
    after();
}

void Contact::open() {
    open_ = true;
    called_ = false;
    here_hz_ = place().hz;
    running_.begin(my_call());
    after();
}

void Contact::close() {
    for (const std::string& call : pages_.unsaved())
        news_.tell("Contact with " + call + " wasn't saved.", "warn");
    pages_.went_away();
    open_ = called_ = false;
    after();
}

bool Contact::radio_says(const json& state) {
    radio_ = state;
    if (!open_ || !state.is_object()) return false;
    people_.here(place().band, "CW");
    const Page* p = pages_.open();
    const int64_t hz = place().hz;
    if (std::abs(hz - here_hz_) <= (p && p->chosen ? elsewhere_chosen_hz : elsewhere_hz)) return false;
    running_.begin(my_call());
    pages_.went_away();
    called_ = false;
    here_hz_ = hz;
    after();
    return true;
}

// ---- What was read

void Contact::read(const Reading& now) {
    note(now);
    if (!open_) return;
    // Only what won't change any more, and every letter once.
    std::string text;
    std::vector<std::string> calls;
    for (const Line& l : now.lines) {
        if (l.number < line_) continue;
        if (l.number != std::exchange(line_, l.number)) {
            text += ' ';
            letters_ = 0;
        }
        if (l.sure > letters_) {
            text += l.text.substr(letters_, l.sure - letters_);
            letters_ = l.sure;
        }
        for (const Call& c : l.calls)
            if (c.certain) calls.push_back(l.text.substr(c.start, c.length));
    }
    std::optional<Sender> from = now.from;
    if (from && !from->certain) from.reset();
    const std::string who = from ? from->call : "";
    const bool whole = now.ended && !now.lines.empty();
    if (text.empty() && whole == whole_ && who == who_) return;
    who_ = who;
    whole_ = whole;
    if (whole) text += ' ';
    others_ = std::any_of(calls.begin(), calls.end(), [&](const std::string& c) {
        return !same_station(c, my_call()) && !same_station(c, who);
    });
    // Who sent an earlier line may not have sent this one.
    if (from && from->line + 1 != now.lines.size()) from.reset();
    heard(running_.read(text, calls, clock_.now()), from);
}

void Contact::heard(const std::vector<Spoken>& spoken, const std::optional<Sender>& from) {
    const std::string me = my_call();
    const auto take = [&](const Spoken& s) {
        if (same_station(s.from, me)) return;
        if (!s.from.empty()) people_.want(s.from);
        pages_.heard({s.number, s.from, s.to_us, s.report, s.name, s.grid, s.goodbye, ""}, place(), true);
        if (const Page* p = pages_.open(); p && same_station(p->call, s.from)) here_hz_ = place().hz;
    };
    for (size_t i = 0; i < spoken.size(); ++i) {
        Spoken s = spoken[i];
        if (i + 1 == spoken.size() && from && (s.from.empty() || same_station(s.from, from->call))) {
            // Who sends nothing but a callsign answers a CQ with it. Without one, who knows whom they want.
            if (from->how != Sender::How::alone || called_) s.from = from->call;
            s.to_us |= called_ && from->how != Sender::How::cq && !others_;
        }
        take(s);
    }
    after();
}

void Contact::note(const Reading& now) {
    if (!now.from || !now.from->certain || !radio_.is_object() || same_station(now.from->call, my_call()))
        return;
    if (now.from->how == Sender::How::alone && !called_) return;
    const Line& l = now.lines.at(now.from->line);
    const std::string once = now.from->call + " " + std::to_string(l.number);
    if (once == std::exchange(noted_, once)) return;
    logging_.heard({{"call", now.from->call},
                    {"hz", place().hz},
                    {"mode", "CW"},
                    {"snr", std::lround(snr_db(now))},
                    {"time", l.time}});
}

// ---- What went out

void Contact::sent(const Sent& s) {
    heard(running_.end(), {});
    here_hz_ = place().hz;
    Place at = place();
    at.time = s.began;
    called_ = is_cq(s.text);
    if (called_) {
        pages_.called_cq();
    } else if (const int64_t page = s.page ? s.page : pages_.open() ? pages_.open()->id : 0) {
        if (s.answer) pages_.answered_afresh(page);
        pages_.sent(page, digital::contacts::report_in(s.text), digital::contacts::says_goodbye(s.text), at);
    }
    after();
}

// ---- Saving

std::optional<std::string> Contact::why_not_save() const {
    static const Page nobody;
    const Page* p = pages_.open();
    return Pages::why_not_save(p ? *p : nobody);
}

void Contact::save() {
    const auto contact = pages_.save(place());
    if (!contact) return;
    const auto& [page, given] = *contact;
    const auto of = [&given = given](const char* field) { return given.at(field).get<std::string>(); };
    std::string words = of("call");
    if (!of("name").empty()) words += ", " + of("name");
    if (!of("rst_sent").empty()) words += ", " + of("rst_sent") + " sent";
    words += ", " + of("rst_rcvd") + " received";
    json c = given;
    c["open"] = true;  // no site gets it before they have said goodbye
    c["tx_pwr"] = std::min(settings_.get("transmit.watts", 5.0), settings_.get("transmit.max_watts", 8.0));
    logging_.add(std::move(c),
                 {[this, page, words](int64_t entry) {
                      pages_.saved(page, entry);
                      if (entry) open_entries_.insert(entry);
                      news_.tell((entry ? "In your Logbook: " : "Already in your Logbook: ") + words, "ok");
                      after();
                  },
                  [this, page, call = of("call")](const std::string& why) {
                      pages_.not_saved(page);
                      news_.tell("The contact with " + call + " wasn't saved. " + why, "warn");
                      after();
                  }});
}

// ---- What comes of it

void Contact::after() {
    for (const json& c : pages_.take_corrections()) logging_.change(c);
    for (const std::string& call : pages_.take_lost())
        news_.tell("Contact with " + call + " wasn't saved.", "warn");
    if (known_) kept_.set("unsaved", pages_.to_keep());
    const Page* p = pages_.open();
    std::erase_if(open_entries_, [&](int64_t entry) {
        if (p && p->entry == entry && !p->over) return false;
        logging_.change({{"id", entry}, {"open", false}});
        return true;
    });
    if (call() != last_call_) {
        last_call_ = call();
        turned_ = std::chrono::steady_clock::now();
    }
    if (call() != before_for_) look_before();
    if (telling_) return;
    telling_ = service_.loop().after(together, [this] {
        telling_ = 0;
        service_.changed("contact", look());
        changed_();
    });
}

// Their last contact, so that nobody saves the same one twice.
void Contact::look_before() {
    before_for_ = call();
    before_ = nullptr;
    if (before_for_.empty()) return;
    logbook_.look("contacts", {{"search", before_for_}, {"limit", 20}},
                  [this, call = before_for_](const Answer& a) {
                      const Page* now = pages_.open();
                      if (!a.ok || !now || now->call != call) return;
                      for (const json& c : a.value.at("contacts")) {
                          if (c.value("call", "") != call || c.value("id", int64_t{0}) == now->entry)
                              continue;
                          before_ = {{"time", c.at("at")},
                                     {"band", c.value("band", "")},
                                     {"mode", c.value("mode_name", c.value("mode", ""))}};
                          break;
                      }
                      service_.changed("contact", look());
                  });
}

json Contact::km(const Page& p, const std::optional<Known>& known) const {
    const auto me = grid_position(settings_.get("me.grid", std::string()));
    auto them = grid_position(p.grid);
    if (!them && known && !known->country.empty()) them = Position{known->lat, known->lon};
    return me && them ? json(std::lround(km_between(*me, *them))) : json();
}

// The same as in Digital modes.
json Contact::look() const {
    if (!open_) return nullptr;
    static const Page nobody;
    const Page* open = pages_.open();
    const Page& p = open ? *open : nobody;
    const auto known = people_.find(p.call);
    const auto why_not = Pages::why_not_save(p);
    return {{"call", word(p.call)},
            {"sent", word(p.sent)},
            {"received", word(p.received)},
            {"name", word(p.name)},
            {"grid", word(p.grid)},
            {"country", known ? word(known->country) : json()},
            {"km", km(p, known)},
            {"time", moment(p.began)},
            {"hz", p.began > 0 ? json(p.hz) : json()},
            {"mode", word(p.mode)},
            {"heard_time", moment(p.heard_time)},
            {"saved", p.saved},
            {"can_save", why_not ? json(*why_not) : json()},
            {"before", before_},
            {"calls", pages_.calls()}};
}
}  // namespace ox::morse
