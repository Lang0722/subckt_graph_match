#include "sgm/matcher.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <unordered_map>

#include "clean.h"
#include "compare.h"
#include "function.h"
#include "hash.h"

namespace sgm {

const char* to_text(Verdict verdict) {
  switch (verdict) {
    case Verdict::identical: return "IDENTICAL";
    case Verdict::equivalent: return "EQUIVALENT";
    case Verdict::contains: return "CONTAINS";
    case Verdict::part_of: return "PART OF";
    case Verdict::contains_variant: return "CONTAINS VARIANT";
    case Verdict::similar: return "SIMILAR";
    case Verdict::different: return "DIFFERENT";
  }
  return "";
}

const char* to_text(Status status) {
  switch (status) {
    case Status::same: return "SAME";
    case Status::same_function: return "SAME FUNCTION";
    case Status::likely: return "LIKELY";
    case Status::review: return "REVIEW";
    case Status::no_match: return "NO MATCH";
  }
  return "";
}

bool is_proven(Verdict verdict) { return verdict <= Verdict::part_of; }

std::string DeviceGroup::label() const {
  if (names.empty()) return "";
  return names.front() + (names.size() > 1 ? " (+" + std::to_string(names.size() - 1) + " merged)" : "");
}

namespace {

constexpr double kSwappedFactor = 0.9;  // a match that needs N and P exchanged is worth less
constexpr double kLeastShare = 0.4;     // of Options::evidence. What has less in common is not worth a word
constexpr int kMoreStarts = 10;         // times Options::starts, for what may be listed

using Hash = std::pair<std::uint64_t, std::uint64_t>;

/// The parts of a circuit in all three numberings.
struct AllParts {
  explicit AllParts(const Cleaned& circuit) : circuit_(circuit) {}
  const Parts& get(Numbering numbering) {
    std::optional<Parts>& p = parts_[static_cast<std::size_t>(numbering)];
    if (!p) {
      p = numbering == Numbering::units    ? single_parts(circuit_)
          : numbering == Numbering::chains ? find_chains(circuit_).parts
                                           : find_trees(circuit_).parts;
    }
    return *p;
  }
  const Cleaned& circuit() const { return circuit_; }

 private:
  const Cleaned& circuit_;
  std::optional<Parts> parts_[3];
};

/// Examples that have the same topology are compared once. They only differ in names and sizes.
struct Topology {
  Prepared normal;
  std::optional<Prepared> mirror;  // with N and P exchanged
  std::vector<std::size_t> members;
  std::size_t loops;  // closed loops of its wiring
};

struct Example {
  Circuit source;
  Cleaned normal, mirror;
  std::size_t topology = 0;
  std::optional<Function> function;
};

/// What the comparison of the wiring says about an example topology.
struct Entry {
  std::size_t topology;
  bool swapped;
  Finding finding;
};

/// The result for a candidate topology.
struct Wiring {
  std::vector<Entry> entries;
  bool same = false;                   ///< the entries are proven to be the same circuit
  std::vector<std::size_t> maybe_same;  ///< topologies for which the test for being the same ran out of its budget
  std::vector<std::size_t> undecided;  ///< the same for the containment test
  std::vector<std::size_t> common;     ///< topologies that are inside, but that is not worth listing
  std::vector<std::size_t> too_large;  ///< topologies that were not scored
};

/// The examples that do the same as a candidate.
struct SameFunction {
  struct Twin {
    std::size_t example;
    std::vector<PinPair> pins;
  };
  std::vector<Twin> twins;
  std::vector<Entry> entries;  ///< for topologies that are too different in wiring to be among Wiring::entries
};

/// Large candidate sets repeat themselves, so results are kept. Safe to use from many threads.
template <class Key, class Value>
class Cache {
 public:
  std::shared_ptr<const Value> find(const Key& key) {
    const std::lock_guard<std::mutex> lock(mutex_);
    const auto it = kept_.find(key);
    return it == kept_.end() ? nullptr : it->second;
  }
  void add(const Key& key, std::shared_ptr<const Value> value) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (kept_.size() >= kMost) kept_.clear();
    kept_.emplace(key, std::move(value));
  }
  void clear() {
    const std::lock_guard<std::mutex> lock(mutex_);
    kept_.clear();
  }

