#include "stacks.h"

#include <algorithm>

#include "hash.h"

namespace sgm {
namespace {

/// Marks the nets that cannot be the inside of a stack: anything touched by more than transistor channels. Units for which
/// skip(u) is true do not count.
template <class F>
std::vector<char> visible_nets(const Cleaned& circuit, F&& skip) {
  std::vector<char> visible(circuit.nets.size(), 0);
  for (NetId n = 0; n < visible.size(); ++n) visible[n] = circuit.nets[n].port || circuit.nets[n].role != Role::signal;
  for (std::uint32_t i = 0; i < circuit.units.size(); ++i) {
    const Unit& u = circuit.units[i];
    if (skip(i)) continue;
    for (const Pin& p : u.pins) visible[p.net] = 1;
    if (u.gate != kNone) visible[u.gate] = 1;
    if (u.is_branch() && u.behaviour != Behaviour::transistor) visible[u.a] = visible[u.b] = 1;
  }
  return visible;
}

Part part_of(const Cleaned& circuit, std::uint32_t unit) {
  const Unit& u = circuit.units[unit];
  return {unit, u.gate, u.size, u.extent};
}

/// Adds a part for each unit that is not a transistor and returns the number of the first one.
template <class F>
std::uint32_t add_others(const Cleaned& circuit, Parts& parts, F&& skip) {
  const auto first = static_cast<std::uint32_t>(parts.list.size());
  for (std::uint32_t i = 0; i < circuit.units.size(); ++i) {
    if (circuit.units[i].behaviour != Behaviour::transistor && !skip(i)) parts.list.push_back(part_of(circuit, i));
  }
  return first;
}

void merge(Part& x, const Part& y, bool in_series, Groups& merged) {
  x.size = joined_size(Behaviour::transistor, in_series, x.size, y.size);
  x.extent.add(y.extent, in_series);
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

  std::uint32_t add(const Part& transistor) {
    nodes.push_back({Tree::Kind::part, mix(transistor.gate + 16), static_cast<std::uint32_t>(parts.list.size()), {}});
    parts.list.push_back(transistor);
    return static_cast<std::uint32_t>(nodes.size() - 1);
  }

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

/// The same for trees that only differ in their gates.
std::uint64_t shape_of(const std::vector<Tree>& nodes, std::uint32_t node) {
  const Tree& t = nodes[node];
  if (t.kind == Tree::Kind::part) return 1;
  std::vector<std::uint64_t> shapes;
  for (const std::uint32_t member : t.members) shapes.push_back(shape_of(nodes, member));
  std::sort(shapes.begin(), shapes.end());
  std::uint64_t out = static_cast<std::uint64_t>(t.kind);
  for (const std::uint64_t x : shapes) out = combine(out, x);
  return out;
}

}  // namespace

Parts single_parts(const Cleaned& circuit) {
  Parts out{{}, Groups(circuit.units.size())};
  for (std::uint32_t i = 0; i < circuit.units.size(); ++i) out.list.push_back(part_of(circuit, i));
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
    if (u.behaviour == Behaviour::transistor) branches.push_back({u.label, u.a, u.b, {{part_of(circuit, i)}, {}}});
  }
  const auto nothing = [](std::uint32_t) { return false; };
  reduce(branches, visible_nets(circuit, nothing), ChainRules{out.parts.merged});
  for (auto& e : branches) {
    const auto first = static_cast<std::uint32_t>(out.parts.list.size());
    out.parts.list.insert(out.parts.list.end(), e.body.parts.begin(), e.body.parts.end());
    out.list.push_back({e.label, e.a, e.b, first, std::move(e.body.inner)});
  }
  out.others = add_others(circuit, out.parts, nothing);
  return out;
}

Trees find_trees(const Cleaned& circuit, bool through_idle) {
  Trees out;
  out.parts.merged = Groups(circuit.units.size());
  TreeRules rules{out.nodes, out.parts};
  std::vector<char> is_out(circuit.units.size(), 0);  // units that do not take part
  const auto is_skipped = [&](std::uint32_t i) { return is_out[i] != 0; };
  std::vector<Branch<std::uint32_t>> branches, rest;
  const auto add = [&](std::uint32_t i, std::vector<Branch<std::uint32_t>>& to) {
    const Unit& u = circuit.units[i];
    if (u.behaviour == Behaviour::transistor) to.push_back({u.label, u.a, u.b, rules.add(part_of(circuit, i))});
  };
  for (std::uint32_t i = 0; i < is_out.size(); ++i) {
    is_out[i] = through_idle && circuit.units[i].idle;
    if (!is_out[i]) add(i, branches);
  }
  const std::vector<char> gone = reduce(branches, visible_nets(circuit, is_skipped), rules);
  for (std::uint32_t i = 0; i < is_out.size(); ++i) {
    if (!is_out[i]) continue;
    const Unit& u = circuit.units[i];
    const auto is_gone = [&](NetId n) { return n != kNone && gone[n]; };
    is_out[i] = is_gone(u.a) || is_gone(u.b) || is_gone(u.gate) ||
                std::any_of(u.pins.begin(), u.pins.end(), [&](const Pin& p) { return is_gone(p.net); });
    if (!is_out[i]) add(i, rest);
  }
  if (!rest.empty()) {  // among themselves
    std::vector<char> visible = visible_nets(circuit, is_skipped);
    for (const auto& e : branches) visible[e.a] = visible[e.b] = 1;
    reduce(rest, visible, rules);
    branches.insert(branches.end(), rest.begin(), rest.end());
  }
  out.others = add_others(circuit, out.parts, is_skipped);
  out.is_complete = std::find(is_out.begin(), is_out.end(), 1) == is_out.end();

  const auto add_root = [&](std::uint64_t label, NetId a, NetId b, std::uint32_t node) {
    Trees::Root root{label, a, b, node, shape_of(out.nodes, node), kNone, false};
    std::vector<NetId> gates;
    for_each_part(out, node, [&](std::uint32_t number) {
      const Part& part = out.parts.list[number];
      root.wide = std::min(root.wide, part.extent.wide);
      root.repeats_gates = root.repeats_gates || part.extent.wide > 1 || part.extent.deep > 1;
      gates.push_back(part.gate);
    });
    std::sort(gates.begin(), gates.end());
    root.repeats_gates = root.repeats_gates || std::adjacent_find(gates.begin(), gates.end()) != gates.end();
    out.roots.push_back(root);
  };
  for (const auto& e : branches) {
    if (out.nodes[e.body].kind != Tree::Kind::parallel) {
      add_root(e.label, e.a, e.b, e.body);
      continue;
    }
    for (const std::uint32_t member : out.nodes[e.body].members) add_root(e.label, e.a, e.b, member);
  }
  return out;
}

bool find_image(const Trees& from, const Trees::Root& stack, const std::function<NetId(std::uint32_t)>& gate,
                const Trees& to, const Trees::Root& other, std::vector<Image>& out) {
  out.clear();
  std::vector<std::uint32_t> origin;  // of the parts of the image
  for_each_part(from, stack.node, [&](std::uint32_t part) { origin.push_back(part); });
  std::vector<Tree> nodes;
  Parts parts{{}, Groups(origin.size())};
  TreeRules rules{nodes, parts};
  const std::function<std::uint32_t(std::uint32_t)> build = [&](std::uint32_t node) {
    const Tree& t = from.nodes[node];
    if (t.kind == Tree::Kind::part) return rules.add({static_cast<std::uint32_t>(parts.list.size()), gate(t.part), 0, {}});
    std::uint32_t image = build(t.members.front());
    for (std::size_t i = 1; i < t.members.size(); ++i) image = rules.join(image, build(t.members[i]), t.kind);
    return image;
  };
  const std::function<bool(std::uint32_t, std::uint32_t)> compare = [&](std::uint32_t x, std::uint32_t y) {
    const Tree &a = nodes[x], &b = to.nodes[y];
    if (a.key != b.key || a.kind != b.kind || a.members.size() != b.members.size()) return false;
    if (a.kind == Tree::Kind::part) {
      const Part &here = parts.list[a.part], &there = to.parts.list[b.part];
      if (here.gate != there.gate || !there.extent.holds(here.extent)) return false;
      out.push_back({b.part, here.extent, {}});
      parts.merged.for_each(here.unit, [&](std::uint32_t i) { out.back().from.push_back(origin[i]); });
      return true;
    }
    for (std::size_t i = 0; i < a.members.size(); ++i) {
      if (!compare(a.members[i], b.members[i])) return false;
    }
    return true;
  };
  return stack.label == other.label && compare(build(stack.node), other.node);
}

}  // namespace sgm
