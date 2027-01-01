#include "chat.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <utility>

#include "common/clock.hpp"
#include "common/log.hpp"
#include "common/paths.hpp"
#include "common/who.hpp"

namespace ox::morse {
namespace {
using namespace std::chrono_literals;
// Chat is on the button that sends, one press before: a double press mustn't.
constexpr auto no_press_before = 1s;
constexpr int nearest_hz = 10, furthest_hz = 250;  // to line up with them
constexpr Millis chip_answers(1000), ask_again(30);
constexpr double close_enough_hz = 5;
constexpr Millis message_pause(4000);
constexpr size_t longest = 64;
constexpr int answer = 2;  // of the five of MSG

double now_s() {
    return static_cast<double>(utc_us()) / 1e6;
}
std::string capitals(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

// So that somebody is waiting for an answer now.
bool hands_over(const std::string& text) {
    static constexpr std::array ends{"K", "KN", "BK", "AR", "SK", "<KN>", "<BK>", "<AR>", "<SK>"};
    const size_t from = text.find_last_of(' ');
    return std::find(ends.begin(), ends.end(), from == text.npos ? text : text.substr(from + 1)) !=
           ends.end();
}

// Nine of ten letters have to be right more likely than not.
bool clear_enough(const Line& l) {
    constexpr float half = -0.69f;
    const auto doubtful = std::count_if(l.likely.begin(), l.likely.end(), [](float x) { return x < half; });
    return l.sure * 10 >= l.text.size() * 9 && static_cast<size_t>(doubtful) * 10 <= l.text.size();
}
}  // namespace

Chat::Chat(Service& service, Settings& settings, Hearing& hearing, Borrow& borrow, Kept& kept, News& news,
           std::function<void(const std::string&)> lost)
    : service_(service),
      settings_(settings),
      loop_(service.loop()),
      hearing_(hearing),
      borrow_(borrow),
      news_(news),
      lost_(std::move(lost)),
      radio_(service.bus(), "Radio"),
      sound_(service.bus(), "Sound"),
      contact_(service, settings, kept, news, [this] { changed(); }),
      outgoing_(service.bus(), {[this](const std::string& letters) { hearing_.sent(letters), changed(); },
                                [this] { hearing_.sent_all(); },
                                [this](bool whole, const std::string& why) { ended(whole, why); }}),
      asker_(service, [this](const std::string& why) {
          if (going_) news_.tell(why, "warn");
          stop();
      }) {
    try {
        english_ = PlainEnglish(paths::share("morse-words.json"));
    } catch (const std::exception& e) {
        log_error(std::string("The short words of Morse can't be read: ") + e.what());
    }
    sound_.follow("messages", [this](const json& m) { ready_ = m; });
    offer();
}

Chat::~Chat() {
    for (const Loop::Id t : {waiting_, asking_, by_hand_ends_}) loop_.cancel(t);
}

void Chat::offer() {
    service_.look("chat", [this](const json&, const Caller&) { return look(); });
    service_.send("say", [this](const json& a, const Caller& c) -> json {
        pressed(a, c, [&] { return own_words(a.at("text").get<std::string>()); });
        return nullptr;
    });
    service_.send("message", [this](const json& a, const Caller& c) -> json {
        pressed(a, c, [&] { return ready_one(a.at("n").get<int>()); });
        return nullptr;
    });
    service_.send("send_stop", [this](const json&, const Caller& c) -> json {
        not_from_mcp(c);
        stop();
        return nullptr;
    });
}

// ---- Opening and closing

void Chat::open() {
    open_ = true;
    tuned_ = false;
    opened_ = Steady::now();
    lined_up_.reset();
    to_hz_ = 0;
    const Reading& now = hearing_.now();
    since_ = now.lines.empty() ? static_cast<int64_t>(now_s()) : now.lines.front().time;
    contact_.open();
    hearing_.chat(true);
    borrow_.for_chat({[this] { changed(); }, [this](const std::string& why) { lost_(why); }});
    read();
}

void Chat::close() {
    if (!std::exchange(open_, false)) return;
    stop();
    by_hand_ended();
    contact_.close();
    hearing_.chat(false);
    borrow_.give_back(tuned_);
    says_.clear();
    said_.clear();
    changed();
}

void Chat::radio_says(const json& state) {
    const int64_t from = state_.is_object() ? state_.value("hz", int64_t{0}) : 0;
    state_ = state;
    if (state.is_object() && from && open_) {
        const int64_t to = state.value("hz", int64_t{0});
        if (to != from) says_.clear(), said_.clear();
        tuned_ |= to != from && to != to_hz_;
        // A hand on the key, or somebody else sends.
        if (lining_up() && !state.value("sending", json()).is_null()) stop();
    }
    outgoing_.radio_says(state);
    asker_.radio_says(state);
    if (contact_.radio_says(state)) {
        next_.reset();  // it was for the one who is left behind
        lined_up_.reset();
        since_ = static_cast<int64_t>(now_s());
    }
    changed();
}

// ---- Sending

std::optional<std::string> Chat::why_not_send() const {
    if (!open_) return "Open Chat first.";
    if (!state_.is_object()) return "The radio isn't ready yet.";
    if (settings_.get("me.call", std::string()).empty())
        return "Add your callsign first, in Settings, System.";
    const std::string mode = state_.value("mode", "");
    if (mode != "cw" && mode != "cw-r") return "The radio isn't in Morse.";
    if (const json no = state_.value("can_send", json()); no.is_string()) return no.get<std::string>();
    return {};
}

void Chat::pressed(const json& args, const Caller& caller, const std::function<Message()>& make) {
    asker_.is(args, caller);
    try {
        if (const auto why = why_not_send()) throw Refused(*why);
        if (Steady::now() - opened_ < no_press_before)
            throw Refused("Chat has only just opened. Press again.");
        if (next_) throw Refused("Wait until the last one is out.");
        Message message = make();
        going_ ? void(next_ = std::move(message)) : go(std::move(message));
    } catch (...) {
        if (!going_) asker_.nobody();
        throw;
    }
    changed();
}

Chat::Message Chat::own_words(const std::string& typed) const {
    std::string text = capitals(typed);
    while (!text.empty() && text.back() == ' ') text.pop_back();
    text.erase(0, text.find_first_not_of(' '));
    if (text.empty()) throw Refused("There is nothing to send.");
    if (text.size() > longest) throw Refused("That is too long. 64 letters go in one message.");
    if (text.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/?.,= ") != text.npos)
        throw Refused("A message can have letters, digits and / ? . , =");
    const auto* page = contact_.page();
    return {text, page && !is_cq(text) ? page->id : 0};
}

// One of MSG's, with everybody's callsign in it. Sound fills them in as well, but only knows what it's told.
Chat::Message Chat::ready_one(int n) const {
    if (n < 1 || n > 5) throw Refused("There are five messages.");
    std::string text;
    for (const json& m : ready_)
        if (m.value("n", 0) == n) text = m.value("text", "");
    if (text.find_first_not_of(' ') == text.npos) throw Refused("This message is empty. Hold to type it.");
    const auto* page = contact_.page();
    if (page && contact_.just_turned() && text.find("{TO}") != text.npos)
        throw Refused("The callsign has just changed. Press again.");
    const auto fill = [&](const std::string& word, const std::string& with, const char* missing) {
        for (size_t at = 0; (at = text.find(word, at)) != text.npos; at += with.size()) {
            if (with.empty()) throw Refused(missing);
            text.replace(at, word.size(), capitals(with));
        }
    };
    fill("{MY}", settings_.get("me.call", std::string()) + settings_.get("me.ending", std::string()), "");
    fill("{TO}", page ? page->call : "",
         hearing_.now().live ? "Choose the station first. Press Talking to." : "Tune to somebody first.");
    fill("{NAME}", settings_.get("me.name", std::string()), "Add your name first, in Settings, System.");
    fill("{RST}", page && !page->sent.empty() ? page->sent : "599", "");
    return {text, page && !is_cq(text) ? page->id : 0, n == answer};
}

void Chat::go(Message message) {
    going_ = std::move(message);
    says_.clear();
    const auto by = to_line_up(*going_);
    by ? line_up(*by) : transmit();
}

// Only once for each station: if both sides followed each other, they'd wander off together. After that the
// big knob is the person's.
std::optional<int> Chat::to_line_up(const Message& m) {
    if (is_cq(m.text) || state_.value("locked", false) || state_.value("split", false) ||
        state_.value("rit_hz", 0) || state_.value("xit_hz", 0))
        return {};
    // Before its callsign was read it was the same station.
    if (lined_up_ && (!*lined_up_ || !m.page || *lined_up_ == m.page)) {
        if (m.page) lined_up_ = m.page;
        return {};
    }
    const auto by = hearing_.to_their_tone();
    if (!by || std::abs(*by) > furthest_hz) return {};
    lined_up_ = m.page;
    to_hz_ = state_.value("hz", int64_t{0});
    return std::abs(*by) >= nearest_hz ? by : std::nullopt;
}

void Chat::line_up(int by_hz) {
    to_hz_ = state_.value("hz", int64_t{0}) + by_hz;
    contact_.lining_up(to_hz_);
    waiting_ = loop_.after(chip_answers, [this] {
        waiting_ = 0;
        give_up("The radio didn't move. Nothing was sent.");
    });
    radio_.listen("tune", {{"hz", to_hz_}, {"mode", state_.value("mode", "cw")}},
                  [this, turn = ++turn_](const Answer& a) {
                      if (turn != turn_) return;
                      a.ok ? wait_for_the_chip() : give_up(a.error);
                  });
}

// Radio gives no strength for a frequency before the chip has sent something from there.
void Chat::wait_for_the_chip() {
    radio_.look("meter", json::object(), [this, turn = turn_](const Answer& a) {
        if (turn != turn_) return;
        const json hz = a.ok && a.value.is_object() ? a.value.value("hz", json()) : json();
        if (hz.is_number() && std::fabs(hz.get<double>() - static_cast<double>(to_hz_)) <= close_enough_hz)
            return transmit();
        asking_ = loop_.after(ask_again, [this] {
            asking_ = 0;
            wait_for_the_chip();
        });
    });
}

void Chat::transmit() {
    ++turn_;
    for (Loop::Id* t : {&waiting_, &asking_}) loop_.cancel(std::exchange(*t, 0));
    began_ = now_s();
    outgoing_.send(going_->text, asker_.user(), asker_.name());
}

void Chat::ended(bool whole, const std::string& why) {
    const auto last = std::exchange(going_, {});
    if (!last) return;
    if (whole) {
        if (is_cq(last->text)) lined_up_.reset();
        contact_.sent({last->text, began_, last->page, last->answer});
    }
    if (!why.empty()) news_.tell(why, "warn");
    auto next = std::exchange(next_, {});
    if (whole && next)
        go(std::move(*next));
    else
        asker_.nobody();
    changed();
}

void Chat::give_up(const std::string& why) {
    ++turn_;
    for (Loop::Id* t : {&waiting_, &asking_}) loop_.cancel(std::exchange(*t, 0));
    lined_up_.reset();
    going_.reset();
    next_.reset();
    asker_.nobody();
    if (!why.empty()) news_.tell(why, "warn");
    changed();
}

void Chat::stop() {
    next_.reset();
    if (!going_) return;
    lining_up() ? give_up("") : outgoing_.stop();
}

// ---- By hand

void Chat::touched() {
    if (!going_ || lining_up()) return;
    stop();
    news_.tell("You touched the key, so the message stopped.", "info");
}

void Chat::keyed(const std::string& letter) {
    if (!open_) return;
    if (by_hand_.empty()) by_hand_began_ = now_s();
    by_hand_ += letter;
    by_hand_time_ = now_s();
    says_.clear();
    loop_.cancel(by_hand_ends_);
    by_hand_ends_ = loop_.after(message_pause, [this] { by_hand_ended(); });
    changed();
}

void Chat::by_hand_ended() {
    loop_.cancel(std::exchange(by_hand_ends_, 0));
    const std::string text = std::exchange(by_hand_, {});
    if (text.empty()) return;
    if (is_cq(text)) lined_up_.reset();
    contact_.sent({text, by_hand_began_});
}

// ---- What was read

void Chat::read() {
    const auto& lines = hearing_.now().lines;
    if (!lines.empty() && static_cast<double>(lines.back().time) > by_hand_time_) by_hand_ended();
    contact_.read(hearing_.now());
    if (open_) translate();
    changed();
}

// It stays until they send again, you do, or the dial moves.
void Chat::translate() {
    const Reading& now = hearing_.now();
    if (now.lines.empty()) return;
    const Line& last = now.lines.back();
    const std::string one = std::to_string(last.number) + " " + last.text;
    if (one == said_) return;
    says_.clear();
    const bool whole = now.ended || (last.sure == last.text.size() && hands_over(last.text));
    if (!whole || !clear_enough(last)) return;
    said_ = one;
    std::vector<std::string> names{capitals(settings_.get("me.name", std::string()))};
    if (const auto* page = contact_.page()) names.push_back(capitals(page->name));
    says_ = english_.of(last.text, names);
}

void Chat::changed() {
    json now = look();
    if (now == told_) return;
    service_.changed("chat", now);
    told_ = std::move(now);
}

json Chat::look() const {
    const Reading& now = hearing_.now();
    const bool live = open_ && now.live;
    const auto off = hearing_.off_hz();
    json heard = json::array();
    if (open_)
        for (const auto& h : hearing_.calls_since(since_))
            heard.push_back({{"call", h.call}, {"time", h.time}, {"times", h.times}});
    const auto no_save = contact_.why_not_save();
    const auto no_send = why_not_send();
    json c{{"open", open_},
           {"doing", going_ || !by_hand_.empty() ? "sending" : "listening"},
           {"their_wpm", live && now.wpm ? json(now.wpm) : json()},
           {"snr_db", live ? json(std::lround(snr_db(now))) : json()},
           {"quality", open_ ? quality_of(now) : "none"},
           {"off_hz", open_ && off ? json(*off) : json()},
           {"from", open_ ? from_of(now) : json()},
           {"says", says_.empty() ? json() : json(says_)},
           {"can_save", no_save ? json(*no_save) : json()},
           {"heard_calls", std::move(heard)},
           {"sending", nullptr},
           {"can_send", no_send ? json(*no_send) : json()},
           {"notice", nullptr}};
    if (going_)
        c["sending"] = {{"text", going_->text},
                        {"done", outgoing_.done()},
                        {"name", asker_.name().empty() ? json() : json(asker_.name())}};
    if (open_ && !hearing_.can_read())
        c["notice"] = "Morse can't be read just now.";
    else if (open_ && hearing_.deaf())
        c["notice"] = "No sound from the radio.";
    return c;
}
}  // namespace ox::morse
