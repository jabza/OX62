#pragma once
// A look at the sound for SSTV Next's functions: look.all is what they take.
#include <functional>

#include "digital/reader.hpp"
#include "sstv/sstv_next.hpp"
#include "sstv_sound.hpp"

namespace ox::digital {
struct SstvSound::Look {
    sstv_fbuf all{}, narrow{};
    std::function<bool()> ending;
};
}  // namespace ox::digital
