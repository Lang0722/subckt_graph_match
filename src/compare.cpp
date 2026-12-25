#include "compare.h"

#include <algorithm>
#include <map>

#include "containment.h"
#include "hash.h"

namespace sgm {

Provable make_provable(Cleaned circuit, bool alternatives) {
  Provable p;
  p.circuit = std::move(circuit);
  p.units = single_parts(p.circuit);
  p.plain = proof_graph(p.circuit, p.units);
  p.folded = proof_graph(p.circuit, std::make_shared<const Trees>(find_trees(p.circuit)));
  if (!alternatives) return p;
  Trees trees = *p.folded.trees;
  add_alternatives(p.circuit, trees);
  if (!trees.alternatives.empty()) {
    p.with_alternatives = proof_graph(p.circuit, std::make_shared<const Trees>(std::move(trees)));
  }
  return p;
}

Prepared prepare(Cleaned circuit) {
  Prepared p{make_provable(std::move(circuit)), {}, {}, {}};
  p.chains = find_chains(p.circuit);
  p.views[0] = make_view(p.circuit, p.chains, Stacks::whole);
  p.views[1] = make_view(p.circuit, p.chains, Stacks::split);
  p.keys[0] = combine(1, Partition(p.plain.graph, p.plain.labels_without_supplies()).fingerprint());
  p.keys[1] = combine(2, Partition(p.folded.graph, p.folded.labels_without_supplies()).fingerprint());
  return p;
}

// -- proofs -----------------------------------------------------------------------------------------------------------

namespace {

const char* const kOtherStack = "at least one series stack has another order, or is split in another way";

/// Fills in how much the two circuits have in common.
void rate(Finding& out, const View& e, const View& c, const Alignment& map) {
  const Kept kept = count_kept(e, c, map);
  out.coverage = kept.all_e / e.total;
  out.purity = kept.all_c / c.total;
  out.score = 50 * (out.coverage + out.purity);
  out.shared = kept.outside;
  out.shared_c = kept.outside_c;
}

/// Which item of the view is this unit in?
std::vector<std::uint32_t> items_of_units(const Prepared& p, const View& view) {
  std::vector<std::uint32_t> out(p.circuit.units.size(), kNone);
  for (std::uint32_t i = 0; i < view.items.size(); ++i) {
    for (std::uint32_t k = view.items[i].parts; k < view.items[i].parts_end; ++k) {
      p.chains.parts.merged.for_each(p.chains.parts.list[k].unit, [&](std::uint32_t unit) { out[unit] = i; });
    }
  }
  return out;
}

/// The graph of the smaller circuit whose devices have these numbers. It is looked for as it is, so without alternatives.
const ProofGraph& graph_of_small(const Provable& p, Numbering numbering) {
  return numbering == Numbering::units ? p.plain : p.folded;
}
const ProofGraph& graph_of_big(const Provable& p, Numbering numbering) {
  return numbering == Numbering::alternatives ? *p.with_alternatives : graph_of_small(p, numbering);
}

/// A circuit inside a bigger one, as it was found: from nets and parts of the one to those of the other. Both can be in any
/// version. What they count for is measured in the usual ones.
class Inside {
 public:
  Inside(const Version& small, const Version& big, const Finding& found) : small_(small), big_(big) {
    const bool flip = found.verdict == Verdict::part_of;
    const auto in_order = [&](const auto& pair) { return flip ? std::pair(pair.second, pair.first) : pair; };
    const Cleaned &a = small.used.circuit, &b = big.used.circuit;
    const bool folded = found.numbering != Numbering::units;
    if (folded) trees_ = small.used.folded.trees.get();
    const Parts& parts_a = folded ? trees_->parts : small.used.units;
    const Parts& parts_b = folded ? graph_of_big(big.used, found.numbering).trees->parts : big.used.units;
    std::vector<std::uint32_t> number(b.source->nets.size(), kNone);
    for (std::uint32_t n = 0; n < big.usual.circuit.nets.size(); ++n) number[big.usual.circuit.nets[n].source] = n;
    nets_at_.resize(big.usual.circuit.nets.size());
    for (const auto& pair : found.nets) {
      const auto [x, y] = in_order(pair);
      if (const std::uint32_t q = number[b.nets[y].source]; q != kNone) nets_at_[q].push_back(x);
    }
    for (std::uint32_t q = 0; q < nets_at_.size(); ++q) {
      const auto fits = [&](NetId n) { return a.nets[n].role == big.usual.circuit.nets[q].role; };
      std::stable_partition(nets_at_[q].begin(), nets_at_[q].end(), fits);
    }
    number.assign(a.source->nets.size(), kNone);
    for (std::uint32_t n = 0; n < small.usual.circuit.nets.size(); ++n) number[small.usual.circuit.nets[n].source] = n;
    for (const CleanNet& n : a.nets) usual_net_.push_back(number[n.source]);

    const std::vector<std::uint32_t> unit_a = units_by_device(small.usual.circuit), unit_b = units_by_device(big.usual.circuit);
    for (const Unit& u : a.units) {
      usual_unit_.push_back(kNone);
      a.merged.for_each(u.device, [&](std::uint32_t d) {
        if (unit_a[d] != kNone) usual_unit_.back() = unit_a[d];
      });
    }
    std::vector<char> is_used(b.source->devices.size(), 0);
    units_at_.resize(big.usual.circuit.units.size());
    for (const auto& pair : found.parts) {
      const auto [x, y] = in_order(pair);
      std::vector<std::uint32_t> places;
      parts_b.for_each_unit(y, [&](std::uint32_t u) {
        b.merged.for_each(b.units[u].device, [&](std::uint32_t d) {
          is_used[d] = 1;
          if (unit_b[d] != kNone) places.push_back(unit_b[d]);
        });
      });
      std::sort(places.begin(), places.end());
      places.erase(std::unique(places.begin(), places.end()), places.end());
      parts_a.for_each_unit(x, [&](std::uint32_t unit) {
        for (const std::uint32_t there : places) units_at_[there].push_back(unit);
      });
    }
    for (const Unit& u : big.usual.circuit.units) {
      is_covered_.push_back(1);
      big.usual.circuit.merged.for_each(u.device, [&](std::uint32_t d) {
        if (!is_used[d]) is_covered_.back() = 0;
      });
    }
    stack_.assign(a.units.size(), kNone);
    for (std::uint32_t k = 0; folded && k < trees_->roots.size(); ++k) {
      for_each_in_stack(k, [&](std::uint32_t unit) { stack_[unit] = k; });
    }
  }

