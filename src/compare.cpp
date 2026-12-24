#include "compare.h"

#include <algorithm>

#include "containment.h"
#include "hash.h"

namespace sgm {

Provable make_provable(Cleaned circuit) {
  Provable p;
  p.circuit = std::move(circuit);
  p.units = single_parts(p.circuit);
  p.trees = find_trees(p.circuit);
  p.plain = proof_graph(p.circuit, p.units);
  p.folded = proof_graph(p.circuit, p.trees);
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
  out.coverage = kept.all / e.total;
  out.purity = kept.all / c.total;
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

const Parts& parts_of(const Provable& p, Numbering numbering) {
  return numbering == Numbering::trees ? p.trees.parts : p.units;
}

/// A circuit inside a bigger one, as it was found: from nets and parts of the one to those of the other. Both can be in any
/// version. What they count for is measured in the usual ones.
class Inside {
 public:
  Inside(const Version& small, const Version& big, const Finding& found) : small_(small), big_(big) {
    const bool flip = found.verdict == Verdict::part_of;
    const auto in_order = [&](const auto& pair) { return flip ? std::pair(pair.second, pair.first) : pair; };
    const Cleaned &a = small.used.circuit, &b = big.used.circuit;
    const Parts &parts_a = parts_of(small.used, found.numbering), &parts_b = parts_of(big.used, found.numbering);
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
      parts_b.merged.for_each(parts_b.list[y].unit, [&](std::uint32_t u) {
        b.merged.for_each(b.units[u].device, [&](std::uint32_t d) {
          is_used[d] = 1;
          if (unit_b[d] != kNone) places.push_back(unit_b[d]);
        });
      });
      std::sort(places.begin(), places.end());
      places.erase(std::unique(places.begin(), places.end()), places.end());
      parts_a.merged.for_each(parts_a.list[x].unit, [&](std::uint32_t unit) {
        for (const std::uint32_t there : places) units_at_[there].push_back(unit);
      });
    }
    for (const Unit& u : big.usual.circuit.units) {
      is_covered_.push_back(1);
      big.usual.circuit.merged.for_each(u.device, [&](std::uint32_t d) { is_covered_.back() &= is_used[d]; });
    }
  }

  /// What the smaller circuit explains of the bigger one, counted there, transistor by transistor. That two of its nets are
  /// tied together in the bigger one is not explained.
  struct Explained {
    double share = 0;  ///< of all connections of the bigger one
    Kept kept;         ///< e is the smaller circuit, c the bigger one
  };
  Explained explained() const {
    const View &a = small_.usual.views[1], &b = big_.usual.views[1];
    const std::vector<std::uint32_t> item_a = items_of_units(small_.usual, a), item_b = items_of_units(big_.usual, b);
    std::vector<char> is_whole(b.items.size(), 1);  // all of its devices have a partner
    std::vector<std::vector<std::uint32_t>> units(b.items.size());
    for (std::uint32_t u = 0; u < item_b.size(); ++u) {
      is_whole[item_b[u]] &= is_covered_[u];
      units[item_b[u]].insert(units[item_b[u]].end(), units_at_[u].begin(), units_at_[u].end());
    }

    struct Pins {
      double all = 0;  // as they count in the bigger one
      Kept kept;
      void add(double count, double in_small, double in_big) {
        all += count * in_big;
        kept.add_pins(count, in_small, in_big);
      }
    };
    const std::vector<CleanNet>& nets = small_.used.circuit.nets;
    std::vector<Pins> on(nets.size());        // nets of the smaller circuit
    std::vector<Pins> inner(b.net_count());  // nets of the bigger one inside a stack that has another order here
    for (std::uint32_t i = 0; i < b.items.size(); ++i) {
      if (!is_whole[i]) continue;
      for (std::uint32_t k = b.items[i].contacts; k < b.items[i].contacts_end; ++k) {
        const View::Contact& contact = b.contacts[k];
        const std::vector<NetId>& here = nets_at_[b.nets[contact.net]];
        std::vector<std::pair<NetId, double>> pins;  // of the smaller one, and their weights there
        for (const std::uint32_t unit : units[i]) {
          for_each_pin(small_.used.circuit.units[unit], [&](NetId n, std::uint32_t label) {
            if (label != b.slots[contact.slot].label || std::find(here.begin(), here.end(), n) == here.end()) return;
            pins.emplace_back(n, weight_of(a, item_a, unit, n, label));
          });
        }
        if (pins.empty() && !here.empty()) pins.emplace_back(here[0], contact.weight);
        for (const auto& [n, weight] : pins) {
          on[n].add(static_cast<double>(contact.count) / static_cast<double>(pins.size()), weight, contact.weight);
        }
        if (pins.empty()) inner[contact.net].add(contact.count, contact.weight, contact.weight);
      }
    }
    Explained out;
    for (std::uint32_t q = 0; q < b.net_count(); ++q) {
      const auto add = [&](Role role, const Pins& pins) {
        out.share += connections(role, b.role[q], pins.all);
        out.kept.add_connections(role, b.role[q], pins.kept);
      };
      add(b.role[q], inner[q]);
      for (const NetId n : nets_at_[b.nets[q]]) add(nets[n].role, on[n]);
    }
    out.share = b.total > 0 ? out.share / b.total : 0;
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
    Alignment map{0, {}, std::vector<std::uint32_t>(a.items.size(), kNone)};
    for (const NetId n : a.nets) map.net.push_back(net[n]);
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
  template <class F>
  static void for_each_pin(const Unit& u, F&& f) {
    if (u.is_branch()) {
      f(u.a, kEnd);
      f(u.b, kEnd);
      if (u.gate != kNone) f(u.gate, kGate);
    }
    for (const Pin& p : u.pins) f(p.net, p.label);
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
};

/// The same for one circuit inside the other.
void rate_proof(Finding& out, const Version& small, const Version& big) {
  const bool flip = out.verdict == Verdict::part_of;
  const Inside inside(small, big, out);
  const auto [share, there] = inside.explained();
  // Devices that are merged in one of the circuits need not be merged in the other. So both are asked.
  const Kept here = count_kept(small.usual.views[1], big.usual.views[1], inside.alignment(1));
  out.shared = std::max(here.outside, there.outside);
  if (!flip) out.shared_c = std::max(here.outside_c, there.outside_c);
  for (int v = 0; flip && v < 2; ++v) {  // see Scoring::finding()
    out.loops = std::max(out.loops, count_loops(small.usual.views[v], big.usual.views[v], inside.alignment(v)));
  }
  out.coverage = flip ? share : 1;
  out.purity = flip ? 1 : share;
  out.score = std::min(50 * (1 + share), 99.0);
}

/// Writes down a map from nodes of one graph to nodes of the other. `flip`: the map leads from candidate to example.
void set_maps(Finding& out, const ProofGraph& from, const ProofGraph& to, const std::vector<Node>& map, bool flip) {
  std::vector<char> used(to.graph.size(), 0);
  for (Node v = 0; v < map.size(); ++v) {
    used[map[v]] = 1;
    std::uint32_t x = from.means[v], y = to.means[map[v]];
    if (x == kNone) continue;
    if (flip) std::swap(x, y);
    if (v < from.nets) {
      out.nets.emplace_back(x, y);
    } else {
      out.parts.emplace_back(x, y);
    }
  }
  for (Node v = to.nets; v < to.graph.size(); ++v) {
    if (!used[v] && to.means[v] != kNone) (flip ? out.missing : out.extra).push_back(to.means[v]);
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
  Freedom freedom;    ///< that it takes
  bool folded;        ///< whether the map is one of the folded graphs
  bool other_stacks;  ///< it only exists there
  std::vector<Node> map;
};

/// Looks for the small circuit in the big one, and for the cleanest copy of it if there are several.
Answer find_place(const Provable& small, const Provable& big, double effort, Place& out) {
  const auto find = [&](bool folded, const Freedom& freedom) {
    const ProofGraph& target = folded ? big.folded : big.plain;
    return find_inside(folded ? small.folded : small.plain, target, freedom, out.map, InsideEffort::usual(target, effort));
  };
  // From a clean copy to one that is tied together, tapped and hidden in ordinary gates.
  std::vector<Freedom> steps;
  for (const bool gates : {false, true}) {
    for (const bool taps : {false, true}) {
      if (!taps) steps.push_back({false, false, false, gates});
      for (const bool any_supply : {false, true}) steps.push_back({true, taps, any_supply, gates});
    }
  }
  bool possible[2], gave_up = false;
  for (const bool folded : {false, true}) {
    const Answer answer = find(folded, steps.back());
    possible[folded] = answer != Answer::no;
    gave_up = gave_up || answer == Answer::unknown;
  }
  for (const Freedom& freedom : steps) {
    Answer as_drawn = possible[0] ? Answer::unknown : Answer::no;
    for (const bool folded : {false, true}) {
      if (!possible[folded]) continue;
      const Answer answer = find(folded, freedom);
      if (!folded) as_drawn = answer;
      if (answer != Answer::yes) continue;
      out.freedom = freedom;
      out.folded = folded;
      out.other_stacks = as_drawn == Answer::no;
      return Answer::yes;
    }
  }
  return gave_up ? Answer::unknown : Answer::no;
}

/// Describes a place that was found. `flip`: the smaller one is the candidate.
Finding describe_place(const Place& place, const Version& small, const Version& big, bool flip) {
  const ProofGraph& a = place.folded ? small.used.folded : small.used.plain;
  const ProofGraph& b = place.folded ? big.used.folded : big.used.plain;
  Finding out;
  out.verdict = flip ? Verdict::part_of : Verdict::contains;
  out.numbering = place.folded ? Numbering::trees : Numbering::units;
  out.version_e = flip ? big.keep : small.keep;
  out.version_c = flip ? small.keep : big.keep;
  set_maps(out, a, b, place.map, flip);
  const std::vector<Part>& parts = parts_of(big.used, out.numbering).list;
  const auto is_idle = [&](std::uint32_t part) { return big.used.circuit.units[parts[part].unit].idle; };
  std::vector<std::uint32_t>& rest = flip ? out.missing : out.extra;
  rest.erase(std::remove_if(rest.begin(), rest.end(), is_idle), rest.end());
  rate_proof(out, small, big);
  out.loose = place.freedom.ties;

  std::vector<std::uint32_t> users(b.graph.size(), 0);
  for (const Node u : place.map) ++users[u];
  for (Node v = 0; v < a.nets; ++v) {
    const Node u = place.map[v];
    const bool has_others = std::any_of(b.links_begin(u), b.links_end(u), [&](const ProofGraph::Link& i) {
      return users[i.to] == 0 && !b.idle[i.to];
    });
    if (!a.open[v] && has_others) out.tapped.push_back(a.means[v]);
    if (a.open[v] && !has_others && !b.open[u] && users[u] == 1) out.unused.push_back(a.means[v]);
  }
  if (place.other_stacks) out.notes.push_back(kOtherStack);
  if (place.freedom.any_supply) out.notes.push_back("the shared part runs from a gated or local supply");
  return out;
}

}  // namespace

Answer prove_contains(const Version& e, const Version& c, Finding& out, double effort) {
  Place place;
  const Answer answer = find_place(e.used, c.used, effort, place);
  if (answer == Answer::yes) out = describe_place(place, e, c, false);
  return answer;
}

bool is_inside_untied(const Version& e, const Version& c, double effort) {
  std::vector<Node> map;
  const auto find = [&](const ProofGraph& pattern, const ProofGraph& target) {
    return find_inside(pattern, target, {false, true, true, true}, map, InsideEffort::usual(target, effort)) == Answer::yes;
  };
  return find(e.used.plain, c.used.plain) || find(e.used.folded, c.used.folded);
}

Answer prove_part_of(const Version& e, const Version& c, Finding& out, double effort) {
  Place place;
  const Answer answer = find_place(c.used, e.used, effort, place);
  if (answer == Answer::yes) out = describe_place(place, c, e, true);
  return answer;
}

Answer prove_inside(const Prepared& e, const Prepared& c, Finding& out, double effort) {
  const Version example{e, e, Keep::what_works}, candidate{c, c, Keep::what_works};
  const Answer contains = prove_contains(example, candidate, out, effort);
  if (contains == Answer::yes) return contains;
  const Answer part_of = prove_part_of(example, candidate, out, effort);
  return part_of == Answer::no ? contains : part_of;
}

// -- scoring ----------------------------------------------------------------------------------------------------------

Limit quick_limit(const Prepared& e, const Prepared& c) {
  Limit out;
  for (const int v : {0, 1}) {
    const View &a = e.views[v], &b = c.views[v];
    if (a.total <= 0 || b.total <= 0) continue;
    const double kept = quick_bound(a, b);
    out.score = std::max(out.score, 50 * kept / a.total + 50 * kept / b.total);
    out.coverage = std::max(out.coverage, kept / a.total);
  }
  return out;
}

Scoring::Scoring(const Prepared& example, const Prepared& candidate) : e_(example), c_(candidate) {
  const bool stacks = !e_.views[0].inside.empty() || !c_.views[0].inside.empty();
  for (const int v : {0, 1}) {
    const View &a = e_.views[v], &b = c_.views[v];
    weight_[v] = bound_[v] = 0;
    if (a.total <= 0 || b.total <= 0 || (v == 1 && !stacks)) continue;  // without stacks both views are the same
    weight_[v] = 50 / a.total + 50 / b.total;
    bound_[v] = weight_[v] * std::min(quick_bound(a, b), close_bound(a, b));
  }
}

Limit Scoring::limit() const {
  Limit out;
  for (const int v : {0, 1}) {
    if (weight_[v] == 0) continue;
    out.score = std::max(out.score, bound_[v]);
    out.coverage = std::max(out.coverage, bound_[v] / weight_[v] / e_.views[v].total);
  }
  return out;
}

void Scoring::take_best(int v) {
  const double score = weight_[v] * aligner_[v]->best().kept;
  if (score <= score_) return;
  score_ = score;
  best_ = v;
}

void Scoring::search(int starts, int kicks) {
  for (const int v : {0, 1}) {
    if (bound_[v] <= score_) continue;
    if (aligner_[v] == nullptr) aligner_[v] = std::make_unique<Aligner>(e_.views[v], c_.views[v]);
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
    if (weight_[v] == 0 || bound_[v] < weight_[v] * least) continue;
    if (aligner_[v] == nullptr) aligner_[v] = std::make_unique<Aligner>(e_.views[v], c_.views[v]);
    if (!aligner_[v]->search_places(least, kMostStarts)) continue;
    const double kept = aligner_[v]->best().kept;
    if (kept < least && kept >= least - kNear * all) aligner_[v]->search(0, kicks);
    found = found || aligner_[v]->best().kept >= least;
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
