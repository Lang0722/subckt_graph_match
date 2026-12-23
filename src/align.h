// Scoring of circuits that are not the same: the search for the best pin-by-pin alignment.
#pragma once

#include <cstdint>
#include <vector>

#include "assign.h"
#include "graph.h"
#include "view.h"

namespace sgm {

struct Alignment {
  double kept = 0;                  ///< connections that exist on both sides
  std::vector<std::uint32_t> net;   ///< net of the example -> net of the candidate, or kNone
  std::vector<std::uint32_t> item;  ///< item of the example -> item of the candidate, or kNone
};

/// Searches for the net map and the device map that keep the most connections.
///
///  1. A similarity of every pair of nets and every pair of items is spread through both graphs.
///  2. From a promising pair of items, the maps grow outwards along the wiring.
///  3. The maps are polished: the best item pairs for the current nets, then the best net pairs for the current items,
///     until nothing improves. Each step is an assignment problem with an exact solution.
///  4. 2 and 3 are repeated from other starting pairs ("starts"), then after forgetting a part of the best maps
///     ("kicks"). The best result counts.
///
/// The same input always gives the same result.
class Aligner {
 public:
  /// Both views must outlive the aligner.
  Aligner(const View& example, const View& candidate);

  /// Can be called again to search on. Stops early once the upper bound is reached.
  void search(int starts, int kicks);
  const Alignment& best() const { return best_; }

 private:
  struct Tie {
    std::uint32_t p, q;  ///< net of the example, net of the candidate
  };
  struct Offer {
    double value;
    std::uint32_t i, j;
    bool operator<(const Offer& other) const {  // for a heap with the best offer on top
      if (value != other.value) return value < other.value;
      return i != other.i ? i > other.i : j > other.j;
    }
  };

  void spread_similarity();
  double similarity(const View::Item& a, const View::Item& b) const;

  bool start();
  void kick();
  void grow(std::vector<Offer>& heap);
  double pin_value(std::uint32_t p, std::uint32_t q) const;
  double promise(std::uint32_t i, std::uint32_t j, std::vector<Tie>* ties);
  void offer_neighbours(std::uint32_t p, std::uint32_t q, std::vector<Offer>& heap);

  double gain(std::uint32_t i, std::uint32_t j) const;
  double background(const View::Item& a, const View::Item& b) const;
  void pair_items();
  void pair_nets();
  void count_votes();
  double kept() const;
  void polish();

  std::uint64_t random();
  bool chance(double p) { return static_cast<double>(random() >> 11) * 0x1p-53 < p; }

  const View& e_;
  const View& c_;
  Translation to_c_;
  std::size_t nets_c_, items_c_;
  double bound_;
  std::vector<float> value_;       // [p * nets_c_ + q] value of one shared pin on this pair of nets, 0 = impossible
  std::vector<float> best_value_;  // [p] largest value in the row
  std::vector<float> net_sim_;     // [p * nets_c_ + q] similarity 0..1
  std::vector<float> item_sim_;    // [i * items_c_ + j] similarity 0..1, only within a kind
  std::vector<char> seed_used_;    // [i * items_c_ + j]
  std::uint64_t random_state_ = 1;

  Alignment best_;
  // the maps that are being worked on, and their reverse
  std::vector<std::uint32_t> net_, net_back_, item_, item_back_;
  std::vector<std::uint32_t> votes_;  // [p * nets_c_ + q] pins of paired items that would sit on this pair of nets
  std::vector<std::size_t> voted_;    // the entries of votes_ that are not 0
  // scratch
  std::vector<Tie> ties_, fresh_;
  std::vector<double> row_;
  std::vector<std::uint32_t> rows_, columns_;
  Assignment assignment_;
};

}  // namespace sgm
