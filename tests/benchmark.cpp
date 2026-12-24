// How often is the matcher right when the answer is known, and how fast is it?
//
//     sgm_benchmark                        accuracy, about a minute. More --rounds give closer numbers
//     sgm_benchmark --candidates 100000    speed with that many different candidates
//
// Every candidate is disguised first: new names and sizes, fingers, stacks in another order, dummies ... (circuits.h).
#include <sys/resource.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <optional>
#include <string>
#include <thread>

#include "circuits.h"
#include "clean.h"
#include "function.h"
#include "sgm/matcher.h"

using namespace sgm;
using check::Random;

namespace {

struct Settings {
  long rounds = 3, candidates = 0, examples = 0, seed = 2026;
  int threads = 0;
};

double seconds_since(std::chrono::steady_clock::time_point start) {
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

std::string first_part(const std::string& name) { return name.substr(0, name.find("__")); }

/// Examples that do the same as each other are equally right answers for a circuit that was designed in another way.
class SameJob {
 public:
  explicit SameJob(const std::vector<Circuit>& examples) {
    for (const Circuit& c : examples) function_[c.name] = find_function(clean_up(c, options_)).function;
  }
  bool operator()(const std::string& a, const std::string& b) const {
    const std::optional<Function>&x = function_.at(a), &y = function_.at(b);
    std::vector<PinPair> pins;
    return a == b || (x && y && same_function(*x, *y, pins));
  }

 private:
  Options options_;
  std::map<std::string, std::optional<Function>> function_;
};

/// The circuits of top.sp and others.sp that have something to do with an example. All others there have not.
struct Related {
  std::vector<std::string> want;  ///< it is a variant of this example, or has it inside
  std::vector<std::string> may;   ///< it shares a part with these, so they may be listed
};
const std::map<std::string, Related> kRelated{
    {"aoi21", {{}, {"oai21_bank"}}},
    {"oai21", {{"oai21_bank"}, {}}},
    {"oa21", {{}, {"oai21_bank"}}},
    {"xor2_10t", {{"xor2"}, {"oai21_bank"}}},
    {"xnor2_10t", {{}, {"xor2", "oai21_bank"}}},
    {"ha", {{}, {"xor2"}}},
    {"fa_gates", {{}, {"xor2"}}},
    {"equal4", {{}, {"oai21_bank"}}},
    {"mux2", {{}, {"mux4_tree"}}},
    {"mux2_aoi", {{}, {"mux4_tree"}}},
    {"srlatch", {{}, {"sram_6t", "clk_nonoverlap"}}},
    {"latch", {{}, {"dff_tg", "mux4_tree"}}},
    {"icg", {{}, {"dff_tg"}}},
    {"dff", {{"dff_tg"}, {"dff_tspc"}}},
    {"dffr", {{"dff_tg"}, {}}},
    {"sdff", {{"dff_tg"}, {}}},
    {"dff_nand6", {{"dff_tg"}, {"pfd_nand", "dff_tspc"}}},
    {"sync2", {{"dff_tg"}, {}}},
    {"reg4", {{"dff_tg"}, {}}},
    {"count3", {{"dff_tg"}, {}}},
    {"sense_top", {{"strongarm_sa"}, {"sram_6t"}}},
    {"sense_top_eq", {{"strongarm_sa"}, {"sram_6t"}}},
    {"bitcell", {{"sram_6t"}, {}}},
    {"sram_col4", {{"sram_6t"}, {}}},
    {"levelshift", {{"ls_dcvs"}, {"sram_6t", "duty_corrector"}}},
    {"amp_top", {{"opamp_miller"}, {"ota_5t"}}},
    {"ldo_top", {{"ldo"}, {"ota_5t", "opamp_miller"}}},
    {"pll_top", {{"pll_cp"}, {"vco_ring5", "dff_tg"}}},
    {"other__clock_gate", {{}, {"dff_tg"}}},
    {"other__tg_mux2", {{}, {"mux4_tree"}}},
    {"other__sr_latch_nor", {{}, {"sram_6t", "clk_nonoverlap"}}},
    {"other__gilbert_mixer", {{}, {"cml_dlatch"}}},
    {"other__hysteresis_comparator", {{}, {"ota_5t", "opamp_miller", "duty_corrector"}}}};

struct Task {
  std::string group, name;
  Related answer;
  bool complete;  // every other example in the list is a mistake
  Circuit circuit;
};

/// The groups, in the order of the table.
const char* const kGroups[] = {"exact copy", "hand-made variant", "1 random change", "2 random changes", "3 random changes",
                               "4 random changes", "same job, new design", "has one inside", "... with 1 change",
                               "... with 2 changes", "cell of a top netlist", "unrelated circuit"};

std::vector<Task> known_answers(const Settings& s) {
  const std::vector<Circuit> examples = check::library("examples"), others = check::library("others");
  Random random(static_cast<std::uint64_t>(s.seed));
  std::vector<Task> out;
  const auto add = [&](const std::string& group, const Circuit& c, const Related& answer, bool complete = false) {
    out.push_back({group, c.name, answer, complete, check::disguised(c, random)});
  };
  const auto add_labelled = [&](const Circuit& c) {
    const auto related = kRelated.find(c.name);
    const Related answer = related == kRelated.end() ? Related{} : related->second;
    add(answer.want.empty() ? "unrelated circuit" : "cell of a top netlist", c, answer, true);
  };
  for (long round = 0; round < s.rounds; ++round) {
    for (const Circuit& c : examples) {
      const Related itself{{c.name}, {}};
      for (int k = 0; k < 2; ++k) add("exact copy", c, itself);
      for (int k = 1; k <= 4; ++k) {
        add(std::to_string(k) + " random change" + (k > 1 ? "s" : ""), check::changed(c, random, k), itself);
      }
      for (int k = 0; k <= 2; ++k) {
        Circuit large = check::hidden(check::changed(c, random, k), others, random.between(50, 400), random);
        large.name = c.name;
        add(kGroups[7 + k], large, itself);
      }
    }
    for (const Circuit& c : check::library("variants")) add("hand-made variant", c, {{first_part(c.name)}, {}});
    for (const Circuit& c : others) {
      const bool same_job = first_part(c.name) == "samefunc";
      if (same_job) {
        add("same job, new design", c, {{first_part(c.name.substr(10))}, {}});
      } else {
        add_labelled(c);
      }
    }
    for (const Circuit& c : check::library("top")) add_labelled(c);
  }
  return out;
}

/// Prints the table and returns false if something is wrong that never may be.
bool accuracy(const Settings& s) {
  Options options;
  options.threads = s.threads;
  const std::vector<Circuit> examples = check::library("examples");
  Matcher matcher(options);
  for (const Circuit& c : examples) matcher.add_example(c);
  const SameJob same_job(examples);

  std::vector<Task> tasks = known_answers(s);
  std::vector<Circuit> candidates;
  for (Task& t : tasks) candidates.push_back(std::move(t.circuit));
  const auto start = std::chrono::steady_clock::now();
  const std::vector<Result> results = matcher.match_all(candidates);
  const double seconds = seconds_since(start);

  struct Row {
    int cases = 0, first = 0, listed = 0, unrelated = 0, status[5] = {}, wrongly_accepted = 0;
  };
  std::map<std::string, Row> rows;
  std::map<std::string, int> missed, surprising;
  const auto has = [](const std::vector<std::string>& list, const std::string& name) {
    return std::find(list.begin(), list.end(), name) != list.end();
  };
  for (std::size_t i = 0; i < tasks.size(); ++i) {
    const Task& t = tasks[i];
    const Result& r = results[i];
    Row& row = rows[t.group];
    ++row.cases;
    ++row.status[static_cast<int>(r.status)];
    const auto is_right = [&](const Match& m) {
      return has(t.answer.want, m.name) ||
             (m.same_function && !t.answer.want.empty() && same_job(m.name, t.answer.want.front()));
    };
    const bool first = !r.matches.empty() && is_right(r.matches[0]);
    const bool accepted = r.status == Status::same || r.status == Status::same_function || r.status == Status::likely;
    const bool listed = std::any_of(r.matches.begin(), r.matches.end(), is_right);
    row.first += first;
    row.listed += listed;
    row.wrongly_accepted += accepted && !first && !has(t.answer.may, r.matches[0].name);
    bool unrelated = false;
    for (const Match& m : r.matches) {
      if (!t.complete || is_right(m) || has(t.answer.may, m.name)) continue;
      unrelated = true;
      ++surprising[t.name + " -> " + m.name + ", " + to_text(m.verdict)];
    }
    row.unrelated += unrelated;
    const std::string answer = r.matches.empty() ? "nothing" : r.matches[0].name;
    if (!listed && !t.answer.want.empty()) ++missed[t.group + ": " + t.name + " -> " + answer];
  }
  std::printf("%zu candidates x %zu examples in %.2f s\n\n", tasks.size(), examples.size(), seconds);
  std::printf("%-22s %5s  %7s %7s  %5s %9s %7s %7s %9s  %9s %9s\n", "candidate is ...", "cases", "right", "right", "SAME",
              "SAME FCT.", "LIKELY", "REVIEW", "NO MATCH", "unrelated", "wrongly");
  std::printf("%-22s %5s  %7s %7s  %5s %9s %7s %7s %9s  %9s %9s\n", "", "", "first", "listed", "", "", "", "", "", "listed",
              "accepted");
  for (const char* group : kGroups) {
    const Row& r = rows[group];
    const auto share = [&](int n) {
      char text[16] = "-";
      if (std::string(group) != "unrelated circuit") std::snprintf(text, sizeof text, "%.1f%%", 100.0 * n / std::max(r.cases, 1));
      return std::string(text);
    };
    std::printf("%-22s %5d  %7s %7s  %5d %9d %7d %7d %9d  %9d %9d\n", group, r.cases, share(r.first).c_str(),
                share(r.listed).c_str(), r.status[0], r.status[1], r.status[2], r.status[3], r.status[4], r.unrelated,
                r.wrongly_accepted);
  }
  std::printf("\nmissed:\n");
  for (const auto& [what, times] : missed) std::printf("  %d x  %s\n", times, what.c_str());
  std::printf("\nlisted, but not related:\n");
  for (const auto& [what, times] : surprising) std::printf("  %d x  %s\n", times, what.c_str());

  const Row &copies = rows["exact copy"], &variants = rows["hand-made variant"], &jobs = rows["same job, new design"],
            &inside = rows["has one inside"], &top = rows["cell of a top netlist"];
  int accepted = 0;
  for (const auto& [group, row] : rows) accepted += row.wrongly_accepted;
  return copies.status[0] == copies.cases && copies.first == copies.cases && jobs.first == jobs.cases &&
         variants.first >= 0.95 * variants.cases && inside.listed >= 0.95 * inside.cases && top.listed == top.cases &&
         accepted <= 0.002 * static_cast<double>(tasks.size());
}

/// The candidate with this number: a disguised circuit of the library, with up to six changes.
class Generator {
 public:
  explicit Generator(std::uint64_t seed) : seed_(seed) {
    for (const char* file : {"examples", "variants", "others"}) {
      for (Circuit& c : check::library(file)) library_.push_back(std::move(c));
    }
  }
  Circuit operator()(long number) const {
    Random random(seed_ + static_cast<std::uint64_t>(number) * 1000003);
    const Circuit& c = random.pick(library_);
    return check::disguised(check::changed(c, random, static_cast<int>(random.below(7))), random);
  }

 private:
  std::uint64_t seed_;
  std::vector<Circuit> library_;
};

void speed(const Settings& s) {
  Options options;
  options.threads = s.threads;
  const Generator make(static_cast<std::uint64_t>(s.seed));
  const auto run = [&](const Matcher& matcher) {
    long next = 0;
    std::map<Status, long> count;
    std::size_t devices = 0;
    const auto start = std::chrono::steady_clock::now();
    matcher.match_stream(
        [&]() -> Matcher::Loader {
          if (next == s.candidates) return nullptr;
          return [&make, k = next++] { return make(k); };
        },
        [&](Result&& r) {
          ++count[r.status];
          devices += r.devices.total();
        });
    return std::tuple(seconds_since(start), count, devices);
  };
  const double making = std::get<0>(run(Matcher(options)));  // without examples there is nothing to compare

  Matcher matcher(options);
  std::vector<Circuit> examples = check::library("examples");
  for (long k = static_cast<long>(examples.size()); k < s.examples; ++k) examples.push_back(make(-1 - k));
  const auto start = std::chrono::steady_clock::now();
  for (const Circuit& c : examples) matcher.add_example(c);
  const double adding = seconds_since(start);

  const auto [seconds, count, devices] = run(matcher);
  rusage usage{};
  getrusage(RUSAGE_SELF, &usage);
  const unsigned threads = s.threads > 0 ? static_cast<unsigned>(s.threads) : std::max(1u, std::thread::hardware_concurrency());
  std::printf("%zu examples (prepared in %.3f s), %ld candidates with %.1f devices on average, %u threads\n", matcher.examples(),
              adding, s.candidates, static_cast<double>(devices) / static_cast<double>(s.candidates), threads);
  std::printf("%.1f s, of which about %.1f s to make them up: %.0f candidates per second\n", seconds, making,
              static_cast<double>(s.candidates) / (seconds - making));
  std::printf("most memory in use: %.0f MB\n", static_cast<double>(usage.ru_maxrss) / 1024);
  for (const auto& [status, times] : count) std::printf("  %-14s %ld\n", to_text(status), times);
}

}  // namespace

int main(int argc, char** argv) {
  Settings s;
  for (int i = 1; i < argc; i += 2) {
    const std::string key = argv[i];
    const long value = i + 1 < argc ? std::atol(argv[i + 1]) : -1;
    if (value < 0) return std::fprintf(stderr, "%s needs a number\n", argv[i]), 2;
    if (key == "--rounds") {
      s.rounds = value;
    } else if (key == "--candidates") {
      s.candidates = value;
    } else if (key == "--examples") {
      s.examples = value;
    } else if (key == "--threads") {
      s.threads = static_cast<int>(value);
    } else if (key == "--seed") {
      s.seed = value;
    } else {
      return std::fprintf(stderr, "options: --rounds, --candidates, --examples, --threads, --seed\n"), 2;
    }
  }
  if (s.candidates > 0) return speed(s), 0;
  return accuracy(s) ? 0 : 1;
}
