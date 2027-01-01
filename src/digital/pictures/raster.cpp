#include "raster.hpp"

#include <jpeglib.h>
#include <png.h>
#include <zlib.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <csetjmp>
#include <stdexcept>
#include <utility>

namespace ox::digital {
namespace {
constexpr int64_t most_dots = 20'000'000;
constexpr int longest_side = 1 << 16;

[[noreturn]] void png_failed(png_structp, png_const_charp why) {
    throw std::runtime_error(why);
}
void png_warned(png_structp, png_const_charp) {}

struct PngWriter {
    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, png_failed, png_warned);
    png_infop info = png ? png_create_info_struct(png) : nullptr;
    ~PngWriter() { png_destroy_write_struct(&png, &info); }
};

struct PngReader {
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, png_failed, png_warned);
    png_infop info = png ? png_create_info_struct(png) : nullptr;
    ~PngReader() { png_destroy_read_struct(&png, &info, nullptr); }
};

bool sensible(int64_t w, int64_t h) {
    return w > 0 && h > 0 && w <= longest_side && h <= longest_side && w * h <= most_dots;
}

// ---- The chunks of a PNG: https://www.w3.org/TR/png-3/#5Chunk-layout

constexpr std::string_view signature = "\x89PNG\r\n\x1a\n";

struct Chunk {
    std::string_view whole, kind, bytes;
};

uint32_t number_at(std::string_view bytes, size_t at) {
    uint32_t out = 0;
    for (size_t i = 0; i < 4; ++i) out = out << 8 | static_cast<uint8_t>(bytes[at + i]);
    return out;
}

std::string bytes_of(uint32_t number) {
    std::string out;
    for (const int shift : {24, 16, 8, 0}) out += static_cast<char>(number >> shift);
    return out;
}

// Those that are there whole.
std::vector<Chunk> chunks_of(std::string_view file) {
    std::vector<Chunk> out;
    if (!file.starts_with(signature)) return out;
    for (size_t at = signature.size(); at + 12 <= file.size();) {
        const size_t size = number_at(file, at);
        if (size > file.size() - at - 12) break;
        out.push_back({file.substr(at, size + 12), file.substr(at + 4, 4), file.substr(at + 8, size)});
        at += size + 12;
    }
    return out;
}

// Not packed, in no particular language, and the keyword isn't translated.
std::string text_chunk(const std::string& keyword, const std::string& text) {
    if (text.empty()) return "";
    const std::string bytes = "iTXt" + keyword + std::string(5, '\0') + text;
    const auto sum = crc32(0, reinterpret_cast<const Bytef*>(bytes.data()), static_cast<uInt>(bytes.size()));
    return bytes_of(static_cast<uint32_t>(bytes.size() - 4)) + bytes + bytes_of(static_cast<uint32_t>(sum));
}

std::pair<std::string, std::string> text_of(const Chunk& c) {
    const size_t end = c.bytes.find('\0');
    if (c.kind != "iTXt" || end == std::string_view::npos || c.bytes.size() < end + 5) return {};
    return {std::string(c.bytes.substr(0, end)), std::string(c.bytes.substr(end + 5))};
}

// ---- Reading

struct Source {
    std::string_view left;
};

void read_png(png_structp png, png_bytep to, size_t n) {
    auto& source = *static_cast<Source*>(png_get_io_ptr(png));
    if (n > source.left.size()) png_error(png, "It ends too early.");
    std::copy_n(source.left.data(), n, reinterpret_cast<char*>(to));
    source.left.remove_prefix(n);
}

Raster from_png(std::string_view file) {
    PngReader r;
    if (!r.info) throw std::bad_alloc();
    Source source{file};
    png_set_read_fn(r.png, &source, read_png);
    png_set_user_limits(r.png, longest_side, longest_side);
    png_set_chunk_malloc_max(r.png, 1 << 20);
    png_read_info(r.png, r.info);
    if (!sensible(png_get_image_width(r.png, r.info), png_get_image_height(r.png, r.info)))
        throw std::runtime_error("It's too big.");
    png_set_expand(r.png);
    png_set_scale_16(r.png);
    png_set_gray_to_rgb(r.png);
    png_color_16 white{0, 255, 255, 255, 255};
    png_set_background(r.png, &white, PNG_BACKGROUND_GAMMA_SCREEN, 0, 1);
    const int passes = png_set_interlace_handling(r.png);
    png_read_update_info(r.png, r.info);

    Raster out(static_cast<int>(png_get_image_width(r.png, r.info)),
               static_cast<int>(png_get_image_height(r.png, r.info)));
    if (png_get_rowbytes(r.png, r.info) != static_cast<size_t>(out.w) * 3)
        throw std::runtime_error("It has other colours than it says.");
    for (int pass = 0; pass < passes; ++pass)
        for (int y = 0; y < out.h; ++y) png_read_row(r.png, out.at(0, y), nullptr);
    return out;
}

