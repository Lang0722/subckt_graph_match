// The matcher as a whole, through its public interface.
#include <algorithm>
#include <map>
#include <set>
#include <stdexcept>

#include "check.h"
#include "circuits.h"
#include "referee.h"
#include "sgm/json.h"
#include "sgm/matcher.h"

using check::Random;
using namespace sgm;

namespace {

std::vector<Circuit> whole_library() {
  std::vector<Circuit> out;
  for (const char* file : {"examples", "variants", "others"}) {
    for (Circuit& c : check::library(file)) out.push_back(std::move(c));
  }
  return out;
}

Matcher matcher_for(const std::vector<Circuit>& examples, const Options& options = {}) {
  Matcher out(options);
  for (const Circuit& c : examples) out.add_example(c);
  return out;
}

bool is_proof(Verdict v) { return v == Verdict::identical || v == Verdict::equivalent; }

/// The same circuit with everything that is connected to net b moved to net a.
Circuit with_nets_tied(const Circuit& circuit, std::uint32_t a, std::uint32_t b) {
  Circuit out = circuit;
  out.nets[a].port = out.nets[a].port || out.nets[b].port;
  for (Device& d : out.devices) std::replace(d.pins.begin(), d.pins.end(), b, a);
  return out;
}

/// Some of the devices of a circuit. Nets that lead to the others become pins.
Circuit piece_of(const Circuit& circuit, const std::vector<char>& taken) {
  Circuit out;
  out.name = "piece";
  std::vector<char> inside(circuit.nets.size(), 0), outside(circuit.nets.size(), 0);
  for (std::size_t i = 0; i < circuit.devices.size(); ++i) {
    for (const std::uint32_t n : circuit.devices[i].pins) (taken[i] ? inside : outside)[n] = 1;
  }
  std::vector<std::uint32_t> number(circuit.nets.size(), 0);
  for (std::uint32_t n = 0; n < circuit.nets.size(); ++n) {
    if (!inside[n]) continue;
    number[n] = static_cast<std::uint32_t>(out.nets.size());
    out.nets.push_back(circuit.nets[n]);
    out.nets.back().port = circuit.nets[n].port || outside[n];
  }
  for (std::size_t i = 0; i < circuit.devices.size(); ++i) {
    if (!taken[i]) continue;
    out.devices.push_back(circuit.devices[i]);
    for (std::uint32_t& n : out.devices.back().pins) n = number[n];
  }
  return out;
}

/// The same circuit from a netlist without a .subckt line: nothing says what its pins are, only the supplies are known.
Circuit without_pins(const Circuit& circuit) {
  Circuit out = circuit;
  for (Net& n : out.nets) {
    n.global = check::is_supply(n);
    n.port = false;
  }
  return out;
}

/// Is there a pin with two devices of the same kind and nothing else? Who does not know that it is a pin takes them for
/// two devices in series.
bool has_pin_in_series(const Circuit& circuit) {
  std::vector<std::vector<std::string>> channels(circuit.nets.size());
  for (const Device& d : circuit.devices) {
    for (std::size_t k = 0; k < d.pins.size(); ++k) {
      if (d.pins.size() == 2 || k == 0 || k == 2) channels[d.pins[k]].push_back(d.type);
      if (d.pins.size() > 2 && k == 1) channels[d.pins[k]].push_back("gate");
    }
  }
  for (std::size_t n = 0; n < circuit.nets.size(); ++n) {
    const std::vector<std::string>& at = channels[n];
    if (circuit.nets[n].port && !check::is_supply(circuit.nets[n]) && at.size() == 2 && at[0] == at[1]) return true;
  }
  return false;
}

/// Are nets and devices listed in the order of the example, its pins first?
bool in_natural_order(const Match& m, const Circuit& example) {
  std::vector<std::size_t> nets, devices;
  for (const auto& pair : m.nets) {
    const auto net = std::find_if(example.nets.begin(), example.nets.end(), [&](const Net& n) { return n.name == pair.first; });
    nets.push_back(static_cast<std::size_t>(net - example.nets.begin()) + (net->port ? 0 : example.nets.size()));
  }
  for (const auto& pair : m.devices) {
    const auto device = std::find_if(example.devices.begin(), example.devices.end(),
                                     [&](const Device& d) { return d.name == pair.first.names[0]; });
    devices.push_back(static_cast<std::size_t>(device - example.devices.begin()));
  }
  return std::is_sorted(nets.begin(), nets.end()) && std::is_sorted(devices.begin(), devices.end());
}

/// NMOS and PMOS, supply and ground exchanged.
Circuit upside_down(const Circuit& circuit) {
  Circuit out = circuit;
  const std::map<std::string, std::string> supplies{{"vdd", "vss"}, {"vss", "vdd"}, {"vddl", "vssl"}, {"vddh", "vssh"},
                                                    {"vpp", "vbb"}, {"vbb", "vpp"}};
  for (Net& n : out.nets) {
    if (const auto it = supplies.find(n.name); it != supplies.end() && n.port) n.name = it->second;
  }
  for (Device& d : out.devices) {
    if (d.type == "nmos" || d.type == "pmos") d.type = d.type == "nmos" ? "pmos" : "nmos";
    if (d.type == "npn" || d.type == "pnp") d.type = d.type == "npn" ? "pnp" : "npn";
    if (d.type == "diode") std::swap(d.pins[0], d.pins[1]);
  }
  return out;
}

/// What a result says, apart from names. It must not depend on the order of nets and devices. (Names may: in a symmetric
/// circuit, there are several right answers.)
std::string gist(const Result& r) {
  std::string out = std::string(to_text(r.status)) + " " + std::to_string(r.devices.total());
  for (const Match& m : r.matches) {
    char text[200];
    std::snprintf(text, sizeof text, " | %s %s%s%s %.9f %.9f %zu/%zu/%zu/%zu/%zu", m.name.c_str(), to_text(m.verdict),
                  m.swapped ? " swapped" : "", m.same_function ? " function" : "", m.score, m.size_agreement, m.nets.size(),
                  m.devices.size(), m.missing.size(), m.extra.size(), m.rewired.size());
    out += text;
    for (const std::string& n : m.notes) out += " " + n.substr(0, n.find(": "));
  }
  for (const std::string& n : r.notes) out += " " + n;
  return out;
}

/// Devices of a few types between random nets, with odd names, roles and sizes.
Circuit nonsense(Random& random) {
  static const std::vector<std::vector<std::string>> kinds{
      {"nmos"}, {"nmos", "pmos"}, {"mos", "wire"}, {"res"}, {"nmos", "pmos", "res", "cap", "wire"},
      {"nmos", "ind", "diode", "npn", "odd", "wire"}};
  static const std::vector<std::string> names{"vdd", "vss", "0", "gnd!", "a", "clk", "vbb", ""};
  static const std::vector<double> sizes{0, 1, 2.5, -3, 1e300};
  const std::vector<std::string>& types = random.pick(kinds);
  const double outside = random.share() / 2, declared = random.share() / 3;
  Circuit c;
  c.name = "nonsense";
  const std::size_t nets = random.between(2, 14), gates = random.between(1, nets), devices = random.between(1, 40);
  for (std::size_t n = 0; n < nets; ++n) {
    const Role role = random.chance(declared) ? static_cast<Role>(random.below(4)) : Role::automatic;
    c.nets.push_back({random.pick(names) + (random.chance(0.7) ? std::to_string(n) : ""), role, random.chance(outside)});
    c.nets.back().global = random.chance(0.05);
  }
  for (std::size_t k = 0; k < devices; ++k) {
    Device d{"d" + std::to_string(k), random.pick(types), {}, random.pick(sizes)};
    const bool mos = d.type.size() >= 3 && d.type.substr(d.type.size() - 3) == "mos";
    const std::size_t pins = mos ? 4 : d.type == "npn" ? 3 : d.type == "odd" ? 5 : 2;
    for (std::size_t p = 0; p < pins; ++p) {
      d.pins.push_back(static_cast<std::uint32_t>(random.below(mos && p == 1 ? gates : nets)));
    }
    c.devices.push_back(std::move(d));
  }
  return c;
}

Circuit inverter_chain(int length, double size = 10) {
  CircuitBuilder c("chain" + std::to_string(length));
  c.port("in").port("out").port("vdd").port("vss");
  for (int k = 0; k < length; ++k) {
    const std::string a = k == 0 ? "in" : "n" + std::to_string(k), z = k + 1 == length ? "out" : "n" + std::to_string(k + 1);
    c.device("nmos", "mn" + std::to_string(k), {z, a, "vss", "vss"}, size);
    c.device("pmos", "mp" + std::to_string(k), {z, a, "vdd", "vdd"}, 2 * size);
  }
  return c.build();
}

}  // namespace

