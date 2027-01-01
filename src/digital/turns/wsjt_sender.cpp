#include "wsjt_sender.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>

#include "codec.hpp"
#include "common/log.hpp"
#include "stretch.hpp"

namespace ox::digital {
namespace {
using namespace std::chrono_literals;

// As slow as the radio it needs up to 0.1 s for FT8 and 1.7 s for WSPR, and 1 s more when it has to start
// first.
constexpr auto limit = 4s, wspr_limit = 8s;
constexpr int tries = 2;
constexpr size_t longest = 200 * rate;  // samples: WSPR's 111 seconds, and then some
constexpr size_t soft = rate / 100;
constexpr float wspr_below_hz =
    1.5f * rate / 8192;  // its mark is in the middle, and it's asked for by its lowest tone

int value_of(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    return c == '+' ? 62 : c == '/' ? 63 : -1;
}

// Whole numbers of 16 bits, the low half first, written as text in base64.
void add_samples(std::vector<float>& to, const std::string& text) {
    uint32_t bits = 0;
    int have = 0, low = -1;
    for (const char c : text) {
        const int v = value_of(c);
        if (v < 0) break;
        bits = bits << 6 | static_cast<uint32_t>(v);
        have += 6;
        if (have < 8) continue;
        have -= 8;
        const int byte = bits >> have & 0xff;
        if (low < 0) {
            low = byte;
        } else {
            to.push_back(static_cast<float>(static_cast<int16_t>(low | byte << 8)) / 32768);
            low = -1;
        }
    }
}

// In capitals, with single spaces, and without the brackets around a callsign that is sent as a short number.
std::string plain(const std::string& text) {
    std::string out;
    for (const char c : text) {
        if (c == '<' || c == '>' || (c == ' ' && (out.empty() || out.back() == ' '))) continue;
        out += c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
    }
    if (out.ends_with(' ')) out.pop_back();
    return out;
}

class WsjtSender : public Sender {
public:
    WsjtSender(const Start& start, const std::string& name, int faster)
        : loop_(start.loop), name_(name), faster_(faster), limit_(name == "WSPR" ? wspr_limit : limit) {}
    ~WsjtSender() override { loop_.cancel(late_); }

    void make(const Message& message, Ready ready, No no) override {
        loop_.cancel(late_);
        asked_ = {message.text, std::move(ready), std::move(no)};
        asked_again_ = 0;
        // Most people who open a mode only listen, so the program isn't started before it's needed.
        if (!codec_)
            codec_ = std::make_unique<Codec>(
                loop_, "wsjt-send", [this] { ask(); }, [this](const json& line) { hears(line); });
        else
            ask();
        late_ = loop_.after(limit_, [this] { late(); });
    }

private:
    struct Asked {
        std::string text;
        Ready ready;
        No no;
    };

    void ask() {
        if (!asked_) return;
        const float mark = sent_mark_hz - (name_ == "WSPR" ? wspr_below_hz : 0);
        sound_.clear();
        sent_text_.clear();
        codec_->tell({{"t", "render"},
                      {"id", ++id_},
                      {"mode", name_},
                      {"text", asked_->text},
                      {"freq", mark / static_cast<float>(faster_)},
                      {"rate", rate}});
    }

    void late() {
        late_ = 0;
        if (!asked_) return;
        if (++asked_again_ >= tries) return refuse("The sound for it couldn't be made. Try again.");
        late_ = loop_.after(limit_, [this] { late(); });
        codec_->again("it made no sound");
    }

    void hears(const json& line) {
        if (!asked_ || line.value("id", 0) != id_) return;
        const std::string what = line.value("t", "");
        if (what == "encoded") encoded(line);
        if (what == "pcm" && sound_.size() < longest) add_samples(sound_, line.value("data", ""));
        if (what == "rendered") made();
        if (what == "rejected") {
            log_warning("wsjt-codec: " + line.dump());
            cannot();
        }
    }

    void encoded(const json& line) {
        sent_text_ = line.value("msgsent", "");
        // What doesn't fit in with its kinds of messages it cuts to 13 letters.
        if (plain(sent_text_) != plain(asked_->text)) cannot();
    }

    void cannot() { refuse("\"" + asked_->text + "\" can't be sent in this mode."); }

    void refuse(const std::string& why) {
        const Asked asked = std::move(*std::exchange(asked_, std::nullopt));
        loop_.cancel(std::exchange(late_, 0));
        asked.no(why);
    }

    void made() {
        if (sound_.empty()) return;  // late() goes on
        const Asked asked = std::move(*std::exchange(asked_, std::nullopt));
        loop_.cancel(std::exchange(late_, 0));
        Wave wave{sent_text_, faster_ == 1 ? std::move(sound_) : half(sound_)};
        soften(wave.samples);
        asked.ready({std::move(wave)});
    }

    // WSPR's begins and ends at once, which would be heard as clicks far beside it.
    static void soften(std::vector<float>& s) {
        for (size_t i = 0; i < std::min(soft, s.size() / 2); ++i) {
            const auto part = static_cast<float>(0.5 - 0.5 * std::cos(M_PI * static_cast<double>(i) / soft));
            s[i] *= part;
            s[s.size() - 1 - i] *= part;
        }
    }

    Loop& loop_;
    std::string name_;
    int faster_;
    Millis limit_;
    std::optional<Asked> asked_;
    int id_ = 0, asked_again_ = 0;
    std::string sent_text_;
    std::vector<float> sound_;
    Loop::Id late_ = 0;
    std::unique_ptr<Codec> codec_;
};
}  // namespace

std::unique_ptr<Sender> wsjt_sender(const Start& start, const std::string& name, int faster) {
    if (faster != 1 && faster != 2) throw std::logic_error("only as it is, or twice as fast");
    return std::make_unique<WsjtSender>(start, name, faster);
}
}  // namespace ox::digital