// libjpeg is C, so it leaves by a jump. Nothing with a destructor may be made between setjmp and there.
struct JpegErrors {
    jpeg_error_mgr base;
    jmp_buf out;
};

void jpeg_failed(j_common_ptr jpeg) {
    longjmp(reinterpret_cast<JpegErrors*>(jpeg->err)->out, 1);
}
void jpeg_warned(j_common_ptr, int) {}

// Usual ones have ten passes at most. With a hundred thousand, which fit in a small file, one would keep the
// radio busy for hours.
constexpr int most_passes = 100;
void jpeg_goes_on(j_common_ptr jpeg) {
    if (reinterpret_cast<j_decompress_ptr>(jpeg)->input_scan_number > most_passes) jpeg_failed(jpeg);
}

bool jpeg_into(jpeg_decompress_struct& jpeg, std::string_view file, int enough, Raster& out) {
    jpeg_mem_src(&jpeg, reinterpret_cast<const unsigned char*>(file.data()), file.size());
    if (jpeg_read_header(&jpeg, TRUE) != JPEG_HEADER_OK || !sensible(jpeg.image_width, jpeg.image_height))
        return false;
    jpeg.out_color_space = JCS_RGB;
    jpeg.scale_denom = 1;
    while (jpeg.scale_denom < 8 && std::max(jpeg.image_width, jpeg.image_height) / (jpeg.scale_denom * 2) >=
                                       static_cast<JDIMENSION>(enough))
        jpeg.scale_denom *= 2;
    jpeg_start_decompress(&jpeg);
    if (jpeg.output_components != 3) return false;
    out = Raster(static_cast<int>(jpeg.output_width), static_cast<int>(jpeg.output_height));
    while (jpeg.output_scanline < jpeg.output_height) {
        JSAMPROW row = out.at(0, static_cast<int>(jpeg.output_scanline));
        jpeg_read_scanlines(&jpeg, &row, 1);
    }
    return true;
}

std::optional<Raster> from_jpeg(std::string_view file, int enough) {
    jpeg_decompress_struct jpeg{};
    JpegErrors errors{};
    jpeg_progress_mgr progress{};
    progress.progress_monitor = jpeg_goes_on;
    jpeg.err = jpeg_std_error(&errors.base);
    errors.base.error_exit = jpeg_failed;
    errors.base.emit_message = jpeg_warned;
    Raster out;
    bool good = false;
    if (setjmp(errors.out) == 0) {
        jpeg_create_decompress(&jpeg);
        jpeg.mem->max_memory_to_use = 64 << 20;
        jpeg.progress = &progress;
        good = jpeg_into(jpeg, file, enough, out);
    } else {
        good = false;
    }
    jpeg_destroy_decompress(&jpeg);
    if (!good) return {};
    return out;
}

// ---- Another size

// Each new dot is the mean of the area it stands for. from..from + size is the part of the old side.
struct Share {
    int first = 0;
    std::vector<float> parts;
};

std::vector<Share> shares(double from, double size, int whole, int n) {
    std::vector<Share> out(static_cast<size_t>(n));
    const double step = size / n;
    for (int i = 0; i < n; ++i) {
        // At least one old dot wide, so a small picture becomes smooth and not blocks.
        const double middle = from + (i + 0.5) * step, half = std::max(step, 1.0) / 2;
        const double low = std::clamp(middle - half, 0.0, static_cast<double>(whole));
        const double high = std::clamp(middle + half, 0.0, static_cast<double>(whole));
        Share& s = out[static_cast<size_t>(i)];
        s.first = std::min(static_cast<int>(low), whole - 1);
        double sum = 0;
        for (int k = s.first; k < whole && k < high; ++k) {
            const double part = std::min(high, k + 1.0) - std::max(low, static_cast<double>(k));
            s.parts.push_back(static_cast<float>(part));
            sum += part;
        }
        if (sum <= 0) s.parts.assign(1, 1), sum = 1;
        for (float& p : s.parts) p = static_cast<float>(p / sum);
    }
    return out;
}