TEST("match: a disguised copy is the same circuit, and every net and device has its right partner") {
  Random random(31);
  int equivalent = 0, wrong_maps = 0, noticed = 0;
  for (const Circuit& c : whole_library()) {
    const Matcher matcher = matcher_for({c});
    for (int k = 0; k < 20; ++k) {
      const Circuit copy = k < 5 ? check::shuffled(c, random) : check::disguised(c, random);
      Result r = matcher.match(copy);
      const std::string about = c.name + ", copy " + std::to_string(k);
      CHECK(r.status == Status::same, about + " " + gist(r));
      if (r.matches.empty()) continue;
      Match& m = r.matches[0];
      CHECK(is_proof(m.verdict) && !m.swapped && m.score == 100, about);
      const bool has_sizes = std::any_of(c.devices.begin(), c.devices.end(), [](const Device& d) { return d.size > 0; });
      CHECK(k >= 5 || m.verdict == Verdict::identical, about);
      CHECK(k >= 5 || m.size_agreement == (has_sizes ? 1 : -1), about + " " + std::to_string(m.size_agreement));
      equivalent += m.verdict == Verdict::equivalent;
      const std::string wrong = check::objection(c, copy, m, random);
      CHECK(wrong.empty(), about + ": " + wrong);
      CHECK(in_natural_order(m, c), about);
      if (m.nets.size() > 5) {  // would the referee notice a wrong map?
        const std::size_t a = random.below(m.nets.size());
        std::swap(m.nets[a].second, m.nets[(a + 1 + random.below(m.nets.size() - 1)) % m.nets.size()].second);
        ++wrong_maps;
        noticed += !check::objection(c, copy, m, random).empty();
      }
    }
  }
  CHECK(equivalent > 100, std::to_string(equivalent));
  CHECK(noticed > 0.97 * wrong_maps, std::to_string(noticed) + " of " + std::to_string(wrong_maps));
}

