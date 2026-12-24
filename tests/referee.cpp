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
  explicit Side(const Circuit& circuit)
      : c(circuit), wires(circuit.nets.size()), group(circuit.devices.size(), -1), is_transistor(circuit.devices.size(), 0) {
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
  bool is_gate_cap(std::size_t i) {
    return is_mos(c.devices[i]) && !is_transistor[i] && pin(i, 0) == pin(i, 2) && pin(i, 0) != pin(i, 1);
  }
  std::pair<NetId, NetId> ends(std::size_t i) { return {pin(i, 0), pin(i, is_mos(c.devices[i]) && !is_gate_cap(i) ? 2 : 1)}; }
  bool is_branch(std::size_t i) const {
    const std::string& t = c.devices[i].type;
    return is_mos(c.devices[i]) || t == "res" || t == "ind" || t == "cap";
  }
  /// The supplies are pins with telling names. If only wells are connected to those of one kind, or if there are none, it
  /// is a pin with wells of the right type only: the one with most of them, and any that is not the gate of something.
  void find_rails() {
    for (const bool ground : {false, true}) {
      std::set<NetId>& out = rails[ground];
      out.clear();
      for (NetId n = 0; n < c.nets.size(); ++n) {
        const std::string& name = c.nets[n].name;
        const bool low = name.find("vss") != std::string::npos || name == "gnd" || name == "vbb";
        const bool high = name.find("vdd") != std::string::npos || name == "vcc" || name == "vpp" || name == "vperi";
        if (c.nets[n].port && (ground ? low : high)) out.insert(wires.find(n));
      }
      bool is_used = false;
      std::size_t total = 0;
      std::map<NetId, std::size_t> wells, wrong_wells, gates, channels;
      for (std::size_t i = 0; i < c.devices.size(); ++i) {
        const Device& d = c.devices[i];
        if (d.type == "wire") continue;
        for (std::size_t k = 0; k < std::min<std::size_t>(d.pins.size(), 3); ++k) is_used = is_used || out.count(pin(i, k)) != 0;
        if (!is_mos(d)) continue;
        ++channels[pin(i, 0)];
        ++channels[pin(i, 2)];
        if (pin(i, 0) != pin(i, 1) && pin(i, 1) != pin(i, 2) && pin(i, 0) != pin(i, 2)) ++gates[pin(i, 1)];
        if (d.pins.size() < 4) continue;
        const bool is_right = (d.type == "nmos") == ground;
        ++(is_right ? wells : wrong_wells)[pin(i, 3)];
        total += is_right;
      }
      if (is_used) continue;
      for (NetId n = 0; n < c.nets.size(); ++n) {
        const NetId x = wires.find(n);
        if (!c.nets[n].port || wells[x] == 0 || wrong_wells[x] != 0) continue;
        if (2 * wells[x] > total || (channels[x] > 0 && gates[x] == 0)) out.insert(x);
      }
    }
  }
  bool is_rail(NetId n, bool ground) const { return rails[ground].count(n) != 0; }
  /// A pin that is the well of a transistor is a supply, whatever its name is.
  bool is_well(NetId n) {
    for (const Device& d : c.devices) {
      if (is_mos(d) && d.pins.size() > 3 && wires.find(d.pins[3]) == n) return true;
    }
    return false;
  }
  /// Finds the devices that no current ever flows through, and those that only sit between supplies. Without them, others
  /// can become useless, too.
  void find_idle() {
    find_rails();
    idle.assign(c.devices.size(), 0);
    for (bool changed = true; changed;) {
      changed = false;
      ways.assign(c.nets.size(), {});
      const auto is_used = [&](NetId n) { ways[n].insert({kOutside, kOutside + 1}); };
      for (NetId n = 0; n < c.nets.size(); ++n) {
        if (c.nets[n].port) is_used(wires.find(n));
      }
      for (std::size_t i = 0; i < c.devices.size(); ++i) {
        const std::string& type = c.devices[i].type;
        if (idle[i] || type == "wire") continue;
        if (is_branch(i) || type == "diode") {
          const auto [a, b] = ends(i);
          ways[a].insert(b);
          ways[b].insert(a);
          if (is_mos(c.devices[i]) && !is_gate_cap(i)) is_used(pin(i, 1));  // but wells carry no signal
        } else {
          for (std::size_t k = 0; k < c.devices[i].pins.size(); ++k) is_used(pin(i, k));
        }
      }
      for (std::size_t i = 0; i < c.devices.size(); ++i) {
        if (idle[i] || !does_nothing(i)) continue;
        idle[i] = 1;
        changed = true;
      }
    }
  }
  bool does_nothing(std::size_t i) {
    const Device& d = c.devices[i];
    const auto rail = [&](NetId n) { return is_rail(n, true) || is_rail(n, false); };
    if (d.type == "wire") return true;
    if (!is_branch(i) && d.type != "diode") return false;
    const auto [a, b] = ends(i);
    if (a == b || ways[a].size() == 1 || ways[b].size() == 1) return true;
    if (d.type == "diode") return is_rail(a, true) || is_rail(b, false);
    if (is_mos(d) && !is_gate_cap(i)) return is_rail(pin(i, 1), d.type == "nmos");
    return (d.type == "cap" || is_mos(d)) && rail(a) && rail(b);
  }

  /// A transistor between two inner nets of a stack that is laid out as several stacks side by side does nothing, either:
  /// whatever the gates do, both nets are connected with the same pins and gates without it.
  bool joins_copies(std::size_t i, Random& random) {
    if (!is_mos(c.devices[i]) || is_gate_cap(i)) return false;
    const auto [a, b] = ends(i);
    std::vector<char> matters(c.nets.size(), 0);
    for (NetId n = 0; n < c.nets.size(); ++n) {
      if (c.nets[n].port) matters[wires.find(n)] = 1;
    }
    for (std::size_t k = 0; k < c.devices.size(); ++k) {
      if (idle[k]) continue;
      for (std::size_t p = 0; p < std::min<std::size_t>(c.devices[k].pins.size(), 3); ++p) {
        if (!is_mos(c.devices[k]) || p == 1) matters[pin(k, p)] = 1;
      }
    }
    if (matters[a] || matters[b]) return false;
    for (int round = 0; round < 60; ++round) {
      const double on = round % 2 == 0 ? 0.5 : 0.8;
      std::map<std::pair<bool, NetId>, bool> gates;
      Connected connected(c.nets.size());
      for (std::size_t k = 0; k < c.devices.size(); ++k) {
        if (k == i || idle[k] || !is_mos(c.devices[k])) continue;
        const auto [it, added] = gates.emplace(std::pair(c.devices[k].type == "nmos", pin(k, 1)), false);
        if (added) it->second = random.chance(on);
        if (it->second) connected.join(pin(k, 0), pin(k, 2));
      }
      if (connected.find(a) == connected.find(b)) continue;
      for (NetId n = 0; n < c.nets.size(); ++n) {
        const NetId x = connected.find(n);
        if (matters[n] && (x == connected.find(a) || x == connected.find(b))) return false;
      }
    }
    return true;
  }

  const Circuit& c;
  Connected wires;
  std::unordered_map<std::string, NetId> net;
  std::unordered_map<std::string, std::size_t> device;
  std::vector<int> group;           // of each device, -1 = in none
  std::vector<char> is_transistor;  // the match says so, although source and drain are tied together
  std::vector<char> idle;
  std::set<NetId> rails[2];  // power and ground
  static constexpr NetId kOutside = 0xffff'0000;
  std::vector<std::set<NetId>> ways;  // where a current can go from each net, two or more if the net is used otherwise
};

