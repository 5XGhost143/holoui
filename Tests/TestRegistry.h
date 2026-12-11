#pragma once

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace holo::testing {
struct TestCase {
    std::string name;
    void (*run)();
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

struct TestRegistrar {
    TestRegistrar(const char* testName, void (*testFn)()) {
        registry().push_back(TestCase{testName, testFn});
    }
};

inline void requireTrue(bool condition, const char* expression, const char* file, int line) {
    if (!condition) {
        throw std::runtime_error(
            std::string(file) + ":" + std::to_string(line) + " expectation failed: " + expression);
    }
}

inline void requireNear(float actual, float expected, float epsilon, const char* file, int line) {
    if (!(std::fabs(actual - expected) <= epsilon)) {
        throw std::runtime_error(
            std::string(file) + ":" + std::to_string(line) + " expected " +
            std::to_string(expected) + " got " + std::to_string(actual));
    }
}

inline int runAll() {
    int failedCount = 0;
    for (const TestCase& test : registry()) {
        try {
            test.run();
        } catch (const std::exception& error) {
            std::cerr << "[FAIL] " << test.name << " - " << error.what() << "\n";
            failedCount += 1;
        } catch (...) {
            std::cerr << "[FAIL] " << test.name << " - unknown exception\n";
            failedCount += 1;
        }
    }

    if (failedCount == 0) {
        std::cout << "[PASS] " << registry().size() << " tests passed\n";
        return 0;
    }

    std::cerr << "[FAIL] " << failedCount << " of " << registry().size() << " tests failed\n";
    return 1;
}
}

#define HOLO_TEST(TestName) \
    static void TestName(); \
    static ::holo::testing::TestRegistrar TestName##Registrar(#TestName, &TestName); \
    static void TestName()

#define HOLO_EXPECT(Condition) \
    ::holo::testing::requireTrue((Condition), #Condition, __FILE__, __LINE__)

#define HOLO_EXPECT_NEAR(Actual, Expected, Epsilon) \
    ::holo::testing::requireNear((Actual), (Expected), (Epsilon), __FILE__, __LINE__)
