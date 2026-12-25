#include "isomorphism.h"

#include <algorithm>
#include <numeric>
#include <tuple>

#include "hash.h"

namespace sgm {
namespace {

using Hash = std::pair<std::uint64_t, std::uint64_t>;

/// Disjoint sets of nodes.
class Sets {
 public:
  explicit Sets(std::size_t size = 0) : parent_(size) { std::iota(parent_.begin(), parent_.end(), 0u); }
  std::size_t size() const { return parent_.size(); }
  Node find(Node v) {
    while (parent_[v] != v) v = parent_[v] = parent_[parent_[v]];
    return v;
  }
  void join(Node a, Node b) {
    a = find(a);
    b = find(b);
    parent_[std::max(a, b)] = std::min(a, b);
  }

 private:
  std::vector<Node> parent_;
};

/// The graph, written down in this order.
Hash written_down(const Graph& graph, const std::vector<Node>& order) {
  std::vector<std::uint32_t> place(graph.size());
  for (std::uint32_t i = 0; i < order.size(); ++i) place[order[i]] = i;
  std::uint64_t h1 = mix(graph.size()), h2 = combine(h1, graph.arcs.size());
  for (const Node v : order) {
    std::uint64_t arcs1 = 0, arcs2 = 0;
    for (const Graph::Arc* arc = graph.begin(v); arc != graph.end(v); ++arc) {
      const std::uint64_t h = combine(arc->label, place[arc->to]);
      arcs1 += h;
      arcs2 += mix(h);
    }
    h1 = combine(combine(h1, graph.label[v]), arcs1);
    h2 = combine(combine(h2, mix(graph.label[v])), arcs2);
  }
  return {h1, h2};
}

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

/// The parts of a graph that can be solved one by one, each with its nodes in rising order. Between two classes, it does
/// not matter for that whether the edges are drawn or those that are missing, so the smaller number of the two counts. A
/// node that is alone in its part is joined to all or none of the nodes of every class, like the rest of its class.
std::vector<std::vector<Node>> independent_parts(const Graph& g, const Partition& p) {
  const auto n = static_cast<Node>(g.size());
  Sets sets(n);
  std::vector<std::uint32_t> count(n, 0);  // class -> neighbours of one node in it
  std::vector<std::uint64_t> label(n, 0);
  std::vector<char> mixed(n, 0);           // class -> are there several labels on the edges to it?
  std::vector<char> neighbour(n, 0);
  std::vector<std::uint32_t> classes;
  for (std::uint32_t first = 0; first < n; first += p.class_size(first)) {
    const Node one = p.order()[first];
    classes.clear();
    for (const Graph::Arc* arc = g.begin(one); arc != g.end(one); ++arc) {
      const std::uint32_t c = p.class_of(arc->to);
      if (count[c]++ == 0) {
        label[c] = arc->label;
        classes.push_back(c);
      }
      mixed[c] = static_cast<char>(mixed[c] | (label[c] != arc->label));
    }
    const auto dense = [&](std::uint32_t c) { return !mixed[c] && 2 * count[c] > p.class_size(c); };
    const bool any_dense = std::any_of(classes.begin(), classes.end(), dense);
    for (std::uint32_t i = first; i < first + p.class_size(first); ++i) {
      const Node v = p.order()[i];
      for (const Graph::Arc* arc = g.begin(v); arc != g.end(v); ++arc) {
        if (!dense(p.class_of(arc->to))) sets.join(v, arc->to);
      }
      if (!any_dense) continue;
      for (const Graph::Arc* arc = g.begin(v); arc != g.end(v); ++arc) neighbour[arc->to] = 1;
      neighbour[v] = 1;
      for (const std::uint32_t c : classes) {
        if (!dense(c)) continue;
        for (std::uint32_t k = c; k < c + p.class_size(c); ++k) {
          if (!neighbour[p.order()[k]]) sets.join(v, p.order()[k]);
        }
      }
      for (const Graph::Arc* arc = g.begin(v); arc != g.end(v); ++arc) neighbour[arc->to] = 0;
      neighbour[v] = 0;
    }
    for (const std::uint32_t c : classes) {
      count[c] = 0;
      mixed[c] = 0;
    }
  }
  std::vector<std::vector<Node>> parts;
  std::vector<std::uint32_t> number(n, kNone);
  for (Node v = 0; v < n; ++v) {
    std::uint32_t& k = number[sets.find(v)];
    if (k == kNone) {
      k = static_cast<std::uint32_t>(parts.size());
      parts.emplace_back();
    }
    parts[k].push_back(v);
  }
  return parts;
}

/// What is known about a graph once it is solved.
struct Form {
  std::vector<Node> order;
  Hash hash;
  Sets orbits;
};

class Solver {
 public:
  explicit Solver(std::size_t max_work) : work_left_(max_work) {}

