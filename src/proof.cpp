#include "proof.h"

#include <algorithm>
#include <numeric>
#include <tuple>
#include <unordered_map>

#include "gates.h"
#include "hash.h"

namespace sgm {
namespace {

constexpr std::uint64_t kNetLabel = 0x6e6574;       // any constants will do, as long as they differ
constexpr std::uint64_t kMember = kFirstBlockPin - 1;  // edge between a group and what it consists of

std::uint64_t net_label(Role role) { return combine(kNetLabel, static_cast<std::uint64_t>(role)); }

}  // namespace

std::optional<std::pair<std::uint64_t, std::uint64_t>> put_in_canonical_order(Cleaned& c, std::size_t max_work) {
  GraphBuilder builder;
  std::vector<double> size(c.nets.size(), 0);
  for (const CleanNet& n : c.nets) builder.node(combine(net_label(n.role), n.port));
  for (const Unit& u : c.units) {
    const Node v = builder.node(combine(combine(u.label, u.extent.wide), 2 * std::uint64_t{u.extent.deep} + u.idle));
    size.push_back(u.size);
    if (u.is_branch()) {
      builder.edge(v, u.a, kEnd);
      builder.edge(v, u.b, kEnd);
      if (u.gate != kNone) builder.edge(v, u.gate, kGate);
    }
    for (const Pin& p : u.pins) builder.edge(v, p.net, p.label);
  }
  const CanonicalOrder found = canonical_order(builder.build(), size, max_work);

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
  ProofBuilder(const Cleaned& circuit, const Parts& parts)
      : circuit_(circuit),
        parts_(parts),
        gate_of_(ordinary_gates(circuit)),
        number_(circuit.nets.size(), kNone),
        node_of_(circuit.units.size(), kNone) {}

  /// All nets have to be known before the first device is added.
  void use(NetId n) {
    if (n != kNone) number_[n] = 0;
  }

  void number_nets() {
    for (NetId n = 0; n < number_.size(); ++n) {
      if (number_[n] == kNone) continue;
      const CleanNet& net = circuit_.nets[n];
      number_[n] = builder_.node(net_label(net.role));
      out_.means.push_back(n);
      out_.role.push_back(net.role);
      out_.open.push_back(net.port || net.role != Role::signal);
    }
    out_.nets = static_cast<std::uint32_t>(out_.means.size());
    out_.kind.assign(out_.nets, 0);
    out_.in_gate.assign(out_.nets, 0);
    out_.idle.assign(out_.nets, 0);
    out_.pieces.assign(out_.nets, 1);
    out_.root.assign(out_.nets, kNone);
  }

  /// A device with all its pins.
  void device(std::uint32_t number) {
    const Part& part = parts_.list[number];
    const Unit& u = circuit_.units[part.unit];
    const Node v = add(u.label, u.label, number, part.extent.wide);
    look_at(v, number);
    if (u.is_branch()) {
      pin(v, u.a, kEnd);
      pin(v, u.b, kEnd);
      if (u.gate != kNone) pin(v, u.gate, kGate);
    }
    for (const Pin& p : u.pins) pin(v, p.net, p.label);
  }

  /// A stack with its ends and gates. What it consists of follows later, see inside().
  void stack(const Trees& trees, std::uint32_t number) {
    const Trees::Root& root = trees.roots[number];
    const Tree& t = trees.nodes[root.node];
    const bool is_single = t.kind == Tree::Kind::part;
    const std::uint64_t label = is_single ? root.label : group_label(root.label, t.kind);
    const Node v = add(root.label, label, is_single ? t.part : kNone, root.wide);
    out_.root.back() = number;
    std::vector<Node> gates;
    out_.gate.resize(trees.alternatives.empty() ? trees.others : parts_.list.size(), kNone);
    for_each_part(trees, root.node, [&](std::uint32_t part) {
      look_at(v, part);
      const NetId gate = parts_.list[part].gate;
      if (gate == kNone) return;
      gates.push_back(number_[gate]);
      out_.gate[part] = gates.back();
    });
    std::sort(gates.begin(), gates.end());
    gates.erase(std::unique(gates.begin(), gates.end()), gates.end());
    pin(v, root.a, kEnd);
    pin(v, root.b, kEnd);
    for (const Node net : gates) link(v, net, kGate);
    if (is_single && !gates.empty()) builder_.edge(v, gates[0], kGate);
  }

  /// The members of the group that is this node, as nodes of the graph alone.
  void inside(const Trees& trees, Node group, std::uint32_t node, std::uint64_t label) {
    for (const std::uint32_t member : trees.nodes[node].members) {
      const Tree& t = trees.nodes[member];
      const bool is_part = t.kind == Tree::Kind::part;
      const Node v = builder_.node(is_part ? label : group_label(label, t.kind));
      out_.means.push_back(is_part ? t.part : kNone);
      builder_.edge(group, v, kMember);
      if (is_part) {
        builder_.edge(v, number_[parts_.list[t.part].gate], kGate);
      } else {
        inside(trees, v, member, label);
      }
    }
  }

  /// Tells the alternatives what they exclude, and the other way round. They were added before all other devices.
  void exclude_rivals(const Trees& trees) {
    std::vector<std::pair<Node, Node>> pairs;
    for (Node k = 0; k < trees.alternatives.size(); ++k) {
      const Node v = out_.nets + k;
      const Trees::Alternative& alternative = trees.alternatives[k];
      for (const std::uint32_t rival : alternative.rivals) pairs.emplace_back(v, out_.nets + rival);
      std::vector<Node> others;
      for (const NetId n : alternative.inner) others.push_back(number_[n]);
      for_each_part(trees, trees.roots[trees.first_alternative() + k].node, [&](std::uint32_t part) {
        parts_.for_each_unit(part, [&](std::uint32_t unit) { others.push_back(node_of_[unit]); });
      });
      for (const Node w : others) {
        if (w == kNone) continue;  // a net that is inside of a stack in any case
        pairs.emplace_back(v, w);
        pairs.emplace_back(w, v);
      }
    }
    std::sort(pairs.begin(), pairs.end());
    pairs.erase(std::unique(pairs.begin(), pairs.end()), pairs.end());
    out_.first_rival.assign(count() + 1, 0);
    for (const auto& [v, w] : pairs) {
      ++out_.first_rival[v + 1];
      out_.rivals.push_back(w);
    }
    std::partial_sum(out_.first_rival.begin(), out_.first_rival.end(), out_.first_rival.begin());
  }

  Node count() const { return static_cast<Node>(out_.kind.size()); }

  ProofGraph build() {
    out_.graph = builder_.build();
    out_.count = count();
    const std::vector<std::uint64_t>& kind = out_.kind;
    out_.by_kind.resize(out_.count - out_.nets);
    std::iota(out_.by_kind.begin(), out_.by_kind.end(), out_.nets);
    std::stable_sort(out_.by_kind.begin(), out_.by_kind.end(), [&](Node x, Node y) { return kind[x] < kind[y]; });

    out_.first_link.assign(out_.count + 1, 0);
    for (const End& e : ends_) ++out_.first_link[e.at + 1];
    std::partial_sum(out_.first_link.begin(), out_.first_link.end(), out_.first_link.begin());
    std::sort(ends_.begin(), ends_.end(), [](const End& x, const End& y) {
      return std::tie(x.at, x.key, x.to) < std::tie(y.at, y.key, y.to);
    });
    out_.links.reserve(ends_.size());
    for (const End& e : ends_) {
      out_.links.push_back({e.key, e.to});
      if (e.at < out_.nets) out_.pieces[e.at] = std::max(out_.pieces[e.at], out_.pieces[e.to]);
    }
    return std::move(out_);
  }

 private:
  struct End {
    Node at;
    std::uint64_t key;
    Node to;
  };

  static std::uint64_t group_label(std::uint64_t label, Tree::Kind kind) {
    return combine(label, static_cast<std::uint64_t>(kind));
  }

  Node add(std::uint64_t kind, std::uint64_t label, std::uint32_t means, std::uint32_t pieces) {
    out_.kind.push_back(kind);
    out_.means.push_back(means);
    out_.in_gate.push_back(0);
    out_.idle.push_back(1);
    out_.pieces.push_back(pieces);
    out_.root.push_back(kNone);
    return builder_.node(label);
  }
  /// This is a part of node v.
  void look_at(Node v, std::uint32_t part) {
    parts_.for_each_unit(part, [&](std::uint32_t unit) {
      node_of_[unit] = v;
      if (!circuit_.units[unit].idle) out_.idle[v] = 0;
      if (gate_of_[unit] != kNone) out_.in_gate[v] = 1;
    });
  }
  void link(Node v, Node net, std::uint32_t label) {
    ends_.push_back({v, label, net});
    ends_.push_back({net, key_at_net(label, out_.kind[v]), v});
  }
  void pin(Node v, NetId net, std::uint32_t label) {
    builder_.edge(v, number_[net], label);
    link(v, number_[net], label);
  }

  const Cleaned& circuit_;
  const Parts& parts_;
  const std::vector<std::uint32_t> gate_of_;  // unit -> ordinary gate
  std::vector<Node> number_;                  // net -> node
  std::vector<Node> node_of_;                 // unit -> the last node that it is a part of
  GraphBuilder builder_;
  std::vector<End> ends_;
  ProofGraph out_;
};

/// Fills in the types. What makes them has to include everything that the search for one graph in another asks about a
/// single node, except for the rivals.
void find_types(ProofGraph& g) {
  std::vector<std::uint64_t> look(g.nets);
  for (Node v = 0; v < g.nets; ++v) {
    look[v] = combine(static_cast<std::uint64_t>(g.role[v]), g.pieces[v]);
    for (const ProofGraph::Link* i = g.links_begin(v); i != g.links_end(v); ++i) {
      look[v] = combine(combine(look[v], i->key), g.pieces[i->to]);
    }
  }
  g.type.resize(g.count - g.nets);
  std::unordered_map<std::uint64_t, std::uint32_t> number;
  for (const Node v : g.by_kind) {
    std::uint64_t h = combine(combine(g.kind[v], g.pieces[v]), g.in_gate[v] != 0);
    if (const Trees::Root* const stack = g.stack(v)) h = combine(combine(h, stack->shape), stack->repeats_gates);
    for (const ProofGraph::Link* i = g.links_begin(v); i != g.links_end(v); ++i) {
      h = combine(combine(h, i->key), look[i->to]);
    }
    const auto [it, is_new] = number.try_emplace(h, static_cast<std::uint32_t>(g.types.size()));
    if (is_new) g.types.push_back({v, 0});
    g.type[v - g.nets] = it->second;
    ++g.types[it->second].size;
  }
}

}  // namespace

