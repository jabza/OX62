#pragma once
#include <string>

namespace ox::system {
// A place outside OX62's own folders, like /sys or /etc. The tests put them all under another folder.
std::string place(const std::string& path);

// The whole file, or nothing if it can't be read.
std::string read_file(const std::string& path);
// The same without the line end that files in /sys and /etc finish with.
std::string read_line(const std::string& path);
// All of it or none of it, also when the power is cut halfway. It belongs to root, or to the service that it
// is for. Never through a link.
void write_file(const std::string& path, const std::string& text, unsigned mode, const char* owner = nullptr);

// Into one of the kernel's own files, which only take a plain write. False when it says no.
bool tell_kernel(const std::string& path, const std::string& text);

// For passwords that a person types: no letters or numbers that look alike.
inline constexpr const char* easy_letters = "abcdefghjkmnpqrstuvwxyz23456789";
// size of these letters, at random.
std::string random_word(size_t size, const std::string& letters = easy_letters);
}  // namespace ox::system