  /// What the smaller circuit (e) explains of the bigger one (c), counted transistor by transistor of the bigger one. That
  /// two of its nets are tied together there is not explained.
  Kept explained() const {
    const View &a = small_.usual.views[1], &b = big_.usual.views[1];
    const std::vector<std::uint32_t> item_a = items_of_units(small_.usual, a), item_b = items_of_units(big_.usual, b);
    std::vector<char> is_whole(b.items.size(), 1);  // all of its devices have a partner
    std::vector<std::vector<std::uint32_t>> units(b.items.size());
    for (std::uint32_t u = 0; u < item_b.size(); ++u) {
      if (!is_covered_[u]) is_whole[item_b[u]] = 0;
      units[item_b[u]].insert(units[item_b[u]].end(), units_at_[u].begin(), units_at_[u].end());
    }

    const std::vector<CleanNet>& nets = small_.used.circuit.nets;
    std::vector<Kept> on(nets.size());        // nets of the smaller circuit
    std::vector<Kept> inner(b.net_count());  // nets of the bigger one inside a stack, which can have another order here
    // Pins on these inner nets, with their weights in the bigger one. What they weigh in the smaller one depends on how many
    // of them belong to the same gate there. So they are sorted by net of the bigger one and gate of the smaller one.
    std::map<std::pair<std::uint32_t, std::uint32_t>, std::vector<std::pair<double, double>>> inside;
    for (std::uint32_t i = 0; i < b.items.size(); ++i) {
      if (!is_whole[i]) continue;
      for (std::uint32_t k = b.items[i].contacts; k < b.items[i].contacts_end; ++k) {
        const View::Contact& contact = b.contacts[k];
        const std::uint32_t label = b.slots[contact.slot].label;
        const std::vector<NetId>& here = nets_at_[b.nets[contact.net]];
        const auto is_here = [&](NetId n) { return std::find(here.begin(), here.end(), n) != here.end(); };
        std::vector<std::pair<NetId, double>> pins;  // of the smaller one, and their weights there
        for (const std::uint32_t unit : units[i]) {
          for_each_pin(small_.used.circuit.units[unit], [&](NetId n, std::uint32_t own_label) {
            if (own_label == label && is_here(n)) pins.emplace_back(n, weight_of(a, item_a, unit, n, label));
          });
        }
        for (std::size_t u = 0; u < units[i].size() && pins.empty() && label == kEnd; ++u) {
          const std::uint32_t stack = stack_[units[i][u]];
          if (stack == kNone) continue;
          for_each_in_stack(stack, [&](std::uint32_t unit) {  // it has another place there, but the end is here all the same
            for (const NetId n : {small_.used.circuit.units[unit].a, small_.used.circuit.units[unit].b}) {
              if (is_here(n)) pins.emplace_back(n, weight_of(a, item_a, unit, n, label));
            }
          });
        }
        const double count = contact.count;
        for (const auto& [n, weight] : pins) on[n].add_pins(count / static_cast<double>(pins.size()), weight, contact.weight);
        for (std::size_t u = 0; u < units[i].size() && pins.empty(); ++u) {
          inside[{contact.net, gate_of(a, item_a, units[i][u])}].emplace_back(
              count / static_cast<double>(units[i].size()), contact.weight);
        }
      }
    }
    for (const auto& [place, pins] : inside) {
      double all = 0;
      for (const auto& [count, weight] : pins) all += count;
      const double here = place.second == kNone ? 1 : std::min(1.0, weight_in_gate(all));
      for (const auto& [count, weight] : pins) inner[place.first].add_pins(count, here, weight);
    }
    Kept out;
    for (std::uint32_t q = 0; q < b.net_count(); ++q) {
      out.add_connections(b.role[q], b.role[q], inner[q]);
      for (const NetId n : nets_at_[b.nets[q]]) out.add_connections(nets[n].role, b.role[q], on[n]);
    }
    return out;
  }

