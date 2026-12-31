#pragma once
// SSTV: a picture as sound, with words over it. A Message has them so: text is three lines, the kind
// ("Martin 1"), what stands at the top left and what stands at the bottom right; picture is the path of a
// file, or empty for the test card.
#include <array>
#include <optional>
#include <string>

#include "digital/modes.hpp"
#include "digital/worker.hpp"
#include "raster.hpp"

namespace ox::digital {
// What everybody reads, and short enough for one go. The others are only read.
constexpr std::array<const char*, 3> sent_kinds{"Martin 1", "Scottie 1", "Robot 36"};

// The picture as it goes out, or nothing when the file is gone or damaged, or the kind isn't one of these.
std::optional<Raster> picture_to_send(const Message& message);

class SstvSender : public Sender {
public:
    explicit SstvSender(Loop& loop) : worker_(loop) {}
    void make(const Message& message, Ready ready, No no) override;

private:
    int asked_ = 0;
    Worker worker_;
};
}  // namespace ox::digital
