#include "speaker.hpp"

#include "common/log.hpp"

namespace ox {
namespace {
// How long the receiver stays away after a sound, so that several in a row don't cut it in and out.
constexpr Millis quiet_time(80);
constexpr Millis too_long(3000);
// Radio can say no for a moment, like right after sending.
constexpr Millis ask_again(300);
// A headset's microphone gets louder over a tenth of a second. All at once is a crack on the air.
constexpr int mic_steps = 5;
constexpr Millis mic_step_time(20);
}  // namespace

std::string speaker_plays(const Situation& s) {
    if (s.recording_mic) return "mic";
    if (!s.headset.empty()) return s.mute_speaker ? "nothing" : "receiver";
    return s.linux_plays ? "linux" : "receiver";
}

std::set<Wire> wires_for(const Situation& s, const std::string& lent) {
    std::set<Wire> wires;
    if (!s.headset.empty()) {
        wires.insert({"ox62.speaker", s.headset});
        if (!s.linux_plays) wires.insert({"ox62.radio", s.headset});
    } else if (lent == "linux" && speaker_plays(s) == "linux" && !s.sending) {
        wires.insert({"ox62.speaker", "ox62.card"});
    }
    if (s.talking && !s.headset_mic.empty()) wires.insert({s.headset_mic, "ox62.send"});
    return wires;
}

Speaker::Speaker(Bus& bus, std::function<void()> changed)
    : loop_(bus.loop()),
      radio_(bus, "Radio"),
      changed_(std::move(changed)),
      wires_(loop_, [this] { look_around(); }) {
    radio_.on_presence([this](bool there) {
        // A Radio that starts has its speaker on the receiver, and knows nothing of what it lent before.
        lent_ = "receiver";
        blocked_ = now_.sending = now_.talking = false;
        if (!there) end_sound();
        settle();
    });
}

void Speaker::radio_says(const json& state) {
    const json sending = state.value("sending", json());
    const bool ended = now_.sending && sending.is_null(), began = !now_.sending && !sending.is_null();
    now_.sending = !sending.is_null();
    // The hand microphone's own button has no id: it doesn't go through us.
    now_.talking = now_.sending && !sending.value("id", json()).is_null() &&
                   sending.value("why", "") == "talk" && sending.value("by", "") == "radio";
    const bool ours = lent_ == "linux" || lent_ == "mic";
    if (ours && asked_.empty() && state.value("speaker", "receiver") == "receiver") taken_back();
    if (ended) blocked_ = false;
    // Before the wire is there. And without a headset it's a repair, in case we crashed in the middle of
    // these steps.
    if (began || ended) {
        mic_step_ = now_.talking && !now_.headset_mic.empty() ? 0 : mic_steps;
        mic_comes_in();
    }
    settle();
}

void Speaker::mic_comes_in() {
    loop_.cancel(std::exchange(mic_timer_, 0));
    wires_.set_volume("ox62.send", double(mic_step_) / mic_steps);
    if (mic_step_ >= mic_steps) return;
    mic_timer_ = loop_.after(mic_step_time, [this] {
        mic_timer_ = 0;
        ++mic_step_;
        mic_comes_in();
    });
}

void Speaker::use_headset(bool mute_speaker, bool mic, double volume) {
    now_.mute_speaker = mute_speaker;
    want_mic_ = mic;
    if (volume != volume_) {
        volume_ = volume;
        set_volume();
    }
    look_around();
}

void Speaker::set_volume() {
    if (!now_.headset.empty()) wires_.set_volume(now_.headset, volume_);
}

void Speaker::look_around() {
    const Situation before = now_;
    now_.headset = wires_.headset();
    now_.headset_mic = want_mic_ ? wires_.headset_mic() : "";
    if (now_.headset != before.headset && !now_.headset.empty()) {
        set_volume();
        // WirePlumber puts a new headset at a volume of its own, a moment after it appears.
        loop_.after(Millis(1000), [this] { set_volume(); });
    }
    if (now_.headset_mic != before.headset_mic) {
        // A headset only opens its microphone while a program listens to it.
        hands_free_.reset();
        if (!now_.headset_mic.empty())
            hands_free_ = std::make_unique<Listener>(now_.headset_mic, 16000, [](std::span<const float>) {});
    }
    if (sound_ || wires_.played_to("ox62.speaker")) {
        loop_.cancel(std::exchange(quiet_, 0));
        now_.linux_plays = true;
    } else if (now_.linux_plays && !quiet_) {
        quiet_ = loop_.after(quiet_time, [this] {
            quiet_ = 0;
            now_.linux_plays = false;
            settle();
        });
    }
    settle();
    if (now_.headset != before.headset || now_.headset_mic != before.headset_mic) changed_();
}

// Brings the wires and Radio's speaker to where they should be, one step at a time. Every step ends up here
// again.
void Speaker::settle() {
    wires_.set(wires_for(now_, lent_));
    begin_when_open();
    if (!asked_.empty() || letting_go_ || blocked_ || now_.sending) return;
    const std::string plays = speaker_plays(now_);
    if (plays == lent_ || plays == refused_) return;
    if (lent_ != "linux") return ask(plays);
    // First nothing may come out of the wire any more.
    letting_go_ = true;
    wires_.when_gone([this] {
        letting_go_ = false;
        const std::string plays = speaker_plays(now_);
        if (!blocked_ && plays != lent_) ask(plays);
        settle();
    });
}

void Speaker::ask(const std::string& plays) {
    asked_ = plays;
    radio_.listen("speaker", {{"plays", plays}}, [this, plays](const Answer& a) { answered(plays, a); });
}

void Speaker::answered(const std::string& plays, const Answer& a) {
    asked_.clear();
    if (a.ok) {
        lent_ = plays;
        complaint_.clear();
    } else {
        if (a.error != complaint_) log_warning("Radio didn't lend its speaker: " + a.error);
        complaint_ = a.error;
        refused_ = plays;
        loop_.after(ask_again, [this] {
            refused_.clear();
            settle();
        });
    }
    if (mic_ready_ && (!a.ok || plays == "mic")) std::exchange(mic_ready_, {})(a.ok);
    settle();
}

// Radio is about to send, and waits until we have let go.
void Speaker::taken_back() {
    lent_ = "receiver";
    blocked_ = true;
    wires_.set(wires_for(now_, lent_));
    end_sound();
    wires_.when_gone([this] { radio_.listen("speaker", {{"plays", "receiver"}}); });
    // In case it doesn't send after all.
    loop_.after(Millis(2000), [this] {
        if (!now_.sending) blocked_ = false;
        settle();
    });
}

void Speaker::play(int rate, Player::Fill fill, std::function<void()> done) {
    if (now_.sending || blocked_) throw Refused("Wait until the radio has finished sending.");
    stop();
    sound_.emplace(rate, std::move(fill), std::move(done), nullptr);
    too_late_ = loop_.after(too_long, [this] {
        too_late_ = 0;
        log_warning("The way to the speaker didn't open");
        end_sound();
    });
    look_around();
}

void Speaker::begin_when_open() {
    const std::string to = now_.headset.empty() ? "ox62.card" : now_.headset;
    if (!sound_ || sound_->player || !wires_.connected({"ox62.speaker", to})) return;
    loop_.cancel(std::exchange(too_late_, 0));
    sound_->player = std::make_unique<Player>(loop_, "ox62.speaker", sound_->rate, std::move(sound_->fill),
                                              [this] { end_sound(); });
}

void Speaker::stop() {
    loop_.cancel(std::exchange(too_late_, 0));
    if (!sound_) return;
    sound_.reset();
    look_around();
}

void Speaker::end_sound() {
    if (!sound_) return;
    const auto done = std::move(sound_->done);
    stop();
    done();
}

void Speaker::use_mic(std::function<void(bool)> ready) {
    if (now_.sending || blocked_) throw Refused("Wait until the radio has finished sending.");
    stop();
    mic_ready_ = std::move(ready);
    now_.recording_mic = true;
    settle();
}

void Speaker::leave_mic() {
    mic_ready_ = {};
    now_.recording_mic = false;
    settle();
}
}  // namespace ox
