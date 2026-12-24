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

/// How the connections are counted that a map keeps.
using Count = std::function<double(const Kept&)>;
Count on(const Scale& scale) {
  return [scale](const Kept& k) { return scale(k.all_e, k.all_c); };
}
double outside(const Kept& k) { return k.outside; }

/// What a map of the items keeps, counted straight from the definition in view.h.
struct Common {
  double inside = 0;          ///< stacks
  std::vector<double> nets;  ///< [p * nets of c + q] connections, if net p of e is net q of c
};
Common in_common(const View& e, const View& c, const std::vector<std::uint32_t>& item, const Count& count) {
  const std::size_t width = c.net_count();
  Kept inside;
  std::vector<Kept> pins(e.net_count() * width);
  for (std::size_t i = 0; i < item.size(); ++i) {
    if (item[i] == kNone) continue;
    const View::Item &x = e.items[i], &y = c.items[item[i]];
    CHECK(e.kinds[x.kind] == c.kinds[y.kind]);
    inside.add_pins(std::min(x.inner, y.inner), x.inner_weight, y.inner_weight);
    for (std::uint32_t k = x.contacts; k < x.contacts_end; ++k) {
      for (std::uint32_t l = y.contacts; l < y.contacts_end; ++l) {
        const View::Contact &p = e.contacts[k], &q = c.contacts[l];
        if (e.slots[p.slot].label != c.slots[q.slot].label) continue;
        pins[p.net * width + q.net].add_pins(std::min(p.count, q.count), p.weight, q.weight);
      }
    }
  }
  Common out{count(inside), {}};
  for (std::size_t at = 0; at < pins.size(); ++at) {
    Kept made;
    made.add_connections(e.role[at / width], c.role[at % width], pins[at]);
    out.nets.push_back(count(made));
  }
  return out;
}

