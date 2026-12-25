// One circuit inside another: subgraph isomorphism, in the form in which circuits need it.
//
// A place of the pattern in the target gives every device of the pattern a device of its own, and every inner net a net
// of its own, so that all pins agree. That is what an instance of the pattern looks like after its hierarchy is gone.
//
// Where pins are tied together, devices of the pattern can become parallel, and then they are one node of the target. So
// as many of them may be in one place as there are devices in parallel, see ProofGraph::pieces.
//
// A stack of transistors in series is one node, too, because their order does not matter. If gates of a stack are tied
// together, some of its transistors become one. What is left has to be the stack that is there, see find_image(). Where
// something that does nothing is connected to the inside of a stack, the target has several stacks to choose from. Those
// that share a device or an inner net exclude each other, see ProofGraph::rivals.
//
// The problem has no known algorithm that is fast for every pair of graphs, so this is a search. It is complete: `no`
// means that there is no place. There are two stages.
//
// The quick search answers nearly every question. It starts at the device of the pattern that has the fewest candidates
// and follows the wiring, so that everything it looks at next is next to something that is already placed. When it gets
// stuck, it works out which decisions are to blame and goes back to the latest of these. Everything decided since then had
// nothing to do with it and is not tried again in other combinations (conflict-directed backjumping).
//
// What it cannot answer soon are questions of number, such as eight equal branches that share their nets, in a circuit
// that has only seven of them, or an array with holes. It would try them in every order. The thorough search keeps the set
// of possible places of every node instead. A place is only possible as long as all pins there can be matched with pins of
// possible neighbours, each with one of its own. And what is refuted for one node is refuted for all nodes that a symmetry
// of the pattern exchanges for it.
#pragma once

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "proof.h"

namespace sgm {

/// In which ways a place may differ from the pattern itself.
struct Freedom {
  bool ties = false;        ///< pins and supplies of the pattern may be tied together there, and pins to a supply
  bool taps = false;        ///< other devices may be connected to the inner nets
  bool any_supply = false;  ///< a supply of the pattern may be a signal there: a gated or local supply
  bool gates = false;       ///< a device that is not part of an ordinary gate may be part of one there
  std::vector<char> untied = {};  ///< the pins that must not be tied to anything all the same, by node. Empty: none
};

/// Limits for the two stages: roughly the number of pins that each of them looks at.
struct InsideEffort {
  std::size_t quick, thorough;
  /// Enough for nearly every question, and a few seconds at most. `factor` is for those who want more or less.
  static InsideEffort usual(const ProofGraph& target, double factor = 1);
};

/// Looks for a place of the pattern. On `yes`, map[v] is the partner of node v < pattern.count, checked pin by pin.
Answer find_inside(const ProofGraph& pattern, const ProofGraph& target, const Freedom& freedom, std::vector<Node>& map,
                   const InsideEffort& effort);
inline Answer find_inside(const ProofGraph& pattern, const ProofGraph& target, const Freedom& freedom,
                          std::vector<Node>& map) {
  return find_inside(pattern, target, freedom, map, InsideEffort::usual(target));
}

/// Which device is which then, also those in stacks: pairs of indices into Parts::list, the pattern's first.
std::vector<std::pair<std::uint32_t, std::uint32_t>> paired_parts(const ProofGraph& pattern, const ProofGraph& target,
                                                                  const std::vector<Node>& map);

}  // namespace sgm
