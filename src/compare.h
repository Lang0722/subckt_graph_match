// One example against one candidate: proofs first, a score if there is no proof.
#pragma once

#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "align.h"
#include "clean.h"
#include "proof.h"
#include "sgm/matcher.h"
#include "stacks.h"
#include "view.h"

namespace sgm {

/// A circuit with everything that proofs need.
struct Provable {
  Cleaned circuit;
  Parts units;
  ProofGraph plain, folded;                     ///< device by device, and with every stack as one
  std::optional<ProofGraph> with_alternatives;  ///< folded, but with more stacks to choose from, see add_alternatives()
};
/// `alternatives`: is the last graph wanted? It is only there if there are any.
Provable make_provable(Cleaned circuit, bool alternatives = false);

/// A circuit with everything that is needed to compare it.
struct Prepared : Provable {
  Chains chains;
  View views[2];          ///< [0] with whole stacks, [1] with split ones
  std::uint64_t keys[2];  ///< two circuits that can be proven to be the same have one of these in common
};
Prepared prepare(Cleaned circuit);

/// Which list of parts the numbers in a Finding refer to.
enum class Numbering : std::uint8_t { units, chains, trees, alternatives };

/// What is known about a pair, in numbers instead of names, so that it holds for every circuit with this topology.
struct Finding {
  struct Rewired {
    std::uint32_t example, candidate;  ///< parts
    bool gate;                         ///< the gate, or the other pins
    std::vector<NetId> want, have;     ///< nets of the candidate, kNone = the example's net has no counterpart
  };

  Verdict verdict = Verdict::different;
  Numbering numbering = Numbering::units;
  Keep version_e = Keep::what_works, version_c = Keep::what_works;  ///< which nets and parts of the two circuits these are
  double score = 0, coverage = 0, purity = 0;
  double shared = 0;    ///< connections in common that do not lie inside an ordinary gate
  double shared_c = 0;  ///< the same if only the gates of the candidate matter
  std::size_t loops = 0;  ///< closed loops in common, see count_loops(). Not filled in if the example is there as a whole
  bool loose = false;   ///< one is inside the other, but with pins tied together or with other devices on inner nets
  std::vector<NetId> tapped;  ///< these inner nets, of the one that is inside
  std::vector<NetId> unused;  ///< its pins that are not connected with anything else there
  std::vector<std::pair<NetId, NetId>> nets;
  std::vector<std::pair<std::uint32_t, std::uint32_t>> parts;
  std::vector<std::uint32_t> missing, extra;
  std::vector<Rewired> rewired;
  std::vector<const char*> notes;
};

/// Is it the same circuit? Fills in `out` on `yes`. `effort`: the work limit, see Options::effort.
Answer prove_same(const Prepared& example, const Prepared& candidate, Finding& out, double effort = 1);
/// Does one contain the other? Fills in `out` on `yes`. Neither may be empty.
Answer prove_inside(const Prepared& example, const Prepared& candidate, Finding& out, double effort = 1);

/// A circuit in one of its versions. What it counts for is always taken from the usual one.
struct Version {
  const Prepared& usual;
  const Provable& used;
  Keep keep;  ///< which one is used
};
/// The same for one direction, with any version of both. Where the pins of the smaller one are tied to a supply or to each
/// other in the bigger one, or left open, some of its devices are usually dropped there or merged with others.
Answer prove_contains(const Version& example, const Version& candidate, Finding& out, double effort = 1);
Answer prove_part_of(const Version& example, const Version& candidate, Finding& out, double effort = 1);
/// Is the example in the candidate, with none of its pins tied to a supply or to each other?
bool is_inside_untied(const Version& example, const Version& candidate, double effort = 1);

/// No alignment of two circuits can do better than this.
struct Limit {
  double score = 0;     ///< 0..100
  double coverage = 0;  ///< 0..1
  double shared = 0;    ///< see Finding::shared
};
/// Fast, but not as close as Scoring::limit().
Limit quick_limit(const Prepared& example, const Prepared& candidate);

/// The best alignment of a pair, looking at stacks both ways. Both circuits must outlive it.
class Scoring {
 public:
  Scoring(const Prepared& example, const Prepared& candidate);

  Limit limit() const;
  double score() const { return score_; }
  void search(int starts, int kicks);  ///< can be called again to search on
  /// Looks everywhere in the candidate for a place that has this share of the example. True if there is one.
  bool search_places(double share, int kicks);
  Finding finding() const;  ///< the best one so far. The score must not be 0

 private:
  void take_best(int view);

  const Prepared& e_;
  const Prepared& c_;
  double weight_[2];  // of a connection, in points of the score. 0 if there is nothing to see in this view
  Limit limit_[2];
  std::unique_ptr<Aligner> aligner_[2];
  int best_ = 0;
  double score_ = 0;
};

}  // namespace sgm
