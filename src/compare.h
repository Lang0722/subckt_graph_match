// One example against one candidate: proofs first, a score if there is no proof.
#pragma once

#include <memory>
#include <utility>
#include <vector>

#include "align.h"
#include "clean.h"
#include "proof.h"
#include "sgm/matcher.h"
#include "stacks.h"
#include "view.h"

namespace sgm {

/// A circuit with everything that is needed to compare it.
struct Prepared {
  Cleaned circuit;
  Parts units;
  Chains chains;
  Trees trees;
  ProofGraph plain[2], folded[2];  ///< device by device, and with stacks as trees. [1] = supplies count as such
  View views[2];                   ///< [0] with whole stacks, [1] with split ones
  std::uint64_t keys[2];           ///< two circuits that can be proven to be the same have one of these in common
};
Prepared prepare(Cleaned circuit);

/// Which list of parts the numbers in a Finding refer to.
enum class Numbering : std::uint8_t { units, chains, trees };

/// What is known about a pair, in numbers instead of names, so that it holds for every circuit with this topology.
struct Finding {
  struct Rewired {
    std::uint32_t example, candidate;  ///< parts
    bool gate;                         ///< the gate, or the other pins
    std::vector<NetId> want, have;     ///< nets of the candidate, kNone = the example's net has no counterpart
  };

  Verdict verdict = Verdict::different;
  Numbering numbering = Numbering::units;
  double score = 0, coverage = 0, purity = 0;
  double shared = 0;    ///< connections in common that do not lie inside an ordinary gate
  double shared_c = 0;  ///< the same if only the gates of the candidate matter
  std::size_t loops = 0;  ///< closed loops in common, see count_loops(). Not filled in if the example is there as a whole
  bool loose = false;   ///< one is inside the other, but with pins tied together or with other devices on inner nets
  std::vector<NetId> tapped;  ///< these inner nets, of the one that is inside
  std::vector<std::pair<NetId, NetId>> nets;
  std::vector<std::pair<std::uint32_t, std::uint32_t>> parts;
  std::vector<std::uint32_t> missing, extra;
  std::vector<Rewired> rewired;
  std::vector<const char*> notes;
};

/// Is it the same circuit? Fills in `out` on `yes`.
Answer prove_same(const Prepared& example, const Prepared& candidate, Finding& out);
/// Does one contain the other? Fills in `out` on `yes`. Both need at least one connection.
Answer prove_inside(const Prepared& example, const Prepared& candidate, Finding& out);

/// No alignment of two circuits can do better than this.
struct Limit {
  double score = 0;     ///< 0..100
  double coverage = 0;  ///< 0..1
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
  double weight_[2];  // of a connection, in points of the score
  double bound_[2];   // on the score
  std::unique_ptr<Aligner> aligner_[2];
  int best_ = 0;
  double score_ = 0;
};

}  // namespace sgm
