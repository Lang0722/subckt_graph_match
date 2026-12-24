// Scoring of circuits that are not the same: the search for the best pin-by-pin alignment.
#pragma once

#include <cstdint>
#include <vector>

#include "assign.h"
#include "graph.h"
#include "view.h"

namespace sgm {

/// Searches for the net map and the device map that keep the most connections, on a given scale. On the fair one, those are
/// the maps with the best score.
///
///  1. A similarity of every pair of nets and every pair of items is spread through both graphs.
///  2. From a promising pair of items, the maps grow outwards along the wiring.
///  3. The maps are polished: the best item pairs for the current nets, the best order of the transistors in each series,
///     then the best net pairs for the current items, until nothing improves. Each step consists of assignment problems
///     with an exact solution.
///  4. 2 and 3 are repeated from other starting pairs ("starts"). The best result counts.
///  5. Wherever two nets might do better with each other's partner, that is tried. Then a part of the best maps is
///     forgotten and grown again, over and over ("kicks").
///
/// That finds the best alignment nearly always if both circuits have about the same size. A small circuit inside a large
/// one can be overlooked, because the starting pairs are too few. For that case there is search_places().
///
/// How transistors in series are ordered is a matter of taste, so the best order counts (View::series). The aligner has
/// its own copies of the views for that.
///
/// The same input always gives the same result.
class Aligner {
 public:
  Aligner(const View& example, const View& candidate, const Scale& scale);

  /// Can be called again to search on. Stops early once the upper bound is reached.
  void search(int starts, int kicks);

  /// Looks for the places in the candidate where at least `least` connections of the example are kept, as they count in the
  /// example. If only the rest may be lost, some items cannot all be missing: they are the anchors. Every place where an
  /// anchor can be, for all that its pins say, is a start, after the most promising places of all other items. So whatever
  /// keeps that much has at least one pair of items in common with a start. Returns false if there is no such place. That is
  /// a proof.
  ///
  /// From a start, the maps only grow along the wiring. An example can consist of circuits that share nothing but supplies,
  /// or the only net between two parts of it is cut in the copy. So if no place keeps enough, the search goes on elsewhere
  /// from the best ones.
  bool search_places(double least, std::size_t max_starts);

  const Alignment& best() const { return best_; }
  /// Does the best alignment need transistors in series to come in another order than their partners do?
  bool has_other_order();
  /// The two circuits in the order that belongs to the best alignment.
  const View& example() const { return e_; }
  const View& candidate() const { return c_; }

 private:
  using Order = std::vector<std::vector<std::uint32_t>>;  // the items of all series, first those of the example
  enum class Pins : std::uint8_t { all, ends, others };
  struct Tie {
    std::uint32_t p, q;  ///< net of the example, net of the candidate
  };
  /// What pins in common count for: on the scale, and in the example.
  struct Worth {
    double all = 0, in_e = 0;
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

  bool is_best_possible() const { return best_.kept >= bound_ - 1e-9; }
  bool start();
  void clear();
  void use_up();
  void exchange(int tries);
  void kick();
  void grow(std::vector<Offer>& heap, bool jump);
  double certain_loss(std::uint32_t i, std::uint32_t j);
  double pin_value(std::uint32_t p, std::uint32_t q) const;
  double promise(std::uint32_t i, std::uint32_t j, std::vector<Tie>* ties);
  void offer_neighbours(std::uint32_t p, std::uint32_t q, std::vector<Offer>& heap);

  template <class A, class B>
  Worth shared(const A& a, const B& b) const;
  Worth inside(const View::Item& a, const View::Item& b) const;
  double gain(std::uint32_t i, std::uint32_t j, Pins pins = Pins::all) const;
  double background(const View::Item& a, const View::Item& b) const;
  void pair_items();
  void pair_series();
  void pair_nets();
  void count_votes();
  Worth kept() const;
  Worth polish();

  std::uint64_t random();
  bool chance(double p) { return static_cast<double>(random() >> 11) * 0x1p-53 < p; }

  Order order() const;
  void put_in_order(const Order& order);
  void shuffle(View& v, std::size_t series);

  View e_, c_;
  Translation to_c_;
  const Scale scale_;
  std::size_t nets_c_, items_c_;
  double bound_;
  std::vector<float> value_;       // [p * nets_c_ + q] value of a shared pin of weight 1 on these two nets, 0 = impossible
  std::vector<float> best_value_;  // [p] largest value in the row
  std::vector<double> most_;       // [p * nets_c_ + q] no alignment keeps more connections on this pair of nets
  std::vector<double> most_in_e_;  // [p * nets_c_ + q] the same as they count in the example. Only search_places() needs it
  std::vector<double> wiring_;     // [p] all connections of a net of the example
  std::vector<std::uint32_t> series_e_, series_c_;  // [item] number of its series, or kNone
  std::vector<float> net_sim_;     // [p * nets_c_ + q] similarity 0..1
  std::vector<float> item_sim_;    // [i * items_c_ + j] similarity 0..1, only within a kind
  std::vector<char> seed_used_;    // [i * items_c_ + j]
  std::uint64_t random_state_ = 1;

  Alignment best_;
  Order as_drawn_, best_order_;
  // the maps that are being worked on, and their reverse
  std::vector<std::uint32_t> net_, net_back_, item_, item_back_;
  std::vector<Worth> votes_;          // [p * nets_c_ + q] weight of the paired items' pins that would sit on these two nets
  std::vector<std::size_t> voted_;    // the entries of votes_ that are not 0
  // scratch
  std::vector<Tie> ties_, fresh_;
  std::vector<View::Contact> pins_;
  std::vector<double> row_;
  std::vector<std::uint32_t> rows_, columns_;
  Assignment assignment_;
};

}  // namespace sgm
