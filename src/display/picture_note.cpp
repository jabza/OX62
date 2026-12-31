#include "picture_note.hpp"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>

namespace ox {
// A PNG is its 8 bytes of name and then one chunk after another: how long, what, the bytes, and a sum. Texts
// are iTXt chunks: https://www.w3.org/TR/png-3/#11iTXt
constexpr std::string_view signature = "\x89PNG\r\n\x1a\n";
constexpr const char *title = "Title", *description = "Description";

static uint32_t number_at(std::string_view bytes, size_t at) {
    uint32_t out = 0;
    for (size_t i = 0; i < 4; ++i) out = out << 8 | uint8_t(bytes[at + i]);
    return out;
}
static std::string number_as_bytes(uint32_t number) {
    return {char(number >> 24), char(number >> 16), char(number >> 8), char(number)};
}

static uint32_t sum_of(std::string_view bytes) {
    uint32_t sum = 0xffffffff;
    for (const char byte : bytes) {
        sum ^= uint8_t(byte);
        for (int bit = 0; bit < 8; ++bit) sum = sum >> 1 ^ (sum & 1 ? 0xedb88320 : 0);
    }
    return ~sum;
}

static std::string chunk(const std::string& kind, const std::string& bytes) {
    return number_as_bytes(uint32_t(bytes.size())) + kind + bytes + number_as_bytes(sum_of(kind + bytes));
}
static std::string text_chunk(const char* keyword, const std::string& text) {
    if (text.empty()) return "";
    // Not packed, in no particular language, and the keyword isn't translated.
    return chunk("iTXt", std::string(keyword) + std::string(5, '\0') + text);
}

struct Part {
    size_t from, size;  // of the whole chunk
    std::string_view kind, bytes;
};
// The chunks that are there whole.
static std::vector<Part> parts_of(std::string_view file) {
    std::vector<Part> out;
    if (!file.starts_with(signature)) return out;
    for (size_t at = signature.size(); at + 12 <= file.size();) {
        const size_t size = number_at(file, at);
        if (size > file.size() - at - 12) break;
        out.push_back({at, size + 12, file.substr(at + 4, 4), file.substr(at + 8, size)});
        at += size + 12;
    }
    return out;
}

static bool is_text(const Part& part, const char* keyword) {
    return part.kind == "iTXt" && part.bytes.starts_with(std::string(keyword) + '\0');
}
static std::string text_in(const Part& part, const char* keyword) {
    const size_t before = std::string_view(keyword).size() + 5;
    return part.bytes.size() > before ? std::string(part.bytes.substr(before)) : "";
}

PictureNote read_note(const std::string& path) {
    // They stand at the beginning, so the picture itself needn't be read.
    std::string file(4096, '\0');
    std::ifstream in(path, std::ios::binary);
    in.read(file.data(), std::ssize(file));
    file.resize(size_t(in.gcount()));
    PictureNote out;
    for (const auto& part : parts_of(file)) {
        if (is_text(part, title)) out.name = text_in(part, title);
        if (is_text(part, description)) out.note = text_in(part, description);
    }
    return out;
}

void write_note(const std::string& path, const PictureNote& note) {
    std::ifstream in(path, std::ios::binary);
    const std::string file{std::istreambuf_iterator<char>(in), {}};
    const auto parts = parts_of(file);
    if (parts.empty() || parts[0].kind != "IHDR") throw std::runtime_error("Not a PNG: " + path);
    std::string out(signature);
    for (const auto& part : parts) {
        if (is_text(part, title) || is_text(part, description)) continue;
        out += file.substr(part.from, part.size);
        if (part.kind == "IHDR") out += text_chunk(title, note.name) + text_chunk(description, note.note);
    }
    const std::string half = path + ".new";
    std::ofstream to(half, std::ios::binary);
    to.write(out.data(), std::ssize(out));
    to.close();
    if (!to) {
        std::error_code none;
        std::filesystem::remove(half, none);
        throw std::runtime_error("Can't write " + half);
    }
    std::filesystem::rename(half, path);
}
}  // namespace ox
