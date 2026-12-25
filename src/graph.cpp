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

Partition::Partition(const Graph& graph, const std::vector<std::uint64_t>& label)
    : graph_(&graph),
      order_(graph.size()),
      place_(graph.size()),
      class_(graph.size()),
      length_(graph.size(), 0),
      touched_(graph.size(), 0),
      gain_(graph.size(), 0),
      queued_(graph.size(), 0) {
  std::iota(order_.begin(), order_.end(), 0);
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

Partition::Partition(const Graph& graph, const Snapshot& snapshot)
    : graph_(&graph),
      order_(snapshot.order),
      place_(graph.size()),
      class_(graph.size()),
      length_(graph.size(), 0),
      touched_(graph.size(), 0),
      gain_(graph.size(), 0),
      queued_(graph.size(), 0),
      classes_(snapshot.classes.size()),
      open_(snapshot.open),
      work_(snapshot.work),
      trace_(snapshot.trace) {
  for (std::size_t c = 0; c < classes_; ++c) {
    const std::uint32_t start = snapshot.classes[c];
    const auto end = c + 1 < classes_ ? snapshot.classes[c + 1] : static_cast<std::uint32_t>(order_.size());
    length_[start] = end - start;
    for (std::uint32_t i = start; i < end; ++i) {
      place_[order_[i]] = i;
      class_[order_[i]] = start;
    }
  }
}

Partition::Snapshot Partition::snapshot() const {
  Snapshot out{order_, {}, open_, work_, trace_};
  out.classes.reserve(classes_);
  for (std::uint32_t start = 0; start < order_.size(); start += length_[start]) out.classes.push_back(start);
  return out;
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

}  // namespace sgm
