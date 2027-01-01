#include "noise_walk.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "now.hpp"

namespace ox::scanner {
namespace {
constexpr double am_hz = 6000;     // as wide as AM is heard
constexpr int pictures_each = 14;  // half a second of them
constexpr Ms settle_ms = 400;
constexpr Ms no_picture_ms = 3000;  // then any place will do
constexpr Ms silence_ms = 5000;
constexpr Ms relay_ms = 300;        // what the meter says meanwhile is about nothing
constexpr Ms not_sooner_ms = 5000;  // or the relay would rattle
constexpr double too_strong = -53;  // S9+20
constexpr double weak_again = -69;  // less than the attenuator takes away, so it can't go back and forth
}  // namespace

NoiseWalk::NoiseWalk(Bus& bus, Receiver& receiver, const Around& around, std::function<void()> changed)
    : loop_(bus.loop()), receiver_(receiver), around_(around), changed_(std::move(changed)) {}

NoiseWalk::~NoiseWalk() {
    loop_.cancel(ticking_);
}

const NoisePlace* NoiseWalk::next_up() const {
    const auto p = std::find_if(places_.begin(), places_.end(),
                                [this](const NoisePlace& x) { return x.from_hz > place_.from_hz; });
    return p == places_.end() ? nullptr : &*p;
}

void NoiseWalk::start(const std::string& band, bool by_mcp) {
    places_ = noise_places(around_.region());
    std::erase_if(places_, [](const NoisePlace& p) { return p.band.empty(); });
    if (band == "higher") {
        if (!running()) throw Refused("Start the hunt first.");
        const NoisePlace* p = next_up();
        if (!p) throw Refused("This is the highest band.");
        place_ = *p;
    } else {
        const auto p =
            std::find_if(places_.begin(), places_.end(), [&](const NoisePlace& x) { return x.band == band; });
        if (p == places_.end()) throw Refused("Choose a band from 160m to 10m.");
        if (!running()) receiver_.check_free();
        place_ = *p;
    }
    why_.clear();
    hunt_.moved();
    looking_ = true;
    if (running()) return find_a_spot();
    by_mcp_ = by_mcp;
    hunt_.clear();
    att_ = false;
    receiver_.take(*this, {.why = "Noise finder",
                           .ends_on_touch = by_mcp,
                           .receive = {{"radio.zoom", noise_zoom},
                                       {"radio.pre", false},
                                       {"radio.att", false},
                                       {"radio.rf_gain", 100}}});
    changed_();
}

void NoiseWalk::has_it() {
    last_sign_ = now_ms();
    ticking_ = loop_.every(Millis(200), [this] {
        const Ms now = now_ms();
        if (now - last_sign_ >= silence_ms) return lost("Stopped: the radio chip isn't answering.");
        if (looking_ && now - tuned_ >= no_picture_ms) {
            looking_ = false;
            hz_ = receiver_.dial().hz;
            receiver_.pictures(false);
        }
        changed_();  // the line moves on
    });
    find_a_spot();
}

void NoiseWalk::find_a_spot() {
    looking_ = true;
    mean_.clear();
    tuned_ = now_ms();
    hz_ = 0;
    receiver_.pictures(true);
    receiver_.tune({place_.hz, "am"});
    changed_();
}

void NoiseWalk::picture(const Line& line) {
    const Ms now = last_sign_ = now_ms();
    if (!looking_ || now - tuned_ < settle_ms) return;
    if (!taken_at(line, static_cast<double>(place_.hz))) return;
    mean_.add(line);
    if (mean_.lines() < pictures_each) return;
    looking_ = false;
    receiver_.pictures(false);
    hz_ = quietest(mean_.picture(), static_cast<double>(place_.from_hz), static_cast<double>(place_.to_hz),
                   am_hz);
    receiver_.tune({hz_, "am"});
    changed_();
}

void NoiseWalk::reading(double dbm) {
    const Ms now = last_sign_ = now_ms();
    if (looking_ || now - switched_ < relay_ms) return;
    hunt_.reading(now, dbm);
    attenuate(dbm);
}

// Radio puts its numbers right for it, so nothing jumps.
void NoiseWalk::attenuate(double dbm) {
    const Ms now = now_ms();
    if (now - switched_ < not_sooner_ms || (att_ ? dbm >= weak_again : dbm <= too_strong)) return;
    att_ = !att_;
    switched_ = now;
    receiver_.receive({{"radio.att", att_}});
}

// Another spot, with the big knob.
void NoiseWalk::person_tuned(const Spot& to) {
    looking_ = false;
    receiver_.pictures(false);
    hz_ = to.hz;
    for (const NoisePlace& p : places_)
        if (to.hz >= p.from_hz && to.hz <= p.to_hz) place_ = p;
    hunt_.moved();
    changed_();
}

void NoiseWalk::stop() {
    loop_.cancel(std::exchange(ticking_, 0));
    looking_ = false;
    if (running()) receiver_.give_back(false);
    changed_();
}

void NoiseWalk::lost(const std::string& why) {
    why_ = why;
    stop();
}

void NoiseWalk::mark() {
    if (!running()) throw Refused("Start the hunt first.");
    if (hunt_.marks().size() >= Hunt::most_marks) throw Refused("There are nine marks. Clear them first.");
    if (!hunt_.mark(now_ms())) throw Refused("Nothing is measured yet. Try again in a moment.");
    changed_();
}

void NoiseWalk::clear() {
    if (hunt_.marks().empty()) throw Refused("There are no marks yet.");
    hunt_.clear();
    changed_();
}

json NoiseWalk::look() const {
    constexpr std::array trends{"", "louder", "quieter", "same"};
    const Ms now = now_ms();
    json marks = json::array(), line = json::array();
    for (const Hunt::Mark& m : hunt_.marks())
        marks.push_back({{"n", m.n}, {"dbm", std::round(m.dbm)}, {"ago_s", (now - m.at) / 1000}});
    if (running())
        for (const double v : hunt_.line(now)) line.push_back(std::round(v));
    const auto dbm = running() ? hunt_.now() : std::nullopt;
    const NoisePlace* up = running() ? next_up() : nullptr;
    return {{"state", !running() ? "idle"
                      : looking_ ? "looking"
                                 : "hunting"},
            {"band", place_.band},
            {"higher", up ? json(up->band) : json()},
            {"hz", hz_},
            {"dbm", dbm ? json(std::round(*dbm)) : json()},
            {"trend", trends[static_cast<size_t>(hunt_.trend())]},
            {"loudest", hunt_.loudest_yet()},
            {"loudest_mark", hunt_.loudest_mark()},
            {"words", hunt_.words()},
            {"att", att_},
            {"marks", marks},
            {"line", line},
            {"stopped", why_}};
}
}  // namespace ox::scanner
