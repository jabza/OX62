#pragma once
// What puts the radio on the air. Only the keyer can make one that isn't empty, so no other code can
// transmit, whatever mistake it makes: it wouldn't compile.
#include <cstdint>

namespace ox::chip {
class Press {
public:
    Press() = default;  // nothing
    bool any() const { return kind_ != Kind::none; }
    bool tune() const { return kind_ == Kind::tune; }
    bool morse() const { return kind_ == Kind::morse; }
    // The bits of word 12. Morse has none, as its key is a pin.
    uint32_t bits() const {
        switch (kind_) {
            case Kind::mic:
                return 0x40000;
            case Kind::linux_sound:
                return 0x4000;
            case Kind::tune:
                return 0x2000;
            case Kind::none:
            case Kind::morse:
                break;
        }
        return 0;
    }
    bool operator==(const Press&) const = default;

private:
    friend class Keyer;
    enum class Kind { none, mic, linux_sound, tune, morse };
    explicit Press(Kind kind) : kind_(kind) {}
    Kind kind_ = Kind::none;
};
}  // namespace ox::chip