TEST("match: a circuit is recognised even if nothing says what its pins are") {
  Random random(4);
  int unclear = 0;
  for (const Circuit& c : whole_library()) {
    const Circuit flat = check::shuffled(without_pins(c), random);
    const Result r = matcher_for({c}).match(flat), back = matcher_for({flat}).match(c);
    CHECK(r.status == back.status, c.name + ": " + gist(r) + ", " + gist(back));
    if (r.status == Status::same) {
      CHECK(is_proof(r.matches.front().verdict) && is_proof(back.matches.front().verdict), gist(r));
    } else {
      CHECK(has_pin_in_series(c), c.name + ": " + gist(r));
      ++unclear;
    }
  }
  CHECK(unclear <= 6, std::to_string(unclear) + " circuits are not recognised");
}

TEST("match: a circuit is found inside a bigger one") {
  Random random(32);
  const std::vector<Circuit> examples = check::library("examples"), others = check::library("variants");
  Options options;
  options.min_score = options.evidence = 0;  // a small part of something big scores little, and one gate proves little
  int found = 0, tried = 0;
  for (const Circuit& e : examples) {
    const Matcher matcher = matcher_for({e}, options);
    for (int k = 0; k < 12; ++k) {
      const Circuit big = check::shuffled(check::embedded(e, random.pick(others), random), random);
      const Result r = matcher.match(big);
      ++tried;
      if (r.matches.empty() || r.matches[0].verdict != Verdict::contains) continue;
      ++found;
      CHECK(r.matches[0].coverage == 1 && r.matches[0].purity < 1 && r.matches[0].missing.empty(), big.name);
      const std::string wrong = check::objection(e, big, r.matches[0], random);
      CHECK(wrong.empty(), big.name + ": " + wrong);

      const Result other_way = matcher_for({big}, options).match(e);  // and the other way round
      CHECK(!other_way.matches.empty() && other_way.matches[0].verdict == Verdict::part_of, big.name);
      if (other_way.matches.empty()) continue;
      const std::string wrong_too = check::objection(big, e, other_way.matches[0], random);
      CHECK(wrong_too.empty(), big.name + ", part of: " + wrong_too);
    }
  }
  CHECK(found > 0.95 * tried, std::to_string(found) + " of " + std::to_string(tried));
}

TEST("match: every piece of a circuit is found in it, even a single device") {
  Random random(40);
  Options options;
  options.min_score = options.evidence = 0;
  int listed = 0, noted = 0;
  for (Circuit c : whole_library()) {
    for (Net& n : c.nets) {  // otherwise a net with a well may look like a supply in a piece without the real one
      if (!check::is_supply(n)) n.role = Role::signal;
    }
    for (int k = 0; k < 12; ++k) {
      const std::size_t all = c.devices.size(), size = random.between(1, k % 2 == 0 ? all : std::min<std::size_t>(all, 3));
      std::vector<char> taken(all, 0);
      std::vector<std::size_t> order(all);
      for (std::size_t i = 0; i < all; ++i) order[i] = i;
      random.shuffle(order);
      std::set<std::uint32_t> nets;  // of the piece
      for (std::size_t n = 0; n < size; ++n) {  // mostly one that is connected
        const bool anywhere = n == 0 || random.chance(0.1);
        const auto next = std::find_if(order.begin(), order.end(), [&](std::size_t i) {
          const std::vector<std::uint32_t>& pins = c.devices[i].pins;
          return anywhere || std::any_of(pins.begin(), pins.end(), [&](std::uint32_t p) { return nets.count(p) != 0; });
        });
        if (next == order.end()) break;
        taken[*next] = 1;
        for (const std::uint32_t p : c.devices[*next].pins) {
          if (!check::is_supply(c.nets[p])) nets.insert(p);
        }
        order.erase(next);
      }
      const Circuit piece = piece_of(c, taken), whole = check::shuffled(c, random);
      const std::string about = c.name + ", piece " + std::to_string(k) + ": " + check::described(piece);
      const Result r = matcher_for({piece}, options).match(whole);
      CHECK(r.matches.size() == 1 && r.matches[0].verdict <= Verdict::contains && !r.matches[0].swapped, about + " " + gist(r));
      if (r.matches.empty()) continue;
      const std::string wrong = check::objection(piece, whole, r.matches[0], random);
      CHECK(r.matches[0].coverage == 1 && wrong.empty(), about + ": " + wrong);

      const Result other_way = matcher_for({whole}, options).match(piece);
      CHECK(other_way.matches.size() == 1, about + " " + gist(other_way));
      if (other_way.matches.empty()) continue;
      const Verdict verdict = other_way.matches[0].verdict;
      CHECK(verdict == (r.matches[0].verdict == Verdict::contains ? Verdict::part_of : r.matches[0].verdict), about);

      // Without these options, small finds are not listed, but a note tells of them.
      const Result usual = matcher_for({piece}).match(whole);
      if (!usual.matches.empty() && is_proven(usual.matches[0].verdict)) {
        ++listed;
        continue;
      }
      CHECK(!usual.notes.empty() && usual.notes.back() == "inside it, but too small or too common to be a match: piece",
            about + " " + gist(usual));
      ++noted;
    }
  }
  CHECK(listed > 500 && noted > 300, std::to_string(listed) + " " + std::to_string(noted));
}

