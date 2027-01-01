#pragma once
// The Radio service: the only one that talks to the radio chip. docs/services.md says what it answers.
//
// Nothing here changes one chip setting on its own. There is what the person set, what a borrower laid over
// it and what is being sent, and apply() works out all the chip's words from those three, every time.
#include <chrono>
#include <memory>
#include <optional>
#include <set>
#include <string>

#include "battery.hpp"
#include "chip/link.hpp"
#include "common/bus.hpp"
#include "common/ring.hpp"
#include "common/settings.hpp"
#include "guard.hpp"
#include "meter.hpp"
#include "options.hpp"
#include "rules.hpp"
#include "sending.hpp"
#include "tuning.hpp"
#include "wr12.hpp"

namespace ox {
class Radio {
public:
    using Clock = std::chrono::steady_clock;

    // Where the chip's settings and its packets are: chip/link.hpp.
    Radio(Bus& bus, const std::string& chip_path, const std::string& stream_path);
    ~Radio();

    // ---- For Sending

    // The sentence that says why nothing can be sent this far from the dial, or nothing.
    std::optional<std::string> why_not_send(int shift_hz) const;
    bool hears_the_chip() const;
    bool web_may_send() const { return options_.get<std::string>("web.transmit", "off") != "off"; }
    bool in_control(const std::string& name) const { return !control_.empty() && control_ == name; }
    bool in_morse() const { return group_of(transmit().mode) == Group::morse; }
    bool in_digital() const { return group_of(transmit().mode) == Group::digital; }
    bool on_transverter() const { return tuning_.transverter(transmit().hz).has_value(); }
    const radio::Options& options() const { return options_; }
    // The one wire for Linux's sound leads to the speaker or to the air. This asks Sound to let go of it.
    void give_up_speaker();
    bool speaker_wire_in_use() const { return wire_in_use_; }
    void atu_found(uint32_t network);
    bool too_hot() const { return heat_.hot(); }
    // For a transmission that ends in no other way. On battery the power can go with it.
    void start_the_chip_again();

    // Works out what the chip has to do now and tells it, and tells everyone what changed.
    void apply();

private:
    struct Borrow {
        Caller caller;
        std::string why;
        bool ends_on_touch = false, receive_only = false, quiet = false;
        Bus::Watch caller_gone;
    };
    // Where Linux transmits. In split that can be another place than the dial.
    struct Transmit {
        int64_t hz;
        Mode mode;
        int xit_hz;      // how far the chip moves for that by itself
        bool move_dial;  // too far for that, so the dial goes there and back
    };
    // What the picture in the packets shows. The chip doesn't say, and is some packets behind.
    struct View {
        double dial_hz = 0;
        int zoom = 4;
        double add_db = 0;
        bool operator==(const View&) const = default;
    };

    void offer_look();
    void offer_tuning();
    void offer_borrowing();
    void offer_the_rest();

    // Who moves the dial: a person or whoever borrowed the radio.
    radio::Tuning::Who mover(const Caller& caller);
    void move(const Caller& caller, const std::function<void(radio::Tuning::Who)>& fn);
    void person_acts();
    void touched(bool button);
    void take_control(const json& args, const Caller& caller);
    void hold_control(const json& args, const Caller& caller);
    void control_lasts(Millis time);
    void end_control();
    void borrow(const json& args, const Caller& caller);
    void end_borrow(bool stay, bool by_itself);
    void receive(const json& args, const Caller& caller);
    void speaker(const std::string& plays, const Caller& caller);
    void firmware_mode(bool on, const Caller& caller);
    void take_the_chip_back();

