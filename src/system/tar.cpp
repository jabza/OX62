#include "tar.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ox::system {
namespace {
constexpr size_t block = 512, name_size = 100;

size_t checksum(const char* head) {
    size_t sum = 0;
    for (size_t i = 0; i < block; ++i) sum += i >= 148 && i < 156 ? ' ' : static_cast<unsigned char>(head[i]);
    return sum;
}

// A number in base 8 with only numbers before its end, or more than any file has.
size_t octal(const char* text, size_t size) {
    const std::string s(text, strnlen(text, size));
    char* end;
    const size_t n = std::strtoul(s.c_str(), &end, 8);
    while (*end == ' ') ++end;
    return s.empty() || *end || s[0] == '-' ? std::string::npos : n;
}
}  // namespace

std::string make_tar(const std::vector<TarFile>& files) {
    std::string out;
    for (const auto& [name, content] : files) {
        char head[block] = {};
        std::snprintf(head, name_size, "%s", name.c_str());
        std::snprintf(head + 100, 8, "%07o", 0600);
        std::snprintf(head + 108, 8, "%07o", 0);
        std::snprintf(head + 116, 8, "%07o", 0);
        std::snprintf(head + 124, 12, "%011zo", content.size());
        std::snprintf(head + 136, 12, "%011o", 0);
        head[156] = '0';
        std::memcpy(head + 257, "ustar\00000", 8);
        std::snprintf(head + 148, 8, "%06zo", checksum(head));
        head[155] = ' ';
        out.append(head, block);
        out += content;
        out.resize((out.size() + block - 1) / block * block);
    }
    out.append(2 * block, '\0');
    return out;
}

std::vector<TarFile> read_tar(const std::string& tar, bool first_only) {
    std::vector<TarFile> out;
    for (size_t at = 0; at + block <= tar.size();) {
        const char* head = tar.data() + at;
        if (std::all_of(head, head + block, [](char c) { return c == 0; })) return out;
        const size_t size = octal(head + 124, 12);
        at += block;
        if (std::memcmp(head + 257, "ustar", 5) || octal(head + 148, 8) != checksum(head) ||
            head[156] != '0' || size > tar.size() - at)
            return {};
        out.emplace_back(std::string(head, strnlen(head, name_size)), tar.substr(at, size));
        if (first_only) return out;
        at += (size + block - 1) / block * block;
    }
    return {};  // cut off before its end
}
}  // namespace ox::system
