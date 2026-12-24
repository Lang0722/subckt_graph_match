#include "compare.h"

#include <algorithm>

#include "containment.h"
#include "hash.h"

namespace sgm {

Prepared prepare(Cleaned circuit) {
  Prepared p;
  p.circuit = std::move(circuit);
  p.units = single_parts(p.circuit);
  p.chains = find_chains(p.circuit);
  p.trees = find_trees(p.circuit);
  p.plain = proof_graph(p.circuit, p.units);
  p.folded = proof_graph(p.circuit, p.trees);
  p.views[0] = make_view(p.circuit, p.chains, Stacks::whole);
  p.views[1] = make_view(p.circuit, p.chains, Stacks::split);
  p.keys[0] = combine(1, Partition(p.plain.graph, p.plain.labels_without_supplies()).fingerprint());
  p.keys[1] = combine(2, Partition(p.folded.graph, p.folded.labels_without_supplies()).fingerprint());
  return p;
}

// -- proofs -----------------------------------------------------------------------------------------------------------

namespace {

const char* const kOtherOrder = "the order inside at least one series stack differs";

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

/// The same for one circuit inside the other. The map is proven.
void rate_proof(Finding& out, const Prepared& e, const Prepared& c) {
  const bool flip = out.verdict == Verdict::part_of;
  const Prepared &small = flip ? c : e, &big = flip ? e : c;
  const auto &parts_e = out.numbering == Numbering::trees ? e.trees.parts.list : e.units.list,
             &parts_c = out.numbering == Numbering::trees ? c.trees.parts.list : c.units.list;
  double share = -1;  // of the big one
  for (const int v : {0, 1}) {
    const View &a = small.views[v], &b = big.views[v];
    Alignment map{0, std::vector<std::uint32_t>(a.net_count(), kNone), std::vector<std::uint32_t>(a.items.size(), kNone)};
    std::vector<std::uint32_t> number(big.circuit.nets.size(), kNone), partner(small.circuit.nets.size(), kNone);
    for (std::uint32_t q = 0; q < b.net_count(); ++q) number[b.nets[q]] = q;
    for (const auto& [x, y] : out.nets) partner[flip ? y : x] = number[flip ? x : y];
    for (std::uint32_t p = 0; p < a.net_count(); ++p) map.net[p] = partner[a.nets[p]];
    const std::vector<std::uint32_t> item_e = items_of_units(e, e.views[v]), item_c = items_of_units(c, c.views[v]);
    for (const auto& [x, y] : out.parts) {
      const std::uint32_t i = item_e[parts_e[x].unit], j = item_c[parts_c[y].unit];
      map.item[flip ? j : i] = flip ? i : j;
    }
    const Kept kept = count_kept(a, b, map);
    const double now = b.total > 0 ? kept.all / b.total : 0;
    if (now <= share) continue;
    share = now;
    out.shared = kept.outside;
    out.shared_c = flip ? kept.outside_e : kept.outside_c;
    if (flip) out.loops = count_loops(a, b, map);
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

Answer prove_same(const Prepared& e, const Prepared& c, Finding& out) {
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
      const Answer answer = supplies ? find_isomorphism(a.graph, b.graph, map)
                                     : find_isomorphism(without_supplies(a), without_supplies(b), map);
      gave_up = gave_up || answer == Answer::unknown;
      if (answer != Answer::yes) continue;
      out = Finding{};
      out.verdict = supplies && !folded ? Verdict::identical : Verdict::equivalent;
      out.numbering = folded ? Numbering::trees : Numbering::units;
      set_maps(out, a, b, map, false);
      out.coverage = out.purity = 1;
      out.score = 100;
      out.shared = out.shared_c = e.views[0].outside;
      if (folded) out.notes.push_back(kOtherOrder);
      if (!supplies) {
        out.notes.push_back("supplies were not recognised in the same way on both sides: check the net map");
      }
      return Answer::yes;
    }
  }
  return gave_up ? Answer::unknown : Answer::no;
}

Answer prove_inside(const Prepared& e, const Prepared& c, Finding& out) {
  // From a clean copy to one that is tied together, tapped and hidden in ordinary gates.
  std::vector<Freedom> steps;
  for (const bool gates : {false, true}) {
    for (const bool taps : {false, true}) {
      if (!taps) steps.push_back({false, false, false, gates});
      for (const bool any_supply : {false, true}) steps.push_back({true, taps, any_supply, gates});
    }
  }
  std::vector<Node> map;
  bool gave_up = false;
  for (const bool flip : {false, true}) {  // example inside candidate, candidate inside example
    const Prepared &small = flip ? c : e, &big = flip ? e : c;
    bool possible[2];
    for (const bool folded : {false, true}) {
      const Answer answer =
          find_inside(folded ? small.folded : small.plain, folded ? big.folded : big.plain, steps.back(), map);
      possible[folded] = answer != Answer::no;
      gave_up = gave_up || answer == Answer::unknown;
    }
    for (const Freedom& freedom : steps) {
      Answer in_order = possible[0] ? Answer::unknown : Answer::no;
      for (const bool folded : {false, true}) {
        if (!possible[folded]) continue;
        const ProofGraph &a = folded ? small.folded : small.plain, &b = folded ? big.folded : big.plain;
        const Answer answer = find_inside(a, b, freedom, map);
        if (!folded) in_order = answer;
        if (answer != Answer::yes) continue;
        out = Finding{};
        out.verdict = flip ? Verdict::part_of : Verdict::contains;
        out.numbering = folded ? Numbering::trees : Numbering::units;
        set_maps(out, a, b, map, flip);
        rate_proof(out, e, c);
        out.loose = freedom.ties;
        for (Node v = 0; v < a.nets; ++v) {
          if (!a.open[v] && a.link_count(v) != b.link_count(map[v])) out.tapped.push_back(a.means[v]);
        }
        if (in_order == Answer::no) out.notes.push_back(kOtherOrder);
        if (freedom.any_supply) out.notes.push_back("the shared part runs from a gated or local supply");
        return Answer::yes;
      }
    }
  }
  return gave_up ? Answer::unknown : Answer::no;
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
  if (other_order) out.notes.push_back(kOtherOrder);
  return out;
}

}  // namespace sgm
