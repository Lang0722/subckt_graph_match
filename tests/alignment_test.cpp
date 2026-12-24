// The search for the best alignment: is its result true, how close does it come to the best one, and do the bounds that
// let the matcher skip pairs really hold?
#include <algorithm>
#include <functional>

#include "check.h"
#include "circuits.h"
#include "compare.h"

using check::Random;
using namespace sgm;

namespace {

/// What a map of the items keeps, counted straight from the definition in view.h.
struct Common {
  double inside = 0;          ///< stacks
  std::vector<double> nets;  ///< [p * nets of c + q] connections, if net p of e is net q of c
};
Common in_common(const View& e, const View& c, const std::vector<std::uint32_t>& item) {
  const std::size_t width = c.net_count();
  Common out{0, std::vector<double>(e.net_count() * width, 0)};
  for (std::size_t i = 0; i < item.size(); ++i) {
    if (item[i] == kNone) continue;
    const View::Item &x = e.items[i], &y = c.items[item[i]];
    CHECK(e.kinds[x.kind] == c.kinds[y.kind]);
    out.inside += std::min(x.inside, y.inside);
    for (std::uint32_t k = x.contacts; k < x.contacts_end; ++k) {
      for (std::uint32_t l = y.contacts; l < y.contacts_end; ++l) {
        const View::Contact &p = e.contacts[k], &q = c.contacts[l];
        if (e.slots[p.slot].label != c.slots[q.slot].label) continue;
        out.nets[p.net * width + q.net] += std::min(p.count, q.count) * std::min(p.weight, q.weight);
      }
    }
  }
  for (std::size_t p = 0; p < e.net_count(); ++p) {
    for (std::size_t q = 0; q < width; ++q) out.nets[p * width + q] = connections(e.role[p], c.role[q], out.nets[p * width + q]);
  }
  return out;
}

double kept(const View& e, const View& c, const std::vector<std::uint32_t>& net, const std::vector<std::uint32_t>& item) {
  const Common common = in_common(e, c, item);
  double sum = common.inside;
  for (std::size_t p = 0; p < net.size(); ++p) {
    if (net[p] != kNone) sum += common.nets[p * c.net_count() + net[p]];
  }
  return sum;
}

/// Calls f(map) for every one-to-one map from 0 .. n-1 to 0 .. m-1 in which some may stay alone.
void for_each_map(std::size_t n, std::size_t m, const std::function<bool(std::size_t, std::size_t)>& allowed,
                  const std::function<void(const std::vector<std::uint32_t>&)>& f) {
  std::vector<std::uint32_t> map(n, kNone);
  std::vector<char> used(m, 0);
  const std::function<void(std::size_t)> place = [&](std::size_t i) {
    if (i == n) return f(map);
    place(i + 1);
    for (std::uint32_t j = 0; j < m; ++j) {
      if (used[j] || !allowed(i, j)) continue;
      used[j] = 1;
      map[i] = j;
      place(i + 1);
      map[i] = kNone;
      used[j] = 0;
    }
  };
  place(0);
}

/// Tries every map of the items. For each of them, the best map of the nets follows from the best ones for fewer nets.
double best_possible(const View& e, const View& c) {
  double best = 0;
  const std::size_t width = c.net_count(), sets = std::size_t{1} << width;
  std::vector<double> with;  // the best so far with this set of nets of c in use
  for_each_map(e.items.size(), c.items.size(),
               [&](std::size_t i, std::size_t j) { return e.kinds[e.items[i].kind] == c.kinds[c.items[j].kind]; },
               [&](const std::vector<std::uint32_t>& map) {
                 const Common common = in_common(e, c, map);
                 with.assign(sets, 0);
                 for (std::size_t p = 0; p < e.net_count(); ++p) {
                   for (std::size_t set = sets; set-- > 0;) {
                     for (std::size_t q = 0; q < width; ++q) {
                       const double sum = common.nets[p * width + q];
                       if ((set >> q & 1) != 0 && sum > 0) with[set] = std::max(with[set], with[set ^ std::size_t{1} << q] + sum);
                     }
                   }
                 }
                 best = std::max(best, common.inside + with[sets - 1]);
               });
  return best;
}

/// The same circuit with the gates of the transistors in each series in every possible order.
std::vector<Circuit> all_drawings(const Circuit& circuit, const Options& options) {
  const Cleaned clean = clean_up(circuit, options);
  const Chains chains = find_chains(clean);
  std::vector<Circuit> out{circuit};
  for (const Chain& chain : chains.list) {
    std::vector<std::vector<std::uint32_t>> devices;  // of each transistor, with all its fingers
    std::vector<std::uint32_t> gates;
    for (std::uint32_t k = 0; k <= chain.inner.size(); ++k) {
      devices.push_back(devices_of(clean, chains.parts, chain.first + k));
      gates.push_back(clean.nets[chains.parts.list[chain.first + k].gate].source);
    }
    std::sort(gates.begin(), gates.end());
    std::vector<Circuit> more;
    do {
      for (Circuit c : out) {
        for (std::size_t k = 0; k < devices.size(); ++k) {
          for (const std::uint32_t d : devices[k]) c.devices[d].pins[1] = gates[k];
        }
        more.push_back(std::move(c));
      }
    } while (std::next_permutation(gates.begin(), gates.end()));
    out = std::move(more);
  }
  return out;
}

bool same_maps(const View& e, const View& c, const Alignment& a) {  // is every partner used once?
  const auto once = [](std::vector<std::uint32_t> map, std::size_t size) {
    map.erase(std::remove(map.begin(), map.end(), kNone), map.end());
    std::sort(map.begin(), map.end());
    return std::adjacent_find(map.begin(), map.end()) == map.end() && (map.empty() || map.back() < size);
  };
  return a.net.size() == e.net_count() && a.item.size() == e.items.size() && once(a.net, c.net_count()) &&
         once(a.item, c.items.size());
}

}  // namespace

