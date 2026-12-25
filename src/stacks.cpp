#include "stacks.h"

#include <algorithm>
#include <iterator>
#include <map>
#include <numeric>
#include <set>
#include <tuple>
#include <utility>

#include "hash.h"

namespace sgm {
namespace {

bool is_outside(const CleanNet& n) { return n.port || n.role != Role::signal; }

/// Marks the nets that cannot be the inside of a stack: anything touched by more than transistor channels.
std::vector<char> visible_nets(const Cleaned& circuit) {
  std::vector<char> visible;
  for (const CleanNet& n : circuit.nets) visible.push_back(is_outside(n));
  for (const Unit& u : circuit.units) {
    for (const Pin& p : u.pins) visible[p.net] = 1;
    if (u.gate != kNone) visible[u.gate] = 1;
    if (u.is_branch() && u.behaviour != Behaviour::transistor) visible[u.a] = visible[u.b] = 1;
  }
  return visible;
}

Part part_of(const Cleaned& circuit, std::uint32_t unit) {
  const Unit& u = circuit.units[unit];
  return {unit, u.gate, u.size, u.extent};
}

/// Adds a part for each unit that is not a transistor and returns the number of the first one.
std::uint32_t add_others(const Cleaned& circuit, Parts& parts) {
  const auto first = static_cast<std::uint32_t>(parts.list.size());
  for (std::uint32_t i = 0; i < circuit.units.size(); ++i) {
    if (circuit.units[i].behaviour != Behaviour::transistor) parts.list.push_back(part_of(circuit, i));
  }
  return first;
}

void merge(Part& x, const Part& y, Behaviour behaviour, bool in_series, Groups& merged) {
  x.size = joined_size(behaviour, in_series, x.size, y.size);
  x.extent.add(y.extent, in_series);
  merged.join(x.unit, y.unit);
}

struct ChainBody {
  std::vector<Part> parts;
  std::vector<NetId> inner;
};

struct ChainRules {
  Groups& merged;

  static Part* with_gate(ChainBody& body, NetId gate) {
    const auto it = std::find_if(body.parts.begin(), body.parts.end(), [&](const Part& x) { return x.gate == gate; });
    return it == body.parts.end() ? nullptr : &*it;
  }

  void turn(ChainBody& p) {
    std::reverse(p.parts.begin(), p.parts.end());
    std::reverse(p.inner.begin(), p.inner.end());
  }
  bool parallel(ChainBody& p, ChainBody&& q) {  // the gates of a chain are all different
    if (p.parts.size() != q.parts.size()) return false;
    for (const Part& y : q.parts) {
      if (with_gate(p, y.gate) == nullptr) return false;
    }
    for (const Part& y : q.parts) merge(*with_gate(p, y.gate), y, Behaviour::transistor, false, merged);
    return true;
  }
  bool can_join(const ChainBody&, const ChainBody&) const { return true; }
  void series(ChainBody& p, ChainBody&& q, NetId middle) {
    p.inner.push_back(middle);
    p.inner.insert(p.inner.end(), q.inner.begin(), q.inner.end());
    for (const Part& y : q.parts) {
      if (Part* const x = with_gate(p, y.gate)) {
        merge(*x, y, Behaviour::transistor, true, merged);  // the same gate twice in a stack is one longer transistor
      } else {
        p.parts.push_back(y);
      }
    }
    p.inner.resize(p.parts.size() - 1);
  }
};

struct TreeRules {
  std::vector<Tree>& nodes;
  Parts& parts;
  std::function<Behaviour(std::uint32_t)> behaviour = nullptr;  // of a unit, if not all of them are transistors

  static std::uint64_t key_of(NetId gate) { return mix(std::uint64_t{gate} + 16); }

  std::uint32_t add(const Part& transistor) {
    nodes.push_back({Tree::Kind::part, key_of(transistor.gate), static_cast<std::uint32_t>(parts.list.size()), {}});
    parts.list.push_back(transistor);
    return static_cast<std::uint32_t>(nodes.size() - 1);
  }

