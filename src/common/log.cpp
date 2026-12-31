#include "log.hpp"

#include <cstdio>

namespace ox {
static void line(int priority, const std::string& text) {
    std::fprintf(stderr, "<%d>%s\n", priority, text.c_str());
}
void log_error(const std::string& text) {
    line(3, text);
}
void log_warning(const std::string& text) {
    line(4, text);
}
void log_info(const std::string& text) {
    line(6, text);
}
}  // namespace ox
