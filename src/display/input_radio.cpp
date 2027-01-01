#include <fcntl.h>
#include <linux/input.h>
#include <sys/epoll.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <xkbcommon/xkbcommon.h>

#include <cerrno>
#include <cstdio>
#include <filesystem>
#include <string_view>

#include "input.hpp"
#include "terminal/dead_keys.hpp"

namespace ox {
struct RadioInput::Device {
    int fd;
    std::string path;
    bool knob, keyboard;
    std::string usb;    // its maker and product, "1a86:e026", or nothing for what isn't in the USB socket
    bool lost = false;  // what comes until the next SYN_REPORT is only half of something
    xkb_state* letters = nullptr;
    Loop::Id watch = 0;
    Loop& loop;
    DeadKeys dead_keys;

    ~Device() {
        loop.cancel(watch);
        if (letters) xkb_state_unref(letters);
        close(fd);
    }
};

// The key matrix, in the order of the device tree (os/board/x6200/dts).
static Key radio_key(int code) {
    constexpr Key keys[] = {Key::gen, Key::app, Key::key,   Key::talk, Key::band_down, Key::band_up,
                            Key::msg, Key::dfn, Key::dfl,   Key::am,   Key::cw,        Key::ssb,
                            Key::f1,  Key::f2,  Key::f3,    Key::ab,   Key::atu,       Key::fst,
                            Key::f4,  Key::f5,  Key::volume};
    const int place = code - BTN_TRIGGER_HAPPY1;
    if (code == BTN_TRIGGER_HAPPY27) return Key::knob;
    return place >= 0 && place < int(std::size(keys)) ? keys[place] : Key::none;
}

// A keyboard that is plugged in has the same keys as a window on a computer: see docs/display.md.
static Key keyboard_key(int code, bool alt) {
    if (alt) switch (code) {
            case KEY_A:
                return Key::am;
            case KEY_C:
                return Key::cw;
            case KEY_S:
                return Key::ssb;
            case KEY_V:
                return Key::ab;
            case KEY_T:
                return Key::atu;
            case KEY_F:
                return Key::fst;
            case KEY_K:
                return Key::volume;
        }
    switch (code) {
        case KEY_F1:
            return Key::f1;
        case KEY_F2:
            return Key::f2;
        case KEY_F3:
            return Key::f3;
        case KEY_F4:
            return Key::f4;
        case KEY_F5:
            return Key::f5;
        case KEY_F6:
            return Key::gen;
        case KEY_F7:
            return Key::app;
        case KEY_F8:
            return Key::key;
        case KEY_F9:
            return Key::msg;
        case KEY_F10:
            return Key::dfn;
        case KEY_F11:
            return Key::dfl;
        case KEY_PAGEUP:
            return Key::band_up;
        case KEY_PAGEDOWN:
            return Key::band_down;
        case KEY_RIGHTCTRL:
            return Key::talk;
        case KEY_ENTER:
        case KEY_KPENTER:
            return Key::enter;
        case KEY_ESC:
            return Key::escape;
        case KEY_BACKSPACE:
            return Key::erase;
        case KEY_UP:
            return Key::up;
        case KEY_DOWN:
            return Key::down;
        case KEY_LEFT:
            return Key::left;
        case KEY_RIGHT:
            return Key::right;
        case KEY_SYSRQ:
            return Key::screenshot;
        default:
            return Key::none;
    }
}

static std::string usb_name(int fd) {
    input_id id{};
    if (ioctl(fd, EVIOCGID, &id) || id.bustype != BUS_USB) return "";
    char name[16];
    snprintf(name, sizeof name, "%04x:%04x", id.vendor, id.product);
    return name;
}

RadioInput::RadioInput(Loop& loop, Hands hands) : loop_(loop), hands_(std::move(hands)) {
    xkb_ = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    news_ = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    // A device that has just appeared may not be ours to read yet: udev changes who owns it a moment later.
    inotify_add_watch(news_, "/dev/input", IN_CREATE | IN_ATTRIB);
    watch_ = loop_.watch(news_, EPOLLIN, [this](uint32_t) {
        alignas(inotify_event) char buffer[4096];
        while (::read(news_, buffer, sizeof buffer) > 0) {
        }
        open_all();
    });
    set_layout("us");
    open_all();
}

RadioInput::~RadioInput() {
    loop_.cancel(watch_);
    devices_.clear();
    if (keymap_) xkb_keymap_unref(keymap_);
    if (xkb_) xkb_context_unref(xkb_);
    close(news_);
}

void RadioInput::set_layout(const std::string& layout) {
    if (!xkb_) return;
    const xkb_rule_names names{"evdev", "pc105", layout.c_str(), "", ""};
    auto* next = xkb_keymap_new_from_names(xkb_, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    if (!next) return;  // one we don't have: the last one goes on working
    if (keymap_) xkb_keymap_unref(keymap_);
    keymap_ = next;
    for (auto& [fd, device] : devices_) {
        if (!device->keyboard) continue;
        if (device->letters) xkb_state_unref(device->letters);
        device->letters = xkb_state_new(keymap_);
    }
}

bool RadioInput::usb_device() const {
    for (const auto& [fd, device] : devices_)
        if (!device->usb.empty()) return true;
    return false;
}

bool RadioInput::keyboard() const {
    for (const auto& [fd, device] : devices_)
        if (device->keyboard) return true;
    return false;
}

void RadioInput::open_all() {
    std::error_code none;
    for (const auto& entry : std::filesystem::directory_iterator("/dev/input", none)) {
        const std::string path = entry.path();
        if (!entry.path().filename().string().starts_with("event")) continue;
        bool known = false;
        for (const auto& [fd, device] : devices_) known |= device->path == path;
        const int fd = known ? -1 : open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        char name[128] = "";
        ioctl(fd, EVIOCGNAME(sizeof name - 1), name);
        unsigned long keys[KEY_CNT / (8 * sizeof(long)) + 1] = {};
        ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys);
        constexpr size_t bits = 8 * sizeof(long);
        const bool letters = keys[KEY_Q / bits] >> (KEY_Q % bits) & 1;
        // A mouse turns the same wheels as the knobs do, so those go by their name.
        const bool knob = std::string_view(name).find("rotary") != std::string_view::npos;
        auto device = std::unique_ptr<Device>(
            new Device{fd, path, knob, letters, usb_name(fd), false, nullptr, 0, loop_});
        if (letters && keymap_) device->letters = xkb_state_new(keymap_);
        device->watch = loop_.watch(fd, EPOLLIN, [this, fd](uint32_t) { read(fd); });
        devices_.emplace(fd, std::move(device));
    }
}

void RadioInput::read(int fd) {
    const auto it = devices_.find(fd);
    if (it == devices_.end()) return;
    Device& device = *it->second;
    input_event events[64];
    ssize_t size;
    while ((size = ::read(fd, events, sizeof events)) > 0)
        for (size_t i = 0; i < size_t(size) / sizeof events[0]; ++i) {
            const auto& e = events[i];
            if (e.type == EV_SYN && e.code == SYN_DROPPED) {
                device.lost = true;
                hands_.lost();
            } else if (e.type == EV_SYN) {
                device.lost = false;
            } else if (!device.lost) {
                take(device, e.type, e.code, e.value);
            }
        }
    if (size == 0 || errno != EAGAIN) {  // unplugged
        hands_.lost();
        loop_.post([this, fd] { devices_.erase(fd); });
    }
}

void RadioInput::take(Device& device, int type, int code, int value) {
    if (type == EV_REL && device.knob) {
        // The big knob counts to the right, the other three to the left (OpenX6X00, src/mfk_rings.h). Which
        // way the inner ring counts was never checked on a radio.
        if (code == REL_X) hands_.turn(Knob::big, value);
        if (code == REL_Y) hands_.turn(Knob::volume, -value);
        if (code == REL_Z) hands_.turn(Knob::outer, -value);
        if (code == REL_RX) hands_.turn(Knob::inner, -value);
    }
    if (type != EV_KEY) return;
    if (value == 1 && !device.usb.empty() && hands_.usb_key && hands_.usb_key(device.usb, code)) return;
    if (const Key key = radio_key(code); key != Key::none) {
        if (value != 2) hands_.key(key, value);
    } else if (device.keyboard) {
        take_keyboard(device, code, value);
    }
}

void RadioInput::take_keyboard(Device& device, int code, int value) {
    const auto xkb_code = xkb_keycode_t(code + 8);
    if (value && code != KEY_SYSRQ && device.letters && hands_.terminal &&
        hands_.terminal(device.letters, code)) {
        if (value != 2) xkb_state_update_key(device.letters, xkb_code, XKB_KEY_DOWN);
        return;
    }
    const auto held = [&device](const char* name) {
        return device.letters &&
               xkb_state_mod_name_is_active(device.letters, name, XKB_STATE_MODS_EFFECTIVE) > 0;
    };
    const bool alt = held(XKB_MOD_NAME_ALT);
    // A key that comes up is told whatever Alt says by then, or it would stay down.
    for (const bool with_alt : {alt, !alt}) {
        const Key key = keyboard_key(code, with_alt);
        if (key == Key::none || (value && with_alt != alt)) continue;
        if (value != 2) hands_.key(key, value);
        if (value) return;
    }
    if (!device.letters) return;
    if (value && !alt && !held(XKB_MOD_NAME_CTRL) && !held(XKB_MOD_NAME_LOGO))
        for (const auto key : device.dead_keys.strike(xkb_state_key_get_one_sym(device.letters, xkb_code))) {
            const uint32_t letter = xkb_keysym_to_utf32(key);
            if (letter >= ' ' && letter != 0x7F) hands_.type(letter);
        }
    if (value != 2) xkb_state_update_key(device.letters, xkb_code, value ? XKB_KEY_DOWN : XKB_KEY_UP);
}
}  // namespace ox
