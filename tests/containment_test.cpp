// One circuit inside another: against the definition on small random cases, and on circuits that are hard for a search.
#include "containment.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <deque>
#include <functional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "check.h"
#include "circuits.h"
#include "clean.h"
#include "proof.h"
#include "stacks.h"

using check::Random;
using namespace sgm;

namespace {

using Link = ProofGraph::Link;

/// The definition of a place, as plainly as possible.
bool is_place(const ProofGraph& p, const ProofGraph& t, const Freedom& may, const std::vector<Node>& map) {
  if (map.size() != p.graph.size()) return false;
  for (Node v = 0; v < map.size(); ++v) {
    const Node u = map[v];
    const bool net = v < p.nets;
    if (u >= t.graph.size() || net != (u < t.nets)) return false;
    for (Node w = 0; w < v && net; ++w) {
      if (map[w] == u && !(may.ties && p.open[v] && p.open[w])) return false;
    }
    if (net) {
      const bool is_signal = p.role[v] == Role::signal, becomes_signal = t.role[u] == Role::signal;
      const bool to_supply = is_signal && !becomes_signal && p.open[v] && may.ties;
      const bool gated = !is_signal && becomes_signal && may.any_supply;
      if (p.role[v] != t.role[u] && !to_supply && !gated) return false;
      for (const Link* i = t.links_begin(u); i != t.links_end(u) && !p.open[v] && !may.taps; ++i) {
        const auto is_partner = [&](const Link& x) { return map[x.to] == i->to; };
        if (std::none_of(p.links_begin(v), p.links_end(v), is_partner)) return false;
      }
      continue;
    }
    if (std::count(map.begin(), map.end(), u) > (may.ties ? t.pieces[u] : 1)) return false;
    if (p.graph.label[v] != t.graph.label[u] || (t.in_gate[u] && !p.in_gate[v] && !may.gates)) return false;
    std::multiset<std::pair<std::uint64_t, Node>> want, have;
    for (const Link* i = p.links_begin(v); i != p.links_end(v); ++i) want.emplace(i->key, map[i->to]);
    for (const Link* i = t.links_begin(u); i != t.links_end(u); ++i) have.emplace(i->key, i->to);
    if (want != have) return false;
  }
  return true;
}

/// Tries every way to put the devices, with their pins in every order, and then the nets that are left.
bool has_place(const ProofGraph& p, const ProofGraph& t, const Freedom& may) {
  std::vector<Node> map(p.graph.size(), kNone);
  const std::function<bool(Node)> put_net = [&](Node v) {
    if (v == p.nets) return is_place(p, t, may, map);
    if (map[v] != kNone) return put_net(v + 1);
    for (map[v] = 0; map[v] < t.nets; ++map[v]) {
      if (put_net(v + 1)) return true;
    }
    map[v] = kNone;
    return false;
  };
  const std::function<bool(Node)> put_device = [&](Node v) {
    if (v == p.graph.size()) return put_net(0);
    for (Node u = t.nets; u < t.graph.size(); ++u) {
      if (map[v] != kNone && map[v] != u) continue;
      if (std::count(map.begin() + p.nets, map.begin() + v, u) >= (may.ties ? t.pieces[u] : 1)) continue;
      if (p.graph.label[v] != t.graph.label[u] || p.link_count(v) != t.link_count(u)) continue;
      std::vector<std::size_t> order(p.link_count(v));
      for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
      do {
        std::vector<Node> now = map;
        now[v] = u;
        bool fits = true;
        for (std::size_t i = 0; i < order.size() && fits; ++i) {
          const Link &pin = p.links_begin(v)[i], &there = t.links_begin(u)[order[i]];
          fits = pin.key == there.key && (now[pin.to] == kNone || now[pin.to] == there.to);
          now[pin.to] = there.to;
        }
        if (!fits) continue;
        std::swap(map, now);
        if (put_device(v + 1)) return true;
        std::swap(map, now);
      } while (std::next_permutation(order.begin(), order.end()));
    }
    return false;
  };
  return put_device(p.nets);
}

/// The graphs of a circuit, with every transistor on its own or with stacks as groups.
class Graphs {
 public:
  explicit Graphs(const Options& options = keep_everything()) : options_(options) {}