  /// Fills in the canonical form of the graph after the nodes in `path` have been singled out one after the other, which
  /// is how `p` came about. Interchangeable nodes are ordered by `rank`. Returns false if the effort limit was reached.
  bool solve(const Graph& g, Partition p, std::vector<Node>& path, const std::vector<std::uint32_t>& rank, Form& out) {
    constexpr int kDeepest = 1000;
    if (depth_ == kDeepest) return false;
    ++depth_;
    const bool done = solve_parts(g, std::move(p), path, rank, out);
    --depth_;
    return done;
  }

  /// Goes on with both partitions in the same way, without looking back, and checks the map that comes out. In most
  /// symmetric graphs, every choice is a good one.
  bool pair_up(const Graph& a, const Graph& b, Partition p, Partition q, std::vector<Node>& map) {
    const std::size_t before = p.work() + q.work();
    while (!p.discrete() && p.trace() == q.trace()) {
      const std::uint32_t first = p.open_class().first;
      const Node v = p.order()[first];
      // Within one graph, most nodes often stay where they are, and the others change places in pairs.
      Node w = v;
      if (q.class_of(w) != first) w = p.order()[q.class_of(v)];
      if (q.class_of(w) != first) w = q.order()[first];
      p.single_out(v);
      q.single_out(w);
    }
    spend(p.work() + q.work() - before + a.size() + a.arcs.size());
    if (p.trace() != q.trace()) return false;
    map.resize(a.size());
    for (std::size_t i = 0; i < p.order().size(); ++i) map[p.order()[i]] = q.order()[i];
    return keeps_all_edges(a, b, map);
  }

 private:
  bool spend(std::size_t work) {
    work_left_ -= std::min(work, work_left_);
    return work_left_ > 0;
  }

  bool solve_parts(const Graph& g, Partition p, std::vector<Node>& path, const std::vector<std::uint32_t>& rank, Form& out) {
    // The effort is counted as if the partition was made from scratch each time.
    spend(p.work() + g.size());
    if (!spend(g.size() + g.arcs.size())) return false;
    std::vector<std::vector<Node>> parts = independent_parts(g, p);
    const auto alone = [](const std::vector<Node>& part) { return part.size() == 1; };
    std::size_t largest = 0, open = 0;
    for (const std::vector<Node>& part : parts) {
      largest = std::max(largest, part.size());
      open += !alone(part);
    }
    if (open == 1 && 2 * largest > g.size()) {  // the rest is not worth a copy of the graph
      const auto part = std::find_if_not(parts.begin(), parts.end(), alone);
      std::vector<char> inside(g.size(), 0);
      for (const Node v : *part) inside[v] = 1;
      parts.clear();
      return try_nodes(g, std::move(p), path, inside, rank, out);
    }

    // First the nodes that need no further look, class by class. Nodes of one class are interchangeable there.
    out.order.clear();
    out.orbits = Sets(g.size());
    std::vector<char> single(g.size(), 0);
    for (const std::vector<Node>& part : parts) {
      if (alone(part)) single[part[0]] = 1;
    }
    for (const Node v : p.order()) {
      if (single[v]) out.order.push_back(v);
    }
    std::sort(out.order.begin(), out.order.end(), [&](Node v, Node w) {
      return std::tuple(p.class_of(v), rank[v]) < std::tuple(p.class_of(w), rank[w]);
    });
    for (std::size_t i = 1; i < out.order.size(); ++i) {
      if (p.class_of(out.order[i]) == p.class_of(out.order[i - 1])) out.orbits.join(out.order[i], out.order[i - 1]);
    }

    // Then the parts, equal ones next to each other.
    struct Piece {
      Hash hash;
      std::vector<std::uint32_t> ranks;
      std::vector<Node> order;
    };
    std::vector<Piece> pieces;
    std::vector<Node> place(g.size(), kNone);
    for (const std::vector<Node>& part : parts) {
      if (alone(part)) continue;
      Graph h;  // without the edges that leave the part, because they are the same for all nodes of a class
      std::vector<std::uint32_t> ranks;
      for (Node i = 0; i < part.size(); ++i) place[part[i]] = i;
      h.first.push_back(0);
      for (const Node v : part) {
        h.label.push_back(p.class_of(v));
        ranks.push_back(rank[v]);
        for (const Graph::Arc* arc = g.begin(v); arc != g.end(v); ++arc) {
          if (place[arc->to] != kNone) h.arcs.push_back({place[arc->to], arc->label});
        }
        h.first.push_back(static_cast<std::uint32_t>(h.arcs.size()));
      }
      for (const Node v : part) place[v] = kNone;
      Form form;
      std::vector<Node> nothing;
      if (!solve(h, Partition(h), nothing, ranks, form)) return false;
      Piece piece{form.hash, {}, {}};
      for (const Node i : form.order) {
        piece.order.push_back(part[i]);
        piece.ranks.push_back(ranks[i]);
      }
      for (Node i = 0; i < part.size(); ++i) out.orbits.join(part[i], part[form.orbits.find(i)]);
      pieces.push_back(std::move(piece));
    }
    std::sort(pieces.begin(), pieces.end(),
              [](const Piece& x, const Piece& y) { return std::tie(x.hash, x.ranks) < std::tie(y.hash, y.ranks); });
    for (std::size_t k = 0; k < pieces.size(); ++k) {
      out.order.insert(out.order.end(), pieces[k].order.begin(), pieces[k].order.end());
      if (k == 0 || pieces[k].hash != pieces[k - 1].hash) continue;
      for (std::size_t i = 0; i < pieces[k].order.size(); ++i) {
        out.orbits.join(pieces[k].order[i], pieces[k - 1].order[i]);
      }
    }
    out.hash = written_down(g, out.order);
    return true;
  }

