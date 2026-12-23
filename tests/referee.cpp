#include "referee.h"

#include <algorithm>
#include <map>
#include <numeric>
#include <set>
#include <stdexcept>
#include <unordered_map>

namespace check {
namespace {

using sgm::Circuit;
using sgm::Device;
using sgm::Verdict;
using NetId = std::uint32_t;

/// Sets of nets that are connected with each other.
class Connected {
 public:
  explicit Connected(std::size_t nets) : parent_(nets) { std::iota(parent_.begin(), parent_.end(), 0u); }
  NetId find(NetId n) {
    while (parent_[n] != n) n = parent_[n] = parent_[parent_[n]];
    return n;
  }
  void join(NetId a, NetId b) { parent_[find(a)] = find(b); }

 private:
  std::vector<NetId> parent_;
};

bool is_mos(const Device& d) { return d.type == "nmos" || d.type == "pmos"; }

/// One of the two circuits, with the nets of its wires joined.
struct Side {
  explicit Side(const Circuit& circuit) : c(circuit), wires(circuit.nets.size()), group(circuit.devices.size(), -1) {
    for (NetId n = 0; n < c.nets.size(); ++n) {
      if (!net.emplace(c.nets[n].name, n).second) throw std::runtime_error("two nets are called " + c.nets[n].name);
    }
    for (std::size_t i = 0; i < c.devices.size(); ++i) {
      if (!device.emplace(c.devices[i].name, i).second) {
        throw std::runtime_error("two devices are called " + c.devices[i].name);
      }
      if (c.devices[i].type == "wire") wires.join(c.devices[i].pins[0], c.devices[i].pins[1]);
    }
  }
  NetId pin(std::size_t i, std::size_t k) { return wires.find(c.devices[i].pins[k]); }
  std::size_t other_end(std::size_t i) const { return is_mos(c.devices[i]) ? 2 : 1; }
  bool is_branch(std::size_t i) const {
    const std::string& t = c.devices[i].type;
    return is_mos(c.devices[i]) || t == "res" || t == "ind" || t == "cap";
  }
  /// The supply that net n is wired to, by its name. The circuits of the tests all have telling ones.
  bool is_rail(NetId n, bool ground) {
    for (NetId x = 0; x < c.nets.size(); ++x) {
      const std::string& name = c.nets[x].name;
      if (!c.nets[x].port || wires.find(x) != n) continue;
      const bool low = name.find("vss") != std::string::npos || name == "gnd" || name == "vbb";
      const bool high = name.find("vdd") != std::string::npos || name == "vcc" || name == "vpp" || name == "vperi";
      if (ground ? low : high) return true;
    }
    return false;
  }
  /// Can no current ever flow through this device, or does it only sit between supplies?
  bool is_idle(std::size_t i) {
    const Device& d = c.devices[i];
    if (d.type == "wire" || d.type == "diode") return true;
    if (!is_branch(i)) return false;
    const NetId a = pin(i, 0), b = pin(i, other_end(i));
    if (a == b || (is_mos(d) && is_rail(pin(i, 1), d.type == "nmos"))) return true;
    const auto rail = [&](NetId n) { return is_rail(n, true) || is_rail(n, false); };
    return d.type == "cap" && rail(a) && rail(b);
  }

