// Finds, for each candidate circuit, the example circuits it resembles in wiring or in function.
//
//     sgm::Matcher matcher;
//     for (const sgm::Circuit& c : examples) matcher.add_example(c);
//     sgm::Result r = matcher.match(candidate);          // safe to call from many threads at once
//     if (r.status == sgm::Status::same) ... r.matches.front().name ...
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "sgm/circuit.h"
#include "sgm/device_types.h"

namespace sgm {

/// The types of matches, to ask for some of them (Options::only) or to tell them apart (Match::is).
enum class MatchType : std::uint8_t {
  same,              ///< proven to be the same circuit: Verdict::identical or equivalent
  same_function,     ///< wired differently, but it does the same. The wiring can be of one of the next types as well
  contains,          ///< these four are the same as in Verdict
  part_of,
  contains_variant,
  similar,
  swapped,           ///< any of these ways to be wired, but with NMOS and PMOS exchanged. It is none of the others then
};

struct Options {
  DeviceTypes types = DeviceTypes::standard();

  /// What to look for, such as {MatchType::same, MatchType::contains}. Empty = everything. These matches are the same as
  /// in a complete comparison. It takes less time if no likenesses are wanted: contains_variant, similar and swapped.
  std::vector<MatchType> only;

  // What counts as a difference
  bool keep_dummies = false;     ///< true: also compare dummies, decaps and antenna diodes
  bool ignore_rc = false;        ///< true: every R and L is a wire and every C is dropped (extracted netlists)
  bool try_swapped = true;       ///< also compare each example with NMOS and PMOS exchanged
  bool compare_function = true;  ///< also compare what logic circuits do, not only how they are wired
  std::vector<std::string> power_names;   ///< extra names of supply nets, "vint*" style
  std::vector<std::string> ground_names;  ///< extra names of ground nets

  // How results are judged, see Status
  double min_score = 65;  ///< below this: no match, unless the candidate contains the example or a variant of it
  double accept = 85;     ///< this makes a variant: `likely` needs this score, `contains_variant` this coverage in percent.
  double margin = 5;      ///< `likely` also needs this lead over the next example ...
  double evidence = 5;    ///< ... and both need this many shared connections, because small things resemble each other. What
                          ///< shares less than 40 % of that is not listed at all, unless it is the same, and neither is a
                          ///< likeness without closed loops. A likeness of an example that is hardly more than a gate needs
                          ///< all of it. 0 = list whatever has the score. See Match::shared

  // How hard to search
  double effort = 1;                ///< work limit of each proof, relative to the usual one. Nearly all of them end long
                                    ///< before that. More only helps if a note says that the search budget did not suffice
  int starts = 4;                   ///< starting points of the alignment, ten times as many for pairs that may be listed
  int kicks = 100;                  ///< further rounds for these pairs
  std::size_t max_devices = 2000;   ///< no score for a pair with more than this times this, such as 40 x 100,000 devices:
                                    ///< the time grows with the product. Whether they are the same, whether one is inside
                                    ///< the other, and whether a bound rules out any likeness, is tested for all
  std::size_t top = 3;              ///< likenesses listed per candidate. What is proven does not count towards this
  int threads = 0;                  ///< for match_all and match_stream, 0 = one per core
};

/// How the wiring of an example and a candidate relate.
enum class Verdict : std::uint8_t {
  identical,   ///< proven: the same graph
  equivalent,  ///< proven: the same once the order inside series stacks is ignored, or the supply names are
  contains,    ///< proven: the whole example sits inside the candidate
  part_of,     ///< proven: the whole candidate sits inside the example
  contains_variant,  ///< scored: nearly all of the example is found somewhere in the candidate, see Options::accept
  similar,     ///< scored: the best pin-by-pin alignment that was found
  different,   ///< below Options::min_score. Only listed if both do the same
};

/// What to do with a candidate.
enum class Status : std::uint8_t {
  same,           ///< proven to be the same circuit as the example
  same_function,  ///< wired differently, but it does the same: a simulation with transistors as switches shows it. The
                  ///< outputs of flip-flops, latches and level shifters may be inverted, and it can depend on two inputs
                  ///< being always opposite, such as clk and clkb. Match::notes says so
  likely,         ///< a variant: high score and a clear lead over the other examples
  review,         ///< related, or an example inside a bigger block: look at the differences. Without matches: it was too
                  ///< large to tell, see Result::notes
  no_match,       ///< nothing in the example set is close
};

const char* to_text(Verdict verdict);
const char* to_text(Status status);
bool is_proven(Verdict verdict);  ///< the first four. The others are the best that a search has found

/// A device as it is compared: fingers in parallel, units in series and transistors that do the same job in a stack count
/// as one.
struct DeviceGroup {
  std::string type;                ///< as in the device type table
  std::vector<std::string> names;  ///< the devices in it
  std::string gate;                ///< the net at the gate, for transistors
  std::string label() const;       ///< "m1", or "m1 (+3 merged)" if there are more
};

/// One example compared with one candidate.
struct Match {
  bool is(MatchType type) const;

