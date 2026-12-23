// A test harness in a few lines: tests register themselves, main() runs those whose name contains one of the arguments.
#pragma once

#include <cmath>
#include <functional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace check {

struct Test {
  std::string name;
  std::function<void()> run;
};
std::vector<Test>& tests();

struct Register {
  Register(std::string name, std::function<void()> run) { tests().push_back({std::move(name), std::move(run)}); }
};

/// Notes a failure and goes on.
void failed(const char* file, int line, const std::string& what);

template <class T>
std::string show(const T& value) {
  std::ostringstream out;
  out.precision(12);
  out << value;
  return out.str();
}

template <class A, class B>
void equal(const char* file, int line, const char* text, const A& got, const B& want, const std::string& about) {
  if (got == want) return;
  failed(file, line, std::string(text) + " is " + show(got) + ", not " + show(want) + (about.empty() ? "" : "   " + about));
}

}  // namespace check

#define SGM_JOIN2(a, b) a##b
#define SGM_JOIN(a, b) SGM_JOIN2(a, b)
#define TEST(name)                                                                             \
  static void SGM_JOIN(test_, __LINE__)();                                                     \
  static const check::Register SGM_JOIN(register_, __LINE__)(name, SGM_JOIN(test_, __LINE__)); \
  static void SGM_JOIN(test_, __LINE__)()

/// CHECK(condition) or CHECK(condition, "what this is about"), CHECK_EQUAL(got, want) or CHECK_EQUAL(got, want, about)
#define CHECK(...) SGM_CHECK(__VA_ARGS__, "", )
#define CHECK_EQUAL(...) SGM_CHECK_EQUAL(__VA_ARGS__, "", )
#define SGM_CHECK(condition, about, ...)                                                                    \
  do {                                                                                                      \
    if (!(condition)) check::failed(__FILE__, __LINE__, std::string(#condition "   ") + std::string(about)); \
  } while (false)
#define SGM_CHECK_EQUAL(got, want, about, ...) check::equal(__FILE__, __LINE__, #got, got, want, std::string(about))
