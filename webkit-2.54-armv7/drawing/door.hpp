// The door between Browser and Display: a Unix socket that keeps messages whole
// (SOCK_SEQPACKET) and one shared picture. Display makes the picture's memory and hands it over;
// nothing but bytes ever comes back. Everything Browser says is checked here, on Display's side.
#pragma once

#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace ox::web {

inline constexpr std::uint16_t version = 1;
inline constexpr int wide = 800, high = 480;           // the largest picture there can be
inline constexpr int row = wide * 4;                   // bytes from one line to the next, always
inline constexpr std::size_t memory = std::size_t(row) * high;
inline constexpr std::size_t longest = 4096;           // bytes in one message
inline constexpr int most_parts = 16;

// What Display says.
enum class Say : std::uint16_t {
    start = 1, // Start, and with it the picture's memory
    size,      // Size: the page's part of the screen has changed
    taken,     // Number: that picture is out of the shared memory, the next may be written
    seen,      // Number: 1 the page is on the screen, 0 it isn't (stop painting)
    turn,      // Turn: a knob was turned
    push,      // Push: a knob's press or a button
    key,       // Key: a key of a keyboard
    text,      // text from the on-screen keys
    go,        // an address, or words to look for
    find,      // words to find in the page; empty: stop finding
    act,       // Act
    answer,    // Answer to an Ask, and text
};

// What Browser says.
enum class Tell : std::uint16_t {
    picture = 101, // Picture and its changed parts
    page,          // Page, title and address
    peek,          // Peek and a title: where the outer ring stands; no title: gone
    ask,           // Ask and its words
    note,          // one line for the message line
    sheet,         // Sheet, and with it a picture's memory on the graphics chip (only when Start allowed it)
};

struct Head { std::uint16_t what, size; }; // size: bytes after this head
struct Rect { std::uint16_t x, y, w, h; };
struct Start { std::uint16_t version, width, height, beats; std::uint8_t full, theme, sheets, pad; }; // sheets: 1 the chip's own pictures are welcome
struct Size { std::uint16_t width, height; std::uint8_t full, pad[3]; };
struct Number { std::uint32_t number; };
struct Turn { std::uint8_t knob, pad[3]; std::int32_t clicks; }; // knob: 0 big, 1 inner ring, 2 outer ring
struct Push { std::uint8_t what, down, held, pad; };
struct Key { std::uint32_t code, symbol; std::uint8_t mods, down, pad[2]; };
enum class Do : std::uint32_t { back = 1, forward, reload, stop, bigger, smaller, plain, next, previous, page_down, page_up };
struct Act { Do what; };
struct Answer { std::uint32_t number; std::int32_t choice; }; // choice -1: put away

struct Picture { std::uint32_t number; std::uint16_t width, height, count, sheet; }; // then count Rects. sheet 0: in the shared memory, else on that sheet
struct Sheet { std::uint32_t sheet; std::uint16_t width, height; std::uint32_t format, row, offset, pad; std::uint64_t layout; };
inline constexpr int most_sheets = 4;
inline constexpr std::uint32_t format_xr24 = 0x34325258, format_ar24 = 0x34325241, format_xb24 = 0x34324258, format_ab24 = 0x34324241;
inline constexpr std::uint64_t layout_plain = 0, layout_mali = (8ull << 56) | (1ull << 52) | 1; // see drm_fourcc.h: linear, and the Mali's squares of 16 x 16
struct Page { std::uint8_t loading, secure, back, forward, typing, playing, title, pad; std::uint16_t top, all; }; // title: bytes of title, then address
struct Peek { std::int16_t place, before, after; std::uint16_t pad; };
enum class About : std::uint8_t { tell = 1, yesno, words, list, password, file, save, colour };
struct Ask { std::uint32_t number; About about; std::uint8_t pad, count, chosen; Rect at; }; // then lines parted by 0

// A fixed body; a std::string must go to the other pack, never its inside with an address of this program.
template <class T> requires std::is_trivially_copyable_v<T> && std::is_standard_layout_v<T> && (!std::is_convertible_v<T, std::string_view>)
std::string pack(auto what, const T &body, std::string_view more = {}) {
    std::string s(sizeof(Head) + sizeof(T), '\0');
    Head h{static_cast<std::uint16_t>(what), static_cast<std::uint16_t>(sizeof(T) + more.size())};
    std::memcpy(s.data(), &h, sizeof h);
    std::memcpy(s.data() + sizeof h, &body, sizeof body);
    return s.append(more);
}
inline std::string pack(auto what, std::string_view text) {
    std::string s(sizeof(Head), '\0');
    Head h{static_cast<std::uint16_t>(what), static_cast<std::uint16_t>(text.size())};
    std::memcpy(s.data(), &h, sizeof h);
    return s.append(text);
}

