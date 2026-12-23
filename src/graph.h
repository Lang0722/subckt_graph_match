// Labelled graphs, and the partition refinement that every exact test is built on.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace sgm {

using Node = std::uint32_t;
inline constexpr std::uint32_t kNone = UINT32_MAX;

/// An undirected graph with labels on nodes and edges, stored as compressed neighbour lists.
struct Graph {
  struct Arc {
    Node to;
    std::uint64_t label;
  };
  std::vector<std::uint64_t> label;  ///< one per node
  std::vector<std::uint32_t> first;  ///< the arcs of node v are arcs[first[v]] .. arcs[first[v + 1] - 1]
  std::vector<Arc> arcs;             ///< sorted by target within each node

  std::size_t size() const { return label.size(); }
  std::size_t degree(Node v) const { return first[v + 1] - first[v]; }
  const Arc* begin(Node v) const { return arcs.data() + first[v]; }
  const Arc* end(Node v) const { return arcs.data() + first[v + 1]; }
  /// The arc from v to w, or nullptr.
  const Arc* find(Node v, Node w) const;
};

/// Collects nodes and edges in any order. Several edges between the same two nodes become one with a combined label.
class GraphBuilder {
 public:
  Node node(std::uint64_t label);
  void edge(Node u, Node v, std::uint64_t label);
  Graph build();

 private:
  struct Edge {
    Node from, to;
    std::uint64_t label;
  };
  std::vector<std::uint64_t> label_;
  std::vector<Edge> edges_;
};

/// The coarsest grouping of the nodes in which two nodes of one class have the same label and the same number of edges
/// to every other class. Nodes in different classes can never correspond to each other in two equal graphs.
///
/// Classes are kept as ranges of order(). The whole procedure treats equal graphs in exactly the same way, so for equal
/// graphs the ranges line up and trace() is the same.
class Partition {
 public:
  explicit Partition(const Graph& graph);

  /// Tells one node apart from the rest of its class and refines again. Splitting until every class has one node takes
  /// O(E log V) in total.
  void single_out(Node v);

  std::uint64_t trace() const { return trace_; }
  std::size_t classes() const { return classes_; }
  bool discrete() const { return classes_ == order_.size(); }
  const std::vector<Node>& order() const { return order_; }
  /// Where the class of this node begins in order().
  std::uint32_t class_of(Node v) const { return class_[v]; }
  /// The first class that still has several nodes, as a range of order(). Only if not discrete().
  std::pair<std::uint32_t, std::uint32_t> open_class();

  /// Number of arcs looked at so far, to keep an eye on the effort.
  std::size_t work() const { return work_; }

  /// The same for equal graphs, like trace(), but looks at every edge once more. trace() ends when every node has a
  /// class of its own, so it can miss a difference between the last edges.
  std::uint64_t fingerprint() const;

 private:
  void refine();
  void split(std::uint32_t start);
  void enqueue(std::uint32_t start);

  const Graph* graph_;
  std::vector<Node> order_;               // nodes, class by class
  std::vector<std::uint32_t> place_;      // node -> index in order_
  std::vector<std::uint32_t> class_;      // node -> first index of its class
  std::vector<std::uint32_t> length_;     // first index of a class -> number of nodes
  std::vector<std::uint32_t> touched_;    // first index of a class -> nodes reached from the current splitter
  std::vector<std::uint64_t> gain_;       // node -> what the current splitter adds to it
  std::vector<std::uint32_t> queue_;
  std::vector<char> queued_;
  std::vector<Node> splitter_;            // scratch
  std::vector<std::uint32_t> hit_;        // scratch: classes reached from the current splitter
  std::size_t classes_ = 0;
  std::size_t open_ = 0;
  std::size_t work_ = 0;
  std::uint64_t trace_ = 0;
};

/// An order of the nodes that comes out the same for equal graphs, however their nodes were numbered.
///
/// This relies on nodes being interchangeable if refinement cannot tell them apart. In very regular graphs, which are no
/// circuits, that can be wrong: then equal graphs may get different orders and hashes. Which of the interchangeable
/// nodes comes first is decided by `size`, one number per node. It has no influence on the hash.
struct CanonicalOrder {
  std::vector<Node> order;
  /// Hash of the graph written down in this order. Two graphs with the same value are the same graph (up to a
  /// 1 in 2^128 accident). Not set if the effort limit was reached; the order is then still valid, but not canonical.
  std::optional<std::pair<std::uint64_t, std::uint64_t>> hash;
};
CanonicalOrder canonical_order(const Graph& graph, const std::vector<double>& size = {},
                               std::size_t max_work = 20'000'000);

enum class Answer : std::uint8_t { no, yes, unknown };  ///< unknown: the effort limit was reached

/// Is there a one-to-one map between the nodes that keeps all labels and edges? On `yes`, map[v] is the partner in b of
/// node v of a, and the map has been checked edge by edge.
Answer find_isomorphism(const Graph& a, const Graph& b, std::vector<Node>& map, std::size_t max_work = 20'000'000);

}  // namespace sgm
