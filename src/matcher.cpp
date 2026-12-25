#include "sgm/matcher.h"

#include <algorithm>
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

namespace {

bool is_of_type(MatchType type, Verdict verdict, bool swapped, bool same_function) {
  switch (type) {
    case MatchType::same: return !swapped && (verdict == Verdict::identical || verdict == Verdict::equivalent);
    case MatchType::same_function: return same_function;
    case MatchType::contains: return !swapped && verdict == Verdict::contains;
    case MatchType::part_of: return !swapped && verdict == Verdict::part_of;
    case MatchType::contains_variant: return !swapped && verdict == Verdict::contains_variant;
    case MatchType::similar: return !swapped && verdict == Verdict::similar;
    case MatchType::swapped: return swapped;
  }
  return false;
}

}  // namespace

bool Match::is(MatchType type) const { return is_of_type(type, verdict, swapped, same_function); }

std::string DeviceGroup::label() const {
  if (names.empty()) return "";
  return names.front() + (names.size() > 1 ? " (+" + std::to_string(names.size() - 1) + " merged)" : "");
}

namespace {

constexpr double kSwappedFactor = 0.9;  // a match that needs N and P exchanged is worth less
constexpr double kLeastShare = 0.4;     // of Options::evidence. What has less in common is not worth a word
constexpr int kMoreStarts = 10;         // times Options::starts, for what may be listed

using Hash = std::pair<std::uint64_t, std::uint64_t>;

/// The parts of a circuit in all numberings.
struct AllParts {
  explicit AllParts(const Cleaned& circuit) : circuit_(circuit) {}
  const Parts& get(Numbering numbering) {
    std::optional<Parts>& p = parts_[static_cast<std::size_t>(numbering)];
    if (p) return *p;
    if (numbering == Numbering::units) return p.emplace(single_parts(circuit_));
    if (numbering == Numbering::chains) return p.emplace(find_chains(circuit_).parts);
    Trees trees = find_trees(circuit_);
    if (numbering == Numbering::alternatives) add_alternatives(circuit_, trees);
    return p.emplace(std::move(trees.parts));
  }
  const Cleaned& circuit() const { return circuit_; }

 private:
  const Cleaned& circuit_;
  std::optional<Parts> parts_[4];  // by Numbering
};

constexpr Keep kAllVersions[] = {Keep::what_works, Keep::as_transistors, Keep::all_devices, Keep::as_written};

/// A circuit after clean-up, in all versions that differ from each other.
struct Versions {
  std::optional<Cleaned> of[std::size(kAllVersions)];  ///< by Keep. The first one is always there
  Keep literal = Keep::what_works;           ///< the one that is the same as the circuit as written
  std::optional<Hash> hash, hash_of_usual;  ///< only circuits with the same wiring share it, in every version or the usual one

