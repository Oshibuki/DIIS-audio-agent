#pragma once

#include <cstdio>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

namespace diis::test {

struct Case {
  const char* name;
  std::function<void()> fn;
};

inline std::vector<Case>& registry() {
  static std::vector<Case> cases;
  return cases;
}

struct Registrar {
  Registrar(const char* name, std::function<void()> fn) {
    registry().push_back({name, std::move(fn)});
  }
};

inline int run_all() {
  int failed = 0;
  for (auto& c : registry()) {
    try {
      c.fn();
      std::printf("PASS %s\n", c.name);
    } catch (const std::exception& e) {
      std::printf("FAIL %s: %s\n", c.name, e.what());
      ++failed;
    }
  }
  std::printf("%zu cases, %d failed\n", registry().size(), failed);
  return failed == 0 ? 0 : 1;
}

}  // namespace diis::test

#define TEST(name)                                        \
  static void name();                                     \
  static ::diis::test::Registrar reg_##name(#name, name); \
  static void name()

#define CHECK(cond)                                                     \
  do {                                                                  \
    if (!(cond))                                                        \
      throw std::runtime_error(std::string("CHECK failed: ") + #cond);  \
  } while (0)

#define CHECK_EQ(a, b)                                                          \
  do {                                                                          \
    const auto _a = (a);                                                        \
    const auto _b = (b);                                                        \
    if (!(_a == _b))                                                            \
      throw std::runtime_error(std::string("CHECK_EQ failed: ") + #a + " != " + #b); \
  } while (0)
