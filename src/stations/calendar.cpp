// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in December
// 2026.
//   src/broadcast_db.c: Copyright (c) 2026 Giovanni Ricciardi IU1WXY, own code of the IU1WXY firmware

// The rules are those of OpenX6X00's src/broadcast_db.c.
#include "calendar.hpp"

#include <algorithm>
#include <cstdlib>

namespace ox::stations {
namespace {
constexpr time_t day_s = 86400;

int days_in_month(int year, int month) {
    constexpr std::array days{31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    return days[static_cast<size_t>(month - 1)] + (month == 2 && leap);
}

time_t midnight(int year, int month, int day) {
    tm t{};
    t.tm_year = year - 1900;
    t.tm_mon = month - 1;
    t.tm_mday = day;
    return timegm(&t);
}

time_t last_sunday(int year, int month) {
    const time_t last = midnight(year, month, days_in_month(year, month));
    return last - (last / day_s + 4) % 7 * day_s;  // 1970 began on a Thursday
}
}  // namespace

time_t season_end(const std::string& name) {
    if (name.size() != 3 || (name[0] != 'a' && name[0] != 'b')) return 0;
    const int year = 2000 + std::atoi(name.c_str() + 1);
    return name[0] == 'a' ? last_sunday(year, 10) : last_sunday(year + 1, 3);
}

void Calendar::set(time_t now) {
    now_ = now;
    minute_ = static_cast<int>(now % day_s / 60);
    if (now / day_s - 1 == yesterday_) return;
    yesterday_ = now / day_s - 1;
    int year = 0;
    time_t summer = 0, winter = 0;
    for (size_t i = 0; i < days_.size(); ++i) {
        const time_t t = (yesterday_ + static_cast<time_t>(i)) * day_s;
        tm u{};
        gmtime_r(&t, &u);
        if (u.tm_year + 1900 != year) {
            year = u.tm_year + 1900;
            summer = last_sunday(year, 3);
            winter = last_sunday(year, 10);
        }
        days_[i] = {(u.tm_mon + 1) * 100 + u.tm_mday, u.tm_wday,
                    days_in_month(year, u.tm_mon + 1) - u.tm_mday, t >= summer && t < winter};
    }
}

bool Calendar::begins(const Hours& h, const Day& day) {
    if (!(h.days >> day.weekday & 1)) return false;
    if (h.nth == 6 && day.left >= 7) return false;
    if (h.nth >= 1 && h.nth <= 5 && (day.month_day % 100 - 1) / 7 + 1 != h.nth) return false;
    if (h.season) return day.summer == (h.season == 2);
    if (h.first && h.last)
        return h.first <= h.last ? day.month_day >= h.first && day.month_day <= h.last
                                 : day.month_day >= h.first || day.month_day <= h.last;
    if (h.first) {  // a start alone: less than half a year ago, or it is still to come
        const auto count = [](int month_day) { return (month_day / 100 - 1) * 31 + month_day % 100; };
        return (count(day.month_day) - count(h.first) + 372) % 372 < 186;
    }
    return !h.last || day.month_day <= h.last;
}

bool Calendar::on(const Hours& h) const {
    if (h.start == h.stop) return begins(h, days_[1]);
    if (h.start < h.stop) return minute_ >= h.start && minute_ < h.stop && begins(h, days_[1]);
    // After midnight the weekday and the date are still those it began on.
    return (minute_ >= h.start && begins(h, days_[1])) || (minute_ < h.stop && begins(h, days_[0]));
}

time_t Calendar::start(const Hours& h, time_t after, time_t before) const {
    const time_t first = std::max<time_t>(after / day_s - 1 - yesterday_, 0);
    for (auto i = static_cast<size_t>(first); i < days_.size(); ++i) {
        const time_t at = (yesterday_ + static_cast<time_t>(i)) * day_s + h.start * 60;
        if (at >= before) break;
        if (at + h.minutes() * 60 > after && begins(h, days_[i])) return at;
    }
    return 0;
}

std::string days_text(const Hours& h) {
    constexpr std::array names{"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"};
    constexpr std::array which{"", "1st ", "2nd ", "3rd ", "4th ", "5th ", "last "};
    if ((h.days & 0x7F) == 0x7F) return "";
    std::string out;
    for (int from = 1; from <= 7; ++from) {  // the week as people read it, from Monday
        const auto has = [&](int day) { return day <= 7 && (h.days >> day % 7 & 1); };
        if (!has(from)) continue;
        int to = from;
        while (has(to + 1)) ++to;
        if (!out.empty()) out += ' ';
        out += names[static_cast<size_t>(from % 7)];
        if (to > from) out += (to == from + 1 ? ' ' : '-') + std::string(names[static_cast<size_t>(to % 7)]);
        from = to;
    }
    return which[static_cast<size_t>(h.nth >= 0 && h.nth <= 6 ? h.nth : 0)] + out;
}
}  // namespace ox::stations
