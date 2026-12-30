// The tests' one tool: CHECK names each failed condition and counts it, and RESULT ends main with the count.
#pragma once
#include <cmath>
#include <cstdio>

namespace vh::test {

inline int failures = 0;

}  // namespace vh::test

#define CHECK(cond)                                                                \
    do {                                                                           \
        if (!(cond)) {                                                             \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            vh::test::failures++;                                                  \
        }                                                                          \
    } while (0)

#define CHECK_NEAR(a, b, eps) CHECK(std::fabs(static_cast<double>(a) - static_cast<double>(b)) <= (eps))

#define RESULT()                                                                   \
    do {                                                                           \
        if (vh::test::failures) std::fprintf(stderr, "%d failed\n", vh::test::failures); \
        return vh::test::failures ? 1 : 0;                                         \
    } while (0)
