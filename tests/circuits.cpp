#include "circuits.h"

#include <algorithm>
#include <map>
#include <numeric>
#include <set>
#include <sstream>
#include <stdexcept>

#include "sgm/spice.h"

namespace check {

using sgm::Circuit;
using sgm::CircuitBuilder;
using sgm::Device;
using sgm::Role;
using NetId = std::uint32_t;

std::uint64_t Random::bits() {  // SplitMix64
  std::uint64_t x = state_ += 0x9E3779B97F4A7C15;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EB;
  return x ^ (x >> 31);
}

std::string described(const Circuit& circuit) {
  std::set<std::string> ports, globals;
  for (const sgm::Net& n : circuit.nets) {
    if (n.port) ports.insert(n.name);
    if (n.global) globals.insert(n.name);
  }
  std::vector<std::string> lines;
  for (const Device& d : circuit.devices) {
    std::ostringstream line;
    line << d.name << ' ' << d.type;
    for (const NetId pin : d.pins) line << ' ' << circuit.nets.at(pin).name;
    line << ' ' << d.size;
    lines.push_back(line.str());
  }
  std::sort(lines.begin(), lines.end());
  std::string out = "ports";
  for (const std::string& port : ports) out += " " + port;
  if (!globals.empty()) out += "\nglobal";
  for (const std::string& net : globals) out += " " + net;
  for (const std::string& line : lines) out += "\n" + line;
  return out;
}

std::vector<Circuit> library(const std::string& name) {
  sgm::SpiceReader reader;
  reader.read_file(std::string(SGM_CIRCUITS) + name + ".sp");
  std::vector<Circuit> out;
  for (std::size_t i = 0; i < reader.cells().size(); ++i) out.push_back(reader.flatten(i));
  return out;
}

std::vector<Circuit> whole_library() {
  std::vector<Circuit> out;
  for (const char* file : {"examples", "variants", "others"}) {
    for (Circuit& c : library(file)) out.push_back(std::move(c));
  }
  return out;
}

Circuit from_library(const std::string& name) {
  for (Circuit& c : whole_library()) {
    if (c.name == name) return std::move(c);
  }
  throw std::runtime_error("no circuit " + name);
}

Circuit shuffled(const Circuit& circuit, Random& random) {
  Circuit out = circuit;
  std::vector<NetId> order(circuit.nets.size());
  std::iota(order.begin(), order.end(), 0u);
  random.shuffle(order);
  for (NetId n = 0; n < order.size(); ++n) out.nets[order[n]] = circuit.nets[n];
  for (Device& d : out.devices) {
    for (NetId& n : d.pins) n = order[n];
  }
  random.shuffle(out.devices);
  return out;
}

namespace {

/// The supplies of the library, and what others call them.
const std::map<std::string, std::vector<std::string>> kSupplies = {
    {"vdd", {"vdd", "vddq", "vcc", "dvdd", "vdd_core", "vperi"}},
    {"vddl", {"vddl", "vdd", "vdd1"}},
    {"vddh", {"vddh", "vddio", "vdd2"}},
    {"vpp", {"vpp"}},
    {"vss", {"vss", "gnd", "vssq", "dvss"}},
    {"vbb", {"vbb"}}};

}  // namespace

bool is_supply(const sgm::Net& net) { return net.port && kSupplies.count(net.name) != 0; }

namespace {

/// A circuit that is being worked on.
class Editor {
 public:
  Editor(const Circuit& circuit, Random& random) : c(circuit), rng(random) {}

  bool is_supply(NetId n) const { return check::is_supply(c.nets[n]); }
  bool is_ground(NetId n) const { return is_supply(n) && (c.nets[n].name == "vss" || c.nets[n].name == "vbb"); }
  static bool is_mos(const Device& d) { return d.type == "nmos" || d.type == "pmos"; }

