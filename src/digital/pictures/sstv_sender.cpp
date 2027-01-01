#include "sstv_sender.hpp"

#include <algorithm>
#include <cstdlib>
#include <exception>
#include <memory>
#include <sstream>
#include <utility>

#include "draw.hpp"
#include "sstv/sstv_next.hpp"
#include "store.hpp"

namespace ox::digital {
namespace {
struct Wish {
    const sstv_mode* mode = nullptr;
    std::string top, bottom;
};

Wish wish_of(const Message& message) {
    std::istringstream lines(message.text);
    std::string kind;
    Wish out;
    std::getline(lines, kind);
    std::getline(lines, out.top);
    std::getline(lines, out.bottom);
    if (std::find(sent_kinds.begin(), sent_kinds.end(), kind) == sent_kinds.end()) return out;
    for (int i = 0; i < sstv_mode_count(); ++i)
        if (kind == sstv_mode_at(i)->name) out.mode = sstv_mode_at(i);
    return out;
}

// Without a click at either end.
void soften(std::vector<float>& s) {
    const size_t n = std::min(s.size() / 2, static_cast<size_t>(rate / 200));
    for (size_t i = 0; i < n; ++i) {
        const float part = static_cast<float>(i) / static_cast<float>(n);
        s[i] *= part;
        s[s.size() - 1 - i] *= part;
    }
}

std::vector<float> sound_of(const sstv_mode& mode, Raster picture) {
    const image in{picture.w, picture.h, picture.dots.data()};
    long n = 0;
    const std::unique_ptr<float, decltype(&std::free)> sound(sstv_encode(&mode, &in, rate, 0, &n), std::free);
    std::vector<float> out(sound.get(), sound.get() + n);
    soften(out);
    return out;
}
}  // namespace

std::optional<Raster> picture_to_send(const Message& message) {
    const Wish wish = wish_of(message);
    if (!wish.mode) return {};
    const int w = wish.mode->width, h = wish.mode->height;
    Raster out;
    if (message.picture.empty()) {
        out = test_card(w, h);
    } else {
        std::string file;
        try {
            file = read_whole(message.picture);
        } catch (const std::exception&) {
            return {};
        }
        const auto picture = picture_in(file, 2 * w);
        if (!picture) return {};
        out = filling(*picture, w, h);
    }
    draw_words(out, wish.top, Corner::top_left);
    draw_words(out, wish.bottom, Corner::bottom_right);
    return out;
}

void SstvSender::make(const Message& message, Ready ready, No no) {
    worker_.work([this, message, ready = std::move(ready), no = std::move(no), turn = ++asked_] {
        std::vector<Wave> waves;
        if (auto picture = picture_to_send(message)) {
            const Wish wish = wish_of(message);
            waves.push_back({wish.top + (wish.top.empty() || wish.bottom.empty() ? "" : " ") + wish.bottom,
                             sound_of(*wish.mode, std::move(*picture))});
        }
        worker_.tell([this, ready, no, turn, waves = std::move(waves)]() mutable {
            if (turn != asked_) return;
            waves.empty() ? no("That picture can't be read.") : ready(std::move(waves));
        });
    });
}
}  // namespace ox::digital
