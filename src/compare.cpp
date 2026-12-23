#include "compare.h"

#include <algorithm>

#include "hash.h"

namespace sgm {

Prepared prepare(Cleaned circuit) {
  Prepared p;
  p.circuit = std::move(circuit);
  p.units = single_parts(p.circuit);
  p.chains = find_chains(p.circuit);
  p.trees = find_trees(p.circuit);
  for (const int supplies : {0, 1}) {
    p.plain[supplies] = proof_graph(p.circuit, p.units, supplies != 0);
    p.folded[supplies] = proof_graph(p.circuit, p.trees, supplies != 0);
  }
  p.views[0] = make_view(p.circuit, p.chains, Stacks::whole);
  p.views[1] = make_view(p.circuit, p.chains, Stacks::split);
  p.keys[0] = combine(1, Partition(p.plain[0].graph).fingerprint());
  p.keys[1] = combine(2, Partition(p.folded[0].graph).fingerprint());
  return p;
}

// -- proofs -----------------------------------------------------------------------------------------------------------

namespace {

void set_shares(Finding& out, double kept, const Prepared& e, const Prepared& c) {
  out.shared = kept;
  out.coverage = kept / e.views[0].total;
  out.purity = kept / c.views[0].total;
  out.score = 50 * (out.coverage + out.purity);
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

bool prove_same(const Prepared& e, const Prepared& c, Finding& out) {
  std::vector<Node> map;
  for (const int supplies : {1, 0}) {
    for (const bool folded : {false, true}) {
      const ProofGraph& a = (folded ? e.folded : e.plain)[supplies];
      const ProofGraph& b = (folded ? c.folded : c.plain)[supplies];
      if (find_isomorphism(a.graph, b.graph, map) != Answer::yes) continue;
      out = Finding{};
      out.verdict = supplies != 0 && !folded ? Verdict::identical : Verdict::equivalent;
      out.numbering = folded ? Numbering::trees : Numbering::units;
      set_maps(out, a, b, map, false);
      out.coverage = out.purity = 1;
      out.score = 100;
      out.shared = e.views[0].total;
      if (folded) out.notes.push_back("the order inside at least one series stack differs");
      if (supplies == 0) {
        out.notes.push_back("supplies were not recognised in the same way on both sides: check the net map");
      }
      return true;
    }
  }
  return false;
}

Answer prove_inside(const Prepared& e, const Prepared& c, Finding& out) {
  std::vector<Node> map;
  bool gave_up = false;
  for (const bool flip : {false, true}) {  // example inside candidate, candidate inside example
    const Prepared &small = flip ? c : e, &big = flip ? e : c;
    if (small.views[0].items.size() < 2) continue;
    for (const bool any_supply : {false, true}) {
      for (const bool folded : {false, true}) {
        const ProofGraph& a = (folded ? small.folded : small.plain)[1];
        const ProofGraph& b = (folded ? big.folded : big.plain)[1];
        const Answer answer = find_inside(a, b, any_supply, map);
        gave_up = gave_up || answer == Answer::unknown;
        if (answer != Answer::yes) continue;
        out = Finding{};
        out.verdict = flip ? Verdict::part_of : Verdict::contains;
        out.numbering = folded ? Numbering::trees : Numbering::units;
        set_maps(out, a, b, map, flip);
        set_shares(out, std::min(e.views[0].total, c.views[0].total), e, c);
        out.score = std::min(out.score, 99.0);
        if (any_supply) out.notes.push_back("the shared part runs from a gated or local supply");
        return Answer::yes;
      }
    }
  }
  return gave_up ? Answer::unknown : Answer::no;
}

// -- scoring ----------------------------------------------------------------------------------------------------------

double quick_score_bound(const Prepared& e, const Prepared& c) {
  double bound = 0;
  for (const int v : {0, 1}) {
    const View &a = e.views[v], &b = c.views[v];
    if (a.total > 0 && b.total > 0) bound = std::max(bound, (50 / a.total + 50 / b.total) * quick_bound(a, b));
  }
  return bound;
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

void Scoring::search(int starts, int kicks) {
  for (const int v : {0, 1}) {
    if (bound_[v] <= score_) continue;
    if (aligner_[v] == nullptr) aligner_[v] = std::make_unique<Aligner>(e_.views[v], c_.views[v]);
    aligner_[v]->search(starts, kicks);
    const double score = weight_[v] * aligner_[v]->best().kept;
    if (score > score_) {
      score_ = score;
      best_ = v;
    }
  }
}

Finding Scoring::finding() const {
  Finding out;
  out.verdict = Verdict::similar;
  out.numbering = Numbering::chains;
  const Alignment& best = aligner_[best_]->best();
  const View &a = e_.views[best_], &b = c_.views[best_];
  out.shared = best.kept;
  out.coverage = best.kept / a.total;
  out.purity = best.kept / b.total;
  out.score = std::min(score_, 99.0);

  std::vector<NetId> partner(e_.circuit.nets.size(), kNone);  // net of the example -> net of the candidate
  for (std::size_t p = 0; p < best.net.size(); ++p) {
    if (best.net[p] == kNone) continue;
    partner[a.nets[p]] = b.nets[best.net[p]];
    out.nets.emplace_back(a.nets[p], b.nets[best.net[p]]);
  }
  std::vector<char> used(b.items.size(), 0);
  const auto &parts_e = e_.chains.parts.list, &parts_c = c_.chains.parts.list;
  for (std::size_t i = 0; i < a.items.size(); ++i) {
    const View::Item& x = a.items[i];
    if (best.item[i] == kNone) {
      for (std::uint32_t k = x.parts; k < x.parts_end; ++k) out.missing.push_back(k);
      continue;
    }
    used[best.item[i]] = 1;
    const View::Item& y = b.items[best.item[i]];

    // Within a stack, transistors with the same gate belong together. What is left has its gate somewhere else.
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
  return out;
}

}  // namespace sgm
