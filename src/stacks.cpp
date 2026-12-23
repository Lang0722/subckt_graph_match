#include "stacks.h"

#include <algorithm>

#include "hash.h"

namespace sgm {
namespace {

/// Marks the nets that cannot be the inside of a stack: anything touched by more than transistor channels.
std::vector<char> visible_nets(const Cleaned& circuit) {
  std::vector<char> visible(circuit.nets.size(), 0);
  for (NetId n = 0; n < visible.size(); ++n) visible[n] = circuit.nets[n].port || circuit.nets[n].role != Role::signal;
  for (const Unit& u : circuit.units) {
    for (const Pin& p : u.pins) visible[p.net] = 1;
    if (u.gate != kNone) visible[u.gate] = 1;
    if (u.is_branch() && u.behaviour != Behaviour::transistor) visible[u.a] = visible[u.b] = 1;
  }
  return visible;
}

/// Adds a part for each unit that is not a transistor and returns the number of the first one.
std::uint32_t add_others(const Cleaned& circuit, Parts& parts) {
  const auto first = static_cast<std::uint32_t>(parts.list.size());
  for (std::uint32_t i = 0; i < circuit.units.size(); ++i) {
    const Unit& u = circuit.units[i];
    if (u.behaviour != Behaviour::transistor) parts.list.push_back({i, kNone, u.size});
  }
  return first;
}

void merge(Part& x, const Part& y, bool in_series, Groups& merged) {
  x.size = joined_size(Behaviour::transistor, in_series, x.size, y.size);
  merged.join(x.unit, y.unit);
}

struct ChainBody {
  std::vector<Part> parts;
  std::vector<NetId> inner;
};

struct ChainRules {
  Groups& merged;

  static Part* with_gate(ChainBody& body, NetId gate) {
    const auto it = std::find_if(body.parts.begin(), body.parts.end(), [&](const Part& x) { return x.gate == gate; });
    return it == body.parts.end() ? nullptr : &*it;
  }

  void turn(ChainBody& p) {
    std::reverse(p.parts.begin(), p.parts.end());
    std::reverse(p.inner.begin(), p.inner.end());
  }
  bool parallel(ChainBody& p, ChainBody&& q) {  // the gates of a chain are all different
    if (p.parts.size() != q.parts.size()) return false;
    for (const Part& y : q.parts) {
      if (with_gate(p, y.gate) == nullptr) return false;
    }
    for (const Part& y : q.parts) merge(*with_gate(p, y.gate), y, false, merged);
    return true;
  }
  bool can_join(const ChainBody&, const ChainBody&) const { return true; }
  void series(ChainBody& p, ChainBody&& q, NetId middle) {
    p.inner.push_back(middle);
    p.inner.insert(p.inner.end(), q.inner.begin(), q.inner.end());
    for (const Part& y : q.parts) {
      if (Part* const x = with_gate(p, y.gate)) {
        merge(*x, y, true, merged);  // the same gate twice in a stack is one longer transistor
      } else {
        p.parts.push_back(y);
      }
    }
    p.inner.resize(p.parts.size() - 1);
  }
};

struct TreeRules {
  std::vector<Tree>& nodes;
  Parts& parts;

  /// Merges tree q into the equal tree p, transistor by transistor.
  void merge_trees(std::uint32_t p, std::uint32_t q, bool in_series) {
    if (nodes[p].kind == Tree::Kind::part) {
      merge(parts.list[nodes[p].part], parts.list[nodes[q].part], in_series, parts.merged);
      return;
    }
    for (std::size_t i = 0; i < nodes[p].members.size(); ++i) {
      merge_trees(nodes[p].members[i], nodes[q].members[i], in_series);
    }
  }

  std::uint32_t join(std::uint32_t p, std::uint32_t q, Tree::Kind kind) {
    std::vector<std::uint32_t> members;
    for (const std::uint32_t side : {p, q}) {
      const std::vector<std::uint32_t> own =
          nodes[side].kind == kind ? nodes[side].members : std::vector<std::uint32_t>{side};
      for (const std::uint32_t member : own) {
        const auto same = std::find_if(members.begin(), members.end(),
                                       [&](std::uint32_t x) { return nodes[x].key == nodes[member].key; });
        if (same == members.end()) {
          members.push_back(member);
        } else {
          merge_trees(*same, member, kind == Tree::Kind::series);
        }
      }
    }
    if (members.size() == 1) return members.front();
    std::sort(members.begin(), members.end(),
              [&](std::uint32_t x, std::uint32_t y) { return nodes[x].key < nodes[y].key; });
    std::uint64_t key = static_cast<std::uint64_t>(kind);
    for (const std::uint32_t member : members) key = combine(key, nodes[member].key);
    nodes.push_back({kind, key, kNone, std::move(members)});
    return static_cast<std::uint32_t>(nodes.size() - 1);
  }