  const Cleaned& usual() const { return *of[0]; }
  const std::optional<Cleaned>& get(Keep keep) const { return of[static_cast<std::size_t>(keep)]; }
  /// What works, in the form in which it is also in the versions with all devices.
  Keep core() const { return get(Keep::as_transistors) ? Keep::as_transistors : Keep::what_works; }
};

Versions make_versions(const Circuit& circuit, const Options& options) {
  Versions out;
  std::map<Hash, Keep> known;
  Hash all{0, 0};
  bool is_known = true;
  for (const Keep keep : kAllVersions) {
    if (keep == Keep::as_transistors && !out.usual().has_mos_capacitors) continue;
    Cleaned c = clean_up(circuit, options, keep);
    // If one version took too much effort, the others would, too. And they are of no use for a hash then.
    const auto hash = put_in_canonical_order(c, is_known ? kUsualWork : 0);
    if (keep == Keep::what_works) out.hash_of_usual = hash;
    out.literal = keep;
    if (hash) {
      const auto [it, is_new] = known.try_emplace(*hash, keep);
      out.literal = it->second;
      if (!is_new) continue;
      const auto number = static_cast<std::uint64_t>(keep) + 1;
      all = {combine(combine(all.first, number), hash->first), combine(combine(all.second, number), hash->second)};
    }
    is_known = is_known && hash;
    const bool is_literal = c.is_literal;
    out.of[static_cast<std::size_t>(keep)] = std::move(c);
    if (is_literal) break;  // so that the others are the same
  }
  if (is_known) out.hash = all;
  return out;
}

Versions mirrored(const Versions& versions, const DeviceTypes& types) {
  Versions out;
  out.literal = versions.literal;
  for (std::size_t k = 0; k < std::size(versions.of); ++k) {
    if (versions.of[k]) out.of[k] = mirrored(*versions.of[k], types);
  }
  return out;
}

/// An example with everything that is needed to compare it.
struct Pattern {
  explicit Pattern(const Versions& versions)
      : usual(prepare(versions.usual())), literal(versions.literal), core(versions.core()) {
    for (const Keep keep : kAllVersions) {
      if (keep == Keep::what_works || !versions.get(keep)) continue;
      others.emplace_back(keep, make_provable(*versions.get(keep), keep == Keep::all_devices));
    }
  }
  Version get(Keep keep) const {
    for (const auto& [k, provable] : others) {
      if (k == keep) return {usual, provable, keep};
    }
    return {usual, usual, Keep::what_works};
  }
  Prepared usual;
  std::vector<std::pair<Keep, Provable>> others;
  Keep literal, core;  // see Versions
};

/// Examples that have the same topology are compared once. They only differ in names and sizes.
struct Topology {
  Pattern normal;
  std::optional<Pattern> mirror;  // with N and P exchanged
  std::vector<std::size_t> members;
  std::size_t loops;   // closed loops of its wiring
  std::size_t family;  // the first topology that is the same after clean-up, but may have other dummies
};

struct Example {
  Circuit source;
  Versions normal, mirror;
  std::size_t topology = 0;
  std::optional<Function> function;
};

/// What the comparison of the wiring says about an example topology.
struct Entry {
  std::size_t topology;
  bool swapped;
  Finding finding;
  bool is_same() const { return is_of_type(MatchType::same, finding.verdict, swapped, false); }
};

/// Example topologies about which something is to be said, each of them once, and whether that is only true with N and P
/// exchanged.
class Mentions {
 public:
  void add(std::size_t topology, bool swapped) {
    const auto it = list_.emplace(topology, swapped).first;
    it->second = it->second && swapped;
  }
  bool empty() const { return list_.empty(); }
  auto begin() const { return list_.begin(); }
  auto end() const { return list_.end(); }

 private:
  std::map<std::size_t, bool> list_;
};

/// How far the wiring is compared. Each step includes the ones before, because what is proven is never scored.
enum class Depth : std::uint8_t { same, inside, likeness };

/// The result for a candidate topology.
struct Wiring {
  Depth depth = Depth::likeness;
  std::vector<Entry> entries;
  bool same = false;    ///< the entries are proven to be the same circuit
  Mentions maybe_same;  ///< the test for being the same ran out of its budget
  Mentions undecided;   ///< the same for the containment test
  Mentions too_large;   ///< not scored
  Mentions common;      ///< inside, but that is not worth listing
};

/// The examples that do the same as a candidate.
struct SameFunction {
  struct Twin {
    std::size_t example;
    std::vector<PinPair> pins;
  };
  std::vector<Twin> twins;
  std::vector<std::pair<NetId, NetId>> opposites;  ///< see Function::opposites()
  std::vector<Entry> entries;  ///< for topologies that are too different in wiring to be among Wiring::entries
  std::optional<Wiring> complete;  ///< takes the place of the wiring if there are twins and it was not compared completely,
                                   ///< so that what is said about them does not depend on what was asked for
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
  std::map<Hash, std::size_t> by_hash, by_usual_hash;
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