/// What a note says after this beginning, item by item, or nothing if there is no such note.
std::vector<std::string> items_of_note(const sgm::Match& m, const std::string& beginning) {
  for (const std::string& note : m.notes) {
    if (note.compare(0, beginning.size(), beginning) != 0) continue;
    std::vector<std::string> out;
    for (std::size_t at = beginning.size(); at < note.size();) {
      const std::size_t end = std::min(note.find(", ", at), note.size());
      out.push_back(note.substr(at, end - at));
      at = end + 2;
    }
    return out;
  }
  return {};
}

/// Does a list of a note contain this name? It may have been cut short ("... and 3 more").
bool lists(const std::vector<std::string>& items, const std::string& name) {
  return std::any_of(items.begin(), items.end(), [&](const std::string& item) {
    return item == name || item.find(" more") != std::string::npos;
  });
}

std::string mirror(const std::string& type) {
  for (const auto& [n, p] : {std::pair("nmos", "pmos"), std::pair("npn", "pnp")}) {
    if (type == n || type == p) return type == n ? p : n;
  }
  return type;
}

}  // namespace

std::string objection(const Circuit& example, const Circuit& candidate, const sgm::Match& m, Random& random) {
  Side e(example), c(candidate);

  const bool contains = m.verdict == Verdict::contains, part_of = m.verdict == Verdict::part_of;
  for (const auto& [x, y] : m.nets) {
    if (e.net.count(x) == 0 || c.net.count(y) == 0) return "there is no net " + x + " or " + y;
  }

  // If one is inside the other, pins of the inner one may be tied together there. From here on, they are one net.
  const std::string of_small = part_of ? "of the candidate" : "of the example", in_big = part_of ? "in the example" : "in the candidate";
  const std::vector<std::string> ties = items_of_note(m, "pins " + of_small + " are tied together " + in_big + ": ");
  const std::vector<std::string> at_supply = items_of_note(m, "pins " + of_small + " are connected to a supply " + in_big + ": ");
  if (contains || part_of) {
    Side &small = contains ? e : c, &big = contains ? c : e;
    const auto is_open = [&](NetId n) {
      for (NetId x = 0; x < small.c.nets.size(); ++x) {
        if (small.c.nets[x].port && small.wires.find(x) == n) return true;
      }
      return false;
    };
    std::map<NetId, NetId> first;  // net of the big one -> net of the small one
    bool tied = false;
    for (const auto& [x, y] : m.nets) {
      const NetId inner = small.wires.find(contains ? e.net[x] : c.net[y]), outer = big.wires.find(contains ? c.net[y] : e.net[x]);
      const auto [it, fresh] = first.emplace(outer, inner);
      if (fresh) continue;
      if (!is_open(inner) || !is_open(it->second)) return "net " + (contains ? x : y) + " is tied to something, but it is no pin";
      tied = true;
      small.wires.join(inner, it->second);
      it->second = small.wires.find(inner);
    }
    if (tied != !ties.empty()) return "the note about pins that are tied together is wrong";
    e.find_rails();
    c.find_rails();
    for (const auto& [outer, inner] : first) {
      const auto is_rail = [](const Side& side, NetId n) { return side.is_rail(n, true) || side.is_rail(n, false); };
      if (is_rail(big, outer) && !is_rail(small, inner) && !small.is_well(inner) && at_supply.empty()) {
        return "a pin is on a supply, and no note says so";
      }
    }
  } else if (!ties.empty() || !at_supply.empty()) {
    return "a note about the place of one circuit in the other, although nothing is inside the other";
  }
  e.find_idle();
  c.find_idle();

  // The nets, one to one.
  std::vector<std::pair<NetId, NetId>> nets;
  std::map<NetId, NetId> partner, back;
  for (const auto& [x, y] : m.nets) {
    const NetId a = e.wires.find(e.net[x]), b = c.wires.find(c.net[y]);
    const bool fresh = partner.emplace(a, b).second, fresh_too = back.emplace(b, a).second;
    if (fresh != fresh_too || (!fresh && (ties.empty() || partner[a] != b))) return "net " + x + " or " + y + " is used twice";
    nets.emplace_back(a, b);
  }

  // The devices: every one in one place, and with the right type and gate. Where pins are tied together, devices of the
  // inner circuit can be parallel. Then they share those of the outer one, but there has to be one for each of them.
  std::map<std::vector<std::string>, std::pair<std::size_t, std::size_t>> shared;  // devices -> their group, how many use it
  for (std::size_t g = 0; g < m.devices.size(); ++g) {
    const auto& [x, y] = m.devices[g];
    if (x.names.empty() || y.names.empty()) return "an empty group of devices";
    if (x.type != y.type) return x.label() + " and " + y.label() + " are of different types";
    const std::vector<std::string>& outer = part_of ? x.names : y.names;
    const auto [place, is_first] = shared.try_emplace(outer, g, 0);
    if (++place->second.second > outer.size()) return "too many devices share " + (part_of ? x : y).label();
    if (!is_first && ties.empty() && at_supply.empty()) return "devices share " + (part_of ? x : y).label() + " without a reason";
    std::set<std::string> gates;
    for (Side* side : {&e, &c}) {
      const bool is_outer = side == (part_of ? &e : &c);
      for (const std::string& name : (side == &e ? x : y).names) {
        if (side->device.count(name) == 0) return "there is no device " + name;
        const std::size_t i = side->device[name];
        if (side->group[i] != -1 && !(is_outer && !is_first)) return "device " + name + " is used twice";
        side->group[i] = static_cast<int>(place->second.first);
        const std::string& type = side->c.devices[i].type;
        const bool is_type = x.type == (side == &e && m.swapped ? mirror(type) : type);
        if (is_type && (contains || part_of)) side->is_transistor[i] = 1;
        const bool gate_cap = side->is_gate_cap(i);
        if (gate_cap ? x.type != "cap" : !is_type) return name + " is no " + x.type;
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
      if (side->group[i] != -1 || side->idle[i]) continue;
      if (!side->joins_copies(i, random)) return side->c.devices[i].name + " is not mentioned";
      side->idle[i] = 1;
    }
  }
  const bool all = m.verdict == Verdict::identical || m.verdict == Verdict::equivalent;
  if (all && !(m.missing.empty() && m.extra.empty())) return "something is left over";
  if (contains && !m.missing.empty()) return "something of the example is missing";
  if (part_of && !m.extra.empty()) return "something of the candidate is left over";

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
        const auto [a, b] = side->ends(i);
        bool conducts = side->group[i] >= 0 && group_on[static_cast<std::size_t>(side->group[i])];
        if (by_gate && is_mos(d) && !side->is_gate_cap(i)) {
          if (side->idle[i]) continue;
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

  // One inside the other: nothing else may touch the inner nets, except where a note says so. Idle devices only count if
  // the match has them on its list.
  const auto is_something_else = [](const Side& side, std::size_t i) { return side.group[i] == -2 || (side.group[i] < 0 && !side.idle[i]); };
  const std::vector<std::string> tapped = items_of_note(m, "other devices are connected to inner nets " + of_small + ": ");
  std::set<std::string> touched;
  if (contains || part_of) {
    Side &small = contains ? e : c, &big = contains ? c : e;
    for (std::size_t i = 0; i < big.c.devices.size(); ++i) {
      if (!is_something_else(big, i)) continue;
      for (std::size_t k = 0; k < std::min<std::size_t>(big.c.devices[i].pins.size(), 3); ++k) {
        for (const auto& [inner, outer] : contains ? partner : back) {
          if (outer != big.pin(i, k)) continue;
          bool open = false, noted = false;
          for (NetId n = 0; n < small.c.nets.size(); ++n) {
            if (small.wires.find(n) != inner) continue;
            open = open || small.c.nets[n].port;
            noted = noted || lists(tapped, small.c.nets[n].name);
            touched.insert(small.c.nets[n].name);
          }
          if (!open && !noted) return big.c.devices[i].name + " touches " + big.c.nets[outer].name + ", which has to be internal";
        }
      }
    }
  }
  for (const std::string& name : tapped) {
    if (touched.count(name) == 0 && name.find(" more") == std::string::npos) return "nothing else is connected to " + name;
  }

  // Pins of the inner circuit that lead nowhere: a note has to say so, and to be right.
  const std::vector<std::string> unused = items_of_note(m, "pins " + of_small + " are not connected with anything " + in_big + ": ");
  if (!contains && !part_of) return unused.empty() ? "" : "a note about pins that are not connected, but nothing is inside the other";
  Side &small = contains ? e : c, &big = contains ? c : e;
  for (const auto& [x, y] : m.nets) {
    const std::string& name = contains ? x : y;
    const NetId inner = small.wires.find(small.net[name]), outer = big.wires.find(big.net[contains ? y : x]);
    std::size_t pins = 0;  // of the inner circuit on this net
    for (NetId n = 0; n < small.c.nets.size(); ++n) pins += small.c.nets[n].port && small.wires.find(n) == inner;
    bool is_used = pins != 1 || !small.c.nets[small.net[name]].port;
    for (NetId n = 0; n < big.c.nets.size(); ++n) is_used = is_used || (big.c.nets[n].port && big.wires.find(n) == outer);
    for (std::size_t i = 0; i < big.c.devices.size() && !is_used; ++i) {
      if (!is_something_else(big, i)) continue;
      for (std::size_t k = 0; k < std::min<std::size_t>(big.c.devices[i].pins.size(), 3); ++k) is_used = is_used || big.pin(i, k) == outer;
    }
    if (is_used && std::count(unused.begin(), unused.end(), name) > 0) return "pin " + name + " is connected with something";
    if (!is_used && !lists(unused, name)) return "pin " + name + " is not connected, and no note says so";
  }
  return "";
}

}  // namespace check
