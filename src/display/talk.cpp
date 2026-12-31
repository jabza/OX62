#include "talk.hpp"

#include "moment.hpp"
#include "words.hpp"

namespace ox {
constexpr int lease_ms = 1000, renew_ms = 300;

void Talk::press(const Press& press) {
    const bool holds = services_.setting("transmit.talk", "hold") == "hold";
    if (press.how == How::up && holds) stop();
    if (press.how != How::down) return;
    // A message that's going out only ends. Radio would refuse to talk over it.
    if (field(known_.sound["message"], "state", "") == "sending")
        return services_.end("Sound", "message_stop");
    if (!holds && (wanted_ || known_.sending()))
        stop();
    else
        start(press);
}

bool Talk::headset_there() const {
    return known_.sound.known() && known_.sound.get("headset_mic", false);
}

void Talk::start(const Press& press) {
    wanted_ = true;
    if (std::exchange(asking_, true)) return;  // the answer that's on its way does for this press too
    headset_ = headset_there();
    services_.send(
        press, "Radio", "start",
        {{"why", "talk"}, {"sound", headset_ ? "linux" : "mic"}, {"hold_ms", lease_ms}},
        [this](const json& answer) {
            asking_ = false;
            last_ = id_ = field(answer, "id", int64_t(0));
            renewed_ = now_ms();
            if (!wanted_) stop();  // let go before Radio had answered
        },
        [this] { asking_ = wanted_ = false; });
}

void Talk::stop() {
    wanted_ = false;
    if (id_) services_.end("Radio", "stop", {{"id", *id_}});
    id_.reset();
}

void Talk::renew() {
    if (!id_) return;
    // The radio's own microphone doesn't take over: nobody would know that the room is on the air.
    if (headset_ && !headset_there()) {
        stop();
        return services_.refused(tr("The headset is gone, so sending stopped."));
    }
    if (now_ms() - renewed_ < renew_ms) return;
    renewed_ = now_ms();
    services_.end("Radio", "hold", {{"id", *id_}}, [this, id = *id_] {
        if (id_ != id) return;  // Radio has ended it, and says why by itself
        id_.reset();
        wanted_ = false;
    });
}
}  // namespace ox
