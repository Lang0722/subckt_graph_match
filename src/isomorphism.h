// Equality and symmetry of labelled graphs. Nothing here knows about circuits, and nothing relies on a graph being "nice".
//
// The method is individualisation and refinement, as in nauty, bliss and Traces: refine the classes of a Partition, single
// out one node of a class that is left, refine again, until every node has a class of its own. Refinement alone cannot
// tell whether the nodes of a class are interchangeable, so every one of them has to be tried, and the best result wins.
// Three things keep that short:
//
//   - Symmetry: a node that is proven to be interchangeable with one that was tried needs no try of its own.
//   - Traces: what a refinement does is the same for interchangeable nodes, so most of the others are out at once.
//   - Parts: classes that are joined completely or not at all do not restrict each other. What is only connected in that
//     way is solved on its own. A thousand equal or almost equal cells are a thousand small problems.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "graph.h"

namespace sgm {

/// An order of the nodes that comes out the same for equal graphs, however their nodes were numbered.
struct CanonicalOrder {
  std::vector<Node> order;
  /// Hash of the graph written down in this order. Two graphs with the same value are the same graph (up to a
  /// 1 in 2^128 accident), and two with different values are not. Not set if the effort limit was reached. The order is
  /// valid even then, but another copy of the graph may get another one.
  std::optional<std::pair<std::uint64_t, std::uint64_t>> hash;
  /// Nodes that a symmetry of the graph exchanges have the same number here, others do not. Only with `hash`.
  std::vector<Node> orbit;
};

/// Roughly the number of edges to look at. Enough for nearly every graph, and a few seconds at most.
constexpr std::size_t kUsualWork = 100'000'000;

/// `size` is one number per node. It decides which one of several interchangeable nodes comes first, and has no influence
/// on the hash.
CanonicalOrder canonical_order(const Graph& graph, const std::vector<double>& size = {}, std::size_t max_work = kUsualWork);

enum class Answer : std::uint8_t { no, yes, unknown };  ///< unknown: the effort limit was reached

/// Is there a one-to-one map between the nodes that keeps all labels and edges? On `yes`, map[v] is the partner in b of
/// node v of a, and the map has been checked edge by edge.
Answer find_isomorphism(const Graph& a, const Graph& b, std::vector<Node>& map, std::size_t max_work = kUsualWork);

}  // namespace sgm