  /// Merges tree q into the equal tree p, transistor by transistor.
  void merge_trees(std::uint32_t p, std::uint32_t q, bool in_series) {
    if (nodes[p].kind == Tree::Kind::part) {
      Part& x = parts.list[nodes[p].part];
      merge(x, parts.list[nodes[q].part], behaviour ? behaviour(x.unit) : Behaviour::transistor, in_series, parts.merged);
      return;
    }
    for (std::size_t i = 0; i < nodes[p].members.size(); ++i) {
      merge_trees(nodes[p].members[i], nodes[q].members[i], in_series);
    }
  }

  std::uint32_t join(std::uint32_t p, std::uint32_t q, Tree::Kind kind) {
    std::vector<std::uint32_t> members;
    for (const std::uint32_t side : {p, q}) {
      const std::vector<std::uint32_t> own =
          nodes[side].kind == kind ? nodes[side].members : std::vector<std::uint32_t>{side};
      for (const std::uint32_t member : own) {
        const auto same = std::find_if(members.begin(), members.end(),
                                       [&](std::uint32_t x) { return nodes[x].key == nodes[member].key; });
        if (same == members.end()) {
          members.push_back(member);
        } else {
          merge_trees(*same, member, kind == Tree::Kind::series);
        }
      }
    }
    if (members.size() == 1) return members.front();
    std::sort(members.begin(), members.end(),
              [&](std::uint32_t x, std::uint32_t y) { return nodes[x].key < nodes[y].key; });
    std::uint64_t key = static_cast<std::uint64_t>(kind);
    for (const std::uint32_t member : members) key = combine(key, nodes[member].key);
    nodes.push_back({kind, key, kNone, std::move(members)});
    return static_cast<std::uint32_t>(nodes.size() - 1);
  }

  void turn(std::uint32_t&) {}
  bool can_join(std::uint32_t, std::uint32_t) const { return true; }
  bool parallel(std::uint32_t& p, std::uint32_t&& q) {
    p = join(p, q, Tree::Kind::parallel);
    return true;
  }
  void series(std::uint32_t& p, std::uint32_t&& q, NetId) { p = join(p, q, Tree::Kind::series); }
};

/// The same for trees that only differ in their gates.
std::uint64_t shape_of(const std::vector<Tree>& nodes, std::uint32_t node) {
  const Tree& t = nodes[node];
  if (t.kind == Tree::Kind::part) return 1;
  std::vector<std::uint64_t> shapes;
  for (const std::uint32_t member : t.members) shapes.push_back(shape_of(nodes, member));
  std::sort(shapes.begin(), shapes.end());
  std::uint64_t out = static_cast<std::uint64_t>(t.kind);
  for (const std::uint64_t x : shapes) out = combine(out, x);
  return out;
}

Trees::Root root_of(const Trees& trees, std::uint64_t label, NetId a, NetId b, std::uint32_t node) {
  Trees::Root root{label, a, b, node, shape_of(trees.nodes, node), kNone, false};
  std::vector<NetId> gates;
  for_each_part(trees, node, [&](std::uint32_t number) {
    const Part& part = trees.parts.list[number];
    root.wide = std::min(root.wide, part.extent.wide);
    root.repeats_gates = root.repeats_gates || part.extent.wide > 1 || part.extent.deep > 1;
    gates.push_back(part.gate);
  });
  std::sort(gates.begin(), gates.end());
  root.repeats_gates = root.repeats_gates || std::adjacent_find(gates.begin(), gates.end()) != gates.end();
  return root;
}

/// Calls f(node) for every stack between the ends of a branch: groups side by side are stacks of their own.
template <class F>
void for_each_stack(const std::vector<Tree>& nodes, std::uint32_t node, F&& f) {
  if (nodes[node].kind != Tree::Kind::parallel) return f(node);
  for (const std::uint32_t member : nodes[node].members) f(member);
}

/// For a reduction of which only the inner nets matter.
struct MergeAll {
  void turn(char&) {}
  bool parallel(char&, char&&) { return true; }
  bool can_join(char, char) const { return true; }
  void series(char&, char&&, NetId) {}
};

/// Adds the alternatives to the stacks of a circuit, see add_alternatives().
///
/// Everything around a net that could be inside of a stack, up to nets that cannot, is a region. What is left out in one
/// region does not matter for the others. So the choices are tried region by region, and every new stack is noted.
class Alternatives {
 public:
  Alternatives(const Cleaned& circuit, Trees& out)
      : circuit_(circuit), out_(out), is_used_(circuit.units.size(), 0), number_(circuit.nets.size(), kNone) {}

