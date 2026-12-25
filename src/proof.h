// The graphs that proofs are made on: nodes are nets, devices and series stacks, edges are pins.
#pragma once

#include <algorithm>
#include <cstdint>
#include <memory>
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
std::optional<std::pair<std::uint64_t, std::uint64_t>> put_in_canonical_order(Cleaned& circuit,
                                                                              std::size_t max_work = kUsualWork);

/// There are two ways to draw it: with every device as a node, or with every series stack as one ("folded"). Then the inside
/// of the stacks is there, too, but only in `graph`, and with nodes of its own after all others. Everything else is about
/// the nodes 0 .. count-1.
struct ProofGraph {
  /// The end of an edge, with every pin on its own: a transistor with its gate and its drain on one net has two links
  /// there. A link at a device has the same key as those of the pins that are interchangeable with this one. A link at a
  /// net also tells the kind of the device. A stack has a link to every net that is a gate in it, and those come last.
  struct Link {
    std::uint64_t key;
    Node to;
  };

  Graph graph;                       ///< a supply only corresponds to a supply of the same kind
  std::uint32_t nets = 0;            ///< nodes 0 .. nets-1 are nets
  std::uint32_t count = 0;           ///< nodes nets .. count-1 are devices and stacks
  std::vector<std::uint32_t> means;  ///< node of `graph` -> net of the circuit, or index into Parts::list, or kNone for a group
  std::vector<std::uint64_t> kind;   ///< only nodes of the same kind can correspond to each other. 0 for nets
  std::vector<Role> role;            ///< of each net
  std::vector<char> open;            ///< nets that may have more connections elsewhere: ports and supplies
  std::vector<char> in_gate;         ///< node -> is it a device or a stack in an ordinary gate?
  std::vector<char> idle;            ///< node -> does the device, or everything in the stack, do nothing?
  std::vector<std::uint32_t> pieces;  ///< node -> how many such devices or stacks in parallel it is, or one of those at a net
  std::vector<Node> by_kind;          ///< all devices and stacks, sorted by kind
  std::vector<std::uint32_t> first_link;  ///< the links of node v are links[first_link[v]] .. links[first_link[v + 1] - 1]
  std::vector<Link> links;                ///< sorted by key and node within each node
  /// Devices and stacks of one type are the same, for all that they, their nets and the pins there tell. So whether they
  /// could be a certain device of another graph is asked once for all of them. Large circuits have few types.
  struct Type {
    Node one;            ///< the first of them
    std::uint32_t size;  ///< how many there are
  };
  std::vector<Type> types;                ///< sorted by kind
  std::vector<std::uint32_t> type;        ///< of each device or stack, [node - nets]
  // Only if stacks are folded:
  std::shared_ptr<const Trees> trees;
  std::vector<std::uint32_t> root;  ///< node -> index into Trees::roots, or kNone if it is no stack. One transistor is one, too
  std::vector<Node> gate;           ///< transistor in a stack, as an index into Parts::list -> its gate
  // Only if there are also alternatives, see add_alternatives(). They have the first nodes after the nets, but none in
  // `graph`. Such a stack excludes others that share a device or an inner net with it, and also the use of these nets.
  // What node v excludes is rivals[first_rival[v]] .. rivals[first_rival[v + 1] - 1].
  std::vector<std::uint32_t> first_rival;
  std::vector<Node> rivals;

  bool is_alternative(Node v) const { return trees != nullptr && v >= nets && v < nets + trees->alternatives.size(); }
  std::pair<const Node*, const Node*> rivals_of(Node v) const {
    if (first_rival.empty()) return {nullptr, nullptr};
    return {rivals.data() + first_rival[v], rivals.data() + first_rival[v + 1]};
  }
  const Link* links_begin(Node v) const { return links.data() + first_link[v]; }
  const Link* links_end(Node v) const { return links.data() + first_link[v + 1]; }
  std::size_t link_count(Node v) const { return first_link[v + 1] - first_link[v]; }
  const Trees::Root* stack(Node v) const {
    return trees == nullptr || root[v] == kNone ? nullptr : &trees->roots[root[v]];
  }
  /// The labels of all nodes of `graph` if supplies count as ordinary nets.
  std::vector<std::uint64_t> labels_without_supplies() const;
  std::pair<const Node*, const Node*> of_kind(std::uint64_t wanted) const {
    const auto [first, last] = std::equal_range(by_kind.begin(), by_kind.end(), wanted, KindOrder{kind});
    return {by_kind.data() + (first - by_kind.begin()), by_kind.data() + (last - by_kind.begin())};
  }
  std::pair<const Type*, const Type*> types_of_kind(std::uint64_t wanted) const {
    const auto [first, last] = std::equal_range(types.begin(), types.end(), wanted, KindOrder{kind});
    return {types.data() + (first - types.begin()), types.data() + (last - types.begin())};
  }

 private:
  struct KindOrder {
    const std::vector<std::uint64_t>& kind;
    bool operator()(Node v, std::uint64_t wanted) const { return kind[v] < wanted; }
    bool operator()(std::uint64_t wanted, Node v) const { return wanted < kind[v]; }
    bool operator()(const Type& t, std::uint64_t wanted) const { return kind[t.one] < wanted; }
    bool operator()(std::uint64_t wanted, const Type& t) const { return wanted < kind[t.one]; }
  };
};

/// Device by device, or with series stacks as trees.
ProofGraph proof_graph(const Cleaned& circuit, const Parts& units);
ProofGraph proof_graph(const Cleaned& circuit, std::shared_ptr<const Trees> trees);

/// The key of a link at a net, from that of the same pin at the device.
inline std::uint64_t key_at_net(std::uint64_t key_at_device, std::uint64_t device_label) {
  return combine(key_at_device, device_label);
}

}  // namespace sgm
