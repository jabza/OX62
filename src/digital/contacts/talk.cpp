#include "talk.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "callsign.hpp"
#include "common/mcp.hpp"
#include "rows.hpp"

namespace ox::digital::contacts {
namespace {
constexpr int64_t elsewhere_hz = 3000;  // nobody is heard at both places
constexpr size_t most_waiting = 5;
constexpr Millis together(50);

json word(const std::string& text) {
    return text.empty() ? json() : json(text);
}
json moment(double time) {
    return time > 0 ? json(time) : json();
}

std::string mode_of(const Open& o) {
    return o.mode->name == "olivia" ? o.mode->label + " " + o.kind->name : o.mode->label;
}
}  // namespace

Talk::Talk(Digital& digital, People& people, Logging& logging)
    : digital_(digital), people_(people), logging_(logging), logbook_(digital.service().bus(), "Logbook") {
    offer();
    change();
    logbook_.follow("contacts", [this](const json&) { look_before(); }, [] { return json{{"limit", 1}}; });
}

Talk::~Talk() {
    digital_.loop().cancel(closing_);
    digital_.loop().cancel(telling_);
}

void Talk::offer() {
    Service& s = digital_.service();
    s.look("stations", [this](const json&, const Caller&) { return list(true); });
    s.look("messages", [this](const json&, const Caller&) { return list(false); });
    s.look("contact", [this](const json&, const Caller&) { return contact(); });
    s.look("wording", [this](const json&, const Caller&) { return wording(); });
    s.send("message", [this](const json& a, const Caller& c) -> json {
        pressed(a, c, [&] { return ready_one(a.at("which").get<std::string>(), a); });
        return nullptr;
    });
    s.send("say", [this](const json& a, const Caller& c) -> json {
        pressed(a, c, [&] { return own_words(a); });
        return nullptr;
    });
    s.send("heartbeat", [this](const json& a, const Caller& c) -> json {
        pressed(a, c, [&]() -> Going {
            if (sort_ != Sort::js8) throw Refused("Only JS8 has a heartbeat.");
            return {"heartbeat", "HB " + grid4()};
        });
        return nullptr;
    });
}

// They change what a person sends or saves, so MCP has none of them.
void Talk::change() {
    const auto add = [this](const std::string& action, const std::function<void(const json&)>& what) {
        digital_.service().change(action, [this, what](const json& a, const Caller& c) -> json {
            not_from_mcp(c);
            what(a);
            after();
            return nullptr;
        });
    };
    add("talk_to", [this](const json& a) {
        if (!is_open()) throw Refused("Open Digital modes first.");
        pages_.talk_to(a.at("call").get<std::string>());
    });
    add("contact", [this](const json& a) {
        if (!is_open()) throw Refused("Open Digital modes first.");
        pages_.correct(a);
    });
    add("wording", [this](const json& a) {
        const std::string name = a.at("name").get<std::string>();
        usual_wording(name);  // refuses one that isn't there
        digital_.kept().set("contacts.wording", name, one_line(a.at("text").get<std::string>()));
    });
    digital_.service().change("contact_save", [this](const json&, const Caller& c) -> json {
        save(c);
        return nullptr;
    });
}

// ---- Which mode it is

void Talk::opened() {
    const Open& o = *digital_.open_now();
    const std::string& name = o.mode->name;
    const bool typed = name == "rtty" || name == "psk31" || name == "psk63" || name == "olivia";
    sort_ = typed ? Sort::typed : name == "js8" ? Sort::js8 : name == "sstv" ? Sort::sstv : Sort::none;
    if (!is_open()) return;
    const Me me = digital_.me();
    people_.here(o.band, mode_of(o));
    people_.me(me.call);
    pages_.usual_report(sort_ == Sort::typed ? "599" : sort_ == Sort::sstv ? "595" : "");
    running_.begin(me.call);
    talking_to_.clear();  // the reader is new

    // Another speed of JS8 has the same stations.
    if (where() != where_) {
        pages_.went_away();
        js8_.clear();
        likely_ = sort_ == Sort::js8 ? "snr" : "cq";
    }
    where_ = where();
    hz_ = o.hz;
    if (!std::exchange(remembers_, true))
        pages_.from_kept(digital_.kept().get("contacts.unsaved", json::array()));
    after();
}

std::string Talk::where() const {
    const Open& o = *digital_.open_now();
    return o.mode->name + " " + std::to_string(o.hz) + " " + digital_.me().call;
}

void Talk::closed() {
    sort_ = Sort::none;
    digital_.loop().cancel(closing_);
    // Another mode may be opened in the same moment, and then the person is still there.
    closing_ = digital_.loop().after(Millis(0), [this] {
        closing_ = 0;
        if (digital_.open_now()) return;
        for (const std::string& call : pages_.unsaved())
            digital_.tell("Contact with " + call + " wasn't saved.", "warn");
        pages_.went_away();
        where_.clear();
    });
}

void Talk::moved() {
    const int64_t hz = digital_.open_now()->hz;
    heard(running_.end(), digital_.clock().now());
    js8_.clear();
    if (std::abs(hz - hz_) > elsewhere_hz) pages_.went_away();
    hz_ = hz;
    where_ = where();
    going_.reset();
    waiting_.clear();
    after();
}

// ---- What was heard

Place Talk::place(double time) const {
    const Open& o = *digital_.open_now();
    return {time, o.hz + std::lround(o.mark_hz), o.band, mode_of(o)};
}

void Talk::read(const Words& words) {
    if (sort_ != Sort::typed) return;
    heard(running_.read(words.text, words.calls, words.time), words.time);
    after();
}

void Talk::heard(const std::vector<Spoken>& spoken, double time) {
    const std::string me = digital_.me().call;
    for (const Spoken& s : spoken) {
        if (same_station(s.from, me)) continue;
        if (!s.from.empty()) people_.want(s.from);
        pages_.heard({s.number, s.from, s.to_us, s.report, s.name, s.grid, s.goodbye, ""}, place(time), true);
    }
}

void Talk::read(const Row& row) {
    if (sort_ != Sort::js8) return;
    const Kind* kind = digital_.open_now()->mode->kind(row.speed);
    js8_.drop_old(digital_.clock().now());
    heard(js8_.read(row, kind ? kind->turn_s : 15, digital_.me().call));
    after();
}

void Talk::heard(const Js8Message& m) {
    const Js8Said& s = m.said;
    const std::string me = digital_.me().call;
    if (s.from.empty() || same_station(s.from, me)) return;
    people_.want(s.from);
    if (m.growing && m.last_time > m.time) return;  // its first part and all of it are enough
    json station{{"call", s.from},
                 {"hz", digital_.open_now()->hz + std::lround(m.hz)},
                 {"mode", "JS8"},
                 {"snr", m.snr_db},
                 {"time", static_cast<int64_t>(m.last_time)}};
    if (!s.grid.empty()) station["grid"] = s.grid;
    logging_.heard(std::move(station));
    if (m.doubt) return;
    // A program answers a heartbeat by itself, so that isn't somebody who talks to us.
    pages_.heard({-m.id, s.from, same_station(s.to, me) && !s.heartbeat, s.report, "", s.grid, s.goodbye,
                  report_text(m.snr_db)},
                 place(m.last_time), false);
}

// ---- Sending

void Talk::call_cq(const json& args, const Caller& caller) {
    pressed(args, caller, [&]() -> Going {
        if (sort_ != Sort::js8) return ready_one("cq", args);
        return {"cq", "CQ CQ CQ " + grid4(), 0, true};
    });
}

// What is ready goes out after what is going out now.
void Talk::pressed(const json& args, const Caller& caller, const Make& make) {
    digital_.asked_by(args, caller);
    try {
        if (sort_ == Sort::none || sort_ == Sort::sstv)
            throw Refused("This is for JS8, RTTY, PSK and Olivia.");
        if (waiting_.size() >= most_waiting) throw Refused("Wait until the last one is out.");
        Going next = make();
        going_ ? waiting_.push_back(std::move(next)) : go(std::move(next));
    } catch (...) {
        if (!going_) digital_.silence();
        throw;
    }
    after();
}

Talk::Going Talk::ready_one(const std::string& name, const json& args) {
    if (const std::string to = args.value("to", ""); !to.empty()) pages_.talk_to(to);
    const Page* p = pages_.open();
    const bool typed = sort_ == Sort::typed;
    const std::string wording = typed ? wording_of(name) : js8_text(name, "{TO}", "{RST}");
    if (needs_their_call(wording) && (!p || p->call.empty())) throw Refused("Add their callsign first.");
    const Fill f = fill();
    if (!typed && name == "snr" && f.rst.empty()) throw Refused(p->call + " hasn't been heard yet.");
    const std::string text = filled(wording, f, digital_.open_now()->mode->name == "rtty");
    return {name, text, name != "cq" && p ? p->id : 0, name == "cq"};
}

Talk::Going Talk::own_words(const json& args) {
    if (const std::string to = args.value("to", ""); !to.empty()) pages_.talk_to(to);
    const std::string text = one_line(args.at("text").get<std::string>());
    if (text.empty()) throw Refused("There is nothing to send.");
    const Page* p = pages_.open();
    const bool cq = text.starts_with("CQ ") || text.starts_with("cq ");
    if (cq || !p || p->call.empty()) return {"", text, 0, cq};
    return {"", sort_ == Sort::js8 ? p->call + " " + text : text, p->id, false};
}

void Talk::go(Going going) {
    began_ = 0;
    going_ = std::move(going);
    digital_.send({going_->text, ""}, next_turn());
}

double Talk::next_turn() const {
    const auto turn = digital_.turn_now();
    if (!turn) return 0;
    return digital_.clock().now() - turn->begins < digital_.latest_s() ? turn->begins : turn->ends();
}

void Talk::sending(const Wave& wave) {
    const double now = digital_.clock().now();
    if (!began_) {
        began_ = now;
        if (sort_ == Sort::typed) heard(running_.end(), now);
    }
    if (sort_ == Sort::js8 && going_) {
        const auto turn = digital_.turn_now();
        js8_.add_ours(wave.text, turn ? turn->begins : now, digital_.open_now()->mark_hz,
                      digital_.open_now()->kind->name);
    }
    after();
}

void Talk::sent(bool whole) {
    js8_.ours_ended(whole);
    std::optional<Going> last = std::exchange(going_, {});
    const Page* p = pages_.open();
    if (whole && last)
        went_out(*last);
    else if (whole && sort_ == Sort::sstv && p)  // a picture, which another part sends
        pages_.sent(p->id, p->sent, false, place(began_));
    const bool too_late = !whole && last && !began_ && !last->again;
    if (too_late) {
        last->again = true;
        go(std::move(*last));
    } else if (!waiting_.empty()) {
        Going next = std::move(waiting_.front());
        waiting_.pop_front();
        go(std::move(next));
    } else {
        began_ = 0;
    }
    after();
}

void Talk::went_out(const Going& g) {
    if (!g.name.empty() && sort_ == Sort::typed) likely_ = likely_after(g.name);
    if (g.cq) return pages_.called_cq();
    if (g.name == "answer" || g.name == "snr") pages_.answered_afresh(g.page);
    if (sort_ == Sort::typed)
        return pages_.sent(g.page, report_in(g.text), says_goodbye(g.text), place(began_));
    const Js8Said said = js8_said(digital_.me().call + ": " + g.text);
    pages_.sent(g.page, said.report, said.goodbye, place(began_));
}

void Talk::stopped() {
    js8_.ours_ended(false);
    waiting_.clear();
    going_.reset();
    began_ = 0;
    if (is_open()) after();
}

std::string Talk::wording_of(const std::string& name) const {
    const std::string usual = usual_wording(name);
    const std::string own = digital_.kept().get("contacts.wording", name, std::string());
    return own.empty() ? usual : own;
}

std::string Talk::grid4() const {
    return digital_.me().grid.substr(0, 4);
}

Fill Talk::fill() const {
    const Me me = digital_.me();
    const Page* p = pages_.open();
    Fill f{me.call, p ? p->call : "", p ? p->sent : "", me.grid, me.name};
    if (sort_ != Sort::js8) return f;
    const auto db = js8_.report_for(f.to);
    f.rst = db ? report_text(*db) : "";
    return f;
}

// ---- What the person does with the page

void Talk::save(const Caller& caller) {
    not_from_mcp(caller);
    if (!is_open()) throw Refused("Open Digital modes first.");
    const auto contact = pages_.save(place(digital_.clock().now()));
    if (!contact) return;
    const auto& [page, given] = *contact;
    json c = given;
    c["tx_pwr"] = digital_.watts();
    std::string words = given.at("call").get<std::string>();
    if (given.at("name") != "") words += ", " + given.at("name").get<std::string>();
    if (given.at("rst_sent") != "") words += ", " + given.at("rst_sent").get<std::string>() + " sent";
    words += ", " + given.at("rst_rcvd").get<std::string>() + " received";
    logging_.add(std::move(c),
                 {[this, page, words](int64_t entry) {
                      pages_.saved(page, entry);
                      digital_.tell((entry ? "In your Logbook: " : "Already in your Logbook: ") + words);
                      after();
                  },
                  [this, page, call = given.at("call").get<std::string>()](const std::string& why) {
                      pages_.not_saved(page);
                      digital_.tell("The contact with " + call + " wasn't saved. " + why, "warn");
                      after();
                  }});
    after();
}

// ---- What comes of it

void Talk::more_is_known() {
    if (is_open()) after();
}

void Talk::after() {
    for (const json& c : pages_.take_corrections()) logging_.change(c);
    for (const std::string& call : pages_.take_lost())
        digital_.tell("Contact with " + call + " wasn't saved.", "warn");
    if (json unsaved = pages_.to_keep(); remembers_ && unsaved != kept_) {
        digital_.kept().set("contacts.unsaved", unsaved);
        kept_ = std::move(unsaved);
    }
    const Page* p = pages_.open();
    if (sort_ == Sort::typed && likely_ == "cq" && p && !p->begun()) likely_ = "answer";
    if (sort_ == Sort::js8) {
        const std::string partner = p && p->begun() && !p->over ? p->call : "";
        if (partner != talking_to_) digital_.talking_to(talking_to_ = partner);
    }
    if ((p ? p->call : "") != before_for_) look_before();
    if (telling_) return;
    telling_ = digital_.loop().after(together, [this] {
        telling_ = 0;
        for (const char* what : {"contact", "wording"}) digital_.service().changed(what);
        if (sort_ == Sort::js8)
            for (const char* what : {"stations", "messages"}) digital_.service().changed(what);
    });
}

// Their last contact, so that nobody saves the same one twice.
void Talk::look_before() {
    const Page* p = pages_.open();
    before_for_ = p ? p->call : "";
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
                      digital_.service().changed("contact");
                  });
}