  void add_all() {
    find_inner_nets();
    const std::vector<Unit>& units = circuit_.units;
    if (std::any_of(units.begin(), units.end(), [](const Unit& u) { return u.idle; })) look_everywhere();
    add_single_ones();
    add_wide_ones();
    write_down();
  }

 private:
  struct Stack {
    std::vector<std::uint32_t> units;  // ascending
    std::uint64_t label, key;
    NetId a, b;  // a < b
  };
  using Units = std::vector<std::uint32_t>;

  /// Tries the choices region by region.
  void look_everywhere() {
    const std::vector<Unit>& units = circuit_.units;
    std::vector<char> has_idle(is_inner_.size(), 0);
    first_.assign(is_inner_.size() + 1, 0);
    for (const Unit& u : units) {
      for_each_pin(u, [&](NetId n, bool) {
        first_[n + 1] += is_inner_[n] != 0;
        has_idle[n] = has_idle[n] || u.idle;
      });
    }
    std::partial_sum(first_.begin(), first_.end(), first_.begin());
    at_.resize(first_.back());
    std::vector<std::uint32_t> next(first_.begin(), first_.end() - 1);
    for (std::uint32_t i = 0; i < units.size(); ++i) {
      for_each_pin(units[i], [&](NetId n, bool) {
        if (is_inner_[n]) at_[next[n]++] = i;
      });
    }
    for (NetId n = 0; n < is_inner_.size(); ++n) {
      if (has_idle[n] && first_[n + 1] - first_[n] > 1 && !is_used_[at_[first_[n]]]) look_around(n);
    }
  }

  /// Calls f(net, is_end) for every pin.
  template <class F>
  static void for_each_pin(const Unit& u, F&& f) {
    if (u.is_branch()) {
      f(u.a, true);
      f(u.b, true);
      if (u.gate != kNone) f(u.gate, false);
    }
    for (const Pin& p : u.pins) f(p.net, false);
  }

  /// A net can be inside of a stack if it is there among the devices that work, or if none of them is connected to it. If a
  /// stack leads back to where it begins, it has been cut at one net. That one counts, too.
  void find_inner_nets() {
    std::vector<char> fixed;
    for (const CleanNet& n : circuit_.nets) fixed.push_back(is_outside(n));
    std::vector<Branch<char>> branches;
    for (const Unit& u : circuit_.units) {
      if (u.idle) continue;
      for_each_pin(u, [&](NetId n, bool is_end) { fixed[n] = fixed[n] || !is_end; });
      if (u.is_branch()) branches.push_back({u.label, u.a, u.b, 0});
    }
    reduce(branches, fixed, MergeAll());
    std::vector<std::uint32_t> ends(fixed.size(), 0);  // that are left
    for (const Branch<char>& e : branches) {
      ++ends[e.a];
      ++ends[e.b];
    }
    for (NetId n = 0; n < fixed.size(); ++n) is_inner_.push_back(!fixed[n] && ends[n] < 2);
  }

