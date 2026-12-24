// One circuit inside another: against the definition on small random cases, and on circuits that are hard for a search.
#include "containment.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <deque>
#include <functional>
#include <map>
#include <memory>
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

/// A stack as nested sets, written down as a text: the same for all orders in which it can be drawn. Equal members of a set
/// are one, but `size` keeps for every transistor in the text how many it is in parallel and in series.
struct Form {
  char kind = 't';  // a transistor, or a series or parallel connection
  std::string text;
  std::vector<std::array<std::uint32_t, 2>> size;
  std::vector<Form> members;
};

Form form_of(char kind, const std::vector<Form>& members) {
  std::map<std::string, Form> set;
  for (const Form& m : members) {
    for (const Form& x : m.kind == kind ? m.members : std::vector<Form>{m}) {
      const auto [it, is_new] = set.emplace(x.text, x);
      for (std::size_t i = 0; i < x.size.size() && !is_new; ++i) {
        const std::array<std::uint32_t, 2> here = it->second.size[i], other = x.size[i];
        it->second.size[i] = kind == 's' ? std::array{std::min(here[0], other[0]), here[1] + other[1]}
                                         : std::array{here[0] + other[0], std::min(here[1], other[1])};
      }
    }
  }
  if (set.size() == 1) return set.begin()->second;
  Form out;
  out.kind = kind;
  for (const auto& [text, x] : set) {
    out.text += (out.text.empty() ? std::string(1, kind) + "(" : " ") + text;
    out.size.insert(out.size.end(), x.size.begin(), x.size.end());
    out.members.push_back(x);
  }
  out.text += ")";
  return out;
}

/// The stack at node v of `g`. gate(net) is the name of a net.
Form form_of(const ProofGraph& g, Node v, const std::function<std::string(Node)>& gate) {
  const std::function<Form(std::uint32_t)> form = [&](std::uint32_t node) {
    const Tree& t = g.trees->nodes[node];
    if (t.kind == Tree::Kind::part) {
      const Extent& extent = g.trees->parts.list[t.part].extent;
      return Form{'t', gate(g.gate[t.part]), {{extent.wide, extent.deep}}, {}};
    }
    std::vector<Form> members;
    for (const std::uint32_t member : t.members) members.push_back(form(member));
    return form_of(t.kind == Tree::Kind::series ? 's' : 'p', members);
  };
  return form(g.stack(v)->node);
}

std::string number(Node net) { return std::to_string(net); }

/// The stack at node v of p as it looks in t, if its nets are where the map says. It does not matter how large its own
/// transistors are.
Form image_of(const ProofGraph& p, Node v, const std::vector<Node>& map) {
  Trees one = *p.trees;
  for (Part& part : one.parts.list) part.extent = {};
  ProofGraph single = p;
  single.trees = std::make_shared<const Trees>(std::move(one));
  return form_of(single, v, [&](Node net) { return number(map[net]); });
}

/// Do all pins of device v agree with those of device u? For stacks: the transistors have to form the same one.
bool pins_agree(const ProofGraph& p, const ProofGraph& t, Node v, Node u, const std::vector<Node>& map) {
  const bool is_stack = p.stack(v) != nullptr;
  std::multiset<std::pair<std::uint64_t, Node>> want, have;
  for (const Link* i = p.links_begin(v); i != p.links_end(v); ++i) {
    if (!is_stack || i->key != kGate) want.emplace(i->key, map[i->to]);
  }
  for (const Link* i = t.links_begin(u); i != t.links_end(u); ++i) {
    if (!is_stack || i->key != kGate) have.emplace(i->key, i->to);
  }
  if (want != have || !is_stack) return want == have;
  return image_of(p, v, map).text == form_of(t, u, number).text;
}