double kept(const View& e, const View& c, const Alignment& map, const Count& count) {
  const Common common = in_common(e, c, map.item, count);
  double sum = common.inside;
  for (std::size_t p = 0; p < map.net.size(); ++p) {
    if (map.net[p] != kNone) sum += common.nets[p * c.net_count() + map.net[p]];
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

/// The most that this map of the items can keep, with any map of the nets. That one follows from the best ones for fewer nets.
double best_with(const View& e, const View& c, const std::vector<std::uint32_t>& item, const Count& count) {
  const Common common = in_common(e, c, item, count);
  const std::size_t width = c.net_count(), sets = std::size_t{1} << width;
  std::vector<double> with(sets, 0);  // the best so far with this set of nets of c in use
  for (std::size_t p = 0; p < e.net_count(); ++p) {
    for (std::size_t set = sets; set-- > 0;) {
      for (std::size_t q = 0; q < width; ++q) {
        const double sum = common.nets[p * width + q];
        if ((set >> q & 1) != 0 && sum > 0) with[set] = std::max(with[set], with[set ^ std::size_t{1} << q] + sum);
      }
    }
  }
  return common.inside + with[sets - 1];
}

/// Tries every map of the items.
double best_possible(const View& e, const View& c, const Count& count) {
  double best = 0;
  for_each_map(e.items.size(), c.items.size(),
               [&](std::size_t i, std::size_t j) { return e.kinds[e.items[i].kind] == c.kinds[c.items[j].kind]; },
               [&](const std::vector<std::uint32_t>& map) { best = std::max(best, best_with(e, c, map, count)); });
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

/// The same circuit with the gates of the transistors in each series in a random order.
Circuit redrawn(Circuit circuit, const Chains& chains, const Cleaned& clean, Random& random) {
  for (const Chain& chain : chains.list) {
    std::vector<std::uint32_t> gates;
    for (std::uint32_t k = 0; k <= chain.inner.size(); ++k) {
      gates.push_back(clean.nets[chains.parts.list[chain.first + k].gate].source);
    }
    random.shuffle(gates);
    for (std::uint32_t k = 0; k <= chain.inner.size(); ++k) {
      for (const std::uint32_t d : devices_of(clean, chains.parts, chain.first + k)) circuit.devices[d].pins[1] = gates[k];
    }
  }
  return circuit;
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
  int good_pairs = 0, optimal_good = 0;  // those that score enough to be listed
  int other_orders = 0;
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
    if (random.chance(0.4)) {  // and sometimes both have a series, with other gates or something else at an inner net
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
      const std::string about = "test " + std::to_string(test) + ", view " + std::to_string(v);
      const auto best_of_all = [&](const Count& count) {
        double best = 0;
        for (const Prepared& e2 : all_e) {
          CHECK(std::abs(e2.views[v].total - x.total) < 1e-9);
          for (const Prepared& c2 : all_c) best = std::max(best, best_possible(e2.views[v], c2.views[v], count));
        }
        return best;
      };
      const Scale fair = fair_scale(x, y);
      const double best = best_of_all(on(fair)), best_e = best_of_all(on(kAsInE)), most_outside = best_possible(x, y, outside);
      reordered += best > best_possible(x, y, on(fair)) + 1e-9;
      CHECK(quick_bound(x, y, fair) > best - 1e-9 && close_bound(x, y, fair) > best - 1e-9, about);
      CHECK(quick_bound(x, y, kAsInE) > best_e - 1e-9 && close_bound(x, y, kAsInE) > best_e - 1e-9, about);
      CHECK(quick_outside_bound(x, y) > most_outside - 1e-9 && close_outside_bound(x, y) > most_outside - 1e-9, about);
      const auto check_result = [&](const Aligner& aligner, const Scale& scale) {
        const Alignment& map = aligner.best();
        const View &e2 = aligner.example(), &c2 = aligner.candidate();
        CHECK(std::abs(kept(e2, c2, map, on(scale)) - map.kept) < 1e-9, about);
        CHECK(std::abs(kept(e2, c2, map, on(kAsInE)) - map.kept_e) < 1e-9, about);
      };
      Aligner aligner(x, y, fair);
      aligner.search(10 * options.starts, options.kicks);
      CHECK(aligner.best().kept < best + 1e-9, about);
      check_result(aligner, fair);
      ++pairs;
      const bool is_best = aligner.best().kept > best - 1e-9;
      const bool is_good = 50 * best / x.total + 50 * best / y.total >= options.min_score;
      optimal += is_best;
      good_pairs += is_good;
      optimal_good += is_good && is_best;
      if (aligner.has_other_order()) {
        ++other_orders;
        CHECK(best_with(x, y, aligner.best().item, on(fair)) < aligner.best().kept - 1e-9, about);
      }

      // The anchored search: "no such place" is a proof, whatever scale is used.
      for (const double least : {0.5 * x.total, 0.75 * x.total, 0.9 * x.total, best_e}) {
        if (least == 0) continue;
        Aligner anchored(x, y, kAsInE);
        const bool possible = anchored.search_places(least, 1000);
        check_result(anchored, kAsInE);
        anchored.search(0, options.kicks);
        CHECK(anchored.best().kept < best_e + 1e-9, about);
        check_result(anchored, kAsInE);
        Aligner on_fair_scale(x, y, fair);
        CHECK(on_fair_scale.search_places(least, 1) == possible, about);
        check_result(on_fair_scale, fair);
        if (best_e >= least) {
          CHECK(possible, about + ", at least " + std::to_string(least) + " of " + std::to_string(best_e));
          ++there;
          found += anchored.best().kept >= least - 1e-6;
        } else {
          ++not_there;
          proven += !possible;
        }
      }
    }
  }
  CHECK(found > 0.995 * there && there > 3000, std::to_string(found) + " of " + std::to_string(there) + " places found");
  CHECK(proven > 0.5 * not_there, std::to_string(proven) + " of " + std::to_string(not_there) + " proven not to be there");
  CHECK(pairs > 4000 && reordered > 100 && other_orders > 100,
        std::to_string(pairs) + " " + std::to_string(reordered) + " " + std::to_string(other_orders));
  CHECK(optimal > 0.995 * pairs, std::to_string(optimal) + " of " + std::to_string(pairs) + " are the best ones");
  CHECK(optimal_good > 0.997 * good_pairs && good_pairs > 1000,
        std::to_string(optimal_good) + " of " + std::to_string(good_pairs) + " good ones are the best ones");
}

TEST("alignment: transistors in series find their order in one go") {
  // One start and no kicks, so there is no luck involved: what it finds in one drawing it has to find in every other.
  Random random(14);
  const Options options;
  int tried[3] = {0, 0, 0}, found[3] = {0, 0, 0};
  for (const char* file : {"examples", "variants", "others", "top"}) {
    for (const Circuit& c : check::library(file)) {
      const Cleaned clean = clean_up(c, options);
      const Chains chains = find_chains(clean);
      std::vector<std::uint32_t> inner;  // nets inside a stack
      for (const Chain& chain : chains.list) {
        for (const NetId n : chain.inner) inner.push_back(clean.nets[n].source);
      }
      if (inner.empty() || c.devices.size() > 80) continue;
      const Prepared drawn = prepare(clean);
      for (int k = 0; k < 24; ++k) {
        const int kind = k % 3;  // 0: only the order differs, 1: with a tap in the candidate, 2: in the example
        const std::uint32_t at = random.pick(inner);
        const auto with_tap = [&](Circuit out) {
          const auto far = static_cast<std::uint32_t>(out.nets.size());
          out.nets.push_back({"far", Role::signal, true});
          if (kind > 0) out.devices.push_back({"tap", "nmos", {far, far, at}, 1});
          return out;
        };
        const Circuit same = with_tap(c), other = with_tap(redrawn(c, chains, clean, random));
        const Prepared plain = prepare(clean_up(same, options)), turned = prepare(clean_up(other, options));
        const auto kept_with = [&](const Prepared& p) {
          const View &x = kind == 2 ? p.views[1] : drawn.views[1], &y = kind == 2 ? drawn.views[1] : p.views[1];
          Aligner aligner(x, y, fair_scale(x, y));
          aligner.search(1, 0);
          return aligner.best().kept;
        };
        ++tried[kind];
        found[kind] += kept_with(turned) > kept_with(plain) - 1e-9;
      }
    }
  }
  for (const int kind : {0, 1, 2}) {
    CHECK(tried[kind] > 500 && found[kind] > 0.88 * tried[kind],
          std::to_string(kind) + ": " + std::to_string(found[kind]) + " of " + std::to_string(tried[kind]));
  }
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
        const Scale fair = fair_scale(x, y), in_c{0, 1};
        CHECK(quick_bound(x, y, kAsInE) <= x.total + 1e-9 && close_bound(x, y, kAsInE) <= x.total + 1e-9, about);
        CHECK(quick_bound(x, y, in_c) <= y.total + 1e-9 && close_bound(x, y, in_c) <= y.total + 1e-9, about);
        Aligner aligner(x, y, fair);
        aligner.search(2, 2);
        const Alignment& a = aligner.best();
        const Kept there = count_kept(aligner.example(), aligner.candidate(), a);
        CHECK(same_maps(x, y, a), about);
        CHECK(std::abs(kept(aligner.example(), aligner.candidate(), a, on(fair)) - a.kept) < 1e-9, about);
        CHECK(std::abs(there.all_e - a.kept_e) < 1e-9 && std::abs(fair(there.all_e, there.all_c) - a.kept) < 1e-9, about);
        CHECK(a.kept <= std::min(quick_bound(x, y, fair), close_bound(x, y, fair)) + 1e-9, about);
        CHECK(a.kept_e <= std::min(quick_bound(x, y, kAsInE), close_bound(x, y, kAsInE)) + 1e-9, about);
        CHECK(there.outside <= std::min(quick_outside_bound(x, y), close_outside_bound(x, y)) + 1e-9, about);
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
      Aligner small(x, alone.views[0], kAsInE);
      small.search(10, 30);
      // So much is there, at least. What is around it can change the role of a net or open a gate, which is worth less than
      // one connection.
      const double kept = small.best().kept - 0.5;
      if (kept < least) continue;
      ++tried;
      Aligner aligner(x, y, fair_scale(x, y));
      CHECK(aligner.search_places(least, 100'000), large.name);
      const bool good = aligner.best().kept_e > kept - 1e-6;
      found += good;
      if (!good) missed += " " + example.name;
    }
  }
  CHECK(tried > 80 && found > 0.98 * tried, std::to_string(found) + " of " + std::to_string(tried) + ", not" + missed);
}