  /// Tries the choices in the region around a net.
  void look_around(NetId start) {
    std::vector<NetId> nets{start};
    Units units;
    number_[start] = 0;
    for (std::size_t k = 0; k < nets.size(); ++k) {
      for (std::uint32_t i = first_[nets[k]]; i < first_[nets[k] + 1]; ++i) {
        if (is_used_[at_[i]]) continue;
        is_used_[at_[i]] = 1;
        units.push_back(at_[i]);
        for_each_pin(circuit_.units[at_[i]], [&](NetId n, bool) {
          if (is_inner_[n] && number_[n] == kNone) {
            number_[n] = 0;
            nets.push_back(n);
          }
        });
      }
    }
    for (const NetId n : nets) number_[n] = kNone;
    std::sort(units.begin(), units.end());
    Units idle;
    std::copy_if(units.begin(), units.end(), std::back_inserter(idle),
                 [&](std::uint32_t i) { return circuit_.units[i].idle; });

    std::set<Units> known;
    draw(units, {}, [&](const Stack& x, std::uint32_t) { known.insert(x.units); });  // what there is anyway
    const std::size_t before = found_.size();
    for (const Units& choice : choices(static_cast<std::uint32_t>(idle.size()), units.size())) {
      if (found_.size() - before >= kMostStacks) break;
      Units out, rest;
      for (const std::uint32_t k : choice) out.push_back(idle[k]);
      std::set_difference(units.begin(), units.end(), out.begin(), out.end(), std::back_inserter(rest));
      draw(rest, {}, [&](const Stack& x, std::uint32_t) {
        if (known.insert(x.units).second) found_.push_back(x);
      });
    }
  }

  /// Which of n devices are left out: all of them, one, all but one, two ... until that is every choice or too much work.
  static std::vector<Units> choices(std::uint32_t n, std::size_t size_of_region) {
    std::vector<Units> out;
    Units all(n);
    std::iota(all.begin(), all.end(), 0);
    double ways = 1;  // to choose `size` of them
    for (std::uint32_t size = 0; 2 * size <= n; ++size) {
      const bool is_half = 2 * size == n;
      const double more = is_half ? ways : 2 * ways;
      if (size > 0 && static_cast<double>(size_of_region) * (static_cast<double>(out.size()) + more) > kMostWork) break;
      Units few(size);
      std::iota(few.begin(), few.end(), 0);
      for (std::uint32_t i = 1; i > 0;) {
        if (!is_half) {
          out.emplace_back();
          std::set_difference(all.begin(), all.end(), few.begin(), few.end(), std::back_inserter(out.back()));
        }
        if (size > 0) out.push_back(few);
        i = size;  // the next one in lexicographic order
        while (i > 0 && few[i - 1] == n - size + i - 1) --i;
        if (i > 0) std::iota(few.begin() + (i - 1), few.end(), few[i - 1] + 1);
      }
      ways = ways * (n - size) / (size + 1);
    }
    return out;
  }

