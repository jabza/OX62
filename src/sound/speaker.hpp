#pragma once
// What the person hears from Linux, and what the radio chip's one wire is used for.
//
// The wire from Linux to the chip leads to the speaker or to the air. So nothing is connected to it but
// ox62.send, until Radio has switched it to the speaker and lent it to us. When Radio wants to send, it takes
// it back, and sends once we have let go. If Sound stops, PipeWire lets go by itself.
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "common/bus.hpp"
#include "common/sound.hpp"
#include "wires.hpp"

namespace ox {
// Everything that decides where sound goes.
struct Situation {
    bool sending = false;      // Radio is sending for someone
    bool talking = false;      // ... for the person at the radio, with the headset's microphone
    bool linux_plays = false;  // something plays to ox62.speaker
    bool recording_mic = false;
    std::string headset, headset_mic;  // their places, or empty
    bool mute_speaker = true;          // while there is a headset
};
// What Radio's speaker has to play: "receiver", "linux", "mic" or "nothing".
std::string speaker_plays(const Situation& s);
// What has to be connected, when Radio has lent us `lent`.
std::set<Wire> wires_for(const Situation& s, const std::string& lent);

class Speaker {
public:
    // changed is called when headset() or headset_mic() may have changed.
    Speaker(Bus& bus, std::function<void()> changed);

    // From Radio's state.
    void radio_says(const json& state);
    void use_headset(bool mute_speaker, bool mic, double volume);

    // Plays to the person, and calls done at the end. The one before is stopped. Refused while sending.
    void play(int rate, Player::Fill fill, std::function<void()> done);
    void stop();  // done isn't called
    bool playing() const { return sound_.has_value(); }

    // Has Radio send the hand microphone to ox62.radio, and calls ready with whether it does.
    void use_mic(std::function<void(bool)> ready);
    void leave_mic();

    bool headset() const { return !now_.headset.empty(); }
    bool headset_mic() const { return !now_.headset_mic.empty(); }
    // Whether a program listens to the receiver, which hears nothing while the speaker plays something else.
    bool receiver_in_use() const { return wires_.listened_to("ox62.radio"); }

private:
    struct Sound {
        int rate;
        Player::Fill fill;
        std::function<void()> done;
        std::unique_ptr<Player> player;  // once the way is open
    };
    void look_around();
    void settle();
    void ask(const std::string& plays);
    void answered(const std::string& plays, const Answer& a);
    void taken_back();
    void begin_when_open();
    void end_sound();
    void set_volume();
    void mic_comes_in();

    Loop& loop_;
    Client radio_;
    std::function<void()> changed_;
    Wires wires_;
    Situation now_;
    std::string lent_ = "receiver";  // what Radio's speaker plays, as far as we asked for it
    std::string asked_;              // what we are waiting for an answer about, or empty
    std::string refused_;            // what Radio said no to a moment ago
    std::string complaint_;          // the last reason it gave, to log it once
    int mic_step_ = 0;               // of mic_steps, while its sound goes on the air
    Loop::Id mic_timer_ = 0;
    bool blocked_ = false;  // Radio took it back to send, and hasn't finished
    bool letting_go_ = false;
    bool want_mic_ = false;
    double volume_ = 0.5;
    std::optional<Sound> sound_;
    std::unique_ptr<Listener> hands_free_;
    std::function<void(bool)> mic_ready_;
    Loop::Id quiet_ = 0, too_late_ = 0;
};
}  // namespace ox
