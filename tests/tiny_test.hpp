// microjit tests - minimal dependency-free test harness.
// Copyright (c) 2026 sohumor. SPDX-License-Identifier: MIT
#pragma once

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

namespace tinytest {

struct TestCase {
  const char* name;
  std::function<void()> fn;
};

inline std::vector<TestCase>& registry() {
  static std::vector<TestCase> tests;
  return tests;
}

struct Registrar {
  Registrar(const char* name, std::function<void()> fn) {
    registry().push_back({name, std::move(fn)});
  }
};

struct Failure {
  std::string message;
  const char* file;
  int line;
};

inline Failure& current_failure() {
  static Failure f;
  return f;
}

inline int run_all() {
  const char* filter = std::getenv("TINYTEST_FILTER");
  int failed = 0;
  int ran = 0;
  for (const auto& t : registry()) {
    if (filter != nullptr && filter[0] != '\0' &&
        std::string(t.name).find(filter) == std::string::npos)
      continue;
    ++ran;
    std::fflush(stdout);
    current_failure().message.clear();
    try {
      t.fn();
    } catch (const std::exception& e) {
      current_failure().message = std::string("uncaught exception: ") + e.what();
    } catch (...) {
      current_failure().message = "uncaught non-standard exception";
    }
    if (!current_failure().message.empty()) {
      ++failed;
      std::printf("FAIL %s\n     %s (%s:%d)\n", t.name,
                  current_failure().message.c_str(), current_failure().file,
                  current_failure().line);
    }
  }
  std::printf("%d tests, %d failed\n", ran, failed);
  return failed == 0 ? 0 : 1;
}

template <typename A, typename B>
inline bool eq(const A& a, const B& b) {
  return a == b;
}

template <typename A, typename B>
inline std::string describe(const A& a, const B& b) {
  std::ostringstream os;
  os << a << " != " << b;
  return os.str();
}

}  // namespace tinytest

#define TINYTEST_CONCAT_(a, b) a##b
#define TINYTEST_CONCAT(a, b) TINYTEST_CONCAT_(a, b)

#define TEST(name)                                                    \
  static void TINYTEST_CONCAT(test_fn_, __LINE__)();                  \
  static ::tinytest::Registrar TINYTEST_CONCAT(test_reg_, __LINE__)(  \
      #name, TINYTEST_CONCAT(test_fn_, __LINE__));                    \
  static void TINYTEST_CONCAT(test_fn_, __LINE__)()

#define EXPECT_TRUE(cond)                                                   \
  do {                                                                      \
    if (!(cond)) {                                                          \
      ::tinytest::current_failure().file = __FILE__;                        \
      ::tinytest::current_failure().line = __LINE__;                        \
      ::tinytest::current_failure().message =                               \
          std::string("EXPECT_TRUE(" #cond ") failed");                     \
      return;                                                               \
    }                                                                       \
  } while (0)

#define EXPECT_FALSE(cond) EXPECT_TRUE(!(cond))

#define EXPECT_EQ(a, b)                                                     \
  do {                                                                      \
    auto va = (a);                                                          \
    auto vb = (b);                                                          \
    if (!::tinytest::eq(va, vb)) {                                          \
      ::tinytest::current_failure().file = __FILE__;                        \
      ::tinytest::current_failure().line = __LINE__;                        \
      ::tinytest::current_failure().message =                               \
          std::string("EXPECT_EQ(" #a ", " #b "): ") +                      \
          ::tinytest::describe(va, vb);                                     \
      return;                                                               \
    }                                                                       \
  } while (0)

#define EXPECT_STREQ(a, b)                                                  \
  do {                                                                      \
    std::string va = (a);                                                   \
    std::string vb = (b);                                                   \
    if (va != vb) {                                                         \
      ::tinytest::current_failure().file = __FILE__;                        \
      ::tinytest::current_failure().line = __LINE__;                        \
      ::tinytest::current_failure().message =                               \
          std::string("EXPECT_STREQ(" #a ", " #b "): \"") + va +            \
          "\" != \"" + vb + "\"";                                           \
      return;                                                               \
    }                                                                       \
  } while (0)