  /// Tries the nodes of one class that lies `inside` of the only part.
  bool try_nodes(const Graph& g, Partition p, std::vector<Node>& path, const std::vector<char>& inside,
                 const std::vector<std::uint32_t>& rank, Form& out) {
    std::uint32_t first = kNone;
    for (std::uint32_t c = 0; c < g.size(); c += p.class_size(c)) {
      if (p.class_size(c) > 1 && inside[p.order()[c]] && (first == kNone || p.class_size(c) < p.class_size(first))) first = c;
    }
    const std::vector<std::uint32_t> finer = finer_ranks(g, p, rank);
    std::vector<Node> nodes(p.order().begin() + first, p.order().begin() + first + p.class_size(first));
    std::sort(nodes.begin(), nodes.end(), [&](Node v, Node w) { return finer[v] < finer[w]; });

    // The first one also shows which of the others are interchangeable. Its path can be long. So if there is not enough
    // memory to remember this partition meanwhile, it is made again.
    constexpr std::size_t kMostKept = 32'000'000;  // nodes
    std::optional<Partition::Snapshot> here;
    if (kept_ + g.size() <= kMostKept) here = p.snapshot();
    kept_ += here ? g.size() : 0;
    p.single_out(nodes[0]);
    path.push_back(nodes[0]);
    if (!solve(g, std::move(p), path, finer, out)) return false;
    path.pop_back();
    kept_ -= here ? g.size() : 0;
    if (here) {
      p = Partition(g, *here);
    } else {
      p = Partition(g);
      for (const Node v : path) p.single_out(v);
    }
    here.reset();
    spend(p.work() + g.size());
    Partition best = p;
    best.single_out(nodes[0]);
    if (!spend(best.work() - p.work() + g.size())) return false;

    std::vector<Node> tried{nodes[0]};
    std::vector<Node> map;
    for (std::size_t i = 1; i < nodes.size(); ++i) {
      const Node v = nodes[i];
      const Node orbit = out.orbits.find(v);
      if (std::any_of(tried.begin(), tried.end(), [&](Node w) { return out.orbits.find(w) == orbit; })) continue;
      Partition next = p;
      next.single_out(v);
      if (!spend(next.work() - p.work() + g.size())) return false;
      // In a graph without symmetry, the short way fails every time.
      if (next.trace() == best.trace() && misses_ <= hits_ + 10) {
        const bool found = pair_up(g, g, best, next, map);
        ++(found ? hits_ : misses_);
        if (found) {
          for (Node x = 0; x < g.size(); ++x) out.orbits.join(x, map[x]);
          continue;
        }
      }
      tried.push_back(v);
      if (next.trace() > best.trace()) continue;
      Form form;
      path.push_back(v);
      if (!solve(g, next, path, finer, form)) return false;
      path.pop_back();
      for (Node x = 0; x < g.size(); ++x) out.orbits.join(x, form.orbits.find(x));
      if (next.trace() == best.trace()) {
        if (form.hash == out.hash) {  // interchangeable after all
          for (std::size_t k = 0; k < g.size(); ++k) out.orbits.join(form.order[k], out.order[k]);
        }
        if (form.hash >= out.hash) continue;
      }
      best = std::move(next);
      out.order = std::move(form.order);
      out.hash = form.hash;
    }
    return true;
  }

