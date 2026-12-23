// The basic algorithms against trying everything on small random cases, and their speed on large ones.
#include <algorithm>
#include <chrono>
#include <functional>
#include <numeric>

#include "assign.h"
#include "check.h"
#include "circuits.h"
#include "graph.h"
#include "proof.h"

using check::Random;
using namespace sgm;

namespace {

struct Edge {
  Node a, b;
  std::uint64_t label;
};

/// The graph with node v renamed to place[v].
Graph make_graph(const std::vector<std::uint64_t>& labels, const std::vector<Edge>& edges, const std::vector<Node>& place) {
  std::vector<std::uint64_t> moved(labels.size());
  for (Node v = 0; v < labels.size(); ++v) moved[place[v]] = labels[v];
  GraphBuilder builder;
  for (const std::uint64_t label : moved) builder.node(label);
  for (const Edge& e : edges) builder.edge(place[e.a], place[e.b], e.label);
  return builder.build();
}

std::vector<Node> numbers(std::size_t n) {
  std::vector<Node> out(n);
  std::iota(out.begin(), out.end(), 0u);
  return out;
}

std::vector<Node> random_order(std::size_t n, Random& random) {
  std::vector<Node> out = numbers(n);
  random.shuffle(out);
  return out;
}

bool keeps_everything(const Graph& a, const Graph& b, const std::vector<Node>& map) {
  std::vector<char> used(b.size(), 0);
  for (Node v = 0; v < a.size(); ++v) {
    if (used[map[v]] || a.label[v] != b.label[map[v]] || a.degree(v) != b.degree(map[v])) return false;
    used[map[v]] = 1;
    for (const Graph::Arc* arc = a.begin(v); arc != a.end(v); ++arc) {
      const Graph::Arc* const other = b.find(map[v], map[arc->to]);
      if (other == nullptr || other->label != arc->label) return false;
    }
  }
  return true;
}

double seconds(const std::function<void()>& run) {
  const auto start = std::chrono::steady_clock::now();
  run();
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

}  // namespace

TEST("assignment: as good as trying everything") {
  Random random(1);
  Assignment solver;
  for (int test = 0; test < 30000; ++test) {
    const std::size_t rows = random.below(7), columns = 1 + random.below(6), steps = 1 + random.below(6);
    const double density = 0.25 + 0.75 * random.share();
    std::vector<double> weight(rows * columns, 0);
    for (double& w : weight) {
      if (random.chance(density)) w = static_cast<double>(1 + random.below(steps)) * (random.chance(0.5) ? 1 : 0.37);
    }
    solver.clear(columns);
    for (std::size_t r = 0; r < rows; ++r) {
      for (std::uint32_t c = 0; c < columns; ++c) {
        if (weight[r * columns + c] > 0) solver.entry(c, weight[r * columns + c]);
      }
      solver.end_row();
    }
    solver.solve();

    double got = 0;
    unsigned used = 0;
    for (std::size_t r = 0; r < rows; ++r) {
      const std::uint32_t c = solver.partner()[r];
      if (c == kNone) continue;
      CHECK(weight[r * columns + c] > 0 && (used >> c & 1) == 0);
      used |= 1u << c;
      got += weight[r * columns + c];
    }
    const std::function<double(std::size_t, unsigned)> best = [&](std::size_t r, unsigned taken) {
      if (r == rows) return 0.0;
      double value = best(r + 1, taken);
      for (std::size_t c = 0; c < columns; ++c) {
        if ((taken >> c & 1) == 0) value = std::max(value, weight[r * columns + c] + best(r + 1, taken | 1u << c));
      }
      return value;
    };
    CHECK(std::abs(got - best(0, 0)) < 1e-9, "test " + std::to_string(test));
  }
}

TEST("graphs: equal or not, as trying everything says") {
  Random random(2);
  int equal = 0;
  for (int test = 0; test < 20000; ++test) {
    const std::size_t n = 2 + random.below(5);
    std::vector<std::uint64_t> labels(n);
    for (std::uint64_t& label : labels) label = 7 + random.below(2);
    std::vector<Edge> edges(random.below(2 * n + 1));
    for (Edge& e : edges) {
      e = {static_cast<Node>(random.below(n)), static_cast<Node>(random.below(n)), 1 + random.below(2)};
      if (e.a == e.b) e.b = (e.a + 1) % static_cast<Node>(n);
    }
    const Graph a = make_graph(labels, edges, numbers(n));
    if (!edges.empty() && random.chance(0.5)) {  // change one edge
      Edge& e = edges[random.below(edges.size())];
      const auto to = static_cast<Node>(random.below(n));
      if (to != e.a) e.b = to;
    }
    const Graph b = make_graph(labels, edges, random_order(n, random));

    std::vector<Node> map = numbers(n);
    bool want = false;
    do want = keeps_everything(a, b, map);
    while (!want && std::next_permutation(map.begin(), map.end()));
    equal += want;

    const Answer got = find_isomorphism(a, b, map);
    CHECK(got == (want ? Answer::yes : Answer::no), "test " + std::to_string(test));
    if (got == Answer::yes) CHECK(keeps_everything(a, b, map));
    CHECK((canonical_order(a).hash == canonical_order(b).hash) == want, "canonical, test " + std::to_string(test));
  }
  CHECK(equal > 5000 && equal < 17000, std::to_string(equal));
}

TEST("graphs: regular ones, which cannot be told apart by counting neighbours") {
  // Two graphs with 16 nodes in which every node has 6 neighbours, and any two nodes have 2 in common.
  std::vector<Edge> rook, shrikhande;
  for (Node a = 0; a < 16; ++a) {
    for (Node b = a + 1; b < 16; ++b) {
      const Node dx = (a % 4 + 4 - b % 4) % 4, dy = (a / 4 + 4 - b / 4) % 4;
      if (dx == 0 || dy == 0) rook.push_back({a, b, 1});
      const bool straight = (dx == 0 && dy % 2 == 1) || (dy == 0 && dx % 2 == 1);
      if (straight || (dx == dy && dx % 2 == 1)) shrikhande.push_back({a, b, 1});
    }
  }
  CHECK_EQUAL(rook.size(), 48u);
  CHECK_EQUAL(shrikhande.size(), 48u);
  Random random(3);
  const std::vector<std::uint64_t> labels(16, 1);
  const Graph r = make_graph(labels, rook, numbers(16)), s = make_graph(labels, shrikhande, numbers(16));
  std::vector<Node> map;
  CHECK(find_isomorphism(r, s, map) == Answer::no);
  CHECK(canonical_order(r).hash != canonical_order(s).hash);
  for (int k = 0; k < 20; ++k) {
    const Graph r2 = make_graph(labels, rook, random_order(16, random)), s2 = make_graph(labels, shrikhande, random_order(16, random));
    CHECK(find_isomorphism(r, r2, map) == Answer::yes && keeps_everything(r, r2, map));
    CHECK(find_isomorphism(s, s2, map) == Answer::yes && keeps_everything(s, s2, map));
    CHECK(canonical_order(r2).hash != canonical_order(s2).hash);
  }
}

TEST("graphs: large ones with many equal parts take little time") {
  Random random(4);
  // 5000 equal slices that share three nets, and a chain in which every node has to be told from its neighbour
  std::vector<std::uint64_t> labels{1, 2, 3};
  std::vector<Edge> edges;
  const auto node = [&](std::uint64_t label) {
    labels.push_back(label);
    return static_cast<Node>(labels.size() - 1);
  };
  const auto inverter = [&](Node in, Node out) {
    for (const Node rail : {0u, 1u}) {
      const Node device = node(5 + rail);
      edges.insert(edges.end(), {{device, rail, 1}, {device, out, 1}, {device, in, 2}});
    }
  };
  for (int k = 0; k < 5000; ++k) {
    const Node q = node(0), qb = node(0), pass = node(6);
    inverter(q, qb);
    inverter(qb, q);
    edges.insert(edges.end(), {{pass, node(0), 1}, {pass, q, 1}, {pass, 2, 2}});
  }
  for (Node k = 0, in = 2; k < 5000; ++k) {
    const Node out = node(0);
    inverter(in, out);
    in = out;
  }
  const Graph a = make_graph(labels, edges, numbers(labels.size()));
  const Graph b = make_graph(labels, edges, random_order(labels.size(), random));
  std::vector<Node> map;
  CHECK(seconds([&] {
          CHECK(find_isomorphism(a, b, map) == Answer::yes);
          CHECK(canonical_order(a).hash == canonical_order(b).hash && canonical_order(a).hash.has_value());
        }) < 20);
  CHECK(keeps_everything(a, b, map));
}

TEST("graphs: one inside the other, as trying everything says") {
  Random random(5);
  const Options options;
  int found = 0, tests = 0;
  for (int test = 0; test < 6000; ++test) {
    // Random circuits of transistors and resistors on a few nets. The target often starts as a copy of the pattern.
    const auto random_devices = [&](CircuitBuilder& c, std::size_t count, std::size_t nets) {
      const auto net = [&] { return "n" + std::to_string(random.below(nets)); };
      for (std::size_t k = 0; k < count; ++k) {
        if (random.chance(0.6)) {
          c.device(random.chance(0.5) ? "nmos" : "pmos", "m", {net(), net(), net()});
        } else {
          c.device("nand", "x", {net(), net()});
        }
      }
    };
    std::vector<Circuit> pair;
    const std::uint64_t seed = random.bits();
    for (const bool target : {false, true}) {
      Random again(seed);
      std::swap(random, again);
      CircuitBuilder c("c");
      for (std::size_t n = 0; n < 3; ++n) {
        if (random.chance(0.5)) c.port("n" + std::to_string(n), random.chance(0.2) ? Role::power : Role::signal);
      }
      random_devices(c, 2, 4);
      std::swap(random, again);
      if (target) random_devices(c, random.below(2), 5);
      Circuit built = c.build();
      if (target && random.chance(0.3)) built.devices[0].pins[random.below(2)] = 0;
      pair.push_back(check::shuffled(built, random));
    }
    Cleaned cleaned[2];
    ProofGraph graphs[2];
    for (const int k : {0, 1}) {
      Options keep = options;
      keep.keep_dummies = true;
      cleaned[k] = clean_up(pair[static_cast<std::size_t>(k)], keep);
      graphs[k] = proof_graph(cleaned[k], single_parts(cleaned[k]), true);
    }
    const ProofGraph &p = graphs[0], &t = graphs[1];
    if (p.graph.size() > t.graph.size() || t.graph.size() > 9) continue;
    ++tests;
    for (const bool any_supply : {false, true}) {
      std::vector<Node> map(p.graph.size(), kNone);
      std::vector<char> used(t.graph.size(), 0);
      const std::function<bool(Node)> place = [&](Node v) {
        if (v == p.graph.size()) return true;
        const bool net = v < p.nets;
        for (Node u = 0; u < t.graph.size(); ++u) {
          if (used[u] || net != (u < t.nets)) continue;
          if (net) {
            const bool local_supply = any_supply && p.role[v] != Role::signal && t.role[u] == Role::signal;
            if (p.role[v] != t.role[u] && !local_supply) continue;
            if (!p.open[v] && p.graph.degree(v) != t.graph.degree(u)) continue;
          } else if (p.graph.label[v] != t.graph.label[u] || p.graph.degree(v) != t.graph.degree(u)) {
            continue;
          }
          bool fits = true;
          for (const Graph::Arc* arc = p.graph.begin(v); arc != p.graph.end(v) && fits; ++arc) {
            if (map[arc->to] == kNone) continue;
            const Graph::Arc* const edge = t.graph.find(u, map[arc->to]);
            fits = edge != nullptr && edge->label == arc->label;
          }
          if (!fits) continue;
          map[v] = u;
          used[u] = 1;
          if (place(v + 1)) return true;
          map[v] = kNone;
          used[u] = 0;
        }
        return false;
      };
      const bool want = place(0);
      found += want;
      CHECK(find_inside(p, t, any_supply, map) == (want ? Answer::yes : Answer::no),
            "test " + std::to_string(test) + (any_supply ? " with any supply" : ""));
    }
  }
  CHECK(tests > 3000 && found > 1000 && found < 2 * tests - 1000,
        std::to_string(found) + " of " + std::to_string(2 * tests));
}
