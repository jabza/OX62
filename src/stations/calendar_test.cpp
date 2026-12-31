#include "calendar.hpp"

#include <cstdio>

#include "check.hpp"

using namespace ox::stations;

static time_t at(int year, int month, int day, int hour = 0, int minute = 0) {
    tm t{};
    t.tm_year = year - 1900;
    t.tm_mon = month - 1;
    t.tm_mday = day;
    t.tm_hour = hour;
    t.tm_min = minute;
    return timegm(&t);
}
static bool on(const Hours& h, time_t t) {
    Calendar c;
    c.set(t);
    return c.on(h);
}
static time_t start(const Hours& h, time_t now) {
    Calendar c;
    c.set(now);
    return c.start(h, now, now + 400 * 86400);
}

constexpr int monday = 2, saturday = 64, every_day = 127;

static void hours_of_the_day() {
    const Hours h{600, 660, every_day};
    CHECK(!on(h, at(2026, 12, 31, 9, 59)));
    CHECK(on(h, at(2026, 12, 31, 10, 0)));
    CHECK(on(h, at(2026, 12, 31, 10, 59)));
    CHECK(!on(h, at(2026, 12, 31, 11, 0)));
    CHECK(on({0, 0, every_day}, at(2026, 12, 31, 0, 0)));
    CHECK(on({0, 0, every_day}, at(2026, 12, 31, 23, 59)));
    CHECK(on({1380, 0, every_day}, at(2026, 12, 31, 23, 30)));  // until midnight
    CHECK(!on({1380, 0, every_day}, at(2027, 1, 1, 0, 0)));
}

static void over_midnight() {
    // 28 December 2026 is a Monday. What begins then at 23:00 still belongs to Monday at 00:30 on Tuesday.
    const Hours h{1380, 60, monday};
    CHECK(!on(h, at(2026, 12, 28, 0, 30)));
    CHECK(on(h, at(2026, 12, 28, 23, 0)));
    CHECK(on(h, at(2026, 12, 29, 0, 59)));
    CHECK(!on(h, at(2026, 12, 29, 1, 0)));
    CHECK(!on(h, at(2026, 12, 29, 23, 0)));
    // On its last date it still goes on after midnight, and on its first there was none the night before.
    const Hours once{1380, 60, every_day, 0, 1231, 1231};
    CHECK(!on(once, at(2026, 12, 31, 0, 30)));
    CHECK(on(once, at(2027, 1, 1, 0, 30)));
}

static void days_of_the_month() {
    // The Saturdays of December 2026: 5, 12, 19, 26.
    CHECK(on({0, 0, saturday, 1}, at(2026, 12, 5)));
    CHECK(!on({0, 0, saturday, 1}, at(2026, 12, 12)));
    CHECK(on({0, 0, saturday, 4}, at(2026, 12, 26)));
    CHECK(on({0, 0, saturday, 6}, at(2026, 12, 26)));
    CHECK(!on({0, 0, saturday, 6}, at(2026, 12, 19)));
    CHECK(!on({0, 0, saturday, 5}, at(2026, 12, 26)));
    // February 2028 has a fifth Tuesday, the 29th, so the 22nd isn't its last.
    CHECK(on({0, 0, 4, 6}, at(2028, 2, 29)));
    CHECK(on({0, 0, 4, 5}, at(2028, 2, 29)));
    CHECK(!on({0, 0, 4, 6}, at(2028, 2, 22)));
    CHECK(on({0, 0, 2, 6}, at(2028, 2, 28)));
}

