#pragma once
// The two columns of rows that a page of Settings and what's inside an entry are made of.
#include <functional>
#include <optional>
#include <vector>

#include "../buttons.hpp"
#include "../rows.hpp"
#include "setting_values.hpp"

namespace ox {
class Display;

class SettingRows {
public:
    struct Place {
        const Setting* setting;
        Box box;
    };
    SettingRows(Display& display, SettingValues& values, lv_obj_t* parent)
        : display_(display), values_(values), parent_(parent) {}

    void lay_out(std::vector<Place> places);  // what was chosen stays so if it's still there
    void choose(const std::string& name);
    void show();  // from update()

    bool turn(const Turn& turn);
    const Setting* chosen() const;
    // What a press does with the chosen row. opens is called for what has a page or a list of its own.
    // Nothing for a slider, which is only turned.
    Button choice(const std::function<void(const Setting&, const Press&)>& opens) const;
    bool moves() const { return changing_; }  // a row that's just been turned changes back by itself

    static bool opens_something(const Setting& setting);
    std::function<void()> touched;  // something here was changed

private:
    SettingLook look_of(const Setting& setting, bool chosen) const;
    void step(const Setting& setting, const Turn& turn);
    void change(const Setting& setting, const json& value, bool at_radio) const;

    Display& display_;
    SettingValues& values_;
    lv_obj_t* parent_;
    std::vector<Place> places_;
    std::vector<Drawn<SettingLook>> rows_;
    size_t chosen_ = 0;
    uint32_t turned_ = 0;  // when the inner ring last changed the chosen one
    bool changing_ = false;
};
}  // namespace ox