struct Message { std::uint16_t what; std::string_view body; };
inline std::optional<Message> unpack(std::string_view packet) {
    Head h;
    if (packet.size() < sizeof h || packet.size() > longest) return {};
    std::memcpy(&h, packet.data(), sizeof h);
    if (h.size != packet.size() - sizeof h) return {};
    return Message{h.what, packet.substr(sizeof h)};
}
// The fixed part of a message; what is left of the body stays in it.
template <class T> std::optional<T> take(std::string_view &body) {
    if (body.size() < sizeof(T)) return {};
    T t;
    std::memcpy(&t, body.data(), sizeof t);
    body.remove_prefix(sizeof t);
    return t;
}

// Text from a page, made safe to draw: whole UTF-8 characters only, no control characters, none of
// the marks that turn the writing direction round, at most `most` bytes.
inline std::string plain(std::string_view s, std::size_t most) {
    std::string out;
    for (std::size_t i = 0; i < s.size();) {
        unsigned char c = s[i];
        int n = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
        if (!n || i + n > s.size()) { ++i; continue; }
        char32_t u = n == 1 ? c : c & (0x7F >> n);
        bool ok = true;
        for (int k = 1; k < n; ++k) {
            unsigned char d = s[i + k];
            ok = ok && (d & 0xC0) == 0x80;
            u = u << 6 | (d & 0x3F);
        }
        ok = ok && !(n == 3 && (u < 0x800 || (u >= 0xD800 && u < 0xE000))) && !(n == 4 && (u < 0x10000 || u > 0x10FFFF));
        if (!ok) { ++i; continue; }
        bool drop = u < 0x20 || (u >= 0x7F && u < 0xA0) || (u >= 0x200B && u <= 0x200F) || (u >= 0x2028 && u <= 0x202E) ||
                    (u >= 0x2066 && u <= 0x2069) || u == 0xFEFF || u == 0xAD;
        if (!drop) {
            if (out.size() + n > most) break;
            out.append(s.substr(i, n));
        }
        i += n;
    }
    return out;
}

// Display's side of the pictures: what may come, and when. Anything else ends the connection.
struct Gate {
    int width = 0, height = 0, old_width = 0, old_height = 0; // asked for, and what was asked before that
    std::uint32_t number = 0;                                 // of the last picture
    bool waiting = false;                                     // a picture is in the memory and not yet taken
    int on = 0;                                               // the sheet that picture is on
    struct { int width = 0, height = 0; } sheets[most_sheets + 1];

    // The chip reads what this describes: it must lie inside the memory that came with it.
    bool sheet(const Sheet &s, long long size) {
        if (!s.sheet || s.sheet > most_sheets || !s.width || !s.height || s.width > wide || s.height > high) return false;
        if (s.format != format_xr24 && s.format != format_ar24 && s.format != format_xb24 && s.format != format_ab24) return false;
        if (s.layout != layout_plain && s.layout != layout_mali) return false;
        long long line = (s.width + 15) / 16 * 16 * 4, lines = (s.height + 15) / 16 * 16;
        if (s.offset % 64 || s.row % 8 || s.row < line || s.row > 4 * row || s.offset > (1u << 20)) return false;
        if (s.layout == layout_mali && s.row != line) return false;
        if (size < s.offset + s.row * lines) return false;
        sheets[s.sheet] = {s.width, s.height};
        return true;
    }

    void ask(int w, int h) {
        old_width = width, old_height = height;
        width = w, height = h;
    }
    // The changed parts, or nothing: this browser breaks the rules. `stale`: right, but of the old size.
    std::optional<std::vector<Rect>> picture(std::string_view body, bool &stale) {
        auto p = take<Picture>(body);
        if (!p || waiting || p->number != number + 1 || !p->count || p->count > most_parts || body.size() != p->count * sizeof(Rect)) return {};
        if (p->sheet > most_sheets || (p->sheet && (sheets[p->sheet].width != p->width || sheets[p->sheet].height != p->height))) return {};
        on = p->sheet;
        stale = p->width != width || p->height != height;
        if (stale && (p->width != old_width || p->height != old_height)) return {};
        std::vector<Rect> parts(p->count);
        std::memcpy(parts.data(), body.data(), body.size());
        for (const Rect &r : parts)
            if (!r.w || !r.h || r.x + r.w > p->width || r.y + r.h > p->height) return {};
        number = p->number;
        waiting = true;
        return parts;
    }
};

// How many messages may come: `rate` a second, `burst` at once.
struct Purse {
    double rate = 200, burst = 200, left = 200, then = 0;
    bool spend(double now) {
        left = std::min(burst, left + (now - then) * rate);
        then = now;
        if (left < 1) return false;
        left -= 1;
        return true;
    }
};

} // namespace ox::web
