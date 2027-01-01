#include "scan.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <map>

#include "common/bands.hpp"
#include "now.hpp"

namespace ox::scanner {
namespace {
constexpr Millis each_tick(20);
constexpr Ms silence_ms = 3000;        // without a word from the chip, and the scan ends
constexpr Ms learn_again_ms = 60'000;  // what quiet is on CB
constexpr Ms no_picture_ms = 1000;
constexpr int pictures_each = 2;
constexpr size_t quiet_ones = 8;      // more than the engine needs, as one of them can give no reading
constexpr int64_t on_channel = 2000;  // as far as the fine-tuning goes

// "s7" and "s9+20" in dBm, as the signal meter shows them.
const std::map<std::string, double> levels{{"s1", -121}, {"s2", -115},   {"s3", -109},  {"s4", -103},
                                           {"s5", -97},  {"s6", -91},    {"s7", -85},   {"s8", -79},
                                           {"s9", -73},  {"s9+10", -63}, {"s9+20", -53}};

const std::map<std::string, std::string> sentences{
    {"no_memories", "No memories yet. GEN, then Memory, saves one."},
    {"no_band", "There's no band here. Tune to one, or press Scan for something else."},
    {"no_list", "The station lists aren't there yet. Try again in a moment."},
    {"all_ignored", "You ignore them all. Choose one, then press Use again."},
    {"transmitting", "Wait until the radio has finished sending."}};

const char* name_of(Scan::State s) {
    constexpr std::array names{"stopped", "looking", "on_air", "listening"};
    return names[static_cast<size_t>(s)];
}

json or_null(const std::optional<double>& v) {
    return v ? json(std::round(*v * 10) / 10) : json();
}
}  // namespace

Scan::Scan(Bus& bus, Receiver& receiver, Settings& settings, Kept& kept, const Around& around,
           std::function<void()> changed)
    : loop_(bus.loop()),
      receiver_(receiver),
      settings_(settings),
      settings_service_(bus, "Settings"),
      stations_(bus, "Stations"),
      kept_(kept),
      around_(around),
      changed_(std::move(changed)) {
    settings_service_.follow("memories", [this](const json& all) {
        memories_ = all;
        build();
    });
}

Scan::~Scan() {
    loop_.cancel(ticking_);
}

// ---- What the lists are made from

void Scan::know_kept() {
    if (by_mcp_) return;
    name_ = kept_.get<std::string>("list", "memories");
    level_ = kept_.get<std::string>("level", "auto");
    if (level_ != "auto" && !levels.contains(level_)) level_ = "auto";
    wait_s_ = kept_.get("wait_s", 5);
    plan_ = kept_.get<std::string>("cb_plan", "");
    area_.clear();
    ask_for_list();
}

// Two of the lists come from Stations.
void Scan::ask_for_list() {
    const bool cb = on_cb();
    waiting_for_list_ = false;
    if (!cb && name_ != "hf_aircraft") return build();
    waiting_for_list_ = true;
    json args = json::object();
    if (cb && !plan_.empty()) args["plan"] = plan_;
    if (!cb && !area_.empty()) args["area"] = area_;
    stations_.look(cb ? "cb" : "aircraft", args, [this, cb, name = name_](const Answer& a) {
        if (name != name_) return;
        waiting_for_list_ = false;
        (cb ? cb_plan_ : aircraft_) = a.ok ? a.value : json();
        if (cb && a.ok && plan_.empty()) plan_ = a.value.value("plan", "");
        build();
        if (std::exchange(start_when_there_, false)) {
            try {
                start();
            } catch (const Refused& why) {
                fail(why.what());
            }
        }
    });
}

void Scan::build() {
    // While it goes round, the list stays what it is.
    if (state_ == State::looking || state_ == State::on_air) return;
    const Spot dial = receiver_.dial();
    if (name_ == "memories") {
        return set_list(memories(memories_, [this](int64_t hz) { return receiver_.reaches(hz); }));
    }
    // The band that the dial is in can be the airband itself.
    if (name_ == "this_band" && on_airband(dial.hz)) name_ = "airband";
    List list = name_ == "this_band" ? this_band(dial.hz, dial.mode, around_.region())
                : name_ == "airband" ? airband()
                : on_cb() ? scanner::cb(cb_plan_, kept_.get("cb_modes", json::object()).value(plan_, ""))
                          : hf_aircraft(aircraft_);
    leave_out(list, around_.birdies());
    set_list(std::move(list));
}

void Scan::set_list(List list) {
    const auto same = [](const Place& a, const Place& b) { return a.hz == b.hz && a.mode == b.mode; };
    const bool new_places =
        !std::equal(list.places.begin(), list.places.end(), list_.places.begin(), list_.places.end(), same);
    list_ = std::move(list);
    if (new_places) {
        std::vector<std::string> groups;
        for (const Place& p : list_.places) groups.push_back(quiet_group(p, around_.region()));
        engine_.start_list(std::move(groups));
        for (size_t i = 0; i < list_.places.size(); ++i)
            engine_.ignore(i, heard_.ignored(list_.places[i].hz));
        if (on_cb()) cb_look_.start(list_.places);
        survey_ = {};
        rounds_ = 0;
    }
    changed_();
}

// ---- Opening and closing

void Scan::open(bool by_mcp) {
    // A person's app stays a person's, and one that MCP had open becomes theirs.
    const bool was_mcps = open_ && by_mcp_;
    if (open_ && (by_mcp || !by_mcp_)) return;
    open_ = true;
    if (was_mcps) make_way();
    by_mcp_ = by_mcp;
    know_kept();
    bars_live();
}

void Scan::close() {
    if (!open_) return;
    open_ = false;
    start_when_there_ = false;
    if (receiver_.has(*this)) {
        // Whoever listens to one stays there. Everything else goes back to where it was.
        const bool stays = state_ == State::listening && !by_mcp_;
        receiver_.give_back(stays);
    }
    if (!by_mcp_) receiver_.forget_home();
    set_state(State::stopped);
    cannot_.clear();
    why_.clear();
    if (std::exchange(by_mcp_, false)) know_kept();
    changed_();
}

void Scan::make_way() {
    start_when_there_ = false;
    if (receiver_.has(*this)) receiver_.give_back(state_ == State::listening && !by_mcp_);
    set_state(State::stopped);
    changed_();
}

void Scan::remember(const std::string& name, const json& value) {
    if (!by_mcp_) kept_.set(name, value);
}

// ---- What is pressed

void Scan::choose(const std::string& list, const std::string& plan, const std::string& area) {
    static const std::array known{"memories", "this_band", "airband", "hf_aircraft", "cb"};
    if (std::find(known.begin(), known.end(), list) == known.end()) throw Refused("There is no such list.");
    const bool again = state_ == State::looking || state_ == State::on_air;
    if (again || on_cb() != (list == "cb")) {
        if (receiver_.has(*this)) receiver_.give_back(state_ == State::listening && !by_mcp_);
        set_state(State::stopped);
    }
    name_ = list;
    area_ = area;
    cannot_.clear();
    why_.clear();
    // CB has an app of its own, and it's not on Scanner's button.
    if (list != "cb") remember("list", list);
    if (list == "cb" && !plan.empty()) {
        plan_ = plan;
        remember("cb_plan", plan);
    }
    start_when_there_ = again && (list == "cb" || list == "hf_aircraft");
    ask_for_list();
    if (again && !start_when_there_) start();
    bars_live();
}

std::string Scan::cannot_start() const {
    if (!cannot_.empty()) return cannot_;
    if (state_ == State::looking || state_ == State::on_air) return "";
    if (receiver_.sending()) return "transmitting";
    if (list_.places.empty())
        return name_ == "memories" ? "no_memories" : name_ == "this_band" ? "no_band" : "no_list";
    return engine_.all_ignored() ? "all_ignored" : "";
}

void Scan::start() {
    if (state_ == State::looking || state_ == State::on_air) return;
    cannot_.clear();
    if (waiting_for_list_) {
        start_when_there_ = true;
        return;
    }
    if (state_ == State::listening && receiver_.has(*this)) receiver_.give_back(!by_mcp_);
    build();
    if (const auto no = sentences.find(cannot_start()); no != sentences.end()) throw Refused(no->second);
    receiver_.check_free();
    run(false);
}

void Scan::carry_on() {
    if (state_ != State::listening) return start();
    receiver_.check_free();
    if (list_.places.empty() || engine_.all_ignored()) return start();
    if (receiver_.has(*this)) receiver_.give_back(!by_mcp_);
    run(true);
}

void Scan::run(bool from_the_next) {
    why_.clear();
    listens_ = false;
    rounds_ = 0;
    carries_on_ = from_the_next;
    last_sign_ = now_ms();
    set_state(State::looking);
    receiver_.take(*this, hold());
}

Hold Scan::hold() const {
    Hold h;
    h.why = on_cb() ? "CB channels" : "Scanner";
    h.quiet = !listens_;
    h.ends_on_touch = by_mcp_;
    h.may_talk = listens_ && !by_mcp_;
    if (on_cb()) h.receive = {{"radio.zoom", cb_zoom}};
    return h;
}

void Scan::has_it() {
    if (on_cb()) receiver_.pictures(true);
    if (listens_) {
        if (listens_to_.hz) receiver_.tune(listens_to_);
        return;
    }
    const Ms now = now_ms();
    last_sign_ = now;
    engine_.wait(wait_s_ * 1000);
    const auto fixed = levels.find(level_);
    engine_.stop_at(fixed == levels.end() ? std::nullopt : std::optional(fixed->second));
    if (on_cb()) return survey();
    if (carries_on_) {
        engine_.carry_on(now);
    } else {
        const int64_t hz = receiver_.dial().hz;
        const auto here = std::find_if(list_.places.begin(), list_.places.end(),
                                       [hz](const Place& p) { return p.hz == hz; });
        engine_.start(here == list_.places.end() ? 0 : static_cast<size_t>(here - list_.places.begin()), now);
    }
    tick();
}

void Scan::stop() {
    start_when_there_ = false;
    if (state_ == State::stopped || state_ == State::listening) return;
    engine_.stop();
    survey_.on = false;
    set_state(State::listening);
    if (by_mcp_)
        receiver_.quiet(false);
    else
        receiver_.give_back(true);
    bars_live();
    changed_();
}

void Scan::skip() {
    if (state_ != State::on_air) return;
    engine_.skip(now_ms());
    tick();
}

Spot Scan::place_for(int64_t hz) const {
    for (const Place& p : list_.places)
        if (std::abs(p.hz - hz) <= (on_cb() ? on_channel : 0)) return {hz, p.mode};
    for (const Heard::Row& r : heard_.rows())
        if (r.hz == hz) return {hz, r.mode};
    return {hz, receiver_.dial().mode};
}

void Scan::listen_to(int64_t hz) {
    if (!receiver_.reaches(hz)) throw Refused("The radio can't tune there.");
    receiver_.check_free();
    start_when_there_ = false;
    why_.clear();
    const Spot to = place_for(hz);
    const bool there = state_ == State::on_air && spot(engine_.at()) == to;
    const bool looked = state_ == State::looking || state_ == State::on_air;
    engine_.stop();
    survey_.on = false;
    set_state(State::listening);
    if (on_cb()) {
        for (const Place& p : list_.places)
            if (std::abs(p.hz - hz) <= on_channel) remember("cb_channel", p.channel);
    }
    listens_ = true;
    listens_to_ = to;
    if (by_mcp_ && !receiver_.has(*this)) return receiver_.take(*this, hold());
    if (receiver_.has(*this)) {
        if (!there) receiver_.tune(to);
        // It's never the person's own dial that goes there for MCP. And from one CB channel to the next, the
        // wide picture stays.
        if (by_mcp_)
            receiver_.quiet(false);
        else if (!on_cb() || looked)
            receiver_.give_back(true);
    } else {
        receiver_.send_person_to(to);
    }
    bars_live();
    changed_();
}

// CB's bars need a wide picture, also while a person listens to a channel there. Anywhere else they don't.
void Scan::bars_live() {
    if (!open_ || !on_cb() || by_mcp_ || receiver_.in_use() || receiver_.sending()) return;
    if (state_ == State::looking || state_ == State::on_air || waiting_for_list_) return;
    const int64_t hz = receiver_.dial().hz;
    const bool on_it = std::any_of(list_.places.begin(), list_.places.end(),
                                   [hz](const Place& p) { return std::abs(p.hz - hz) <= on_channel; });
    const json by = receiver_.state().is_object() ? receiver_.state().value("borrowed", json()) : json();
    if (!on_it || by.is_object()) return;
    set_state(State::listening);
    listens_ = true;
    listens_to_ = {};
    receiver_.take(*this, hold());
}

void Scan::ignore(int64_t hz, bool on) {
    heard_.ignore(hz, on);
    const bool here = state_ == State::on_air && list_.places[engine_.at()].hz == hz;
    for (size_t i = 0; i < list_.places.size(); ++i)
        if (list_.places[i].hz == hz) engine_.ignore(i, on);
    if (!on && cannot_ == "all_ignored") cannot_.clear();
    if (on && here) return skip();
    changed_();
}

void Scan::stop_level(const std::string& level) {
    const auto fixed = levels.find(level);
    if (level != "auto" && fixed == levels.end()) throw Refused("The level is Auto, or S1 to S9+20.");
    level_ = level;
    remember("level", level);
    engine_.stop_at(level == "auto" ? std::nullopt : std::optional(fixed->second));
    changed_();
}

void Scan::wait(int seconds) {
    if (seconds != 2 && seconds != 5 && seconds != 10) throw Refused("It can wait for 2, 5 or 10 seconds.");
    wait_s_ = seconds;
    remember("wait_s", seconds);
    engine_.wait(seconds * 1000);
    changed_();
}

// ---- Going round

void Scan::set_state(State to) {
    state_ = to;
    const bool runs = to == State::looking || to == State::on_air;
    if (runs && !ticking_) ticking_ = loop_.every(each_tick, [this] { tick(); });
    if (!runs) {
        loop_.cancel(std::exchange(ticking_, 0));
        engine_.stop();
        survey_.on = false;
    }
}

void Scan::tick() {
    if (!receiver_.ready(*this)) return;
    const Ms now = now_ms();
    if (now - last_sign_ >= silence_ms) {
        cannot_ = "no_readings";
        return fail("Stopped: the radio chip isn't answering.");
    }
    if (survey_.on) return survey_goes_on();
    const auto to = engine_.next(now);
    if (to) return look_at(*to);
    if (engine_.state() == Engine::State::on_air && state_ != State::on_air) return hear_it();
    if (engine_.state() != Engine::State::stopped) return;
    if (on_cb() && engine_.done()) return survey();
    if (state_ == State::looking || state_ == State::on_air) {
        cannot_ = "all_ignored";
        fail(sentences.at("all_ignored"));
    }
}

void Scan::look_at(size_t i) {
    receiver_.quiet(true);
    receiver_.tune(spot(i));
    if (state_ == State::on_air) set_state(State::looking);
    changed_();
}

void Scan::hear_it() {
    const Place& p = list_.places[engine_.at()];
    set_state(State::on_air);
    receiver_.quiet(false);
    heard_.begin(p.hz, p.mode, p.name, dbm_, std::time(nullptr));
    if (p.name.empty()) ask_name(p.hz);
    changed_();
}

// Who it is can be another one at another time of the day, so it's asked each time.
void Scan::ask_name(int64_t hz) {
    stations_.look("name", {{"hz", hz}}, [this, hz](const Answer& a) {
        Heard::Row* row = heard_.find(hz);
        if (!row || !a.ok || !a.value.is_object() || a.value.value("kind", "band") == "band") return;
        row->name = a.value.value("name", "");
        changed_();
    });
}

void Scan::reading(double dbm) {
    const Ms now = last_sign_ = now_ms();
    if (state_ != State::looking && state_ != State::on_air) return;
    if (survey_.on) return;
    dbm_ = dbm;
    engine_.reading(now, dbm);
    if (state_ == State::on_air) {
        if (Heard::Row* row = heard_.find(list_.places[engine_.at()].hz)) {
            const auto least = engine_.level(engine_.at());
            if (least && dbm >= *least - 3) row->last = std::time(nullptr);
            if (dbm > row->peak_dbm) row->peak_dbm = dbm, changed_();
        }
    }
    tick();
}

void Scan::fail(const std::string& why) {
    receiver_.give_back(false);
    set_state(State::stopped);
    why_ = why;
    changed_();
}

void Scan::lost(const std::string& why) {
    // A person listens to the channel all the same. Only the bars stand still.
    if (state_ == State::listening && !by_mcp_) return changed_();
    set_state(State::stopped);
    why_ = why;
    changed_();
}

// The knob, without the app having asked first.
void Scan::person_tuned(const Spot& to) {
    if (state_ == State::looking || state_ == State::on_air) return stop();
    const auto channel = std::find_if(list_.places.begin(), list_.places.end(),
                                      [&](const Place& p) { return std::abs(p.hz - to.hz) <= on_channel; });
    if (channel == list_.places.end()) {
        receiver_.give_back(true);
        return changed_();
    }
    // AM/FM and SSB on the front are this app's buttons for the mode, and it stays for the next channel.
    json modes = kept_.get("cb_modes", json::object());
    modes[plan_] = to.mode;
    remember("cb_modes", modes);
    remember("cb_channel", channel->channel);
    const List list = scanner::cb(cb_plan_, to.mode);
    for (Place& p : list_.places)
        for (const Place& now : list.places)
            if (now.channel == p.channel) p.mode = now.mode;
    changed_();
}

void Scan::radio_changed() {
    if (state_ == State::stopped || (state_ == State::listening && !receiver_.has(*this))) {
        build();
        bars_live();
    }
}

// ---- CB

// All the channels in two or three pictures.
void Scan::survey() {
    survey_.on = true;
    survey_.at = 0;
    survey_.pictures = 0;
    survey_.tuned = now_ms();
    receiver_.quiet(true);
    if (state_ == State::on_air) set_state(State::looking);
    receiver_.tune({cb_look_.places()[0], list_.places[0].mode});
    ++rounds_;
    changed_();
}

void Scan::picture(const Line& line) {
    const Ms now = last_sign_ = now_ms();
    cb_look_.picture(now, line);
    if (!survey_.on) return;
    const auto wanted = static_cast<double>(cb_look_.places()[survey_.at]);
    if (taken_at(line, wanted) && line.span_hz > 300'000) ++survey_.pictures;
    survey_goes_on();
}

void Scan::survey_goes_on() {
    const Ms now = now_ms();
    if (survey_.pictures < pictures_each && now - survey_.tuned < no_picture_ms) return;
    if (++survey_.at >= cb_look_.places().size()) return after_survey();
    survey_.pictures = 0;
    survey_.tuned = now;
    receiver_.tune({cb_look_.places()[survey_.at], list_.places[0].mode});
}

void Scan::after_survey() {
    survey_.on = false;
    const Ms now = now_ms();
    // The meter has to know what quiet is before it can say that somebody is there.
    const bool learn = level_ == "auto" && (!survey_.learned || now - *survey_.learned >= learn_again_ms);
    if (learn) survey_.learned = now;
    engine_.look_at(learn ? cb_look_.quietest(quiet_ones) : cb_look_.busy(), now);
    if (engine_.all_ignored()) {
        cannot_ = "all_ignored";
        return fail(sentences.at("all_ignored"));
    }
    if (engine_.done()) return survey();
    tick();
}

// ---- What it says

json Scan::look() const {
    const bool runs = state_ == State::looking || state_ == State::on_air;
    const size_t at = engine_.at();
    Spot here = receiver_.dial();
    if (runs && !list_.places.empty()) here = spot(at);
    json heard = json::array();
    for (const Heard::Row& r : heard_.rows())
        heard.push_back({{"hz", r.hz},
                         {"mode", r.mode},
                         {"name", r.name},
                         {"last", r.last},
                         {"peak_dbm", r.peak_dbm > -200 ? json(std::round(r.peak_dbm)) : json()},
                         {"times", r.times},
                         {"ignored", heard_.ignored(r.hz)},
                         {"live", state_ == State::on_air && r.hz == here.hz}});
    std::string name;
    for (const Heard::Row& r : heard_.rows())
        if (r.hz == here.hz) name = r.name;
    if (name.empty() && at < list_.places.size() && list_.places[at].hz == here.hz)
        name = list_.places[at].name;
    const auto fixed = levels.find(level_);
    const auto round_took = on_cb() ? std::nullopt : engine_.round_took();
    return {{"list", name_},
            {"list_name", list_.title},
            {"from_hz", list_.from_hz},
            {"to_hz", list_.to_hz},
            {"step_hz", list_.step_hz},
            {"total", list_.places.size()},
            {"position", list_.places.empty() ? 0 : at + 1},
            {"round", on_cb() ? std::max(rounds_, 1) : engine_.round()},
            {"round_s", round_took ? (*round_took + 999) / 1000 : 0},
            {"state", name_of(state_)},
            {"cannot_start", cannot_start()},
            {"why", why_},
            {"hz", here.hz},
            {"mode", here.mode},
            {"name", name},
            {"stop_level", level_},
            {"stop_dbm", fixed != levels.end() ? json(fixed->second)
                         : runs                ? or_null(engine_.level(at))
                                               : json()},
            {"wait_s", wait_s_},
            {"heard", heard}};
}

json Scan::cb() const {
    const Ms now = now_ms();
    const int64_t utc = std::time(nullptr);
    json channels = json::array();
    for (size_t i = 0; on_cb() && i < list_.places.size(); ++i) {
        const Place& p = list_.places[i];
        const CbLook::Bar& bar = cb_look_.bars()[i];
        json c{
            {"n", p.channel},  {"hz", p.hz},       {"mode", p.mode},      {"dbm", or_null(bar.dbm)},
            {"seen", nullptr}, {"heard", nullptr}, {"peak_dbm", nullptr}, {"ignored", heard_.ignored(p.hz)}};
        if (bar.dbm) c["seen"] = utc - (now - bar.seen) / 1000;
        for (const Heard::Row& r : heard_.rows())
            if (r.hz == p.hz) c["heard"] = r.last, c["peak_dbm"] = std::round(r.peak_dbm);
        channels.push_back(std::move(c));
    }
    return {{"plan", plan_},
            {"quiet_dbm", or_null(cb_look_.quiet())},
            {"last_channel", kept_.get("cb_channel", 19)},
            {"channels", channels}};
}
}  // namespace ox::scanner
