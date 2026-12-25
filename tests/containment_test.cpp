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

/// The same graph, but no two devices are of one type.
ProofGraph without_types(ProofGraph g) {
  g.types.clear();
  for (const Node v : g.by_kind) {
    g.type[v - g.nets] = static_cast<std::uint32_t>(g.types.size());
    g.types.push_back({v, 1});
  }
  return g;
}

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
  int found = 0, only_shared = 0, same_type = 0;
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
    const ProofGraph plain_t = without_types(t);
    CHECK(t.types.size() <= plain_t.types.size());
    same_type += t.types.size() < plain_t.types.size();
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
        std::vector<Node> again;
        CHECK(find_inside(p, plain_t, freedom(k), again, effort) == answer && again == map, about + ", without types");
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
  CHECK(same_type > 500, std::to_string(same_type));
  for (std::size_t f = 0; f < needed.size(); ++f) {
    CHECK(needed[f] > 200, "only " + std::to_string(needed[f]) + " with and not without" + to_text(freedom(std::size_t{1} << f)));
  }
}

TEST("inside: devices of one type answer every question alike") {
  Random random(17);
  const std::vector<Circuit> library = check::whole_library();
  const std::vector<Circuit> stacks{  // that have the same pins on the same nets
      check::drawn("abc", "z a b c vss", {"nmos z a s", "nmos s b t", "nmos t c vss"}),
      check::drawn("a(b+c)", "z a b c vss", {"nmos z a s", "nmos s b vss", "nmos s c vss"}),
      check::drawn("ab+c", "z a b c vss", {"nmos z a s", "nmos s b vss", "nmos z c vss"})};
  int tests = 0, found = 0, lost = 0;
  double devices = 0, types = 0;
  for (int test = 0; test < 1500; ++test) {
    Graphs graphs;
    // Copies of a few circuits, each with another small change, so that many devices are nearly the same.
    std::vector<Circuit> parts;
    const std::vector<Circuit>& source = random.chance(0.25) ? stacks : library;
    const Circuit &one = random.pick(source), &two = random.pick(source);
    for (std::size_t k = random.between(4, 10); k > 0; --k) {
      parts.push_back(check::changed(random.chance(0.8) ? one : two, random, static_cast<int>(random.below(3))));
    }
    Circuit big = check::side_by_side(parts);
    for (std::size_t k = random.below(1 + big.devices.size() / 3); k > 0; --k) {  // in parallel to others
      big.devices.push_back(random.pick(big.devices));
      big.devices.back().name = "again" + std::to_string(k);
    }
    const bool folded = random.chance(0.6);
    const Keep keep = random.pick(std::vector<Keep>{Keep::what_works, Keep::all_devices, Keep::as_written});
    const ProofGraph t = graphs.make(big, folded, keep), plain = without_types(t);
    devices += static_cast<double>(plain.types.size());
    types += static_cast<double>(t.types.size());

    // What to look for: a few devices of such a circuit that are next to each other.
    for (int k = 0; k < 12; ++k) {
      Circuit small = check::changed(random.chance(0.8) ? one : two, random, static_cast<int>(random.below(2)));
      const Device first = random.pick(small.devices);
      const auto is_near = [&](const Device& d) {
        return d.name == first.name || (random.chance(0.5) && std::any_of(d.pins.begin(), d.pins.end(), [&](std::uint32_t n) {
          return !check::is_supply(small.nets[n]) && std::count(first.pins.begin(), first.pins.end(), n) > 0;
        }));
      };
      std::vector<Device> near;
      std::copy_if(small.devices.begin(), small.devices.end(), std::back_inserter(near), is_near);
      small.devices = std::move(near);
      for (Net& n : small.nets) n.port = n.port || random.chance(0.7);
      const ProofGraph p = graphs.make(small, folded, Keep::as_written);
      if (p.count == p.nets) continue;
      const Freedom may{random.chance(0.4), random.chance(0.4), random.chance(0.3), random.chance(0.3)};
      std::vector<Node> map, again;
      const Answer answer = find_inside(p, t, may, map), wanted = find_inside(p, plain, may, again);
      CHECK(answer == wanted && map == again, "test " + std::to_string(test) + (folded ? ", folded," : ",") + to_text(may));
      ++tests;
      found += wanted == Answer::yes;
      lost += wanted == Answer::no;
    }
  }
  CHECK(tests > 10000 && found > 2000 && lost > 2000, std::to_string(found) + " " + std::to_string(lost));
  CHECK(types < 0.7 * devices, std::to_string(types) + " of " + std::to_string(devices));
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

// -- stacks to choose from --------------------------------------------------------------------------------------------

namespace {

/// The circuit without some of its units.
Circuit without(const Cleaned& c, const std::set<std::uint32_t>& units) {
  std::vector<char> is_out(c.source->devices.size(), 0);
  for (const std::uint32_t u : units) c.merged.for_each(c.units[u].device, [&](std::uint32_t d) { is_out[d] = 1; });
  Circuit out = *c.source;
  out.devices.clear();
  for (std::size_t d = 0; d < is_out.size(); ++d) {
    if (!is_out[d]) out.devices.push_back(c.source->devices[d]);
  }
  return out;
}

/// Do transistors lead from a net over others that nothing else is connected to, and back to the same net? Such a ring can
/// be cut anywhere, so there is more than one way to draw it.
bool has_ring(const Cleaned& c) {
  struct Loops {
    void turn(int&) {}
    bool parallel(int& p, int&& q) { return p += q + 1, true; }
    bool can_join(int, int) const { return true; }
    void series(int& p, int&& q, NetId) { p += q; }
  };
  std::vector<char> fixed;
  for (const CleanNet& n : c.nets) fixed.push_back(n.port || n.role != Role::signal);
  std::vector<Branch<int>> branches;
  for (const Unit& u : c.units) {
    for (const Pin& pin : u.pins) fixed[pin.net] = 1;
    if (u.gate != kNone) fixed[u.gate] = 1;
    if (u.is_branch()) branches.push_back({u.label, u.a, u.b, 0});
  }
  reduce(branches, fixed, Loops());
  std::vector<int> ends(c.nets.size(), 0);
  for (const auto& e : branches) ++ends[e.a], ++ends[e.b];
  const auto leads_nowhere = [&](NetId n) { return !fixed[n] && ends[n] == 1; };
  return std::any_of(branches.begin(), branches.end(),
                     [&](const auto& e) { return e.body > 0 && (leads_nowhere(e.a) || leads_nowhere(e.b)); });
}

/// A stack or a device with two ends as a text: the ends, the transistors as nested sets, and how many devices they are.
std::string text_of(const Cleaned& c, const ProofGraph& g, Node v, bool with_extents = false) {
  const auto name = [&](Node net) { return net == kNone ? "" : c.net_name(g.means[net]); };
  std::string a = name(g.links_begin(v)[0].to), b = name(g.links_begin(v)[1].to);
  if (b < a) std::swap(a, b);
  const Extent& own = g.trees->parts.list[g.means[v] == kNone ? 0 : g.means[v]].extent;
  const Form form = g.stack(v) == nullptr ? Form{'t', "", {{own.wide, own.deep}}, {}} : form_of(g, v, name);
  std::string out = a + " " + b + " " + form.text;
  for (const auto& [wide, deep] : form.size) {
    if (with_extents) out += " " + std::to_string(wide) + "x" + std::to_string(deep);
  }
  return out;
}

/// The units of a node, and the nets inside of it.
std::pair<std::set<std::uint32_t>, std::set<NetId>> inside_of(const Cleaned& c, const ProofGraph& g, Node v) {
  std::set<std::uint32_t> units;
  std::set<NetId> nets;
  const auto add = [&](std::uint32_t part) {
    g.trees->parts.for_each_unit(part, [&](std::uint32_t unit) {
      units.insert(unit);
      nets.insert({c.units[unit].a, c.units[unit].b});
    });
  };
  if (g.stack(v) == nullptr) return add(g.means[v]), std::pair(units, std::set<NetId>());
  for_each_part(*g.trees, g.stack(v)->node, add);
  nets.erase(g.stack(v)->a);
  nets.erase(g.stack(v)->b);
  return {units, nets};
}

/// All stacks and other nodes that some of the units form on their own.
std::set<std::string> drawn_alone(const Cleaned& c, const std::set<std::uint32_t>& units, const std::set<NetId>& pins) {
  Cleaned alone = c;
  alone.units.clear();
  for (const std::uint32_t u : units) alone.units.push_back(c.units[u]);
  for (const NetId n : pins) alone.nets[n].port = true;
  const ProofGraph g = proof_graph(alone, std::make_shared<const Trees>(find_trees(alone)));
  std::set<std::string> out;
  for (Node v = g.nets; v < g.count; ++v) out.insert(text_of(alone, g, v, true));
  return out;
}

}  // namespace

TEST("inside: a stack that something idle is connected to, as if some of the idle devices were not there") {
  Random random(21);
  const Options options;
  Graphs graphs(options);
  int stacks = 0, tests = 0, found = 0, only_so = 0;
  for (int test = 0; test < 1500; ++test) {
    // Some stacks and a few other devices. Then the same with other orders, tied pins, dummies and something else.
    CircuitBuilder small("small"), big("big");
    const std::vector<std::string> ends{"vdd", "vss", "x", "y", "z"}, gates{"a", "b", "c", "x", "y"};
    std::vector<std::string> nets{"x", "y", "z"};
    std::map<std::string, std::string> tied;
    for (const char* pin : {"a", "b", "c", "x", "y", "z"}) {
      if (random.chance(0.8)) small.port(pin);
      if (random.chance(0.3)) tied[pin] = random.pick(std::vector<std::string>{"vss", "vss", "vdd", "a", "x"});
      if (random.chance(0.8)) big.port(pin);
    }
    for (CircuitBuilder* c : {&small, &big}) c->port("vdd", Role::power).port("vss", Role::ground);
    const auto add = [&](const std::string& type, const std::string& name, std::vector<std::string> pins) {
      for (std::string& pin : pins) {
        if (const auto it = tied.find(pin); it != tied.end()) pin = it->second;
        if (random.chance(0.02)) pin = random.pick(nets);
      }
      big.device(type, name, pins);
    };
    for (std::size_t k = random.between(1, 3); k > 0; --k) {
      const std::string id = std::to_string(k), s1 = "s" + id, s2 = "t" + id;
      const std::string top = random.pick(ends), bottom = random.pick(ends);
      if (random.chance(0.2)) {
        small.device("res", "r" + id, {top, bottom});
        add("res", "r" + id, {top, s1});
        add("res", "q" + id, {s1, bottom});
        nets.push_back(s1);
        continue;
      }
      const std::string type = random.chance(0.6) ? "nmos" : "pmos";
      const bool three = random.chance(0.5), in_series = random.chance(0.6);
      std::vector<std::string> g{random.pick(gates), random.pick(gates), random.pick(gates)};
      for (const bool is_big : {false, true}) {
        const auto put = [&](const std::string& name, const std::vector<std::string>& pins) {
          is_big ? add(type, name, pins) : void(small.device(type, name, pins));
        };
        put("ma" + id, {top, g[0], s1});
        put("mb" + id, {s1, g[1], three && in_series ? s2 : bottom});
        if (three) put("mc" + id, {in_series ? s2 : s1, g[2], bottom});
        if (!three || in_series) std::swap(g[0], g[random.below(three ? 3 : 2)]);
      }
      nets.push_back(s1);
      if (three && in_series) nets.push_back(s2);
    }
    for (std::size_t k = random.between(1, 3); k > 0; --k) {
      const std::string id = std::to_string(k), end = random.pick(nets), other = random.pick(nets);
      add("nmos", "dummy" + id, {end, "vss", random.chance(0.4) ? "vss" : random.chance(0.5) ? other : "open" + id});
    }
    if (random.chance(0.4)) add("nmos", "more", {random.pick(nets), random.pick(gates), random.pick(ends)});
    for (const std::string c : {"1", "2"}) {
      add("cap", "load" + c, {"far", "vss"});
      add("res", "feed" + c, {"far", "vdd"});
    }

    const Circuit a = small.build(), b = check::shuffled(big.build(), random);
    const Cleaned clean = clean_up(b, options, Keep::all_devices);
    std::vector<std::uint32_t> idle;
    for (std::uint32_t u = 0; u < clean.units.size(); ++u) {
      if (clean.units[u].idle) idle.push_back(u);
    }
    if (idle.empty() || idle.size() > 5) continue;
    const ProofGraph p = graphs.make(a, true, random.chance(0.7) ? Keep::what_works : Keep::all_devices);
    if (p.count == p.nets || p.count - p.nets > 5) continue;
    auto trees = std::make_shared<Trees>(find_trees(clean));
    add_alternatives(clean, *trees);
    const ProofGraph t = proof_graph(clean, trees);
    const Freedom may{random.chance(0.7), true, random.chance(0.2), true};
    bool is_clear = !has_ring(clean_up(a, options, Keep::as_written));
    const auto is_inside = [&](const Circuit& c) {
      is_clear = is_clear && !has_ring(clean_up(c, options, Keep::as_written));
      std::vector<Node> map;
      return find_inside(p, graphs.make(c, true, Keep::all_devices), may, map) == Answer::yes;
    };
    bool want = is_inside(b);
    const bool as_drawn = want;
    for (std::size_t choice = 1; choice < std::size_t{1} << idle.size() && !want; ++choice) {
      std::set<std::uint32_t> out;
      for (std::size_t k = 0; k < idle.size(); ++k) {
        if ((choice >> k & 1) != 0) out.insert(idle[k]);
      }
      want = is_inside(without(clean, out));
    }
    if (!is_clear) continue;
    ++tests;
    const std::string about = "test " + std::to_string(test);
    // Such a stack is what its devices are on their own. Everything else at the nets inside of it is idle, or in a stack
    // that is there at the same time.
    for (Node v = t.nets; t.is_alternative(v); ++v) {
      const auto [units, inner] = inside_of(clean, t, v);
      const std::set<NetId> pins{t.stack(v)->a, t.stack(v)->b};
      const bool is_stack = clean.units[*units.begin()].behaviour == Behaviour::transistor;
      CHECK(!is_stack || drawn_alone(clean, units, pins) == std::set<std::string>{text_of(clean, t, v, true)}, about);
      std::set<std::uint32_t> others;
      for (std::uint32_t u = 0; u < clean.units.size(); ++u) {
        const Unit& unit = clean.units[u];
        if (units.count(u) + unit.idle == 0 && inner.count(unit.a) + inner.count(unit.b) > 0) others.insert(u);
      }
      for (Node w = t.nets; w < t.count && !others.empty(); ++w) {
        const std::set<std::uint32_t> more = inside_of(clean, t, w).first;
        std::set<std::uint32_t> both = units;
        both.insert(more.begin(), more.end());
        if (both.size() < units.size() + more.size()) continue;
        if (drawn_alone(clean, both, pins).count(text_of(clean, t, v, true)) == 0) continue;
        for (const std::uint32_t u : more) others.erase(u);
      }
      CHECK(others.empty(), about);
      ++stacks;
    }
    for (const InsideEffort& effort : {InsideEffort{10'000'000, 0}, InsideEffort{0, 10'000'000}}) {  // each stage alone
      std::vector<Node> map;
      const Answer answer = find_inside(p, t, may, map, effort);
      CHECK(answer != Answer::unknown && (answer == Answer::yes || !want), about);
      if (answer != Answer::yes) continue;
      CHECK(is_place(p, t, may, map), about);
      // No two nodes in use have anything in common, except for nets inside of stacks that are there at the same time.
      const std::set<Node> used(map.begin(), map.end());
      for (const Node u : used) {
        if (u < t.nets) continue;
        const auto [units, inner] = inside_of(clean, t, u);
        for (const Node w : used) {
          if (w < t.nets) CHECK(inner.count(t.means[w]) == 0, about);
          if (w <= u) continue;
          const auto [more, too] = inside_of(clean, t, w);
          std::set<std::uint32_t> both = units;
          both.insert(more.begin(), more.end());
          CHECK(both.size() == units.size() + more.size(), about);
          const auto is_there = [&nets_there = too](NetId n) { return nets_there.count(n) > 0; };
          if (std::none_of(inner.begin(), inner.end(), is_there)) continue;
          const std::set<std::string> drawn = drawn_alone(clean, both, {t.stack(u)->a, t.stack(u)->b});
          CHECK(drawn.count(text_of(clean, t, u, true)) + drawn.count(text_of(clean, t, w, true)) == 2, about);
        }
      }
    }
    found += want;
    only_so += want && !as_drawn;
  }
  CHECK(stacks > 500 && tests > 700 && found > 300 && only_so > 100,
        std::to_string(stacks) + " " + std::to_string(tests) + " " + std::to_string(found) + " " + std::to_string(only_so));
}

TEST("inside: the stacks of everything that works are always among those to choose from") {
  Random random(7);
  const Options options;
  const std::vector<Circuit> library = check::whole_library();
  int stacks = 0, alternatives = 0, rings = 0;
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
    std::set<std::string> as_it_works, among_all;
    bool is_clear = true;
    for (const Keep keep : {Keep::as_transistors, Keep::all_devices}) {
      const Cleaned clean = clean_up(c, options, keep);
      auto trees = std::make_shared<Trees>(find_trees(clean));
      if (keep == Keep::all_devices) add_alternatives(clean, *trees);
      const ProofGraph g = proof_graph(clean, trees);
      is_clear = is_clear && !(keep == Keep::as_transistors && has_ring(clean));
      for (Node v = g.nets; v < g.count; ++v) {
        if (g.stack(v) != nullptr) (keep == Keep::all_devices ? among_all : as_it_works).insert(text_of(clean, g, v));
      }
      alternatives += static_cast<int>(trees->alternatives.size());
    }
    CHECK(std::includes(among_all.begin(), among_all.end(), as_it_works.begin(), as_it_works.end()) || !is_clear, c.name);
    stacks += static_cast<int>(as_it_works.size());
    rings += !is_clear;
  }
  CHECK(stacks > 10000 && alternatives > 1000 && rings < 100,
        std::to_string(stacks) + " " + std::to_string(alternatives) + " " + std::to_string(rings));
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