    Transmit transmit() const { return transmit(sending_.shift_hz()); }
    Transmit transmit(int shift_hz) const;
    radio::Situation situation(int64_t hz, Mode mode) const;
    radio::Situation on_the_dial() const;  // where the chip transmits when somebody keys it now
    bool receive_only() const { return practice_lock_ || (borrow_ && borrow_->receive_only); }
    // For somebody who keys with an app like Practice open, and has to go on being one when that crashes.
    bool key_is_a_tone() const {
        return practice_lock_ || (borrow_ && borrow_->receive_only && !borrow_->ends_on_touch);
    }
    void mark_practice();
    double watts(const radio::Situation& s) const;
    chip::BandSwitches factory_bands() const;
    chip::BandTable wanted_table() const;
    bool on_air() const { return sending_.active() || (last_ && last_->sending && !tone_only_); }
    void follow_the_air();
    chip::Settings chip_settings() const;
    void receiving_settings(chip::Settings& c) const;
    void sending_settings(chip::Settings& c, const radio::Situation& s) const;
    void sound_settings(chip::Settings& c) const;
    void morse_settings(chip::Settings& c, const radio::Situation& s) const;
    bool relays_may_move() const;
    bool keep_relays(chip::Settings& c);

    Loop& loop() { return service_.loop(); }
    bool wire_to_speaker() const { return speaker_ == "linux" || speaker_ == "mic"; }

    json state() const;
    json power_state() const;
    json chip_state() const;
    json all_bands() const;
    const char* warning() const;
    void tell(const char* what, const json& now, json& before);

    static std::string calibration_file();
    void chip_changed(const chip::Link::Status& status);
    void judge_reset();
    void tell_about_the_chip();
    void packet(const chip::Packet& p);
    void keyed_by_the_chip(bool sending);
    void follow_antenna(const chip::Packet& p, Clock::time_point now);
    void follow_warnings(const chip::Packet& p, Clock::time_point now);
    void write_down(const chip::Packet& p, Clock::time_point now);
    void write_line();
    void follow_keys(const chip::Packet& p);
    void follow_power_button(const chip::Packet& p, Clock::time_point now);
    void follow_battery(const chip::Packet& p, Clock::time_point now);
    void follow_picture(const chip::Packet& p, Clock::time_point now);
    void switch_off();
    void ask_to_switch_off();

    // ---- The WR12, in radio_wr12.cpp

    // The sentence that says why nothing may be sent because of it, or null.
    const char* why_not_wr12() const;
    // The chip has said that it can't send, whoever presses what, and everything we told it since agrees.
    bool chip_is_shut() const { return surely_shut_ && looks_shut(); }
    bool looks_shut() const;
    bool table_is_shut() const;
    void look_if_shut();
    // The chip listens to what the WR12 hands over, or did and stays there until that one has let go.
    bool on_wr12_if() const;
    // What comes out of the chip isn't what the dial says.
    bool waits_for_wr12() const;
    void follow_wr12();
    void wr12_is_missing();
    void wr12_news(const std::string& text, bool good = false);
    void answer_wr12(bool is_one);
    json wr12_state() const;

    void begin();
    void take_place(const json& place);
    void save_place();

    Service service_;
    Settings settings_;
    Client settings_service_, system_;
    radio::Options options_;
    radio::Tuning tuning_{options_};

    // In this order, because the last goes first: Sending lets go of everything while the link still works.
    chip::Pins pins_;
    chip::Link link_;
    Sending sending_;
    radio::Wr12 wr12_;  // the first to go: it needs the chip shut until it is back in its bypass
    chip::Link::Status chip_;
    std::optional<chip::Packet> last_;
    Clock::time_point last_packet_{};
    bool updating_ = false;      // the chip's firmware
    bool no_firmware_ = false;   // System says that it isn't all on the chip, so there's nothing to talk to
    bool updater_died_ = false;  // and then nobody knows, until the chip answers or System is back
    Bus::Watch updater_gone_;
    bool usb_there_ = false;

    bool began_ = false, apply_waiting_ = false;
    bool settings_known_ = false, place_known_ = false;
    radio::Place to_save_;
    Loop::Id save_timer_ = 0;

