// The matcher as a whole, through its public interface.
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <iterator>
#include <map>
#include <stdexcept>

#include "check.h"
#include "circuits.h"
#include "matching.h"
#include "referee.h"
#include "sgm/json.h"
#include "sgm/matcher.h"

using check::drawn;
using check::from_library;
using check::gist;
using check::matcher_for;
using check::Random;
using check::upside_down;
using check::whole_library;
using namespace sgm;

namespace {

bool is_proof(Verdict v) { return v == Verdict::identical || v == Verdict::equivalent; }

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
    CHECK_EQUAL(std::count(m.notes.begin(), m.notes.end(), "at least one series stack has another order, or is split in another way"),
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

TEST("rating: likenesses, counted by hand") {
  struct Count {
    double kept, all;  // connections, each of them as it counts in this circuit. The rules are in view.h
  };
  struct Case {
    const char* about;
    Circuit example, candidate;
    Count e, c;
    double evidence;
  };
  const std::vector<Case> cases{
      // In a complete gate, everything counts half. The other circuit lacks a transistor, so there it counts in full. That
      // the two are alike in what makes a gate is no evidence.
      {"a NAND, and one that lacks a transistor",
       drawn("complete", "a b c z vdd vss",
             {"pmos z a vdd", "pmos z b vdd", "pmos z c vdd", "nmos z a m", "nmos m b n", "nmos n c vss"}),
       drawn("incomplete", "a b c z q vdd vss",
             {"pmos z a vdd", "pmos z b vdd", "box1 z q", "nmos z a m", "nmos m b n", "nmos n c vss"}),
       {3.625, 5}, {7.5, 8.5}, 0},
      // The net between the inverters makes two connections. One of them is that it goes from one gate to another.
      {"two inverters with something else at their output",
       drawn("one load", "a z vdd vss", {"pmos m a vdd", "nmos m a vss", "pmos z m vdd", "nmos z m vss", "box1 z a"}),
       drawn("another", "a z vdd vss", {"pmos m a vdd", "nmos m a vss", "pmos z m vdd", "nmos z m vss", "box2 z a"}),
       {4, 6}, {4, 6}, 1},
      // Three pins on a supply count for one and a half connections. Behind a switch, they are on a signal net. That they are
      // together is still worth two halves.
      {"a supply that is switched", drawn("always on", "a vdd", {"box1 a b vdd", "box2 b d vdd", "box3 d a vdd", "box4 a"}),
       drawn("switched", "a sleep vdd", {"box1 a b on", "box2 b d on", "box3 d a on", "pmos on sleep vdd", "box5 b"}),
       {4, 5.5}, {4, 7.5}, 4},
      {"power is not ground", drawn("power", "a vdd", {"box1 a b vdd", "box2 b a vdd", "box3 a"}),
       drawn("ground", "a vss", {"box1 a b vss", "box2 b a vss", "box3 b"}), {2, 4}, {2, 4}, 2},
      {"stacks of two and of three transistors", drawn("two", "x y p q", {"nmos x p m", "nmos m q y", "box1 x y"}),
       drawn("three", "x y p q r", {"nmos x p m", "nmos m r n", "nmos n q y", "box1 x y", "box2 x"}), {3, 3}, {3, 5}, 3},
  };
  Options options;
  options.min_score = options.evidence = 0;
  options.try_swapped = options.compare_function = false;
  for (const Case& k : cases) {
    const double coverage = k.e.kept / k.e.all, purity = k.c.kept / k.c.all;
    for (const bool other_way : {false, true}) {
      const Result r = matcher_for({other_way ? k.candidate : k.example}, options).match(other_way ? k.example : k.candidate);
      CHECK(r.matches.size() == 1 && !is_proven(r.matches[0].verdict), std::string(k.about) + ": " + gist(r));
      if (r.matches.empty()) continue;
      const Match& m = r.matches[0];
      const auto near = [](double x, double y) { return std::abs(x - y) < 1e-9; };
      CHECK(near(m.coverage, other_way ? purity : coverage) && near(m.purity, other_way ? coverage : purity),
            std::string(k.about) + ": " + std::to_string(m.coverage) + " " + std::to_string(m.purity));
      CHECK(near(m.score, 50 * (coverage + purity)) && near(m.shared, k.evidence),
            std::string(k.about) + ": " + std::to_string(m.score) + " " + std::to_string(m.shared));
    }
  }
}

TEST("rating: a small likeness has to be a clear one") {
  // Three of four connections, in a ring.
  const Circuit example = drawn("example", "a", {"box1 a b", "box2 b c", "box3 c a", "box4 a"});
  const Circuit candidate = drawn("candidate", "a", {"box1 a b", "box2 b c", "box3 c a", "box5 b"});
  for (const auto& [evidence, listed] : {std::pair(5.0, true), std::pair(7.4, true), std::pair(7.6, false)}) {
    Options options;
    options.evidence = evidence;
    const Result r = matcher_for({example}, options).match(candidate);
    const std::string about = std::to_string(evidence) + ": " + gist(r);
    CHECK(r.status == (listed ? Status::review : Status::no_match) && r.matches.size() == (listed ? 1u : 0u), about);
    for (const Match& m : r.matches) CHECK(m.verdict == Verdict::similar && m.score == 75 && m.shared == 3, about);
  }
}

TEST("rating: a gate is recognised whichever transistor it lacks") {
  struct Gate {
    std::string name, pins;
    std::vector<std::string> devices;
  };
  const std::vector<Gate> gates{
      {"inverter", "a z vdd vss", {"pmos z a vdd", "nmos z a vss"}},
      {"nand2", "a b z vdd vss", {"pmos z a vdd", "pmos z b vdd", "nmos z a m", "nmos m b vss"}},
      {"nand3", "a b c z vdd vss",
       {"pmos z a vdd", "pmos z b vdd", "pmos z c vdd", "nmos z a m", "nmos m b n", "nmos n c vss"}},
      {"nor3", "a b c z vdd vss",
       {"nmos z a vss", "nmos z b vss", "nmos z c vss", "pmos z a m", "pmos m b n", "pmos n c vdd"}},
      {"aoi21", "a b c z vdd vss",
       {"pmos m a vdd", "pmos m b vdd", "pmos z c m", "nmos z a n", "nmos n b vss", "nmos z c vss"}},
      {"aoi22", "a b c d z vdd vss",
       {"pmos m a vdd", "pmos m b vdd", "pmos z c m", "pmos z d m", "nmos z a n", "nmos n b vss", "nmos z c o", "nmos o d vss"}}};
  std::vector<Circuit> all;
  for (const Gate& g : gates) all.push_back(drawn(g.name, g.pins, g.devices));
  const Matcher matcher = matcher_for(all);
  for (const Gate& g : gates) {
    for (std::size_t k = 0; k < g.devices.size(); ++k) {
      std::vector<std::string> rest = g.devices;
      rest.erase(rest.begin() + static_cast<std::ptrdiff_t>(k));
      const Result r = matcher.match(drawn(g.name + " without " + g.devices[k], g.pins, rest));
      const auto it = std::find_if(r.matches.begin(), r.matches.end(),
                                   [&](const Match& m) { return m.name == g.name && !m.swapped; });
      if (g.devices.size() <= 4) {  // what is left of it could be anything
        CHECK(it == r.matches.end(), r.candidate + ": " + gist(r));
      } else {
        CHECK(it != r.matches.end() && it->verdict == Verdict::part_of && it->score > 80, r.candidate + ": " + gist(r));
      }
    }
  }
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

TEST("options: only some types of matches, with the answers of a complete comparison") {
  using T = MatchType;
  const std::vector<T> wiring_types{T::same, T::contains, T::part_of, T::contains_variant, T::similar, T::swapped};
  const std::vector<std::vector<T>> choices{
      {T::same}, {T::same_function}, {T::contains}, {T::part_of}, {T::contains_variant}, {T::similar}, {T::swapped},
      {T::same, T::same_function}, {T::contains, T::part_of}, {T::same, T::same_function, T::contains},
      {T::similar, T::contains}};
  Random random(43);
  const std::vector<Circuit> originals = check::library("examples");
  std::vector<Circuit> examples = originals;  // with some that differ in one place only, so that there are close races
  for (std::size_t k = 0; k < originals.size(); k += 3) {
    examples.push_back(check::changed(originals[k], random, 1));
    examples.back().name += " changed";
  }
  std::vector<Circuit> candidates;
  for (std::size_t k = 0; k < originals.size(); k += 2) {
    const Circuit a = check::shuffled(originals[k], random), b = check::changed(random.pick(examples), random, 1);
    const Circuit block = check::embedded(a, random.pick(originals), random);
    for (const Circuit& x : {a, b, block, check::changed(block, random, 1), upside_down(random.chance(0.5) ? a : b)}) {
      candidates.push_back(x);
      candidates.back().name = "candidate " + std::to_string(candidates.size());
    }
  }

  std::map<T, int> found;
  int likely = 0, close_races = 0, second_best = 0, open = 0;
  for (const bool in_a_hurry : {false, true}) {
    Options options;
    if (in_a_hurry) {  // some questions stay open then
      options.effort = 1e-6;
      options.max_devices = 15;
    }
    std::vector<Result> complete = matcher_for(examples, options).match_all(candidates);
    for (const std::vector<T>& choice : choices) {
      const auto is_wanted = [&](const Match& m) {
        return std::any_of(choice.begin(), choice.end(), [&](T type) { return m.is(type); });
      };
      const auto asks_for = [&](std::initializer_list<T> types) {
        return std::find_first_of(choice.begin(), choice.end(), types.begin(), types.end()) != choice.end();
      };
      options.only = choice;
      const std::vector<Result> got = matcher_for(examples, options).match_all(candidates);
      for (std::size_t k = 0; k < candidates.size(); ++k) {
        const Result &all = complete[k], &some = got[k];
        const std::string about = std::to_string(static_cast<int>(choice[0])) + " " + gist(some) + "\n   of " + gist(all);
        Result want = some;  // where the status and the notes have to be looked at more closely
        want.matches.clear();
        std::copy_if(all.matches.begin(), all.matches.end(), std::back_inserter(want.matches), is_wanted);
        CHECK(to_json(some) == to_json(want), about);
        const auto is_known = [&](const std::string& note) {
          return std::find(all.notes.begin(), all.notes.end(), note) != all.notes.end();
        };
        CHECK(std::all_of(some.notes.begin(), some.notes.end(), is_known), about);

        if (some.matches.empty()) {
          const auto has_note = [&](const char* text) {
            const auto fits = [&](const std::string& note) { return note.find(text) != note.npos; };
            return std::any_of(some.notes.begin(), some.notes.end(), fits);
          };
          const bool is_open = (asks_for({T::same, T::swapped}) && has_note("whether it is the same")) ||
                               (asks_for({T::contains, T::part_of, T::swapped}) && has_note("whether one contains")) ||
                               has_note("too large to be scored");
          CHECK(some.status == (is_open ? Status::review : Status::no_match), about);
          open += is_open;
          continue;
        }
        const Match& best = some.matches[0];
        const double score = std::round(10 * best.score) / 10;
        double lead = 100;
        for (const Match& m : all.matches) {
          if (m.name != best.name) lead = std::min(lead, best.score - m.score);
        }
        const Status expected = best.is(T::same) ? Status::same : best.same_function ? Status::same_function
                                : score >= options.accept && best.shared >= options.evidence && lead >= options.margin
                                    ? Status::likely : Status::review;
        CHECK(some.status == expected, about);
        CHECK(some.status == all.status || all.matches[0].name != best.name, about);
        for (const Match& m : some.matches) {
          for (const T type : choice) found[type] += m.is(type);
          const auto types = std::count_if(wiring_types.begin(), wiring_types.end(), [&](T type) { return m.is(type); });
          CHECK(types == (m.verdict == Verdict::different ? 0 : 1) && (types == 1 || m.same_function), about);
        }
        const bool proofs_only = !asks_for({T::contains_variant, T::similar, T::swapped});
        likely += proofs_only && some.status == Status::likely;
        close_races += proofs_only && some.status == Status::review && score >= options.accept;
        second_best += all.matches[0].name != best.name;
      }
    }
  }
  CHECK_EQUAL(found.size(), 7u);
  CHECK(std::all_of(found.begin(), found.end(), [](const auto& x) { return x.second > 9; }));
  for (const int times : {likely, close_races, second_best, open}) CHECK(times > 9, std::to_string(times));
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

  // This one could only be similar with NMOS and PMOS exchanged. That is also said.
  CircuitBuilder line("line");
  for (int k = 0; k < 30; ++k) {
    const std::string number = std::to_string(k), next = std::to_string(k + 1);
    line.port("g" + number).device("nmos", "m" + number, {"n" + number, "g" + number, "n" + next});
    line.device("cap", "c" + number, {"n" + number, "plate"});
  }
  const Circuit example = line.build();
  Circuit other = check::upside_down(example);
  std::swap(other.devices[20].pins[0], other.devices[20].pins[1]);
  const Result exchanged = matcher_for({example}, options).match(other);
  CHECK(exchanged.status == Status::review && exchanged.notes.size() == 1 &&
            exchanged.notes[0] == "too large to be scored: line with NMOS and PMOS exchanged", gist(exchanged));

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

  // What is one of the examples can also do the same as another one.
  options = Options();
  r = matcher_for({example, other}, options).match(other);
  CHECK(r.status == Status::same && r.matches.size() == 2, gist(r));
  CHECK(r.matches[0].name == "dff_tspc" && r.matches[0].is(MatchType::same) && !r.matches[0].same_function, gist(r));
  CHECK(r.matches[1].name == "dff_tg" && r.matches[1].is(MatchType::same_function) && !r.matches[1].pins.empty(), gist(r));
  options.only = {MatchType::same_function};
  r = matcher_for({example, other}, options).match(other);
  CHECK(r.status == Status::same_function && r.matches.size() == 1 && r.matches[0].name == "dff_tg", gist(r));
}

TEST("function: a note says so if two inputs have to be opposite") {
  const auto note = [](const Result& r) {
    std::string out;
    if (r.status != Status::same_function) return std::string(to_text(r.status));
    for (const std::string& n : r.matches[0].notes) {
      if (n.find("only if") != std::string::npos) out += (out.empty() ? "" : ", ") + n.substr(n.find("inputs of"));
    }
    return out;
  };
  // A multiplexer with an inverter for its select signal, and one with two pins.
  const std::vector<std::string> gates{"nmos a s m", "pmos a t m", "nmos b t m", "pmos b s m", "pmos z m vdd", "nmos z m vss"};
  std::vector<std::string> more = gates;
  more.insert(more.end(), {"pmos t s vdd", "nmos t s vss"});
  const Circuit one_pin = drawn("one pin", "a b s z vdd vss", more), two_pins = drawn("two pins", "a b s t z vdd vss", gates);
  CHECK_EQUAL(note(matcher_for({one_pin}).match(two_pins)), "inputs of the candidate are always opposite: s and t");
  CHECK_EQUAL(note(matcher_for({two_pins}).match(one_pin)), "inputs of the example are always opposite: s and t");
  CHECK_EQUAL(note(matcher_for({one_pin}).match(drawn("other names", "a t b s z vdd vss", gates))),
              "inputs of the candidate are always opposite: t and s");

  // Two of them in a row, for four inputs. The second pair has its names the other way round.
  const std::vector<std::string> row{"nmos a s0 m", "pmos a s0b m", "nmos b s0b m", "pmos b s0 m", "nmos m s1 n", "pmos m s1b n",
                                     "nmos c s1b n", "pmos c s1 n", "pmos z n vdd", "nmos z n vss"};
  more = row;
  more.insert(more.end(), {"pmos s0b s0 vdd", "nmos s0b s0 vss", "pmos s1b s1 vdd", "nmos s1b s1 vss"});
  CHECK_EQUAL(note(matcher_for({drawn("two pins", "a b c s0 s1 z vdd vss", more)})
                       .match(drawn("four pins", "a b c s1b s0b s0 s1 z vdd vss", row))),
              "inputs of the candidate are always opposite: s1b and s1, s0b and s0");

  // Without one of its transistors, the output of this gate floats if only b is high. If a and c are opposite, that never
  // happens. Then it is a NOR of b and c.
  const Circuit nor = drawn("nor", "a b z vdd vss", {"nmos z a vss", "nmos z b vss", "pmos z a m", "pmos m b vdd"});
  const Circuit broken = drawn("broken", "a b c z vdd vss",
                               {"pmos m b vdd", "pmos z c m", "nmos z a n", "nmos n b vss", "nmos z c vss"});
  CHECK_EQUAL(note(matcher_for({nor}).match(broken)), "inputs of the candidate are always opposite: a and c");
  CHECK_EQUAL(note(matcher_for({from_library("xor2")}).match(from_library("samefunc__xor2__transmission_gate"))), "");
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