TEST("match: a circuit is found inside a bigger one, with pins tied together and inner nets used by others") {
  Random random(38);
  Options options;
  options.min_score = options.evidence = 0;
  const std::vector<Circuit> examples = check::library("examples"), others = check::library("variants");
  const auto kinds = [&](const Circuit& c) {
    const DeviceCount n = matcher_for({}).match(c).devices;
    return std::tuple(n.transistors, n.passives, n.others);
  };
  int tried = 0, with_tie = 0, with_tap = 0;
  for (const Circuit& e : examples) {
    const Matcher matcher = matcher_for({e}, options);
    std::vector<std::uint32_t> pins, inner, number;
    for (std::uint32_t n = 0; n < e.nets.size(); ++n) (e.nets[n].port ? pins : inner).push_back(n);
    const auto is_rail = [&](std::uint32_t n) {  // a net with wells is a supply, too
      return check::is_supply(e.nets[n]) || std::any_of(e.devices.begin(), e.devices.end(),
                                                 [&](const Device& d) { return d.pins.size() == 4 && d.pins[3] == n; });
    };
    for (int k = 0; k < 40; ++k) {
      Circuit big = check::embedded(e, random.pick(others), random, &number), tied = e;
      const bool tie = random.chance(0.6), tap = !inner.empty() && (!tie || random.chance(0.5));
      if (tie) {
        std::uint32_t a = random.pick(pins), b = random.pick(pins);
        if (a == b || (is_rail(a) && is_rail(b))) continue;
        if (check::is_supply(e.nets[b])) std::swap(a, b);
        tied = with_nets_tied(tied, a, b);
        big = with_nets_tied(big, number[a], number[b]);
        // Sometimes that changes the circuit: a transistor is always off or a capacitor now, or two have become one.
        if (kinds(tied) != kinds(e)) continue;
      }
      if (tap) {
        const auto net = [&] { return static_cast<std::uint32_t>(random.below(big.nets.size())); };
        big.devices.push_back({"tap", random.chance(0.5) ? "nmos" : "pmos", {number[random.pick(inner)], net(), net()}, 7});
      }
      big = check::shuffled(big, random);
      const Result r = matcher.match(big);
      const std::string about = big.name + (tie ? ", tied" : "") + (tap ? ", tapped" : "");
      ++tried;
      CHECK(!r.matches.empty() && r.matches[0].verdict == Verdict::contains && r.matches[0].coverage == 1, about + " " + gist(r));
      if (r.matches.empty()) continue;
      const std::string wrong = check::objection(e, big, r.matches[0], random);
      CHECK(wrong.empty(), about + ": " + wrong);
      const auto says = [&](const char* what) {
        const std::vector<std::string>& notes = r.matches[0].notes;
        return std::any_of(notes.begin(), notes.end(), [&](const std::string& n) { return n.find(what) != std::string::npos; });
      };
      with_tie += says("are tied together");
      with_tap += says("other devices are connected to inner nets");

      const Result other_way = matcher_for({big}, options).match(e);
      CHECK(!other_way.matches.empty() && other_way.matches[0].verdict == Verdict::part_of, about);
      if (other_way.matches.empty()) continue;
      const std::string wrong_too = check::objection(big, e, other_way.matches[0], random);
      CHECK(wrong_too.empty(), about + ", part of: " + wrong_too);
    }
  }
  CHECK(tried > 400 && with_tie > 100 && with_tap > 100,
        std::to_string(tried) + " " + std::to_string(with_tie) + " " + std::to_string(with_tap));
}

TEST("match: another order in a series stack is no difference, but there is a note") {
  // A ring of three gates, each with a stack of its own between its output and ground, or another net. A box at each of
  // the other inputs tells which one it is.
  const auto ring = [](const std::vector<std::vector<int>>& orders, const std::string& foot) {
    CircuitBuilder c("ring");
    c.port("vdd", Role::power).port("vss", Role::ground);
    if (foot != "vss") c.device("res", "tail", {foot, "vss"}, 10);
    for (std::size_t g = 0; g < orders.size(); ++g) {
      const std::string own = std::to_string(g), out = "out" + own;
      std::string above = out;
      for (std::size_t k = 0; k < orders[g].size(); ++k) {
        const std::string which = std::to_string(orders[g][k]);
        const std::string gate = orders[g][k] == 0 ? "out" + std::to_string((g + 1) % orders.size()) : "in" + own + "_" + which;
        const std::string below = k + 1 == orders[g].size() ? foot : "x" + own + "_" + std::to_string(k);
        if (orders[g][k] != 0) c.device("box" + own + "_" + which, "b" + own + "_" + which, {gate});
        c.device("nmos", "n" + own + "_" + which, {above, gate, below});
        above = below;
      }
      c.device("pmos", "p" + own, {out, "out" + std::to_string((g + 1) % orders.size()), "vdd"});
    }
    return c;
  };
  Random random(37);
  Options options;
  options.compare_function = false;
  int noted[6] = {};
  for (int test = 0; test < 600; ++test) {
    std::vector<std::vector<int>> orders;
    for (const int size : {2, 3, 4}) {
      orders.emplace_back();
      for (int k = 0; k < size; ++k) orders.back().push_back(k);
    }
    std::vector<std::vector<int>> others = orders;
    if (random.chance(0.6)) random.shuffle(others[random.below(3)]);
    const std::string foot = random.chance(0.5) ? "vss" : "foot";
    const Circuit example = ring(orders, foot).build();
    // 0: the same, 1: some more devices, 2: some more and one less, 3: one less and a stack tapped, 4: with a gap in a
    // stack, 5: with a gap in a stack and another one tapped
    const std::size_t kind = random.below(6), more = kind == 1 || kind == 2 ? random.between(1, 3) : kind % 2;
    if (kind >= 4) {
      others[2].erase(std::find(others[2].begin(), others[2].end(), 1));
      orders[2].erase(orders[2].begin() + 1);
    }
    CircuitBuilder other = ring(others, foot);
    const std::string loaded = random.chance(0.5) ? foot : "out" + std::to_string(random.below(3));
    for (std::size_t k = 0; k < more && kind < 3; ++k) {  // this can change which end of a stack comes first
      other.device("load" + std::to_string(k), "more" + std::to_string(k), {loaded, "vdd"});
    }
    Circuit candidate = other.build();
    const auto called = [](const std::string& name) { return [name](const auto& x) { return x.name == name; }; };
    const auto device = [&](const std::string& name) {
      return std::find_if(candidate.devices.begin(), candidate.devices.end(), called(name));
    };
    if (kind == 2 || kind == 3) candidate.devices.erase(device("p0"));
    if (kind == 3 || kind == 5) {
      const auto tap = std::find_if(candidate.nets.begin(), candidate.nets.end(), called(kind == 3 ? "x2_1" : "x1_1"));
      const auto at = static_cast<std::uint32_t>(tap - candidate.nets.begin());
      candidate.nets.push_back({"far", Role::signal, true});
      const bool gate = random.chance(0.5);
      const auto far = static_cast<std::uint32_t>(candidate.nets.size() - 1);
      const char* const type = kind == 3 ? "nmos" : "pmos";  // not the one that is missing, or the two are a pair
      candidate.devices.push_back({"tap", type, {far, gate ? at : far, gate ? far : at}});
    }
    const Result r = matcher_for({example}, options).match(check::shuffled(candidate, random));
    const std::string about = "test " + std::to_string(test) + ": " + gist(r);
    CHECK(!r.matches.empty(), about);
    if (r.matches.empty()) continue;
    const Match& m = r.matches[0];
    const bool right_verdict = kind == 0 ? is_proof(m.verdict) : m.verdict == (kind == 1 ? Verdict::contains : Verdict::similar);
    CHECK(right_verdict, about);
    CHECK_EQUAL(std::count(m.notes.begin(), m.notes.end(), "the order inside at least one series stack differs"),
                orders != others ? 1 : 0, about);
    noted[kind] += orders != others;
    const std::size_t missing = kind >= 4 ? 2 : kind > 1;  // a transistor and the box at its gate
    CHECK(m.extra.size() == more && m.missing.size() == missing, about);
    CHECK_EQUAL(m.rewired.size(), kind == 5 ? 1u : 0u, about);  // the nets on both sides of the gap have become one
    for (const auto& [mine, theirs] : m.devices) CHECK_EQUAL(theirs.names[0], mine.names[0], about);
  }
  CHECK(*std::min_element(noted, noted + 6) > 30);
}

