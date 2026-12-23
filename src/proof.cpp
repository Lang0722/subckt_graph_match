#include "proof.h"

#include <algorithm>
#include <functional>

#include "hash.h"

namespace sgm {
namespace {

constexpr std::uint64_t kNetLabel = 0x6e6574;       // any constants will do, as long as they differ
constexpr std::uint64_t kMember = kFirstBlockPin - 1;  // edge between a group and what it consists of

std::uint64_t net_label(Role role) { return combine(kNetLabel, static_cast<std::uint64_t>(role)); }

}  // namespace

std::optional<std::pair<std::uint64_t, std::uint64_t>> put_in_canonical_order(Cleaned& c) {
  GraphBuilder builder;
  std::vector<double> size(c.nets.size(), 0);
  for (const CleanNet& n : c.nets) builder.node(combine(net_label(n.role), n.port));
  for (const Unit& u : c.units) {
    const Node v = builder.node(u.label);
    size.push_back(u.size);
    if (u.is_branch()) {
      builder.edge(v, u.a, kEnd);
      builder.edge(v, u.b, kEnd);
      if (u.gate != kNone) builder.edge(v, u.gate, kGate);
    }
    for (const Pin& p : u.pins) builder.edge(v, p.net, p.label);
  }
  const CanonicalOrder found = canonical_order(builder.build(), size);

  std::vector<NetId> number(c.nets.size());
  std::vector<CleanNet> nets;
  std::vector<Unit> units;
  nets.reserve(c.nets.size());
  units.reserve(c.units.size());
  for (const Node v : found.order) {
    if (v < c.nets.size()) {
      number[v] = static_cast<NetId>(nets.size());
      nets.push_back(c.nets[v]);
    } else {
      units.push_back(std::move(c.units[v - c.nets.size()]));
    }
  }
  for (Unit& u : units) {
    if (u.is_branch()) {
      u.a = number[u.a];
      u.b = number[u.b];
      if (u.a > u.b) std::swap(u.a, u.b);
      if (u.gate != kNone) u.gate = number[u.gate];
    }
    for (Pin& p : u.pins) p.net = number[p.net];
    std::sort(u.pins.begin(), u.pins.end(),
              [](const Pin& x, const Pin& y) { return x.label != y.label ? x.label < y.label : x.net < y.net; });
  }
  c.nets = std::move(nets);
  c.units = std::move(units);
  return found.hash;
}

// -- building ---------------------------------------------------------------------------------------------------------

namespace {

class ProofBuilder {
 public:
  ProofBuilder(const Cleaned& circuit, bool supplies) : circuit_(circuit), number_(circuit.nets.size(), kNone) {
    supplies_ = supplies;
  }

  /// All nets have to be known before the first device is added.
  void use(NetId n) { number_[n] = 0; }

  void number_nets() {
    for (NetId n = 0; n < number_.size(); ++n) {
      if (number_[n] == kNone) continue;
      const CleanNet& net = circuit_.nets[n];
      number_[n] = builder_.node(net_label(supplies_ ? net.role : Role::automatic));
      out_.means.push_back(n);
      out_.role.push_back(net.role);
      out_.open.push_back(net.port || net.role != Role::signal);
    }
    out_.nets = static_cast<std::uint32_t>(out_.means.size());
  }

  Node device(std::uint64_t label, std::uint32_t part) {
    out_.means.push_back(part);
    out_.labels.push_back(label);
    return builder_.node(label);
  }
  void pin(Node device, NetId net, std::uint32_t label) { builder_.edge(device, number_[net], label); }
  void member(Node group, Node of) { builder_.edge(group, of, kMember); }

  /// Everything about a unit except the gate and ends of a transistor in a stack.
  void unit(std::uint32_t part, const Unit& u) {
    const Node v = device(u.label, part);
    if (u.is_branch()) {
      pin(v, u.a, kEnd);
      pin(v, u.b, kEnd);
      if (u.gate != kNone) pin(v, u.gate, kGate);
    }
    for (const Pin& p : u.pins) pin(v, p.net, p.label);
  }

  ProofGraph build() {
    out_.graph = builder_.build();
    std::sort(out_.labels.begin(), out_.labels.end());
    return std::move(out_);
  }

