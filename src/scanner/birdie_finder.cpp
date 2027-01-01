#include "birdie_finder.hpp"

#include <cmath>
#include <ctime>
#include <utility>

#include "now.hpp"

namespace ox::scanner {
namespace {
constexpr int zoom = 1;
constexpr double picture_hz = 384'000;  // as wide as that is
constexpr Ms silence_ms = 5000;
}  // namespace

BirdieFinder::BirdieFinder(Bus& bus, Receiver& receiver, std::function<void()> changed)
    : loop_(bus.loop()), receiver_(receiver), stations_(bus, "Stations"), changed_(std::move(changed)) {}

BirdieFinder::~BirdieFinder() {
    loop_.cancel(ticking_);
}

void BirdieFinder::start(std::vector<Stretch> where) {
    receiver_.check_free();
    result_ = nullptr;
    where_ = std::move(where);
    search_.emplace(where_, picture_hz, now_ms());
    // With everything in front of the receiver as it's most sensitive, whatever the person uses now.
    receiver_.take(*this, {.why = "Birdies",
                           .silent = true,
                           .receive = {{"radio.zoom", zoom}, {"radio.att", false}, {"radio.rf_gain", 100}}});
    changed_();
}

void BirdieFinder::has_it() {
    const Ms now = last_picture_ = now_ms();
    search_.emplace(where_, picture_hz, now);
    receiver_.pictures(true);
    go_there();
    ticking_ = loop_.every(Millis(200), [this] {
        const Ms now = now_ms();
        if (now - last_picture_ >= silence_ms)
            ends(false, 0, "Stopped: the radio chip isn't answering.");
        else if (search_->tick(now))
            go_there();
    });
}

void BirdieFinder::go_there() {
    if (search_->done()) return finish();
    receiver_.tune({search_->hz(), "am"});
    changed_();
}

void BirdieFinder::picture(const Line& line) {
    last_picture_ = now_ms();
    if (search_ && search_->line(last_picture_, line)) go_there();
}

void BirdieFinder::finish() {
    const auto found = search_->found();
    if (found.size() > BirdieSearch::most)
        return ends(false, found.size(), "That's too many to be birdies. Was the antenna still plugged in?");
    json list = json::array();
    for (const Birdie& b : found) list.push_back({{"hz", b.hz}, {"dbm", std::round(b.dbm)}});
    // They take the place of the ones from before, all at once.
    stations_.change("add_birdies", {{"birdies", list}, {"instead", true}},
                     [this, n = found.size()](const Answer& a) {
                         result_ = {{"ok", a.ok}, {"found", n}, {"at", std::time(nullptr)}};
                         result_["words"] = !a.ok ? a.error
                                            : n   ? std::to_string(n) + " found. Plug the antenna back in."
                                                  : "None found. Plug the antenna back in.";
                         changed_();
                     });
    stop();
}

void BirdieFinder::stop() {
    loop_.cancel(std::exchange(ticking_, 0));
    search_.reset();
    if (running()) receiver_.give_back(false);
    changed_();
}

void BirdieFinder::ends(bool ok, size_t found, const std::string& words) {
    result_ = {{"ok", ok}, {"found", found}, {"words", words}, {"at", std::time(nullptr)}};
    stop();
}

void BirdieFinder::lost(const std::string& why) {
    ends(false, 0, why);
}

json BirdieFinder::look() const {
    if (!search_ || search_->done()) return nullptr;
    json j{{"hz", search_->hz()},
           {"band", search_->where()},
           {"found", search_->found().size()},
           {"percent", search_->percent()},
           {"left_s", nullptr}};
    if (const auto left = search_->left_s(now_ms())) j["left_s"] = *left;
    return j;
}
}  // namespace ox::scanner
