#include "gates.h"

#include <algorithm>
#include <numeric>
#include <tuple>

namespace sgm {

std::vector<std::uint32_t> ordinary_gates(const Cleaned& circuit) {
  const auto role = [&](NetId n) { return circuit.nets[n].role; };
  const auto is_transistor = [&](std::size_t i) {
    return circuit.units[i].behaviour == Behaviour::transistor && circuit.units[i].type->polarity != 0;
  };

  // A net belongs to the inside of a network if nothing but sources and drains of one polarity are connected with it.
  constexpr int kNothing = 0, kMixed = 2;  // otherwise the polarity
  std::vector<int> touched_by(circuit.nets.size(), kNothing);
  for (NetId n = 0; n < circuit.nets.size(); ++n) {
    if (circuit.nets[n].port || role(n) != Role::signal) touched_by[n] = kMixed;
  }
  for (std::size_t i = 0; i < circuit.units.size(); ++i) {
    const Unit& u = circuit.units[i];
    if (is_transistor(i)) {
      touched_by[u.gate] = kMixed;
      for (const NetId end : {u.a, u.b}) {
        int& by = touched_by[end];
        by = by == kNothing || by == u.type->polarity ? u.type->polarity : kMixed;
      }
      continue;
    }
    if (u.is_branch()) touched_by[u.a] = touched_by[u.b] = kMixed;
    if (u.gate != kNone) touched_by[u.gate] = kMixed;
    for (const Pin& p : u.pins) touched_by[p.net] = kMixed;
  }

  // Networks: transistors that are connected by nets inside. Which nets are at their ends?
  std::vector<std::uint32_t> network(circuit.units.size());
  std::iota(network.begin(), network.end(), 0u);
  const auto find = [&](std::uint32_t i) {
    while (network[i] != i) i = network[i] = network[network[i]];
    return i;
  };
  std::vector<std::uint32_t> first(circuit.nets.size(), kNone);  // transistor at a net inside
  struct Ends {
    NetId supply = kNone, output = kNone;
    bool good = true;
    void add(NetId& place, NetId net) {
      good = good && (place == kNone || place == net);
      place = net;
    }
  };
  std::vector<Ends> ends(circuit.units.size());
  for (std::uint32_t i = 0; i < circuit.units.size(); ++i) {
    if (!is_transistor(i)) continue;
    for (const NetId net : {circuit.units[i].a, circuit.units[i].b}) {
      if (touched_by[net] == kMixed) continue;
      if (first[net] == kNone) first[net] = i;
      network[find(i)] = find(first[net]);
    }
  }
  for (std::uint32_t i = 0; i < circuit.units.size(); ++i) {
    if (!is_transistor(i)) continue;
    const Unit& u = circuit.units[i];
    Ends& e = ends[find(i)];
    for (const NetId net : {u.a, u.b}) {
      if (touched_by[net] != kMixed) continue;
      if (role(net) == Role::signal) {
        e.add(e.output, net);
      } else {
        e.add(e.supply, net);
        e.good = e.good && (role(net) == Role::ground) == (u.type->polarity > 0);
      }
    }
  }

  // The networks between an output and the supplies are a gate if N and P have the same inputs.
  struct Input {
    NetId output, net;
    int polarity;
  };
  std::vector<Input> inputs;
  struct Output {
    bool good = true, n = false, p = false;
  };
  std::vector<Output> outputs(circuit.nets.size());
  std::vector<std::uint32_t> gate(circuit.units.size(), kNone);
  for (std::uint32_t i = 0; i < circuit.units.size(); ++i) {
    if (!is_transistor(i)) continue;
    const Ends& e = ends[find(i)];
    if (!e.good || e.supply == kNone || e.output == kNone) continue;
    gate[i] = e.output;
    const int polarity = circuit.units[i].type->polarity;
    (polarity > 0 ? outputs[e.output].n : outputs[e.output].p) = true;
    inputs.push_back({e.output, circuit.units[i].gate, polarity});
  }
  std::sort(inputs.begin(), inputs.end(),
            [](const Input& x, const Input& y) { return std::tie(x.output, x.net) < std::tie(y.output, y.net); });
  for (std::size_t i = 0; i < inputs.size();) {
    const Input at = inputs[i];
    int balance = 0;
    for (; i < inputs.size() && inputs[i].output == at.output && inputs[i].net == at.net; ++i) balance += inputs[i].polarity;
    outputs[at.output].good =
        outputs[at.output].good && balance == 0 && role(at.net) == Role::signal && at.net != at.output;
  }
  for (std::uint32_t& g : gate) {
    if (g != kNone && !(outputs[g].good && outputs[g].n && outputs[g].p)) g = kNone;
  }
  return gate;
}

}  // namespace sgm