static void dates() {
    const Hours christmas{0, 0, every_day, 0, 1224, 1226};
    CHECK(!on(christmas, at(2026, 12, 23)));
    CHECK(on(christmas, at(2026, 12, 24)));
    CHECK(on(christmas, at(2026, 12, 26, 23, 59)));
    CHECK(!on(christmas, at(2026, 12, 27)));
    const Hours new_year{0, 0, every_day, 0, 1220, 110};
    CHECK(on(new_year, at(2026, 12, 31)));
    CHECK(on(new_year, at(2027, 1, 10)));
    CHECK(!on(new_year, at(2027, 1, 11)));
    CHECK(!on(new_year, at(2026, 12, 19)));
    // Only a start: from then on, but a start that is half a year back is one that is still to come.
    const Hours from_november{0, 0, every_day, 0, 1101, 0};
    CHECK(on(from_november, at(2027, 1, 5)));
    CHECK(!on(from_november, at(2026, 10, 20)));
    CHECK(on({0, 0, every_day, 0, 0, 1231}, at(2026, 12, 31)));
    CHECK(!on({0, 0, every_day, 0, 0, 1130}, at(2026, 12, 1)));
}

static void seasons() {
    // Summer time of the broadcasters in 2027: from Sunday 28 March up to Sunday 31 October.
    const Hours winter{0, 0, every_day, 0, 0, 0, 1}, summer{0, 0, every_day, 0, 0, 0, 2};
    CHECK(on(winter, at(2027, 3, 27, 23, 59)));
    CHECK(!on(summer, at(2027, 3, 27, 23, 59)));
    CHECK(on(summer, at(2027, 3, 28)));
    CHECK(on(summer, at(2027, 10, 30, 23, 59)));
    CHECK(on(winter, at(2027, 10, 31)));
    CHECK_EQ(season_end("b26"), at(2027, 3, 28));
    CHECK_EQ(season_end("a27"), at(2027, 10, 31));
    CHECK_EQ(season_end(""), 0);
    CHECK_EQ(season_end("x27"), 0);
}

static void next_starts() {
    const time_t now = at(2026, 12, 31, 10, 20);                           // a Thursday
    CHECK_EQ(start({600, 660, every_day}, now), at(2026, 12, 31, 10, 0));  // on now: when it began
    CHECK_EQ(start({540, 600, every_day}, now), at(2027, 1, 1, 9, 0));
    CHECK_EQ(start({1380, 60, monday}, now), at(2027, 1, 4, 23, 0));
    CHECK_EQ(start({1380, 60, every_day}, at(2027, 1, 1, 0, 30)),
             at(2026, 12, 31, 23, 0));  // began yesterday
    CHECK_EQ(start({0, 60, 4, 5}, at(2028, 2, 1)), at(2028, 2, 29));
    CHECK_EQ(start({0, 60, every_day, 0, 1224, 1224}, now), at(2027, 12, 24));
    CHECK_EQ(start({0, 60, 0}, now), 0);
    Calendar c;
    c.set(now);
    CHECK_EQ(c.start({540, 600, every_day}, now, at(2027, 1, 1, 9, 0)),
             0);  // not from the end of the season on
    CHECK_EQ(c.start({540, 600, every_day}, at(2027, 1, 1, 10, 0), now + 9 * 86400), at(2027, 1, 2, 9, 0));
}

static void words_for_days() {
    CHECK_EQ(days_text({0, 0, every_day}), "");
    CHECK_EQ(days_text({0, 0, 0b0111110}), "Mo-Fr");
    CHECK_EQ(days_text({0, 0, 0b1000001}), "Sa Su");
    CHECK_EQ(days_text({0, 0, 0b0100100}), "Tu Fr");
    CHECK_EQ(days_text({0, 0, 0b1111001}), "We-Su");
    CHECK_EQ(days_text({0, 0, 0b0101111}), "Mo-We Fr Su");
    CHECK_EQ(days_text({0, 0, saturday, 1}), "1st Sa");
    CHECK_EQ(days_text({0, 0, 1, 6}), "last Su");
}

int main() {
    hours_of_the_day();
    over_midnight();
    days_of_the_month();
    dates();
    seasons();
    next_starts();
    words_for_days();
    return checks_failed();
}