  std::size_t example = 0;  ///< its number, in the order of add_example()
  std::string name;         ///< its name

  Verdict verdict = Verdict::different;
  bool swapped = false;        ///< it matches with NMOS and PMOS exchanged
  bool same_function = false;  ///< wired differently, but both do the same, see Status::same_function

  double score = 0;            ///< 0..100, the mean of the next two. 100 = the same circuit
  double coverage = 0;         ///< share of the example's wiring that was found in the candidate, 0..1
  double purity = 0;           ///< share of the candidate's wiring that the example explains, 0..1. Each connection counts
                               ///< as in the circuit that is measured: one half inside an ordinary gate, or on a supply
  double shared = 0;           ///< number of connections they have in common. Those inside ordinary CMOS gates, such as an
                               ///< inverter or a NAND, do not count here, because all logic circuits have them in common
  double size_agreement = -1;  ///< how well W/L, ohms and farads agree, 0..1. Negative = not known. Not in the score.

  /// Which net and which device corresponds to which: first the example, then the candidate.
  std::vector<std::pair<std::string, std::string>> pins;  ///< if same_function: inputs and outputs that do the same
  std::vector<std::pair<std::string, std::string>> nets;
  std::vector<std::pair<DeviceGroup, DeviceGroup>> devices;

  std::vector<DeviceGroup> extra;    ///< only the candidate has them
  std::vector<DeviceGroup> missing;  ///< only the example has them
  std::vector<std::string> rewired;  ///< paired devices that connect to other nets than in the example, in words
  std::vector<std::string> notes;
};

/// What is left of a circuit after clean-up.
struct DeviceCount {
  std::size_t transistors = 0;
  std::size_t passives = 0;  ///< resistors, inductors and capacitors
  std::size_t others = 0;
  std::size_t total() const { return transistors + passives + others; }
};

struct Result {
  std::string candidate;
  std::string source;
  DeviceCount devices;
  Status status = Status::no_match;  ///< tells about the first match
  std::vector<Match> matches;        ///< best first, see Options::only and Options::top. Empty if nothing is close
  std::vector<std::string> notes;
};

/// How the matcher sees a circuit. Look at it when a result is a surprise: were the supplies recognised, for example?
struct Overview {
  DeviceCount devices;
  std::string text;  ///< for people: ports, supplies, what was dropped, inputs and outputs, and every branch
};
Overview look_at(const Circuit& circuit, const Options& options = {});

/// Holds the examples and compares candidates with them.
class Matcher {
 public:
  explicit Matcher(Options options = {});
  ~Matcher();
  Matcher(Matcher&&) noexcept;
  Matcher& operator=(Matcher&&) noexcept;

  /// Returns the number of the example. Not to be called while other threads are matching.
  std::size_t add_example(const Circuit& example);
  std::size_t examples() const;

  /// Compares one candidate with every example. Verdicts and scores do not depend on the order of nets, devices or calls.
  Result match(const Circuit& candidate) const;

  /// The same for many candidates, on Options::threads threads. Results come back in the order of the candidates.
  std::vector<Result> match_all(const std::vector<Circuit>& candidates) const;

  /// The same without holding everything in memory. `next` returns a function that loads the next candidate, or an empty
  /// one at the end; `done` receives the results in order. Neither is called by two threads at once, but the loaders
  /// run in parallel, so do the expensive part of reading there. An exception from any of them ends the stream: `done`
  /// still receives the results of all earlier candidates, then the caller receives the exception.
  using Loader = std::function<Circuit()>;
  void match_stream(const std::function<Loader()>& next, const std::function<void(Result&&)>& done) const;

  const Options& options() const;

 private:
  struct State;
  std::unique_ptr<State> state_;
};

}  // namespace sgm