  /// Ranks that also take the ranks of the neighbours into account, and those of their neighbours, and so on.
  std::vector<std::uint32_t> finer_ranks(const Graph& g, const Partition& p, const std::vector<std::uint32_t>& rank) {
    bool varied = false;
    for (std::uint32_t c = 0; c < g.size() && !varied; c += p.class_size(c)) {
      for (std::uint32_t i = c + 1; i < c + p.class_size(c); ++i) varied |= rank[p.order()[i]] != rank[p.order()[c]];
    }
    if (!varied) return rank;
    std::vector<std::uint64_t> label(g.size());
    for (Node v = 0; v < g.size(); ++v) label[v] = std::uint64_t{p.class_of(v)} << 32 | rank[v];
    const Partition by_rank(g, label);
    spend(by_rank.work() + g.size());
    std::vector<std::uint32_t> out(g.size());
    for (Node v = 0; v < g.size(); ++v) out[v] = by_rank.class_of(v);
    return out;
  }

  std::size_t work_left_;
  std::size_t kept_ = 0;  // nodes of all snapshots
  int depth_ = 0;
  int hits_ = 0, misses_ = 0;  // of pair_up() within one graph
};

}  // namespace

CanonicalOrder canonical_order(const Graph& graph, const std::vector<double>& size, std::size_t max_work) {
  CanonicalOrder out;
  std::vector<std::uint32_t> rank(graph.size(), 0);
  if (!size.empty()) {
    std::vector<double> sizes = size;
    std::sort(sizes.begin(), sizes.end());
    for (Node v = 0; v < graph.size(); ++v) {
      rank[v] = static_cast<std::uint32_t>(std::lower_bound(sizes.begin(), sizes.end(), size[v]) - sizes.begin());
    }
  }
  Form form;
  std::vector<Node> path;
  const Partition plain(graph);
  if (max_work > 0 && Solver(max_work).solve(graph, plain, path, rank, form)) {
    out.order = std::move(form.order);
    out.hash = form.hash;
    out.orbit.resize(graph.size());
    for (Node v = 0; v < graph.size(); ++v) out.orbit[v] = form.orbits.find(v);
    return out;
  }
  // Some order that depends as little as possible on how the graph was numbered.
  std::vector<std::uint64_t> label(graph.size());
  for (Node v = 0; v < graph.size(); ++v) label[v] = std::uint64_t{plain.class_of(v)} << 32 | rank[v];
  Partition p(graph, label);
  while (!p.discrete()) p.single_out(p.order()[p.open_class().first]);
  out.order = p.order();
  return out;
}

Answer find_isomorphism(const Graph& a, const Graph& b, std::vector<Node>& map, std::size_t max_work) {
  if (a.size() != b.size() || a.arcs.size() != b.arcs.size()) return Answer::no;
  const Partition p(a), q(b);
  if (p.trace() != q.trace()) return Answer::no;
  if (Solver(max_work).pair_up(a, b, p, q, map)) return Answer::yes;
  const std::vector<std::uint32_t> rank(a.size(), 0);
  Form form[2];
  std::vector<Node> path;
  if (!Solver(max_work).solve(a, p, path, rank, form[0])) return Answer::unknown;
  path.clear();
  if (!Solver(max_work).solve(b, q, path, rank, form[1])) return Answer::unknown;
  if (form[0].hash != form[1].hash) return Answer::no;
  map.resize(a.size());
  for (std::size_t i = 0; i < a.size(); ++i) map[form[0].order[i]] = form[1].order[i];
  return keeps_all_edges(a, b, map) ? Answer::yes : Answer::unknown;  // the latter cannot happen
}

}  // namespace sgm
