// Labelled graphs, and the partition refinement that every exact test is built on.
#pragma once

#include <cstddef>
#include <cstdint>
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
  explicit Partition(const Graph& graph) : Partition(graph, graph.label) {}
  /// With other labels on the nodes. The first classes are in the order of the labels.
  Partition(const Graph& graph, const std::vector<std::uint64_t>& label);

  /// A partition as it was, in little memory.
  struct Snapshot {
    std::vector<Node> order;
    std::vector<std::uint32_t> classes;  ///< where they begin
    std::size_t open, work;
    std::uint64_t trace;
  };
  Snapshot snapshot() const;
  Partition(const Graph& graph, const Snapshot& snapshot);

  /// Tells one node apart from the rest of its class and refines again. Splitting until every class has one node takes
  /// O(E log V) in total.
  void single_out(Node v);

  std::uint64_t trace() const { return trace_; }
  std::size_t classes() const { return classes_; }
  bool discrete() const { return classes_ == order_.size(); }
  const std::vector<Node>& order() const { return order_; }
  /// Where the class of this node begins in order().
  std::uint32_t class_of(Node v) const { return class_[v]; }
  /// The number of nodes in the class that begins there.
  std::uint32_t class_size(std::uint32_t first) const { return length_[first]; }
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

}  // namespace sgm