 private:
  const Cleaned& circuit_;
  bool supplies_;
  std::vector<Node> number_;  // net -> node
  GraphBuilder builder_;
  ProofGraph out_;
};

}  // namespace

ProofGraph proof_graph(const Cleaned& circuit, const Parts& units, bool supplies) {
  ProofBuilder b(circuit, supplies);
  for (NetId n = 0; n < circuit.nets.size(); ++n) b.use(n);
  b.number_nets();
  for (std::uint32_t i = 0; i < units.list.size(); ++i) b.unit(i, circuit.units[units.list[i].unit]);
  return b.build();
}

ProofGraph proof_graph(const Cleaned& circuit, const Trees& trees, bool supplies) {
  ProofBuilder b(circuit, supplies);
  const auto& parts = trees.parts.list;
  const std::function<void(std::uint32_t)> use = [&](std::uint32_t node) {
    const Tree& t = trees.nodes[node];
    if (t.kind == Tree::Kind::part) b.use(parts[t.part].gate);
    for (const std::uint32_t m : t.members) use(m);
  };
  for (const Trees::Root& r : trees.roots) {
    b.use(r.a);
    b.use(r.b);
    use(r.node);
  }
  for (std::size_t i = trees.others; i < parts.size(); ++i) {
    const Unit& u = circuit.units[parts[i].unit];
    if (u.is_branch()) {
      b.use(u.a);
      b.use(u.b);
    }
    for (const Pin& p : u.pins) b.use(p.net);
  }
  b.number_nets();

  const std::function<Node(std::uint32_t, std::uint64_t)> place = [&](std::uint32_t node, std::uint64_t label) {
    const Tree& t = trees.nodes[node];
    if (t.kind == Tree::Kind::part) {
      const Node v = b.device(label, t.part);
      b.pin(v, parts[t.part].gate, kGate);
      return v;
    }
    const Node v = b.device(combine(label, static_cast<std::uint64_t>(t.kind)), kNone);
    for (const std::uint32_t m : t.members) b.member(v, place(m, label));
    return v;
  };
  for (const Trees::Root& r : trees.roots) {
    const Node v = place(r.node, r.label);
    b.pin(v, r.a, kEnd);
    b.pin(v, r.b, kEnd);
  }
  for (std::uint32_t i = trees.others; i < parts.size(); ++i) b.unit(i, circuit.units[parts[i].unit]);
  return b.build();
}

// -- containment ------------------------------------------------------------------------------------------------------

namespace {

/// Keeps, for each node of the pattern, the set of places in the target it could still go to.
class InsideSearch {
 public:
  InsideSearch(const ProofGraph& pattern, const ProofGraph& target, bool any_supply, std::vector<Node>& map,
               std::size_t max_steps)
      : p_(pattern),
        t_(target),
        any_supply_(any_supply),
        map_(map),
        steps_left_(max_steps),
        words_((target.graph.size() + 63) / 64),
        room_(pattern.graph.size() * words_, 0),
        left_(pattern.graph.size(), 0),
        used_(target.graph.size(), 0) {}

  Answer run() {
    const auto n = static_cast<Node>(p_.graph.size());
    for (Node v = 0; v < n; ++v) {
      const bool net = v < p_.nets;
      const Node first = net ? 0 : t_.nets, last = net ? t_.nets : static_cast<Node>(t_.graph.size());
      for (Node u = first; u < last; ++u) {
        if (fits(v, u)) {
          row(v)[u / 64] |= std::uint64_t{1} << (u % 64);
          ++left_[v];
        }
      }
      if (left_[v] == 0) return Answer::no;
    }
    if (!settle()) return Answer::no;
    map_.assign(n, kNone);
    const Answer answer = search(0);
    if (answer == Answer::yes && !is_correct()) return Answer::unknown;  // cannot happen
    return answer;
  }

 private:
  std::uint64_t* row(Node v) { return room_.data() + v * words_; }
  bool allowed(Node v, Node u) { return (row(v)[u / 64] >> (u % 64)) & 1; }

  bool fits(Node v, Node u) const {
    const Graph &p = p_.graph, &t = t_.graph;
    const bool net = v < p_.nets;
    if (p.label[v] != t.label[u] &&
        !(net && any_supply_ && p_.role[v] != Role::signal && t_.role[u] == Role::signal)) {
      return false;
    }
    const std::size_t dp = p.degree(v), dt = t.degree(u);
    const bool open = net && p_.open[v];
    return open ? dt >= dp : dt == dp;
  }

  /// Drops places whose neighbours cannot be the neighbours that are needed, until nothing changes.
  bool settle() {
    const auto n = static_cast<Node>(p_.graph.size());
    std::vector<Node> queue(n);
    std::vector<char> waiting(n, 1);
    for (Node v = 0; v < n; ++v) queue[v] = v;
    std::vector<std::uint64_t> reached(words_);
    for (std::size_t head = 0; head < queue.size(); ++head) {
      const Node v = queue[head];
      waiting[v] = 0;
      for (const auto* arc = p_.graph.begin(v); arc != p_.graph.end(v); ++arc) {
        std::fill(reached.begin(), reached.end(), 0);
        for_each_place(v, [&](Node u) {
          for (const auto* a = t_.graph.begin(u); a != t_.graph.end(u); ++a) {
            if (a->label == arc->label) reached[a->to / 64] |= std::uint64_t{1} << (a->to % 64);
          }
        });
        if (!keep_only(arc->to, reached.data())) continue;
        if (left_[arc->to] == 0) return false;
        if (!waiting[arc->to]) {
          waiting[arc->to] = 1;
          queue.push_back(arc->to);
        }
      }
    }
    return true;
  }

  template <class F>
  void for_each_place(Node v, F&& f) {
    for (std::size_t w = 0; w < words_; ++w) {
      for (std::uint64_t bits = row(v)[w]; bits != 0; bits &= bits - 1) {
        f(static_cast<Node>(w * 64 + lowest_bit(bits)));
      }
    }
  }