/// The definition of a place, as plainly as possible.
bool is_place(const ProofGraph& p, const ProofGraph& t, const Freedom& may, const std::vector<Node>& map) {
  if (map.size() != p.count) return false;
  const auto may_be_tied = [&](Node net) { return may.ties && p.open[net] && (may.untied.empty() || !may.untied[net]); };
  for (Node v = 0; v < map.size(); ++v) {
    const Node u = map[v];
    const bool net = v < p.nets;
    if (u >= t.count || net != (u < t.nets)) return false;
    for (Node w = 0; w < v && net; ++w) {
      if (map[w] == u && !(may_be_tied(v) && may_be_tied(w))) return false;
    }
    if (net) {
      const bool is_signal = p.role[v] == Role::signal, becomes_signal = t.role[u] == Role::signal;
      const bool to_supply = is_signal && !becomes_signal && may_be_tied(v);
      const bool gated = !is_signal && becomes_signal && may.any_supply;
      if (p.role[v] != t.role[u] && !to_supply && !gated) return false;
      for (const Link* i = t.links_begin(u); i != t.links_end(u) && !p.open[v] && !may.taps; ++i) {
        const auto is_partner = [&](const Link& x) { return map[x.to] == i->to; };
        if (std::none_of(p.links_begin(v), p.links_end(v), is_partner)) return false;
      }
      continue;
    }
    if (std::count(map.begin(), map.end(), u) > (may.ties ? t.pieces[u] : 1)) return false;
    if (p.kind[v] != t.kind[u] || (t.in_gate[u] && !p.in_gate[v] && !may.gates)) return false;
    if (!pins_agree(p, t, v, u, map)) return false;
    if (p.stack(v) == nullptr) continue;
    // There must be enough transistors for all stacks that are in this place.
    std::vector<std::array<std::uint32_t, 2>> have = form_of(t, u, number).size;
    for (Node w = p.nets; w < p.count; ++w) {
      if (map[w] != u) continue;
      const Form form = image_of(p, w, map);
      for (std::size_t i = 0; i < have.size() && i < form.size.size(); ++i) {
        if (form.size[i][0] > have[i][0] || form.size[i][1] > have[i][1]) return false;
        have[i][0] -= form.size[i][0];
      }
    }
  }
  return true;
}

/// Tries every way to put the devices, with every pin on every one that is there, and then the nets that are left.
bool has_place(const ProofGraph& p, const ProofGraph& t, const Freedom& may) {
  std::vector<Node> map(p.count, kNone);
  const std::function<bool(Node)> put_net = [&](Node v) {
    if (v == p.nets) return is_place(p, t, may, map);
    if (map[v] != kNone) return put_net(v + 1);
    for (map[v] = 0; map[v] < t.nets; ++map[v]) {
      if (put_net(v + 1)) return true;
    }
    map[v] = kNone;
    return false;
  };
  std::function<bool(Node)> put_device;
  const std::function<bool(Node, std::size_t)> put_pin = [&](Node v, std::size_t i) {
    const Node u = map[v];
    if (i == p.link_count(v)) return pins_agree(p, t, v, u, map) && put_device(v + 1);
    const Link& pin = p.links_begin(v)[i];
    if (map[pin.to] != kNone) return put_pin(v, i + 1);
    std::set<Node> nets;
    for (const Link* j = t.links_begin(u); j != t.links_end(u); ++j) {
      if (j->key == pin.key) nets.insert(j->to);
    }
    for (const Node net : nets) {
      map[pin.to] = net;
      if (put_pin(v, i + 1)) return true;
    }
    map[pin.to] = kNone;
    return false;
  };
  put_device = [&](Node v) {
    if (v == p.count) return put_net(0);
    for (Node u = t.nets; u < t.count; ++u) {
      if (std::count(map.begin() + p.nets, map.begin() + v, u) >= (may.ties ? t.pieces[u] : 1)) continue;
      if (p.kind[v] != t.kind[u]) continue;
      map[v] = u;
      if (put_pin(v, 0)) return true;
    }
    map[v] = kNone;
    return false;
  };
  return put_device(p.nets);
}

/// The graphs of a circuit, with every transistor on its own or with every stack as one device.
class Graphs {
 public:
  explicit Graphs(const Options& options = keep_everything()) : options_(options) {}