  /// Calls f(stack, node) for all stacks that these units form on their own. The tree is nodes_[node]. `ends` are nets that
  /// are not to be inside of a stack.
  template <class F>
  void draw(const Units& units, const std::vector<NetId>& ends, F&& f) {
    nodes_.clear();
    parts_ = Parts{{}, Groups(units.size()), {}};
    TreeRules rules{nodes_, parts_, [&](std::uint32_t k) { return circuit_.units[units[k]].behaviour; }};
    std::vector<NetId> nets;
    std::vector<char> fixed;
    std::vector<Branch<std::uint32_t>> branches;
    const auto number = [&](NetId n) {
      if (number_[n] == kNone) {
        number_[n] = static_cast<std::uint32_t>(nets.size());
        nets.push_back(n);
        fixed.push_back(!is_inner_[n]);
      }
      return number_[n];
    };
    for (const NetId n : ends) fixed[number(n)] = 1;
    for (std::uint32_t k = 0; k < units.size(); ++k) {
      const Unit& u = circuit_.units[units[k]];
      for_each_pin(u, [&](NetId n, bool is_end) {
        const std::uint32_t there = number(n);
        fixed[there] = fixed[there] || !is_end;
      });
      if (u.is_branch()) branches.push_back({u.label, number_[u.a], number_[u.b], rules.add({k, u.gate, u.size, u.extent})});
    }
    for (const NetId n : nets) number_[n] = kNone;
    reduce(branches, fixed, rules);
    for (const Branch<std::uint32_t>& e : branches) {
      for_each_stack(nodes_, e.body, [&](std::uint32_t node) {
        const auto [a, b] = std::minmax(nets[e.a], nets[e.b]);
        Stack x{{}, e.label, nodes_[node].key, a, b};
        for_each_part_of(node, [&](std::uint32_t part) {
          parts_.for_each_unit(part, [&](std::uint32_t k) { x.units.push_back(units[k]); });
        });
        std::sort(x.units.begin(), x.units.end());
        f(x, node);
      });
    }
  }
  template <class F>
  void for_each_part_of(std::uint32_t node, F&& f) const {
    if (nodes_[node].kind == Tree::Kind::part) return f(nodes_[node].part);
    for (const std::uint32_t member : nodes_[node].members) for_each_part_of(member, f);
  }

  /// Equal stacks side by side are drawn as one. The single ones have to be there, too, if some of the devices can also be
  /// in another stack, or if transistors that are the same in the drawing are longer in one stack than in the other.
  void add_single_ones() {
    std::vector<char> can_change(circuit_.units.size(), 0);
    for (const Stack& x : found_) {
      for (const std::uint32_t i : x.units) can_change[i] = 1;
    }
    for (const Trees::Root& r : out_.roots) {
      Units units;
      for_each_part(out_, r.node, [&](std::uint32_t part) {
        out_.parts.for_each_unit(part, [&](std::uint32_t i) { units.push_back(i); });
      });
      std::sort(units.begin(), units.end());
      const std::vector<Units> singles = split(units, r.a, r.b);
      if (singles.size() < 2) continue;
      bool is_needed = std::any_of(units.begin(), units.end(), [&](std::uint32_t i) { return can_change[i] != 0; });
      std::vector<std::uint32_t> first_lengths;
      const std::size_t before = found_.size();
      for (const Units& single : singles) {
        draw(single, {r.a, r.b}, [&](const Stack& x, std::uint32_t node) {
          found_.push_back(x);
          std::vector<std::uint32_t> lengths;
          for_each_part_of(node, [&](std::uint32_t part) { lengths.push_back(parts_.list[part].extent.deep); });
          if (first_lengths.empty()) first_lengths = lengths;
          is_needed = is_needed || lengths != first_lengths;
        });
      }
      if (!is_needed) found_.resize(before);
    }
  }

  /// Divides the units of a stack from a to b into those that belong together: they have inner nets in common.
  std::vector<Units> split(const Units& units, NetId a, NetId b) {
    std::vector<std::uint32_t> above(units.size());
    std::iota(above.begin(), above.end(), 0);
    const auto top = [&](std::uint32_t k) {
      while (above[k] != k) k = above[k] = above[above[k]];
      return k;
    };
    std::vector<NetId> nets;
    for (std::uint32_t k = 0; k < units.size(); ++k) {
      for (const NetId n : {circuit_.units[units[k]].a, circuit_.units[units[k]].b}) {
        if (n == a || n == b) continue;
        if (number_[n] == kNone) {
          number_[n] = k;
          nets.push_back(n);
        }
        above[top(k)] = top(number_[n]);
      }
    }
    for (const NetId n : nets) number_[n] = kNone;
    std::vector<Units> out;
    std::vector<std::uint32_t> place(units.size(), kNone);
    for (std::uint32_t k = 0; k < units.size(); ++k) {
      std::uint32_t& there = place[top(k)];
      if (there == kNone) {
        there = static_cast<std::uint32_t>(out.size());
        out.emplace_back();
      }
      out[there].push_back(units[k]);
    }
    return out;
  }

