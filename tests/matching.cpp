#include "matching.h"

#include <cstdio>

namespace check {

using namespace sgm;

Matcher matcher_for(const std::vector<Circuit>& examples, const Options& options) {
  Matcher out(options);
  for (const Circuit& c : examples) out.add_example(c);
  return out;
}

std::string gist(const Result& r) {
  std::string out = std::string(to_text(r.status)) + " " + std::to_string(r.devices.total());
  for (const Match& m : r.matches) {
    char text[200];
    std::snprintf(text, sizeof text, " | %s %s%s%s %.9f %.9f %zu/%zu/%zu/%zu/%zu", m.name.c_str(), to_text(m.verdict),
                  m.swapped ? " swapped" : "", m.same_function ? " function" : "", m.score, m.size_agreement, m.nets.size(),
                  m.devices.size(), m.missing.size(), m.extra.size(), m.rewired.size());
    out += text;
    for (const std::string& n : m.notes) out += " " + n.substr(0, n.find(": "));
  }
  for (const std::string& n : r.notes) out += " " + n;
  return out;
}

}  // namespace check