    bool locked_ = false, muted_ = false;
    std::string control_;     // the web page in control, or empty for the radio
    std::string control_by_;  // D-Bus's name for the web server that took it
    Bus::Watch control_gone_;
    Loop::Id control_timer_ = 0;
    std::optional<Borrow> borrow_;
    // Those who had the radio and lost it. Without this, what they still do would move the person's dial.
    std::set<std::string> lost_;
    // Practice crashed. Until somebody touches the radio the key stays a tone, or its next press would go on
    // the air.
    bool practice_lock_ = false, practice_marked_ = false;

    std::optional<uint64_t> shut_since_;  // the first of our words to the chip since when it can't send
    bool surely_shut_ = false, asked_if_shut_ = false;
    Loop::Id wr12_missing_ = 0;
    bool wr12_goes_ = false;    // a person switched it off, and it has yet to say that it let go
    bool wr12_is_new_ = false;  // so the person hears that it works
    bool wr12_was_silent_ = false;
    int64_t wr12_said_no_to_ = 0;  // it doesn't go there
    int wr12_news_count_ = 0;
    json wr12_news_;  // what a person at the radio should hear about it

    std::string speaker_ = "receiver";
    bool mic_asked_ = false;   // the chip was told to send the hand microphone to Linux
    uint64_t mic_number_ = 0;  // with this number of its words
    bool wire_in_use_ = false;
    Bus::Watch sound_gone_;

    radio::AntennaGuard guard_;
    radio::HeatGuard heat_;
    double set_watts_ = 0;
    std::optional<Clock::time_point> in_charge_since_;  // when the chip first had our settings
    bool keyed_by_itself_ = false;
    std::optional<double> chip_keyed_since_;  // the hand microphone, VOX or the key
    // At the last apply(): our transmission, or 0 for what the chip keys by itself, and where that would be.
    std::optional<std::pair<uint64_t, int64_t>> on_air_at_;
    // It would go on somewhere else, without an antenna, or where it was only a tone, so it has no power
    // until the next one.
    bool cut_off_ = false, no_antenna_ = false;
    bool held_back_ = false;  // at the last apply(): what the chip keys by itself had no power
    bool tone_only_ = false;
    uint64_t tone_only_number_ = 0;
    // What moves a relay in the chip. It waits while something is on the air.
    struct Relays {
        bool pre = false, att = false, atu = false;
        uint32_t atu_network = 0;
        bool operator==(const Relays&) const = default;
    };
    Relays relays_;
    bool relays_wait_ = false;
    Clock::time_point last_sent_{};
    std::optional<Clock::time_point> key_down_since_;
    const char* told_warning_ = nullptr;
    // The transmission that goes on, for its line in the log.
    struct OnTheAir {
        uint64_t id;
        std::string who;
        int64_t hz = 0;
        Mode mode = Mode::usb;
        double watts = 0, swr = 0;
        Clock::time_point since, last;
        std::time_t began = 0;
    };
    std::optional<OnTheAir> log_;

    radio::Battery battery_;
    std::optional<Clock::time_point> empty_since_, off_at_;
    std::optional<Clock::time_point> button_since_;
    bool button_was_up_ = false;    // since we began. Before that it's the press that switched the radio on
    bool button_is_short_ = false;  // so far
    int button_presses_ = 0;        // the short ones
    bool switching_off_ = false;
    Loop::Id still_on_ = 0;
    uint32_t mic_key_ = 0;

    std::unique_ptr<RingWriter> ring_;
    json last_meter_;
    uint64_t meter_number_ = 0;
    int packets_sending_ = 0;
    radio::Meter meter_;
    View view_, next_view_;
    uint64_t next_view_number_ = 0;
    int packets_since_ = 0;  // since the chip has next_view_

    json told_state_, told_power_, told_chip_, told_wr12_, told_bands_;
    std::pair<int, std::vector<Range>> bands_for_;  // the region, and where the dial goes
    std::vector<Bus::Watch> watches_;
};
}  // namespace ox