  ProofGraph make(const Circuit& circuit, bool folded = false, Keep keep = Keep::what_works) {
    circuits_.push_back(circuit);
    cleaned_.push_back(clean_up(circuits_.back(), options_, keep));
    const Cleaned& c = cleaned_.back();
    return folded ? proof_graph(c, std::make_shared<const Trees>(find_trees(c))) : proof_graph(c, single_parts(c));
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
  int tests = 0, found_untied = 0, lost_untied = 0;
  int merged = 0, repeated = 0;  // stacks with fewer different gates than in the pattern, with and without merged transistors
  std::array<int, 4> needed{};  // how often a freedom made the difference
  int found = 0, only_shared = 0;
  for (int test = 0; test < 5000; ++test) {
    // Circuits of nothing but resistors are full of symmetries, and in stacks transistors merge if their gates are tied.
    const bool plain = random.chance(0.4), stacks = !plain && random.chance(0.3);
    const std::vector<std::string> names = plain ? std::vector<std::string>{"a", "b", "n0", "n1", "n2"}
                                                 : std::vector<std::string>{"vdd", "vss", "a", "b", "n0", "n1", "n2"};
    const auto add_random = [&](CircuitBuilder& c, const std::string& number) {
      const auto net = [&] { return random.pick(names); };
      switch (plain ? 3 : stacks ? 5 - 4 * random.below(2) : random.below(8)) {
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
        case 5: {  // three in series, or two of them in parallel
          const std::string s1 = "s" + number, s2 = "z" + number, type = random.chance(0.5) ? "nmos" : "pmos";
          const std::string top = net(), bottom = net();
          std::vector<std::string> gates{"a", "b", "n0", "n1"};
          random.shuffle(gates);
          const bool in_series = random.chance(0.4);
          c.device(type, "ma" + number, {top, gates[0], s1});
          c.device(type, "mb" + number, {s1, gates[1], in_series ? s2 : bottom});
          c.device(type, "mc" + number, {in_series ? s2 : s1, gates[2], bottom});
          break;
        }
        case 3: c.device("res", "r" + number, {net(), net()}); break;
        case 4: c.device("gate", "x" + number, {net(), net(), net()}); break;
        default: c.device(random.chance(0.5) ? "nmos" : "pmos", "m" + number, {net(), net(), net()});
      }
    };
    CircuitBuilder builder("p");
    builder.port("vdd", Role::power).port("vss", Role::ground);
    for (const char* n : {"a", "b", "n0", "n1"}) {
      if (random.chance(stacks ? 0.9 : 0.6)) builder.port(n);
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
    if (random.chance(0.4)) {  // stacks in another order
      for (std::size_t i = 0; i + 1 < big.devices.size(); ++i) {
        if (big.devices[i].name[1] == 'a' && random.chance(0.7)) std::swap(big.devices[i].pins[1], big.devices[i + 1].pins[1]);
      }
    }
    for (std::size_t k = random.below(3); k > 0; --k) {
      big.devices.push_back(random.pick(big.devices));
      big.devices.back().name = "again" + std::to_string(k);
    }
    const auto tie = [&](std::uint32_t from, std::uint32_t to) {
      for (Device& d : big.devices) std::replace(d.pins.begin(), d.pins.end(), from, to);
    };
    if (random.chance(0.3)) tie(static_cast<std::uint32_t>(random.below(big.nets.size())), static_cast<std::uint32_t>(random.below(big.nets.size())));
    if (random.chance(stacks ? 0.8 : 0.3)) {
      const auto called = [&](const std::string& name) {
        const auto it = std::find_if(big.nets.begin(), big.nets.end(), [&](const Net& n) { return n.name == name; });
        return static_cast<std::uint32_t>(it == big.nets.end() ? 0 : it - big.nets.begin());
      };
      const std::vector<std::string> pins{"a", "b", "n0", "n1"};
      tie(called(random.pick(pins)), called(random.pick(pins)));
    }
    if (random.chance(0.2)) {
      Net& n = random.pick(std::vector<std::reference_wrapper<Net>>{big.nets[0], big.nets[1]}).get();
      n.name = "local";
      n.role = Role::signal;
      n.port = random.chance(0.5);
    }

    const bool folded = stacks || random.chance(0.4);
    const Keep keep = random.pick(std::vector<Keep>{Keep::what_works, Keep::all_devices, Keep::as_written});
    const ProofGraph p = graphs.make(check::shuffled(small, random), folded);
    ProofGraph t = graphs.make(check::shuffled(big, random), folded, keep);
    if (p.count == p.nets || p.count - p.nets > 5 || t.count - t.nets > 8) continue;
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
        for (Node v = p.nets; v < p.count && answer == Answer::yes; ++v) {
          if (p.stack(v) == nullptr || p.link_count(v) == t.link_count(map[v])) continue;
          const bool same_shape = p.stack(v)->shape == t.stack(map[v])->shape;
          ++(same_shape ? repeated : merged);
        }
      }
      for (std::size_t f = 0; f < needed.size(); ++f) {
        if ((k >> f & 1) != 0) needed[f] += want[k] && !want[k ^ (std::size_t{1} << f)];
      }
    }
    // Some pins must not be tied to anything.
    Freedom some = freedom(2 * random.below(kFreedoms / 2) + 1);
    for (Node v = 0; v < p.nets; ++v) some.untied.push_back(random.chance(0.4));
    const bool wanted = has_place(p, t, some);
    for (const InsideEffort& effort : {InsideEffort{10'000'000, 0}, InsideEffort{0, 10'000'000}}) {
      std::vector<Node> map;
      const std::string about = "test " + std::to_string(test) + ", untied" + (effort.quick == 0 ? ", thorough" : ", quick");
      CHECK(find_inside(p, t, some, map, effort) == (wanted ? Answer::yes : Answer::no), about);
      CHECK(!wanted || is_place(p, t, some, map), about);
    }
    some.untied.clear();
    found_untied += wanted;
    lost_untied += !wanted && has_place(p, t, some);
    std::fill(t.pieces.begin(), t.pieces.end(), 1);
    for (std::size_t k = 0; k < kFreedoms; ++k) only_shared += want[k] && !has_place(p, t, freedom(k));
  }
  CHECK(found_untied > 200 && lost_untied > 100, std::to_string(found_untied) + " " + std::to_string(lost_untied));
  CHECK(merged > 200 && repeated > 200, std::to_string(merged) + " " + std::to_string(repeated));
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
    if (p.count == p.nets) continue;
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

TEST("inside: what does nothing is no part of a stack that does something, and does not change it") {
  Random random(7);
  const Options options;
  const std::vector<Circuit> library = check::whole_library();
  int stacks = 0, idle = 0, rings = 0;
  for (int test = 0; test < 3000; ++test) {
    const Circuit& origin = random.pick(library);
    const auto is_ground = [](const Net& n) { return n.name == "vss"; };
    const auto ground = std::find_if(origin.nets.begin(), origin.nets.end(), is_ground);
    if (ground == origin.nets.end()) continue;
    // Some transistors are switched off for good, some get a second one next to them that is, and some nets get one that
    // leads nowhere.
    Circuit c = origin;
    const auto vss = static_cast<std::uint32_t>(ground - origin.nets.begin());
    for (std::size_t i = 0; i < origin.devices.size(); ++i) {
      if (origin.devices[i].type != "nmos" || random.chance(0.5)) continue;
      const bool is_second = random.chance(0.8);
      if (is_second) c.devices.push_back(origin.devices[i]);
      Device& off = is_second ? c.devices.back() : c.devices[i];
      off.name += "_off";
      off.pins[1] = vss;
      if (is_second && random.chance(0.4)) off.pins[2] = random.pick(origin.devices).pins[0];
    }
    // Every stack as a text: its ends, and its transistors as nested sets.
    std::multiset<std::string> as_it_works, among_all;
    bool has_ring = false;
    for (const Keep keep : {Keep::as_transistors, Keep::all_devices}) {
      const Cleaned clean = clean_up(c, options, keep);
      const auto trees = std::make_shared<const Trees>(find_trees(clean, true));
      const ProofGraph g = proof_graph(clean, trees);
      const auto name = [&](Node net) { return clean.net_name(g.means[net]); };
      // A ring of transistors that leads from a net back to itself can be cut anywhere.
      const auto leads_back = [&](Node net) {
        std::set<Node> next;
        bool only_ends = !g.open[net];
        for (const Link* i = g.links_begin(net); i != g.links_end(net); ++i) {
          for (const Link* k = g.links_begin(i->to); k != g.links_end(i->to); ++k) {
            if (k->to == net) only_ends = only_ends && k->key == kEnd;
            if (k->to != net && k->key == kEnd) next.insert(k->to);
          }
        }
        return only_ends && next.size() == 1;
      };
      for (Node v = 0; v < g.nets && keep == Keep::as_transistors; ++v) has_ring = has_ring || leads_back(v);
      for (Node v = g.nets; v < g.count; ++v) {
        if (g.stack(v) == nullptr) continue;
        int off = 0, on = 0;
        for_each_part(*trees, g.stack(v)->node, [&](std::uint32_t part) {
          bool is_idle = true;
          trees->parts.merged.for_each(trees->parts.list[part].unit,
                                       [&](std::uint32_t unit) { is_idle = is_idle && clean.units[unit].idle; });
          ++(is_idle ? off : on);
        });
        CHECK((off == 0) != (on == 0) && (g.idle[v] != 0) == (on == 0), c.name);
        stacks += on > 1;
        idle += on == 0;
        if (on == 0) continue;
        const std::string a = name(g.links_begin(v)[0].to), b = name(g.links_begin(v)[1].to);
        (keep == Keep::all_devices ? among_all : as_it_works)
            .insert(std::min(a, b) + " " + std::max(a, b) + " " + form_of(g, v, name).text);
      }
    }
    CHECK(as_it_works == among_all || has_ring, c.name);
    rings += has_ring;
  }
  CHECK(stacks > 1000 && idle > 1000 && rings < 100,
        std::to_string(stacks) + " " + std::to_string(idle) + " " + std::to_string(rings));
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
