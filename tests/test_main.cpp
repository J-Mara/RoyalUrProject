#include <cstdlib>
#include <iostream>

#include "test_framework.h"

int main() {
    for (const auto& t : testing::registry()) {
        int before = testing::failures();
        t.fn();
        if (testing::failures() != before) std::cerr << "  in test " << t.name << '\n';
    }
    int n = int(testing::registry().size());
    if (testing::failures() == 0) {
        std::cout << "All " << n << " tests passed.\n";
        return EXIT_SUCCESS;
    }
    std::cout << testing::failures() << " check(s) failed across " << n << " tests.\n";
    return EXIT_FAILURE;
}