  const Circuit& c;
  Connected wires;
  std::unordered_map<std::string, NetId> net;
  std::unordered_map<std::string, std::size_t> device;
  std::vector<int> group;  // of each device, -1 = in none
};

std::string mirror(const std::string& type) {
  for (const auto& [n, p] : {std::pair("nmos", "pmos"), std::pair("npn", "pnp")}) {
    if (type == n || type == p) return type == n ? p : n;
  }
  return type;
}

}  // namespace

std::string objection(const Circuit& example, const Circuit& candidate, const sgm::Match& m, Random& random) {
  Side e(example), c(candidate);

  // The nets, one to one.
  std::vector<std::pair<NetId, NetId>> nets;
  std::map<NetId, NetId> partner, back;
  for (const auto& [x, y] : m.nets) {
    if (e.net.count(x) == 0 || c.net.count(y) == 0) return "there is no net " + x + " or " + y;
    const NetId a = e.wires.find(e.net[x]), b = c.wires.find(c.net[y]);
    if (!partner.emplace(a, b).second || !back.emplace(b, a).second) return "net " + x + " or " + y + " is used twice";
    nets.emplace_back(a, b);
  }

  // The devices: every one in one place, and with the right type and gate.
  for (std::size_t g = 0; g < m.devices.size(); ++g) {
    const auto& [x, y] = m.devices[g];
    if (x.names.empty() || y.names.empty()) return "an empty group of devices";
    if (x.type != y.type) return x.label() + " and " + y.label() + " are of different types";
    std::set<std::string> gates;
    for (Side* side : {&e, &c}) {
      for (const std::string& name : (side == &e ? x : y).names) {
        if (side->device.count(name) == 0) return "there is no device " + name;
        const std::size_t i = side->device[name];
        if (side->group[i] != -1) return "device " + name + " is used twice";
        side->group[i] = static_cast<int>(g);
        const std::string& type = side->c.devices[i].type;
        const bool gate_cap = is_mos(side->c.devices[i]) && side->pin(i, 0) == side->pin(i, 2);
        if (x.type != (gate_cap ? "cap" : side == &e && m.swapped ? mirror(type) : type)) return name + " is no " + x.type;
        if (!is_mos(side->c.devices[i]) || gate_cap) continue;
        const NetId gate = side->pin(i, 1);
        if (side == &e && partner.count(gate) == 0) return "the gate of " + name + " has no partner";
        gates.insert(std::to_string(side == &e ? partner[gate] : gate));
      }
    }
    if (gates.size() > 1) return "the gates of " + x.label() + " and " + y.label() + " are not the same net";
  }
  for (const auto& [list, side] : {std::pair(&m.missing, &e), std::pair(&m.extra, &c)}) {
    for (const sgm::DeviceGroup& group : *list) {
      for (const std::string& name : group.names) {
        if (side->device.count(name) == 0 || side->group[side->device[name]] != -1) return name + " is both in and out";
        side->group[side->device[name]] = -2;
      }
    }
  }

  // Everything else must be idle.
  for (Side* side : {&e, &c}) {
    for (std::size_t i = 0; i < side->c.devices.size(); ++i) {
      if (side->group[i] != -1 || side->is_idle(i)) continue;
      bool open_end = false;  // a transistor at the edge of a row
      if (is_mos(side->c.devices[i])) {
        for (const std::size_t k : {std::size_t{0}, std::size_t{2}}) {
          int users = side->c.nets[side->c.devices[i].pins[k]].port ? 2 : 0;
          for (std::size_t j = 0; j < side->c.devices.size(); ++j) {
            for (std::size_t p = 0; p < side->c.devices[j].pins.size(); ++p) users += side->pin(j, p) == side->pin(i, k);
          }
          open_end = open_end || users == 1;
        }
      }
      if (!open_end) return side->c.devices[i].name + " is not mentioned";
    }
  }
  const bool all = m.verdict == Verdict::identical || m.verdict == Verdict::equivalent;
  if (all && !(m.missing.empty() && m.extra.empty())) return "something is left over";
  if (m.verdict == Verdict::contains && !m.missing.empty()) return "something of the example is missing";
  if (m.verdict == Verdict::part_of && !m.extra.empty()) return "something of the candidate is left over";

  // Boxes: every pin.
  for (std::size_t i = 0; i < e.c.devices.size(); ++i) {
    for (std::size_t j = 0; j < c.c.devices.size(); ++j) {
      if (e.group[i] < 0 || e.group[i] != c.group[j] || e.is_branch(i) || c.is_branch(j)) continue;
      if (e.c.devices[i].type != "npn" && e.c.devices[i].type != "pnp" && e.c.devices[i].type != "diode") {
        return "unexpected type " + e.c.devices[i].type;
      }
      const std::size_t pins = e.c.devices[i].type == "diode" ? 2 : 3;  // without the substrate of a bipolar one
      for (std::size_t k = 0; k < pins; ++k) {
        const std::size_t other = m.swapped && pins == 2 ? 1 - k : k;
        if (partner.count(e.pin(i, k)) == 0 || partner[e.pin(i, k)] != c.pin(j, other)) {
          return "pin " + std::to_string(k) + " of " + e.c.devices[i].name + " is elsewhere";
        }
      }
    }
  }

  // Connections, by gates (only if both circuits are the same as a whole) and by groups.
  for (int round = 0; round < 60; ++round) {
    const bool by_gate = all && round % 2 == 0;
    const double on = round % 4 < 2 ? 0.5 : 0.8;
    std::vector<char> group_on(m.devices.size());
    for (char& x : group_on) x = random.chance(on);
    std::map<std::pair<bool, NetId>, bool> gate_on;  // by type and net of the candidate
    Connected in_e(e.c.nets.size()), in_c(c.c.nets.size());
    for (Side* side : {&e, &c}) {
      Connected& connected = side == &e ? in_e : in_c;
      for (std::size_t i = 0; i < side->c.devices.size(); ++i) {
        if (!side->is_branch(i)) continue;
        const Device& d = side->c.devices[i];
        const NetId a = side->pin(i, 0), b = side->pin(i, side->other_end(i));
        bool conducts = side->group[i] >= 0 && group_on[static_cast<std::size_t>(side->group[i])];
        if (by_gate && is_mos(d) && a != b) {
          if (side->is_idle(i)) continue;
          const NetId gate = side->pin(i, 1);
          const bool n = (d.type == "nmos") != (side == &e && m.swapped);
          const NetId key = side == &e ? (partner.count(gate) != 0 ? partner[gate] : gate + 1'000'000) : gate;
          const auto [it, added] = gate_on.emplace(std::pair(n, key), false);
          if (added) it->second = random.chance(on);
          conducts = it->second;
        }
        if (conducts) connected.join(a, b);
      }
    }
    for (const auto& [a, x] : nets) {
      for (const auto& [b, y] : nets) {
        if ((in_e.find(a) == in_e.find(b)) == (in_c.find(x) == in_c.find(y))) continue;
        return e.c.nets[a].name + " and " + e.c.nets[b].name + " are not connected in the same cases as " +
               c.c.nets[x].name + " and " + c.c.nets[y].name + (by_gate ? " (by gates)" : " (by groups)");
      }
    }
  }

  // One inside the other: nothing else may touch the inner nets.
  if (m.verdict == Verdict::contains || m.verdict == Verdict::part_of) {
    Side &small = m.verdict == Verdict::contains ? e : c, &big = m.verdict == Verdict::contains ? c : e;
    const auto& to_big = m.verdict == Verdict::contains ? partner : back;
    for (std::size_t i = 0; i < big.c.devices.size(); ++i) {
      if (big.group[i] >= 0 || big.is_idle(i)) continue;
      for (std::size_t k = 0; k < std::min<std::size_t>(big.c.devices[i].pins.size(), 3); ++k) {
        for (const auto& [inner, outer] : to_big) {
          if (outer != big.pin(i, k)) continue;
          bool open = false;
          for (NetId n = 0; n < small.c.nets.size(); ++n) open = open || (small.wires.find(n) == inner && small.c.nets[n].port);
          if (!open) return big.c.devices[i].name + " touches " + big.c.nets[outer].name + ", which has to be internal";
        }
      }
    }
  }
  return "";
}

}  // namespace check
