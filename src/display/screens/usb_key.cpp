// Learning which two keys of something in the USB socket are the paddles. Radio then listens to that device
// itself, as the timing of Morse can't go through here.
#include "../display.hpp"
#include "../moment.hpp"
#include "../words.hpp"
#include "settings.hpp"
#include "settings_lists.hpp"

namespace ox {
namespace {
constexpr uint32_t patience_ms = 10'000;

class LearnKey : public Screen {
public:
    explicit LearnKey(Display& d)
        : Screen(d, {"card", Around::panels, true}), card_(root, own_box(kind.around), draw_card) {
        display.usb_key_pressed = [this](const std::string& device, int code) { heard(device, code); };
    }
    ~LearnKey() override { display.usb_key_pressed = nullptr; }

    void update() override {
        CardLook look{.title = tr("Learn a USB key")};
        if (!display.have_usb_key()) {
            since_ = 0;
            look.lines = {tr("Plug the key in first.")};
        } else {
            if (!since_) since_ = std::max(now_ms(), 1u);
            const uint32_t passed = now_ms() - since_;
            if (passed >= patience_ms) return over(tr("Nothing came in."), MessageLook::Kind::warn);
            look.lines = {dot_ ? tr("Press the dash paddle.") : tr("Press the dot paddle.")};
            look.progress = int((patience_ms - passed) * 1000 / patience_ms);
        }
        card_.show(std::move(look));
    }
    bool moves() const override { return since_; }
    bool turn(const Turn&) override { return true; }
    Buttons buttons() override {
        return {Button(tr("Cancel"), "", [this](const Press&) { display.back(); }), {}, {}, {}, {}};
    }

private:
    void heard(const std::string& device, int code) {
        if (&display.front() != this) return;
        since_ = std::max(now_ms(), 1u);
        if (!dot_) {
            device_ = device;
            dot_ = code;
        } else if (device == device_ && code == dot_) {
            display.say(tr("That was the same paddle. Try again."), MessageLook::Kind::warn);
        } else if (device == device_) {
            display.services.set("morse.usb_key",
                                 device + " " + std::to_string(dot_) + " " + std::to_string(code));
            over(tr("Saved."), MessageLook::Kind::ok);
        }
    }

    void over(const std::string& words, MessageLook::Kind kind) {
        display.usb_key_pressed = nullptr;
        display.say(words, kind);
        display.back();
    }

    Drawn<CardLook> card_;
    std::string device_;
    int dot_ = 0;
    uint32_t since_ = 0;  // since when it waits for this paddle
};
}  // namespace

void learn_usb_key(Display& display, const Values&, const Setting&) {
    display.open(std::make_unique<LearnKey>(display));
}
}  // namespace ox
