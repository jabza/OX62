// What the sites want a question to look like, and what is to be read on a page of theirs.
#include <random>

#include "../hostile.hpp"
#include "site.hpp"

namespace ox::online::logbook {
std::string url_encoded(const std::string& text) {
    std::string out;
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' ||
            c == '.' || c == '_' || c == '~') {
            out += c;
        } else {
            const char* digits = "0123456789ABCDEF";
            out += '%';
            out += digits[byte >> 4];
            out += digits[byte & 15];
        }
    }
    return out;
}

std::string form(const Fields& fields) {
    std::string out;
    for (const auto& [name, value] : fields)
        out += (out.empty() ? "" : "&") + name + "=" + url_encoded(value);
    return out;
}

Upload upload(const Fields& fields, const std::string& field, const std::string& file_name,
              const std::string& file) {
    // What stands between the parts must not be in any of them.
    std::random_device random;
    std::string between = "OX62-";
    for (int i = 0; i < 4; ++i) between += std::to_string(random());
    const auto part = [&](const std::string& name) {
        return "--" + between + "\r\nContent-Disposition: form-data; name=\"" + name + "\"";
    };
    std::string body;
    for (const auto& [name, value] : fields) body += part(name) + "\r\n\r\n" + value + "\r\n";
    body +=
        part(field) + "; filename=\"" + file_name + "\"\r\nContent-Type: application/octet-stream\r\n\r\n";
    return {"multipart/form-data; boundary=" + between, body + file + "\r\n--" + between + "--\r\n"};
}

std::string words_of(const std::string& html) {
    std::string out;
    for (size_t at = 0; at < html.size();) {
        if (html[at] == '<') {
            const size_t end = html.find('>', at);
            out += ' ';
            if (end == std::string::npos) break;
            at = end + 1;
        } else {
            out += html[at++];
        }
    }
    return clean(out, 20'000);
}
}  // namespace ox::online::logbook
