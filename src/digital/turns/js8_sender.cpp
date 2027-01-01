#include "js8_sender.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <stdexcept>
#include <vector>

#include "digital/worker.hpp"
#include "js8_speeds.hpp"
#include "js8_text.hpp"
#include "js8core/decoder.hpp"
#include "js8core/protocol/costas.hpp"
#include "js8core/protocol/varicode.hpp"

namespace ox::digital {
namespace {
constexpr size_t most_frames = 20;  // five minutes at Normal
constexpr double soft_s = 0.005;

// Steady tones, joined without a jump, as in every JS8 program.
std::vector<float> sound_of(const std::array<int, js8core::kJs8NumSymbols>& tones, const Js8Speed& speed) {
    std::vector<float> sound;
    double angle = 0;
    for (const int tone : tones)
        for (int i = 0; i < speed.tone_samples; ++i) {
            sound.push_back(static_cast<float>(std::sin(angle)));
            angle = std::fmod(angle + 2 * M_PI * (sent_mark_hz + tone * speed.spacing_hz()) / rate, 2 * M_PI);
        }
    const auto soft = static_cast<size_t>(soft_s * rate);
    for (size_t i = 0; i < soft; ++i) {
        const auto part =
            static_cast<float>(0.5 - 0.5 * std::cos(M_PI * static_cast<double>(i) / soft_s / rate));
        sound[i] *= part;
        sound[sound.size() - 1 - i] *= part;
    }
    return sound;
}

std::string clean(const std::string& text) {
    std::string out;
    for (const unsigned char c : text) out += std::isspace(c) ? ' ' : static_cast<char>(std::toupper(c));
    out.erase(0, std::min(out.find_first_not_of(' '), out.size()));
    out.erase(out.find_last_not_of(' ') + 1);
    return out;
}

// A sentence for the person.
struct Cannot : std::runtime_error {
    using std::runtime_error::runtime_error;
};

std::vector<Wave> waves_of(const std::string& text, const Me& me, const Js8Speed& speed) {
    if (text.empty()) throw Cannot("There is nothing to send.");
    if (std::any_of(text.begin(), text.end(), [](char c) { return c < ' ' || c > '~'; }))
        throw Cannot("JS8 has only the letters A to Z, numbers and ordinary signs.");
    // JS8Core puts our callsign in front of what is for nobody in particular.
    const auto frames = js8core::protocol::varicode::build_message_frames(clean(me.call), clean(me.grid), "",
                                                                          text, true, false, speed.number);
    if (frames.empty()) throw Cannot("JS8 has no way to send that.");
    if (frames.size() > most_frames) throw Cannot("That is too long for JS8.");
    const auto& sync = js8core::protocol::costas(speed.number ? js8core::protocol::CostasType::Modified
                                                              : js8core::protocol::CostasType::Original);
    std::vector<Wave> waves;
    for (const auto& [frame, bits] : frames) {
        if (frame.size() != 12) throw Cannot("JS8 has no way to send that.");
        std::array<int, js8core::kJs8NumSymbols> tones{};
        js8core::legacy_encode(bits, sync, frame.c_str(), tones.data());
        waves.push_back({js8_text(frame, bits), sound_of(tones, speed)});
    }
    return waves;
}

class Js8Sender : public Sender {
public:
    explicit Js8Sender(const Start& start)
        : me_(start.me), speed_(js8_speed(start.kind)), worker_(start.loop) {}

    void make(const Message& message, Ready ready, No no) override {
        worker_.work([this, text = clean(message.text), ready, no] {
            try {
                worker_.tell([waves = waves_of(text, me_, speed_), ready] { ready(waves); });
            } catch (const Cannot& e) {
                worker_.tell([why = std::string(e.what()), no] { no(why); });
            } catch (const std::exception&) {  // JS8Core throws at some texts
                worker_.tell([no] { no("JS8 has no way to send that."); });
            }
        });
    }

private:
    Me me_;
    const Js8Speed& speed_;
    Worker worker_;
};
}  // namespace

std::unique_ptr<Sender> js8_sender(const Start& start) {
    return std::make_unique<Js8Sender>(start);
}
}  // namespace ox::digital