  NetId net(bool port = false) {
    c.nets.push_back({"extra_net" + std::to_string(c.nets.size()), Role::automatic, port});
    return static_cast<NetId>(c.nets.size() - 1);
  }
  void device(const std::string& type, std::vector<NetId> pins, double size) {
    c.devices.push_back({"extra" + std::to_string(c.devices.size()), type, std::move(pins), size});
  }
  std::vector<NetId> supplies(bool ground) const {
    std::vector<NetId> out;
    for (NetId n = 0; n < c.nets.size(); ++n) {
      if (is_supply(n) && is_ground(n) == ground) out.push_back(n);
    }
    return out;
  }
  /// Nets that carry a signal, without those that are only a well.
  std::vector<NetId> signals() const {
    std::vector<char> used(c.nets.size(), 0);
    for (const Device& d : c.devices) {
      for (std::size_t k = 0; k < std::min<std::size_t>(d.pins.size(), 3); ++k) used[d.pins[k]] = 1;
    }
    std::vector<NetId> out;
    for (NetId n = 0; n < c.nets.size(); ++n) {
      if (used[n] && !is_supply(n)) out.push_back(n);
    }
    return out;
  }
  /// The well of the transistors of this type.
  NetId well(const std::string& type, NetId otherwise) const {
    for (const Device& d : c.devices) {
      if (d.type == type && d.pins.size() > 3) return d.pins[3];
    }
    return otherwise;
  }

  /// Nets that only join the channels of two transistors of the same type, and those transistors.
  struct Joint {
    NetId net;
    std::size_t first, second;
  };
  std::vector<Joint> joints() const {
    std::vector<std::vector<std::pair<std::size_t, std::size_t>>> users(c.nets.size());
    for (std::size_t i = 0; i < c.devices.size(); ++i) {
      for (std::size_t k = 0; k < std::min<std::size_t>(c.devices[i].pins.size(), 3); ++k) {
        users[c.devices[i].pins[k]].emplace_back(i, k);
      }
    }
    std::vector<Joint> out;
    for (NetId n = 0; n < c.nets.size(); ++n) {
      if (c.nets[n].port || users[n].size() != 2) continue;
      const auto [i, pin_i] = users[n][0];
      const auto [j, pin_j] = users[n][1];
      if (i != j && pin_i != 1 && pin_j != 1 && is_mos(c.devices[i]) && c.devices[i].type == c.devices[j].type) {
        out.push_back({n, i, j});
      }
    }
    return out;
  }

