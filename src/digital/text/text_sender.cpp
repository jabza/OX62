#include "text_sender.hpp"

#include <utility>

#include "digital/worker.hpp"

namespace ox::digital::text {
namespace {
constexpr size_t longest = 1000;  // characters: four minutes in the fastest mode, and the screen allows 200

class TextSender : public Sender {
public:
    TextSender(const Start& start, MakeSound make, Timing timing)
        : make_(std::move(make)), timing_(std::move(timing)), worker_(start.loop) {}

    void make(const Message& message, Ready ready, No no) override {
        if (message.text.size() > longest) return no("That's too long to send in one go.");
        worker_.work([this, text = message.text, ready = std::move(ready), no = std::move(no)] {
            const Typed typed = make_(text);
            if (typed.wave.text.empty())
                return worker_.tell([no] { no("There is nothing in it that this mode can send."); });
            worker_.tell([this, typed, ready] {
                timing_(typed.out_at);
                ready({typed.wave});
            });
        });
    }

private:
    MakeSound make_;
    Timing timing_;
    Worker worker_;
};
}  // namespace

std::unique_ptr<Sender> text_sender(const Start& start, MakeSound make, Timing timing) {
    return std::make_unique<TextSender>(start, std::move(make), std::move(timing));
}
}  // namespace ox::digital::text