TEST("alignment: finds the best one, as trying everything says") {
  Random random(11);
  int pairs = 0, optimal = 0, reordered = 0;
  int good_pairs = 0, optimal_good = 0;     // those that score enough to be listed
  int there = 0, found = 0, not_there = 0, proven = 0;  // places that keep at least a given share
  for (int test = 0; test < 4000; ++test) {
    std::vector<Circuit> circuits;
    const auto fill = [&](CircuitBuilder& c, std::size_t devices) {
      const std::size_t nets = 3 + random.below(2);
      const auto net = [&] { return "n" + std::to_string(random.below(nets)); };
      for (std::size_t k = 0; k < devices; ++k) {
        const std::size_t kind = random.below(8);
        if (kind < 6) {
          c.device(kind < 4 ? "nmos" : "pmos", "m" + std::to_string(k), {net(), net(), net()});
        } else {
          c.device("nand", "x" + std::to_string(k), {net(), net(), net()});
        }
      }
    };
    for (int k = 0; k < 2; ++k) {
      CircuitBuilder c("c");
      c.port("n0", random.chance(0.7) ? Role::ground : Role::signal);
      c.port("n1", random.chance(0.3) ? Role::power : Role::signal);
      if (random.chance(0.5)) c.port("n2");
      fill(c, 2 + random.below(3));
      circuits.push_back(c.build());
    }
    if (random.chance(0.5)) {  // often the second one is a copy with one pin moved
      circuits[1] = circuits[0];
      Device& d = circuits[1].devices[random.below(circuits[1].devices.size())];
      d.pins[random.below(3)] = d.pins[random.below(3)];
    }
    if (random.chance(0.3)) {  // and sometimes both have a series, with other gates or something else at an inner net
      const std::size_t length = random.chance(0.7) ? 2 : 3;
      for (Circuit& c : circuits) {
        const auto net = [&] { return static_cast<std::uint32_t>(random.below(3)); };
        c.devices.resize(std::min(c.devices.size(), 4 - length + random.below(length == 2 ? 2 : 1)));
        std::uint32_t last = 0;
        for (std::size_t k = 0; k < length; ++k) {
          const bool end = k + 1 == length;
          if (!end) c.nets.push_back({"inner" + std::to_string(k), Role::signal, false});
          const std::uint32_t next = end ? net() : static_cast<std::uint32_t>(c.nets.size() - 1);
          c.devices.push_back({"s" + std::to_string(k), "nmos", {last, net(), next}, 1});
          last = next;
        }
        if (random.chance(0.3)) {
          c.devices.push_back({"tap", "nmos", {static_cast<std::uint32_t>(c.nets.size() - 1), net(), net()}, 1});
        }
      }
    }
    Options options;
    options.keep_dummies = true;
    options.types.add({"nand", Behaviour::block, "aab", 0, ""});
    const Prepared e = prepare(clean_up(circuits[0], options)), c = prepare(clean_up(circuits[1], options));
    std::vector<Prepared> all_e, all_c;  // the order in a series says nothing, so the best one counts
    for (const Circuit& drawing : all_drawings(circuits[0], options)) all_e.push_back(prepare(clean_up(drawing, options)));
    for (const Circuit& drawing : all_drawings(circuits[1], options)) all_c.push_back(prepare(clean_up(drawing, options)));
    for (const int v : {0, 1}) {
      const View &x = e.views[v], &y = c.views[v];
      if (x.total <= 0 || y.total <= 0) continue;
      double best = best_possible(x, y);
      const double as_drawn = best;
      for (const Prepared& e2 : all_e) {
        CHECK(std::abs(e2.views[v].total - x.total) < 1e-9);
        for (const Prepared& c2 : all_c) {
          if (all_e.size() * all_c.size() > 1) best = std::max(best, best_possible(e2.views[v], c2.views[v]));
        }
      }
      reordered += best > as_drawn + 1e-9;
      const std::string about = "test " + std::to_string(test) + ", view " + std::to_string(v);
      CHECK(quick_bound(x, y) > best - 1e-9, about);
      CHECK(close_bound(x, y) > best - 1e-9, about);
      Aligner aligner(x, y);
      aligner.search(10 * options.starts, options.kicks);
      CHECK(aligner.best().kept < best + 1e-9, about);
      ++pairs;
      const bool is_best = aligner.best().kept > best - 1e-9;
      const bool is_good = 50 * best / x.total + 50 * best / y.total >= options.min_score;
      optimal += is_best;
      good_pairs += is_good;
      optimal_good += is_good && is_best;

      // The anchored search: "no such place" is a proof.
      for (const double share : {0.5, 0.75, 0.9}) {
        const double least = share * x.total;
        Aligner anchored(x, y);
        const bool possible = anchored.search_places(least, 1000);
        anchored.search(0, options.kicks);
        CHECK(anchored.best().kept < best + 1e-9, about);
        if (best >= least) {
          CHECK(possible, about + ", at least " + std::to_string(least) + " of " + std::to_string(best));
          ++there;
          found += anchored.best().kept >= least - 1e-6;
        } else {
          ++not_there;
          proven += !possible;
        }
      }
    }
  }
  CHECK(found > 0.99 * there && there > 3000, std::to_string(found) + " of " + std::to_string(there) + " places found");
  CHECK(proven > 0.5 * not_there, std::to_string(proven) + " of " + std::to_string(not_there) + " proven not to be there");
  CHECK(pairs > 4000 && reordered > 100, std::to_string(pairs) + " " + std::to_string(reordered));
  CHECK(optimal > 0.99 * pairs, std::to_string(optimal) + " of " + std::to_string(pairs) + " are the best ones");
  CHECK(optimal_good > 0.995 * good_pairs && good_pairs > 1000,
        std::to_string(optimal_good) + " of " + std::to_string(good_pairs) + " good ones are the best ones");
}