std::vector<std::uint64_t> ProofGraph::labels_without_supplies() const {
  std::vector<std::uint64_t> out = graph.label;
  std::fill(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(nets), net_label(Role::signal));
  return out;
}

ProofGraph proof_graph(const Cleaned& circuit, const Parts& units) {
  ProofBuilder b(circuit, units);
  for (NetId n = 0; n < circuit.nets.size(); ++n) b.use(n);
  b.number_nets();
  for (std::uint32_t i = 0; i < units.list.size(); ++i) b.device(i);
  ProofGraph out = b.build();
  find_types(out);
  return out;
}

ProofGraph proof_graph(const Cleaned& circuit, std::shared_ptr<const Trees> trees) {
  const Parts& parts = trees->parts;
  ProofBuilder b(circuit, parts);
  for (const Trees::Root& r : trees->roots) {
    b.use(r.a);
    b.use(r.b);
    for_each_part(*trees, r.node, [&](std::uint32_t part) { b.use(parts.list[part].gate); });
  }
  const auto end_of_others = static_cast<std::uint32_t>(parts.first_shared());
  const auto end_of_stacks = static_cast<std::uint32_t>(trees->first_alternative());
  for (std::uint32_t i = trees->others; i < end_of_others; ++i) {
    const Unit& u = circuit.units[parts.list[i].unit];
    if (u.is_branch()) {
      b.use(u.a);
      b.use(u.b);
    }
    for (const Pin& p : u.pins) b.use(p.net);
  }
  b.number_nets();
  for (std::uint32_t i = end_of_stacks; i < trees->roots.size(); ++i) b.stack(*trees, i);
  const Node first = b.count();
  for (std::uint32_t i = 0; i < end_of_stacks; ++i) b.stack(*trees, i);
  for (std::uint32_t i = trees->others; i < end_of_others; ++i) b.device(i);
  if (!trees->alternatives.empty()) b.exclude_rivals(*trees);
  for (std::uint32_t i = 0; i < end_of_stacks; ++i) {
    const Trees::Root& r = trees->roots[i];
    b.inside(*trees, first + i, r.node, r.label);
  }
  ProofGraph out = b.build();
  out.trees = std::move(trees);
  find_types(out);
  return out;
}

}  // namespace sgm
