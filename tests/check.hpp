#pragma once
// CHECK keeps going after a failure, so one run shows everything that is wrong. main() ends with: return
// checks_failed();
#include <cstdio>
#include <sstream>
#include <string>

inline int check_failures = 0;

#define CHECK(condition) check_that((condition), #condition, __FILE__, __LINE__)
#define CHECK_EQ(got, want) check_equal((got), (want), #got, __FILE__, __LINE__)

inline bool check_that(bool ok, const char* text, const char* file, int line) {
    if (!ok) {
        ++check_failures;
        std::fprintf(stderr, "%s:%d: not true: %s\n", file, line, text);
    }
    return ok;
}

template <class A, class B>
bool check_equal(const A& got, const B& want, const char* text, const char* file, int line) {
    if (got == want) return true;
    ++check_failures;
    std::ostringstream o;
    o << text << " is " << got << ", not " << want;
    std::fprintf(stderr, "%s:%d: %s\n", file, line, o.str().c_str());
    return false;
}

inline int checks_failed() {
    if (check_failures) std::fprintf(stderr, "%d failed\n", check_failures);
    return check_failures ? 1 : 0;
}