  /// Equal stacks side by side count as one. That is also done for those of different regions.
  void add_wide_ones() {
    using Place = std::tuple<NetId, NetId, std::uint64_t, std::uint64_t>;
    std::map<Place, std::vector<Stack>> by_place;
    const auto place_of = [](const Stack& x) { return Place{x.a, x.b, x.label, x.key}; };
    for (const Stack& x : found_) by_place[place_of(x)].push_back(x);
    const auto add_known = [&](const Stack& x, const auto& units_of) {
      const auto it = by_place.find(place_of(x));
      if (it == by_place.end()) return;
      it->second.push_back(x);
      units_of([&](std::uint32_t unit) { it->second.back().units.push_back(unit); });
    };
    for (const Trees::Root& r : out_.roots) {
      const auto [a, b] = std::minmax(r.a, r.b);
      add_known({{}, r.label, out_.nodes[r.node].key, a, b}, [&](const auto& add) {
        for_each_part(out_, r.node, [&](std::uint32_t part) { out_.parts.for_each_unit(part, add); });
      });
    }
    for (std::size_t part = out_.others; part < out_.parts.list.size(); ++part) {
      const std::uint32_t unit = out_.parts.list[part].unit;
      const Unit& u = circuit_.units[unit];
      if (!u.is_branch()) continue;
      const auto [a, b] = std::minmax(u.a, u.b);
      add_known({{}, u.label, TreeRules::key_of(kNone), a, b}, [&](const auto& add) { add(unit); });
    }
    for (auto& [place, stacks] : by_place) {
      std::stable_sort(stacks.begin(), stacks.end(), is_larger);
      Units all;
      std::size_t count = 0;
      for (Stack& x : stacks) {
        std::sort(x.units.begin(), x.units.end());
        Units both;
        std::set_union(all.begin(), all.end(), x.units.begin(), x.units.end(), std::back_inserter(both));
        if (both.size() < all.size() + x.units.size()) continue;
        all = std::move(both);
        ++count;
      }
      if (count < 2) continue;
      draw(all, {std::get<0>(place), std::get<1>(place)}, [&](const Stack& x, std::uint32_t) {
        if (x.units == all) found_.push_back(x);
      });
    }
  }
  static bool is_larger(const Stack& x, const Stack& y) { return x.units.size() > y.units.size(); }

  /// Adds the new stacks to the others, the largest ones first.
  void write_down() {
    std::stable_sort(found_.begin(), found_.end(), is_larger);
    std::vector<std::pair<std::size_t, std::uint32_t>> needs;  // unit or net inside, and who needs it
    for (std::uint32_t number = 0; number < found_.size(); ++number) {
      const Stack& x = found_[number];
      Trees::Alternative more;
      for (const std::uint32_t i : x.units) {
        needs.emplace_back(i, number);
        for (const NetId n : {circuit_.units[i].a, circuit_.units[i].b}) {
          if (n != x.a && n != x.b) more.inner.push_back(n);
        }
      }
      std::sort(more.inner.begin(), more.inner.end());
      more.inner.erase(std::unique(more.inner.begin(), more.inner.end()), more.inner.end());
      for (const NetId n : more.inner) needs.emplace_back(circuit_.units.size() + n, number);
      out_.alternatives.push_back(std::move(more));
      draw(x.units, {x.a, x.b}, [&](const Stack&, std::uint32_t node) {  // it is the only one
        out_.roots.push_back(root_of(out_, x.label, x.a, x.b, copy(x.units, node)));
      });
    }
    std::sort(needs.begin(), needs.end());
    for (std::size_t i = 0; i < needs.size();) {
      const std::size_t first = i;
      while (i < needs.size() && needs[i].first == needs[first].first) ++i;
      for (std::size_t x = first; x < i; ++x) {
        for (std::size_t y = x + 1; y < i; ++y) {
          const std::uint32_t one = needs[x].second, two = needs[y].second;
          if (needs[x].first >= circuit_.units.size() && are_side_by_side(found_[one], found_[two])) continue;
          out_.alternatives[one].rivals.push_back(two);
          out_.alternatives[two].rivals.push_back(one);
        }
      }
    }
    for (Trees::Alternative& x : out_.alternatives) {
      std::sort(x.rivals.begin(), x.rivals.end());
      x.rivals.erase(std::unique(x.rivals.begin(), x.rivals.end()), x.rivals.end());
    }
  }

