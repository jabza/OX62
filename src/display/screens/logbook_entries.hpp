#pragma once
// Contacts and Heard: a list of thousands of entries, or a map with the same ones.
#include "../frame.hpp"
#include "../list.hpp"
#include "../map.hpp"
#include "../moving_line.hpp"
#include "logbook.hpp"

namespace ox::logbook {
// What stands beside the map: the chosen one, a thing on each line, and what the two kinds of marks are.
struct BesideLook {
    struct Line {
        std::string text;
        Colour with = Colour::text;
        bool operator==(const Line&) const = default;
    };
    std::vector<Line> lines;
    std::string filled, ring;
    bool operator==(const BesideLook&) const = default;
};
std::string place_words(
    const json& entry);  // "Germany, JO62", or the country alone when it's too long for both

class Entries : public LogbookScreen {
public:
    struct Names {
        const char *title, *rows, *map, *show,
            *zoom;  // Logbook's names for them, and ours for what is remembered
    };
    Entries(Display& d, Page page, Names names, std::vector<Column> columns);

    void update() final;
    bool turn(const Turn& turn) final;
    bool moves() const final { return second_.moves(); }

protected:
    virtual void fill(FrameLook& look) const = 0;  // the headings, and how many there are
    virtual Row row(const json& entry) const = 0;
    virtual std::string status(const json& entry) const = 0;
    struct Second {
        std::string text;
        Colour with = Colour::text_dim;
    };
    virtual Second second(const json& entry) const = 0;
    // For an empty list and an empty map: what's missing, and what to do about it.
    using Nothing = std::pair<std::string, std::string>;
    virtual Nothing nothing() const = 0;
    virtual Nothing nothing_on_the_map() const = 0;
    // How they get here. The map has no New, and nobody hears of an app that isn't there.
    std::string new_adds(const std::string& with_digital) const;
    virtual void look_over(const Look&) {}             // the map's answer, before the two below
    virtual bool filled(const json& entry) const = 0;  // or a ring
    virtual BesideLook beside(const json& entry) const = 0;
    virtual int64_t since() const { return 0; }  // for the map

    bool on_map() const { return map_shown_; }
    const json& chosen() const;  // or null
    int total() const { return total_; }
    const std::string& band() const { return place_in(page_).band; }
    const Look& rows() const { return rows_; }
    bool nearby(const json& entry) const;           // whether its place is known at all
    std::string far_away(const json& entry) const;  // "9,550 km, north-east"

    Button view_button();
    Button zoom_button();

    static constexpr int window = 60;  // so many rows are asked for at once, around the chosen one

private:
    void ask_for_rows();
    void take_rows();
    void take_places();
    void keep_place(const json& entry);
    const json& entry_at(int row) const;
    void update_list(FrameLook& look);
    void update_map(FrameLook& look);
    int zoom_km() const;
    bool in_miles() const { return display.services.setting("system.units", "metric") == "imperial"; }
    Nothing nothing_here() const;

    const Page page_;
    const Names names_;
    AppFrame frame_;
    List list_;
    Map map_;
    Drawn<BesideLook> beside_;
    MovingLine second_;
    json question_;  // what the rows were asked with
    Look rows_, bands_;
    std::optional<Look> places_;  // only asked for on the map

    bool map_shown_ = false;
    int total_ = 0, offset_ = 0,
        asked_ = 0;              // where the rows that are here begin, and those that were asked for
    std::vector<int> stations_;  // rows of places_ that are on the map, from west to east
    std::vector<MapLook::Mark> marks_;
    int by_country_ = 0;  // so many of them are only roughly there
    int station_ = -1;
    std::string station_call_;  // of the chosen one, to find it in the next answer
};
}  // namespace ox::logbook
