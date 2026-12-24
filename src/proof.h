// The graphs that proofs are made on: nodes are nets, devices and groups inside series stacks, edges are pins.
#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "clean.h"
#include "hash.h"
#include "isomorphism.h"
#include "stacks.h"

namespace sgm {

/// Renumbers nets and units so that the result does not depend on how the circuit was written down. Returns a hash that
/// only equal circuits share (their sizes and names may differ), or nothing if the effort limit was reached. In equal
/// circuits with equal sizes, units of the same number have the same size, even if the circuit is symmetric.
std::optional<std::pair<std::uint64_t, std::uint64_t>> put_in_canonical_order(Cleaned& circuit);

struct ProofGraph {
  /// The end of an edge, with every pin on its own: a transistor with its gate and its drain on one net has two links
  /// there. A link at a device has the same key as those of the pins that are interchangeable with this one. A link at a
  /// net also tells the kind of the device.
  struct Link {
    std::uint64_t key;
    Node to;
  };

  Graph graph;                       ///< a supply only corresponds to a supply of the same kind
  std::uint32_t nets = 0;            ///< nodes 0 .. nets-1 are nets, the rest are devices and groups
  std::vector<std::uint32_t> means;  ///< node -> net of the circuit, or index into Parts::list, or kNone for a group
  std::vector<Role> role;            ///< of each net
  std::vector<char> open;            ///< nets that may have more connections elsewhere: ports and supplies
  std::vector<char> in_gate;         ///< node -> is it a device or a group in an ordinary gate?
  std::vector<char> idle;            ///< node -> Unit::idle of a device, or is everything in the group idle?
  std::vector<std::uint32_t> pieces;  ///< node -> Unit::pieces of a device, the most that one of its devices has for a net
  std::vector<Node> by_label;        ///< all devices and groups, sorted by label
  std::vector<std::uint64_t> labels;  ///< their labels in the same order
  std::vector<std::uint32_t> first_link;  ///< the links of node v are links[first_link[v]] .. links[first_link[v + 1] - 1]
  std::vector<Link> links;                ///< sorted by key and node within each node

  const Link* links_begin(Node v) const { return links.data() + first_link[v]; }
  const Link* links_end(Node v) const { return links.data() + first_link[v + 1]; }
  std::size_t link_count(Node v) const { return first_link[v + 1] - first_link[v]; }
  /// The labels of all nodes if supplies count as ordinary nets.
  std::vector<std::uint64_t> labels_without_supplies() const;
  std::pair<const Node*, const Node*> with_label(std::uint64_t label) const {
    const auto [first, last] = std::equal_range(labels.begin(), labels.end(), label);
    return {by_label.data() + (first - labels.begin()), by_label.data() + (last - labels.begin())};
  }
};

/// Device by device, or with series stacks as trees.
ProofGraph proof_graph(const Cleaned& circuit, const Parts& units);
ProofGraph proof_graph(const Cleaned& circuit, const Trees& trees);

/// The key of a link at a net, from that of the same pin at the device.
inline std::uint64_t key_at_net(std::uint64_t key_at_device, std::uint64_t device_label) {
  return combine(key_at_device, device_label);
}

}  // namespace sgm