  /// Can both stacks be there, although they have a net inside in common? That is so in (a + b)(a + b), which is a + b.
  bool are_side_by_side(const Stack& x, const Stack& y) {
    if (x.a != y.a || x.b != y.b) return false;
    Units both;
    std::set_union(x.units.begin(), x.units.end(), y.units.begin(), y.units.end(), std::back_inserter(both));
    int count = 0;
    draw(both, {x.a, x.b}, [&](const Stack& s, std::uint32_t) { count += s.units == x.units || s.units == y.units; });
    return count == 2;
  }

  /// Copies a tree of the last drawing to the others and returns its number there.
  std::uint32_t copy(const Units& units, std::uint32_t node) {
    Tree t = nodes_[node];
    if (t.kind == Tree::Kind::part) {
      Part part = parts_.list[t.part];
      part.unit = units[part.unit];
      out_.parts.shared.emplace_back();
      parts_.for_each_unit(t.part, [&](std::uint32_t k) { out_.parts.shared.back().push_back(units[k]); });
      t.part = static_cast<std::uint32_t>(out_.parts.list.size());
      out_.parts.list.push_back(part);
    }
    for (std::uint32_t& member : t.members) member = copy(units, member);
    out_.nodes.push_back(std::move(t));
    return static_cast<std::uint32_t>(out_.nodes.size() - 1);
  }

  static constexpr double kMostWork = 50000;       // devices to look at in one region, again and again
  static constexpr std::size_t kMostStacks = 200;  // in one region

