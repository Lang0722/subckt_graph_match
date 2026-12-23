#include "graph.h"

#include <algorithm>
#include <numeric>

#include "hash.h"

namespace sgm {

const Graph::Arc* Graph::find(Node v, Node w) const {
  const Arc* const last = end(v);
  const Arc* const it = std::lower_bound(begin(v), last, w, [](const Arc& a, Node to) { return a.to < to; });
  return it != last && it->to == w ? it : nullptr;
}

Node GraphBuilder::node(std::uint64_t label) {
  label_.push_back(label);
  return static_cast<Node>(label_.size() - 1);
}

void GraphBuilder::edge(Node u, Node v, std::uint64_t label) {
  edges_.push_back({u, v, label});
  edges_.push_back({v, u, label});
}

Graph GraphBuilder::build() {
  std::sort(edges_.begin(), edges_.end(),
            [](const Edge& x, const Edge& y) { return x.from != y.from ? x.from < y.from : x.to < y.to; });
  Graph g;
  g.label = std::move(label_);
  g.first.assign(g.label.size() + 1, 0);
  g.arcs.reserve(edges_.size());
  for (std::size_t i = 0; i < edges_.size();) {
    const Node from = edges_[i].from, to = edges_[i].to;
    std::uint64_t label = 0;
    for (; i < edges_.size() && edges_[i].from == from && edges_[i].to == to; ++i) label += mix(edges_[i].label);
    g.arcs.push_back({to, label});
    ++g.first[from + 1];
  }
  std::partial_sum(g.first.begin(), g.first.end(), g.first.begin());
  label_.clear();
  edges_.clear();
  return g;
}

// -- Partition --------------------------------------------------------------------------------------------------------

Partition::Partition(const Graph& graph)
    : graph_(&graph),
      order_(graph.size()),
      place_(graph.size()),
      class_(graph.size()),
      length_(graph.size(), 0),
      touched_(graph.size(), 0),
      gain_(graph.size(), 0),
      queued_(graph.size(), 0) {
  std::iota(order_.begin(), order_.end(), 0);
  const auto& label = graph.label;
  std::sort(order_.begin(), order_.end(), [&](Node a, Node b) { return label[a] < label[b]; });
  for (std::uint32_t i = 0, start = 0; i < order_.size(); ++i) {
    if (i == 0 || label[order_[i]] != label[order_[start]]) {
      start = i;
      ++classes_;
      trace_ = combine(trace_, label[order_[i]]);
      enqueue(start);
    }
    place_[order_[i]] = i;
    class_[order_[i]] = start;
    ++length_[start];
  }
  for (const std::uint32_t start : queue_) trace_ = combine(trace_, length_[start]);
  refine();
}

void Partition::enqueue(std::uint32_t start) {
  if (queued_[start]) return;
  queued_[start] = 1;
  queue_.push_back(start);
}

std::pair<std::uint32_t, std::uint32_t> Partition::open_class() {
  while (length_[open_] == 1) ++open_;  // classes only ever get smaller, so earlier ones stay settled
  return {static_cast<std::uint32_t>(open_), static_cast<std::uint32_t>(open_) + length_[open_]};
}

void Partition::single_out(Node v) {
  const std::uint32_t start = class_[v];
  if (length_[start] == 1) return;
  const Node other = order_[start];
  std::swap(order_[start], order_[place_[v]]);
  std::swap(place_[other], place_[v]);
  for (std::uint32_t i = start + 1; i < start + length_[start]; ++i) class_[order_[i]] = start + 1;
  length_[start + 1] = length_[start] - 1;
  length_[start] = 1;
  ++classes_;
  trace_ = combine(trace_, start);
  enqueue(start);
  refine();
}

void Partition::refine() {
  const Graph& g = *graph_;
  std::size_t head = 0;
  for (; head < queue_.size() && !discrete(); ++head) {
    const std::uint32_t source = queue_[head];
    queued_[source] = 0;
    splitter_.assign(order_.begin() + source, order_.begin() + source + length_[source]);  // it may split itself
    hit_.clear();
    for (const Node v : splitter_) {
      work_ += g.degree(v);
      for (const Graph::Arc* arc = g.begin(v); arc != g.end(v); ++arc) {
        const Node w = arc->to;
        const std::uint32_t start = class_[w];
        const std::uint32_t untouched_end = start + length_[start] - touched_[start];
        if (place_[w] < untouched_end) {  // first visit: move it to the end of its class
          if (touched_[start]++ == 0) hit_.push_back(start);
          const Node other = order_[untouched_end - 1];
          std::swap(order_[untouched_end - 1], order_[place_[w]]);
          std::swap(place_[other], place_[w]);
          gain_[w] = 0;
        }
        gain_[w] += mix(arc->label);
      }
    }
    std::sort(hit_.begin(), hit_.end());  // ranges line up in equal graphs, so this order does too
    trace_ = combine(trace_, source);
    for (const std::uint32_t start : hit_) split(start);
  }
  for (; head < queue_.size(); ++head) queued_[queue_[head]] = 0;
  queue_.clear();
}

/// Splits a class by what its nodes gained from the current splitter. The nodes that gained nothing stay where they are,
/// so the effort depends only on the number of nodes that were reached.
void Partition::split(std::uint32_t start) {
  const std::uint32_t end = start + length_[start], reached = end - touched_[start];
  touched_[start] = 0;
  std::sort(order_.begin() + reached, order_.begin() + end, [&](Node a, Node b) { return gain_[a] < gain_[b]; });

  std::vector<std::uint32_t>& parts = splitter_;  // no longer needed for this round
  parts.clear();
  if (reached > start) {
    length_[start] = reached - start;
    parts.push_back(start);
  }
  trace_ = combine(trace_, reached);
  for (std::uint32_t i = reached; i < end;) {
    std::uint32_t j = i;
    for (; j < end && gain_[order_[j]] == gain_[order_[i]]; ++j) {
      place_[order_[j]] = j;
      class_[order_[j]] = i;
    }
    trace_ = combine(combine(trace_, gain_[order_[i]]), j);
    length_[i] = j - i;
    parts.push_back(i);
    i = j;
  }
  if (parts.size() == 1) return;
  classes_ += parts.size() - 1;
  // Counting edges to all parts but one is enough: the last count follows from the class before the split. If that class
  // is still waiting for its turn itself, every part has to be looked at.
  const bool waiting = queued_[start] != 0;
  const std::uint32_t largest = *std::max_element(
      parts.begin(), parts.end(), [&](std::uint32_t a, std::uint32_t b) { return length_[a] < length_[b]; });
  for (const std::uint32_t part : parts) {
    if (waiting || part != largest) enqueue(part);
  }
}

std::uint64_t Partition::fingerprint() const {
  std::uint64_t h = trace_;
  for (const Node v : order_) {  // nodes of one class add the same, so their order does not matter
    std::uint64_t arcs = 0;
    for (const Graph::Arc* arc = graph_->begin(v); arc != graph_->end(v); ++arc) {
      arcs += mix(combine(arc->label, class_[arc->to]));
    }
    h = combine(h, arcs);
  }
  return h;
}

// -- canonical order and isomorphism ----------------------------------------------------------------------------------

CanonicalOrder canonical_order(const Graph& graph, const std::vector<double>& size, std::size_t max_work) {
  CanonicalOrder out;
  Partition p(graph);
  Graph sized;
  std::optional<Partition> by_size;  // like p, but nodes of different size are never in the same class
  if (!p.discrete() && !size.empty()) {
    sized = graph;
    std::vector<Node> order = p.order();
    const auto key = [&](Node v) { return std::pair(graph.label[v], size[v]); };
    std::sort(order.begin(), order.end(), [&](Node a, Node b) { return key(a) < key(b); });
    for (std::size_t i = 0; i < order.size(); ++i) {
      sized.label[order[i]] = i > 0 && key(order[i]) == key(order[i - 1]) ? sized.label[order[i - 1]] : i;
    }
    by_size.emplace(sized);
    if (by_size->classes() == p.classes()) by_size.reset();  // the sizes are as symmetric as the graph
  }
  while (!p.discrete() && p.work() < max_work) {
    const auto [first, last] = p.open_class();
    Node next = p.order()[first];
    if (by_size) {
      for (std::uint32_t i = first + 1; i < last; ++i) {
        if (by_size->class_of(p.order()[i]) < by_size->class_of(next)) next = p.order()[i];
      }
      by_size->single_out(next);
    }
    p.single_out(next);
  }
  out.order = p.order();
  if (!p.discrete()) return out;

  std::vector<std::uint32_t> place(graph.size());
  for (std::uint32_t i = 0; i < out.order.size(); ++i) place[out.order[i]] = i;
  std::uint64_t h1 = mix(graph.size()), h2 = combine(h1, graph.arcs.size());
  for (const Node v : out.order) {
    std::uint64_t arcs1 = 0, arcs2 = 0;
    for (const Graph::Arc* arc = graph.begin(v); arc != graph.end(v); ++arc) {
      const std::uint64_t h = combine(arc->label, place[arc->to]);
      arcs1 += h;
      arcs2 += mix(h);
    }
    h1 = combine(combine(h1, graph.label[v]), arcs1);
    h2 = combine(combine(h2, mix(graph.label[v])), arcs2);
  }
  out.hash.emplace(h1, h2);
  return out;
}

namespace {

/// Does the map keep every label and every edge?
bool keeps_all_edges(const Graph& a, const Graph& b, const std::vector<Node>& map) {
  std::vector<char> used(b.size(), 0);
  for (Node v = 0; v < a.size(); ++v) {
    const Node w = map[v];
    if (used[w] || a.label[v] != b.label[w] || a.degree(v) != b.degree(w)) return false;
    used[w] = 1;
    for (const Graph::Arc* arc = a.begin(v); arc != a.end(v); ++arc) {
      const Graph::Arc* const other = b.find(w, map[arc->to]);
      if (other == nullptr || other->label != arc->label) return false;
    }
  }
  return true;
}

struct IsomorphismSearch {
  const Graph& a;
  const Graph& b;
  std::vector<Node>& map;
  std::size_t work_left;

