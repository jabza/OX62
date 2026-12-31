#include "calibration.hpp"

#include "check.hpp"
#include "fake_chip.hpp"

using namespace ox;
using namespace ox::chip;

static void reads_the_table() {
    const Block b = a_block();
    CHECK(looks_right(b));
    CHECK(!table_of(b).open);
    for (const uint32_t on : table_of(b).on) CHECK_EQ(on, 1u);
    CHECK_EQ(ranges_of(b).size(), block_bands);
    CHECK_EQ(ranges_of(b)[4].from_hz, 14'000'000);
    CHECK_EQ(ranges_of(b)[4].to_hz, 14'350'000);
    CHECK_EQ(bias_of(b).driver, 3360);
    CHECK_EQ(bias_of(b).final, 3820);
}

// The rest of the block is this radio's own measurements, and there is no other copy of them.
static void changes_only_the_switches() {
    const Block b = a_block();
    BandTable t;
    t.open = true;
    t.on = {1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 0};
    const Block changed = with_table(b, t);
    CHECK(table_of(changed) == t);
    for (size_t i = 0; i < b.size(); ++i) {
        const bool a_switch = i >= 285 && i < 505 && (i - 285) % 20 >= 16;
        if (i != 280 && !a_switch) CHECK_EQ(int{changed[i]}, int{b[i]});
    }
    CHECK(with_table(changed, table_of(b)) == b);
    CHECK(same_factory(b, changed));
    CHECK(!same(b, changed));
}

static void a_block_we_dont_know() {
    const auto wrong = [](size_t at, uint8_t value) {
        Block b = a_block();
        b[at] = value;
        return !looks_right(b);
    };
    CHECK(!looks_right(Block{}));
    Block all_ones;
    all_ones.fill(0xff);
    CHECK(!looks_right(all_ones));
    CHECK(wrong(280, 2));                  // neither shut nor open
    CHECK(wrong(285 + 16, 2));             // a switch that is neither
    CHECK(wrong(285 + 3 * 20 + 3, 0x40));  // an edge far too high
    CHECK(wrong(285 + 5 * 20 + 7, 1));
    // Everything one byte further on, as a later firmware could have it.
    Block moved = a_block();
    std::copy_backward(moved.begin(), moved.end() - 1, moved.end());
    CHECK(!looks_right(moved));
}

// Byte 0 changes by itself. Any other difference between two readings means that one was read wrongly.
static void two_readings() {
    const Block a = a_block();
    for (size_t i = 0; i < a.size(); ++i) {
        Block b = a;
        b[i] ^= 1;
        CHECK_EQ(same(a, b), i == 0);
    }
    Block bias = a;
    bias[281] ^= 1;  // the chip puts the live bias there, which isn't the table's business
    CHECK(kept(a, bias));
    Block other = a;
    other[100] ^= 1;
    CHECK(!kept(a, other));
    CHECK(!same_factory(a, other));
}

int main() {
    reads_the_table();
    changes_only_the_switches();
    a_block_we_dont_know();
    two_readings();
    return checks_failed();
}
