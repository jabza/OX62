#include "display.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

#include "common/paths.hpp"
#include "moment.hpp"
#include "screens/message.hpp"
#include "screens/screens.hpp"
#include "signals_look.hpp"
#include "words.hpp"

namespace ox {
constexpr Millis a_tick(10);

static lv_obj_t* whole_screen(lv_obj_t* parent) {
    auto* object = lv_obj_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_set_scrollable(object, false);
    lv_obj_set_size(object, 800, 480);
    return object;
}

static bool is_front(Key key) {
    return key >= Key::gen && key <= Key::dfl;
}

static bool is_button(Key key) {
    return key >= Key::f1 && key <= Key::f5;
}
static size_t button_of(Key key) {
    return size_t(key) - size_t(Key::f1);
}

static std::unique_ptr<Window> open_window(Display::Shows where, Loop& loop, Hands& hands) {
    if (where == Display::Shows::files) return open_file();
#ifdef OX62_WITH_SDL
    if (where == Display::Shows::computer) return open_computer(hands, [&loop] { loop.stop(); });
#else
    (void)loop, (void)hands;
#endif
    return open_panel();
}

Display::Display(Loop& loop, Bus& bus, Shows where)
    : services(bus),
      known(
          services, [this] { changed(); }, [this] { metered_ = true; }),
      loop_(loop),
      hands_{[this](Key key, bool down) {
                 send_turns();  // a press is for what you've just turned to, also when both waited
                 down ? holding_.down(key) : holding_.up(key);
             },
             [this](Knob knob, int clicks) { turned_[size_t(knob)].clicks += clicks; },
             [this](char32_t letter) { send_turns(), type(letter); }, [this] { holding_.let_go(); },
             [this](const std::string& device, int code) {
                 const auto learn = usb_key_pressed;  // it may be over with this one
                 if (learn) learn(device, code), changed();
                 return learn || is_morse_key(device, code);
             }},
      window_(open_window(where, loop, hands_)),
      holding_({[this](Key key) {
                    know_buttons();
                    if (is_button(key)) {
                        const Button& button = buttons_[button_of(key)];
                        return !card() && button.hold && !button.stops;  // Stop doesn't wait
                    }
                    return has_hold(key) || hand_mic_.has_hold(key) || (!card() && top().has_hold(key));
                },
                [](Key key) {
                    return key == Key::band_down || key == Key::band_up || key == Key::mic_up ||
                           key == Key::mic_down || (key >= Key::erase && key <= Key::right);
                },
                [this](const Press& press) { this->press(press); }}),
      talk_(services, known),
      hand_mic_(*this),
      spectrum_(paths::run("spectrum")),
      pictures_(loop),
      below_((lv_obj_set_style_bg_opa(lv_screen_active(), LV_OPA_TRANSP, 0), set_theme(theme()),
              whole_screen(lv_screen_active()))),
      above_(whole_screen(lv_screen_active())),
      around_(above_),
      volume_line_(above_, {6, 390, 10, 30}, draw_knob),
      card_(above_, {0, 0, 1, 1}, draw_card),
      message_(above_, {400, 300, 1, 1}, draw_message),
      curtain_(above_, {0, 0, 800, 480}, draw_curtain) {
    services.refused = [this](const std::string& sentence) { say(sentence, MessageLook::Kind::warn); };
    services.settings_changed = [this] { changed(); };
    services.settings.on("system.keyboard", [this](const std::string&, const json& layout) {
        if (input_ && layout.is_string()) input_->set_layout(layout);
    });
    if (where == Shows::radio) input_ = std::make_unique<RadioInput>(loop_, hands_);
    levels_.push_back(make_main_screen(*this));
    // The first picture waits a moment for the theme, so that the screen doesn't change colour at every
    // start.
    const auto begin = [this] {
        if (std::exchange(begun_, true)) return;
        wishes_ = left_alone_wishes();
        loop_.every(a_tick, [this] { tick(); });
    };
    services.settings.when_ready([this, begin] {
        if (!services.setting("system.setup_done", true)) open(make_first_set_up(*this));
        begin();
    });
    loop_.after(Millis(500), begin);
}

Display::~Display() {
    talk_.stop();
    levels_.clear();
}

// What was learnt is kept as "1a86:e026 26 27". Radio listens to those two itself.
bool Display::is_morse_key(const std::string& device, int code) const {
    std::istringstream learnt(services.setting("morse.usb_key", ""));
    std::string of;
    int dot = 0, dash = 0;
    return learnt >> of >> dot >> dash && of == device && (code == dot || code == dash);
}

bool Display::have_usb_key() const {
    return pretend_usb_key || (input_ && input_->usb_device());
}

bool Display::have_keyboard() const {
    return pretend_keyboard ? *pretend_keyboard : input_ && input_->keyboard();
}

// ---- which screens are open

lv_obj_t* Display::new_level() {
    return whole_screen(below_);
}

void Display::leave(size_t how_many) {
    while (levels_.size() > how_many) {
        gone_.push_back(std::move(levels_.back()));
        levels_.pop_back();
        gone_.back()->close();
    }
    down_.reset();
    held_.reset();
    cards_[size_t(Card::Rank::question)].reset();  // the screen that asked it isn't in front any more
    unsay();
    changed();
    repaint();
    if (front_changed) front_changed();
}

void Display::open(std::unique_ptr<Screen> screen) {
    top().covered();
    levels_.push_back(std::move(screen));
    leave(levels_.size());
    top().opened();
}

void Display::back() {
    if (levels_.size() > 1) leave(levels_.size() - 1);
}

void Display::main_screen(Key row) {
    leave(1);
    top().press(Press::from_page(row, How::press));  // which of its rows; that can't send anything
}

bool Display::open_app(const std::string& name, const std::string& at) {
    const std::string service = service_of_app(name);
    if (notices_.not_working(service)) return say(keeps_stopping(service), MessageLook::Kind::warn), true;
    auto app = make_app(*this, name, at);
    if (!app) return false;
    leave(1);
    open(std::move(app));
    if (name != "apps") services.set("display.last_app", name);
    return true;
}

std::string Display::app() const {
    return levels_.size() > 1 ? levels_[1]->kind.name : "";
}

// ---- where a press goes

static std::string last_minute_words() {
    return tr("Switching off in 1 minute. Press any button to stay on.");
}

void Display::touched(bool at_once) {
    if (known.sleep.get("last_minute", false)) {
        services.change("System", "stay_on");
        if (said_ && said_->look.text == last_minute_words()) said_.reset();  // System says it too
    }
    if (!at_once && touched_ && now_ms() - touched_ < 200) return;
    touched_ = std::max(now_ms(), 1u);
    services.listen("Radio", "touched");
}

// A touch while the web page sends only stops that. And while MCP listens somewhere else, the talk button
// only brings you back: you'd be talking on a frequency you haven't seen yet. In the last minute of the sleep
// timer a touch only keeps the radio on, except for what also works in the dark.
bool Display::only_takes_over(Key key, bool stops) {
    const bool last =
        known.sleep.get("last_minute", false) && !stops && key != Key::talk && key != Key::volume;
    const bool web = !field(known.radio["sending"], "name", "").empty();
    const bool mcp = field(known.radio["borrowed"], "by", "") == "mcp";
    touched(web || mcp);
    if (web) notices_.touched_the_web();
    return web || (mcp && key == Key::talk) || last;
}

// The button that stops something, when it's this one, or when it's Esc and something is being sent.
std::optional<size_t> Display::stop_meant(const Press& press) {
    if (is_button(press.key)) {
        const size_t which = button_of(press.key);
        return buttons_[which].stops ? std::optional(which) : std::nullopt;
    }
    if (press.key == Key::escape && !card())
        for (size_t i = 0; i < buttons_.size(); ++i)
            if (buttons_[i].stops_sending()) return i;
    return std::nullopt;
}

// A message goes on while another app is open, and no button there says Stop. Esc ends it all the same.
bool Display::stops_message(const Press& press) {
    if (press.key != Key::escape || card() || stop_meant(press)) return false;
    const std::string state = field(known.sound["message"], "state", "");
    return state == "sending" || state == "waiting";
}

bool Display::works_while_locked(const Press& press) {
    if (stop_meant(press) || stops_message(press) || (press.key == Key::fst && press.how == How::hold))
        return true;
    // "Stop it?" can be answered either way.
    return card() && (is_button(press.key) || press.key == Key::escape) &&
           std::any_of(buttons_.begin(), buttons_.end(), [](const Button& one) { return one.stops; });
}

// Whoever presses Stop twice, or just as it ended by itself, doesn't want what the button does next. But
// whoever pressed APP or MSG in between does: that's another button in the same place.
bool Display::just_stopped(size_t which) const {
    return stopped_[which] && now_ms() - *stopped_[which] < 500;
}

// Locking is for the knobs and buttons of the radio, and not for the web page.
bool Display::is_locked(bool at_radio) const {
    return at_radio && known.radio.get("locked", false);
}

bool Display::locked(bool at_radio) {
    if (!is_locked(at_radio)) return false;
    say(tr("Locked. Hold FST to unlock."), MessageLook::Kind::warn);
    return true;
}

// Pictures were left out while it was dark, so all of it is drawn.
bool Display::only_wakes(bool at_radio) {
    changed();
    repaint();
    if (at_radio) touched();
    return true;
}

// It makes the screen dark, and brings it back. Radio counts how often it was pressed, and begins again from
// nothing when it restarts.
void Display::power_button() {
    if (!power_button_.known()) return power_presses_.reset();
    const int presses = power_button_.get("presses", 0);
    const auto before = std::exchange(power_presses_, presses);
    if (!before || presses <= *before) return;
    ++event_;
    const bool dark = left_alone_.darkened() || left_alone_.shows() == LeftAlone::Shows::dark;
    if (dark || known.sleep.get("last_minute", false)) left_alone_.wake();
    if (only_takes_over(Key::none) || dark) return;
    left_alone_.darken();
}

void Display::press(const Press& press) {
    ++event_;
    know_buttons();
    const auto stop = stop_meant(press);
    const bool stops_one = stops_message(press), stops = stop || stops_one;
    if (left_alone_.wakes(press, stops) && only_wakes(press.at_radio && press.how != How::up)) return;
    if (press.at_radio && rest_of_touch_.takes(press)) return;
    if (press.at_radio && press.how != How::up && only_takes_over(press.key, stops))
        return rest_of_touch_.begin(press);
    if (press.how == How::down || press.how == How::up) {
        if (press.key == Key::talk) return talk_.press(press);
        if (is_button(press.key)) {
            const bool down = press.how == How::down;
            down_ = down ? std::optional(press.key) : std::nullopt;
            too_soon_ = down && just_stopped(button_of(press.key)) ? down_ : std::nullopt;
        }
        const Card* open = card();
        held_.reset();
        if (press.how == How::down && press.key == Key::f5 && open && open->hold_ms &&
            !is_locked(press.at_radio)) {
            held_.emplace(press);
            held_since_ = now_ms();
        }
        return changed();
    }
    if (press.key == Key::screenshot || (press.key == Key::gen && press.how == How::hold))
        return take_screenshot();
    if (!works_while_locked(press) && locked(press.at_radio)) return;
    if (is_front(press.key)) {
        stopped_ = {};
        other_buttons_ = true;
    }

    // An open question first, then the screen, then what the key does on every radio.
    if (stop) return press_button(*stop, press);
    if (stops_one) {
        services.end("Sound", "message_stop");
        return say_anywhere(tr("The message has stopped."));
    }
    if (is_button(press.key)) return press_button(button_of(press.key), press);
    if (const Card* open = card()) {
        if (open->no_way_out && open->otherwise && press.key == Key::gen) {
            const Card done = *open;
            answered(done.rank);
            return done.otherwise();
        }
        if (press.key == Key::app || press.key == Key::gen || press.key == Key::escape)
            return press_button(0, press);
        if (press.key == Key::enter) return press_button(4, press);
        const bool unlocks = known.radio.get("locked", false) && press.key == Key::fst;
        if (press.key != Key::volume && !unlocks) return;
    }
    if (top().press(press)) return changed();
    if (press.key == Key::knob && press.how == How::press)
        if (const auto choice = top().choice()) return use(*choice, press);
    switch (press.key) {
        case Key::up:
            return turn({Knob::outer, -1, false, press.at_radio});
        case Key::down:
            return turn({Knob::outer, 1, false, press.at_radio});
        case Key::left:
            return turn({Knob::inner, -1, false, press.at_radio});
        case Key::right:
            return turn({Knob::inner, 1, false, press.at_radio});
        case Key::enter: {
            Press knob = press;
            knob.key = Key::knob;
            return this->press(knob);
        }
        case Key::escape:
            return back();
        case Key::fst:
            if (press.how == How::press) notices_.step_asked();
            [[fallthrough]];
        default:
            if (!hand_mic_.press(press)) radio_key(*this, press);
    }
}

void Display::press_button(size_t which, const Press& press) {
    changed();
    if (press.how == How::press && !buttons_[which].stops_sending() &&
        (just_stopped(which) || too_soon_ == press.key))
        return;
    if (buttons_[which].stops_sending()) stopped_[which] = now_ms();
    if (Card* open = card()) {
        if ((which == 0 && open->no_way_out) || (which == 4 && open->hold_ms)) return;
        if (which != 0 && (which != 4 || open->deed.empty()) && (which != 3 || open->other.empty())) return;
        const Card done = std::move(*open);  // what follows may ask the next question
        answered(done.rank);
        if (which == 0 && done.otherwise) done.otherwise();
        if (which == 3 && done.other_then) done.other_then(press);
        if (which == 4 && done.then) done.then(press);
        return;
    }
    use(Button(buttons_[which]), press);  // a copy, as it may close its own screen
}

void Display::use(const Button& button, const Press& press) {
    changed();
    const bool held = press.how == How::hold && button.hold;
    if (button.is == ButtonLook::Is::blocked && !(held && button.holds_anyway))
        return say(button.why_not, MessageLook::Kind::warn);
    const auto& does = held ? button.hold : button.press;
    if (does) does(press);
}

void Display::turn(const Turn& turn) {
    if (!turn.clicks) return;
    ++event_;
    catch_up();
    if (left_alone_.wakes(turn) && only_wakes(turn.at_radio)) return;
    if (turn.at_radio && rest_of_touch_.takes(turn)) return;
    if (turn.at_radio && only_takes_over(turn.knob == Knob::volume ? Key::volume : Key::none))
        return rest_of_touch_.begin(turn);
    if (locked(turn.at_radio)) return;
    changed();
    switch (turn.knob) {
        case Knob::big:
            top().tuning();
            return services.listen("Radio", "nudge", {{"clicks", turn.clicks}, {"fast", true}});
        case Knob::volume:
            volume.touched();
            return volume.turn(turn.clicks);
        default:
            if (!card()) top().turn(turn);
    }
}

void Display::type(char32_t letter, bool at_radio) {
    ++event_;
    catch_up();
    if (left_alone_.wakes(at_radio) && only_wakes(at_radio)) return;
    if (at_radio && only_takes_over(Key::none)) return;
    if (locked(at_radio)) return;
    if (card()) return;
    if (top().type(letter)) return changed();
    if (at_radio && at_hand_mic()) hand_mic_.not_typed();
}

// All clicks since the last time are one turn: the kernel tells them one by one.
void Display::send_turns() {
    constexpr uint32_t quick_ms = 60;  // from one click to the next
    for (size_t i = 0; i < turned_.size(); ++i) {
        auto& [clicks, last] = turned_[i];
        if (!clicks) continue;
        const uint32_t now = now_ms(), since = now - std::exchange(last, now);
        turn({Knob(i), std::exchange(clicks, 0), since < quick_ms, true});
    }
}

// ---- what lies over a screen

Card* Display::card() {
    for (size_t i = cards_.size(); i-- > 0;)
        if (cards_[i]) return &cards_[i]->card;
    return nullptr;
}

void Display::ask(Card card) {
    const auto rank = size_t(card.rank);
    if (!cards_[rank]) left_alone_.wake();
    cards_[rank] = {std::move(card), now_ms()};
    if (Card::Rank(rank) == Card::Rank::question) held_.reset();
    changed();
}

void Display::answered(Card::Rank rank) {
    if (rank == Card::Rank::question) held_.reset();
    cards_[size_t(rank)].reset();
    changed();
}

static uint32_t reading_time(const MessageLook& look) {
    using enum MessageLook::Kind;
    return look.kind == warn || look.kind == err ? 6000 : two_lines(look) ? 5000 : 3000;
}

void Display::touched_now() {
    left_alone_.wake();
    if (said_) said_->since = said_->at = now_ms();
}

void Display::say(const std::string& text, MessageLook::Kind kind, uint32_t stays_ms) {
    if (text.empty()) return;
    said_ = {{text, kind}, now_ms(), now_ms(), 0, false, event_};
    said_->stays = stays_ms ? stays_ms : reading_time(said_->look);
    if (kind == MessageLook::Kind::err) left_alone_.wake();
    changed();
}

void Display::say_anywhere(const std::string& text, MessageLook::Kind kind, uint32_t stays_ms) {
    say(text, kind, stays_ms);
    if (said_) said_->anywhere = true;
}

void Display::unsay() {
    if (said_ && !said_->anywhere && said_->event != event_) said_.reset();
}

// What stays for as long as it's true.
std::optional<MessageLook> Display::standing_message() const {
    using enum MessageLook::Kind;
    if (known.sleep.get("last_minute", false)) return MessageLook{last_minute_words(), warn};
    if (known.chip.known() && !known.chip.get("answering", true))
        return MessageLook{tr("The radio chip isn't answering."), warn};
    if (notices_.key_stuck()) return MessageLook{tr("The Morse key is held down. Check its plug."), warn};
    return std::nullopt;
}

void Display::in_time() {
    const uint32_t now = now_ms();
    if (said_) {
        const bool waits = card() != nullptr;  // behind a card, but not for long
        if (waits) said_->since = now;
        if (waits ? now - said_->at > 10'000 : now - said_->since >= said_->stays) said_.reset(), changed();
    }
    if (volume_shown_ && !volume.shown()) changed();
    if (held_) {
        changed();
        if (Card* open = card(); !open || !open->hold_ms) {
            held_.reset();
        } else if (now - held_since_ >= uint32_t(open->hold_ms)) {
            const Card done = std::move(*open);
            const Press press = held_->as(How::hold);
            answered(done.rank);
            if (done.then) done.then(press);
        }
    }
    for (auto& open : cards_) {
        if (!open || !open->card.seconds) continue;
        if (now - open->since < uint32_t(open->card.seconds) * 1000) continue;
        const Card over = std::move(open->card);
        open.reset();
        changed();
        if (over.otherwise) over.otherwise();
    }
    if (const std::time_t second = utc_now(); second != second_) {
        second_ = second;
        changed();
    }
}

static CardLook with_time(const Card& card, uint32_t passed_ms) {
    CardLook look = card.look;
    if (!card.seconds) return look;
    const int left = std::max(card.seconds - int(passed_ms / 1000), 0);
    look.progress = left * 1000 / card.seconds;
    char text[16];
    snprintf(text, sizeof text, "%d:%02d", left / 60, left % 60);
    look.how_far = text;
    return look;
}

std::string Display::words_over() const {
    const CardLook* card = nullptr;
    for (const auto& one : cards_)
        if (one) card = &one->card.look;
    if (!card) {
        const auto look = said_ ? std::optional(said_->look) : standing_message();
        return look ? look->text : "";
    }
    std::string out = card->title;
    for (const auto& line : card->lines) out += " | " + line;
    for (const auto& fact : card->facts) out += " | " + fact.name + " " + fact.value;
    return out;
}

void Display::show_over() {
    const Shown* open = nullptr;
    for (const auto& one : cards_)
        if (one) open = &*one;
    card_.hide(!open);
    card_.place(Screen::own_box(top().kind.around));
    if (open) card_.show(with_time(open->card, now_ms() - open->since));

    const bool on_main = levels_.size() == 1;
    volume_shown_ = !on_main && volume.shown();
    volume_line_.hide(!volume_shown_);
    if (volume_shown_) {
        const KnobLook look = volume.look();
        volume_line_.place(knob_box(look, 390));
        volume_line_.show(look);
    }

    const auto said = said_ ? std::optional(said_->look) : standing_message();
    message_.hide(!said || open);
    const bool going = known.power.get("switching_off_in_s", -1) == 0;
    curtain_.hide(!going);
    if (going) curtain_.show(tr("Switching off..."));
    if (!said || open) return;
    message_.place(message_box(*said, top().message_foot()));
    message_.show(*said);
}

// ---- making pictures

void Display::hear() {
    while (const auto line = spectrum_.next())
        for (const auto& level : levels_) level->hear(*line);
}

// Also before every press and turn: a screen then never acts on a row that a service has just taken away.
void Display::catch_up() {
    if (!std::exchange(changed_, false)) return;
    jobs_.look();
    notices_.look();
    wishes_ = left_alone_wishes();
    if (!covered()) update();
}

// Under the rain and in the dark nothing is brought up to date, and a press still has to do what its button
// would say now.
void Display::know_buttons() {
    catch_up();
    if (covered()) update();
}

LeftAlone::Wishes Display::left_alone_wishes() const {
    const auto minutes = [this](const char* name, int start) { return services.setting(name, start); };
    LeftAlone::Wishes out;
    if (services.setting("display.rain", true)) out.rain_min = minutes("display.rain_after_min", 5);
    if (!services.setting("display.save_on_battery_only", false) || !known.power.get("plugged_in", false)) {
        out.dim_min = minutes("display.dim_after_min", 0);
        out.dark_min = minutes("display.off_after_min", 0);
    }
    const std::string speed = services.setting("display.rain_speed", "normal");
    out.slow = speed == "very_slow" ? 3 : speed == "slow" ? 2 : 1;
    out.light = services.setting("display.brightness", 70);
    out.dim_to = services.setting("display.dim_to", 20);
    return out;
}

// Something that has to be seen. When somebody made the screen dark, what sends by itself doesn't: FT8 would
// bring the light back every half minute.
bool Display::busy() {
    const auto& power = known.power;
    const bool empty =
        power.get("steady", false) && !power.get("plugged_in", false) && power.get("percent", 100) <= 5;
    const json& sending = known.radio["sending"];
    const bool talks = sending.is_object() && field(sending, "name", "").empty() &&
                       (field(sending, "id").is_null() || field(sending, "why", "") == "talk");
    const bool sends = left_alone_.darkened() ? talks : known.sending();
    return sends || card() || empty || known.sleep.get("last_minute", false) || top().keeps_awake();
}

void Display::update() {
    their_call(*this);  // it has to hear of every tuning, also in voice and behind another screen
    const std::string wanted = services.setting("display.theme", "matrix");
    if (const Theme* next = &theme_named(wanted); next != &theme()) {
        set_theme(*next);
        repaint();
    }
    const int before = colours_changed();
    set_own_colours(own_colours(services));
    if (colours_changed() != before) repaint();

    // Only those that can be seen: the one in front, and those under it that it doesn't cover.
    size_t first = levels_.size() - 1;
    while (first > 0 && levels_[first]->kind.see_through) --first;
    bool reads = false;
    const size_t open = levels_.size();
    for (size_t i = 0; i < open; ++i) {
        lv_obj_set_hidden(levels_[i]->root, i < first);
        if (i >= first) levels_[i]->update();
        if (levels_.size() != open) return update();  // that one closed itself: now what's under it
        if (i >= first) reads |= levels_[i]->reads_morse();
    }
    read_morse(reads);
    std::array<bool, 5> stopped;
    for (size_t i = 0; i < stopped.size(); ++i) stopped[i] = buttons_[i].stops_sending();
    buttons_ = top().buttons();
    if (auto choice = top().choice()) put_in_the_middle(buttons_, std::move(*choice));
    if (const Card* open = card()) {
        buttons_ = {};
        if (!open->no_way_out) buttons_[0] = Button(open->safe.empty() ? tr("Cancel") : open->safe, "", {});
        buttons_[4] = Button(open->deed, "", {});
        buttons_[3] = Button(open->other, "", {});
        if (open->danger && !open->deed.empty()) buttons_[4].is = ButtonLook::Is::danger;
        if (open->other_danger && !open->other.empty()) buttons_[3].is = ButtonLook::Is::danger;
        if (held_ && open->hold_ms)
            buttons_[4].filled =
                int(std::min((now_ms() - held_since_) * 1000 / uint32_t(open->hold_ms), 1000u));
    }
    for (size_t i = 0; i < stopped.size(); ++i)
        if (stopped[i] && !buttons_[i].stops_sending() && !other_buttons_) stopped_[i] = now_ms();
    other_buttons_ = false;
    around_.show(services, known, have_keyboard(), buttons_, down_ ? int(button_of(*down_)) : -1,
                 top().kind.around, top().past_strength());
    show_over();
}

// Reading takes work, so it's only asked for while a screen shows it.
void Display::read_morse(bool wanted) {
    if (!known.reading.known()) {
        reads_morse_ = false;  // one that starts again reads nothing by itself
    } else if (reads_morse_ != wanted) {
        reads_morse_ = wanted;
        services.listen("Morse", "read", {{"on", wanted}});
    }
}

void Display::draw() {
    ui_.upload();
    const Place& place = window_->place();
    if (covered()) {
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        if (left_alone_.shows() == LeftAlone::Shows::rain) left_alone_.paint_rain(place);
        return;
    }
    const auto ground = to_gl(colour(Colour::bg));
    glClearColor(ground[0], ground[1], ground[2], 1);
    glClear(GL_COLOR_BUFFER_BIT);
    size_t first = levels_.size() - 1;
    while (first > 0 && levels_[first]->kind.see_through) --first;
    // What is see-through is already mixed with black by its own strength.
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    for (size_t i = first; i < levels_.size(); ++i) levels_[i]->paint(place);
    ui_.draw(place);
}

void Display::tick() {
    ++event_;
    window_->look_at_input();
    holding_.tick();
    talk_.renew();
    send_turns();
    gone_.clear();
    hear();
    if (!window_->ready()) return;
    in_time();
    notices_.tick();
    if (left_alone_.tick(wishes_, busy())) only_wakes(false);
    if (left_alone_.light() != light_) window_->lights(light_ = left_alone_.light());
    if (shoot_) save_picture();
    if (!covered() && (top().moves() || around_.moves())) changed();
    if (std::exchange(metered_, false) && !changed_ && !covered())
        around_.show_meter(services, known, top().past_strength());
    catch_up();
    painted_ = ui_.refresh() || repaint_;
    if (!painted_) return;
    repaint_ = false;
    draw();
    window_->show();
}

bool Display::resting() const {
    return !changed_ && !repaint_ && !painted_ && !metered_ && !shoot_ && services.waiting() == 0;
}

std::vector<uint8_t> Display::picture() {
    update();
    ui_.refresh();
    draw();
    repaint();  // what was drawn just now isn't shown
    return read_picture(*window_);
}

void Display::take_screenshot() {
    shoot_ = true;
}

void Display::save_picture() {
    shoot_ = false;
    // Codes and passwords are left out of the file, but never off the screen.
    auto& code = cards_[size_t(Card::Rank::code)];
    const CardLook real = code ? code->card.look : CardLook();
    if (code) {
        CardLook& look = code->card.look = {.title = real.title, .code = std::string(real.code.size(), ' ')};
        for (const auto& fact : real.facts) look.facts.push_back({fact.name, ""});
    }
    for (const auto& level : levels_) level->hide_secrets(true);
    auto shot = picture();
    for (const auto& level : levels_) level->hide_secrets(false);
    if (code) code->card.look = real;
    changed();
    pictures_.save(std::move(shot), known.radio.get("hz", int64_t(0)), [this](const std::string& why_not) {
        if (why_not.empty())
            say_anywhere(tr("Screenshot saved in Logbook."));
        else
            say_anywhere(why_not, MessageLook::Kind::warn);
        if (pictures_changed) pictures_changed();
    });
}
}  // namespace ox
