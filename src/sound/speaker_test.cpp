// Where sound goes, in every situation there is.
#include "speaker.hpp"
#include "check.hpp"

using namespace ox;

int main() {
    const Wire to_card{"ox62.speaker", "ox62.card"};
    int with_card = 0;
    for (int bits = 0; bits < 1 << 7; ++bits)
        for (const std::string lent : {"receiver", "linux", "mic", "nothing"}) {
            Situation s;
            s.sending = bits & 1;
            s.talking = bits & 2 && s.sending;
            s.linux_plays = bits & 4;
            s.recording_mic = bits & 8;
            s.headset = bits & 16 ? "bluez_output.x" : "";
            s.headset_mic = bits & 32 ? "bluez_input.x" : "";
            s.mute_speaker = bits & 64;
            const auto wires = wires_for(s, lent);
            // The wire to the chip leads to the air while sending, so nothing for the person may be on it
            // then. It leads to the receiver's input too when Radio hasn't lent it.
            if (s.sending || lent != "linux") CHECK(!wires.contains(to_card));
            with_card += wires.contains(to_card);
            for (const Wire& w : wires) {
                // On the air only goes a headset's microphone, and only while the person at the radio talks.
                if (w.to == "ox62.send") CHECK(w.from == s.headset_mic && s.talking);
                CHECK(w.to == "ox62.send" || w.to == s.headset || w == to_card);
            }
        }
    CHECK(with_card > 0);

    Situation s;
    CHECK_EQ(speaker_plays(s), "receiver");
    s.linux_plays = true;
    CHECK_EQ(speaker_plays(s), "linux");
    CHECK(wires_for(s, "linux").contains(to_card));
    s.headset = "h";
    CHECK_EQ(speaker_plays(s), "nothing");
    CHECK((wires_for(s, "linux") == std::set<Wire>{{"ox62.speaker", "h"}}));
    s.linux_plays = false;
    CHECK((wires_for(s, "nothing") == std::set<Wire>{{"ox62.speaker", "h"}, {"ox62.radio", "h"}}));
    s.mute_speaker = false;
    CHECK_EQ(speaker_plays(s), "receiver");
    s.recording_mic = true;
    CHECK_EQ(speaker_plays(s), "mic");
    return checks_failed();
}
