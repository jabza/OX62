#pragma once
// What some rows of Settings open: lists, and cards of facts.
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "../cards.hpp"
#include "../list.hpp"
#include "../rows.hpp"
#include "../screen.hpp"
#include "setting_values.hpp"

namespace ox {
using Values = std::shared_ptr<SettingValues>;

// Rows under the path, with Back on button 1.
class SettingsList : public Screen {
public:
    bool turn(const Turn& turn) override;
    Buttons buttons() override;

protected:
    // With 9 rows there is room for a line or two under them.
    SettingsList(Display& display, const Setting& setting, std::vector<Column> columns, int rows = 10);
    void help(const std::string& words);  // at the right of the path
    // The same about the rows, after show(). An empty list has its own words.
    void help_with_rows(const std::string& words) { help(list_.chosen() < 0 ? "" : words); }
    // For rows that come, go and change places while you look: what was chosen stays so, by its own name.
    void show(int count, std::function<Row(int)> row, std::function<std::string(int)> name);

    List list_;

private:
    PathLook place_;
    Drawn<PathLook> path_;
    std::function<std::string(int)> name_;
    std::string chosen_;
};
constexpr Box settings_list_box{12, 112, 776, 300}, under_list_box{28, 382, 744, 46};
void draw_under_list(Canvas& canvas, const std::string& words);  // one line, or two

// A card over the page that shows what's true now, until Back.
void show_card(Display& display, std::function<CardLook()> look);

void open_choices(Display& display, const Values& values, const Setting& setting);
void open_networks(Display& display, const Values& values, const Setting& setting);
void join_hidden(Display& display, const Values& values, const Setting& setting);
void show_hotspot_code(Display& display, const Values& values, const Setting& setting);
void open_bluetooth_devices(Display& display, const Values& values, const Setting& setting);
void find_bluetooth(Display& display, const Values& values, const Setting& setting);
void open_web_devices(Display& display, const Values& values, const Setting& setting);
void open_connections(Display& display, const Values& values, const Setting& setting);
void open_mcp_history(Display& display, const Values& values, const Setting& setting);
void open_find_town(Display& display, const Values& values, const Setting& setting);
void open_backups(Display& display, const Values& values, const Setting& setting);
void open_first_set_up(Display& display, const Values& values, const Setting& setting);
void show_versions(Display& display, const Values& values, const Setting& setting);
void open_faults(Display& display, const Values& values, const Setting& setting);
void show_battery(Display& display, const Values& values, const Setting& setting);
void show_card_space(Display& display, const Values& values, const Setting& setting);
void open_licences(Display& display, const Values& values, const Setting& setting);
void learn_usb_key(Display& display, const Values& values, const Setting& setting);
}  // namespace ox
