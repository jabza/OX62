#include "digital.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

#include "common/bands.hpp"
#include "common/geo.hpp"
#include "common/log.hpp"

namespace ox::digital {
namespace {
constexpr size_t looks_kept = 100;
}

Digital::Digital(Bus& bus, Clock clock)
    : service_(bus, "Digital"),
      clock_(std::move(clock)),
      settings_(bus),
      kept_(bus, [this] { settings_.when_ready([this] { service_.start(); }); }),
      radio_(bus, "Radio"),
      display_(bus, "Display"),
      borrow_(
          bus, [this] { arrived(); }, [this](const std::string& why) { lost(why); }),
      turns_(bus.loop(), clock_, [this](const Turn& t) { turn(t); }),
      asker_(service_, [this](const std::string& why) { stop(why); }),
      on_air_(
          bus, clock_, asker_, [this] { began(); },
          [this](End how, const std::string& why) { ended(how, why); }) {
    for (const auto make : {turns_part, contacts_part, text_part, pictures_part}) add(make(*this));
    offer();
    radio_.follow("state", [this](const json& s) { radio_says(s); });
    radio_.on_presence([this](bool there) {
        if (!there) radio_says(nullptr);
    });
    settings_.on("me.", [this](const std::string&, const json&) {
        if (!open_ || me() == me_) return;
        stop();
        for (const auto& p : parts_) p->closed();
        begin_reading();
        for (const auto& p : parts_) p->opened();
    });
}

Digital::~Digital() {
    end_reading();
    loop().cancel(ticking_);
}

void Digital::add(std::unique_ptr<Part> part) {
    for (Mode& m : part->modes()) {
        std::erase_if(modes_, [&](const Mode& other) { return other.name == m.name; });
        modes_.push_back(std::move(m));
    }
    parts_.push_back(std::move(part));
}

Me Digital::me() const {
    const std::string call = settings_.get("me.call", std::string());
    return {call.empty() ? "" : call + settings_.get("me.ending", std::string()),
            settings_.get("me.grid", std::string()), settings_.get("me.name", std::string())};
}

// ---- Opening and closing

const Mode& Digital::find(const std::string& name) const {
    for (const Mode& m : modes_)
        if (m.name == name) return m;
    throw Refused("There is no mode with that name.");
}

// What was open last, unless a newer version hasn't got it any more.
const Mode& Digital::last_mode() const {
    for (const std::string& name : {kept_.get("mode", std::string()), std::string("ft8")})
        for (const Mode& m : modes_)
            if (m.name == name && m.for_a_person) return m;
    for (const Mode& m : modes_)
        if (m.for_a_person) return m;
    throw Refused("There are no digital modes yet.");
}

json Digital::open(const json& args, const Caller& caller) {
    const std::string by = who(caller);
    if (open_ && by != "person" && open_->by != by && open_->by != "mcp")
        throw Refused("Something else is using the radio.");
    const Mode& mode = args.contains("mode") ? find(args.at("mode").get<std::string>()) : last_mode();
    if (by == "person" && !mode.for_a_person) throw Refused("There is no mode with that name.");
    const bool again = open_ && open_->by == by && open_->mode == &mode;
    const std::string before = again ? open_->kind->name : kept_.get("kinds", mode.name, std::string());
    const Kind* kind = mode.kind(args.value("kind", before));
    if (!kind && args.contains("kind")) throw Refused(mode.label + " has no such kind.");
    if (!kind) kind = &mode.kinds.front();

    if (!open_ || open_->by != by) openers_.clear();
    if (!again || open_->kind != kind) begin(mode, *kind, by, where(mode, *kind, by));
    openers_[caller.name] = service_.when_gone(caller, [this, name = caller.name] {
        openers_.erase(name);
        if (openers_.empty()) close();
    });
    return nullptr;
}

// Where a mode opens: on its frequency in the band we're on, else where it was last, else on 20m. A service
// has tuned the radio itself.
int64_t Digital::where(const Mode& mode, const Kind& kind, const std::string& by) const {
    const int64_t here = radio_state_.is_object() ? radio_state_.value("hz", int64_t{0}) : 0;
    const std::vector<Place> places = places_of(mode, kind);
    if (by != "person" || places.empty()) return here;
    // Another speed of the same mode stays where you are.
    if (open_ && open_->by == by && open_->mode == &mode && places == places_of(mode, *open_->kind))
        return open_->hz;
    const std::string last = kept_.get("bands", mode.name, std::string());
    return places[nearest_place(places, band_name(here), last)].hz;
}

void Digital::open_to_listen(const std::string& name, int64_t hz, const Caller& caller) {
    if (open_ && open_->by == "person") throw Refused("Digital modes has the radio.");
    const Mode& mode = find(name);
    openers_.clear();
    begin(mode, mode.kinds.front(), "system", hz);
    openers_[caller.name] = service_.when_gone(caller, [this] { close(); });
}

void Digital::begin(const Mode& mode, const Kind& kind, const std::string& by, int64_t hz) {
    leave();
    open_ = Open{&mode, &kind, by, hz, band_name(hz), 0};
    if (mode.mark_hz > 0) open_->mark_hz = clamp_mark(kept_.get("marks", mode.name, mode.mark_hz));
    if (by == "person") {
        kept_.set("mode", mode.name);
        kept_.set("kinds", mode.name, kind.name);
        kept_.set("bands", mode.name, open_->band);
    }
    has_radio() ? borrow_.take(wanted(hz)) : borrow_.give_back();
    begin_reading();
    turns_.follow(kind.turn_s);
    for (const auto& p : parts_) p->opened();
    changed();
}

void Digital::begin_reading() {
    end_reading();
    me_ = me();
    lsb_ = radio_mode(*open_->mode, open_->hz) == "lsb-d";
    const Start start{loop(), clock_, open_->kind->name, me_, open_->mark_hz, lsb_, finds()};
    if (open_->mode->reader) reader_ = open_->mode->reader(start);
    if (open_->mode->sender) sender_ = open_->mode->sender(start);
    ears_ = std::make_unique<Ears>(
        loop(), clock_,
        [this](const Sound& s) {
            if (reader_) reader_->hear(s);
        },
        [this](bool deaf) {
            deaf_ = deaf;
            changed();
        });
}

void Digital::end_reading() {
    ears_.reset();
    reader_.reset();
    sender_.reset();
    deaf_ = reading_ = false;
}

// All but giving the radio back, as something else may open now.
void Digital::leave() {
    stop();
    if (!open_) return;
    for (const auto& p : parts_) p->closed();
    end_reading();
    turns_.follow(0);
    clock_off_.forget();
    open_.reset();
}

void Digital::close() {
    if (!open_) return;
    leave();
    openers_.clear();
    borrow_.give_back();
    changed();
}

// ---- Where the radio is

bool Digital::has_radio() const {
    return open_ && (open_->by == "person" || open_->by == "system");
}

int Digital::region() const {
    const auto me = grid_position(settings_.get("me.grid", std::string()));
    return me ? itu_region(*me) : 1;
}

std::string Digital::band_name(int64_t hz) const {
    const Band* band = band_at(hz, region());
    return band ? band->name : "";
}

std::string Digital::radio_mode(const Mode& mode, int64_t hz) {
    return hz < mode.lsb_below_hz ? "lsb-d" : "usb-d";
}

Wanted Digital::wanted(int64_t hz) const {
    const Mode& m = *open_->mode;
    return {hz, radio_mode(m, hz), m.low_hz, m.high_hz, open_->by == "system"};
}

void Digital::band(int by) {
    if (!has_radio()) throw Refused("Whoever borrowed the radio tunes it.");
    const std::vector<Place> places = places_of(*open_->mode, *open_->kind);
    if (places.empty()) return;
    const auto n = static_cast<int>(places.size());
    size_t at = 0;
    for (size_t i = 0; i < places.size(); ++i)
        if (std::abs(places[i].hz - open_->hz) < std::abs(places[at].hz - open_->hz)) at = i;
    // Tuned away from it, BAND goes back to it first.
    const int step = places[at].hz == open_->hz ? std::clamp(by, -1, 1) : 0;
    const int next = (static_cast<int>(at) + step + n) % n;
    tune(places[static_cast<size_t>(next)].hz);
}

void Digital::tune(int64_t hz) {
    if (!has_radio()) throw Refused("Whoever borrowed the radio tunes it.");
    if (hz < 100'000 || hz > 108'000'000) throw Refused("The radio can't go there.");
    if (hz == open_->hz && borrow_.is_there()) return;  // what was heard here stays
    open_->hz = hz;
    open_->band = band_name(hz);
    if (open_->by == "person" && !open_->band.empty()) kept_.set("bands", open_->mode->name, open_->band);
    drop();  // first, as Radio stays on the band while it sends
    borrow_.take(wanted(hz));
    moved();
}

void Digital::arrived() {
    if (reader_) reader_->moved();  // what it heard on the way there
    if (!waves_.empty() && !on_air_.busy()) go();
    changed();
}

void Digital::lost(const std::string& why) {
    leave();
    openers_.clear();
    changed();
    tell(why, "warn");
}

// Another frequency, by our own doing or a person's.
void Digital::moved() {
    const bool by_itself = std::ranges::any_of(parts_, [](const auto& p) { return p->automatic() == true; });
    drop();
    // The other sideband has the sound upside down, which a reader and a sender are told as they begin.
    if (lsb_ != (radio_mode(*open_->mode, open_->hz) == "lsb-d")) begin_reading();
    if (reader_) reader_->moved();
    for (const auto& p : parts_) p->moved();
    if (by_itself) tell("Auto is off, because the band has changed.");
    let_go_of_asker();
    changed();
}

void Digital::radio_says(const json& state) {
    radio_state_ = state;
    asker_.radio_says(state);
    on_air_.radio_says(state);
    borrow_.radio_says(state);
    if (open_ && state.is_object()) follow_dial();
    if (asker_.anybody()) check_who_sends();
    changed();
}

void Digital::follow_dial() {
    if (has_radio() && !borrow_.is_there()) return;
    const int64_t hz = radio_state_.value("hz", int64_t{0});
    if (hz == open_->hz) return;
    open_->hz = hz;
    open_->band = band_name(hz);
    moved();
}

void Digital::mark(float hz) {
    if (!open_ || open_->mark_hz <= 0) throw Refused("There is no mark in this mode.");
    if (!std::isfinite(hz)) throw Refused("That isn't a place in the sound.");
    open_->mark_hz = clamp_mark(hz);
    if (open_->by == "person") kept_.set("marks", open_->mode->name, open_->mark_hz);
    if (reader_) reader_->mark(open_->mark_hz);
    changed();
}

float Digital::clamp_mark(float hz) const {
    const auto low = static_cast<float>(open_->mode->low_hz);
    const float high = static_cast<float>(open_->mode->high_hz) - open_->kind->width_hz;
    return std::clamp(hz, low, std::max(low, high));
}

std::optional<float> Digital::quiet_spot() const {
    for (const auto& p : parts_)
        if (const auto hz = p->quiet_spot()) return hz;
    return {};
}

void Digital::talking_to(const std::string& call) {
    if (reader_) reader_->talking_to(call);
}

void Digital::turn(const Turn& t) {
    for (const auto& p : parts_) p->turn(t);
    changed();
}

// ---- What the reader brings

Finds Digital::finds() {
    Finds f;
    f.row = [this](const Row& r) {
        clock_off_.heard(r.time, r.hz, r.late_s);
        for (const auto& p : parts_) p->read(r);
    };
    f.words = [this](const Words& w) {
        for (const auto& p : parts_) p->read(w);
    };
    f.picture = [this](const Picture& p) {
        for (const auto& part : parts_) part->read(p);
    };
    f.reading = [this](bool on) {
        reading_ = on;
        changed();
    };
    f.effort = [this](const Effort& e) { effort(e); };
    return f;
}

void Digital::effort(const Effort& e) {
    decoding_.push_back({{"mode", open_->mode->name},
                         {"turn_time", e.turn_time},
                         {"sound_s", e.sound_s},
                         {"took_s", std::round(e.took_s * 100) / 100},
                         {"messages", e.messages},
                         {"cores", e.cores}});
    if (decoding_.size() > looks_kept) decoding_.pop_front();
    service_.changed("decoding");
    char line[160];
    std::snprintf(line, sizeof line, "%s: %d messages in %.1f s of sound took %.2f s on %d cores",
                  open_->mode->label.c_str(), e.messages, e.sound_s, e.took_s, e.cores);
    log_info(line);
}
}  // namespace ox::digital