TEST("match: with NMOS and PMOS exchanged") {
  Random random(33);
  Options no_swap;
  no_swap.try_swapped = false;
  int swapped = 0;
  for (const Circuit& c : whole_library()) {
    const Circuit other = check::shuffled(upside_down(c), random);
    const Result r = matcher_for({c}).match(other);
    CHECK(!r.matches.empty(), c.name);
    if (r.matches.empty() || r.status == Status::same) continue;  // some look the same upside down
    const Match& m = r.matches[0];
    if (!m.swapped && (m.same_function || m.score > 90)) continue;  // some nearly do
    ++swapped;
    CHECK(m.swapped && is_proof(m.verdict) && std::abs(m.score - 90) < 1e-9, c.name + " " + gist(r));
    CHECK(m.size_agreement == 1 || m.size_agreement == -1, c.name + " " + gist(r));
    const std::string wrong = check::objection(c, other, m, random);
    CHECK(wrong.empty(), c.name + ": " + wrong);
    for (const Match& x : matcher_for({c}, no_swap).match(other).matches) CHECK(!x.swapped, c.name);
  }
  CHECK(swapped > 80, std::to_string(swapped));
}

TEST("match: results do not depend on the order of nets, devices, examples or calls") {
  Random random(34);
  const std::vector<Circuit> examples = check::library("examples");
  std::vector<Circuit> candidates = whole_library();
  for (const Circuit& e : examples) {
    for (int steps = 1; steps <= 3; ++steps) candidates.push_back(check::changed(e, random, steps));
  }
  const Matcher matcher = matcher_for(examples);
  for (const Circuit& c : candidates) {
    const Circuit again = check::shuffled(c, random);
    const std::string first = gist(matcher.match(c));
    CHECK_EQUAL(gist(matcher.match(again)), first, c.name);                // from memory
    CHECK_EQUAL(gist(matcher_for(examples).match(again)), first, c.name);  // calculated again
  }
}

TEST("match: circuits that make no sense still equal their copies") {
  Random random(35);
  int compared = 0;
  for (int round = 0; round < 1500; ++round) {
    const Circuit c = nonsense(random);
    Circuit copy = check::shuffled(c, random);
    for (Device& d : copy.devices) {  // the ends of these mean the same
      const bool two = d.type == "res" || d.type == "cap" || d.type == "ind" || d.type == "wire";
      if ((two || d.pins.size() == 4) && random.chance(0.5)) std::swap(d.pins[0], d.pins[two ? 1 : 2]);
    }
    Options options;
    options.ignore_rc = random.chance(0.2);
    options.keep_dummies = random.chance(0.3);
    const Result r = matcher_for({c}, options).match(copy);
    if (r.devices.total() == 0) continue;  // nothing is left of it
    ++compared;
    CHECK(r.status == Status::same, to_json(c) + "\n" + to_json(copy));
  }
  CHECK(compared > 1000, std::to_string(compared));
}