  Circuit c;
  Random& rng;
};

}  // namespace

// -- the same circuit -------------------------------------------------------------------------------------------------

Circuit disguised(const Circuit& circuit, Random& rng, bool same_supplies) {
  Editor e(circuit, rng);
  Circuit& c = e.c;

  std::map<std::string, double> scale;  // the same for both types of transistors
  for (Device& d : c.devices) {
    const auto [it, added] = scale.try_emplace(d.type == "pmos" ? "nmos" : d.type, 0);
    if (added) it->second = 0.5 + 2 * rng.share();
    d.size *= it->second * (0.95 + 0.1 * rng.share());
  }
  for (const Editor::Joint& j : e.joints()) {  // the order inside a series stack
    if (rng.chance(0.35)) std::swap(c.devices[j.first].pins[1], c.devices[j.second].pins[1]);
  }
  std::vector<char> split(c.devices.size(), 0);
  for (const Editor::Joint& j : e.joints()) {  // a stack laid out as two separate pairs of fingers
    if (!rng.chance(0.25)) continue;
    const NetId twin = e.net();
    for (const std::size_t i : {j.first, j.second}) {
      split[i] = 1;
      c.devices[i].size /= 2;
      Device d = c.devices[i];
      std::replace(d.pins.begin(), d.pins.end(), j.net, twin);
      e.device(d.type, d.pins, d.size);
    }
  }
  for (std::size_t i = 0; i < split.size(); ++i) {
    const auto copies = static_cast<double>(rng.between(2, 4));
    const std::string type = c.devices[i].type;
    const bool mos = Editor::is_mos(c.devices[i]);
    if ((mos && rng.chance(0.25)) || (type == "cap" && rng.chance(0.5))) {  // units in parallel
      c.devices[i].size /= copies;
      const Device d = c.devices[i];
      for (int k = 1; k < copies; ++k) e.device(d.type, d.pins, d.size);
    } else if ((mos && !split[i] && c.devices[i].pins[0] != c.devices[i].pins[2] && rng.chance(0.08)) ||
               (type == "res" && rng.chance(0.5))) {  // units in series
      const std::size_t end = mos ? 2 : 1;
      c.devices[i].size *= mos ? copies : 1 / copies;
      const Device d = c.devices[i];
      NetId last = d.pins[end];
      for (int k = 1; k < copies; ++k) {
        std::vector<NetId> pins = d.pins;
        pins[0] = e.net();
        pins[end] = last;
        last = pins[0];
        e.device(d.type, pins, d.size);
      }
      c.devices[i].pins[end] = last;
    }
  }

  const std::vector<NetId> grounds = e.supplies(true), powers = e.supplies(false), signals = e.signals();
  const auto transistors = std::count_if(c.devices.begin(), c.devices.end(), Editor::is_mos);
  if (transistors > 1 && !grounds.empty() && !signals.empty() && rng.chance(0.6)) {
    const NetId n_well = e.well("nmos", grounds[0]);
    const NetId p_well = powers.empty() ? n_well : e.well("pmos", powers[0]);
    for (std::size_t k = rng.below(4); k > 0; --k) {
      const NetId net = rng.pick(signals), ground = rng.pick(grounds);
      switch (rng.below(5)) {
        case 0: e.device("nmos", {net, ground, ground, n_well}, 5); break;                         // tied off
        case 1: if (!powers.empty()) e.device("pmos", {net, powers[0], powers[0], p_well}, 5); break;
        case 2: e.device("nmos", {e.net(), ground, net, n_well}, 5); break;                        // edge of a row
        case 3: if (!powers.empty()) e.device("nmos", {ground, powers[0], ground, n_well}, 5); break;  // decap
        default: e.device("diode", {ground, net}, 1);                                              // antenna diode
      }
    }
  }
  if (!signals.empty() && rng.chance(0.2)) {  // a net split by a metal resistor
    const NetId net = rng.pick(signals), half = e.net();
    for (Device& d : c.devices) {
      for (std::size_t k = 0; k < std::min<std::size_t>(d.pins.size(), 3); ++k) {
        if (d.pins[k] == net && rng.chance(0.5)) d.pins[k] = half;
      }
    }
    e.device("wire", {net, half}, 0);
  }
  for (Device& d : c.devices) {
    if (Editor::is_mos(d) && rng.chance(0.5)) std::swap(d.pins[0], d.pins[2]);
    if ((d.type == "res" || d.type == "cap") && rng.chance(0.5)) std::swap(d.pins[0], d.pins[1]);
  }

  std::vector<std::size_t> numbers(c.nets.size() + c.devices.size());
  std::iota(numbers.begin(), numbers.end(), std::size_t{100});
  rng.shuffle(numbers);
  const std::string prefix = rng.pick(std::vector<std::string>{"net", "n", "x", "sig", "net0"});
  for (NetId n = 0; n < c.nets.size(); ++n) {
    std::string& name = c.nets[n].name;
    if (!check::is_supply(c.nets[n])) {
      name = prefix + std::to_string(numbers[n]);
    } else if (!same_supplies) {
      name = rng.pick(kSupplies.at(name));
    }
  }
  for (std::size_t i = 0; i < c.devices.size(); ++i) {
    c.devices[i].name = c.devices[i].type.substr(0, 1) + std::to_string(numbers[c.nets.size() + i]);
  }
  return shuffled(c, rng);
}

Circuit upside_down(const Circuit& circuit) {
  Circuit out = circuit;
  const std::map<std::string, std::string> supplies{{"vdd", "vss"}, {"vss", "vdd"}, {"vddl", "vssl"}, {"vddh", "vssh"},
                                                    {"vpp", "vbb"}, {"vbb", "vpp"}};
  for (sgm::Net& n : out.nets) {
    if (const auto it = supplies.find(n.name); it != supplies.end() && n.port) n.name = it->second;
  }
  for (Device& d : out.devices) {
    if (d.type == "nmos" || d.type == "pmos") d.type = d.type == "nmos" ? "pmos" : "nmos";
    if (d.type == "npn" || d.type == "pnp") d.type = d.type == "npn" ? "pnp" : "npn";
    if (d.type == "diode") std::swap(d.pins[0], d.pins[1]);
  }
  return out;
}

Circuit with_nets_tied(const Circuit& circuit, std::uint32_t a, std::uint32_t b) {
  Circuit out = circuit;
  out.nets[a].port = out.nets[a].port || out.nets[b].port;
  for (Device& d : out.devices) std::replace(d.pins.begin(), d.pins.end(), b, a);
  return out;
}

// -- another circuit --------------------------------------------------------------------------------------------------

Circuit changed(const Circuit& circuit, Random& rng, int steps) {
  Editor e(circuit, rng);
  Circuit& c = e.c;
  const std::vector<NetId> grounds = e.supplies(true), powers = e.supplies(false);
  constexpr double kSize = 20;

  for (int step = 0; step < steps; ++step) {
    std::vector<std::size_t> mos;
    for (std::size_t i = 0; i < c.devices.size(); ++i) {
      if (Editor::is_mos(c.devices[i])) mos.push_back(i);
    }
    const std::vector<NetId> signals = e.signals();
    const auto inverter = [&](NetId in, NetId out) {
      e.device("nmos", {out, in, grounds[0], e.well("nmos", grounds[0])}, kSize);
      e.device("pmos", {out, in, powers[0], e.well("pmos", powers[0])}, kSize);
    };
    enum Kind { series, pull, buffer, keeper, removal, rewiring, capacitor, resistor, parallel };
    Kind kind = rng.pick(std::vector<Kind>{series, series, pull, pull, buffer, buffer, keeper, removal, rewiring, capacitor,
                                           resistor, parallel});
    if ((kind == buffer || kind == keeper || kind == pull) && (grounds.empty() || powers.empty())) kind = series;
    if (mos.empty() && (kind == series || kind == rewiring || kind == resistor || kind == parallel)) kind = capacitor;
    const std::size_t victim = mos.empty() ? 0 : rng.pick(mos);
    switch (kind) {
      case series: {  // an enable or cascode transistor
        Device d = c.devices[victim];
        c.devices[victim].pins[2] = d.pins[0] = e.net();
        d.pins[1] = e.net(true);
        e.device(d.type, d.pins, kSize);
        break;
      }
      case pull: {  // a reset or power-down transistor
        const bool down = rng.chance(0.5);
        const std::string type = down ? "nmos" : "pmos";
        const NetId rail = down ? grounds[0] : powers[0];
        const NetId net = rng.pick(signals);
        e.device(type, {net, e.net(true), rail, e.well(type, rail)}, kSize);
        break;
      }
      case buffer: inverter(rng.pick(signals), e.net(true)); break;
      case keeper: {
        const NetId net = rng.pick(signals), other = e.net();
        inverter(net, other);
        inverter(other, net);
        break;
      }
      case removal:
        if (c.devices.size() > 4) c.devices.erase(c.devices.begin() + static_cast<std::ptrdiff_t>(rng.below(c.devices.size())));
        break;
      case rewiring: {
        NetId& gate = c.devices[victim].pins[1];
        const NetId old = gate;
        for (int k = 0; k < 20 && gate == old; ++k) gate = rng.pick(signals);
        break;
      }
      case capacitor: {
        const NetId a = rng.pick(signals);
        NetId b = a;
        for (int k = 0; k < 20 && b == a; ++k) b = rng.pick(signals);
        if (a != b) e.device("cap", {a, b}, 1e-12);
        break;
      }
      case resistor: {  // source degeneration
        const NetId middle = e.net(), old = c.devices[victim].pins[2];
        c.devices[victim].pins[2] = middle;
        e.device("res", {middle, old}, 1000);
        break;
      }
      case parallel: {  // a second input pair, a trim leg
        Device d = c.devices[victim];
        d.pins[1] = e.net(true);
        e.device(d.type, d.pins, kSize);
        break;
      }
    }
  }
  return e.c;
}

Circuit embedded(const Circuit& inner, const Circuit& around, Random& random, std::vector<NetId>* number) {
  Circuit out = around;
  out.name = inner.name + " in " + around.name;
  const std::string prefix = "in" + std::to_string(around.devices.size()) + "_";
  std::vector<NetId> free, place(inner.nets.size());
  for (NetId n = 0; n < around.nets.size(); ++n) {
    if (!is_supply(around.nets[n])) free.push_back(n);
  }
  random.shuffle(free);
  for (NetId n = 0; n < inner.nets.size(); ++n) {
    const sgm::Net& net = inner.nets[n];
    const bool supply = is_supply(net);
    const auto same = std::find_if(out.nets.begin(), out.nets.end(), [&](const sgm::Net& x) { return x.name == net.name; });
    if (supply && same != out.nets.end()) {
      place[n] = static_cast<NetId>(same - out.nets.begin());
    } else if (net.port && !supply && !free.empty() && random.chance(0.7)) {
      place[n] = free.back();
      free.pop_back();
    } else {
      place[n] = static_cast<NetId>(out.nets.size());
      out.nets.push_back({supply ? net.name : prefix + net.name, net.role, net.port});
    }
  }
  for (Device d : inner.devices) {
    d.name = prefix + d.name;
    for (NetId& n : d.pins) n = place[n];
    out.devices.push_back(std::move(d));
  }
  if (number != nullptr) *number = place;
  return out;
}

Circuit side_by_side(const std::vector<Circuit>& parts) {
  Circuit out;
  out.name = "side by side";
  for (const Circuit& part : parts) {
    const std::string prefix = "p" + std::to_string(&part - parts.data() + 1) + "_";
    std::vector<NetId> place;
    for (sgm::Net net : part.nets) {
      const auto same = std::find_if(out.nets.begin(), out.nets.end(), [&](const sgm::Net& x) { return x.name == net.name; });
      place.push_back(static_cast<NetId>(same - out.nets.begin()));
      if (is_supply(net) && same != out.nets.end()) continue;
      place.back() = static_cast<NetId>(out.nets.size());
      if (!is_supply(net)) net.name = prefix + net.name;
      out.nets.push_back(std::move(net));
    }
    for (Device d : part.devices) {
      d.name = prefix + d.name;
      for (NetId& n : d.pins) n = place[n];
      out.devices.push_back(std::move(d));
    }
  }
  return out;
}

Circuit hidden(const Circuit& inner, const std::vector<Circuit>& others, std::size_t devices, Random& random) {
  Circuit around = random.pick(others);
  while (around.devices.size() < devices) around = embedded(random.pick(others), around, random);
  Circuit out = embedded(inner, around, random);
  out.name = inner.name + " among others";
  return out;
}

Circuit drawn(const std::string& name, const std::string& pins, const std::vector<std::string>& devices) {
  const auto words = [](const std::string& text) {
    std::vector<std::string> out;
    std::istringstream in(text);
    for (std::string word; in >> word;) out.push_back(word);
    return out;
  };
  CircuitBuilder c(name);
  for (const std::string& pin : words(pins)) c.port(pin);
  for (const std::string& device : devices) {
    std::vector<std::string> nets = words(device);
    const std::string type = nets[0], number = std::to_string(&device - devices.data());
    double size = 0;
    if (std::isdigit(static_cast<unsigned char>(nets.back()[0]))) {
      size = std::stod(nets.back());
      nets.pop_back();
    }
    c.device(type, type + "_" + number, {nets.begin() + 1, nets.end()}, size);
  }
  return c.build();
}

}  // namespace check