 private:
  static constexpr std::size_t kMost = 1 << 15;
  std::mutex mutex_;
  std::map<Key, std::shared_ptr<const Value>> kept_;
};

}  // namespace

struct Matcher::State {
  Options options;
  std::deque<Example> examples;  // addresses stay valid when it grows
  std::deque<Topology> topologies;
  std::map<Hash, std::size_t> by_hash;
  std::unordered_multimap<std::uint64_t, std::size_t> by_key[2];  // [mirrored]

  std::unordered_multimap<std::uint64_t, std::size_t> by_function;  // examples

  mutable Cache<Hash, Wiring> wiring_kept;
  mutable Cache<std::pair<Hash, std::uint64_t>, SameFunction> function_kept;  // 0 = whatever the sizes are

  std::vector<std::size_t> with_common_key(const Prepared& c, bool mirrored) const {
    std::vector<std::size_t> out;
    for (const std::uint64_t key : c.keys) {
      const auto [first, last] = by_key[mirrored].equal_range(key);
      for (auto it = first; it != last; ++it) out.push_back(it->second);
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
  }

  double evidence(const Entry& entry) const;
  bool is_worth_listing(const Entry& entry) const;
  Wiring compare_wiring(const Prepared& c) const;
  std::shared_ptr<const SameFunction> compare_function(const Cleaned& c, const std::optional<Hash>& hash,
                                                       const Wiring& wiring) const;
  Result report(const Circuit& candidate, const Cleaned& cleaned, const Wiring& wiring,
                const SameFunction* function) const;
};

// -- comparing one topology with all examples -------------------------------------------------------------------------

namespace {

/// A pair that is still being scored.
struct Contest {
  std::size_t topology;
  bool swapped;
  double factor;
  bool inside;  // there is a variant of the example somewhere in the candidate
  std::unique_ptr<Scoring> scoring;

