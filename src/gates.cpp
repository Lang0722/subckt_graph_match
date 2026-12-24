#include "gates.h"

#include <algorithm>
#include <numeric>

namespace sgm {

std::vector<std::uint32_t> ordinary_gates(const Cleaned& circuit) {
  const std::size_t nets = circuit.nets.size();
  const auto role = [&](NetId n) { return circuit.nets[n].role; };
  std::vector<NetId> parent(nets);  // transistors that are connected without a supply in between belong together
  std::iota(parent.begin(), parent.end(), NetId{0});
  const auto find = [&](NetId n) {
    while (parent[n] != n) n = parent[n] = parent[parent[n]];
    return n;
  };
  for (const Unit& u : circuit.units) {
    if (u.behaviour != Behaviour::transistor || role(u.a) != Role::signal || role(u.b) != Role::signal) continue;
    parent[find(u.a)] = find(u.b);
  }

  struct Use {
    bool n_ends = false, p_ends = false, seen = false;  // seen: by a gate or another device, or from outside
  };
  std::vector<Use> use(nets);
  struct Input {
    NetId group, net;
    int polarity;
  };
  std::vector<Input> inputs;
  struct Group {
    bool good = true, ground = false, power = false;
    NetId output = kNone;
  };
  std::vector<Group> groups(nets);
  std::vector<std::uint32_t> group_of(circuit.units.size(), kNone);
  for (NetId n = 0; n < nets; ++n) use[n].seen = circuit.nets[n].port;
  for (std::size_t i = 0; i < circuit.units.size(); ++i) {
    const Unit& u = circuit.units[i];
    if (u.behaviour != Behaviour::transistor) {
      if (u.is_branch()) use[u.a].seen = use[u.b].seen = true;
      for (const Pin& p : u.pins) use[p.net].seen = true;
      continue;
    }
    use[u.gate].seen = true;
    const NetId inner = role(u.a) == Role::signal ? u.a : u.b;
    if (role(inner) != Role::signal) continue;  // between two supplies
    group_of[i] = find(inner);
    Group& g = groups[group_of[i]];
    const int polarity = u.type->polarity;
    g.good = g.good && polarity != 0;
    inputs.push_back({group_of[i], u.gate, polarity});
    for (const NetId end : {u.a, u.b}) {
      if (role(end) == Role::signal) {
        (polarity > 0 ? use[end].n_ends : use[end].p_ends) = true;
      } else {
        const bool ground = role(end) == Role::ground;
        (ground ? g.ground : g.power) = true;
        g.good = g.good && ground == (polarity > 0);
      }
    }
  }
  for (NetId n = 0; n < nets; ++n) {
    if (!use[n].n_ends && !use[n].p_ends) continue;
    Group& g = groups[find(n)];
    if (use[n].n_ends && use[n].p_ends) {
      g.good = g.good && g.output == kNone;
      g.output = n;
    } else {
      g.good = g.good && !use[n].seen;
    }
  }
  std::sort(inputs.begin(), inputs.end(),
            [](const Input& x, const Input& y) { return x.group != y.group ? x.group < y.group : x.net < y.net; });
  for (std::size_t i = 0; i < inputs.size();) {
    const Input first = inputs[i];
    int balance = 0;
    for (; i < inputs.size() && inputs[i].group == first.group && inputs[i].net == first.net; ++i) {
      balance += inputs[i].polarity;
    }
    Group& g = groups[first.group];
    g.good = g.good && balance == 0 && role(first.net) == Role::signal && first.net != g.output;
  }
  for (std::uint32_t& g : group_of) {
    if (g != kNone && !(groups[g].good && groups[g].ground && groups[g].power && groups[g].output != kNone)) g = kNone;
  }
  return group_of;
}

}  // namespace sgm