  ProofGraph make(const Circuit& circuit, bool folded = false, Keep keep = Keep::what_works) {
    circuits_.push_back(circuit);
    cleaned_.push_back(clean_up(circuits_.back(), options_, keep));
    const Cleaned& c = cleaned_.back();
    return folded ? proof_graph(c, find_trees(c)) : proof_graph(c, single_parts(c));
  }

  static Options keep_everything() {
    Options out;
    out.keep_dummies = true;
    out.types.add({"gate", Behaviour::block, "aab"});
    return out;
  }

 private:
  const Options options_;
  std::deque<Circuit> circuits_;
  std::deque<Cleaned> cleaned_;
};

std::string to_text(const Freedom& f) {
  return std::string(f.ties ? " ties" : "") + (f.taps ? " taps" : "") + (f.any_supply ? " any_supply" : "") +
         (f.gates ? " gates" : "");
}

}  // namespace

TEST("inside: as trying everything says, with every freedom") {
  Random random(5);
  Graphs graphs;
  constexpr int kFreedoms = 16;
  const auto freedom = [](std::size_t k) { return Freedom{(k & 1) != 0, (k & 2) != 0, (k & 4) != 0, (k & 8) != 0}; };
  int tests = 0;
  std::array<int, 4> needed{};  // how often a freedom made the difference
  int found = 0, only_shared = 0;
  for (int test = 0; test < 5000; ++test) {
    // Circuits of nothing but resistors are full of symmetries.
    const bool plain = random.chance(0.4);
    const std::vector<std::string> names = plain ? std::vector<std::string>{"a", "b", "n0", "n1", "n2"}
                                                 : std::vector<std::string>{"vdd", "vss", "a", "b", "n0", "n1", "n2"};
    const auto add_random = [&](CircuitBuilder& c, const std::string& number) {
      const auto net = [&] { return random.pick(names); };
      switch (plain ? 3 : random.below(7)) {
        case 0: {
          const std::string in = net(), out = net();
          c.device("nmos", "mn" + number, {out, in, "vss"}).device("pmos", "mp" + number, {out, in, "vdd"});
          break;
        }
        case 1: {
          const std::string inside = "s" + number, type = random.chance(0.5) ? "nmos" : "pmos";
          c.device(type, "ma" + number, {net(), net(), inside}).device(type, "mb" + number, {inside, net(), net()});
          break;
        }
        case 2: c.device("nmos", "half" + number, {net(), net(), "vss"}); break;  // of an inverter
        case 3: c.device("res", "r" + number, {net(), net()}); break;
        case 4: c.device("gate", "x" + number, {net(), net(), net()}); break;
        default: c.device(random.chance(0.5) ? "nmos" : "pmos", "m" + number, {net(), net(), net()});
      }
    };
    CircuitBuilder builder("p");
    builder.port("vdd", Role::power).port("vss", Role::ground);
    for (const char* n : {"a", "b", "n0", "n1"}) {
      if (random.chance(0.6)) builder.port(n);
    }
    for (std::size_t k = random.between(1, plain ? 5 : 3); k > 0; --k) add_random(builder, std::to_string(k));
    Circuit small = builder.build();

    // The other one is a copy with nets tied together, more devices, some of them in parallel to others, a supply that is
    // none, or a pin somewhere else.
    CircuitBuilder more("t");
    for (const Net& n : small.nets) {
      if (n.port) more.port(n.name, n.role);
    }
    for (const Device& d : small.devices) {
      std::vector<std::string> nets;
      for (const std::uint32_t pin : d.pins) nets.push_back(small.nets[pin].name);
      if (random.chance(0.08)) nets[random.below(nets.size())] = random.pick(names);
      more.device(d.type, d.name, nets);
      if (d.name.find("half") == 0 && random.chance(0.8)) more.device("pmos", "other_" + d.name, {nets[0], nets[1], "vdd"});
    }
    for (std::size_t k = random.below(3); k > 0; --k) add_random(more, "t" + std::to_string(k));
    Circuit big = more.build();
    for (std::size_t k = random.below(3); k > 0; --k) {
      big.devices.push_back(random.pick(big.devices));
      big.devices.back().name = "again" + std::to_string(k);
    }
    const auto tie = [&](std::uint32_t from, std::uint32_t to) {
      for (Device& d : big.devices) std::replace(d.pins.begin(), d.pins.end(), from, to);
    };
    if (random.chance(0.3)) tie(static_cast<std::uint32_t>(random.below(big.nets.size())), static_cast<std::uint32_t>(random.below(big.nets.size())));
    if (random.chance(0.3)) {
      const auto called = [&](const char* name) {
        const auto it = std::find_if(big.nets.begin(), big.nets.end(), [&](const Net& n) { return n.name == name; });
        return static_cast<std::uint32_t>(it == big.nets.end() ? 0 : it - big.nets.begin());
      };
      tie(called("a"), called("b"));
    }
    if (random.chance(0.2)) {
      Net& n = random.pick(std::vector<std::reference_wrapper<Net>>{big.nets[0], big.nets[1]}).get();
      n.name = "local";
      n.role = Role::signal;
      n.port = random.chance(0.5);
    }

    const bool folded = random.chance(0.5);
    const Keep keep = random.pick(std::vector<Keep>{Keep::what_works, Keep::all_devices, Keep::as_written});
    const ProofGraph p = graphs.make(check::shuffled(small, random), folded);
    ProofGraph t = graphs.make(check::shuffled(big, random), folded, keep);
    if (p.graph.size() == p.nets || p.graph.size() - p.nets > 5 || t.graph.size() - t.nets > 8) continue;
    ++tests;
    std::array<bool, kFreedoms> want{};
    for (std::size_t k = 0; k < kFreedoms; ++k) {
      want[k] = has_place(p, t, freedom(k));
      found += want[k];
      for (const InsideEffort& effort : {InsideEffort{10'000'000, 0}, InsideEffort{0, 10'000'000}}) {  // each stage alone
        std::vector<Node> map;
        const Answer answer = find_inside(p, t, freedom(k), map, effort);
        const std::string about = "test " + std::to_string(test) + (folded ? ", folded," : ",") + to_text(freedom(k)) +
                                  (effort.quick == 0 ? ", thorough" : ", quick");
        CHECK(answer == (want[k] ? Answer::yes : Answer::no), about);
        CHECK(answer != Answer::yes || is_place(p, t, freedom(k), map), about);
      }
      for (std::size_t f = 0; f < needed.size(); ++f) {
        if ((k >> f & 1) != 0) needed[f] += want[k] && !want[k ^ (std::size_t{1} << f)];
      }
    }
    std::fill(t.pieces.begin(), t.pieces.end(), 1);
    for (std::size_t k = 0; k < kFreedoms; ++k) only_shared += want[k] && !has_place(p, t, freedom(k));
  }
  CHECK(tests > 3000, std::to_string(tests));
  CHECK(found > 4 * tests && found < 12 * tests, std::to_string(found) + " of " + std::to_string(kFreedoms * tests));
  CHECK(only_shared > 200, "devices had to share a place only " + std::to_string(only_shared) + " times");
  for (std::size_t f = 0; f < needed.size(); ++f) {
    CHECK(needed[f] > 200, "only " + std::to_string(needed[f]) + " with and not without" + to_text(freedom(std::size_t{1} << f)));
  }
}