TEST("alignment: scores of real circuits are what their maps keep, and within the bounds") {
  const Options options;
  std::vector<Prepared> examples, others;
  const std::vector<Circuit> circuits[3] = {check::library("examples"), check::library("variants"), check::library("others")};
  for (const Circuit& c : circuits[0]) examples.push_back(prepare(clean_up(c, options)));
  for (const int k : {1, 2}) {
    for (const Circuit& c : circuits[k]) others.push_back(prepare(clean_up(c, options)));
  }
  for (const Prepared& e : examples) {
    for (const Prepared& c : others) {
      const std::string about = e.circuit.source->name + " and " + c.circuit.source->name;
      for (const int v : {0, 1}) {
        const View &x = e.views[v], &y = c.views[v];
        CHECK(close_bound(x, y) <= std::min(x.total, y.total) + 1e-9, about);
        Aligner aligner(x, y);
        aligner.search(2, 2);
        const Alignment& a = aligner.best();
        CHECK(same_maps(x, y, a), about);
        CHECK(std::abs(kept(aligner.example(), aligner.candidate(), a.net, a.item) - a.kept) < 1e-9, about);
        CHECK(a.kept <= std::min(quick_bound(x, y), close_bound(x, y)) + 1e-9, about);
      }
    }
  }
}

TEST("alignment: finds a changed example in a large circuit") {
  Random random(12);
  const Options options;
  const std::vector<Circuit> others = check::library("others");
  int tried = 0, found = 0;
  std::string missed;
  for (const Circuit& example : check::library("examples")) {
    const Prepared e = prepare(clean_up(example, options));
    for (int k = 0; k < 6; ++k) {
      const Circuit other = check::changed(example, random, 1 + k % 2);
      const Circuit large = check::shuffled(check::hidden(other, others, 400, random), random);
      const Prepared alone = prepare(clean_up(other, options)), c = prepare(clean_up(large, options));
      const View &x = e.views[0], &y = c.views[0];
      const double least = 0.75 * x.total;
      Aligner small(x, alone.views[0]);
      small.search(10, 30);
      // So much is there, at least. What is around it can change the role of a net or open a gate, which is worth less than
      // one connection.
      const double kept = small.best().kept - 0.5;
      if (kept < least) continue;
      ++tried;
      Aligner aligner(x, y);
      CHECK(aligner.search_places(least, 100'000), large.name);
      const bool good = aligner.best().kept > kept - 1e-6;
      found += good;
      if (!good) missed += " " + example.name;
    }
  }
  CHECK(tried > 80 && found > 0.98 * tried, std::to_string(found) + " of " + std::to_string(tried) + ", not" + missed);
}
