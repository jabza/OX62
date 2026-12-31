#include "xgf.hpp"

#include <openssl/evp.h>

#include <algorithm>
#include <cstdlib>

namespace ox::system {
namespace {
constexpr size_t sector_size = 512;
constexpr const char* folder = "./usr/firmware/";

// Of a file that starts here in a tar file, if it's the kind we want; or 0.
size_t firmware_size(const std::string& sector) {
    const std::string name(sector.c_str(), std::min(sector.find('\0'), size_t(100)));
    if (sector.compare(257, 5, "ustar") || !name.starts_with(folder) || !name.ends_with(".xgf")) return 0;
    return std::strtoul(sector.substr(124, 11).c_str(), nullptr, 8);
}
}  // namespace

std::string sha256(const std::string& bytes) {
    unsigned char digest[32];
    unsigned size = 0;
    if (!EVP_Digest(bytes.data(), bytes.size(), digest, &size, EVP_sha256(), nullptr)) return "";
    std::string out;
    for (const unsigned char c : digest) out += "0123456789abcdef"[c >> 4], out += "0123456789abcdef"[c & 15];
    return out;
}

XgfFinder::~XgfFinder() {
    if (z_) inflateEnd(z_.get());
}

// Leaves out the zip's own beginning. True once there is a compressed file to read.
bool XgfFinder::begin(const char*& data, size_t& size) {
    constexpr size_t fixed = 30;
    const auto two = [this](size_t at) {
        return size_t(uint8_t(head_[at])) | size_t(uint8_t(head_[at + 1])) << 8;
    };
    // How long it is says the fixed part of it: the lengths of a name and of something extra.
    const auto wanted = [&] { return head_.size() < fixed ? fixed : fixed + two(26) + two(28); };
    while (size && head_.size() < wanted()) head_ += *data++, --size;
    if (head_.size() < wanted()) return false;
    z_ = std::make_unique<z_stream>();
    inflateInit2(z_.get(), -MAX_WBITS);
    return true;
}

bool XgfFinder::take(const char* data, size_t size) {
    if (!z_ && !begin(data, size)) return true;
    if (head_.compare(0, 4, "PK\3\4") || head_[8] != 8) return false;
    unpacked_.resize(256 * 1024);
    z_->next_in = reinterpret_cast<Bytef*>(const_cast<char*>(data));
    z_->avail_in = uInt(size);
    int r = Z_OK;
    while (r == Z_OK && found_.empty()) {
        z_->next_out = reinterpret_cast<Bytef*>(unpacked_.data());
        z_->avail_out = uInt(unpacked_.size());
        r = inflate(z_.get(), Z_NO_FLUSH);
        look(unpacked_.data(), unpacked_.size() - z_->avail_out);
        if (z_->avail_in == 0 && z_->avail_out) break;
    }
    return found_.empty() && (r == Z_OK || r == Z_BUF_ERROR);
}

void XgfFinder::look(const char* data, size_t size) {
    while (size && found_.empty()) {
        const size_t n = std::min(size, sector_size - sector_.size());
        sector_.append(data, n);
        data += n, size -= n;
        if (sector_.size() == sector_size) sector(), sector_.clear();
    }
}

void XgfFinder::sector() {
    if (!missing_) {
        if (firmware_size(sector_) == bytes_) missing_ = bytes_, file_.clear();
        return;
    }
    const size_t n = std::min(missing_, sector_size);
    file_.append(sector_, 0, n);
    missing_ -= n;
    if (!missing_ && sha256(file_) == checksum_) found_ = std::move(file_);
}
}  // namespace ox::system