  const Cleaned& circuit_;
  Trees& out_;
  std::vector<char> is_inner_;             // nets that could be inside of a stack
  std::vector<std::uint32_t> first_, at_;  // the units at such a net n are at_[first_[n]] .. at_[first_[n + 1] - 1]
  std::vector<char> is_used_;              // units that are in a region
  std::vector<Stack> found_;
  // The last drawing. Its units are numbers in the list that was drawn.
  std::vector<std::uint32_t> number_;  // scratch: of a net
  std::vector<Tree> nodes_;
  Parts parts_;
};

}  // namespace

Parts single_parts(const Cleaned& circuit) {
  Parts out{{}, Groups(circuit.units.size()), {}};
  for (std::uint32_t i = 0; i < circuit.units.size(); ++i) out.list.push_back(part_of(circuit, i));
  return out;
}

std::vector<std::uint32_t> devices_of(const Cleaned& circuit, const Parts& parts, std::uint32_t number) {
  std::vector<std::uint32_t> devices;
  parts.for_each_unit(number, [&](std::uint32_t unit) {
    circuit.merged.for_each(circuit.units[unit].device, [&](std::uint32_t d) { devices.push_back(d); });
  });
  std::sort(devices.begin(), devices.end());
  return devices;
}

DeviceGroup describe(const Cleaned& circuit, const Parts& parts, std::uint32_t number) {
  const Part& part = parts.list[number];
  const Unit& unit = circuit.units[part.unit];
  DeviceGroup out;
  out.type = unit.type != nullptr ? unit.type->name : circuit.source->devices[unit.device].type;
  for (const std::uint32_t d : devices_of(circuit, parts, number)) out.names.push_back(circuit.source->devices[d].name);
  if (part.gate != kNone) out.gate = circuit.net_name(part.gate);
  return out;
}

Chains find_chains(const Cleaned& circuit) {
  Chains out;
  out.parts.merged = Groups(circuit.units.size());
  std::vector<Branch<ChainBody>> branches;
  for (std::uint32_t i = 0; i < circuit.units.size(); ++i) {
    const Unit& u = circuit.units[i];
    if (u.behaviour == Behaviour::transistor) branches.push_back({u.label, u.a, u.b, {{part_of(circuit, i)}, {}}});
  }
  reduce(branches, visible_nets(circuit), ChainRules{out.parts.merged});
  for (auto& e : branches) {
    const auto first = static_cast<std::uint32_t>(out.parts.list.size());
    out.parts.list.insert(out.parts.list.end(), e.body.parts.begin(), e.body.parts.end());
    out.list.push_back({e.label, e.a, e.b, first, std::move(e.body.inner)});
  }
  out.others = add_others(circuit, out.parts);
  return out;
}

Trees find_trees(const Cleaned& circuit) {
  Trees out;
  out.parts.merged = Groups(circuit.units.size());
  std::vector<Branch<std::uint32_t>> branches;
  TreeRules rules{out.nodes, out.parts};
  for (std::uint32_t i = 0; i < circuit.units.size(); ++i) {
    const Unit& u = circuit.units[i];
    if (u.behaviour == Behaviour::transistor) branches.push_back({u.label, u.a, u.b, rules.add(part_of(circuit, i))});
  }
  reduce(branches, visible_nets(circuit), rules);
  out.others = add_others(circuit, out.parts);
  for (const Branch<std::uint32_t>& e : branches) {
    for_each_stack(out.nodes, e.body,
                   [&](std::uint32_t node) { out.roots.push_back(root_of(out, e.label, e.a, e.b, node)); });
  }
  return out;
}

void add_alternatives(const Cleaned& circuit, Trees& trees) { Alternatives(circuit, trees).add_all(); }

bool find_image(const Trees& from, const Trees::Root& stack, const std::function<NetId(std::uint32_t)>& gate,
                const Trees& to, const Trees::Root& other, std::vector<Image>& out) {
  out.clear();
  std::vector<std::uint32_t> origin;  // of the parts of the image
  for_each_part(from, stack.node, [&](std::uint32_t part) { origin.push_back(part); });
  std::vector<Tree> nodes;
  Parts parts{{}, Groups(origin.size()), {}};
  TreeRules rules{nodes, parts};
  const std::function<std::uint32_t(std::uint32_t)> build = [&](std::uint32_t node) {
    const Tree& t = from.nodes[node];
    if (t.kind == Tree::Kind::part) return rules.add({static_cast<std::uint32_t>(parts.list.size()), gate(t.part), 0, {}});
    std::uint32_t image = build(t.members.front());
    for (std::size_t i = 1; i < t.members.size(); ++i) image = rules.join(image, build(t.members[i]), t.kind);
    return image;
  };
  const std::function<bool(std::uint32_t, std::uint32_t)> compare = [&](std::uint32_t x, std::uint32_t y) {
    const Tree &a = nodes[x], &b = to.nodes[y];
    if (a.key != b.key || a.kind != b.kind || a.members.size() != b.members.size()) return false;
    if (a.kind == Tree::Kind::part) {
      const Part &here = parts.list[a.part], &there = to.parts.list[b.part];
      if (here.gate != there.gate || !there.extent.holds(here.extent)) return false;
      out.push_back({b.part, here.extent, {}});
      parts.for_each_unit(a.part, [&](std::uint32_t i) { out.back().from.push_back(origin[i]); });
      return true;
    }
    for (std::size_t i = 0; i < a.members.size(); ++i) {
      if (!compare(a.members[i], b.members[i])) return false;
    }
    return true;
  };
  return stack.label == other.label && compare(build(stack.node), other.node);
}

}  // namespace sgm
