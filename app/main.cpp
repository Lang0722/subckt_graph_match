// subckt_match: compares files with candidate circuits with files of example circuits. All the work is done by the
// library, see include/sgm/matcher.h.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "arguments.h"
#include "netlists.h"
#include "report.h"
#include "sgm/json.h"
#include "sgm/matcher.h"
#include "text.h"

#ifdef _WIN32
#include <io.h>
static bool on_terminal() { return _isatty(2) != 0; }
#else
#include <unistd.h>
static bool on_terminal() { return isatty(2) != 0; }
#endif

namespace {

using Clock = std::chrono::steady_clock;

double seconds_since(Clock::time_point start) { return std::chrono::duration<double>(Clock::now() - start).count(); }

/// "a, b, c ..." with at most six names.
std::string some(const std::vector<std::string>& names) {
  std::string out;
  for (std::size_t i = 0; i < std::min<std::size_t>(names.size(), 6); ++i) out += (i > 0 ? ", " : "") + names[i];
  return names.size() > 6 ? out + " ..." : out;
}

/// Extracted netlists are full of R and C that belong to the layout, not to the circuit.
bool mostly_rc(const sgm::DeviceCount& n) { return n.transistors > 0 && n.passives > 2 * n.transistors; }

/// --show and --export
int look_only(const Arguments& args) {
  std::optional<std::ofstream> file;
  if (!args.export_to.empty()) file = open_output(args.export_to);
  std::size_t found = 0;
  for (const bool of_examples : {true, false}) {
    const std::vector<std::string>& paths = of_examples ? args.examples : args.candidates;
    if (paths.empty()) continue;
    Netlists netlists(paths, args.library, args.spice, args.options.threads, false);
    while (const auto load = netlists.next()) {
      const sgm::Circuit c = load();
      if (!args.show.empty() && sgm::lower(c.name) != sgm::lower(args.show)) continue;
      ++found;
      if (file) *file << sgm::to_json(c) << "\n";
      if (!args.show.empty()) std::cout << c.name << "   (" << c.source << ")\n" << sgm::look_at(c, args.options).text << "\n";
    }
    for (const std::string& text : netlists.problems()) std::cerr << text << "\n";
  }
  if (file && !file->flush()) throw std::runtime_error("cannot write " + args.export_to);
  if (found == 0) throw std::runtime_error(args.show.empty() ? "no circuits found" : "no circuit is called " + args.show);
  if (file) std::cout << "wrote " << found << " circuits to " << args.export_to << "\n";
  return 0;
}

int run(const Arguments& args) {
  if (args.help) {
    std::cout << kHelp << "\n" << SpiceCells::kReader;
    return 0;
  }
  if (!args.show.empty() || !args.export_to.empty()) return look_only(args);

  const Clock::time_point start = Clock::now();
  sgm::Matcher matcher(args.options);
  Summary summary(args.top, args.types);
  std::vector<std::string> empty, wired;  // names of circuits without devices, and of those with many R and C
  const auto worth_comparing = [&](const std::string& name, const sgm::DeviceCount& devices) {
    if (devices.total() == 0) empty.push_back(name);
    if (!args.options.ignore_rc && mostly_rc(devices)) wired.push_back(name);
    return devices.total() > 0;
  };
  Netlists examples(args.examples, args.library, args.spice, args.options.threads, !args.all_examples);
  while (const auto load = examples.next()) {
    const sgm::Circuit c = load();
    const sgm::DeviceCount devices = sgm::look_at(c, args.options).devices;
    if (!worth_comparing(c.name, devices)) continue;
    matcher.add_example(c);
    summary.add_example(c, devices);
  }
  if (matcher.examples() == 0) throw std::runtime_error("there are no examples to compare with");

  std::optional<CsvFile> csv;
  std::optional<std::ofstream> json;
  std::optional<Truth> truth;
  if (!args.csv.empty()) csv.emplace(args.csv);
  if (!args.json.empty()) json = open_output(args.json);
  if (!args.truth.empty()) truth.emplace(args.truth);
  if (!args.html.empty()) open_output(args.html);  // better to fail now than after the work

  Netlists candidates(args.candidates, args.library, args.spice, args.options.threads, false);
  std::cout << "Read " << matcher.examples() << " examples in " << fixed(seconds_since(start), 2) << " s\n" << std::flush;
  const Clock::time_point begin = Clock::now();
  Clock::time_point shown = begin;
  const bool progress = on_terminal();
  matcher.match_stream([&] { return candidates.next(); },
                       [&](sgm::Result&& r) {
                         if (!worth_comparing(r.candidate, r.devices)) return;
                         summary.add(r);
                         if (truth) truth->check(r);
                         if (csv && summary.lists(r)) csv->add(r);
                         if (json && summary.lists(r)) *json << sgm::to_json(r) << "\n";
                         if (progress && seconds_since(shown) > 0.5) {
                           shown = Clock::now();
                           std::cerr << "\r" << summary.candidates() << " candidates, "
                                     << fixed(static_cast<double>(summary.candidates()) / seconds_since(begin), 0)
                                     << " per second " << std::flush;
                         }
                       });
  if (progress) std::cerr << "\r" << std::string(60, ' ') << "\r" << std::flush;
  const double seconds = seconds_since(begin);
  if (summary.candidates() == 0) throw std::runtime_error("there are no candidates to compare");

  print(std::cout, summary);
  std::cout << "\nSUMMARY  " << summary.candidates() << " candidates in " << fixed(seconds, 2) << " s:";
  for (const sgm::Status s : kAllStatuses) std::cout << "  " << to_text(s) << " " << summary.count(s);
  std::cout << "\n";
  if (truth) truth->print(std::cout);
  if (!args.html.empty()) write_html(args.html, summary);
  if (json && !json->flush()) throw std::runtime_error("cannot write " + args.json);

  std::vector<std::string> remarks;
  std::set<std::string> undefined;
  for (const Netlists* n : {&examples, &candidates}) {
    for (const std::string& name : n->undefined()) undefined.insert(name);
  }
  if (!undefined.empty()) {
    std::cout << "\nWARNING: " << undefined.size() << " cells are called but defined nowhere: "
              << some({undefined.begin(), undefined.end()})
              << "\n  They were compared as closed boxes. Add their files with --lib to look inside.\n";
  }
  if (!wired.empty()) {
    std::cout << "\nWARNING: many more R and C than transistors in " << some(wired)
              << "\n  If these netlists were extracted from a layout, add --ignore-rc.\n";
  }
  if (!empty.empty()) {
    remarks.push_back(std::to_string(empty.size()) + " circuits left out, with no devices or with a problem: " + some(empty));
  }
  for (const Netlists* n : {&examples, &candidates}) {
    for (const auto& list : {n->problems(), n->notes()}) remarks.insert(remarks.end(), list.begin(), list.end());
  }
  if (!remarks.empty()) std::cout << "\nNOTES\n";
  for (std::size_t i = 0; i < std::min<std::size_t>(remarks.size(), 15); ++i) std::cout << "  " << remarks[i] << "\n";
  if (remarks.size() > 15) std::cout << "  ... and " << remarks.size() - 15 << " more\n";
  for (const std::string& path : {args.csv, args.json, args.html}) {
    if (!path.empty()) std::cout << "wrote " << path << "\n";
  }
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    return run(parse_arguments({argv + std::min(argc, 1), argv + argc}));
  } catch (const UsageError& e) {
    std::cerr << "subckt_match: " << e.what() << "\nsubckt_match --help lists the options\n";
    return 2;
  } catch (const std::exception& e) {
    std::cerr << "subckt_match: " << e.what() << "\n";
    return 1;
  }
}