  bool wants(MatchType type) const {
    return options.only.empty() || std::find(options.only.begin(), options.only.end(), type) != options.only.end();
  }
  bool is_wanted(const Entry& entry, bool same_function = false) const {
    const auto fits = [&](MatchType type) { return is_of_type(type, entry.finding.verdict, entry.swapped, same_function); };
    return options.only.empty() || std::any_of(options.only.begin(), options.only.end(), fits);
  }
  double evidence(const Entry& entry) const;
  bool is_worth_listing(const Entry& entry) const;
  bool may_be_likely(const Entry& entry) const;  // if no other example is close
  Wiring compare_wiring(const Versions& candidate, Depth depth) const;
  Wiring compare_wiring(const Versions& candidate) const;  // as far as it is needed
  std::shared_ptr<const SameFunction> compare_function(const Versions& candidate, const Wiring& wiring) const;
  Result report(const Circuit& candidate, const Versions& versions, const Wiring& wiring,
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

/// Is this share of the example there, also of what lies outside its ordinary gates?
template <class T>  // Finding or Limit
bool is_nearly_all(const T& found, const Prepared& example, double least) {
  return found.coverage >= least && found.shared >= least * example.views[0].outside;
}

}  // namespace

/// The connections in common that say something. If the example itself is hardly more than a gate, the gates of the
/// candidate are what it must be told apart from.
double Matcher::State::evidence(const Entry& entry) const {
  const bool is_gate = topologies[entry.topology].normal.usual.views[0].outside < kLeastShare * options.evidence;
  return is_gate ? entry.finding.shared_c : entry.finding.shared;
}

/// Small things resemble each other, and all logic circuits consist of the same gates. That is no news. Neither is a
/// resemblance without closed loops: chains and trees of gates can be laid over nearly every circuit.
bool Matcher::State::is_worth_listing(const Entry& entry) const {
  constexpr double kRound = 1e-6;
  constexpr std::size_t kLoops = 2;
  const Verdict verdict = entry.finding.verdict;
  const double all = topologies[entry.topology].normal.usual.views[0].outside;
  const double shared = evidence(entry) + kRound, least = kLeastShare * options.evidence;
  const bool is_gate = all < least;  // the example is hardly more than one
  const bool good = entry.finding.score >= options.min_score;
  if (verdict == Verdict::identical || verdict == Verdict::equivalent) return good || !entry.swapped;
  if (verdict == Verdict::contains) {
    if (is_gate) return good && !entry.swapped;  // it really is there
    const double enough = entry.finding.loose ? options.evidence : std::min(all, options.evidence);
    return shared >= least && (good || shared >= enough);
  }
  const std::size_t needed = options.evidence > 0 ? std::min(topologies[entry.topology].loops, kLoops) : 0;
  const bool closed = entry.finding.loops >= needed;
  if (verdict == Verdict::contains_variant) return closed && shared >= options.evidence;
  return good && shared >= (is_gate ? options.evidence : least) && (closed || entry.finding.score >= options.accept);
}

bool Matcher::State::may_be_likely(const Entry& entry) const {
  return entry.finding.score >= options.accept && evidence(entry) >= options.evidence;
}

Wiring Matcher::State::compare_wiring(const Versions& candidate) const {
  const bool likeness = wants(MatchType::contains_variant) || wants(MatchType::similar) || wants(MatchType::swapped);
  const bool inside = wants(MatchType::contains) || wants(MatchType::part_of);
  const Depth depth = likeness ? Depth::likeness : inside ? Depth::inside : Depth::same;
  Wiring out = compare_wiring(candidate, depth);
  // Whether something is LIKELY depends on all other examples, also on likenesses that nobody asked for.
  const auto needs_more = [&](const Entry& entry) { return is_wanted(entry) && may_be_likely(entry); };
  if (depth < Depth::likeness && !out.same && std::any_of(out.entries.begin(), out.entries.end(), needs_more)) {
    out = compare_wiring(candidate, Depth::likeness);
  }
  return out;
}

Wiring Matcher::State::compare_wiring(const Versions& candidate, Depth depth) const {
  Wiring out;
  out.depth = depth;
  if (candidate.usual().units.empty()) return out;
  Prepared c = prepare(candidate.usual());
  std::vector<std::optional<Entry>> best(topologies.size());
  const auto offer = [&](std::size_t t, bool swapped, Finding&& f) {  // true if it is worth listing
    if (swapped) {
      f.score *= kSwappedFactor;
      f.notes.push_back("matches with NMOS and PMOS exchanged");
    }
    Entry entry{t, swapped, std::move(f)};
    if (!is_worth_listing(entry)) return false;
    // That an example is in the candidate says more than that the candidate is a part of it, if both are true.
    const auto is_piece = [](const Entry& x) { return x.finding.verdict == Verdict::part_of; };
    if (!best[t] || (is_piece(*best[t]) != is_piece(entry) ? is_piece(*best[t])
                                                           : entry.finding.score > best[t]->finding.score + 0.05)) {
      best[t] = std::move(entry);
    }
    return true;
  };

  // Is it one of the examples, or one of them with N and P exchanged?
  std::vector<char> is_same[2];
  Finding finding;
  for (const bool swapped : {false, true}) {
    is_same[swapped].assign(topologies.size(), 0);
    for (const std::size_t t : with_common_key(c, swapped)) {
      if (is_same[false][t]) continue;
      const Pattern& e = swapped ? *topologies[t].mirror : topologies[t].normal;
      const Answer same = prove_same(e.usual, c, finding, options.effort);
      if (same == Answer::unknown) out.maybe_same.add(t, swapped);
      if (same != Answer::yes) continue;
      is_same[swapped][t] = 1;
      out.same = out.same || !swapped;
      offer(t, swapped, std::move(finding));
    }
  }

  // Is one inside the other?
  struct Pair {
    std::size_t topology;
    bool swapped;
    bool is_inside = false;  // the example has been found in the candidate, and that is worth listing
    bool is_piece = false;   // the same for the candidate in the example
  };
  std::vector<Pair> open;  // those that are not settled yet
  const auto pattern = [&](const Pair& p) -> const Pattern& {
    return p.swapped ? *topologies[p.topology].mirror : topologies[p.topology].normal;
  };
  Mentions undecided;
  std::vector<char> is_somewhere(topologies.size(), 0), is_common(topologies.size(), 0);
  const auto add = [&](Pair& p, const Version& e, const Version& there, Answer inside) {
    const std::size_t t = p.topology;
    if (inside == Answer::unknown) undecided.add(t, p.swapped);
    if (inside != Answer::yes) return;
    const bool contains = finding.verdict == Verdict::contains, loose = finding.loose;
    const bool is_listed = offer(t, p.swapped, std::move(finding));
    p.is_inside = p.is_inside || (contains && is_listed);
    p.is_piece = p.is_piece || (!contains && is_listed);
    if (!contains || is_listed || p.swapped) return;
    is_somewhere[t] = 1;
    // With pins tied together, a tiny example is in nearly everything. That is not worth a word.
    const bool is_tiny = topologies[t].normal.usual.views[0].outside < options.evidence;
    is_common[t] = is_common[t] || !loose || !is_tiny || is_inside_untied(e, there, options.effort);
  };
  for (std::size_t t = 0; depth >= Depth::inside && t < topologies.size(); ++t) {
    if (is_same[false][t] || topologies[t].normal.usual.circuit.units.empty()) continue;
    for (const bool swapped : {false, true}) {
      if (swapped && (!topologies[t].mirror || is_same[true][t])) continue;
      Pair p{t, swapped};
      const Pattern& e = pattern(p);
      add(p, e.get(Keep::what_works), {c, c, Keep::what_works}, prove_inside(e.usual, c, finding, options.effort));
      if (!p.is_inside || e.literal != Keep::what_works) open.push_back(p);
    }
  }

  // If the pins of the smaller one are tied to a supply or to each other in the bigger one, or left open, then some of its
  // devices do nothing there, or the same as others. So what makes the smaller one is also looked for among all devices of
  // the bigger one. At last, both are compared as they are written. That finds every literal copy, wherever its pins go, and
  // sometimes explains more of the bigger one. The proof that explains the most counts.
  for (const Keep keep : kAllVersions) {
    if (!candidate.get(keep) || open.empty()) continue;
    std::optional<Provable> other;
    if (keep != Keep::what_works) {
      c.plain = c.folded = ProofGraph();  // large circuits need the memory
      other = make_provable(*candidate.get(keep), keep == Keep::all_devices);
    }
    const Version there{c, other ? *other : c, keep};
    const bool is_literal = keep == candidate.literal;
    for (Pair& p : open) {
      const Pattern& e = pattern(p);
      const auto contains = [&](Keep k) { add(p, e.get(k), there, prove_contains(e.get(k), there, finding, options.effort)); };
      const auto part_of = [&](Keep k) { add(p, e.get(k), there, prove_part_of(e.get(k), there, finding, options.effort)); };
      const bool try_core = keep != Keep::what_works && !p.is_inside;
      if (try_core) contains(e.core);
      if (is_literal && e.literal != Keep::what_works && !(try_core && e.literal == e.core)) contains(e.literal);
      if (keep == candidate.core()) {
        for (const auto& [k, provable] : e.others) {
          const std::optional<Entry>& known = best[p.topology];
          if (!p.is_piece && (!known || known->finding.verdict == Verdict::part_of)) part_of(k);
        }
      } else if (is_literal && !p.is_inside) {
        part_of(e.literal);
      }
    }
    const auto is_settled = [&](const Pair& p) {
      return p.is_inside && (keep >= candidate.literal || pattern(p).literal == Keep::what_works);
    };
    open.erase(std::remove_if(open.begin(), open.end(), is_settled), open.end());
  }

  // The other pairs are scored, unless a bound rules them out, or it is already known what the candidate is. A proof says
  // more than any likeness, also than one with N and P exchanged. But if all that was found is a copy that is too small to be
  // listed, such as one that is switched off, there may be something better.
  std::vector<Contest> contests;
  for (const Pair& p : open) {
    if (depth < Depth::likeness || out.same || best[p.topology]) continue;
    const Prepared& e = pattern(p).usual;
    const double factor = p.swapped ? kSwappedFactor : 1.0, least = options.accept / 100 / factor;
    const bool enough = std::min(e.views[0].outside, c.views[0].outside) >= options.evidence;
    const auto may_be_similar = [&](const Limit& limit) { return factor * limit.score >= options.min_score; };
    const auto may_hold_variant = [&](const Limit& limit) { return enough && is_nearly_all(limit, e, least); };
    const Limit rough = quick_limit(e, c);
    if (!may_be_similar(rough) && !may_hold_variant(rough)) continue;
    Contest contest{p.topology, p.swapped, factor, false, std::make_unique<Scoring>(e, c)};
    const Limit limit = contest.scoring->limit();
    if (!may_be_similar(limit) && !may_hold_variant(limit)) continue;
    if (e.circuit.units.size() * c.circuit.units.size() > options.max_devices * options.max_devices) {
      out.too_large.add(p.topology, p.swapped);
      continue;
    }
    contest.inside = may_hold_variant(limit) && contest.scoring->search_places(least, options.kicks);
    if (may_be_similar(limit) || contest.inside) contests.push_back(std::move(contest));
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
    const bool nearly_all = is_nearly_all(f, topologies[x.topology].normal.usual, options.accept / 100 / x.factor);
    if (nearly_all && x.score() < options.accept) f.verdict = Verdict::contains_variant;
    offer(x.topology, x.swapped, std::move(f));
  }
  for (const auto& [t, swapped] : undecided) {
    if (!is_somewhere[t] && !(best[t] && is_proven(best[t]->finding.verdict))) out.undecided.add(t, swapped);
  }
  for (std::size_t t = 0; t < topologies.size(); ++t) {
    if (is_common[t] && !best[t]) out.common.add(t, false);
    if (best[t]) out.entries.push_back(std::move(*best[t]));
  }
  return out;
}

/// Finds the examples that do the same. How a candidate behaves can depend on its sizes, not only on its topology.
std::shared_ptr<const SameFunction> Matcher::State::compare_function(const Versions& candidate, const Wiring& wiring) const {
  const Cleaned& c = candidate.usual();
  const std::optional<Hash>& hash = candidate.hash;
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
    out.opposites = own.function->opposites();
    std::vector<std::size_t> twins;
    for (const Function::Form& form : own.function->forms) {
      const auto [first, last] = by_function.equal_range(form.key);
      for (auto it = first; it != last; ++it) twins.push_back(it->second);
    }
    std::sort(twins.begin(), twins.end());
    twins.erase(std::unique(twins.begin(), twins.end()), twins.end());
    std::vector<PinPair> pins;
    std::optional<Prepared> prepared;
    const Wiring* known = &wiring;
    for (const std::size_t e : twins) {
      const std::size_t t = examples[e].topology;
      const auto same_topology = [t](const Entry& x) { return x.topology == t; };
      const auto is_same = [t](const Entry& x) { return x.topology == t && x.is_same(); };
      if (std::any_of(known->entries.begin(), known->entries.end(), is_same)) continue;  // no news that it does the same
      if (!same_function(*examples[e].function, *own.function, pins)) continue;
      out.twins.push_back({e, pins});
      if (known->depth < Depth::likeness) known = &out.complete.emplace(compare_wiring(candidate, Depth::likeness));
      if (std::any_of(known->entries.begin(), known->entries.end(), same_topology) ||
          std::any_of(out.entries.begin(), out.entries.end(), same_topology)) {
        continue;
      }
      if (!prepared) prepared = prepare(c);
      Scoring scoring(topologies[t].normal.usual, *prepared);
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

/// How well the sizes agree, or -1 if none are known. Devices of a circuit that is inside the other one can share a place
/// there. Then they are in parallel.
double size_agreement(const Finding& f, AllParts& e, AllParts& c) {
  const bool flip = f.verdict == Verdict::part_of;
  AllParts &small = flip ? c : e, &big = flip ? e : c;
  std::map<std::uint32_t, double> size_at;  // part of the bigger circuit -> what the other one has there
  for (const auto& [x, y] : f.parts) {
    const Part& part = small.get(f.numbering).list[flip ? y : x];
    const auto [it, is_first] = size_at.try_emplace(flip ? x : y, part.size);
    if (!is_first) it->second = joined_size(small.circuit().units[part.unit].behaviour, false, it->second, part.size);
  }
  double sum = 0;
  int known = 0;
  for (const auto& [place, a] : size_at) {
    const double b = big.get(f.numbering).list[place].size;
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
  Remarks tied, at_supply, unused, tapped;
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
  for (const NetId n : f.unused) unused.emplace_back(n, small.net_name(n));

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
  add("pins " + of_small + " are not connected with anything " + in_big, unused);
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

Result Matcher::State::report(const Circuit& candidate, const Versions& versions, const Wiring& wiring,
                              const SameFunction* function) const {
  const Cleaned& cleaned = versions.usual();
  Result out;
  out.candidate = candidate.name;
  out.source = candidate.source;
  out.devices = count_devices(cleaned);
  out.notes = cleaned.notes;
  const auto add_note = [&](const char* text, const Mentions& about) {
    if (about.empty()) return;
    std::vector<std::string> names;
    for (const auto& [t, swapped] : about) {
      names.push_back(examples[topologies[t].members[0]].source.name + (swapped ? " with NMOS and PMOS exchanged" : ""));
    }
    out.notes.push_back(text + list_of(names));
  };
  if (cleaned.units.empty()) out.notes.push_back("there is nothing in it to compare");
  add_note("the search budget did not suffice to tell whether it is the same circuit: ", wiring.maybe_same);
  add_note("the search budget did not suffice to tell whether one contains the other: ", wiring.undecided);
  add_note("too large to be scored: ", wiring.too_large);
  add_note("inside it, but too small or too common to be a match: ", wiring.common);

  std::optional<AllParts> own[std::size(kAllVersions)];  // by version
  const auto parts_of_candidate = [&](const Finding& f) -> AllParts& {
    std::optional<AllParts>& parts = own[static_cast<std::size_t>(f.version_c)];
    if (!parts) parts.emplace(*versions.get(f.version_c));
    return *parts;
  };
  const auto example_of = [&](const Entry& entry, std::size_t example) -> const Cleaned& {
    return *(entry.swapped ? examples[example].mirror : examples[example].normal).get(entry.finding.version_e);
  };
  struct Row {
    const Entry* entry;
    std::size_t example;
    double sizes;
    int proof;
    double score;  // as it is shown, so that the order never contradicts the numbers
    const SameFunction::Twin* twin;
    int rank() const { return entry->is_same() ? 2 : twin != nullptr ? 1 : 0; }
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
      AllParts parts(example_of(entry, member));
      rows.push_back({&entry, member, size_agreement(f, parts, parts_of_candidate(f)), proof,
                      std::round(f.score * 10) / 10, twin});
    }
  };
  for (const Entry& entry : wiring.entries) add(entry, false);
  if (function != nullptr) {
    for (const Entry& entry : function->entries) add(entry, true);
  }
  std::sort(rows.begin(), rows.end(), [](const Row& x, const Row& y) {
    if (x.rank() != y.rank()) return x.rank() > y.rank();
    if (x.score != y.score) return x.score > y.score;
    if (x.proof != y.proof) return x.proof > y.proof;
    return x.sizes != y.sizes ? x.sizes > y.sizes : x.example < y.example;
  });

  const auto is_listed = [&](const Row& r) { return is_wanted(*r.entry, r.twin != nullptr); };
  const auto best = std::find_if(rows.begin(), rows.end(), is_listed);
  if (best != rows.end()) {
    double second = 0;  // of another circuit: examples that only differ in size do not compete with each other
    const auto family = [&](const Row& r) { return topologies[r.entry->topology].family; };
    for (const Row& r : rows) {
      if (family(r) != family(*best)) second = std::max(second, r.entry->finding.score);
    }
    if (best->entry->is_same()) {
      out.status = Status::same;
    } else if (best->twin != nullptr) {
      out.status = Status::same_function;
    } else if (may_be_likely(*best->entry) && best->entry->finding.score - second >= options.margin) {
      out.status = Status::likely;
    } else {
      out.status = Status::review;
    }
  } else {
    const bool swapped = wants(MatchType::swapped), inside = wants(MatchType::contains) || wants(MatchType::part_of);
    const bool is_open = ((wants(MatchType::same) || swapped) && !wiring.maybe_same.empty()) ||
                         ((inside || swapped) && !wiring.undecided.empty()) || !wiring.too_large.empty();
    if (is_open) out.status = Status::review;  // not known, see the notes
  }

  std::size_t scored = 0;
  for (const Row& r : rows) {
    const Finding& f = r.entry->finding;
    if (r.twin == nullptr && !is_proven(f.verdict) && ++scored > options.top) continue;
    if (!is_listed(r)) continue;
    const Cleaned &example = example_of(*r.entry, r.example), &place = *versions.get(f.version_c);
    AllParts theirs(example);
    const Parts &parts_e = theirs.get(f.numbering), &parts_c = parts_of_candidate(f).get(f.numbering);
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
    const auto device_c = [&](std::uint32_t part) { return devices_of(place, parts_c, part).front(); };
    if (r.twin != nullptr) {
      const Cleaned& usual = examples[r.example].normal.usual();
      for (const PinPair& p : sorted_by(r.twin->pins, [&](const PinPair& x) { return original_order(usual, x.a); })) {
        m.pins.emplace_back(usual.net_name(p.a), cleaned.net_name(p.b));
        if (p.inverted) m.notes.push_back("its output " + m.pins.back().second + " is inverted");
      }
      const auto add_condition = [&](const char* whose, const Cleaned& circuit, std::vector<std::pair<NetId, NetId>> pairs) {
        if (pairs.empty()) return;
        const auto order = [&](NetId n) { return original_order(circuit, n); };
        for (auto& [x, y] : pairs) {
          if (order(y) < order(x)) std::swap(x, y);
        }
        std::vector<std::string> names;
        for (const auto& [x, y] : sorted_by(pairs, [&](const auto& pair) { return order(pair.first); })) {
          names.push_back(circuit.net_name(x) + " and " + circuit.net_name(y));
        }
        m.notes.push_back("the same function only if these inputs of the " + std::string(whose) + " are always opposite: " +
                          list_of(names));
      };
      add_condition("example", usual, examples[r.example].function->opposites());
      add_condition("candidate", cleaned, function->opposites);
    }
    for (const auto& [x, y] : sorted_by(f.nets, [&](const auto& pair) { return net_e(pair.first); })) {
      m.nets.emplace_back(example.net_name(x), place.net_name(y));
    }
    for (const auto& [x, y] : sorted_by(f.parts, [&](const auto& pair) { return device_e(pair.first); })) {
      m.devices.emplace_back(describe(example, parts_e, x), describe(place, parts_c, y));
    }
    for (const std::uint32_t x : sorted_by(f.missing, device_e)) m.missing.push_back(describe(example, parts_e, x));
    for (const std::uint32_t y : sorted_by(f.extra, device_c)) m.extra.push_back(describe(place, parts_c, y));
    for (const Finding::Rewired& w : sorted_by(f.rewired, [&](const Finding::Rewired& x) { return device_e(x.example); })) {
      const auto nets = [&](const std::vector<NetId>& list) {
        std::string text;
        for (const NetId n : list) {
          text += (text.empty() ? "" : " - ") + (n == kNone ? "(no counterpart)" : place.net_name(n));
        }
        return text;
      };
      m.rewired.push_back(describe(example, parts_e, w.example).label() + " = " +
                          describe(place, parts_c, w.candidate).label() +
                          (w.gate ? ": its gate is " : ": connects ") + nets(w.have) +
                          (w.gate ? ", the example would put it on " : ", the example would give ") + nets(w.want));
    }
    m.notes.insert(m.notes.end(), f.notes.begin(), f.notes.end());
    for (std::string& note : notes_about_place(f, example, place)) m.notes.push_back(std::move(note));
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
    example.normal = make_versions(example.source, s.options);
  } catch (...) {
    s.examples.pop_back();
    throw;
  }
  if (s.options.try_swapped) example.mirror = mirrored(example.normal, s.options.types);
  if (s.options.compare_function) example.function = find_function(example.normal.usual()).function;
  if (example.function) {
    for (const Function::Form& form : example.function->forms) s.by_function.emplace(form.key, number);
  }
  s.wiring_kept.clear();
  s.function_kept.clear();
  const std::size_t t = s.topologies.size();
  if (example.normal.hash) {
    const auto [it, added] = s.by_hash.try_emplace(*example.normal.hash, t);
    if (!added) {
      example.topology = it->second;
      s.topologies[it->second].members.push_back(number);
      return number;
    }
  }
  example.topology = t;
  s.topologies.push_back({Pattern(example.normal), std::nullopt, {number}, 0, t});
  Topology& topology = s.topologies.back();
  topology.loops = count_loops(topology.normal.usual.views[0]);
  if (example.normal.hash_of_usual) topology.family = s.by_usual_hash.try_emplace(*example.normal.hash_of_usual, t).first->second;
  for (const std::uint64_t key : topology.normal.usual.keys) s.by_key[0].emplace(key, t);
  if (s.options.try_swapped) {
    topology.mirror.emplace(example.mirror);
    for (const std::uint64_t key : topology.mirror->usual.keys) s.by_key[1].emplace(key, t);
  }
  return number;
}

Result Matcher::match(const Circuit& candidate) const {
  const State& s = *state_;
  const Versions versions = make_versions(candidate, s.options);
  std::shared_ptr<const Wiring> wiring = versions.hash ? s.wiring_kept.find(*versions.hash) : nullptr;
  if (wiring == nullptr) {
    wiring = std::make_shared<const Wiring>(s.compare_wiring(versions));
    if (versions.hash) s.wiring_kept.add(*versions.hash, wiring);
  }
  // An example that does the same gets a score in any case, so it can be one more that is similar. And if something is
  // listed, it is also said whether it does the same.
  const auto is_wanted = [&](const Entry& entry) { return s.is_wanted(entry); };
  const bool is_needed = s.wants(MatchType::same_function) || s.wants(MatchType::similar) ||
                         std::any_of(wiring->entries.begin(), wiring->entries.end(), is_wanted);
  std::shared_ptr<const SameFunction> function;
  if (is_needed && !s.by_function.empty()) function = s.compare_function(versions, *wiring);
  const bool has_complete = function != nullptr && function->complete;
  return s.report(candidate, versions, has_complete ? *function->complete : *wiring, function.get());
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
