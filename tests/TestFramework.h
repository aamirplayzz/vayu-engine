#pragma once
// A tiny dependency-free unit-test framework.
//
//   TEST(Area_Name) { CHECK(x > 0); CHECK_EQ(a, b); CHECK_NEAR(f, 1.0f, 1e-5f); REQUIRE(ptr != nullptr); }
//
// CHECK* record a failure and carry on; REQUIRE records it and leaves the test. Run the executable
// with an optional substring filter:  vayu_tests Wav
#include <cmath>
#include <cstdio>
#include <cstring>
#include <exception>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

namespace vtest {

struct TestCase {
    const char* name;
    void (*fn)();
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}
inline int& failureCount() {
    static int n = 0;
    return n;
}
inline int& checkCount() {
    static int n = 0;
    return n;
}

struct Registrar {
    Registrar(const char* name, void (*fn)()) { registry().push_back({name, fn}); }
};

inline void fail(const char* file, int line, const std::string& message) {
    ++failureCount();
    std::fprintf(stderr, "    %s:%d: %s\n", file, line, message.c_str());
}

// ---- printing values in failure messages
template <class T>
std::string str(const T& value) {
    std::ostringstream out;
    out << value;
    return out.str();
}
inline std::string str(bool v) { return v ? "true" : "false"; }
inline std::string str(unsigned char v) { return std::to_string(static_cast<unsigned>(v)); }
inline std::string str(signed char v) { return std::to_string(static_cast<int>(v)); }
inline std::string str(const std::string& v) { return "\"" + v + "\""; }
inline std::string str(const char* v) { return v ? std::string("\"") + v + "\"" : "(null)"; }
inline std::string str(std::nullptr_t) { return "nullptr"; }

// ---- equality that is safe for mixed signed / unsigned integers
template <class A, class B>
bool equal(const A& a, const B& b) {
    if constexpr (std::is_integral_v<A> && std::is_integral_v<B> && !std::is_same_v<A, bool> &&
                  !std::is_same_v<B, bool>) {
        if constexpr (std::is_signed_v<A> == std::is_signed_v<B>) {
            return a == b;
        } else if constexpr (std::is_signed_v<A>) {
            return a >= 0 && static_cast<std::make_unsigned_t<A>>(a) == b;
        } else {
            return b >= 0 && a == static_cast<std::make_unsigned_t<B>>(b);
        }
    } else {
        return a == b;
    }
}

inline int runAll(int argc, char** argv) {
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int run = 0;
    int failed = 0;
    for (const TestCase& test : registry()) {
        if (filter && !std::strstr(test.name, filter)) continue;
        const int before = failureCount();
        std::printf("[ RUN  ] %s\n", test.name);
        std::fflush(stdout);
        try {
            test.fn();
        } catch (const std::exception& e) {
            fail(__FILE__, __LINE__, std::string("unexpected exception: ") + e.what());
        } catch (...) {
            fail(__FILE__, __LINE__, "unexpected exception");
        }
        ++run;
        if (failureCount() != before) {
            ++failed;
            std::printf("[ FAIL ] %s\n", test.name);
        } else {
            std::printf("[  OK  ] %s\n", test.name);
        }
    }
    std::printf("\n%d test(s) run, %d failed, %d check(s)\n", run, failed, checkCount());
    return failed == 0 ? 0 : 1;
}

}  // namespace vtest

#define VT_JOIN2(a, b) a##b
#define VT_JOIN(a, b) VT_JOIN2(a, b)

#define TEST(name)                                                                  \
    static void test_##name();                                                      \
    static ::vtest::Registrar VT_JOIN(vt_registrar_, __LINE__)(#name, &test_##name); \
    static void test_##name()

#define CHECK(cond)                                                          \
    do {                                                                     \
        ++::vtest::checkCount();                                             \
        if (!(cond)) ::vtest::fail(__FILE__, __LINE__, "CHECK(" #cond ")");  \
    } while (0)

#define REQUIRE(cond)                                                          \
    do {                                                                       \
        ++::vtest::checkCount();                                               \
        if (!(cond)) {                                                         \
            ::vtest::fail(__FILE__, __LINE__, "REQUIRE(" #cond ")");           \
            return;                                                            \
        }                                                                      \
    } while (0)

#define CHECK_EQ(a, b)                                                                              \
    do {                                                                                            \
        ++::vtest::checkCount();                                                                    \
        const auto& vt_a = (a);                                                                     \
        const auto& vt_b = (b);                                                                     \
        if (!::vtest::equal(vt_a, vt_b)) {                                                          \
            ::vtest::fail(__FILE__, __LINE__,                                                       \
                          std::string("CHECK_EQ(" #a ", " #b ") -> ") + ::vtest::str(vt_a) +        \
                              " vs " + ::vtest::str(vt_b));                                         \
        }                                                                                           \
    } while (0)

#define CHECK_NEAR(a, b, eps)                                                                       \
    do {                                                                                            \
        ++::vtest::checkCount();                                                                    \
        const double vt_a = static_cast<double>(a);                                                 \
        const double vt_b = static_cast<double>(b);                                                 \
        if (!(std::fabs(vt_a - vt_b) <= static_cast<double>(eps))) {                                \
            ::vtest::fail(__FILE__, __LINE__,                                                       \
                          std::string("CHECK_NEAR(" #a ", " #b ") -> ") + std::to_string(vt_a) +    \
                              " vs " + std::to_string(vt_b));                                       \
        }                                                                                           \
    } while (0)
