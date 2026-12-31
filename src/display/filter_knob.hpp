#pragma once
// The filter as the main screen's row and knob change it: three presets with a name, how wide it is, and how
// far it's moved. Radio decides what is possible.
#include <array>
#include <optional>
#include <string>

#include "common/bands.hpp"
#include "known.hpp"
#include "wished.hpp"

namespace ox {
class FilterKnob {
public:
    FilterKnob(Services& services, const Known& known) : services_(services), known_(known) {}
    void follow();  // before every picture
    bool moves() const { return wished_.waits(); }

    struct Preset {
        std::string name;
        int width_hz;
        bool on;
    };
    std::array<Preset, 3> presets() const;
    void use(int preset);  // 1 to 3

    int width_hz() const { return now().high - now().low; }
    void widen(const Turn& turn);

    bool can_shift() const;  // in Morse, AM and FM it has to stay centred on the signal
    int shift_hz() const;    // from where the last preset has it
    void shift(const Turn& turn);

private:
    struct Edges {
        int low = 0, high = 0;
        bool operator==(const Edges&) const = default;
        int middle() const { return (low + high) / 2; }
    };
    Group group() const;
    Edges told() const;  // as Radio says
    Edges now() const { return wished_.now(told()); }
    Edges preset(int n) const;
    void ask(Edges edges);

    Services& services_;
    const Known& known_;
    Wished<Edges> wished_;
    std::array<int, 6> last_preset_{1, 1, 1, 1, 1, 1};  // of each group of modes
};
}  // namespace ox
