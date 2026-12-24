// Series and parallel reduction of two-terminal branches.
#pragma once

#include <algorithm>
#include <cstdint>
#include <tuple>
#include <utility>
#include <vector>

#include "graph.h"

namespace sgm {

using NetId = std::uint32_t;

/// Something between two nets. What it consists of depends on the kind of reduction.
template <class Body>
struct Branch {
  std::uint64_t label;  ///< only branches with equal labels are merged
  NetId a, b;
  Body body;
};

/// Merges branches in parallel, and branches in series that meet at a net nothing else touches, until nothing changes.
///
/// `fixed` marks the nets that must survive. Rules decides what may be merged and how; branches are turned round first so
/// that parallel ones have the same ends a and b, and series ones run from p.a over p.b == q.a to q.b.
///     bool parallel(Body& p, Body&& q);              true if q was merged into p
///     bool can_join(const Body& p, const Body& q);   may these two be merged in series?
///     void series(Body& p, Body&& q, NetId middle);
///     void turn(Body& p);
///
/// Returns a mark for every net that has become the inside of a branch.
template <class Body, class Rules>
std::vector<char> reduce(std::vector<Branch<Body>>& branches, const std::vector<char>& fixed, Rules&& rules) {
  using Item = Branch<Body>;
  const auto turn = [&](Item& e) {
    std::swap(e.a, e.b);
    rules.turn(e.body);
  };
  std::vector<std::uint32_t> order, ends(fixed.size()), one(fixed.size()), two(fixed.size());
  std::vector<Item> kept;
  std::vector<char> gone, inner(fixed.size(), 0);
  for (bool changed = true; changed;) {
    changed = false;

    order.resize(branches.size());
    for (std::uint32_t i = 0; i < order.size(); ++i) order[i] = i;
    const auto key = [&](std::uint32_t i) {
      const Item& e = branches[i];
      return std::make_tuple(std::min(e.a, e.b), std::max(e.a, e.b), e.label);
    };
    std::sort(order.begin(), order.end(), [&](std::uint32_t x, std::uint32_t y) {
      const auto kx = key(x), ky = key(y);
      return kx != ky ? kx < ky : x < y;
    });
    kept.clear();
    for (std::size_t i = 0; i < order.size();) {
      const std::size_t group = kept.size();
      const auto k = key(order[i]);
      for (; i < order.size() && key(order[i]) == k; ++i) {
        Item& e = branches[order[i]];
        if (kept.size() > group && e.a != kept[group].a) turn(e);
        bool merged = false;
        for (std::size_t j = group; j < kept.size() && !merged; ++j) {
          merged = rules.parallel(kept[j].body, std::move(e.body));
        }
        if (merged) {
          changed = true;
        } else {
          kept.push_back(std::move(e));
        }
      }
    }
    branches.swap(kept);

    std::fill(ends.begin(), ends.end(), 0);
    for (std::uint32_t i = 0; i < branches.size(); ++i) {
      for (const NetId n : {branches[i].a, branches[i].b}) {
        (ends[n] == 0 ? one : two)[n] = i;
        ++ends[n];
      }
    }
    gone.assign(branches.size(), 0);
    std::vector<char> used(branches.size(), 0);  // at most one series merge per branch and round
    for (NetId n = 0; n < fixed.size(); ++n) {
      if (fixed[n] || ends[n] != 2) continue;
      Item &p = branches[one[n]], &q = branches[two[n]];
      if (&p == &q || used[one[n]] || used[two[n]] || p.label != q.label || !rules.can_join(p.body, q.body)) continue;
      if (p.b != n) turn(p);
      if (q.a != n) turn(q);
      if (p.a == q.b) continue;
      rules.series(p.body, std::move(q.body), n);
      inner[n] = 1;
      p.b = q.b;
      used[one[n]] = used[two[n]] = gone[two[n]] = 1;
      changed = true;
    }
    std::size_t out = 0;
    for (std::size_t i = 0; i < branches.size(); ++i) {
      if (gone[i]) continue;
      if (out != i) branches[out] = std::move(branches[i]);
      ++out;
    }
    branches.erase(branches.begin() + static_cast<std::ptrdiff_t>(out), branches.end());
  }
  return inner;
}

}  // namespace sgm