TEST("inside: one transistor of a stack can take the place of another") {
  // The one with its gate at a pin could also be the one at the supply. Then there is no place for the other one, and the
  // search has to know whose fault that is.
  CircuitBuilder small("small"), big("big");
  for (CircuitBuilder* c : {&small, &big}) {
    c->port("vdd", Role::power).port("vss", Role::ground).port("a").port("n1");
    c->device("nmos", "mn", {"n1", "a", "vss"}).device("pmos", "mp", {"n1", "a", "vdd"});
    c->device("pmos", "ma", {"a", "vdd", "s"}).device("pmos", "mb", {"s", "n1", "n2"});
  }
  big.device("nmos", "mx", {"vdd", "n2", "vss"}).device("pmos", "my", {"vdd", "n2", "vdd"});
  const Circuit p = small.build(), t = big.build();
  Random random(8);
  Graphs graphs;
  for (int order = 0; order < 200; ++order) {  // the search starts somewhere else each time
    std::vector<Node> map;
    const Answer answer = find_inside(graphs.make(check::shuffled(p, random), true),
                                      graphs.make(check::shuffled(t, random), true), {true, true, false, true}, map);
    CHECK(answer == Answer::yes, "order " + std::to_string(order));
  }
}

// -- circuits that are hard for a search ------------------------------------------------------------------------------