  /// Which item is where. If several are in one place, only one of them counts.
  Alignment alignment(int view) const {
    const View &a = small_.usual.views[view], &b = big_.usual.views[view];
    std::vector<std::uint32_t> net(small_.usual.circuit.nets.size(), kNone);
    for (std::uint32_t q = 0; q < b.net_count(); ++q) {
      for (const NetId n : nets_at_[b.nets[q]]) {
        if (usual_net_[n] != kNone) net[usual_net_[n]] = q;
      }
    }
    Alignment map;
    for (const NetId n : a.nets) map.net.push_back(net[n]);
    map.item.assign(a.items.size(), kNone);
    const std::vector<std::uint32_t> item_a = items_of_units(small_.usual, a), item_b = items_of_units(big_.usual, b);
    for (std::uint32_t u = 0; u < item_b.size(); ++u) {
      const auto it = std::find_if(units_at_[u].begin(), units_at_[u].end(),
                                   [&](std::uint32_t unit) { return usual_unit_[unit] != kNone; });
      if (it != units_at_[u].end()) map.item[item_a[usual_unit_[*it]]] = item_b[u];
    }
    return map;
  }

 private:
  static std::vector<std::uint32_t> units_by_device(const Cleaned& c) {
    std::vector<std::uint32_t> out(c.source->devices.size(), kNone);
    for (std::uint32_t u = 0; u < c.units.size(); ++u) {
      c.merged.for_each(c.units[u].device, [&](std::uint32_t d) { out[d] = u; });
    }
    return out;
  }
  /// Calls f(unit) for all units of the smaller circuit in this stack.
  template <class F>
  void for_each_in_stack(std::uint32_t stack, F&& f) const {
    for_each_part(*trees_, trees_->roots[stack].node, [&](std::uint32_t part) { trees_->parts.for_each_unit(part, f); });
  }
  template <class F>
  static void for_each_pin(const Unit& u, F&& f) {
    if (u.is_branch()) {
      f(u.a, kEnd);
      f(u.b, kEnd);
      if (u.gate != kNone) f(u.gate, kGate);
    }
    for (const Pin& p : u.pins) f(p.net, p.label);
  }
  /// The ordinary gate of the smaller circuit that a unit belongs to, or kNone.
  std::uint32_t gate_of(const View& a, const std::vector<std::uint32_t>& items, std::uint32_t unit) const {
    return usual_unit_[unit] == kNone ? kNone : a.items[items[usual_unit_[unit]]].gate;
  }
  /// The weight of a pin of the smaller circuit in its usual version. 1 if it is not there.
  double weight_of(const View& a, const std::vector<std::uint32_t>& items, std::uint32_t unit, NetId net,
                   std::uint32_t label) const {
    if (usual_unit_[unit] == kNone) return 1;
    const View::Item& item = a.items[items[usual_unit_[unit]]];
    for (std::uint32_t k = item.contacts; k < item.contacts_end; ++k) {
      const View::Contact& c = a.contacts[k];
      if (a.nets[c.net] == usual_net_[net] && a.slots[c.slot].label == label) return c.weight;
    }
    return 1;
  }