  bool spend(std::size_t work) {
    if (work >= work_left) return false;
    work_left -= work;
    return true;
  }

  bool matches(const Partition& p, const Partition& q) {
    for (std::size_t i = 0; i < p.order().size(); ++i) map[p.order()[i]] = q.order()[i];
    return keeps_all_edges(a, b, map);
  }

  /// Most symmetric circuits need no search: any choice inside a class works. Try that first, without copies.
  bool quick(Partition p, Partition q) {
    while (!p.discrete()) {
      if (p.work() + q.work() >= work_left) return false;
      const std::uint32_t place = p.open_class().first;
      p.single_out(p.order()[place]);
      q.single_out(q.order()[place]);
      if (p.trace() != q.trace()) return false;
    }
    return matches(p, q);
  }

  Answer search(Partition p, const Partition& q) {
    if (p.trace() != q.trace()) return Answer::no;
    if (p.discrete()) return matches(p, q) ? Answer::yes : Answer::no;
    const auto [first, last] = p.open_class();
    const std::size_t before = p.work();
    p.single_out(p.order()[first]);
    if (!spend(p.work() - before + a.size())) return Answer::unknown;
    for (std::uint32_t i = first; i < last; ++i) {
      Partition next = q;
      next.single_out(q.order()[i]);
      if (!spend(next.work() - q.work() + b.size())) return Answer::unknown;
      const Answer answer = search(p, next);
      if (answer != Answer::no) return answer;
    }
    return Answer::no;
  }
};

}  // namespace

Answer find_isomorphism(const Graph& a, const Graph& b, std::vector<Node>& map, std::size_t max_work) {
  if (a.size() != b.size() || a.arcs.size() != b.arcs.size()) return Answer::no;
  map.assign(a.size(), kNone);
  const Partition p(a), q(b);
  if (p.trace() != q.trace()) return Answer::no;
  IsomorphismSearch s{a, b, map, max_work};
  if (s.quick(p, q)) return Answer::yes;
  return s.search(p, q);
}

}  // namespace sgm