  static std::uint32_t count_bits(std::uint64_t x) {
    x -= (x >> 1) & 0x5555555555555555u;
    x = (x & 0x3333333333333333u) + ((x >> 2) & 0x3333333333333333u);
    x = (x + (x >> 4)) & 0x0f0f0f0f0f0f0f0fu;
    return static_cast<std::uint32_t>((x * 0x0101010101010101u) >> 56);
  }
  static std::uint32_t lowest_bit(std::uint64_t x) { return count_bits((x & (~x + 1)) - 1); }

  /// True if the set of places for x became smaller.
  bool keep_only(Node x, const std::uint64_t* set) {
    std::uint32_t left = 0;
    for (std::size_t w = 0; w < words_; ++w) left += count_bits(row(x)[w] &= set[w]);
    const bool changed = left != left_[x];
    left_[x] = left;
    return changed;
  }

  Answer search(std::size_t placed) {
    const auto n = static_cast<Node>(p_.graph.size());
    if (placed == n) return Answer::yes;
    Node v = kNone;
    for (Node x = 0; x < n; ++x) {
      if (map_[x] == kNone && (v == kNone || left_[x] < left_[v])) v = x;
    }
    std::vector<Node> places;
    for_each_place(v, [&](Node u) { places.push_back(u); });

    // The neighbours of v are narrowed down to the neighbours of its place, and restored afterwards.
    std::vector<std::uint64_t> before, near(words_);
    std::vector<std::uint32_t> before_left;
    std::vector<Node> next;
    for (const auto* arc = p_.graph.begin(v); arc != p_.graph.end(v); ++arc) {
      if (map_[arc->to] != kNone) continue;
      next.push_back(arc->to);
      before.insert(before.end(), row(arc->to), row(arc->to) + words_);
      before_left.push_back(left_[arc->to]);
    }
    for (const Node u : places) {
      if (used_[u]) continue;
      if (steps_left_ == 0) return Answer::unknown;
      --steps_left_;
      bool good = true;
      for (const auto* arc = p_.graph.begin(v); arc != p_.graph.end(v) && good; ++arc) {
        const Node x = arc->to;
        if (map_[x] != kNone) {  // both ends are placed: is the edge there?
          const Graph::Arc* const edge = t_.graph.find(u, map_[x]);
          good = edge != nullptr && edge->label == arc->label;
          continue;
        }
        std::fill(near.begin(), near.end(), 0);
        for (const auto* a = t_.graph.begin(u); a != t_.graph.end(u); ++a) {
          if (a->label == arc->label && !used_[a->to]) near[a->to / 64] |= std::uint64_t{1} << (a->to % 64);
        }
        keep_only(x, near.data());
        good = left_[x] != 0;
      }
      if (good) {
        map_[v] = u;
        used_[u] = 1;
        const Answer answer = search(placed + 1);
        if (answer != Answer::no) return answer;
        used_[u] = 0;
        map_[v] = kNone;
      }
      for (std::size_t i = 0; i < next.size(); ++i) {
        std::copy_n(before.data() + i * words_, words_, row(next[i]));
        left_[next[i]] = before_left[i];
      }
    }
    return Answer::no;
  }

  bool is_correct() const {
    std::vector<char> taken(t_.graph.size(), 0);
    for (Node v = 0; v < p_.graph.size(); ++v) {
      const Node u = map_[v];
      if (taken[u] || !fits(v, u)) return false;
      taken[u] = 1;
      for (const auto* arc = p_.graph.begin(v); arc != p_.graph.end(v); ++arc) {
        const Graph::Arc* const edge = t_.graph.find(u, map_[arc->to]);
        if (edge == nullptr || edge->label != arc->label) return false;
      }
    }
    return true;
  }

  const ProofGraph& p_;
  const ProofGraph& t_;
  const bool any_supply_;
  std::vector<Node>& map_;
  std::size_t steps_left_;
  const std::size_t words_;
  std::vector<std::uint64_t> room_;  // one row of bits per pattern node, one bit per target node
  std::vector<std::uint32_t> left_;  // number of bits set in each row
  std::vector<char> used_;
};

}  // namespace

Answer find_inside(const ProofGraph& pattern, const ProofGraph& target, bool any_supply, std::vector<Node>& map,
                   std::size_t max_steps) {
  if (pattern.graph.size() > target.graph.size() || pattern.graph.arcs.size() > target.graph.arcs.size() ||
      !std::includes(target.labels.begin(), target.labels.end(), pattern.labels.begin(), pattern.labels.end())) {
    return Answer::no;
  }
  if (pattern.graph.size() == 0) {
    map.clear();
    return Answer::yes;
  }
  constexpr std::size_t kMaxTable = 200'000'000;  // bits, one for each pair of nodes
  if (pattern.graph.size() > kMaxTable / target.graph.size()) return Answer::unknown;
  return InsideSearch(pattern, target, any_supply, map, max_steps).run();
}

}  // namespace sgm