Raster scaled(const Raster& in, double x, double y, double across, double down, int w, int h) {
    Raster out(w, h, in.colours);
    const auto columns = shares(x, across, in.w, w), rows = shares(y, down, in.h, h);
    const auto each = static_cast<size_t>(in.colours);
    std::vector<float> line(static_cast<size_t>(w) * each);
    for (int to = 0; to < h; ++to) {
        std::fill(line.begin(), line.end(), 0.0f);
        const Share& s = rows[static_cast<size_t>(to)];
        for (size_t r = 0; r < s.parts.size(); ++r)
            for (int col = 0; col < w; ++col) {
                const Share& c = columns[static_cast<size_t>(col)];
                const uint8_t* dot = in.at(c.first, s.first + static_cast<int>(r));
                float* sum = &line[static_cast<size_t>(col) * each];
                for (const float part : c.parts)
                    for (size_t k = 0; k < each; ++k) sum[k] += s.parts[r] * part * *dot++;
            }
        std::transform(line.begin(), line.end(), out.at(0, to),
                       [](float v) { return static_cast<uint8_t>(std::clamp(v + 0.5f, 0.0f, 255.0f)); });
    }
    return out;
}
}  // namespace

Raster::Raster(int width, int height, int each)
    : w(width), h(height), colours(each), dots(static_cast<size_t>(width) * height * each) {}

uint8_t* Raster::at(int x, int y) {
    return dots.data() + (static_cast<size_t>(y) * w + x) * colours;
}
const uint8_t* Raster::at(int x, int y) const {
    return dots.data() + (static_cast<size_t>(y) * w + x) * colours;
}

std::string png_of(const Raster& picture, const Texts& texts, Squeeze how) {
    PngWriter p;
    if (!p.info) throw std::bad_alloc();
    std::string out;
    png_set_write_fn(
        p.png, &out,
        [](png_structp png, png_bytep bytes, size_t n) {
            static_cast<std::string*>(png_get_io_ptr(png))->append(reinterpret_cast<const char*>(bytes), n);
        },
        nullptr);
    png_set_compression_level(p.png, how == Squeeze::quickly ? 1 : 6);
    png_set_IHDR(p.png, p.info, static_cast<png_uint_32>(picture.w), static_cast<png_uint_32>(picture.h), 8,
                 picture.colours == 1 ? PNG_COLOR_TYPE_GRAY : PNG_COLOR_TYPE_RGB, PNG_INTERLACE_NONE,
                 PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_write_info(p.png, p.info);
    for (int y = 0; y < picture.h; ++y) png_write_row(p.png, picture.at(0, y));
    png_write_end(p.png, nullptr);
    return texts.empty() ? out : with_texts(out, texts);
}

std::optional<Texts> texts_in(std::string_view png) {
    if (!png.starts_with(signature)) return {};
    Texts out;
    for (const Chunk& c : chunks_of(png))
        if (auto [keyword, text] = text_of(c); !keyword.empty()) out[keyword] = text;
    return out;
}

std::string with_texts(std::string_view png, const Texts& texts) {
    const auto chunks = chunks_of(png);
    if (chunks.empty() || chunks[0].kind != "IHDR") throw std::runtime_error("It isn't a PNG.");
    std::string out(signature);
    for (const Chunk& c : chunks) {
        if (c.kind != "iTXt") out += c.whole;
        if (c.kind != "IHDR") continue;
        for (const auto& [keyword, text] : texts) out += text_chunk(keyword, text);
    }
    return out;
}

std::optional<Raster> picture_in(std::string_view file, int enough) {
    try {
        if (file.starts_with(signature)) return from_png(file);
        if (file.starts_with("\xff\xd8\xff")) return from_jpeg(file, enough);
    } catch (const std::exception&) {
        // Damaged: the same as no picture.
    }
    return {};
}

Raster filling(const Raster& picture, int w, int h) {
    const double scale = std::min(static_cast<double>(picture.w) / w, static_cast<double>(picture.h) / h);
    const double across = w * scale, down = h * scale;
    return scaled(picture, (picture.w - across) / 2, (picture.h - down) / 2, across, down, w, h);
}

Raster at_most(const Raster& picture, int longer) {
    const int side = std::max(picture.w, picture.h);
    if (side <= longer) return picture;
    const double scale = static_cast<double>(longer) / side;
    const auto size = [&](int now) { return std::max(1, static_cast<int>(std::lround(now * scale))); };
    return scaled(picture, 0, 0, picture.w, picture.h, size(picture.w), size(picture.h));
}
}  // namespace ox::digital
