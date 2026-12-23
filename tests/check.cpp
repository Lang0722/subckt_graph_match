#include "check.h"

#include <chrono>
#include <cstdio>
#include <exception>

namespace check {
namespace {
int failures = 0;
}

std::vector<Test>& tests() {
  static std::vector<Test> all;
  return all;
}

void failed(const char* file, int line, const std::string& what) {
  if (++failures <= 50) std::printf("    %s:%d: %s\n", file, line, what.c_str());
}

}  // namespace check

int main(int argc, char** argv) {
  int bad = 0, run = 0;
  for (const check::Test& t : check::tests()) {
    bool wanted = argc < 2;
    for (int i = 1; i < argc; ++i) wanted = wanted || t.name.find(argv[i]) != std::string::npos;
    if (!wanted) continue;
    const int before = check::failures;
    const auto start = std::chrono::steady_clock::now();
    try {
      t.run();
    } catch (const std::exception& e) {
      check::failed(t.name.c_str(), 0, std::string("exception: ") + e.what());
    }
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    const bool good = check::failures == before;
    std::printf("%s  %s  (%.2f s)\n", good ? "ok  " : "FAIL", t.name.c_str(), seconds);
    std::fflush(stdout);
    bad += good ? 0 : 1;
    ++run;
  }
  std::printf("%d of %d tests passed\n", run - bad, run);
  return bad == 0 && run > 0 ? 0 : 1;
}
