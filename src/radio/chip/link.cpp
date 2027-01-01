#include "link.hpp"

#include <fcntl.h>
#include <linux/serial.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <filesystem>
#include <fstream>

#include "common/log.hpp"

namespace ox::chip {
using namespace std::chrono_literals;

namespace {
// The chip is only sure of its settings while they keep coming. So often that one may get lost.
constexpr auto whole_set = 400ms;
constexpr auto between_writes = 10ms;   // a knob turned quickly is a few writes and not a hundred
constexpr auto table_rests = 500ms;     // so that turning through the bands doesn't write it at every step
constexpr auto after_sending = 3000ms;  // the table is left alone this long after a transmission
constexpr auto table_again = 60s;       // when it could not be written
constexpr auto packets_stopped = 300ms;
constexpr auto chip_restarted = 1000ms;  // a gap in the packets this long may mean that it forgot everything
constexpr auto deaf_after = 3000ms;
constexpr auto reset_after = 6000ms;
constexpr auto gone_after = 60s;
constexpr uint32_t rf_gain_only = 0xff;  // the power word without its power

int open_stream(const std::string& path) {
    // Read-only, so that not one byte can ever be written: only the firmware updater may do that.
    const int fd = ::open(path.c_str(), O_RDONLY | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return -1;
    termios t{};
    if (::flock(fd, LOCK_EX | LOCK_NB) != 0 || ::tcgetattr(fd, &t) != 0) {
        const int why = errno;
        ::close(fd);
        errno = why;
        return -1;
    }
    ::cfmakeraw(&t);
    ::cfsetspeed(&t, B1500000);
    t.c_cflag |= CLOCAL | CREAD;
    t.c_cflag &= ~static_cast<tcflag_t>(CRTSCTS);
    ::tcsetattr(fd, TCSANOW, &t);
    ::tcflush(fd, TCIFLUSH);
    return fd;
}

// Whether somebody else has the packets' line, which only the firmware updater does.
bool taken(int fd) {
    return fd < 0 && errno == EWOULDBLOCK;
}

// How many bytes the serial port has lost since it was opened. A pretend chip's has no such count.
int lost_bytes(int fd) {
    serial_icounter_struct c{};
    return ::ioctl(fd, TIOCGICOUNT, &c) == 0 ? c.overrun + c.buf_overrun : 0;
}
}  // namespace

Link::Link(Loop& loop, std::string chip_path, std::string stream_path, Pins& pins, Events events,
           std::string copy_path)
    : loop_(loop),
      pins_(pins),
      events_(std::move(events)),
      stream_path_(std::move(stream_path)),
      copy_path_(std::move(copy_path)),
      wire_(std::move(chip_path)) {}

void Link::start() {
    if (!stop_) return;
    stop_ = false;
    restart_ = cut_ = false;
    ours_ = false;
    first_.reset();
    spoiled_ = false;
    // Whoever had the chip before us may have ended in the middle of a transmission.
    last_sending_ = Clock::now();
    ++run_;
    writer_ = std::thread([this] { write_thread(); });
    reader_ = std::thread([this] { read_thread(); });
}

void Link::stop() {
    if (stop_) return;
    {
        std::lock_guard lock(mutex_);
        stop_ = true;
    }
    wake_.notify_all();
    writer_.join();
    reader_.join();
    ++run_;
}

uint64_t Link::set(const Words& words, const BandTable& table) {
    std::lock_guard lock(mutex_);
    wanted_.words = words;
    if (!wanted_.number || wanted_.table != table) wanted_.table_since = Clock::now();
    wanted_.table = table;
    changed_ = true;
    wake_.notify_all();
    return wanted_.number = ++sets_;
}

uint64_t Link::press(const Press& press, Clock::time_point until) {
    std::lock_guard lock(mutex_);
    wanted_.held = {press, press.any() ? ++presses_ : 0};
    wanted_.held_until = until;
    changed_ = true;
    wake_.notify_all();
    return wanted_.held.number;
}

void Link::hold(Clock::time_point until) {
    std::lock_guard lock(mutex_);
    wanted_.held_until = until;
}

void Link::again() {
    std::lock_guard lock(mutex_);
    again_ = true;
    wake_.notify_all();
}

void Link::restart_chip() {
    std::lock_guard lock(mutex_);
    restart_ = true;
    wake_.notify_all();
}

void Link::cut_the_power() {
    std::lock_guard lock(mutex_);
    cut_ = true;
    wake_.notify_all();
}

template <class Fn>
void Link::on_loop(Fn fn) {
    loop_.post([this, run = run_, fn = std::move(fn)] {
        if (run == run_) fn();
    });
}

void Link::tell() {
    if (status_ == told_) return;
    told_ = status_;
    on_loop([this, status = status_] { events_.changed(status); });
}

bool Link::wait(Millis time) {
    std::unique_lock lock(mutex_);
    return !wake_.wait_for(lock, time, [this] { return stop_.load(); });
}

// ---- Writing

void Link::write_thread() {
    while (!stop_) {
        if (bring_up())
            while (work()) {
            }
        if (on_.any()) release();
    }
    wire_.close();
}

void Link::pulse_reset() {
    pins_.hold_in_reset(true);
    wait(100ms);
    pins_.hold_in_reset(false);
}

// From nothing to a chip that has our settings.
bool Link::bring_up() {
    {
        std::lock_guard lock(mutex_);
        wanted_.number = 0;
        wanted_.held = {};
    }
    status_ = {};
    tell();
    on_ = {};
    sent_ = {};
    // In the middle of an update a reset, or a word from us, could leave the chip with half a firmware.
    while (!ours_)
        if (!wait(50ms)) return false;
    pins_.hold_in_reset(false);
    const auto began = Clock::now();
    bool was_reset = false;
    while (!wire_.ready()) {
        if (!wait(100ms)) return false;
        if (!was_reset && may_reset_ && Clock::now() - began > reset_after) {
            log_warning("The radio chip doesn't answer: starting it again");
            pulse_reset();
            was_reset = true;
        }
        if (Clock::now() - began > gone_after) {
            status_.gone = true;
            tell();
        }
    }
    status_.gone = false;
    may_reset_ = true;
    status_.firmware = wire_.firmware().value_or("");
    look_at_the_table();
    {
        // It may have started again since we began, and then this isn't its state any more.
        std::lock_guard lock(mutex_);
        if (std::exchange(came_back_, false)) return false;
        status_.up = true;
        tell();
    }

    Words first;
    {
        std::unique_lock lock(mutex_);
        wake_.wait(lock, [this] { return stop_ || wanted_.number; });
        if (stop_) return false;
        first = wanted_.words;
    }
    // At the start the settings can take longer than the chip remembers.
    if (wire_.silent() && wire_.ready()) look_at_the_table();
    // One set has everything, so no wrong value is ever in use. No power until the table of bands is right.
    first[word_power] &= rf_gain_only;
    const uint32_t unknown = std::exchange(first[word_unknown], 0);
    send(first, false);
    first[word_unknown] = unknown;
    send(first, true);
    if (!wire_.reset_agc()) log_warning("The radio chip's AGC wasn't reset");
    all_due_ = answered_ = Clock::now();
    return true;
}

bool Link::work() {
    Wanted w;
    bool restart = false, cut = false;
    {
        std::unique_lock lock(mutex_);
        wake_.wait_until(lock, next_step(wanted_),
                         [this] { return stop_ || changed_ || again_ || came_back_ || restart_ || cut_; });
        if (stop_) return false;
        restart = std::exchange(restart_, false);
        cut = std::exchange(cut_, false);
        if (std::exchange(again_, false)) all_due_ = Clock::now();
        // It may have started again by itself and forgotten everything, so we do too.
        if (std::exchange(came_back_, false)) return false;
        changed_ = false;
        // Forgotten and not only left out: a late hold() must not put it back on.
        if (Clock::now() >= wanted_.held_until) wanted_.held = {};
        w = wanted_;
    }
    if (restart) {
        log_error("The radio chip didn't stop sending: starting it again");
        pulse_reset();
        return false;
    }
    // Letting go comes before everything else.
    if (on_.any() && w.held.number != status_.pressed) release();
    // Nothing is said to a chip that may have forgotten its table, until that was looked at.
    const bool there = !wire_.silent() || wire_.ready();
    if (wire_.forgot()) {
        log_warning("The radio chip heard nothing for more than a second, so it gets everything again");
        return false;
    }
    if (there) step(w);
    if (cut) {
        // It can miss a command that comes right after its settings. Less than a second, or it forgets those.
        for (int i = 0; i < 5 && wait(100ms); ++i) wire_.switch_off();
        all_due_ = {};
    }
    tell();
    // Its packets can go on while it hears nothing we say. Then the radio isn't where the screen says it is.
    if (Clock::now() - answered_ > deaf_after || !ours_) return false;

    std::unique_lock lock(mutex_);
    wake_.wait_for(lock, between_writes, [&] { return stop_ || wanted_.held.number != w.held.number; });
    return true;
}

bool Link::just_sent() const {
    return Clock::now() - last_sending_.load() < after_sending;
}

bool Link::packets_come() const {
    return Clock::now() - last_packet_.load() < packets_stopped;
}

// When the table of bands should be written next.
Clock::time_point Link::table_time(const Wanted& w) const {
    if (on_.any()) return Clock::time_point::max();
    const auto time = last_sending_.load() + after_sending;
    if (table_settled(w))
        return status_.table ? Clock::time_point::max() : std::max(time, refused_at_ + table_again);
    return status_.table && !w.held.press.any() ? std::max(time, w.table_since + table_rests) : time;
}

Clock::time_point Link::next_step(const Wanted& w) const {
    auto next = all_due_;
    if (w.held.press.any()) next = std::min(next, w.held_until);
    // Without packets we can't know that it receives, so then there is no hurry.
    if (packets_come()) next = std::min(next, table_time(w));
    return next;
}

void Link::step(const Wanted& w) {
    // After a crash the table is often the right one already, and then nothing has to be written.
    if (found_ == w.table) status_.table = status_.tried = w.table;

    // First the words: with RX only the power has to go before anything that takes longer.
    Words words = send_wanted(w);
    if (Clock::now() >= table_time(w) && packets_come()) {
        write_table(w.table);
        words = send_wanted(w);
    }

    const bool all_there = sent_ == words && all_due_ > Clock::now();
    if (all_there && w.held.press.any() && !on_.any() && status_.failed != w.held.number &&
        table_settled(w) && !spoiled_)
        press_now(w.held);
    if (all_there) written_ = w.number;
}

Words Link::send_wanted(const Wanted& w) {
    Words words = w.words;
    words[word_switches] = (words[word_switches] & quiet_switches) | on_.bits();
    // At the start the table can still be the one from before, so nothing gets any power until it is right.
    // And none with a spoiled calibration, which also has how hard the transistors are driven.
    if (!status_.tried || spoiled_) words[word_power] &= rf_gain_only;
    // While the tuner works the chip wants nothing but the whole set.
    const auto now = Clock::now();
    if (now >= all_due_ || !on_.tune()) send(words, now < all_due_);
    return words;
}

void Link::send(const Words& words, bool only_changes) {
    const auto changes = [&](size_t i) { return words[i] != sent_[i]; };
    // Split and XIT take a share each of where it sends. Between two writes that would be a third place, so
    // then everything goes in one.
    if (changes(word_xit) && (changes(word_hz_a) || changes(word_hz_b) || changes(word_vfo)))
        only_changes = false;
    bool ok = true, wrote = !only_changes;
    if (!only_changes) {
        ok = wire_.write_words(words);
        if (ok) sent_ = words;
    } else {
        const auto write = [&](size_t i) {
            if (!ok || !changes(i)) return;
            wrote = true;
            ok = wire_.write_word(i, words[i]);
            if (ok) sent_[i] = words[i];
        };
        // Somebody can hold the talk button while the dial moves. Less power goes before the frequency it is
        // for, and more power after it.
        if (words[word_power] >> 8 < sent_[word_power] >> 8) write(word_power);
        for (size_t i = 0; i < words.size(); ++i)
            if (i != word_power) write(i);
        write(word_power);
    }
    const auto now = Clock::now();
    // A failed transfer may have reached the chip in part, even when another try got through.
    const bool doubt = wire_.stumbled() || !ok;
    if (doubt) {
        all_due_ = now + 20ms;
        last_failure_ = now;
    } else if (!only_changes) {
        all_due_ = now + whole_set;
    }
    if (ok && wrote) answered_ = now;
}

void Link::press_now(const Held& held) {
    bool ok = true;
    if (const uint32_t bits = held.press.bits()) {
        sent_[word_switches] |= bits;
        ok =
            wire_.write_word(word_switches, sent_[word_switches]) && (!held.press.tune() || wire_.tune_atu());
    }
    on_ = held.press;
    if (ok) {
        status_.pressed = held.number;
    } else {
        status_.failed = held.number;
        release();
    }
    if (wire_.stumbled()) {
        all_due_ = {};
        last_failure_ = Clock::now();
    }
}

void Link::release() {
    if (on_.morse()) pins_.key_up();  // the keyer's thread does this, unless it hangs
    on_ = {};
    status_.pressed = 0;
    last_sending_ = Clock::now();
    const uint32_t switches = sent_[word_switches] & quiet_switches;
    if (switches != sent_[word_switches] && wire_.write_word(word_switches, switches))
        sent_[word_switches] = switches;
    if (wire_.stumbled()) last_failure_ = Clock::now();
    // The whole set follows at once. If the write above was lost, this takes its place, again and again until
    // it gets through.
    all_due_ = {};
}

// Read twice, because what is written later is made from it.
std::optional<Block> Link::calibration() {
    const auto once = wire_.read_block(), twice = wire_.read_block();
    return once && twice && same(*once, *twice) ? twice : std::nullopt;
}

// What the chip has now, before anything is written.
// The Radio before this one may have crashed with a spoiled calibration on the chip. Its copy is all that can
// put it right.
std::optional<Block> Link::before_us(const std::optional<Block>& now) const {
    if (copy_path_.empty()) return now;
    Block copy;
    std::ifstream file(copy_path_, std::ios::binary);
    if (file.read(reinterpret_cast<char*>(copy.data()), copy.size()) && file.peek() == EOF &&
        looks_right(copy))
        return copy;
    if (!now || !looks_right(*now)) return now;
    std::error_code e;
    std::filesystem::create_directories(std::filesystem::path(copy_path_).parent_path(), e);
    const std::string fresh = copy_path_ + ".new";
    std::ofstream out(fresh, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(now->data()), now->size());
    out.close();
    if (out) std::filesystem::rename(fresh, copy_path_, e);
    if (!out || e) log_warning("The copy of the chip's calibration can't be written");
    return now;
}

void Link::look_at_the_table() {
    wire_.forgot();
    auto now = calibration();
    if (!now) now = calibration();
    if (!now) log_error("The radio chip's calibration can't be read");
    if (!first_) {
        first_ = before_us(now);
        spoiled_ = now && !same_factory(*first_, *now);
        if (spoiled_)
            log_warning("The radio chip's calibration isn't as it was when the radio was switched on");
    }
    spoiled_ = spoiled_ && !(now && same_factory(*first_, *now));
    status_.block = first_;
    status_.spoiled = spoiled_;
    found_ = now && !spoiled_ && looks_right(*first_) ? std::optional(table_of(*now)) : std::nullopt;
}

void Link::write_table(const BandTable& table) {
    found_.reset();
    const char* problem = put_table(table);
    // One more try, or two when it is worse now than before.
    for (int i = 0; problem && !just_sent() && i < (spoiled_ ? 2 : 1); ++i) problem = put_table(table);
    if (spoiled_ && !status_.spoiled)
        log_error("A write spoiled the radio chip's calibration, so nothing is sent");
    status_.spoiled = spoiled_;
    if (problem && just_sent()) return;  // later, when it's quiet
    status_.tried = table;
    if (!problem) {
        status_.table = table;
        return;
    }
    log_error(std::string("The radio chip's own band limits were left as they are: ") + problem);
    status_.table.reset();
    refused_at_ = Clock::now();
}

// Null when it is there now, or else why not.
const char* Link::put_table(const BandTable& table) {
    const auto now = calibration();
    if (!now) return "they can't be read";
    if (!first_) status_.block = first_ = before_us(now);
    if (!looks_right(*first_)) return "they look different in this firmware";
    const bool whole = same_factory(*first_, *now);
    if (whole) spoiled_ = false;
    if (!whole && !spoiled_) return "the calibration isn't as it was at the start";
    if (whole && table_of(*now) == table) return nullptr;
    if (just_sent()) return "somebody is sending";  // since we looked
    const Block block = with_table(whole ? *now : *first_, table);
    spoiled_ = true;  // until it has been seen that it isn't
    const bool wrote = wire_.write_block(block);
    const auto back = wire_.read_block();
    if (back) spoiled_ = !same_factory(*first_, *back);
    if (!wrote) return "they can't be written";
    return back && kept(block, *back) ? nullptr : "the chip didn't keep them";
}

// ---- Reading

void Link::read_thread() {
    Unpacker unpacker;
    int fd = open_stream(stream_path_);
    ours_ = !taken(fd);
    auto count_again = Clock::now() + 60s;
    int lost = 0;
    while (!stop_) {
        pollfd p{.fd = fd, .events = POLLIN, .revents = 0};
        const bool some = fd >= 0 && ::poll(&p, 1, static_cast<int>(packets_stopped.count())) > 0;
        std::array<uint8_t, 4096> bytes;
        const ssize_t n = some ? ::read(fd, bytes.data(), bytes.size()) : -1;
        if (n > 0) {
            unpacker.feed(bytes.data(), static_cast<size_t>(n),
                          [this](const Packet& packet) { took(packet); });
            if (Clock::now() < count_again) continue;
            count_again = Clock::now() + 60s;
            if (const int all = lost_bytes(fd); all > lost) {
                log_warning("Lost " + std::to_string(all - lost) + " bytes from the radio chip in a minute");
                lost = all;
            }
            continue;
        }
        on_loop([this] { events_.silent(); });
        if (fd >= 0) ::close(fd);
        if (some && !wait(packets_stopped)) break;  // the other end is gone: no hurry
        if (fd < 0 && !wait(packets_stopped)) break;
        fd = open_stream(stream_path_);
        ours_ = !taken(fd);
        lost = 0;
        unpacker.restart();
    }
    if (fd >= 0) ::close(fd);
}

void Link::took(const Packet& packet) {
    const auto now = Clock::now();
    const auto before = last_packet_.load();
    // While no packets came, somebody can have held the talk button and let go of it.
    if (packet.sending || now - before > packets_stopped) last_sending_ = now;
    last_packet_ = now;
    if (before != Clock::time_point{} && now - before > chip_restarted) {
        std::lock_guard lock(mutex_);
        came_back_ = true;
        wake_.notify_all();
        log_warning("Nothing came from the radio chip for " +
                    std::to_string(std::chrono::duration_cast<Millis>(now - before).count()) +
                    " ms, so it gets everything again");
        // So that nobody takes this packet for a chip that is ready.
        on_loop([this] { events_.changed({}); });
    }
    on_loop([this, packet] { events_.packet(packet); });
}
}  // namespace ox::chip
