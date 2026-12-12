#pragma once

#include <cmath>
#include <functional>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace breakout::test {

struct TestCase {
  std::string name;
  std::function<void()> fn;
};

inline std::vector<TestCase>& registry() {
  static std::vector<TestCase> cases;
  return cases;
}

struct Registrar {
  Registrar(std::string name, std::function<void()> fn) {
    registry().push_back(TestCase{std::move(name), std::move(fn)});
  }
};

inline void fail(const char* expr, const char* file, int line, const std::string& detail = {}) {
  std::ostringstream oss;
  oss << file << ":" << line << ": assertion failed: " << expr;
  if (!detail.empty()) {
    oss << " (" << detail << ")";
  }
  throw std::runtime_error(oss.str());
}

inline int run_all() {
  int passed = 0;
  int failed = 0;
  for (const auto& tc : registry()) {
    try {
      tc.fn();
      std::cout << "[PASS] " << tc.name << '\n';
      ++passed;
    } catch (const std::exception& ex) {
      std::cerr << "[FAIL] " << tc.name << " -> " << ex.what() << '\n';
      ++failed;
    } catch (...) {
      std::cerr << "[FAIL] " << tc.name << " -> unknown exception\n";
      ++failed;
    }
  }
  std::cout << "\nSummary: " << passed << " passed, " << failed << " failed\n";
  return failed == 0 ? 0 : 1;
}

}  // namespace breakout::test

#define TEST_CASE(name)                                                               \
  static void test_fn_##name();                                                       \
  static ::breakout::test::Registrar test_reg_##name(#name, &test_fn_##name);         \
  static void test_fn_##name()

#define EXPECT_TRUE(cond)                                                             \
  do {                                                                                \
    if (!(cond)) {                                                                    \
      ::breakout::test::fail(#cond, __FILE__, __LINE__);                              \
    }                                                                                 \
  } while (false)

#define EXPECT_EQ(actual, expected)                                                   \
  do {                                                                                \
    const auto& _a = (actual);                                                        \
    const auto& _e = (expected);                                                      \
    if (!(_a == _e)) {                                                                \
      std::ostringstream _oss;                                                        \
      _oss << "actual=" << _a << ", expected=" << _e;                                 \
      ::breakout::test::fail(#actual " == " #expected, __FILE__, __LINE__, _oss.str()); \
    }                                                                                 \
  } while (false)

#define EXPECT_NEAR(actual, expected, eps)                                            \
  do {                                                                                \
    const double _a = static_cast<double>(actual);                                    \
    const double _e = static_cast<double>(expected);                                  \
    const double _d = std::fabs(_a - _e);                                             \
    if (!(_d <= static_cast<double>(eps))) {                                          \
      std::ostringstream _oss;                                                        \
      _oss << "actual=" << _a << ", expected=" << _e << ", diff=" << _d               \
           << ", eps=" << (eps);                                                      \
      ::breakout::test::fail(#actual " ~= " #expected, __FILE__, __LINE__, _oss.str()); \
    }                                                                                 \
  } while (false)