TEST("match: one by one, all at once, as a stream, on any number of threads") {
  Random random(35);
  const std::vector<Circuit> examples = check::library("examples");
  std::vector<Circuit> candidates;
  for (int k = 0; k < 300; ++k) {
    candidates.push_back(check::changed(random.pick(examples), random, static_cast<int>(random.below(4))));
    candidates.back().name = "candidate " + std::to_string(k);
  }
  std::vector<std::string> want;
  const Matcher matcher = matcher_for(examples);
  for (const Circuit& c : candidates) want.push_back(to_json(matcher.match(c)));
  for (const int threads : {1, 2, 7}) {
    Options options;
    options.threads = threads;
    const Matcher m = matcher_for(examples, options);
    std::vector<std::string> got;
    for (const Result& r : m.match_all(candidates)) got.push_back(to_json(r));
    CHECK(got == want, std::to_string(threads) + " threads, all at once");
    got.clear();
    std::size_t next = 0;
    m.match_stream(
        [&]() -> Matcher::Loader {
          if (next == candidates.size()) return nullptr;
          return [&c = candidates[next++]] { return c; };
        },
        [&](Result&& r) { got.push_back(to_json(r)); });
    CHECK(got == want, std::to_string(threads) + " threads, as a stream");
  }
  CHECK(matcher.match_all({}).empty());
}

TEST("match: errors while loading or saving stop the stream and reach the caller") {
  for (int k = 0; k < 90; ++k) {  // often, because which mistakes show depends on how the threads happen to run
    Options options;
    options.threads = k % 5 == 0 ? 1 : 4;
    const Matcher matcher = matcher_for({inverter_chain(3)}, options);
    const int where = k % 3;  // in the loader, in next(), in done()
    std::size_t asked = 0, received = 0;
    std::string caught;
    try {
      matcher.match_stream(
          [&]() -> Matcher::Loader {
            if (++asked == 100 && where == 1) throw std::runtime_error("no more");
            return [number = asked, where] {
              if (number == 100 && where == 0) throw std::runtime_error("no more");
              return inverter_chain(static_cast<int>(number % 5) + 1);
            };
          },
          [&](Result&&) {
            if (++received == 100 && where == 2) throw std::runtime_error("no more");
          });
    } catch (const std::runtime_error& e) {
      caught = e.what();
    }
    CHECK_EQUAL(caught, "no more");
    CHECK_EQUAL(received, where == 2 ? 100u : 99u);  // everything before the error, and nothing after it
    CHECK(asked >= 100 && asked < 400, std::to_string(asked));
  }
  CircuitBuilder c("bad");
  Circuit bad = c.device("nmos", "m1", {"a", "b", "c"}).build();
  bad.devices[0].pins[1] = 77;
  Matcher matcher;
  std::string caught;
  try {
    matcher.add_example(bad);
  } catch (const std::invalid_argument& e) {
    caught = e.what();
  }
  CHECK_EQUAL(caught, "bad: device m1 refers to net number 77, but there are only 3");
  CHECK_EQUAL(matcher.examples(), 0u);
}

TEST("match: circuits without any connection in them") {
  const auto transistors = [](int number) {
    CircuitBuilder b("loose" + std::to_string(number));
    for (int k = 0; k < number; ++k) {
      const std::string n = std::to_string(k);
      b.port("d" + n).port("g" + n).port("s" + n).port("b" + n);
      b.device("nmos", "m" + n, {"d" + n, "g" + n, "s" + n, "b" + n});
    }
    return b.build();
  };
  const Matcher matcher = matcher_for({transistors(2)});
  CHECK(matcher.match(transistors(2)).status == Status::same);
  Result r = matcher.match(transistors(3));
  CHECK(r.status == Status::no_match && r.notes.back() == "inside it, but too small or too common to be a match: loose2", gist(r));
  r = matcher.match(transistors(1));
  CHECK(r.status == Status::no_match && r.notes.empty(), gist(r));
}

TEST("match: circuits with nothing in them") {
  const std::vector<Circuit> examples{inverter_chain(2), CircuitBuilder("nothing").port("a").build(), Circuit{}};
  const Matcher matcher = matcher_for(examples);
  CHECK(matcher.match(inverter_chain(2)).matches[0].name == "chain2");
  CHECK(matcher.match(CircuitBuilder("one").device("res", "r", {"a", "b"}).build()).status == Status::no_match);
  CHECK(Matcher().match(inverter_chain(2)).status == Status::no_match);
  CHECK(matcher.match(CircuitBuilder("no pins").device("logo", "x", {}).build()).status == Status::no_match);
  CHECK_EQUAL(gist(matcher.match(CircuitBuilder("empty").port("b").build())),
              "NO MATCH 0 there is nothing in it to compare");
}

TEST("options: supplies") {
  const auto gates = [](const char* power, Role role) {  // without wells, so that only the names can tell
    CircuitBuilder c("gates");
    c.port("a").port("b").port("z").port(power, role).port("vss");
    c.device("nmos", "m1", {"x", "a", "vss"}, 1).device("pmos", "m2", {"x", "a", power}, 1);
    c.device("nmos", "m3", {"z", "x", "y"}, 1).device("nmos", "m4", {"y", "b", "vss"}, 1);
    c.device("pmos", "m5", {"z", "x", power}, 1).device("pmos", "m6", {"z", "b", power}, 1);
    return c.build();
  };
  const Circuit example = gates("vdd", Role::automatic);
  const auto verdict = [&](const Circuit& candidate, const Options& options) {
    const Result r = matcher_for({example}, options).match(candidate);
    return r.matches.empty() ? Verdict::different : r.matches[0].verdict;
  };
  Options options;
  CHECK(verdict(gates("supply7", Role::automatic), options) == Verdict::equivalent);
  CHECK(verdict(gates("supply7", Role::power), options) == Verdict::identical);
  options.power_names = {"supply*"};
  CHECK(verdict(gates("supply7", Role::automatic), options) == Verdict::identical);
}

