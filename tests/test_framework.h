#pragma once

// Minimal self-registering test framework, to avoid external dependencies.

#include <iostream>
#include <vector>

namespace testing {

struct TestCase {
    const char* name;
    void (*fn)();
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> r;
    return r;
}

inline int& failures() {
    static int f = 0;
    return f;
}

struct Registrar {
    Registrar(const char* name, void (*fn)()) { registry().push_back({name, fn}); }
};

}  // namespace testing

#define TEST(name)                                                    \
    static void name();                                               \
    static testing::Registrar registrar_##name(#name, name);          \
    static void name()

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            ++testing::failures();                                               \
            std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK failed: " #cond \
                      << '\n';                                                   \
        }                                                                        \
    } while (0)

#define CHECK_EQ(a, b)                                                             \
    do {                                                                           \
        auto va_ = (a);                                                            \
        auto vb_ = (b);                                                            \
        if (!(va_ == vb_)) {                                                       \
            ++testing::failures();                                                 \
            std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK_EQ failed: " #a   \
                      << " == " #b " (" << va_ << " vs " << vb_ << ")\n";         \
        }                                                                          \
    } while (0)
