#pragma once
// When a line of the timetable is on the air. All in UTC.
#include <array>
#include <ctime>
#include <string>

namespace ox::stations {
struct Hours {
    int start = 0, stop = 0;  // minutes of the day; the same twice is all day, stop first is over midnight
    int days = 0x7F;          // bit 0 is Sunday
    int nth = 0;              // 1 to 5: only that one of the month, 6: the last one
    int first = 0, last = 0;  // month * 100 + day, 0 for none
    int season =
        0;  // 1 winter, 2 summer: the broadcasters', which begin on the last Sunday of October and March
    int minutes() const { return (stop - start + 1439) % 1440 + 1; }
    bool operator==(const Hours&) const = default;
};

// "Mo-Fr", "Tu Fr", "1st Sa": empty for every day.
std::string days_text(const Hours& h);

class Calendar {
public:
    void set(time_t now);
    time_t now() const { return now_; }
    int minute() const { return minute_; }  // of the day

    bool on(const Hours& h) const;
    // The start of the time that is still on after a moment, or else of the next one, but not of one that
    // starts at before or later. 0 when there's none within a year.
    time_t start(const Hours& h, time_t after, time_t before) const;

private:
    struct Day {
        int month_day = 0, weekday = 0, left = 0;  // left: days still to come in the month
        bool summer = false;
    };
    static bool begins(const Hours& h, const Day& day);

    time_t now_ = 0, yesterday_ = -1;
    int minute_ = 0;
    std::array<Day, 370> days_;  // from yesterday
};

// When the timetable for a season like "b26" ends: midnight at the start of the day of the change. 0 for
// something else.
time_t season_end(const std::string& name);
}  // namespace ox::stations