TEST("options: dummies, parasitic R and C") {
  const Circuit example = inverter_chain(4);
  Circuit extracted = example;
  const auto net = [&](const char* name) {
    extracted.nets.push_back({name, Role::automatic, false});
    return static_cast<std::uint32_t>(extracted.nets.size() - 1);
  };
  const auto number = [&](const char* name) {
    for (std::uint32_t n = 0; n < extracted.nets.size(); ++n) {
      if (extracted.nets[n].name == name) return n;
    }
    throw std::runtime_error("no such net");
  };
  const std::uint32_t half = net("n1_far"), n1 = number("n1"), vss = number("vss");
  for (Device& d : extracted.devices) {
    if (d.pins[1] == n1) d.pins[1] = half;
  }
  extracted.devices.push_back({"r1", "res", {n1, half}, 12});
  extracted.devices.push_back({"c1", "cap", {half, vss}, 1e-15});
  Options options;
  CHECK(matcher_for({example}, options).match(extracted).status != Status::same);
  options.ignore_rc = true;
  CHECK(matcher_for({example}, options).match(extracted).status == Status::same);

  Circuit with_dummy = example;
  with_dummy.devices.push_back({"dummy", "nmos", {n1, vss, vss, vss}, 10});
  options = Options();
  CHECK(matcher_for({example}, options).match(with_dummy).status == Status::same);
  options.keep_dummies = true;
  const Result r = matcher_for({example}, options).match(with_dummy);
  CHECK(r.status != Status::same);
  CHECK(r.matches.size() == 1 && r.matches[0].extra.size() == 1 && r.matches[0].extra[0].names[0] == "dummy", gist(r));
}

TEST("options: how much is reported, and from which score on") {
  Random random(36);
  const std::vector<Circuit> examples = check::library("examples");
  for (const std::size_t top : {1u, 2u, 5u}) {
    for (const double least : {40.0, 65.0, 80.0}) {
      Options options;
      options.top = top;
      options.min_score = least;
      const Matcher matcher = matcher_for(examples, options);
      std::size_t most = 0;
      for (const Circuit& c : check::library("variants")) {
        const Result r = matcher.match(c);
        const auto counts = [](const Match& m) { return !is_proven(m.verdict) && !m.same_function; };
        most = std::max(most, static_cast<std::size_t>(std::count_if(r.matches.begin(), r.matches.end(), counts)));
        CHECK_EQUAL(r.matches.empty(), r.status == Status::no_match, c.name);
        for (std::size_t k = 0; k < r.matches.size(); ++k) {
          const Match& m = r.matches[k];
          const bool inside = m.verdict == Verdict::contains || m.verdict == Verdict::contains_variant;
          CHECK(m.score >= least || m.same_function || inside, c.name);
          CHECK(k == 0 || r.matches[k - 1].same_function || r.matches[k - 1].score > m.score - 0.1, c.name);
        }
      }
      CHECK(most <= top && (least > 40 || most == top), std::to_string(most));
    }
  }
}

TEST("options: what is proven is listed in any case") {
  Random random(39);
  const std::vector<Circuit> examples = check::library("examples");
  Options options;
  options.top = 1;
  int listed = 0, noted = 0;
  for (int round = 0; round < 20; ++round) {
    std::vector<Circuit> inside = examples;
    random.shuffle(inside);
    inside.resize(random.between(2, 8));
    Circuit block = inside[0];
    for (std::size_t k = 1; k < inside.size(); ++k) block = check::embedded(inside[k], block, random);
    Matcher matcher = matcher_for(examples, options);
    const bool known = round % 2 == 0;  // even if the block is an example itself
    if (known) matcher.add_example(check::shuffled(block, random));
    const Result r = matcher.match(check::shuffled(block, random));
    const auto likenesses = std::count_if(r.matches.begin(), r.matches.end(), [](const Match& m) { return !is_proven(m.verdict); });
    CHECK(!known || (r.status == Status::same && r.matches[0].verdict == Verdict::identical), gist(r));
    CHECK(likenesses <= (known ? 0 : 1), gist(r));
    for (const Circuit& e : inside) {
      const auto it = std::find_if(r.matches.begin(), r.matches.end(), [&](const Match& m) { return m.name == e.name; });
      if (it != r.matches.end()) {
        CHECK(is_proven(it->verdict), e.name + " " + gist(r));
        ++listed;
      } else {  // it has little more than ordinary gates
        const std::string note = r.notes.empty() ? "" : r.notes.back();
        CHECK(note.find("inside it, but too small") == 0 && note.find(e.name) != std::string::npos, e.name + " " + gist(r));
        ++noted;
      }
    }
  }
  CHECK(noted > 0 && listed > 10 * noted, std::to_string(listed) + " " + std::to_string(noted));
}

