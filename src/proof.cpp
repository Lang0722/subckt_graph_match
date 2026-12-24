#include "proof.h"

#include <algorithm>
#include <functional>
#include <numeric>
#include <tuple>

#include "gates.h"
#include "hash.h"

namespace sgm {
namespace {

constexpr std::uint64_t kNetLabel = 0x6e6574;       // any constants will do, as long as they differ
constexpr std::uint64_t kMember = kFirstBlockPin - 1;  // edge between a group and what it consists of
constexpr std::uint64_t kGroup = kFirstBlockPin - 2;   // the same edge seen from the other end

std::uint64_t net_label(Role role) { return combine(kNetLabel, static_cast<std::uint64_t>(role)); }

}  // namespace

std::optional<std::pair<std::uint64_t, std::uint64_t>> put_in_canonical_order(Cleaned& c) {
  GraphBuilder builder;
  std::vector<double> size(c.nets.size(), 0);
  for (const CleanNet& n : c.nets) builder.node(combine(net_label(n.role), n.port));
  for (const Unit& u : c.units) {
    const Node v = builder.node(combine(u.label, 2 * std::uint64_t{u.pieces} + u.idle));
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
  ProofBuilder(const Cleaned& circuit, const Parts& parts)
      : circuit_(circuit),
        parts_(parts),
        gate_of_(ordinary_gates(circuit)),
        number_(circuit.nets.size(), kNone) {}

  /// All nets have to be known before the first device is added.
  void use(NetId n) { number_[n] = 0; }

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
    out_.in_gate.assign(out_.nets, 0);
    out_.idle.assign(out_.nets, 0);
    out_.pieces.assign(out_.nets, 1);
  }

  Node device(std::uint64_t label, std::uint32_t part) {
    const std::uint32_t unit = part != kNone ? parts_.list[part].unit : kNone;
    out_.means.push_back(part);
    out_.in_gate.push_back(unit != kNone && gate_of_[unit] != kNone);
    out_.idle.push_back(unit == kNone || circuit_.units[unit].idle);
    out_.pieces.push_back(unit != kNone && parts_.merged.is_alone(unit) ? circuit_.units[unit].pieces : 1);
    return builder_.node(label);
  }
  void pin(Node device, NetId net, std::uint32_t label) {
    const Node n = number_[net];
    builder_.edge(device, n, label);
    ends_.push_back({device, label, n, false});
    ends_.push_back({n, label, device, true});
  }
  void member(Node group, Node of) {
    builder_.edge(group, of, kMember);
    ends_.push_back({group, kMember, of, true});
    ends_.push_back({of, kGroup, group, true});
    out_.in_gate[group] = out_.in_gate[of];
    out_.idle[group] = out_.idle[group] && out_.idle[of];
  }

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
    const std::vector<std::uint64_t>& label = out_.graph.label;
    const auto nodes = static_cast<Node>(label.size());
    out_.by_label.resize(nodes - out_.nets);
    std::iota(out_.by_label.begin(), out_.by_label.end(), out_.nets);
    std::stable_sort(out_.by_label.begin(), out_.by_label.end(), [&](Node x, Node y) { return label[x] < label[y]; });
    for (const Node v : out_.by_label) out_.labels.push_back(label[v]);

    out_.first_link.assign(nodes + 1, 0);
    for (End& e : ends_) {
      ++out_.first_link[e.at + 1];
      if (e.tell_kind) e.key = key_at_net(e.key, label[e.to]);
    }
    std::partial_sum(out_.first_link.begin(), out_.first_link.end(), out_.first_link.begin());
    std::sort(ends_.begin(), ends_.end(), [](const End& x, const End& y) {
      return std::tie(x.at, x.key, x.to) < std::tie(y.at, y.key, y.to);
    });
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
    bool tell_kind;  // of the node at the other end
  };

  const Cleaned& circuit_;
  const Parts& parts_;
  const std::vector<std::uint32_t> gate_of_;  // unit -> ordinary gate
  std::vector<Node> number_;                  // net -> node
  GraphBuilder builder_;
  std::vector<End> ends_;
  ProofGraph out_;
};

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
  for (std::uint32_t i = 0; i < units.list.size(); ++i) b.unit(i, circuit.units[units.list[i].unit]);
  return b.build();
}

ProofGraph proof_graph(const Cleaned& circuit, const Trees& trees) {
  ProofBuilder b(circuit, trees.parts);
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

}  // namespace sgm
