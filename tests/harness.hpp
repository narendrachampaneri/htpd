// The test harness: a few macros and a list of functions. Every file of tests includes it; main() is in test_main.cpp.
#pragma once

#include <cstdio>
#include <sstream>
#include <vector>

#ifndef HTPD_TEST_DATA
#define HTPD_TEST_DATA "tests/data"
#endif

struct TestCase {
    const char* name;
    void (*run)();
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

inline int g_failures = 0;

struct Registrar {
    Registrar(const char* name, void (*run)()) { registry().push_back({name, run}); }
};

template <class A, class B>
void check_equal(const A& a, const B& b, const char* expr, const char* file, int line) {
    if (a == b) return;
    std::ostringstream os;
    os << file << ':' << line << ": " << expr << "\n    left:  " << a << "\n    right: " << b << '\n';
    std::fputs(os.str().c_str(), stderr);
    ++g_failures;
}

#define TEST(name)                                   \
    void name();                                     \
    const Registrar registrar_##name(#name, name);   \
    void name()

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::fprintf(stderr, "%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #cond); \
            ++g_failures;                                                    \
        }                                                                    \
    } while (false)

#define CHECK_EQ(a, b) check_equal((a), (b), #a " == " #b, __FILE__, __LINE__)

// Like CHECK, but leaves the test when it fails (use before indexing).
#define REQUIRE(cond)                                                          \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::fprintf(stderr, "%s:%d: REQUIRE(%s)\n", __FILE__, __LINE__, #cond); \
            ++g_failures;                                                      \
            return;                                                            \
        }                                                                      \
    } while (false)
