#include "test_framework.h"

std::vector<TestCase>& test_registry() {
    static std::vector<TestCase> registry;
    return registry;
}

int& test_checks() {
    static int checks = 0;
    return checks;
}

int& test_failures() {
    static int failures = 0;
    return failures;
}

void report_failure(const char* file, int line, const std::string& expr) {
    ++test_failures();
    std::cout << "  [FAIL] " << file << ":" << line << "  " << expr << "\n";
}

int main() {
    std::cout << "Running " << test_registry().size() << " test case(s)...\n";
    int failed_cases = 0;
    for (const auto& test : test_registry()) {
        int before = test_failures();
        std::cout << "[ RUN  ] " << test.name << "\n";
        test.fn();
        if (test_failures() == before) {
            std::cout << "[  OK  ] " << test.name << "\n";
        } else {
            std::cout << "[ FAIL ] " << test.name << "\n";
            ++failed_cases;
        }
    }
    std::cout << "\nchecks=" << test_checks()
              << " failures=" << test_failures()
              << " failed_cases=" << failed_cases << "\n";
    return test_failures() == 0 ? 0 : 1;
}
