// SPDX-License-Identifier: MIT

#include "test_harness.h"

#include <cstring>

int main(int argc, char** argv) {
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int run = 0;
    int failed_cases = 0;
    for (const auto& c : test::registry()) {
        if (filter && std::strstr(c.name, filter) == nullptr) {
            continue;
        }
        const int before = test::failures();
        c.body();
        ++run;
        if (test::failures() != before) {
            ++failed_cases;
            std::cerr << "[FAILED] " << c.name << "\n";
        } else {
            std::cout << "[ok] " << c.name << "\n";
        }
    }
    std::cout << run << " tests, " << failed_cases << " failed, " << test::failures()
              << " failed checks\n";
    return failed_cases == 0 && run > 0 ? 0 : 1;
}