  double bound() const { return factor * scoring->limit().score; }
  double score() const { return factor * scoring->score(); }
};

}  // namespace

/// The connections in common that say something. If the example itself is hardly more than a gate, the gates of the
/// candidate are what it must be told apart from.
double Matcher::State::evidence(const Entry& entry) const {
  const bool is_gate = topologies[entry.topology].normal.views[0].outside < kLeastShare * options.evidence;
  return is_gate ? entry.finding.shared_c : entry.finding.shared;
}

/// Small things resemble each other, and all logic circuits consist of the same gates. That is no news. Neither is a
/// resemblance without closed loops: chains and trees of gates can be laid over nearly every circuit.
bool Matcher::State::is_worth_listing(const Entry& entry) const {
  constexpr double kRound = 1e-6;
  constexpr std::size_t kLoops = 2;
  const Verdict verdict = entry.finding.verdict;
  const double all = topologies[entry.topology].normal.views[0].outside;
  const double shared = evidence(entry) + kRound, least = kLeastShare * options.evidence;
  const bool good = entry.finding.score >= options.min_score;
  if (verdict == Verdict::identical || verdict == Verdict::equivalent) return good || !entry.swapped;
  if (verdict == Verdict::contains) {
    if (all < least) return good && !entry.swapped;  // hardly more than a gate, but it really is there
    const double enough = entry.finding.loose ? options.evidence : std::min(all, options.evidence);
    return shared >= least && (good || shared >= enough);
  }
  const std::size_t needed = options.evidence > 0 ? std::min(topologies[entry.topology].loops, kLoops) : 0;
  const bool closed = entry.finding.loops >= needed;
  if (verdict == Verdict::contains_variant) return closed && shared >= options.evidence;
  if (verdict == Verdict::part_of && all < least) return false;  // a piece of a gate
  return good && shared >= least && (closed || entry.finding.score >= options.accept);
}

Wiring Matcher::State::compare_wiring(const Prepared& c) const {
  Wiring out;
  if (c.circuit.units.empty()) return out;
  std::vector<std::optional<Entry>> best(topologies.size());
  const auto offer = [&](std::size_t t, bool swapped, Finding&& f) {
    if (swapped) {
      f.score *= kSwappedFactor;
      f.notes.push_back("matches with NMOS and PMOS exchanged");
    }
    Entry entry{t, swapped, std::move(f)};
    if (!is_worth_listing(entry)) {
      if (entry.finding.verdict == Verdict::contains && !swapped) out.common.push_back(t);
      return;
    }
    if (!best[t] || entry.finding.score > best[t]->finding.score + 0.05) best[t] = std::move(entry);
  };

  // Is it one of the examples, or one of them with N and P exchanged?
  std::vector<char> is_same[2];
  Finding finding;
  for (const bool swapped : {false, true}) {
    is_same[swapped].assign(topologies.size(), 0);
    for (const std::size_t t : with_common_key(c, swapped)) {
      if (is_same[false][t]) continue;
      const Answer same = prove_same(swapped ? *topologies[t].mirror : topologies[t].normal, c, finding);
      if (same == Answer::unknown && !swapped) out.maybe_same.push_back(t);
      if (same != Answer::yes) continue;
      is_same[swapped][t] = 1;
      out.same = out.same || !swapped;
      offer(t, swapped, std::move(finding));
    }
  }

  // Is one inside the other? Where that is not so, the pair is scored, unless a bound rules it out, or it is already
  // known what the candidate is.
  std::vector<Contest> contests;
  for (std::size_t t = 0; t < topologies.size(); ++t) {
    if (is_same[false][t] || topologies[t].normal.circuit.units.empty()) continue;
    for (const bool swapped : {false, true}) {
      if (swapped && (!topologies[t].mirror || is_same[true][t])) continue;
      const Prepared& e = swapped ? *topologies[t].mirror : topologies[t].normal;
      const Answer inside = prove_inside(e, c, finding);
      if (inside == Answer::yes) {
        offer(t, swapped, std::move(finding));
        continue;
      }
      if (inside == Answer::unknown && !swapped) out.undecided.push_back(t);
      if (out.same) continue;
      const double factor = swapped ? kSwappedFactor : 1.0, least = options.accept / 100 / factor;
      const bool enough = std::min(e.views[0].outside, c.views[0].outside) >= options.evidence;
      const auto may_be_similar = [&](const Limit& limit) { return factor * limit.score >= options.min_score; };
      const auto may_hold_variant = [&](const Limit& limit) { return enough && limit.coverage >= least; };
      const Limit rough = quick_limit(e, c);
      if (!may_be_similar(rough) && !may_hold_variant(rough)) continue;
      Contest contest{t, swapped, factor, false, std::make_unique<Scoring>(e, c)};
      const Limit limit = contest.scoring->limit();
      if (!may_be_similar(limit) && !may_hold_variant(limit)) continue;
      if (e.circuit.units.size() * c.circuit.units.size() > options.max_devices * options.max_devices) {
        if (!swapped) out.too_large.push_back(t);
        continue;
      }
      contest.inside = may_hold_variant(limit) && contest.scoring->search_places(least, options.kicks);
      if (may_be_similar(limit) || contest.inside) contests.push_back(std::move(contest));
    }
  }

  // Most promising first. Later ones are skipped once enough others are sure to be better.
  const auto score_to_beat = [&] {
    std::vector<double> scores(topologies.size(), 0);
    for (const Contest& x : contests) scores[x.topology] = std::max(scores[x.topology], x.score());
    const std::size_t rank = std::max<std::size_t>(options.top, 2) - 1;
    if (scores.size() <= rank) return options.min_score;
    std::nth_element(scores.begin(), scores.begin() + static_cast<std::ptrdiff_t>(rank), scores.end(), std::greater<>());
    return std::max(options.min_score, scores[rank]);
  };
  std::stable_sort(contests.begin(), contests.end(),
                   [](const Contest& x, const Contest& y) { return x.bound() > y.bound(); });
  for (Contest& x : contests) {
    if (x.bound() < score_to_beat()) break;
    x.scoring->search(options.starts, 0);
  }
  // Then whatever may still get on the list is searched harder. Who is far behind hardly ever catches up.
  constexpr double kReach = 10;
  const double in_reach = score_to_beat() - kReach;
  for (Contest& x : contests) {
    const bool may_win = x.score() >= in_reach;
    if (may_win || x.inside) x.scoring->search(may_win ? kMoreStarts * options.starts : 0, options.kicks);
  }
  for (const Contest& x : contests) {
    if (x.score() <= 0 || (x.score() < options.min_score && !x.inside)) continue;
    Finding f = x.scoring->finding();
    const double outside = topologies[x.topology].normal.views[0].outside, least = options.accept / 100 / x.factor;
    const bool nearly_all = f.coverage >= least && f.shared >= least * outside;
    if (nearly_all && x.score() < options.accept) f.verdict = Verdict::contains_variant;
    offer(x.topology, x.swapped, std::move(f));
  }
  for (std::optional<Entry>& e : best) {
    if (e) out.entries.push_back(std::move(*e));
  }
  return out;
}

/// Finds the examples that do the same. How a candidate behaves can depend on its sizes, not only on its topology.
std::shared_ptr<const SameFunction> Matcher::State::compare_function(const Cleaned& c, const std::optional<Hash>& hash,
                                                                     const Wiring& wiring) const {
  std::uint64_t sizes = 1;
  if (hash) {
    for (const Unit& u : c.units) sizes = mix(sizes + hash_number(u.size));
    for (const std::uint64_t key : {std::uint64_t{0}, sizes}) {
      if (auto known = function_kept.find({*hash, key})) return known;
    }
  }
  SameFunction out;
  const FunctionResult own = find_function(c);
  if (own.function) {
    std::vector<std::size_t> twins;
    for (const Function::Form& form : own.function->forms) {
      const auto [first, last] = by_function.equal_range(form.key);
      for (auto it = first; it != last; ++it) twins.push_back(it->second);
    }
    std::sort(twins.begin(), twins.end());
    twins.erase(std::unique(twins.begin(), twins.end()), twins.end());
    std::vector<PinPair> pins;
    std::optional<Prepared> prepared;
    for (const std::size_t e : twins) {
      if (!same_function(*examples[e].function, *own.function, pins)) continue;
      out.twins.push_back({e, pins});
      const std::size_t t = examples[e].topology;
      const auto same_topology = [&](const Entry& x) { return x.topology == t; };
      if (std::any_of(wiring.entries.begin(), wiring.entries.end(), same_topology) ||
          std::any_of(out.entries.begin(), out.entries.end(), same_topology)) {
        continue;
      }
      if (!prepared) prepared = prepare(c);
      Scoring scoring(topologies[t].normal, *prepared);
      scoring.search(kMoreStarts * options.starts, options.kicks);
      Entry entry{t, false, {}};
      if (scoring.score() > 0) entry.finding = scoring.finding();
      if (scoring.score() < options.min_score) entry.finding.verdict = Verdict::different;
      out.entries.push_back(std::move(entry));
    }
  }
  auto shared = std::make_shared<const SameFunction>(std::move(out));
  if (hash) function_kept.add({*hash, own.uses_sizes ? sizes : 0}, shared);
  return shared;
}

// -- from numbers to names --------------------------------------------------------------------------------------------

namespace {

double size_agreement(const Finding& f, const Parts& e, const Parts& c) {
  double sum = 0;
  int known = 0;
  for (const auto& [x, y] : f.parts) {
    const double a = e.list[x].size, b = c.list[y].size;
    if (a <= 0 || b <= 0) continue;
    sum += std::min(a, b) / std::max(a, b);
    ++known;
  }
  return known > 0 ? sum / known : -1;
}

/// "a", "a, b" or "a, b, c, d and 3 more"
std::string list_of(const std::vector<std::string>& names) {
  constexpr std::size_t kMost = 4;
  std::string text;
  for (std::size_t i = 0; i < std::min(names.size(), kMost); ++i) text += (i > 0 ? ", " : "") + names[i];
  return names.size() > kMost ? text + " and " + std::to_string(names.size() - kMost) + " more" : text;
}

/// Pins before internal nets, each in the order of the original circuit.
std::uint32_t original_order(const Cleaned& circuit, NetId n) {
  const CleanNet& net = circuit.nets[n];
  return net.source + (net.port ? 0 : static_cast<std::uint32_t>(circuit.source->nets.size()));
}

/// If one circuit is inside the other: what is different there from a clean copy?
std::vector<std::string> notes_about_place(const Finding& f, const Cleaned& e, const Cleaned& c) {
  const bool flip = f.verdict == Verdict::part_of;
  if (!flip && f.verdict != Verdict::contains) return {};
  const Cleaned &small = flip ? c : e, &big = flip ? e : c;
  const std::string of_small = flip ? "of the candidate" : "of the example";
  const std::string in_big = flip ? "in the example" : "in the candidate";
  const auto earlier = [&](NetId x, NetId y) { return original_order(small, x) < original_order(small, y); };

  std::map<NetId, std::vector<NetId>> placed;  // net of the big one -> nets of the small one
  for (const auto& [x, y] : f.nets) placed[flip ? x : y].push_back(flip ? y : x);
  using Remarks = std::vector<std::pair<NetId, std::string>>;
  Remarks tied, at_supply, tapped;
  for (auto& [there, nets] : placed) {
    std::sort(nets.begin(), nets.end(), earlier);
    std::string text = small.net_name(nets[0]);
    for (std::size_t k = 1; k < nets.size(); ++k) text += " = " + small.net_name(nets[k]);
    if (nets.size() > 1) tied.emplace_back(nets[0], text);
    const auto is_signal = [&](NetId n) { return small.nets[n].role == Role::signal; };
    if (big.nets[there].role != Role::signal && std::all_of(nets.begin(), nets.end(), is_signal)) {
      at_supply.emplace_back(nets[0], text + " = " + big.net_name(there));
    }
  }
  for (const NetId n : f.tapped) tapped.emplace_back(n, small.net_name(n));

  std::vector<std::string> out;
  const auto add = [&](const std::string& what, Remarks& remarks) {
    if (remarks.empty()) return;
    std::sort(remarks.begin(), remarks.end(), [&](const auto& x, const auto& y) { return earlier(x.first, y.first); });
    std::vector<std::string> texts;
    for (const auto& [net, text] : remarks) texts.push_back(text);
    out.push_back(what + ": " + list_of(texts));
  };
  add("pins " + of_small + " are tied together " + in_big, tied);
  add("pins " + of_small + " are connected to a supply " + in_big, at_supply);
  add("other devices are connected to inner nets " + of_small, tapped);
  return out;
}

/// A list sorted by a number that belongs to each item.
template <class T, class Key>
std::vector<T> sorted_by(const std::vector<T>& list, Key&& key) {
  std::vector<std::pair<std::uint32_t, std::size_t>> order;
  for (std::size_t i = 0; i < list.size(); ++i) order.emplace_back(key(list[i]), i);
  std::sort(order.begin(), order.end());
  std::vector<T> out;
  out.reserve(list.size());
  for (const auto& [k, i] : order) out.push_back(list[i]);
  return out;
}

}  // namespace

Result Matcher::State::report(const Circuit& candidate, const Cleaned& cleaned, const Wiring& wiring,
                              const SameFunction* function) const {
  Result out;
  out.candidate = candidate.name;
  out.source = candidate.source;
  out.devices = count_devices(cleaned);
  out.notes = cleaned.notes;
  const auto add_note = [&](const char* text, const std::vector<std::size_t>& about) {
    if (about.empty()) return;
    std::vector<std::string> names;
    for (const std::size_t t : about) names.push_back(examples[topologies[t].members[0]].source.name);
    out.notes.push_back(text + list_of(names));
  };
  if (cleaned.units.empty()) out.notes.push_back("there is nothing in it to compare");
  add_note("the search budget did not suffice to tell whether it is the same circuit: ", wiring.maybe_same);
  add_note("the search budget did not suffice to tell whether one contains the other: ", wiring.undecided);
  add_note("too large to be scored: ", wiring.too_large);
  add_note("inside it, but too small or too common to be a match: ", wiring.common);

  AllParts own(cleaned);
  struct Row {
    const Entry* entry;
    std::size_t example;
    double sizes;
    int proof;
    double score;  // as it is shown, so that the order never contradicts the numbers
    const SameFunction::Twin* twin;
  };
  std::vector<Row> rows;
  const auto add = [&](const Entry& entry, bool only_twins) {
    const Finding& f = entry.finding;
    const int proof = f.verdict == Verdict::identical ? 2 : f.verdict == Verdict::equivalent ? 1 : 0;
    for (const std::size_t member : topologies[entry.topology].members) {
      const SameFunction::Twin* twin = nullptr;
      for (std::size_t k = 0; function != nullptr && k < function->twins.size(); ++k) {
        if (function->twins[k].example == member) twin = &function->twins[k];
      }
      if (only_twins && twin == nullptr) continue;
      AllParts parts(entry.swapped ? examples[member].mirror : examples[member].normal);
      rows.push_back({&entry, member, size_agreement(f, parts.get(f.numbering), own.get(f.numbering)), proof,
                      std::round(f.score * 10) / 10, twin});
    }
  };
  for (const Entry& entry : wiring.entries) add(entry, false);
  if (function != nullptr) {
    for (const Entry& entry : function->entries) add(entry, true);
  }
  std::sort(rows.begin(), rows.end(), [](const Row& x, const Row& y) {
    if ((x.twin != nullptr) != (y.twin != nullptr)) return x.twin != nullptr;
    if (x.score != y.score) return x.score > y.score;
    if (x.proof != y.proof) return x.proof > y.proof;
    return x.sizes != y.sizes ? x.sizes > y.sizes : x.example < y.example;
  });

  if (!rows.empty()) {
    const Finding& best = rows.front().entry->finding;
    double second = 0;  // of another circuit: examples that only differ in size do not compete with each other
    for (const Row& r : rows) {
      if (r.entry->topology != rows.front().entry->topology) second = std::max(second, r.entry->finding.score);
    }
    if (wiring.same) {
      out.status = Status::same;
    } else if (rows.front().twin != nullptr) {
      out.status = Status::same_function;
    } else if (best.score >= options.accept && best.score - second >= options.margin &&
               evidence(*rows.front().entry) >= options.evidence) {
      out.status = Status::likely;
    } else {
      out.status = Status::review;
    }
  } else if (!wiring.maybe_same.empty() || !wiring.undecided.empty() || !wiring.too_large.empty()) {
    out.status = Status::review;  // not known, see the notes
  }

  std::size_t scored = 0;
  for (const Row& r : rows) {
    const Finding& f = r.entry->finding;
    if (r.twin == nullptr && !is_proven(f.verdict) && ++scored > options.top) continue;
    const Cleaned& example = r.entry->swapped ? examples[r.example].mirror : examples[r.example].normal;
    AllParts theirs(example);
    const Parts &parts_e = theirs.get(f.numbering), &parts_c = own.get(f.numbering);
    Match m;
    m.example = r.example;
    m.name = examples[r.example].source.name;
    m.verdict = f.verdict;
    m.swapped = r.entry->swapped;
    m.same_function = r.twin != nullptr;
    m.score = f.score;
    m.coverage = f.coverage;
    m.purity = f.purity;
    m.shared = evidence(*r.entry);
    m.size_agreement = r.sizes;
    // Everything is listed in the order of the original circuit, pins before internal nets.
    const auto net_e = [&](NetId n) { return original_order(example, n); };
    const auto device_e = [&](std::uint32_t part) { return devices_of(example, parts_e, part).front(); };
    const auto device_c = [&](std::uint32_t part) { return devices_of(cleaned, parts_c, part).front(); };
    if (r.twin != nullptr) {
      for (const PinPair& p : sorted_by(r.twin->pins, [&](const PinPair& x) { return net_e(x.a); })) {
        m.pins.emplace_back(example.net_name(p.a), cleaned.net_name(p.b));
        if (p.inverted) m.notes.push_back("its output " + m.pins.back().second + " is inverted");
      }
    }
    for (const auto& [x, y] : sorted_by(f.nets, [&](const auto& pair) { return net_e(pair.first); })) {
      m.nets.emplace_back(example.net_name(x), cleaned.net_name(y));
    }
    for (const auto& [x, y] : sorted_by(f.parts, [&](const auto& pair) { return device_e(pair.first); })) {
      m.devices.emplace_back(describe(example, parts_e, x), describe(cleaned, parts_c, y));
    }
    for (const std::uint32_t x : sorted_by(f.missing, device_e)) m.missing.push_back(describe(example, parts_e, x));
    for (const std::uint32_t y : sorted_by(f.extra, device_c)) m.extra.push_back(describe(cleaned, parts_c, y));
    for (const Finding::Rewired& w : sorted_by(f.rewired, [&](const Finding::Rewired& x) { return device_e(x.example); })) {
      const auto nets = [&](const std::vector<NetId>& list) {
        std::string text;
        for (const NetId n : list) {
          text += (text.empty() ? "" : " - ") + (n == kNone ? "(no counterpart)" : cleaned.net_name(n));
        }
        return text;
      };
      m.rewired.push_back(describe(example, parts_e, w.example).label() + " = " +
                          describe(cleaned, parts_c, w.candidate).label() +
                          (w.gate ? ": its gate is " : ": connects ") + nets(w.have) +
                          (w.gate ? ", the example would put it on " : ", the example would give ") + nets(w.want));
    }
    m.notes.insert(m.notes.end(), f.notes.begin(), f.notes.end());
    for (std::string& note : notes_about_place(f, example, cleaned)) m.notes.push_back(std::move(note));
    out.matches.push_back(std::move(m));
  }
  return out;
}

// -- the public class -------------------------------------------------------------------------------------------------

Matcher::Matcher(Options options) : state_(std::make_unique<State>()) { state_->options = std::move(options); }
Matcher::~Matcher() = default;
Matcher::Matcher(Matcher&&) noexcept = default;
Matcher& Matcher::operator=(Matcher&&) noexcept = default;

const Options& Matcher::options() const { return state_->options; }
std::size_t Matcher::examples() const { return state_->examples.size(); }

std::size_t Matcher::add_example(const Circuit& circuit) {
  State& s = *state_;
  const std::size_t number = s.examples.size();
  s.examples.push_back({circuit, {}, {}, 0, std::nullopt});
  Example& example = s.examples.back();
  try {
    example.normal = clean_up(example.source, s.options);
  } catch (...) {
    s.examples.pop_back();
    throw;
  }
  const auto hash = put_in_canonical_order(example.normal);
  if (s.options.try_swapped) example.mirror = mirrored(example.normal, s.options.types);
  if (s.options.compare_function) example.function = find_function(example.normal).function;
  if (example.function) {
    for (const Function::Form& form : example.function->forms) s.by_function.emplace(form.key, number);
  }
  s.wiring_kept.clear();
  s.function_kept.clear();
  if (hash) {
    const auto [it, added] = s.by_hash.try_emplace(*hash, s.topologies.size());
    if (!added) {
      example.topology = it->second;
      s.topologies[it->second].members.push_back(number);
      return number;
    }
  }
  example.topology = s.topologies.size();
  const std::size_t t = s.topologies.size();
  s.topologies.push_back({prepare(example.normal), std::nullopt, {number}, 0});
  s.topologies[t].loops = count_loops(s.topologies[t].normal.views[0]);
  for (const std::uint64_t key : s.topologies[t].normal.keys) s.by_key[0].emplace(key, t);
  if (s.options.try_swapped) {
    s.topologies[t].mirror = prepare(example.mirror);
    for (const std::uint64_t key : s.topologies[t].mirror->keys) s.by_key[1].emplace(key, t);
  }
  return number;
}

Result Matcher::match(const Circuit& candidate) const {
  const State& s = *state_;
  Cleaned cleaned = clean_up(candidate, s.options);
  const auto hash = put_in_canonical_order(cleaned);
  std::shared_ptr<const Wiring> wiring = hash ? s.wiring_kept.find(*hash) : nullptr;
  if (wiring == nullptr) {
    wiring = std::make_shared<const Wiring>(s.compare_wiring(prepare(cleaned)));
    if (hash) s.wiring_kept.add(*hash, wiring);
  }
  std::shared_ptr<const SameFunction> function;
  if (!wiring->same && !s.by_function.empty()) function = s.compare_function(cleaned, hash, *wiring);
  return s.report(candidate, cleaned, *wiring, function.get());
}

namespace {

/// Runs jobs on several threads and hands over their results in order. `next` returns an empty job at the end.
/// After an exception, no new jobs are started, but the results of all earlier ones are still handed over.
void run_in_order(unsigned threads, const std::function<std::function<Result()>()>& next,
                  const std::function<void(Result&&)>& done) {
  // Results are stored until all earlier ones have been delivered. A thread that gets too far ahead waits, so that memory
  // stays bounded.
  std::mutex mutex;
  std::condition_variable room;
  std::map<std::size_t, Result> waiting;
  std::size_t taken = 0, delivered = 0;
  bool finished = false;   // there are no more jobs
  bool delivering = true;  // false once `done` has thrown
  std::exception_ptr error;
  const std::size_t most_waiting = 64 * std::size_t{threads};

  const auto work = [&] {
    std::unique_lock<std::mutex> lock(mutex);
    try {
      for (;;) {
        room.wait(lock, [&] { return finished || taken < delivered + most_waiting; });
        const std::function<Result()> job = finished ? nullptr : next();
        if (job == nullptr) break;
        const std::size_t number = taken++;
        lock.unlock();
        Result result = job();
        lock.lock();
        waiting.emplace(number, std::move(result));
        while (delivering && !waiting.empty() && waiting.begin()->first == delivered) {
          delivering = false;
          done(std::move(waiting.begin()->second));
          delivering = true;
          waiting.erase(waiting.begin());
          ++delivered;
        }
        room.notify_all();
      }
    } catch (...) {
      if (!lock.owns_lock()) lock.lock();
      if (error == nullptr) error = std::current_exception();
    }
    finished = true;
    room.notify_all();
  };
  std::vector<std::thread> pool;
  pool.reserve(threads);
  try {
    for (unsigned i = 1; i < threads; ++i) pool.emplace_back(work);
  } catch (const std::system_error&) {
    // The system does not allow that many threads. The others do the work.
  }
  work();
  for (std::thread& t : pool) t.join();
  if (error != nullptr) std::rethrow_exception(error);
}

unsigned thread_count(const Options& options) {
  return options.threads > 0 ? static_cast<unsigned>(options.threads) : std::max(1u, std::thread::hardware_concurrency());
}

}  // namespace

std::vector<Result> Matcher::match_all(const std::vector<Circuit>& candidates) const {
  std::vector<Result> out;
  out.reserve(candidates.size());
  std::size_t next = 0;
  run_in_order(
      thread_count(state_->options),
      [&]() -> std::function<Result()> {
        if (next == candidates.size()) return nullptr;
        return [this, &c = candidates[next++]] { return match(c); };
      },
      [&](Result&& r) { out.push_back(std::move(r)); });
  return out;
}

void Matcher::match_stream(const std::function<Loader()>& next, const std::function<void(Result&&)>& done) const {
  run_in_order(
      thread_count(state_->options),
      [&]() -> std::function<Result()> {
        Loader load = next();
        if (load == nullptr) return nullptr;
        return [this, load = std::move(load)] { return match(load()); };
      },
      done);
}

}  // namespace sgm
