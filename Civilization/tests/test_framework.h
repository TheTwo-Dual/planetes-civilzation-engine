#ifndef CIVILIZATION_TEST_FRAMEWORK_H
#define CIVILIZATION_TEST_FRAMEWORK_H

#include <cstdlib>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

struct TestCase {
    std::string name;
    std::function<void()> fn;
};

std::vector<TestCase>& test_registry();
int& test_checks();
int& test_failures();
void report_failure(const char* file, int line, const std::string& expr);

inline void use_example_hooks_for_test() {
    setenv("CIV_HOOKS_PATH", "data/scripts/hooks/examples", 1);
}

struct TestRegistrar {
    TestRegistrar(const std::string& name, std::function<void()> fn) {
        test_registry().push_back(TestCase{name, fn});
    }
};

#define TEST_CASE(name)                                             \
    static void name();                                             \
    static ::TestRegistrar test_registrar_##name(#name, name);      \
    static void name()

#define CHECK(cond)                                                 \
    do {                                                            \
        ++::test_checks();                                          \
        if (!(cond)) report_failure(__FILE__, __LINE__, #cond);     \
    } while (0)

#define CHECK_EQ(a, b)                                              \
    do {                                                            \
        ++::test_checks();                                          \
        auto _va = (a);                                             \
        auto _vb = (b);                                             \
        if (!(_va == _vb)) {                                        \
            std::ostringstream _oss;                                \
            _oss << #a " == " #b " (left=" << _va                  \
                 << ", right=" << _vb << ")";                       \
            report_failure(__FILE__, __LINE__, _oss.str());         \
        }                                                           \
    } while (0)

#endif // CIVILIZATION_TEST_FRAMEWORK_H
