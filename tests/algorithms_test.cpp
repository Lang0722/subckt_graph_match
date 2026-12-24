// The basic algorithms against trying everything on small random cases, and their speed on large ones.
#include <algorithm>
#include <chrono>
#include <functional>
#include <map>
#include <numeric>

#include "assign.h"
#include "check.h"
#include "circuits.h"
#include "containment.h"
#include "graph.h"
#include "isomorphism.h"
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

TEST("graphs: equal or not, and which nodes are interchangeable, as trying everything says") {
  Random random(2);
  int equal = 0, symmetric = 0;
  for (int test = 0; test < 20000; ++test) {
    const std::size_t n = 2 + random.below(5), kinds = 1 + random.below(2);
    std::vector<std::uint64_t> labels(n);
    for (std::uint64_t& label : labels) label = 7 + random.below(kinds);
    std::vector<Edge> edges;
    if (random.chance(0.5)) {
      edges.resize(random.below(2 * n + 1));
      for (Edge& e : edges) {
        e = {static_cast<Node>(random.below(n)), static_cast<Node>(random.below(n)), 1 + random.below(kinds)};
        if (e.a == e.b) e.b = (e.a + 1) % static_cast<Node>(n);
      }
    } else {  // any density, up to all edges
      const double density = random.share();
      for (Node a = 0; a < n; ++a) {
        for (Node b = a + 1; b < n; ++b) {
          if (random.chance(density)) edges.push_back({a, b, 1 + random.below(kinds)});
        }
      }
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
    const CanonicalOrder x = canonical_order(a), y = canonical_order(b);
    CHECK(x.hash.has_value() && y.hash.has_value());
    CHECK((x.hash == y.hash) == want, "canonical, test " + std::to_string(test));

    std::vector<Node> orbit = numbers(n);  // the smallest node that each one can take the place of
    map = numbers(n);
    do {
      if (!keeps_everything(a, a, map)) continue;
      for (Node v = 0; v < n; ++v) orbit[map[v]] = std::min(orbit[map[v]], v);
    } while (std::next_permutation(map.begin(), map.end()));
    CHECK(x.orbit == orbit, "symmetry, test " + std::to_string(test));
    symmetric += orbit != numbers(n);
  }
  CHECK(equal > 5000 && equal < 18000, std::to_string(equal));
  CHECK(symmetric > 5000 && symmetric < 18000, std::to_string(symmetric));
}

TEST("graphs: those that cannot be told apart by looking at neighbours") {
  struct Plain {
    std::vector<std::uint64_t> labels;
    std::vector<Edge> edges;
  };
  const auto together = [](const std::vector<Plain>& parts) {
    Plain out;
    for (const Plain& p : parts) {
      const auto first = static_cast<Node>(out.labels.size());
      out.labels.insert(out.labels.end(), p.labels.begin(), p.labels.end());
      for (const Edge& e : p.edges) out.edges.push_back({first + e.a, first + e.b, e.label});
    }
    return out;
  };
  const auto rings = [&](const std::vector<Node>& sizes) {
    std::vector<Plain> parts;
    for (const Node n : sizes) {
      Plain ring{std::vector<std::uint64_t>(n, 1), {}};
      for (Node v = 0; v < n; ++v) ring.edges.push_back({v, (v + 1) % n, 1});
      parts.push_back(std::move(ring));
    }
    return together(parts);
  };
  // Two graphs with 16 nodes in which every node has 6 neighbours, and any two nodes have 2 in common.
  Plain rook{std::vector<std::uint64_t>(16, 1), {}}, shrikhande = rook;
  for (Node a = 0; a < 16; ++a) {
    for (Node b = a + 1; b < 16; ++b) {
      const Node dx = (a % 4 + 4 - b % 4) % 4, dy = (a / 4 + 4 - b / 4) % 4;
      if (dx == 0 || dy == 0) rook.edges.push_back({a, b, 1});
      const bool straight = (dx == 0 && dy % 2 == 1) || (dy == 0 && dx % 2 == 1);
      if (straight || (dx == dy && dx % 2 == 1)) shrikhande.edges.push_back({a, b, 1});
    }
  }
  CHECK_EQUAL(rook.edges.size(), 48u);
  CHECK_EQUAL(shrikhande.edges.size(), 48u);
  // Cai, Fuerer and Immerman: a graph in place of every node of a cube. One twisted joint makes the difference.
  const auto cai = [](bool twisted) {
    Plain out;
    const auto end = [](Node corner, Node axis, Node bit) { return corner * 6 + axis * 2 + bit; };
    out.labels.assign(8 * 6, 2);
    for (Node corner = 0; corner < 8; ++corner) {
      for (Node pick = 0; pick < 8; ++pick) {
        const Node ones = (pick & 1) + (pick >> 1 & 1) + (pick >> 2 & 1);
        if (ones % 2 != (twisted && corner == 0 ? 1 : 0)) continue;
        for (Node axis = 0; axis < 3; ++axis) {
          out.edges.push_back({static_cast<Node>(out.labels.size()), end(corner, axis, pick >> axis & 1), 1});
        }
        out.labels.push_back(3);
      }
      for (Node axis = 0; axis < 3; ++axis) {
        for (const Node bit : {0u, 1u}) {
          if ((corner >> axis & 1) == 0) out.edges.push_back({end(corner, axis, bit), end(corner | 1u << axis, axis, bit), 1});
        }
      }
    }
    return out;
  };
  // A memory: a cell for every pair of a word line and a bit line, or with the cells of one bit line pair exchanged.
  const auto memory = [](Node rows, Node columns, bool irregular) {
    Plain out;
    out.labels.assign(rows + columns, 4);
    for (Node r = 0; r < rows; ++r) {
      for (Node c = 0; c < columns; ++c) {
        const auto cell = static_cast<Node>(out.labels.size());
        const Node line = irregular && r < 2 && c < 2 ? (r == 0 ? 0 : 1) : c;
        out.labels.push_back(5);
        out.edges.insert(out.edges.end(), {{cell, r, 1}, {cell, rows + line, 2}});
      }
    }
    return out;
  };

  const std::vector<std::pair<Plain, Plain>> pairs{
      {rings({3, 3}), rings({6})},
      {rings({3, 3, 5, 6, 6, 7, 7}), rings({3, 3, 3, 3, 5, 6, 7, 7})},
      {rings({4, 4, 4, 4, 4, 4, 4, 4, 5, 5, 5, 5, 9, 9, 9}), rings({4, 4, 4, 4, 4, 4, 5, 5, 5, 5, 8, 9, 9, 9})},
      {rook, shrikhande},
      {together({rook, rook, shrikhande, shrikhande, shrikhande}), together({rook, rook, rook, shrikhande, shrikhande})},
      {cai(false), cai(true)},
      {together({cai(false), cai(false), cai(true)}), together({cai(false), cai(true), cai(true)})},
      {memory(12, 9, false), memory(12, 9, true)}};
  Random random(3);
  std::vector<Node> map;
  for (std::size_t k = 0; k < pairs.size(); ++k) {
    std::optional<std::pair<std::uint64_t, std::uint64_t>> hash[2];
    std::vector<std::size_t> orbits[2];
    Graph first[2];
    for (const int side : {0, 1}) {
      const Plain& p = side == 0 ? pairs[k].first : pairs[k].second;
      for (int copy = 0; copy < 12; ++copy) {
        const std::string about = "pair " + std::to_string(k) + ", side " + std::to_string(side);
        const Graph g = make_graph(p.labels, p.edges, random_order(p.labels.size(), random));
        const CanonicalOrder found = canonical_order(g);
        std::map<Node, std::size_t> count;
        for (const Node v : found.orbit) ++count[v];
        std::vector<std::size_t> sizes;
        for (const auto& [node, times] : count) sizes.push_back(times);
        std::sort(sizes.begin(), sizes.end());
        CHECK(found.hash.has_value(), about);
        if (copy == 0) {
          first[side] = g;
          hash[side] = found.hash;
          orbits[side] = sizes;
          continue;
        }
        CHECK(found.hash == hash[side], about);
        CHECK(sizes == orbits[side], about);
        CHECK(find_isomorphism(first[side], g, map) == Answer::yes && keeps_everything(first[side], g, map), about);
      }
    }
    CHECK(hash[0] != hash[1], "pair " + std::to_string(k));
    if (first[0].size() == first[1].size()) {
      CHECK(find_isomorphism(first[0], first[1], map) == Answer::no, "pair " + std::to_string(k));
    }
  }
}

TEST("graphs: an effort limit is never taken for an answer") {
  // Without symmetry, and yet all nodes look the same: every node has to be tried.
  Random random(8);
  std::vector<std::vector<Node>> square(12, std::vector<Node>(12));
  for (Node r = 0; r < 12; ++r) {
    for (Node c = 0; c < 12; ++c) square[r][c] = (r + c) % 12;
  }
  for (int k = 0; k < 20000; ++k) {  // exchange two numbers wherever that leaves a Latin square
    const std::size_t r = random.below(12), s = random.below(12), c = random.below(12);
    const auto other = static_cast<std::size_t>(std::find(square[r].begin(), square[r].end(), square[s][c]) - square[r].begin());
    if (r == s || square[s][other] != square[r][c]) continue;
    std::swap(square[r][c], square[r][other]);
    std::swap(square[s][c], square[s][other]);
  }
  std::vector<Edge> edges;
  for (Node a = 0; a < 144; ++a) {
    for (Node b = a + 1; b < 144; ++b) {
      if (a / 12 == b / 12 || a % 12 == b % 12 || square[a / 12][a % 12] == square[b / 12][b % 12]) edges.push_back({a, b, 1});
    }
  }
  const std::vector<std::uint64_t> labels(144, 1);
  const Graph a = make_graph(labels, edges, numbers(144)), b = make_graph(labels, edges, random_order(144, random));
  const CanonicalOrder found = canonical_order(a, {}, 1'000'000);
  CHECK(!found.hash.has_value());
  std::vector<Node> order = found.order, map;
  std::sort(order.begin(), order.end());
  CHECK(order == numbers(144));
  CHECK(find_isomorphism(a, b, map, 1'000'000) == Answer::unknown);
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
      CHECK(find_inside(p, t, {false, false, any_supply, true}, map) == (want ? Answer::yes : Answer::no),
            "test " + std::to_string(test) + (any_supply ? " with any supply" : ""));
    }
  }
  CHECK(tests > 3000 && found > 1000 && found < 2 * tests - 1000,
        std::to_string(found) + " of " + std::to_string(2 * tests));
}
