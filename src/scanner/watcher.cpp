#include "watcher.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <filesystem>

#include "common/bands.hpp"
#include "common/paths.hpp"
#include "lists.hpp"
#include "now.hpp"
#include "picture.hpp"

namespace ox::scanner {
namespace {
constexpr Ms again_ms = 5000;
constexpr int64_t longest_s = 24 * 3600;
constexpr int empty_percent = 5;      // the radio's first warning
constexpr double beside_hz = 20'000;  // as far as the noise next to a station is looked at

Moment moment() {
    return {now_ms(), std::time(nullptr)};
}

int64_t free_bytes() {
    std::error_code none;
    const auto room = std::filesystem::space(paths::data("watch"), none);
    return none ? 0 : static_cast<int64_t>(room.available);
}

json mark_json(const WatchMark& m) {
    return {{"n", m.n},
            {"from", m.from},
            {"seconds", std::round(m.seconds)},
            {"peak_dbm", std::round(m.peak_dbm)},
            {"file", m.file},
            {"saved", m.saved}};
}
}  // namespace

Watcher::Watcher(Bus& bus, Receiver& receiver, const Around& around, std::function<void()> changed)
    : loop_(bus.loop()),
      receiver_(receiver),
      around_(around),
      sound_(bus, "Sound"),
      radio_(bus, "Radio"),
      changed_(std::move(changed)),
      store_(paths::data("watch"), free_bytes) {
    radio_.follow("power", [this](const json& p) {
        if (!p.is_object() || !p.value("percent", json()).is_number()) return;
        battery_low_ = p.value("steady", false) && !p.value("plugged_in", false) &&
                       p["percent"].get<double>() <= empty_percent;
    });
}

Watcher::~Watcher() {
    loop_.cancel(ticking_);
}

// ---- Starting and ending

std::string Watcher::start(std::vector<WatchRow> rows, int64_t until, bool by_mcp) {
    const int64_t now = std::time(nullptr);
    if (running()) throw Refused("Watch is running. Stop it first.");
    if (rows.empty()) throw Refused("Add a frequency first.");
    if (rows.size() > Night::most_rows) throw Refused("A watch can have 20 frequencies.");
    for (const WatchRow& r : rows)
        if (!receiver_.reaches(r.hz) || !mode_from(r.mode)) throw Refused("The radio can't tune there.");
    if (until && until <= now) throw Refused("Choose a time that is still to come.");
    if (until > now + longest_s) throw Refused("A watch can last a day at most.");
    if (battery_low_) throw Refused("The battery is low. Plug the radio in first.");
    receiver_.check_free();
    Watch w;
    w.from = now;
    w.until = until;
    w.by_mcp = by_mcp;
    w.rows = std::move(rows);
    store_.begin(std::move(w));
    night_.reset();
    waiting_ = false;
    ticking_ = loop_.every(Millis(100), [this] { tick(); });
    take();
    changed_();
    return store_.running()->id;
}

void Watcher::take() {
    // In the widest picture one sees best what's noise and what isn't. Whoever touches the radio shares it,
    // as one wrong press would cost the night.
    receiver_.take(*this, {.why = "Watch", .silent = true, .receive = {{"radio.zoom", 1}}});
}

void Watcher::stop(const std::string& why) {
    if (running()) end("stopped", why);
}

void Watcher::end(const std::string& state, const std::string& why) {
    loop_.cancel(std::exchange(ticking_, 0));
    const Moment now = moment();
    if (night_) night_->stop(now);
    store_.end(state, why, now.utc);
    night_.reset();
    if (receiver_.has(*this)) receiver_.give_back(false);
    changed_();
}

void Watcher::tick() {
    const Moment now = moment();
    const Watch* w = store_.running();
    if (w->until && now.utc >= w->until) return end("finished", "");
    if (battery_low_) return end("stopped", "Stopped: the battery was low");
    if (waiting_ && now.ms >= again_) {
        waiting_ = false;
        take();
    } else if (night_ && receiver_.ready(*this)) {
        night_->tick(now);
    }
}

// ---- The radio

void Watcher::has_it() {
    receiver_.pictures(true);
    if (night_) return night_->go_on(moment());
    std::vector<std::string> groups;
    for (const WatchRow& r : store_.running()->rows)
        groups.push_back(
            quiet_group({.hz = r.hz, .mode = r.mode, .name = r.name, .channel = 0}, around_.region()));
    night_.emplace(store_, *this, std::move(groups), moment());
}

// After a fault of Radio's the night goes on, with a gap in it.
void Watcher::lost(const std::string&) {
    if (!running()) return;
    if (night_) night_->pause(moment());
    waiting_ = true;
    again_ = now_ms() + again_ms;
    changed_();
}

void Watcher::tune(const WatchRow& row) {
    quiet_dbm_.reset();
    receiver_.tune({row.hz, row.mode});
    changed_();
}

void Watcher::reading(double dbm) {
    if (!night_) return;
    const bool was = night_->on_air();
    night_->reading(moment(), dbm, quiet_dbm_);
    if (night_->on_air() != was) changed_();
}

// What the meter would say if nobody were there, from the noise beside the frequency.
void Watcher::picture(const Line& line) {
    if (!night_) return;
    const auto hz = static_cast<double>(store_.running()->rows[night_->at()].hz);
    if (!taken_at(line, hz)) return;
    const auto point = floor_between(line, hz - beside_hz, hz + beside_hz);
    const json& s = receiver_.state();
    const double width = s.is_object() ? s.value("high_hz", 0.) - s.value("low_hz", 0.) : 0;
    if (point && width > 0) quiet_dbm_ = in_width(*point, step_of(line), width);
}

// Display asks before it tunes. Whoever tunes all the same has to get what they want.
void Watcher::person_tuned(const Spot&) {
    stop("Stopped: somebody tuned the radio");
}

// ---- Recording

void Watcher::record(const std::string& file, double seconds, double before_s) {
    sound_.listen(
        "watch_record",
        {{"watch", store_.running()->id}, {"file", file}, {"seconds", seconds}, {"before_s", before_s}},
        [this, n = ++recording_](const Answer& a) {
            if (!a.ok && night_ && n == recording_) night_->not_recorded(moment());
        });
}

void Watcher::record_stop() {
    ++recording_;
    sound_.listen("watch_record_stop");
}

// ---- What there is

Watch& Watcher::watch(const std::string& id) {
    Watch* w = store_.find(id);
    if (!w) throw Refused("That watch isn't there any more.");
    return *w;
}

void Watcher::save(const std::string& id, int n) {
    const WatchMark* m = watch(id).mark(n);
    if (!m || m->file.empty()) throw Refused("There is no recording of that.");
    if (running() && id == store_.running()->id && night_ && night_->recording() &&
        m == &store_.running()->marks.back())
        throw Refused("It's still being recorded.");
    if (m->saved) return;
    // Sound makes its name for Recordings from where and when it was.
    const WatchRow& row = watch(id).rows[m->row];
    sound_.listen("watch_keep",
                  {{"watch", id},
                   {"file", m->file},
                   {"time", m->from},
                   {"hz", row.hz},
                   {"mode", row.mode},
                   {"was", row.name}},
                  [this, id, n](const Answer& a) {
                      if (!a.ok) return;
                      store_.saved(id, n);
                      changed_();
                  });
}

void Watcher::remove(const std::string& id, int n) {
    const Watch& w = watch(id);
    if (&w == store_.running()) throw Refused("Watch is running. Stop it first.");
    n ? store_.remove(id, n) : store_.remove(id);
    changed_();
}

json Watcher::list() {
    json out = json::array();
    for (const Watch& w : store_.all())
        out.push_back({{"id", w.id},
                       {"from", w.from},
                       {"to", w.ended ? w.ended : w.until},
                       {"state", w.state},
                       {"why", w.why},
                       {"by_mcp", w.by_mcp},
                       {"frequencies", w.rows.size()},
                       {"marks", w.marks.size()}});
    return out;
}

json Watcher::look(const std::string& id) {
    const Watch& w = watch(id);
    const bool now = &w == store_.running();
    json rows = json::array();
    for (size_t i = 0; i < w.rows.size(); ++i) {
        json marks = json::array();
        double longest = 0;
        for (const WatchMark& m : w.marks) {
            if (m.row != i) continue;
            marks.push_back(mark_json(m));
            longest = std::max(longest, m.seconds);
        }
        rows.push_back({{"hz", w.rows[i].hz},
                        {"mode", w.rows[i].mode},
                        {"name", w.rows[i].name},
                        {"times", marks.size()},
                        {"longest_s", std::round(longest)},
                        {"marks", marks}});
    }
    return {{"id", w.id},
            {"from", w.from},
            {"to", w.ended ? w.ended : w.until},
            {"state", w.state},
            {"why", w.why},
            {"by_mcp", w.by_mcp},
            {"at", now && night_ ? json(night_->at()) : json()},
            {"on_air", now && night_ && night_->on_air()},
            {"recording", now && night_ && night_->recording()},
            {"waiting", now && (!night_ || waiting_)},
            {"rows", rows}};
}
}  // namespace ox::scanner
