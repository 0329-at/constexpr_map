// SPDX-License-Identifier: LicenseRef-MITNC-1.1
// Copyright (c) 2026 Mewfeuille

#pragma once

#include <cstddef>
#include <cstdio>
#include <exception>
#include <string>
#include <vector>

namespace testfw {

using test_function = void (*)();

struct test_case {
    const char* name;
    test_function function;
};

inline std::vector<test_case>& registry() {
    static std::vector<test_case> tests;
    return tests;
}

struct registrar {
    registrar(const char* name, test_function function) {
        registry().push_back(test_case{name, function});
    }
};

inline int checks = 0;
inline int failures = 0;

// Implemented in new_counter.cpp: number of calls to the replaced global operator new.
std::size_t global_new_calls() noexcept;

inline void fail(const char* file, int line, const std::string& message) {
    ++failures;
    std::fprintf(stderr, "  FAIL %s:%d: %s\n", file, line, message.c_str());
}

inline void check(bool condition, const char* expression, const char* file, int line) {
    ++checks;
    if (!condition) {
        fail(file, line, std::string("CHECK(") + expression + ")");
    }
}

inline int run_all() {
    std::printf("Running %zu test cases\n", registry().size());
    for (const auto& test : registry()) {
        const int before = failures;
        std::printf("[ RUN      ] %s\n", test.name);
        try {
            test.function();
        } catch (const std::exception& error) {
            fail(__FILE__, __LINE__,
                 std::string("unexpected exception in ") + test.name + ": " + error.what());
        } catch (...) {
            fail(__FILE__, __LINE__,
                 std::string("unexpected unknown exception in ") + test.name);
        }
        if (failures == before) {
            std::printf("[       OK ] %s\n", test.name);
        } else {
            std::printf("[   FAILED ] %s\n", test.name);
        }
    }
    if (failures == 0) {
        std::printf("All tests passed (%d checks)\n", checks);
        return 0;
    }
    std::fprintf(stderr, "%d failure(s), %d checks\n", failures, checks);
    return 1;
}

}  // namespace testfw

#define TEST_CASE(name)                                                                    \
    static void name();                                                                    \
    static ::testfw::registrar test_registrar_##name(#name, &name);                       \
    static void name()

#define CHECK(expression) ::testfw::check(static_cast<bool>(expression), #expression, __FILE__, __LINE__)

#define CHECK_EQ(lhs, rhs)                                                                 \
    do {                                                                                   \
        ++::testfw::checks;                                                                \
        const auto& check_lhs_value = (lhs);                                               \
        const auto& check_rhs_value = (rhs);                                               \
        if (!(check_lhs_value == check_rhs_value)) {                                       \
            ::testfw::fail(__FILE__, __LINE__, std::string("CHECK_EQ(") + #lhs + " == " +  \
                                                      #rhs + ")");                         \
        }                                                                                  \
    } while (false)

#define CHECK_THROWS_AS(expression, exception_type)                                        \
    do {                                                                                   \
        bool check_caught_expected = false;                                                \
        bool check_caught_other = false;                                                   \
        try {                                                                              \
            static_cast<void>(expression);                                                 \
        } catch (const exception_type&) {                                                  \
            check_caught_expected = true;                                                  \
        } catch (...) {                                                                    \
            check_caught_other = true;                                                     \
        }                                                                                  \
        ++::testfw::checks;                                                                \
        if (!check_caught_expected || check_caught_other) {                                \
            ::testfw::fail(__FILE__, __LINE__,                                             \
                           std::string("CHECK_THROWS_AS(" #expression ", " #exception_type ")")); \
        }                                                                                  \
    } while (false)

#define CHECK_NOTHROW(expression)                                                          \
    do {                                                                                   \
        bool check_threw = false;                                                          \
        try {                                                                              \
            static_cast<void>(expression);                                                 \
        } catch (...) {                                                                    \
            check_threw = true;                                                            \
        }                                                                                  \
        ++::testfw::checks;                                                                \
        if (check_threw) {                                                                 \
            ::testfw::fail(__FILE__, __LINE__, std::string("CHECK_NOTHROW(" #expression ")")); \
        }                                                                                  \
    } while (false)

#define STATIC_REQUIRE(expression) static_assert(expression, #expression)
