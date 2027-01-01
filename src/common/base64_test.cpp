#include "base64.hpp"

#include <random>

#include "check.hpp"

int main() {
    using namespace ox;
    // The ones in RFC 4648.
    const std::pair<const char*, const char*> known[] = {
        {"", ""},        {"f", "Zg=="},        {"fo", "Zm8="},
        {"foo", "Zm9v"}, {"foob", "Zm9vYg=="}, {"foobar", "Zm9vYmFy"}};
    for (const auto& [bytes, text] : known) {
        CHECK_EQ(base64(bytes), text);
        CHECK_EQ(from_base64(text).value_or("?"), bytes);
    }
    std::mt19937 random(62);
    for (size_t n = 0; n < 300; ++n) {
        std::string bytes(n, 0);
        for (char& c : bytes) c = static_cast<char>(random());
        const std::string text = base64(bytes);
        CHECK(from_base64(text) == bytes);
        CHECK(from_base64("\r\n " + text.substr(0, n / 2) + "\n" + text.substr(n / 2)) == bytes);
    }
    for (const char* wrong : {"Z", "Zg", "Zg=", "Zg===", "====", "=", "Zm=v", "Zg==Zg==", "Zm9_",
                              "Zm9v\xc3\xa9"
                              "AA"})
        check_that(!from_base64(wrong), wrong, __FILE__, __LINE__);
    return checks_failed();
}
