#pragma once
// The world, twice as wide as high, or the part of it around you, with night and day.
#include <compare>
#include <ctime>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "common/geo.hpp"
#include "draw.hpp"

namespace ox {
struct MapLook {
    double middle_lon = 0;  // usually where you are
    std::time_t time = 0;   // for the sun
    bool sun = true;        // it's shown, with night and day
    // From you to the left and right edge, and you are in the middle; 0 is the world. Closer, every place is
    // as far away and in the direction as it really is.
    int zoom_km = 0;
    struct Mark {
        Position at;
        Colour colour = Colour::ok;
        bool filled = true;   // or a ring: not heard
        bool square = false;  // a small square: only roughly there
    };
    std::vector<Mark> marks;
    bool many = false;  // smaller marks with an edge around each, so that they stay apart
    int chosen = -1;    // of the marks
    std::string chosen_name;
    std::optional<Position> you;
    bool path = false;  // the shortest way from you to the chosen mark
    bool dashed = false;
};

class Map {
public:
    Map(lv_obj_t* parent, Box box);
    void show(MapLook look);
    void hide(bool hidden) { ground_.hide(hidden), things_.hide(hidden); }

private:
    // Land, sea, night and day are a picture of their own: it takes long to make and changes once a minute.
    struct Ground {
        double middle_lon = 0;
        std::time_t minute = -1;  // of the sun, or -1 without it
        int zoom_km = 0;
        Position you;  // only counts when it's zoomed in
        bool operator==(const Ground& o) const {
            return middle_lon == o.middle_lon && minute == o.minute && zoom_km == o.zoom_km &&
                   you.lat == o.you.lat && you.lon == o.you.lon;
        }
        struct Kept;
        std::shared_ptr<Kept> kept;
    };
    // Everything over the ground: a mark, one piece of the path, and so on. Which one is chosen changes with
    // every click, so only what is no longer there or wasn't there before is drawn again.
    struct Thing {
        bool over = false;  // the chosen one lies over all the others
        enum Kind { line, sun, roughly, ring, full, you, frame, name } kind;  // and each over those before it
        float x, y;
        float x2 = 0, y2 = 0;  // where a line ends
        Colour colour = Colour::ok;
        bool many = false;
        std::string words = {};
        auto operator<=>(const Thing&) const = default;
        Box box() const;
    };
    struct Things : Drawn<std::vector<Thing>> {
        using Drawn::Drawn;
        void show(std::vector<Thing> next);
    };
    static std::vector<uint8_t> picture_of(const Ground& ground, int w, int h);
    static void draw_ground(Canvas& canvas, const Ground& ground);
    static std::vector<Thing> things_of(const MapLook& look, Box box);
    static void draw_things(Canvas& canvas, const std::vector<Thing>& things);
    Drawn<Ground> ground_;
    Things things_;
};
}  // namespace ox
