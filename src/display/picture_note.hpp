#pragma once
// A name and a note for a picture, kept in the PNG file itself, so that they go along wherever it goes.
#include <string>

namespace ox {
struct PictureNote {
    std::string name, note;
};
// Nothing in it when the file has none, or isn't a PNG.
PictureNote read_note(const std::string& path);
// Throws when the file can't be read or written. It's either the old one or the new one, never half of each.
void write_note(const std::string& path, const PictureNote& note);
}  // namespace ox