json Talk::contact() const {
    if (!is_open()) return nullptr;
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
            {"km", contacts::place(p.grid, known, digital_.me().grid).km},
            {"time", moment(p.began)},
            {"hz", p.began > 0 ? json(p.hz) : json()},
            {"mode", word(p.mode)},
            {"heard_time", moment(p.heard_time)},
            {"saved", p.saved},
            {"can_save", why_not ? json(*why_not) : json()},
            {"before", before_},
            {"calls", pages_.calls()}};
}

json Talk::wording() const {
    json all = json::array();
    if (sort_ == Sort::typed || sort_ == Sort::js8) {
        const bool typed = sort_ == Sort::typed;
        const Fill f = fill();
        const bool rtty = digital_.open_now()->mode->name == "rtty";
        for (const std::string& name : typed ? typed_messages() : js8_messages()) {
            const std::string text = typed ? wording_of(name) : js8_text(name, "{TO}", "{RST}");
            const bool unknown = (f.to.empty() && needs_their_call(text)) || (name == "snr" && f.rst.empty());
            all.push_back(
                {{"name", name}, {"text", text}, {"sends", unknown ? json() : json(filled(text, f, rtty))}});
        }
    }
    return {{"messages", all}, {"likely", all.empty() ? json() : json(likely_)}};
}

json Talk::list(bool stations) const {
    if (sort_ != Sort::js8) return json::array();
    const auto knows = [this](const std::string& call) { return people_.find(call); };
    const Me me = digital_.me();
    return stations ? js8_.stations(knows, me.call, me.grid) : js8_.messages(knows, me.call, me.grid);
}
}  // namespace ox::digital::contacts
