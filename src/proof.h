// The graphs that proofs are made on: nodes are nets, devices and groups inside series stacks, edges are pins.
#pragma once

#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "clean.h"
#include "graph.h"
#include "stacks.h"

namespace sgm {

/// Renumbers nets and units so that the result does not depend on how the circuit was written down. Returns a hash that
/// only equal circuits share (their sizes and names may differ), or nothing if the effort limit was reached. In equal
/// circuits with equal sizes, units of the same number have the same size, even if the circuit is symmetric.
std::optional<std::pair<std::uint64_t, std::uint64_t>> put_in_canonical_order(Cleaned& circuit);

struct ProofGraph {
  Graph graph;
  std::uint32_t nets = 0;            ///< nodes 0 .. nets-1 are nets, the rest are devices and groups
  std::vector<std::uint32_t> means;  ///< node -> net of the circuit, or index into Parts::list, or kNone for a group
  std::vector<Role> role;            ///< of each net
  std::vector<char> open;            ///< nets that may have more connections elsewhere: ports and supplies
  std::vector<std::uint64_t> labels;  ///< of all devices and groups, sorted
};

/// With `supplies`, a supply net only corresponds to a supply net of the same kind.
ProofGraph proof_graph(const Cleaned& circuit, const Parts& units, bool supplies);
ProofGraph proof_graph(const Cleaned& circuit, const Trees& trees, bool supplies);

/// Places the pattern inside the target. Internal nets of the pattern must have exactly the same connections there, its
/// ports and supplies may have more. With `any_supply`, a supply of the pattern may also land on a signal net (a gated
/// or local supply). On `yes`, map[v] is the place of node v, checked edge by edge.
Answer find_inside(const ProofGraph& pattern, const ProofGraph& target, bool any_supply, std::vector<Node>& map,
                   std::size_t max_steps = 20'000);

}  // namespace sgm
