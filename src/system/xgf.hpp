#pragma once
// Finds the chip's firmware in the big file on Xiegu's website while that is still coming in: a zip with a
// picture of a whole card in it, with a disk in that, with a tar file in that, with the firmware in that.
//
// Everything in it is somebody else's, so nothing counts until the firmware's size and checksum are right.
#include <zlib.h>

#include <memory>
#include <string>
#include <vector>

namespace ox::system {
std::string sha256(const std::string& bytes);  // in hexadecimal

class XgfFinder {
public:
    XgfFinder(size_t bytes, std::string checksum) : bytes_(bytes), checksum_(std::move(checksum)) {}
    ~XgfFinder();
    XgfFinder(const XgfFinder&) = delete;
    XgfFinder& operator=(const XgfFinder&) = delete;

    // Takes the next piece of the zip. False: there's no need for more, as it's found or can't be.
    bool take(const char* data, size_t size);
    // The firmware, once it's found and right.
    const std::string& found() const { return found_; }

private:
    bool begin(const char*& data, size_t& size);
    void look(const char* data, size_t size);
    void sector();

    const size_t bytes_;
    const std::string checksum_;
    std::string head_;    // of the zip, until its first file begins
    std::string sector_;  // of what's in it: tar files are made of pieces of 512 bytes
    std::string file_, found_;
    size_t missing_ = 0;  // of a firmware file that has begun
    std::unique_ptr<z_stream> z_;
    std::vector<char> unpacked_;
};
}  // namespace ox::system