TEST("options: circuits that are too large to be scored") {
  Options options;
  options.max_devices = 20;
  const Matcher matcher = matcher_for({inverter_chain(8), inverter_chain(30)}, options);
  CHECK(matcher.match(inverter_chain(8)).status == Status::same);
  CHECK(matcher.match(inverter_chain(30)).status == Status::same);
  Circuit nearly = inverter_chain(30);
  std::swap(nearly.devices[20].pins[0], nearly.devices[20].pins[1]);
  const Result r = matcher.match(nearly);
  CHECK(r.status == Status::review);
  CHECK(!r.notes.empty() && r.notes.back() == "too large to be scored: chain30", gist(r));
  options.max_devices = 100;
  CHECK(matcher_for({inverter_chain(8), inverter_chain(30)}, options).match(nearly).status == Status::likely);

  // It takes no search to see that a memory array has nothing in common with these.
  CircuitBuilder array("array");
  for (int row = 0; row < 40; ++row) {
    for (int column = 0; column < 40; ++column) {
      const std::string cell = std::to_string(row) + "_" + std::to_string(column);
      array.device("nmos", "m" + cell, {"bl" + std::to_string(column), "wl" + std::to_string(row), "sn" + cell, "vss"});
      array.device("cap", "c" + cell, {"sn" + cell, "plate"});
    }
  }
  const Result none = matcher.match(array.build());
  CHECK(none.status == Status::no_match && none.notes.empty(), gist(none));
}

TEST("options: function") {
  std::map<std::string, Circuit> library;
  for (const Circuit& c : whole_library()) library.emplace(c.name, c);
  Options options;
  const Circuit &example = library.at("dff_tg"), &other = library.at("dff_tspc");
  Result r = matcher_for({library.at("xor2"), example}, options).match(other);
  CHECK(r.status == Status::same_function);
  CHECK(r.matches.size() == 1 && r.matches[0].name == "dff_tg" && r.matches[0].same_function, gist(r));
  std::map<std::string, std::string> pins(r.matches[0].pins.begin(), r.matches[0].pins.end());
  CHECK(pins == (std::map<std::string, std::string>{{"clk", "clk"}, {"d", "d"}, {"q", "q"}}));
  r = matcher_for({example}, options).match(library.at("dff_tspc__no_output_inverter"));
  CHECK(r.status == Status::same_function && r.matches[0].notes[0].find("is inverted") != std::string::npos, gist(r));
  options.compare_function = false;
  CHECK(matcher_for({example}, options).match(other).status == Status::no_match);
}

TEST("sizes: do not count for the verdict, but decide between equal circuits") {
  const Matcher matcher = matcher_for({inverter_chain(3, 40), inverter_chain(3, 12), inverter_chain(3, 1)});
  const Result r = matcher.match(inverter_chain(3, 10));
  CHECK(r.status == Status::same && r.matches.size() == 3);
  CHECK_EQUAL(r.matches[0].example, 1u);
  CHECK_EQUAL(r.matches[1].example, 0u);
  CHECK_EQUAL(r.matches[2].example, 2u);
  CHECK(std::abs(r.matches[0].size_agreement - 10.0 / 12) < 1e-9);
  CHECK(std::abs(r.matches[1].size_agreement - 0.25) < 1e-9);
  CHECK_EQUAL(matcher.match(inverter_chain(3, 0)).matches[0].size_agreement, -1);
}

TEST("types: gates with interchangeable inputs, closed boxes, transistors told apart by their wells") {
  // A netlist of gates: which input of a NAND is used must only matter if its type says so.
  const auto latch = [](bool other_way, const char* gate) {
    CircuitBuilder c("latch");
    c.port("s").port("r").port("q").port("qb");
    if (other_way) {
      c.device(gate, "x1", {"qb", "s", "q"}).device(gate, "x2", {"r", "q", "qb"});
    } else {
      c.device(gate, "x1", {"s", "qb", "q"}).device(gate, "x2", {"r", "q", "qb"});
    }
    c.device("inv_x4", "x3", {"q", "s"});
    return c.build();
  };
  Options options;
  CHECK(matcher_for({latch(false, "nand2")}, options).match(latch(true, "nand2")).status != Status::same);
  options.types.add({"NAND2", Behaviour::block, "aab", 0, ""});
  options.types.alias("nand2_hvt", "nand2");
  CHECK(matcher_for({latch(false, "nand2")}, options).match(latch(true, "nand2")).status == Status::same);
  CHECK(matcher_for({latch(false, "nand2")}, options).match(latch(true, "Nand2_HVT")).status == Status::same);
  CHECK(matcher_for({latch(false, "nand2")}, options).match(latch(false, "nor2")).status != Status::same);
  bool refused = false;
  try {
    options.types.alias("x", "no such type");
  } catch (const std::invalid_argument&) {
    refused = true;
  }
  CHECK(refused);

  const auto gates = [](const char* n, const char* p) {
    CircuitBuilder c("nor");
    c.port("a").port("b").port("z").port("vdd").port("vss");
    c.device(n, "m1", {"z", "a", "vss", "vss"}).device(n, "m2", {"z", "b", "vss", "vss"});
    c.device(p, "m3", {"z", "a", "y", "vdd"}).device(p, "m4", {"y", "b", "vdd", "vdd"});
    return c.build();
  };
  const Matcher matcher = matcher_for({gates("nmos", "pmos")});
  CHECK(matcher.match(gates("mos", "mos")).status == Status::same);
  CHECK(matcher.match(gates("NCH", "pfet")).status == Status::same);
  CHECK(matcher.match(gates("pmos", "nmos")).status != Status::same);
}

TEST("speed: large circuits, equal and one inside the other") {
  Random random(37);
  const Circuit big = check::shuffled(inverter_chain(10000), random);
  Result r = matcher_for({inverter_chain(5), inverter_chain(10000)}).match(big);
  CHECK(r.status == Status::same && r.matches[0].name == "chain10000", gist(r));
  Options options;
  options.min_score = 0;
  r = matcher_for({inverter_chain(5)}, options).match(big);
  CHECK(r.matches.size() == 1 && r.matches[0].verdict == Verdict::contains && r.matches[0].coverage == 1, gist(r));
}
