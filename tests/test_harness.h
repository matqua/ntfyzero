// SPDX-License-Identifier: MIT
// Minimal assertion harness: TEST registers a function; CHECK records failures and continues.

#pragma once

#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace test {

struct Case {
    const char* name;
    std::function<void()> body;
};

inline std::vector<Case>& registry() {
    static std::vector<Case> cases;
    return cases;
}

inline int& failures() {
    static int count = 0;
    return count;
}

struct Registrar {
    Registrar(const char* name, std::function<void()> body) {
        registry().push_back({name, std::move(body)});
    }
};

inline void fail(const char* file, int line, const std::string& what) {
    ++failures();
    std::cerr << "  FAIL " << file << ":" << line << ": " << what << "\n";
}

template <typename A, typename B>
void check_eq(const A& a, const B& b, const char* sa, const char* sb, const char* file, int line) {
    if (!(a == b)) {
        std::ostringstream out;
        out << sa << " == " << sb << " (got " << a << " vs " << b << ")";
        fail(file, line, out.str());
    }
}

}  // namespace test

#define TEST_CONCAT2(a, b) a##b
#define TEST_CONCAT(a, b) TEST_CONCAT2(a, b)
#define TEST(name)                                                                  \
    static void TEST_CONCAT(test_fn_, name)();                                      \
    static const test::Registrar TEST_CONCAT(test_reg_, name)(#name,                \
                                                              TEST_CONCAT(test_fn_, name)); \
    static void TEST_CONCAT(test_fn_, name)()

#define CHECK(cond)                                         \
    do {                                                    \
        if (!(cond)) test::fail(__FILE__, __LINE__, #cond); \
    } while (0)

#define CHECK_EQ(a, b) test::check_eq((a), (b), #a, #b, __FILE__, __LINE__)
