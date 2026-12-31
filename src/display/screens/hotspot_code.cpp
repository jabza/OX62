// The radio's hotspot as a square code that a phone's camera reads.
#include <src/libs/qrcode/qrcodegen.h>

#include <algorithm>

#include "../display.hpp"
#include "../words.hpp"
#include "settings.hpp"
#include "settings_lists.hpp"

namespace ox {
namespace {
struct CodeLook {
    std::string name, password, address;
    int side = 0;               // so many dots from one edge to the other
    std::vector<uint8_t> dots;  // 1 is black
    bool operator==(const CodeLook&) const = default;
};

void draw_code(Canvas& c, const CodeLook& look) {
    draw_veil(c);
    std::vector<std::pair<const char*, std::string>> lines{{"Name", look.name}, {"Password", look.password}};
    if (!look.address.empty()) lines.emplace_back("Then open in a browser", look.address);
    // Black on white in every theme, with four white dots around: that's what cameras look for.
    const int dot = 214 / (look.side + 8), whole = look.side ? dot * (look.side + 8) : 0;
    constexpr int edge = 26;  // from the card to the words and to the code
    // As in every card, it ends 27 under the last words.
    const int high = std::max(whole + 2 * edge, 57 + 59 * int(lines.size()));
    const Box card{120, 272 - high / 2, 560, high};
    const int corner = theme().card_corner;
    c.fill(card, Colour::dialog, corner);
    c.frame(card, Colour::control_border, 1, corner);
    const float x = float(card.x + edge);
    c.words(tr("Join the radio's Wi-Fi"), Role::text, Colour::text_value, x, float(card.y + 28),
            {Side::left, 280});
    float middle = float(card.y + 66);
    for (const auto& [what, words] : lines) {
        c.words(tr(what), Role::small, Colour::text_dim, x, middle, {Side::left, 270});
        c.words(words, Role::text, Colour::text_value, x, middle + 23, {Side::left, 270});
        middle += 59;
    }
    if (!look.side) return;
    const Box paper_box{card.x + card.w - edge - whole, card.y + (high - whole) / 2, whole, whole};
    c.fill(paper_box, Rgb(0xFFFFFF));
    for (int y = 0; y < look.side; ++y)
        for (int x = 0; x < look.side; ++x)
            if (look.dots[size_t(y * look.side + x)])
                c.fill({paper_box.x + dot * (x + 4), paper_box.y + dot * (y + 4), dot, dot}, Rgb(0x000000));
}

void add_dots(CodeLook& look, const std::string& text) {
    constexpr int largest = 10;  // 57 dots: more text than a name and a password can be
    uint8_t code[qrcodegen_BUFFER_LEN_FOR_VERSION(largest)], room[sizeof code];
    if (text.empty() || !qrcodegen_encodeText(text.c_str(), room, code, qrcodegen_Ecc_LOW, 1, largest,
                                              qrcodegen_Mask_AUTO, true))
        return;
    look.side = qrcodegen_getSize(code);
    for (int y = 0; y < look.side; ++y)
        for (int x = 0; x < look.side; ++x) look.dots.push_back(qrcodegen_getModule(code, x, y));
}

class HotspotCode : public Screen {
public:
    explicit HotspotCode(Display& d)
        : Screen(d, {"card", Around::panels, true}), code_(root, own_box(kind.around), draw_code) {
        change("System", "hotspot_show", json::object(), [this](const json& answer) {
            look_ = {field(answer, "name", ""),
                     field(answer, "password", ""),
                     is_built("web.on") ? field(answer, "address", "") : "",
                     0,
                     {}};
            add_dots(look_, field(answer, "square_code", ""));
            changed();
        });
    }

    void update() override { code_.show(hidden_ ? CodeLook{look_.name, "", look_.address, 0, {}} : look_); }
    void hide_secrets(bool hidden) override { hidden_ = hidden; }
    bool turn(const Turn&) override { return true; }
    Buttons buttons() override {
        Buttons out;
        out[0] = back_button(display);
        return out;
    }

private:
    CodeLook look_;
    bool hidden_ = false;
    Drawn<CodeLook> code_;
};
}  // namespace

void show_hotspot_code(Display& display, const Values&, const Setting&) {
    display.open(std::make_unique<HotspotCode>(display));
}
}  // namespace ox