  const Version &small_, &big_;
  // Nets and units of the smaller circuit, in the version used, by those of the bigger one in its usual version.
  // Nets with the same role come first.
  std::vector<std::vector<std::uint32_t>> nets_at_, units_at_;
  std::vector<char> is_covered_;                       // units of the bigger one: every device in it has a partner
  std::vector<std::uint32_t> usual_net_, usual_unit_;  // where the nets and units of the smaller one are in its usual version
  const Trees* trees_ = nullptr;                       // of the smaller one, if stacks were compared as a whole
  std::vector<std::uint32_t> stack_;                   // units of the smaller one -> which stack they are in, or kNone
};

/// The same for one circuit inside the other.
void rate_proof(Finding& out, const Version& small, const Version& big) {
  const bool flip = out.verdict == Verdict::part_of;
  const Inside inside(small, big, out);
  const Kept there = inside.explained();
  const double all = big.usual.views[1].total, share = all > 0 ? there.all_c / all : 0;
  // Devices that are merged in one of the circuits need not be merged in the other. So both are asked.
  const Kept here = count_kept(small.usual.views[1], big.usual.views[1], inside.alignment(1));
  out.shared = std::max(here.outside, there.outside);
  out.shared_c = flip ? std::max(here.outside_e, there.outside_e) : std::max(here.outside_c, there.outside_c);
  for (int v = 0; flip && v < 2; ++v) {  // see Scoring::finding()
    out.loops = std::max(out.loops, count_loops(small.usual.views[v], big.usual.views[v], inside.alignment(v)));
  }
  out.coverage = flip ? share : 1;
  out.purity = flip ? 1 : share;
  out.score = std::min(50 * (1 + share), 99.0);
}

/// Writes down a map from nodes of one graph to nodes of the other. `flip`: the map leads from candidate to example.
void set_maps(Finding& out, const ProofGraph& from, const ProofGraph& to, const std::vector<Node>& map, bool flip) {
  const auto in_order = [&](std::uint32_t x, std::uint32_t y) { return flip ? std::pair(y, x) : std::pair(x, y); };
  for (Node v = 0; v < from.nets; ++v) out.nets.push_back(in_order(from.means[v], to.means[map[v]]));
  const auto for_each_unit = [&](std::uint32_t part, auto&& f) {
    if (to.trees == nullptr) return f(part);  // every unit is a part
    to.trees->parts.for_each_unit(part, f);
  };
  std::vector<std::uint32_t> used;  // units
  for (const auto& [x, y] : paired_parts(from, to, map)) {
    out.parts.push_back(in_order(x, y));
    for_each_unit(y, [&](std::uint32_t unit) { used.push_back(unit); });
  }
  std::sort(used.begin(), used.end());
  for (Node v = to.nets; v < to.means.size(); ++v) {
    if (to.means[v] == kNone || to.is_alternative(v)) continue;
    bool is_used = false;
    for_each_unit(to.means[v], [&](std::uint32_t unit) {
      is_used = is_used || std::binary_search(used.begin(), used.end(), unit);
    });
    if (!is_used) (flip ? out.missing : out.extra).push_back(to.means[v]);
  }
  std::sort(out.nets.begin(), out.nets.end());
  std::sort(out.parts.begin(), out.parts.end());
}

}  // namespace

Answer prove_same(const Prepared& e, const Prepared& c, Finding& out, double effort) {
  const auto max_work = static_cast<std::size_t>(effort * kUsualWork);
  const auto without_supplies = [](const ProofGraph& p) {
    Graph g = p.graph;
    g.label = p.labels_without_supplies();
    return g;
  };
  std::vector<Node> map;
  bool gave_up = false;
  for (const bool supplies : {true, false}) {
    for (const bool folded : {false, true}) {
      const ProofGraph &a = folded ? e.folded : e.plain, &b = folded ? c.folded : c.plain;
      const Answer answer = supplies ? find_isomorphism(a.graph, b.graph, map, max_work)
                                     : find_isomorphism(without_supplies(a), without_supplies(b), map, max_work);
      gave_up = gave_up || answer == Answer::unknown;
      if (answer != Answer::yes) continue;
      out = Finding{};
      out.verdict = supplies && !folded ? Verdict::identical : Verdict::equivalent;
      out.numbering = folded ? Numbering::trees : Numbering::units;
      set_maps(out, a, b, map, false);
      out.coverage = out.purity = 1;
      out.score = 100;
      out.shared = out.shared_c = e.views[0].outside;
      if (folded) out.notes.push_back(kOtherStack);
      if (!supplies) {
        out.notes.push_back("supplies were not recognised in the same way on both sides: check the net map");
      }
      return Answer::yes;
    }
  }
  return gave_up ? Answer::unknown : Answer::no;
}

namespace {

struct Place {
  Freedom freedom;      ///< that it takes
  Numbering numbering;  ///< which graphs the map is for
  bool other_stacks;    ///< a stack has to be drawn in another way
  std::vector<Node> map;
};

/// The graphs in which a smaller circuit can be looked for in this one.
std::vector<Numbering> drawings(const Provable& big) {
  std::vector<Numbering> out{Numbering::units, Numbering::trees};
  if (big.with_alternatives) out.push_back(Numbering::alternatives);
  return out;
}

/// The signals that are on a net of their own in this place, by node. All others are tied to a supply or to each other.
std::vector<char> untied_signals(const ProofGraph& small, const ProofGraph& big, const std::vector<Node>& map) {
  std::vector<std::uint32_t> users(big.nets, 0);
  for (Node v = 0; v < small.nets; ++v) ++users[map[v]];
  std::vector<char> out;
  for (Node v = 0; v < small.nets; ++v) {
    out.push_back(small.role[v] == Role::signal && big.role[map[v]] == Role::signal && users[map[v]] == 1);
  }
  return out;
}

/// Looks for the small circuit in the big one, and for the cleanest copy of it if there are several. If its pins have to be
/// tied together, then there is one place for each drawing in which it can be found.
Answer find_places(const Provable& small, const Provable& big, double effort, std::vector<Place>& out) {
  std::vector<Node> map;
  const auto find = [&](Numbering numbering, const Freedom& freedom) {
    if (numbering == Numbering::alternatives && !freedom.taps) return Answer::no;  // then other devices are on inner nets
    const ProofGraph& target = graph_of_big(big, numbering);
    return find_inside(graph_of_small(small, numbering), target, freedom, map, InsideEffort::usual(target, effort));
  };
  // From a clean copy to one that is tied together, tapped and hidden in ordinary gates.
  std::vector<Freedom> steps;
  for (const bool gates : {false, true}) {
    for (const bool taps : {false, true}) {
      if (!taps) steps.push_back({false, false, false, gates});
      for (const bool any_supply : {false, true}) steps.push_back({true, taps, any_supply, gates});
    }
  }
  std::vector<Numbering> possible;
  bool gave_up = false;
  for (const Numbering numbering : drawings(big)) {
    const Answer answer = find(numbering, steps.back());
    if (answer != Answer::no) possible.push_back(numbering);
    gave_up = gave_up || answer == Answer::unknown;
  }
  for (const Freedom& freedom : steps) {
    for (const Numbering numbering : possible) {
      if ((!out.empty() && !freedom.ties) || find(numbering, freedom) != Answer::yes) continue;
      out.push_back({freedom, numbering, false, map});
      Place& place = out.back();
      // No pin is to be tied if there is a place where it need not be.
      const ProofGraph &a = graph_of_small(small, numbering), &b = graph_of_big(big, numbering);
      Freedom less = freedom;
      for (Node v = 0; v < a.nets && freedom.ties; ++v) {
        less.untied = untied_signals(a, b, place.map);
        if (a.role[v] != Role::signal || less.untied[v]) continue;
        less.untied[v] = 1;
        if (find(numbering, less) == Answer::yes) place.map = map;
      }
      place.other_stacks = numbering != Numbering::units &&
                           (possible[0] != Numbering::units || find(Numbering::units, freedom) == Answer::no);
    }
    if (!out.empty()) return Answer::yes;
  }
  return gave_up ? Answer::unknown : Answer::no;
}

/// Describes a place that was found. `flip`: the smaller one is the candidate.
Finding describe_place(const Place& place, const Version& small, const Version& big, bool flip) {
  const ProofGraph &a = graph_of_small(small.used, place.numbering), &b = graph_of_big(big.used, place.numbering);
  Finding out;
  out.verdict = flip ? Verdict::part_of : Verdict::contains;
  out.numbering = place.numbering;
  out.version_e = flip ? big.keep : small.keep;
  out.version_c = flip ? small.keep : big.keep;
  set_maps(out, a, b, place.map, flip);
  const std::vector<Part>& parts = b.trees == nullptr ? big.used.units.list : b.trees->parts.list;
  const auto is_idle = [&](std::uint32_t part) { return big.used.circuit.units[parts[part].unit].idle; };
  std::vector<std::uint32_t>& rest = flip ? out.missing : out.extra;
  rest.erase(std::remove_if(rest.begin(), rest.end(), is_idle), rest.end());
  rate_proof(out, small, big);
  out.loose = place.freedom.ties;

  std::vector<std::uint32_t> users(b.count, 0);
  std::vector<char> is_other(b.count, 0);  // devices that do something, and are not in this place
  for (const Node u : place.map) ++users[u];
  for (Node u = b.nets; u < b.count; ++u) is_other[u] = users[u] == 0 && !b.idle[u] && !b.is_alternative(u);
  for (const Node u : place.map) {
    for (auto [i, last] = b.rivals_of(u); i != last; ++i) is_other[*i] = 0;
  }
  for (Node v = 0; v < a.nets; ++v) {
    const Node u = place.map[v];
    const bool has_others = std::any_of(b.links_begin(u), b.links_end(u),
                                        [&](const ProofGraph::Link& i) { return is_other[i.to] != 0; });
    if (!a.open[v] && has_others) out.tapped.push_back(a.means[v]);
    if (a.open[v] && !has_others && !b.open[u] && users[u] == 1) out.unused.push_back(a.means[v]);
  }
  if (place.other_stacks) out.notes.push_back(kOtherStack);
  if (place.freedom.any_supply) out.notes.push_back("the shared part runs from a gated or local supply");
  return out;
}

/// Finds the place that explains the most of the bigger one.
Answer prove(const Version& small, const Version& big, bool flip, Finding& out, double effort) {
  std::vector<Place> places;
  const Answer answer = find_places(small.used, big.used, effort, places);
  for (std::size_t k = 0; k < places.size(); ++k) {
    Finding now = describe_place(places[k], small, big, flip);
    if (k == 0 || now.score > out.score + 1e-9) out = std::move(now);
  }
  return answer;
}

}  // namespace

Answer prove_contains(const Version& e, const Version& c, Finding& out, double effort) {
  return prove(e, c, false, out, effort);
}

bool is_inside_untied(const Version& e, const Version& c, double effort) {
  std::vector<Node> map;
  const std::vector<Numbering> all = drawings(c.used);
  return std::any_of(all.begin(), all.end(), [&](Numbering numbering) {
    const ProofGraph &pattern = graph_of_small(e.used, numbering), &target = graph_of_big(c.used, numbering);
    return find_inside(pattern, target, {false, true, true, true}, map, InsideEffort::usual(target, effort)) == Answer::yes;
  });
}

Answer prove_part_of(const Version& e, const Version& c, Finding& out, double effort) {
  return prove(c, e, true, out, effort);
}

Answer prove_inside(const Prepared& e, const Prepared& c, Finding& out, double effort) {
  const Version example{e, e, Keep::what_works}, candidate{c, c, Keep::what_works};
  const Answer contains = prove_contains(example, candidate, out, effort);
  if (contains == Answer::yes) return contains;
  const Answer part_of = prove_part_of(example, candidate, out, effort);
  return part_of == Answer::no ? contains : part_of;
}

// -- scoring ----------------------------------------------------------------------------------------------------------

namespace {

/// What a connection on the fair scale adds to the score.
double points(const View& e, const View& c) { return 50 / e.total + 50 / c.total; }

std::unique_ptr<Aligner> new_aligner(const View& e, const View& c) {
  return std::make_unique<Aligner>(e, c, fair_scale(e, c));
}

Limit best_of(const Limit& x, const Limit& y) {
  return {std::max(x.score, y.score), std::max(x.coverage, y.coverage), std::max(x.shared, y.shared)};
}

}  // namespace

Limit quick_limit(const Prepared& e, const Prepared& c) {
  Limit out;
  for (const int v : {0, 1}) {
    const View &a = e.views[v], &b = c.views[v];
    if (a.total <= 0 || b.total <= 0) continue;
    out = best_of(out, {points(a, b) * quick_bound(a, b, fair_scale(a, b)), quick_bound(a, b, kAsInE) / a.total,
                        quick_outside_bound(a, b)});
  }
  return out;
}

Scoring::Scoring(const Prepared& example, const Prepared& candidate) : e_(example), c_(candidate) {
  const bool stacks = !e_.views[0].sizes.stacks.empty() || !c_.views[0].sizes.stacks.empty();
  for (const int v : {0, 1}) {
    const View &a = e_.views[v], &b = c_.views[v];
    weight_[v] = 0;
    if (a.total <= 0 || b.total <= 0 || (v == 1 && !stacks)) continue;  // without stacks both views are the same
    weight_[v] = points(a, b);
    const auto most = [&](const Scale& scale) { return std::min(quick_bound(a, b, scale), close_bound(a, b, scale)); };
    limit_[v] = {weight_[v] * most(fair_scale(a, b)), most(kAsInE) / a.total,
                 std::min(quick_outside_bound(a, b), close_outside_bound(a, b))};
  }
}

Limit Scoring::limit() const { return best_of(limit_[0], limit_[1]); }

void Scoring::take_best(int v) {
  const double score = weight_[v] * aligner_[v]->best().kept;
  if (score <= score_) return;
  score_ = score;
  best_ = v;
}

void Scoring::search(int starts, int kicks) {
  for (const int v : {0, 1}) {
    if (limit_[v].score <= score_) continue;
    if (aligner_[v] == nullptr) aligner_[v] = new_aligner(e_.views[v], c_.views[v]);
    aligner_[v]->search(starts, kicks);
    take_best(v);
  }
}

bool Scoring::search_places(double share, int kicks) {
  constexpr std::size_t kMostStarts = 1000;
  constexpr double kNear = 0.2;  // what is closer to the goal than this is worth a harder search
  bool found = false;
  for (const int v : {0, 1}) {
    const double all = e_.views[v].total, least = share * all;
    if (weight_[v] == 0 || limit_[v].coverage < share) continue;
    if (aligner_[v] == nullptr) aligner_[v] = new_aligner(e_.views[v], c_.views[v]);
    if (!aligner_[v]->search_places(least, kMostStarts)) continue;
    const double kept = aligner_[v]->best().kept_e;
    if (kept < least && kept >= least - kNear * all) aligner_[v]->search(0, kicks);
    found = found || aligner_[v]->best().kept_e >= least;
    take_best(v);
  }
  return found;
}

namespace {

/// Two stacks whose transistors have been paired: do they come in the same order, seen from the same end?
bool have_same_order(const Chain& e, const Chain& c, const std::vector<NetId>& partner,
                     std::vector<std::pair<std::uint32_t, std::uint32_t>> pairs) {
  std::sort(pairs.begin(), pairs.end());
  const auto before = [](const auto& x, const auto& y) { return x.second < y.second; };
  const bool down = std::is_sorted(pairs.begin(), pairs.end(), before);
  const bool up = std::is_sorted(pairs.rbegin(), pairs.rend(), before);
  const bool straight = partner[e.a] == c.a || partner[e.b] == c.b, turned = partner[e.a] == c.b || partner[e.b] == c.a;
  return (down && (straight || !turned)) || (up && (turned || !straight));
}

/// The stack that begins with this part.
const Chain& chain_at(const Chains& chains, std::uint32_t part) {
  return *std::find_if(chains.list.begin(), chains.list.end(), [&](const Chain& c) { return c.first == part; });
}

}  // namespace

Finding Scoring::finding() const {
  Finding out;
  out.verdict = Verdict::similar;
  out.numbering = Numbering::chains;
  const Alignment& best = aligner_[best_]->best();
  const View &a = aligner_[best_]->example(), &b = aligner_[best_]->candidate();
  rate(out, a, b, best);
  out.score = std::min(out.score, 99.0);
  for (const int v : {0, 1}) {  // often both are about equally good, but only one of them keeps the gates together
    if (aligner_[v] == nullptr || aligner_[v]->best().kept <= 0) continue;
    out.loops = std::max(out.loops, count_loops(aligner_[v]->example(), aligner_[v]->candidate(), aligner_[v]->best()));
  }

  std::vector<NetId> partner(e_.circuit.nets.size(), kNone);  // net of the example -> net of the candidate
  for (std::size_t p = 0; p < best.net.size(); ++p) {
    if (best.net[p] == kNone) continue;
    partner[a.nets[p]] = b.nets[best.net[p]];
    out.nets.emplace_back(a.nets[p], b.nets[best.net[p]]);
  }
  std::vector<char> used(b.items.size(), 0);
  const auto &parts_e = e_.chains.parts.list, &parts_c = c_.chains.parts.list;
  bool other_order = best_ == 1 && aligner_[best_]->has_other_order();
  for (std::size_t i = 0; i < a.items.size(); ++i) {
    const View::Item& x = a.items[i];
    if (best.item[i] == kNone) {
      for (std::uint32_t k = x.parts; k < x.parts_end; ++k) out.missing.push_back(k);
      continue;
    }
    used[best.item[i]] = 1;
    const View::Item& y = b.items[best.item[i]];

    // Within a stack, transistors with the same gate belong together. What is left has its gate somewhere else.
    const auto first_pair = static_cast<std::ptrdiff_t>(out.parts.size());
    std::vector<std::uint32_t> left, right;
    for (std::uint32_t k = y.parts; k < y.parts_end; ++k) right.push_back(k);
    for (std::uint32_t k = x.parts; k < x.parts_end; ++k) {
      const NetId gate = parts_e[k].gate == kNone ? kNone : partner[parts_e[k].gate];
      const auto same =
          std::find_if(right.begin(), right.end(), [&](std::uint32_t r) { return parts_c[r].gate == gate; });
      if (same == right.end()) {
        left.push_back(k);
      } else {
        out.parts.emplace_back(k, *same);
        right.erase(same);
      }
    }
    for (std::size_t k = 0; k < std::max(left.size(), right.size()); ++k) {
      if (k >= right.size()) {
        out.missing.push_back(left[k]);
      } else if (k >= left.size()) {
        out.extra.push_back(right[k]);
      } else {
        out.parts.emplace_back(left[k], right[k]);
        const NetId gate = parts_e[left[k]].gate, other = parts_c[right[k]].gate;
        if (other != kNone) out.rewired.push_back({left[k], right[k], true, {partner[gate]}, {other}});
      }
    }
    if (x.parts_end - x.parts > 1 && y.parts_end - y.parts > 1) {
      other_order = other_order || !have_same_order(chain_at(e_.chains, x.parts), chain_at(c_.chains, y.parts), partner,
                                                    {out.parts.begin() + first_pair, out.parts.end()});
    }

    // The other pins, one group of interchangeable ones after the other.
    std::vector<NetId> want, have;
    bool differs = false;
    const auto collect = [](const View& v, const View::Item& item, std::uint32_t label, auto&& add) {
      for (std::uint32_t k = item.contacts; k < item.contacts_end; ++k) {
        const View::Contact& contact = v.contacts[k];
        for (std::uint32_t n = 0; n < contact.count && v.slots[contact.slot].label == label; ++n) add(contact.net);
      }
    };
    std::uint32_t last = kNone;
    for (std::uint32_t k = x.contacts; k < x.contacts_end; ++k) {
      const std::uint32_t label = a.slots[a.contacts[k].slot].label;
      if (label == last || label == kGate) continue;
      last = label;
      std::vector<NetId> w, h;
      collect(a, x, label, [&](std::uint32_t net) { w.push_back(partner[a.nets[net]]); });
      collect(b, y, label, [&](std::uint32_t net) { h.push_back(b.nets[net]); });
      std::sort(w.begin(), w.end());
      std::sort(h.begin(), h.end());
      differs = differs || w != h;
      want.insert(want.end(), w.begin(), w.end());
      have.insert(have.end(), h.begin(), h.end());
    }
    if (differs) out.rewired.push_back({x.parts, y.parts, false, std::move(want), std::move(have)});
  }
  for (std::size_t j = 0; j < b.items.size(); ++j) {
    if (used[j]) continue;
    for (std::uint32_t k = b.items[j].parts; k < b.items[j].parts_end; ++k) out.extra.push_back(k);
  }
  if (other_order) out.notes.push_back(kOtherStack);
  return out;
}

}  // namespace sgm