namespace {

std::string name(const char* what, std::size_t i, std::size_t k = kNone) {
  return what + std::to_string(i) + (k == kNone ? "" : "_" + std::to_string(k));
}

/// Cells of a transistor and a capacitor at the crossings of rows and columns.
Circuit array(const std::vector<std::vector<bool>>& there) {
  CircuitBuilder c("array");
  c.port("vss", Role::ground);
  for (std::size_t r = 0; r < there.size(); ++r) c.port(name("row", r));
  for (std::size_t k = 0; k < there[0].size(); ++k) c.port(name("column", k));
  for (std::size_t r = 0; r < there.size(); ++r) {
    for (std::size_t k = 0; k < there[r].size(); ++k) {
      if (!there[r][k]) continue;
      c.device("nmos", name("m", r, k), {name("column", k), name("row", r), name("n", r, k)});
      c.device("cap", name("c", r, k), {name("n", r, k), "vss"});
    }
  }
  return c.build();
}

std::vector<std::vector<bool>> random_cells(std::size_t rows, std::size_t columns, double density, Random& random) {
  std::vector<std::vector<bool>> out(rows, std::vector<bool>(columns));
  for (auto& row : out) {
    for (std::size_t k = 0; k < columns; ++k) row[k] = random.chance(density);
  }
  return out;
}

/// The number of ways to choose k of n things.
double choose(std::size_t n, std::size_t k) {
  double out = 1;
  for (std::size_t i = 0; i < k; ++i) out = out * static_cast<double>(n - i) / static_cast<double>(i + 1);
  return out;
}

/// Are there `rows` rows and `columns` columns with a cell at every crossing?
bool has_full(const std::vector<std::vector<bool>>& there, std::size_t rows, std::size_t columns) {
  for (std::uint32_t set = 0; set < 1u << there.size(); ++set) {
    std::size_t size = 0, common = 0;
    for (std::size_t r = 0; r < there.size(); ++r) size += set >> r & 1;
    if (size != rows) continue;
    for (std::size_t k = 0; k < there[0].size(); ++k) {
      bool all = true;
      for (std::size_t r = 0; r < there.size() && all; ++r) all = (set >> r & 1) == 0 || there[r][k];
      common += all;
    }
    if (common >= columns) return true;
  }
  return false;
}

/// Paths of a resistor, a coil and a capacitor: `whole` ones from x to y, `broken` ones that only start or only end there.
Circuit paths(std::size_t whole, std::size_t broken) {
  CircuitBuilder c("paths");
  c.port("x").port("y");
  const auto path = [&](const std::string& number, const std::string& from, const std::string& to) {
    c.device("res", "r" + number, {from, "n" + number});
    c.device("ind", "l" + number, {"n" + number, "m" + number});
    c.device("cap", "c" + number, {"m" + number, to});
  };
  for (std::size_t k = 0; k < whole; ++k) path(name("w", k), "x", "y");
  for (std::size_t k = 0; k < broken; ++k) {
    c.port(name("p", k)).port(name("q", k));
    path(name("a", k), "x", name("p", k));
    path(name("b", k), name("q", k), "y");
  }
  return c.build();
}

double seconds_since(std::chrono::steady_clock::time_point start) {
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

}  // namespace

TEST("inside: questions of number, such as equal branches and arrays with holes") {
  Graphs graphs;
  const Freedom taps{false, true, false, true}, all{true, true, true, true};
  const auto ask = [&](const Circuit& small, const Circuit& big, const Freedom& may, bool want, const std::string& about) {
    const ProofGraph p = graphs.make(small), t = graphs.make(big);
    std::vector<Node> map;
    const auto start = std::chrono::steady_clock::now();
    const Answer answer = find_inside(p, t, may, map);
    CHECK(answer == (want ? Answer::yes : Answer::no), about + (answer == Answer::unknown ? ": gave up" : ""));
    CHECK(answer != Answer::yes || is_place(p, t, may, map), about);
    CHECK(seconds_since(start) < 20, about);
  };
  for (const std::size_t n : {3u, 8u, 16u, 40u}) {
    for (const Freedom& may : {taps, all}) {
      ask(paths(n, 0), paths(n, 20), may, true, std::to_string(n) + " paths");
      ask(paths(n, 0), paths(n - 1, 20), may, false, "one path less than " + std::to_string(n));
    }
  }
  Random random(3);
  int found = 0;
  for (int test = 0; test < 200; ++test) {
    // About as many holes as it takes to have one such place, or none.
    const std::size_t rows = random.between(3, 5), columns = random.between(3, 5);
    const double ways = choose(12, rows) * choose(12, columns);
    const auto there = random_cells(12, 12, std::pow(ways, -1.0 / static_cast<double>(rows * columns)), random);
    const bool want = has_full(there, rows, columns);
    found += want;
    ask(array(std::vector<std::vector<bool>>(rows, std::vector<bool>(columns, true))), array(there), taps, want,
        std::to_string(rows) + " x " + std::to_string(columns) + " in array " + std::to_string(test));
  }
  CHECK(found > 50 && found < 150, std::to_string(found));
}

TEST("inside: both stages agree on circuits that look the same everywhere") {
  Random random(11);
  Graphs graphs;
  int tests = 0, found = 0;
  for (int test = 0; test < 1500; ++test) {
    Circuit big, small;
    const std::size_t family = random.below(3);
    if (family == 0) {
      big = array(random_cells(7, 7, 0.6, random));
      small = array(random_cells(random.between(2, 4), random.between(2, 4), 0.8, random));
    } else if (family == 1) {
      // A ring of resistors, or two with rungs between them, in a random network. In a ring, all nodes are equal until
      // one of them has its place.
      const std::size_t length = random.between(3, 8);
      const bool ladder = random.chance(0.3);
      CircuitBuilder ring("ring"), network("network");
      for (std::size_t k = 0; k < length; ++k) {
        for (const char* side : {"a", "b"}) {
          if (*side == 'a' || ladder) ring.port(name(side, k)).device("res", name(side, k), {name(side, k), name(side, (k + 1) % length)});
        }
        if (ladder) ring.device("res", name("r", k), {name("a", k), name("b", k)});
      }
      const std::size_t nets = random.between(10, 20);
      for (std::size_t k = 0; k < nets; ++k) network.port(name("n", k));
      for (std::size_t k = 0; k < nets + nets * (ladder ? 11 : 4) / 10; ++k) {
        network.device("res", name("r", k), {name("n", random.below(nets)), name("n", random.below(nets))});
      }
      small = ring.build();
      big = network.build();
    } else {
      // Transistors of one kind, with about as many pins on every net. The small one is a piece of the big one, sometimes
      // with one pin somewhere else.
      const std::size_t devices = random.between(10, 40), nets = std::max<std::size_t>(4, devices);
      std::vector<std::size_t> net_of(3 * devices);
      for (std::size_t i = 0; i < net_of.size(); ++i) net_of[i] = i % nets;
      random.shuffle(net_of);
      CircuitBuilder c("big");
      for (std::size_t n = 0; n < nets; ++n) c.port(name("n", n));
      for (std::size_t d = 0; d < devices; ++d) {
        c.device("nmos", name("m", d), {name("n", net_of[3 * d]), name("n", net_of[3 * d + 1]), name("n", net_of[3 * d + 2])});
      }
      big = c.build();
      small = big;
      std::vector<char> near(nets, 0);
      near[random.below(nets)] = 1;
      small.devices.clear();
      for (std::size_t size = random.between(4, 14), k = 0; k < 20 * size && small.devices.size() < size; ++k) {
        const Device& d = random.pick(big.devices);
        const auto is_near = [&](std::uint32_t pin) { return near[pin] != 0; };
        if (std::none_of(d.pins.begin(), d.pins.end(), is_near)) continue;
        const auto same = [&](const Device& x) { return x.name == d.name; };
        if (std::any_of(small.devices.begin(), small.devices.end(), same)) continue;
        small.devices.push_back(d);
        for (const std::uint32_t pin : d.pins) near[pin] = 1;
      }
      if (random.chance(0.6)) {
        Device& d = small.devices[random.below(small.devices.size())];
        d.pins[random.below(3)] = random.pick(small.devices).pins[random.below(3)];
      }
    }
    if (small.devices.empty() || big.devices.empty()) continue;
    const Freedom may{random.chance(0.3), true, false, true};
    const ProofGraph p = graphs.make(check::shuffled(small, random)), t = graphs.make(check::shuffled(big, random));
    if (p.graph.size() == p.nets) continue;
    std::vector<Node> map;
    const std::string about = "test " + std::to_string(test);
    const Answer quick = find_inside(p, t, may, map, {100'000'000, 0});
    if (quick == Answer::unknown) continue;
    CHECK(quick != Answer::yes || is_place(p, t, may, map), about);
    CHECK(find_inside(p, t, may, map, {0, 1'000'000'000}) == quick, about);
    CHECK(quick != Answer::yes || is_place(p, t, may, map), about + ", thorough");
    ++tests;
    found += quick == Answer::yes;
  }
  CHECK(tests > 1200 && found > 300 && found < tests - 300, std::to_string(found) + " of " + std::to_string(tests));
}

TEST("inside: a part of a stack does nothing if none of its transistors does anything") {
  Random random(7);
  const Options options;
  const std::vector<Circuit> library = check::whole_library();
  int groups = 0, idle = 0, mixed = 0;
  for (int test = 0; test < 3000; ++test) {
    const Circuit& origin = random.pick(library);
    const auto is_ground = [](const Net& n) { return n.name == "vss"; };
    const auto ground = std::find_if(origin.nets.begin(), origin.nets.end(), is_ground);
    if (ground == origin.nets.end()) continue;
    // Some transistors are switched off for good, and some get a second one next to them that is.
    Circuit c = origin;
    for (std::size_t i = 0; i < origin.devices.size(); ++i) {
      if (origin.devices[i].type != "nmos" || random.chance(0.5)) continue;
      const bool is_second = random.chance(0.8);
      if (is_second) c.devices.push_back(origin.devices[i]);
      Device& off = is_second ? c.devices.back() : c.devices[i];
      off.name += "_off";
      off.pins[1] = static_cast<std::uint32_t>(ground - origin.nets.begin());
    }
    const Cleaned all = clean_up(c, options, Keep::all_devices);
    const ProofGraph g = proof_graph(all, find_trees(all));
    for (Node v = g.nets; v < g.graph.size(); ++v) {
      if (g.means[v] != kNone) continue;
      int off = 0, on = 0;
      for (const Link* i = g.links_begin(v); i != g.links_end(v); ++i) {
        if (i->to > v) ++(g.idle[i->to] ? off : on);  // a group comes before its members
      }
      CHECK(off + on >= 2 && (g.idle[v] != 0) == (on == 0), c.name);
      ++groups;
      idle += on == 0;
      mixed += on > 0 && off > 0;
    }
  }
  CHECK(groups > 1000 && idle > 100 && mixed > 100,
        std::to_string(groups) + " " + std::to_string(idle) + " " + std::to_string(mixed));
}

TEST("inside: an effort limit is never taken for an answer") {
  Random random(6);
  Graphs graphs;
  int gave_up = 0, decided = 0;
  for (int test = 0; test < 60; ++test) {
    const auto there = random_cells(9, 9, 0.6, random);
    const bool want = has_full(there, 3, 4);
    const ProofGraph p = graphs.make(array(std::vector<std::vector<bool>>(3, std::vector<bool>(4, true))));
    const ProofGraph t = graphs.make(array(there));
    for (std::size_t limit = 1; limit < 10'000'000; limit *= 4) {
      for (const InsideEffort& effort : {InsideEffort{limit, 0}, InsideEffort{0, limit}, InsideEffort{limit, limit}}) {
        std::vector<Node> map;
        const Freedom taps{false, true, false, true};
        const Answer answer = find_inside(p, t, taps, map, effort);
        gave_up += answer == Answer::unknown;
        decided += answer != Answer::unknown;
        CHECK(answer == Answer::unknown || answer == (want ? Answer::yes : Answer::no),
              "test " + std::to_string(test) + ", limit " + std::to_string(limit));
        CHECK(answer != Answer::yes || is_place(p, t, taps, map));
      }
    }
  }
  CHECK(gave_up > 100 && decided > 100, std::to_string(gave_up) + " and " + std::to_string(decided));
}
