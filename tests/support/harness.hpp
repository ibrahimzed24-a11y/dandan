// A tiny test harness.
//
// Deliberately not Catch2 or GoogleTest: the blueprint forbids unvetted
// dependencies and asks for a license audit of everything shipped. This harness
// is ~150 lines, has no dependencies, reports suite/test names, counts failures
// and can filter by suite, which is all the QA plan needs from a runner.
#pragma once

#include <cstdio>
#include <string>
#include <type_traits>
#include <vector>

namespace genesis_test {

struct TestCase {
    const char* suite;
    const char* name;
    void (*fn)();
};

std::vector<TestCase>& registry();
void register_test(const char* suite, const char* name, void (*fn)());

struct Failure {
    std::string message;
};

[[noreturn]] void fail(const char* file, int line, const std::string& message);

template <typename T>
std::string show(const T& value) {
    if constexpr (std::is_same_v<T, std::string>) {
        return value;
    } else if constexpr (std::is_same_v<T, const char*>) {
        return std::string(value);
    } else if constexpr (std::is_same_v<T, bool>) {
        return value ? "true" : "false";
    } else if constexpr (std::is_arithmetic_v<T>) {
        return std::to_string(value);
    } else {
        return "<value>";
    }
}

int run_all(int argc, char** argv);

}  // namespace genesis_test

#define GENESIS_TEST_CONCAT_INNER(a, b) a##b
#define GENESIS_TEST_CONCAT(a, b) GENESIS_TEST_CONCAT_INNER(a, b)

#define TEST(suite_name, test_name)                                                          \
    static void suite_name##_##test_name##_body();                                           \
    namespace {                                                                              \
    const bool GENESIS_TEST_CONCAT(suite_name##_##test_name, _registered) = [] {             \
        ::genesis_test::register_test(#suite_name, #test_name, &suite_name##_##test_name##_body); \
        return true;                                                                         \
    }();                                                                                     \
    }                                                                                        \
    static void suite_name##_##test_name##_body()

#define CHECK(condition)                                                                     \
    do {                                                                                     \
        if (!(condition)) {                                                                  \
            ::genesis_test::fail(__FILE__, __LINE__, "CHECK failed: " #condition);            \
        }                                                                                    \
    } while (false)

#define CHECK_EQ(actual, expected)                                                           \
    do {                                                                                     \
        const auto genesis_actual = (actual);                                                \
        const auto genesis_expected = (expected);                                            \
        if (!(genesis_actual == genesis_expected)) {                                         \
            ::genesis_test::fail(__FILE__, __LINE__,                                         \
                                 "CHECK_EQ failed: " #actual " == " #expected " (got " +      \
                                     ::genesis_test::show(genesis_actual) + ", expected " +   \
                                     ::genesis_test::show(genesis_expected) + ")");           \
        }                                                                                    \
    } while (false)

#define CHECK_NEAR(actual, expected, tolerance)                                              \
    do {                                                                                     \
        const double genesis_actual = static_cast<double>(actual);                            \
        const double genesis_expected = static_cast<double>(expected);                        \
        const double genesis_tolerance = static_cast<double>(tolerance);                      \
        const double genesis_delta = genesis_actual > genesis_expected                        \
                                         ? genesis_actual - genesis_expected                  \
                                         : genesis_expected - genesis_actual;                 \
        if (!(genesis_delta <= genesis_tolerance)) {                                          \
            ::genesis_test::fail(__FILE__, __LINE__,                                         \
                                 "CHECK_NEAR failed: " #actual " ~ " #expected " (got " +     \
                                     ::genesis_test::show(genesis_actual) + ", expected " +   \
                                     ::genesis_test::show(genesis_expected) + ", tolerance " + \
                                     ::genesis_test::show(genesis_tolerance) + ")");          \
        }                                                                                    \
    } while (false)

#define CHECK_THROWS(expression)                                                             \
    do {                                                                                     \
        bool genesis_threw = false;                                                           \
        try {                                                                                \
            (void)(expression);                                                               \
        } catch (...) {                                                                       \
            genesis_threw = true;                                                             \
        }                                                                                     \
        if (!genesis_threw) {                                                                 \
            ::genesis_test::fail(__FILE__, __LINE__, "CHECK_THROWS failed: " #expression);    \
        }                                                                                     \
    } while (false)