  void turn(std::uint32_t&) {}
  bool can_join(std::uint32_t, std::uint32_t) const { return true; }
  bool parallel(std::uint32_t& p, std::uint32_t&& q) {
    p = join(p, q, Tree::Kind::parallel);
    return true;
  }
  void series(std::uint32_t& p, std::uint32_t&& q, NetId) { p = join(p, q, Tree::Kind::series); }
};

}  // namespace

Parts single_parts(const Cleaned& circuit) {
  Parts out{{}, Groups(circuit.units.size())};
  for (std::uint32_t i = 0; i < circuit.units.size(); ++i) {
    out.list.push_back({i, circuit.units[i].gate, circuit.units[i].size});
  }
  return out;
}

std::vector<std::uint32_t> devices_of(const Cleaned& circuit, const Parts& parts, std::uint32_t number) {
  std::vector<std::uint32_t> devices;
  parts.merged.for_each(parts.list[number].unit, [&](std::uint32_t unit) {
    circuit.merged.for_each(circuit.units[unit].device, [&](std::uint32_t d) { devices.push_back(d); });
  });
  std::sort(devices.begin(), devices.end());
  return devices;
}

DeviceGroup describe(const Cleaned& circuit, const Parts& parts, std::uint32_t number) {
  const Part& part = parts.list[number];
  const Unit& unit = circuit.units[part.unit];
  DeviceGroup out;
  out.type = unit.type != nullptr ? unit.type->name : circuit.source->devices[unit.device].type;
  for (const std::uint32_t d : devices_of(circuit, parts, number)) out.names.push_back(circuit.source->devices[d].name);
  if (part.gate != kNone) out.gate = circuit.net_name(part.gate);
  return out;
}

Chains find_chains(const Cleaned& circuit) {
  Chains out;
  out.parts.merged = Groups(circuit.units.size());
  std::vector<Branch<ChainBody>> branches;
  for (std::uint32_t i = 0; i < circuit.units.size(); ++i) {
    const Unit& u = circuit.units[i];
    if (u.behaviour == Behaviour::transistor) branches.push_back({u.label, u.a, u.b, {{{i, u.gate, u.size}}, {}}});
  }
  reduce(branches, visible_nets(circuit), ChainRules{out.parts.merged});
  for (auto& e : branches) {
    const auto first = static_cast<std::uint32_t>(out.parts.list.size());
    out.parts.list.insert(out.parts.list.end(), e.body.parts.begin(), e.body.parts.end());
    out.list.push_back({e.label, e.a, e.b, first, std::move(e.body.inner)});
  }
  out.others = add_others(circuit, out.parts);
  return out;
}

Trees find_trees(const Cleaned& circuit) {
  Trees out;
  out.parts.merged = Groups(circuit.units.size());
  std::vector<Branch<std::uint32_t>> branches;
  for (std::uint32_t i = 0; i < circuit.units.size(); ++i) {
    const Unit& u = circuit.units[i];
    if (u.behaviour != Behaviour::transistor) continue;
    const auto number = static_cast<std::uint32_t>(out.nodes.size());
    branches.push_back({u.label, u.a, u.b, number});
    out.nodes.push_back({Tree::Kind::part, mix(u.gate + 16), number, {}});
    out.parts.list.push_back({i, u.gate, u.size});
  }
  out.others = add_others(circuit, out.parts);
  reduce(branches, visible_nets(circuit), TreeRules{out.nodes, out.parts});
  for (const auto& e : branches) {
    if (out.nodes[e.body].kind != Tree::Kind::parallel) {
      out.roots.push_back({e.label, e.a, e.b, e.body});
      continue;
    }
    for (const std::uint32_t member : out.nodes[e.body].members) out.roots.push_back({e.label, e.a, e.b, member});
  }
  return out;
}

}  // namespace sgm
