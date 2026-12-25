// One circuit inside another one, through the public interface of the matcher: is it found wherever its pins go, is what is
// said about the place true, and what does it count for?
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <sstream>

#include "check.h"
#include "circuits.h"
#include "matching.h"
#include "referee.h"
#include "sgm/matcher.h"

using check::drawn;
using check::from_library;
using check::gist;
using check::matcher_for;
using check::Random;
using check::whole_library;
using check::with_nets_tied;
using namespace sgm;

namespace {

/// The circuit inside another one, as somebody might use it there: some of its pins are on a supply, tied to each other or
/// left open, and something else may be connected to one of its inner nets. Then some of the devices do nothing or have
/// become one. The name says what was done.
Circuit in_use(const Circuit& e, const Circuit& around, Random& random) {
  std::vector<std::uint32_t> pins, inner, number;
  for (std::uint32_t n = 0; n < e.nets.size(); ++n) (e.nets[n].port ? pins : inner).push_back(n);
  const auto has_well = [&](std::uint32_t n) {
    return std::any_of(e.devices.begin(), e.devices.end(), [&](const Device& d) { return d.pins.size() == 4 && d.pins[3] == n; });
  };
  const auto is_rail = [&](std::uint32_t n) {  // a net with wells is a supply, too, also behind a metal resistor
    return check::is_supply(e.nets[n]) || has_well(n) || std::any_of(e.devices.begin(), e.devices.end(), [&](const Device& d) {
             return d.type == "wire" && ((d.pins[0] == n && has_well(d.pins[1])) || (d.pins[1] == n && has_well(d.pins[0])));
           });
  };
  Circuit big = check::embedded(e, around, random, &number);
  std::string name = big.name;
  for (std::size_t n = random.below(4); n > 0; --n) {
    const std::uint32_t pin = random.pick(pins), old = number[pin];
    if (check::is_supply(big.nets[old])) continue;
    if (std::any_of(pins.begin(), pins.end(), [&](std::uint32_t p) { return number[p] == old && is_rail(p); })) continue;
    const std::size_t what = random.below(3);
    if (what == 0 && std::count(number.begin(), number.end(), old) == 1) {
      number[pin] = static_cast<std::uint32_t>(big.nets.size());
      big.nets.push_back({"open" + std::to_string(n), Role::automatic, false});
      for (std::size_t i = big.devices.size() - e.devices.size(); i < big.devices.size(); ++i) {
        std::replace(big.devices[i].pins.begin(), big.devices[i].pins.end(), old, number[pin]);
      }
    } else {
      std::uint32_t to = number[random.pick(pins)];
      while (what == 1 && !check::is_supply(big.nets[to])) to = static_cast<std::uint32_t>(random.below(big.nets.size()));
      if (to == old) continue;
      big = with_nets_tied(big, to, old);
      std::replace(number.begin(), number.end(), old, to);
    }
    name += ", " + e.nets[pin].name + " = " + big.nets[number[pin]].name;
  }
  if (!inner.empty() && random.chance(0.5)) {
    const auto net = [&] { return static_cast<std::uint32_t>(random.below(big.nets.size())); };
    big.devices.push_back({"tap", random.chance(0.5) ? "nmos" : "pmos", {number[random.pick(inner)], net(), net()}, 7});
    name += ", tapped";
  }
  big = check::shuffled(big, random);
  big.name = name;
  return big;
}

/// Some of the devices of a circuit. Nets that lead to the others become pins.
Circuit piece_of(const Circuit& circuit, const std::vector<char>& taken) {
  Circuit out;
  out.name = "piece";
  std::vector<char> inside(circuit.nets.size(), 0), outside(circuit.nets.size(), 0);
  for (std::size_t i = 0; i < circuit.devices.size(); ++i) {
    for (const std::uint32_t n : circuit.devices[i].pins) (taken[i] ? inside : outside)[n] = 1;
  }
  std::vector<std::uint32_t> number(circuit.nets.size(), 0);
  for (std::uint32_t n = 0; n < circuit.nets.size(); ++n) {
    if (!inside[n]) continue;
    number[n] = static_cast<std::uint32_t>(out.nets.size());
    out.nets.push_back(circuit.nets[n]);
    out.nets.back().port = circuit.nets[n].port || outside[n];
  }
  for (std::size_t i = 0; i < circuit.devices.size(); ++i) {
    if (!taken[i]) continue;
    out.devices.push_back(circuit.devices[i]);
    for (std::uint32_t& n : out.devices.back().pins) n = number[n];
  }
  return out;
}

std::vector<std::string> with(std::vector<std::string> devices, const std::vector<std::string>& more) {
  devices.insert(devices.end(), more.begin(), more.end());
  return devices;
}

std::uint32_t net(const Circuit& c, const std::string& name) {
  const auto it = std::find_if(c.nets.begin(), c.nets.end(), [&](const Net& n) { return n.name == name; });
  CHECK(it != c.nets.end(), name);
  return static_cast<std::uint32_t>(it - c.nets.begin());
}

Circuit tied(const Circuit& c, const std::string& a, const std::string& b) { return with_nets_tied(c, net(c, a), net(c, b)); }

}  // namespace

TEST("inside: a circuit is found in a bigger one") {
  Random random(32);
  const std::vector<Circuit> examples = check::library("examples"), others = check::library("variants");
  Options options;
  options.min_score = options.evidence = 0;  // a small part of something big scores little, and one gate proves little
  int found = 0, tried = 0;
  for (const Circuit& e : examples) {
    const Matcher matcher = matcher_for({e}, options);
    for (int k = 0; k < 12; ++k) {
      const Circuit big = check::shuffled(check::embedded(e, random.pick(others), random), random);
      const Result r = matcher.match(big);
      ++tried;
      if (r.matches.empty() || r.matches[0].verdict != Verdict::contains) continue;
      ++found;
      CHECK(r.matches[0].coverage == 1 && r.matches[0].purity < 1 && r.matches[0].missing.empty(), big.name);
      const std::string wrong = check::objection(e, big, r.matches[0], random);
      CHECK(wrong.empty(), big.name + ": " + wrong);

      const Result other_way = matcher_for({big}, options).match(e);  // and the other way round
      CHECK(!other_way.matches.empty() && other_way.matches[0].verdict == Verdict::part_of, big.name);
      if (other_way.matches.empty()) continue;
      const std::string wrong_too = check::objection(big, e, other_way.matches[0], random);
      CHECK(wrong_too.empty(), big.name + ", part of: " + wrong_too);
    }
  }
  CHECK(found > 0.95 * tried, std::to_string(found) + " of " + std::to_string(tried));
}

TEST("inside: every piece of a circuit is found in it, even a single device") {
  Random random(40);
  Options options;
  options.min_score = options.evidence = 0;
  int listed = 0, noted = 0;
  for (Circuit c : whole_library()) {
    for (Net& n : c.nets) {  // otherwise a net with a well may look like a supply in a piece without the real one
      if (!check::is_supply(n)) n.role = Role::signal;
    }
    for (int k = 0; k < 12; ++k) {
      const std::size_t all = c.devices.size(), size = random.between(1, k % 2 == 0 ? all : std::min<std::size_t>(all, 3));
      std::vector<char> taken(all, 0);
      std::vector<std::size_t> order(all);
      for (std::size_t i = 0; i < all; ++i) order[i] = i;
      random.shuffle(order);
      std::set<std::uint32_t> nets;  // of the piece
      for (std::size_t n = 0; n < size; ++n) {  // mostly one that is connected
        const bool anywhere = n == 0 || random.chance(0.1);
        const auto next = std::find_if(order.begin(), order.end(), [&](std::size_t i) {
          const std::vector<std::uint32_t>& pins = c.devices[i].pins;
          return anywhere || std::any_of(pins.begin(), pins.end(), [&](std::uint32_t p) { return nets.count(p) != 0; });
        });
        if (next == order.end()) break;
        taken[*next] = 1;
        for (const std::uint32_t p : c.devices[*next].pins) {
          if (!check::is_supply(c.nets[p])) nets.insert(p);
        }
        order.erase(next);
      }
      const Circuit piece = piece_of(c, taken), whole = check::shuffled(c, random);
      const std::string about = c.name + ", piece " + std::to_string(k) + ": " + check::described(piece);
      const Result r = matcher_for({piece}, options).match(whole);
      CHECK(r.matches.size() == 1 && r.matches[0].verdict <= Verdict::contains && !r.matches[0].swapped, about + " " + gist(r));
      if (r.matches.empty()) continue;
      const std::string wrong = check::objection(piece, whole, r.matches[0], random);
      CHECK(r.matches[0].coverage == 1 && wrong.empty(), about + ": " + wrong);

      const Result other_way = matcher_for({whole}, options).match(piece);
      CHECK(other_way.matches.size() == 1, about + " " + gist(other_way));
      if (other_way.matches.empty()) continue;
      const Verdict verdict = other_way.matches[0].verdict;
      CHECK(verdict == (r.matches[0].verdict == Verdict::contains ? Verdict::part_of : r.matches[0].verdict), about);

      // Without these options, small finds are not listed, but a note tells of them.
      const Result usual = matcher_for({piece}).match(whole);
      if (!usual.matches.empty() && is_proven(usual.matches[0].verdict)) {
        ++listed;
        continue;
      }
      CHECK(!usual.notes.empty() && usual.notes.back() == "inside it, but too small or too common to be a match: piece",
            about + " " + gist(usual));
      ++noted;
    }
  }
  CHECK(listed > 500 && noted > 300, std::to_string(listed) + " " + std::to_string(noted));
}

TEST("inside: a circuit is found whatever its pins are connected to") {
  Random random(38);
  Options options;
  options.min_score = options.evidence = 0;
  int tried = 0;
  std::map<std::string, int> times;
  const auto look = [&](const Circuit& e, const Matcher& matcher, const Circuit& around, bool swapped = false) {
    const Circuit big = in_use(swapped ? check::upside_down(e) : e, around, random);
    const Result r = matcher.match(big);
    ++tried;
    CHECK(!r.matches.empty() && r.matches[0].verdict == Verdict::contains && r.matches[0].coverage == 1, big.name + " " + gist(r));
    if (r.matches.empty()) return;
    times["swapped"] += r.matches[0].swapped;
    CHECK(swapped || !r.matches[0].swapped, big.name);
    const std::string wrong = check::objection(e, big, r.matches[0], random);
    CHECK(wrong.empty(), big.name + ": " + wrong);
    for (const char* what : {"are tied together", "are connected to a supply", "are not connected with anything", "to inner nets"}) {
      const std::vector<std::string>& notes = r.matches[0].notes;
      times[what] += std::any_of(notes.begin(), notes.end(), [&](const std::string& n) { return n.find(what) != std::string::npos; });
    }
    std::set<std::vector<std::string>> places;
    for (const auto& [mine, there] : r.matches[0].devices) times["shared"] += !places.insert(there.names).second;

    // The other way round. If little of the big one does something, that may even be inside the small one.
    const Result other_way = matcher_for({big}, options).match(e);
    CHECK(!other_way.matches.empty(), big.name);
    if (other_way.matches.empty()) return;
    const Verdict v = other_way.matches[0].verdict;
    CHECK(v == Verdict::part_of || (v == Verdict::contains && ++times["both"] <= 3), big.name + " " + gist(other_way));
    const double difference = other_way.matches[0].score - r.matches[0].score;
    CHECK(v == Verdict::contains || std::abs(difference) < 1e-9, big.name + " " + std::to_string(difference));
    const std::string wrong_too = check::objection(big, e, other_way.matches[0], random);
    CHECK(wrong_too.empty(), big.name + ", part of: " + wrong_too);
  };

  const std::vector<Circuit> examples = check::library("examples"), others = check::library("variants");
  for (const Circuit& e : examples) {
    const Matcher matcher = matcher_for({e}, options);
    for (int k = 0; k < 50; ++k) look(e, matcher, random.pick(others));
  }
  // The same for examples that nobody has tidied up. Then it takes an exact copy.
  for (int k = 0; k < 1000; ++k) {
    const Circuit& origin = random.pick(k % 2 == 0 ? examples : others);
    const Circuit e = check::disguised(check::changed(origin, random, static_cast<int>(random.below(5))), random, true);
    const auto is_second_supply = [](const Net& n) { return n.name == "vddl" || n.name == "vddh"; };  // there is one ground
    const bool swapped = k % 5 == 0 && std::none_of(e.nets.begin(), e.nets.end(), is_second_supply);
    look(e, matcher_for({e}, options), random.pick(others), swapped);
  }
  times.erase("both");
  std::string counts = std::to_string(tried);
  for (const auto& [what, n] : times) counts += ", " + what + " " + std::to_string(n);
  CHECK(times.size() == 6 && std::all_of(times.begin(), times.end(), [](const auto& t) { return t.second > 40; }), counts);
}

TEST("inside: a proof beats a likeness, and an example inside is better than being inside an example") {
  const Matcher matcher = matcher_for(check::library("examples"));

  // A dummy cell. Only its latch does something, and that is a part of the cell. But it is still the whole cell, also with
  // something else at its latch that looks like the rest of a real cell.
  const Circuit cell = from_library("sram_6t");
  const Circuit dummy = tied(cell, "vss", "wl");
  Circuit read = dummy;
  read.nets.push_back({"rbl", Role::automatic, true});
  read.nets.push_back({"rwl", Role::automatic, true});
  const auto rbl = static_cast<std::uint32_t>(read.nets.size() - 2);
  read.devices.push_back({"mrd", "nmos", {rbl, rbl + 1, net(cell, "q"), net(cell, "vss")}, 4});
  // An oscillator that is switched off has more in common with itself with NMOS and PMOS exchanged.
  Random random(41);
  std::vector<std::uint32_t> number;
  const Circuit ring = from_library("vco_ring5");
  const Circuit two = check::embedded(ring, from_library("vco_ring5__seven_stage"), random, &number);
  const Circuit off = with_nets_tied(two, net(two, "vss"), number[net(ring, "vctrl")]);

  for (const auto& pair : {std::pair("sram_6t", dummy), std::pair("sram_6t", read), std::pair("vco_ring5", off)}) {
    const Result r = matcher.match(pair.second);
    const auto it = std::find_if(r.matches.begin(), r.matches.end(), [&](const Match& m) { return m.name == pair.first; });
    CHECK(it != r.matches.end(), gist(r));
    if (it == r.matches.end()) continue;
    CHECK(it->verdict == Verdict::contains && !it->swapped && it->coverage == 1, gist(r));
  }

  // The latch alone is only a part, although it is the same as the dummy cell once all is gone that does nothing. What has
  // been compared before must not matter.
  Circuit latch = cell;
  const auto is_access = [&](const Device& d) { return d.pins[1] == net(cell, "wl"); };
  latch.devices.erase(std::remove_if(latch.devices.begin(), latch.devices.end(), is_access), latch.devices.end());
  Options options;
  options.min_score = options.evidence = 0;
  for (const std::vector<Circuit>& order : {std::vector<Circuit>{latch, dummy}, std::vector<Circuit>{dummy, latch}}) {
    const Matcher fresh = matcher_for({cell}, options);
    for (const Circuit& c : order) {
      const Result r = fresh.match(c);
      const Verdict want = c.devices.size() == cell.devices.size() ? Verdict::contains : Verdict::part_of;
      CHECK(r.matches.size() == 1 && r.matches[0].verdict == want, gist(r));
    }
  }

  // With a dummy cell as the example, a real cell has all of it that does something. It is a part of the dummy cell as
  // well, but that is less of a find.
  const Result real = matcher_for({dummy}).match(cell);
  CHECK(real.matches.size() == 1 && real.matches[0].verdict == Verdict::contains, gist(real));

  // This frame looks the same if a and c, and b and d, are exchanged. Both switches of the example are off in the candidate,
  // but there is one on the other side. So the example is there, and explains 6 of 8 connections. What works is a part of
  // the example, and even 8 of its 10. (A net with k pins counts for k - 1 connections.)
  const std::vector<std::string> frame{"box a b r", "box b c s", "box c d t", "box d a u", "res a c"};
  const Circuit switches = drawn("switches", "a b c d g h", with(frame, {"nmos a g b", "nmos b h c"}));
  const Circuit another = drawn("another", "a b c d g vss", with(frame, {"nmos a vss b", "nmos b vss c", "nmos c g d"}));
  const Result other = matcher_for({switches}).match(another);
  CHECK(other.matches.size() == 1 && other.matches[0].verdict == Verdict::contains && other.matches[0].score == 87.5, gist(other));
}

TEST("inside: what is listed, and what is only worth a note") {
  const auto verdict = [](const Result& r) { return r.matches.size() == 1 ? to_text(r.matches[0].verdict) : "none"; };
  const auto has_note = [](const Result& r) { return !r.notes.empty() && r.notes.back().find("inside it, but too small") == 0; };

  // Little of this example does something on its own, and that little is in many circuits. All of it is not.
  const std::vector<std::string> antenna{"box1 a b u", "box2 b s v", "res a c", "cap c d", "ind d e", "res e f", "cap f g"};
  const Circuit loose_end = drawn("loose end", "a b", antenna);
  Result r = matcher_for({loose_end}).match(drawn("connected", "a b", with(antenna, {"box3 g b w"})));
  CHECK(std::string(verdict(r)) == "CONTAINS" && r.matches[0].coverage == 1 && r.matches[0].purity == 0.75, gist(r));
  r = matcher_for({loose_end}).match(drawn("another end", "a b", {"box1 a b u", "box2 b s v", "res a c", "ind c d", "cap d e",
                                                                "res e f", "ind f g", "box3 g b w"}));
  CHECK(r.matches.empty() && has_note(r), gist(r));

  // A small example in something bigger: a clean copy is a find, but nearly anything can be found if pins may be tied. That
  // is not even worth a note.
  const std::vector<std::string> chain{"box4 a c s", "box5 c d t", "box6 d e x", "box7 e f y", "box8 f g z", "box9 g h p",
                                       "box10 h i q", "box11 i j k", "box12 j l m", "box13 l n o", "box14 n r b"};
  const Circuit ring = drawn("ring", "a b", {"box1 a b u", "box2 b w v", "box3 w a w1"});
  r = matcher_for({ring}).match(drawn("clean", "a b", with({"box1 a b u", "box2 b w v", "box3 w a w1"}, chain)));
  CHECK(std::string(verdict(r)) == "CONTAINS" && r.matches[0].score < 65, gist(r));
  r = matcher_for({ring}).match(drawn("tied", "a b", with({"box1 a a u", "box2 a w v", "box3 w a w1"}, chain)));
  CHECK(r.matches.empty() && r.notes.empty(), gist(r));

  // Four ways from a to b. Two of them have two closed loops, as many as it takes to be no coincidence. The same number of
  // connections without a loop are a tree, which turns up everywhere.
  const Circuit ways = drawn("ways", "a b", {"box1 a b u", "box2 b c v", "box3 c a w", "box4 a d x", "box5 d b y", "box6 a e z",
                                             "box7 e b s", "box8 a f t", "box9 f b p"});
  r = matcher_for({ways}).match(drawn("two ways", "a b", {"box1 a b u", "box2 b c v", "box3 c a w", "box4 a d x", "box5 d b y"}));
  CHECK(std::string(verdict(r)) == "PART OF" && r.matches[0].score == 75, gist(r));
  r = matcher_for({ways}).match(drawn("a tree", "a b c d e f", {"box1 a b u", "box3 c a w", "box4 a d x", "box6 a e z",
                                                                "box8 a f t", "box5 d g y", "box9 f h p"}));
  CHECK(r.matches.empty(), gist(r));

  // The same with one of the two ways through transistors: a stack in another order, or one that is only a stack in the
  // example, where the switch between its transistors is off.
  const std::vector<std::string> one{"box1 a b u", "box2 b c v", "box3 c a w"};
  const std::vector<std::string> more = with(one, {"box4 a d x", "box5 d b y", "box6 a e z", "box7 e b s"});
  const Circuit stack = drawn("stack", "a b p q", with(more, {"nmos a p m", "nmos m q b", "box8 p"}));
  r = matcher_for({stack}).match(drawn("another order", "a b p q", with(one, {"nmos a q m", "nmos m p b", "box8 p"})));
  CHECK(std::string(verdict(r)) == "PART OF" && r.matches[0].score < 85, gist(r));
  const Circuit off = drawn("off", "a b p q k n vss", with(more, {"nmos a p m", "nmos m q b", "nmos m vss n", "box8 n"}));
  r = matcher_for({off}).match(drawn("on", "a b p q k n", with(one, {"nmos a p m", "nmos m q b", "nmos m k n", "box8 n"})));
  CHECK(std::string(verdict(r)) == "PART OF" && r.matches[0].score < 85, gist(r));
}

TEST("inside: what is listed of very small circuits, of chains, and with NMOS and PMOS exchanged") {
  const auto verdict = [](const Result& r) { return r.matches.size() == 1 ? to_text(r.matches[0].verdict) : "none"; };

  // A transistor with a resistor is worth a line if it is most of the other circuit, but not if NMOS and PMOS are exchanged.
  const Matcher amplifier = matcher_for({drawn("amplifier", "out in fb vss", {"nmos out in vss", "res out fb"})});
  Result r = amplifier.match(drawn("more", "out in fb x vss", {"nmos out in vss", "res out fb", "cap fb x"}));
  CHECK(std::string(verdict(r)) == "CONTAINS" && r.matches[0].score == 80, gist(r));
  r = amplifier.match(drawn("exchanged", "out in fb x vdd", {"pmos out in vdd", "res out fb", "cap fb x"}));
  CHECK(r.matches.empty() && r.notes.empty(), gist(r));

  // Two transistors that would be an inverter if their gates were connected are not a part of one.
  const Matcher inverter = matcher_for({drawn("inverter", "a y vdd vss", {"pmos y a vdd", "nmos y a vss"})});
  r = inverter.match(drawn("two gates", "a b y vdd vss", {"pmos y a vdd", "nmos y b vss"}));
  CHECK(r.matches.empty(), gist(r));

  // A chain is hardly ever a find, unless it is nearly the whole ring.
  std::vector<std::string> boxes;
  for (int k = 0; k < 12; ++k) {
    const std::string number = std::to_string(k), next = std::to_string((k + 1) % 12);
    boxes.push_back("box" + number + " n" + number + " n" + next + " u" + number);
  }
  const Matcher ring = matcher_for({drawn("ring", "n0", boxes)});
  boxes.pop_back();
  r = ring.match(drawn("chain", "n0 n11", boxes));
  CHECK(std::string(verdict(r)) == "PART OF" && std::abs(r.matches[0].score - 50 * (1 + 10.0 / 12)) < 1e-9, gist(r));
  boxes.resize(8);
  r = ring.match(drawn("short chain", "n0 n8", boxes));
  CHECK(r.matches.empty(), gist(r));

  // The same circuit with NMOS and PMOS exchanged has a score of 90.
  const Circuit latch = from_library("strongarm_sa");
  Options options;
  r = matcher_for({latch}, options).match(check::upside_down(latch));
  CHECK(std::string(verdict(r)) == "IDENTICAL" && r.matches[0].swapped && r.matches[0].score == 90, gist(r));
  options.min_score = 95;
  r = matcher_for({latch}, options).match(check::upside_down(latch));
  CHECK(r.matches.empty() && r.status == Status::no_match, gist(r));
}

TEST("inside: what does nothing in the bigger circuit is not mentioned") {
  // In the candidate, the switch of the example is off. The order of p and q differs. There is also a stack at the inner net m,
  // which is off, on, or has a transistor of both kinds side by side.
  const Circuit example = drawn("small", "x y p q k", {"box1 x", "nmos x p i", "nmos i q m", "box2 p", "box3 m y u", "nmos x k y"});
  const std::vector<std::string> same{"box1 x", "nmos x q i", "nmos i p m", "box2 p", "box3 m y u", "nmos x vss y", "box4 z r"};
  Options options;
  options.min_score = options.evidence = 0;
  const std::string off = "nmos m vss j", on = "nmos m s j", rest = "nmos j r z";
  for (const std::vector<std::string>& stack : {std::vector<std::string>{off, rest}, {on, rest}, {on, off, rest}}) {
    const bool is_off = stack[0] == off;
    const Circuit big = drawn("big", "x y p q r s z vss", with(same, stack));
    const Result r = matcher_for({example}, options).match(big);
    CHECK(r.matches.size() == 1 && r.matches[0].verdict == Verdict::contains, gist(r));
    if (r.matches.empty()) continue;
    std::vector<std::string> notes{"at least one series stack has another order, or is split in another way",
                                   "pins of the example are connected to a supply in the candidate: k = vss"};
    if (!is_off) notes.push_back("other devices are connected to inner nets of the example: m");
    CHECK(r.matches[0].notes == notes, gist(r));
    CHECK(r.matches[0].extra.size() == (is_off ? 1u : 3u), gist(r));
  }
}

TEST("inside: pins of one stack tied together, and the stack drawn in another way") {
  // In every candidate, a and c are the same net k, and the transistors come in another order. (A net with k pins makes k - 1
  // connections.) That a and c are the same net is not explained.
  Options options;
  options.min_score = options.evidence = 0;
  const std::vector<std::string> boxes{"box1 x c", "box2 y b", "box3 x y t"}, same{"box1 x k", "box2 y b", "box3 x y t"};
  const Circuit branched = drawn("branched", "x y a b c", with(boxes, {"nmos x c i", "nmos i a y", "nmos i b y"}));
  const Circuit straight = drawn("straight", "x y a b c", with(boxes, {"nmos x a i", "nmos i b j", "nmos j c y"}));
  struct Case {
    const Circuit& example;
    std::string about;
    std::vector<std::string> stack;
    double purity;  // 0: it is not there
  };
  for (const Case& k : std::vector<Case>{
           {branched, "one gate at two places", {"nmos x b i", "nmos x k i", "nmos i k y"}, 9.0 / 10},
           // Two transistors with the same gate are one here. Its gate belongs to a and c, one half each.
           {straight, "two units", {"nmos x k i", "nmos i k j", "nmos j b y"}, 6.5 / 7},
           {straight, "three units", {"nmos x k i", "nmos i k l", "nmos l k j", "nmos j b y"}, 6.5 / 7},
           {straight, "side by side", {"nmos x k i", "nmos i k j", "nmos j b y", "nmos x b m", "nmos m k n", "nmos n k y"}, 6.5 / 7},
           {straight, "one is missing", {"nmos x k i", "nmos i b y"}, 0}}) {
    const Circuit big = drawn("big", "x y k b", with(same, k.stack));
    for (const auto& [e, c] : {std::pair(k.example, big), std::pair(big, k.example)}) {
      const Result r = matcher_for({e}, options).match(c);
      CHECK(r.matches.size() == 1 && is_proven(r.matches[0].verdict) == (k.purity > 0), k.about + ": " + gist(r));
      if (r.matches.size() != 1 || k.purity == 0) continue;
      const Match& m = r.matches[0];
      CHECK(std::abs(m.score - 50 * (1 + k.purity)) < 1e-9 && m.missing.size() + m.extra.size() == 0, k.about + ": " + gist(r));
      CHECK(m.notes.size() == 2 && m.notes[0].find("another order") != std::string::npos &&
                m.notes[1].find("tied together") != std::string::npos,
            k.about + ": " + gist(r));
    }
  }
}

TEST("inside: pins are only tied together where it has to be so") {
  // A column with four rows. Its pull-up is always off, or two of the rows are, and one of those is always on. Several
  // fingers are no reason to put several rows there.
  Options options;
  options.min_score = options.evidence = 0;
  const std::vector<std::string> rows{"nmos bl r0 vss", "nmos bl r1 vss", "nmos bl r2 vss", "nmos bl r3 vss"};
  const Matcher column = matcher_for({drawn("column", "r0 r1 r2 r3 bl pre vdd vss", with(rows, {"pmos bl pre vdd"}))}, options);
  for (const std::vector<std::string>& fingers : {std::vector<std::string>{}, {rows[0]}, rows}) {
    const Circuit off = drawn("off", "r0 r1 r2 r3 bl vdd vss", with(with(rows, {"pmos bl vdd vdd"}), fingers));
    const Result r = column.match(off);
    CHECK(r.matches.size() == 1 && r.matches[0].score == 99 && r.matches[0].notes.size() == 1 &&
              r.matches[0].notes[0] == "pins of the example are tied together in the candidate: pre = vdd",
          gist(r));
  }
  const std::string a = "nmos bl a vss", b = "nmos bl b vss", on = "nmos bl vdd vss", off = "nmos bl vss vss";
  const Result r = column.match(drawn("two rows", "a b bl pre vdd vss", {a, b, on, a, on, a, "pmos bl pre vdd", off, on}));
  CHECK(r.matches.size() == 1 && r.matches[0].verdict == Verdict::contains, gist(r));
  if (r.matches.size() != 1) return;
  // Three gates and the pull-up meet at bl. With the pins at the supplies, there are 5.5 connections. The gate at vdd is not
  // explained.
  CHECK(std::abs(r.matches[0].score - 50 * (1 + 5 / 5.5)) < 1e-9, gist(r));
  std::set<std::string> at;
  for (const auto& [mine, there] : r.matches[0].nets) {
    if (mine[0] == 'r') at.insert(there);
  }
  CHECK((at == std::set<std::string>{"a", "b", "vdd", "vss"}), gist(r));
}

TEST("inside: a gate that is tied off is found, however long its transistors are drawn") {
  // With all inputs at one supply, the two in series are one long transistor there, next to the short one.
  Options options;
  options.min_score = options.evidence = 0;
  const std::vector<std::string> down{"nmos z c n1", "nmos n1 a vss", "nmos n1 b vss"};
  const std::vector<std::string> up{"pmos p1 a vdd", "pmos z b p1", "pmos z c vdd"};
  const Matcher matcher = matcher_for({drawn("gate", "a b c z vdd vss", with(down, up))}, options);
  for (const std::string at : {"vdd", "vss"}) {
    const std::string g = " " + at + " ";
    const std::string low = "nmos n1" + g + "vss";
    std::vector<std::string> devices{"nmos z" + g + "n1", low, low, "pmos z" + g + "vdd"};
    const std::vector<std::string> nets{"z", "l1", "l2", "l3", "l4", "vdd"};  // five in series instead of two
    for (std::size_t k = 0; k + 1 < nets.size(); ++k) devices.push_back("pmos " + nets[k] + g + nets[k + 1]);
    const Result r = matcher.match(drawn("tied off", "z vdd vss", devices));
    CHECK(r.matches.size() == 1 && r.matches[0].verdict == Verdict::contains, at + ": " + gist(r));
  }
}

TEST("inside: a circuit in use is also found if somebody else has drawn it") {
  Random random(57);
  Options options;
  options.min_score = options.evidence = 0;
  const std::vector<Circuit> examples = check::library("examples"), others = check::library("variants");
  int tried = 0, found = 0, same = 0;
  for (int k = 0; k < 600; ++k) {
    const Circuit& e = random.pick(examples);
    std::vector<char> is_input(e.nets.size(), 1);  // it only leads to gates
    std::vector<std::uint32_t> inputs, supplies;
    for (const Device& d : e.devices) {
      for (std::size_t i = 0; i < d.pins.size(); ++i) {
        if (i != 1 || (d.type != "nmos" && d.type != "pmos")) is_input[d.pins[i]] = 0;
      }
    }
    for (std::uint32_t n = 0; n < e.nets.size(); ++n) {
      if (check::is_supply(e.nets[n])) supplies.push_back(n);
      if (is_input[n] && e.nets[n].port) inputs.push_back(n);
    }
    if (inputs.empty() || supplies.empty()) continue;
    random.shuffle(inputs);
    const std::size_t ties = std::min(inputs.size(), random.between(1, 3));
    const bool to_each_other = ties == 2 && random.chance(0.5);
    Circuit used = with_nets_tied(e, to_each_other ? inputs[1] : random.pick(supplies), inputs[0]);
    for (std::size_t i = 1; i < ties && !to_each_other; ++i) used = with_nets_tied(used, random.pick(supplies), inputs[i]);
    const Circuit big = check::hidden(used, others, 2 * e.devices.size(), random), redrawn = check::disguised(big, random, true);
    const Matcher matcher = matcher_for({e}, options);
    const Result first = matcher.match(big), second = matcher.match(redrawn);
    CHECK(first.matches.size() == 1 && first.matches[0].verdict == Verdict::contains, e.name + ": " + gist(first));
    ++tried;
    if (first.matches.empty() || second.matches.empty() || second.matches[0].verdict != Verdict::contains) continue;
    ++found;
    const Match &x = first.matches[0], &y = second.matches[0];
    same += std::abs(x.score - y.score) < 1e-6 && std::abs(x.shared - y.shared) < 1e-6;
    const std::string wrong = check::objection(e, redrawn, y, random);
    CHECK(wrong.empty(), e.name + ": " + wrong);
  }
  // If there are several places for it, another one may be rated.
  CHECK(tried > 400 && found >= 0.99 * tried && same >= 0.98 * found,
        std::to_string(tried) + " " + std::to_string(found) + " " + std::to_string(same));

  // An output on the supply of the transistor that drives it. That makes a capacitor of it, but not in the example.
  for (const auto& [name, pin] : {std::pair("bias_beta", "iout"), std::pair("ldo", "vout"), std::pair("bandgap", "vbg")}) {
    const Circuit e = from_library(name);
    const Matcher matcher = matcher_for({e}, options);
    for (int k = 0; k < 20; ++k) {
      const Circuit redrawn = check::disguised(tied(e, "vdd", pin), random, true);
      const Result r = matcher.match(redrawn);
      CHECK(r.matches.size() == 1 && r.matches[0].verdict == Verdict::contains, e.name + ": " + gist(r));
      if (r.matches.empty()) continue;
      const std::string wrong = check::objection(e, redrawn, r.matches[0], random);
      CHECK(wrong.empty(), e.name + ": " + wrong);
    }
  }
}

TEST("inside: a changed copy counts if nearly all of it is there") {
  // Ten boxes on ten nets with three pins each, so there are 20 connections.
  const auto ring = [](const std::string& net, std::size_t moved, const std::string& type = "") {
    std::vector<std::string> out;
    for (std::size_t i = 0; i < 10; ++i) {
      const auto at = [&](std::size_t k) { return " " + net + std::to_string(k % 10); };
      // Four pins can go elsewhere. Each of them costs a connection.
      const std::string first = i % 2 == 0 && i / 2 < moved ? " w" + std::to_string(i) : at(i);
      out.push_back((type.empty() ? "box" + std::to_string(i) : type) + first + at(i + 1) + at(i + 3));
    }
    return out;
  };
  const auto inverters = [](int number) {
    std::vector<std::string> out;
    for (int k = 0; k < number; ++k) {
      const std::string pins = " z" + std::to_string(k) + " a" + std::to_string(k);
      out.push_back("pmos" + pins + " vdd");
      out.push_back("nmos" + pins + " vss");
    }
    return out;
  };
  const std::vector<std::string> around = [] {  // the same boxes, wired in another way
    std::vector<std::string> out;
    for (std::size_t i = 0; i < 30; ++i) {
      const auto at = [&](std::size_t k) { return " w" + std::to_string(k % 30); };
      out.push_back("box" + std::to_string(i % 10) + at(i) + at(i + 4) + at(i + 11));
    }
    return out;
  }();
  const std::string pins = "n0 n5 w0 w1 w2 vdd vss";
  const auto found = [&](const std::vector<std::string>& example, const std::vector<std::string>& copy, double evidence = 5) {
    Options options;
    options.evidence = evidence;
    const Result r = matcher_for({drawn("ring", pins, example)}, options).match(drawn("bigger", pins, with(copy, around)));
    if (r.matches.empty()) return std::string("none");
    const Match& m = r.matches[0];
    CHECK(r.status == Status::review && r.matches.size() == 1 && m.score < 65, gist(r));
    return std::string(to_text(m.verdict)) + (m.swapped ? " swapped " : " ") + std::to_string(std::lround(1000 * m.coverage));
  };
  CHECK_EQUAL(found(ring("n", 0), ring("n", 0)), "CONTAINS 1000");
  CHECK_EQUAL(found(ring("n", 0), ring("n", 2)), "CONTAINS VARIANT 900");
  CHECK_EQUAL(found(ring("n", 0), ring("n", 2), 17), "CONTAINS VARIANT 900");
  CHECK_EQUAL(found(ring("n", 0), ring("n", 2), 19), "none", "18 connections are too few");
  CHECK_EQUAL(found(ring("n", 0), ring("n", 4)), "none");
  // With NMOS and PMOS exchanged, it takes more.
  CHECK_EQUAL(found(ring("n", 0, "nmos"), ring("n", 0, "pmos")), "CONTAINS swapped 1000");
  CHECK_EQUAL(found(ring("n", 0, "nmos"), ring("n", 1, "pmos")), "CONTAINS VARIANT swapped 950");
  CHECK_EQUAL(found(ring("n", 0, "nmos"), ring("n", 2, "pmos")), "none");
  // Ordinary gates are no evidence, but the example is not there without them. An inverter makes 1.5 connections.
  CHECK_EQUAL(found(with(ring("n", 0), inverters(1)), ring("n", 0)), "CONTAINS VARIANT 930");
  CHECK_EQUAL(found(with(ring("n", 0), inverters(4)), ring("n", 0)), "none");
  CHECK_EQUAL(found(with(ring("n", 0), inverters(10)), with(ring("n", 2), inverters(10))), "CONTAINS VARIANT 943");
  CHECK_EQUAL(found(with(ring("n", 0), inverters(10)), with(ring("n", 4), inverters(10))), "none", "886, but the ring is not there");
}

TEST("inside: a changed copy is found piece by piece") {
  // Four circuits that share nothing but supplies, or each is connected with the next one by a single net, which is cut in
  // the copy. Either way, there is no path from one of them to the others.
  Random random(41);
  std::vector<Circuit> pool;
  for (const char* file : {"examples", "others"}) {
    for (Circuit& c : check::library(file)) {
      if (c.devices.size() >= 12 && c.devices.size() <= 40) pool.push_back(std::move(c));
    }
  }
  const std::vector<Circuit> around = check::library("variants");
  for (const bool linked : {false, true}) {
    int found = 0;
    constexpr int kTries = 20;
    for (int k = 0; k < kTries; ++k) {
      std::vector<Circuit> parts;
      for (int n = 0; n < 4; ++n) parts.push_back(random.pick(pool));
      const Circuit apart = check::side_by_side(parts);
      Circuit example = apart;
      const auto pins_of = [&](int n) {
        std::vector<std::uint32_t> out;
        for (std::uint32_t i = 0; i < apart.nets.size(); ++i) {
          const bool is_pin = apart.nets[i].port && !check::is_supply(apart.nets[i]);
          if (is_pin && apart.nets[i].name.rfind("p" + std::to_string(n) + "_", 0) == 0) out.push_back(i);
        }
        return out;
      };
      for (int n = 1; linked && n < 4; ++n) example = with_nets_tied(example, random.pick(pins_of(n)), random.pick(pins_of(n + 1)));
      const Circuit copy = linked ? apart : check::changed(apart, random, 2);
      const Result r = matcher_for({example}).match(check::hidden(copy, around, 3 * copy.devices.size(), random));
      found += !r.matches.empty() && r.matches[0].coverage >= 0.85;
    }
    CHECK(found >= kTries - 1, std::to_string(found) + (linked ? " of those that were linked" : " of those that share nothing"));
  }
}

TEST("inside: a changed copy is found next to one that is switched off") {
  Circuit pump = from_library("pll_cp");
  const Circuit off = tied(tied(pump, "vdd", "upb"), "vss", "ibias");
  const Matcher matcher = matcher_for({pump});
  Result r = matcher.match(off);  // on its own, it is the circuit
  CHECK(r.matches.size() == 1 && r.matches[0].verdict == Verdict::contains && r.matches[0].coverage == 1, gist(r));
  Circuit next = off;  // next to something that works, it is not worth more than a note
  const auto in = static_cast<std::uint32_t>(next.nets.size()), out = in + 1;
  next.nets.push_back({"in", Role::signal, true});
  next.nets.push_back({"out", Role::signal, true});
  next.devices.push_back({"mn", "nmos", {out, in, net(off, "vss")}, 1});
  next.devices.push_back({"mp", "pmos", {out, in, net(off, "vdd")}, 1});
  r = matcher.match(next);
  CHECK(r.matches.empty() && !r.notes.empty() && r.notes.back() == "inside it, but too small or too common to be a match: pll_cp", gist(r));

  // The other one has a diode in place of a current mirror. It shares nothing with the first one but the supplies.
  Circuit both = off;
  const auto mirror = std::find_if(pump.devices.begin(), pump.devices.end(), [](const Device& d) { return d.name == "mb2"; });
  mirror->pins[1] = mirror->pins[0];
  std::vector<std::uint32_t> number;
  for (const Net& n : pump.nets) {
    number.push_back(check::is_supply(n) ? net(both, n.name) : static_cast<std::uint32_t>(both.nets.size()));
    if (number.back() == both.nets.size()) both.nets.push_back({n.name + "2", n.role, n.port});
  }
  for (Device d : pump.devices) {
    d.name += "2";
    for (std::uint32_t& pin : d.pins) pin = number[pin];
    both.devices.push_back(std::move(d));
  }
  r = matcher.match(both);
  CHECK(r.status == Status::likely && r.matches.size() == 1 && r.matches[0].coverage > 0.8 && r.matches[0].coverage < 1, gist(r));
}

TEST("inside: a work limit leads to a note, never to a wrong answer") {
  const Circuit latch = from_library("strongarm_sa"), pump = from_library("pll_cp");
  Random random(8);
  const Circuit two = check::embedded(latch, tied(latch, "vss", "clk"), random);
  // Three resistors at every net, or three transistors with the same gate, so they all look the same from close up. But the
  // first of these graphs has no symmetry at all (it is the one of Frucht), and the second one is a prism.
  const auto cubic = [](const std::string& name, const std::vector<std::pair<int, int>>& chords, int ring, bool has_gates = false) {
    std::vector<std::string> list;
    const auto add = [&](int a, int b) {
      const std::string from = " n" + std::to_string(a), to = " n" + std::to_string(b);
      list.push_back(has_gates ? "nmos" + from + " g" + to : "res" + from + to);
    };
    for (int k = 0; k < 12; ++k) add(k, k % ring == ring - 1 ? k + 1 - ring : k + 1);
    for (const auto& [a, b] : chords) add(a, b);
    return drawn(name, "n0 n1 n2 n3 n4 n5 n6 n7 n8 n9 n10 n11", list);
  };
  const std::vector<std::pair<int, int>> no_symmetry{{0, 7}, {1, 11}, {2, 10}, {3, 5}, {4, 9}, {6, 8}};
  const std::vector<std::pair<int, int>> rungs{{0, 6}, {1, 7}, {2, 8}, {3, 9}, {4, 10}, {5, 11}};
  const Circuit frucht = cubic("frucht", no_symmetry, 12), prism = cubic("prism", rungs, 6);
  const Circuit switches = cubic("switches", no_symmetry, 12, true), others = cubic("others", rungs, 6, true);
  struct Case {
    Circuit example, candidate;
    Verdict want;
    Verdict also;  // is true, too, and found sooner
    bool exchanged = false;
  };
  for (const Case& k : {Case{latch, two, Verdict::contains, Verdict::contains}, Case{two, latch, Verdict::part_of, Verdict::part_of},
                        Case{pump, tied(pump, "vss", "ibias"), Verdict::contains, Verdict::part_of},
                        Case{frucht, check::shuffled(frucht, random), Verdict::identical, Verdict::identical},
                        Case{frucht, prism, Verdict::different, Verdict::different},
                        Case{latch, check::upside_down(two), Verdict::contains, Verdict::contains, true},
                        Case{switches, check::upside_down(others), Verdict::different, Verdict::different, true}}) {
    int known = 0, maybe_same = 0, maybe_inside = 0, only_exchanged = 0;
    Verdict last = Verdict::different;
    for (double effort = 1e-7; effort < 2; effort *= effort < 1e-3 ? 1.3 : 30) {
      Options options;
      options.evidence = options.min_score = 0;
      options.compare_function = false;
      options.effort = effort;
      const Result r = matcher_for({k.example}, options).match(k.candidate);
      const std::string about = k.example.name + " and " + k.candidate.name + ", " + std::to_string(effort) + ": " + gist(r);
      const auto has_note = [&](const std::string& question) {
        const std::string note = "the search budget did not suffice to tell whether " + question + ": " + k.example.name;
        const bool only = std::count(r.notes.begin(), r.notes.end(), note + " with NMOS and PMOS exchanged") == 1;
        only_exchanged += only;
        return only || std::count(r.notes.begin(), r.notes.end(), note) == 1;
      };
      const bool same = has_note("it is the same circuit"), inside = has_note("one contains the other");
      const bool is_proof = r.matches.size() == 1 && is_proven(r.matches[0].verdict) && r.matches[0].swapped == k.exchanged;
      last = is_proof ? r.matches[0].verdict : Verdict::different;
      CHECK(!is_proof || ((last == k.want || last == k.also) && !same && !inside), about);
      CHECK(is_proof || same || inside || k.want == Verdict::different, about);
      CHECK((!same && !inside) || r.status != Status::no_match, about);
      maybe_same += same;
      maybe_inside += inside;
      known += !same && !inside;
    }
    CHECK(last == k.want, k.example.name);
    // The same circuit is always found: both copies are put in the same order first.
    const std::string counts = std::to_string(known) + " " + std::to_string(maybe_same) + " " + std::to_string(maybe_inside);
    CHECK(known > 0 && (maybe_same > 0) == (k.want == Verdict::different), k.example.name + ": " + counts);
    CHECK((maybe_inside > 0) == (k.want != Verdict::identical), k.example.name + ": " + counts);
    CHECK((only_exchanged > 0) == k.exchanged, k.example.name + ": " + std::to_string(only_exchanged));
  }
}

TEST("inside: examples that only differ in dummies do not compete with each other") {
  const Circuit latch = from_library("strongarm_sa");
  const std::uint32_t vss = net(latch, "vss"), vdd = net(latch, "vdd");
  Circuit with_dummy = latch, candidate = latch;
  with_dummy.name = "strongarm_sa with a dummy";
  with_dummy.devices.push_back({"dummy", "nmos", {latch.devices[0].pins[0], vss, latch.devices[1].pins[0], vss}, 10});
  candidate.nets.push_back({"z", Role::automatic, true});
  const auto z = static_cast<std::uint32_t>(candidate.nets.size() - 1);
  candidate.devices.push_back({"mn", "nmos", {z, latch.devices[0].pins[0], vss, vss}, 10});
  candidate.devices.push_back({"mp", "pmos", {z, latch.devices[0].pins[0], vdd, vdd}, 20});
  const Result r = matcher_for({latch, with_dummy}).match(candidate);
  CHECK(r.status == Status::likely && r.matches.size() == 2, gist(r));
  for (const Match& m : r.matches) CHECK(m.verdict == Verdict::contains, gist(r));
}

TEST("inside: how much of the bigger circuit is explained, counted by hand") {
  Options options;
  options.min_score = options.evidence = 0;
  options.compare_function = false;
  // k pins on a net make k - 1 connections, see view.h. Each of them counts in full, except in ordinary gates. The third pin
  // of a box leads nowhere. Without one, a ring would be nothing but a way from a net back to itself.
  struct Case {
    std::string about;
    Circuit small, big;
    double kept, total, evidence;
  };
  const std::vector<std::string> ring{"box1 a b u", "box2 b c v", "box3 c a w"};
  const std::vector<Case> cases{
      {"a clean copy", drawn("small", "a b", ring), drawn("big", "a b", with(ring, {"box4 a d", "box5 d b"})), 3, 6, 3},
      {"nothing else is connected", drawn("small", "a b", ring), drawn("big", "a b e", with(ring, {"box4 e"})), 3, 3, 3},
      // That a and b are the same net is not explained.
      {"two pins tied together", drawn("small", "a b", ring),
       drawn("big", "a", {"box1 a a u", "box2 a c v", "box3 c a w", "box4 a d x", "box5 d a y"}), 3, 7, 3},
      // Of the pin of both resistors at x, one half belongs to each of them.
      {"devices that are parallel only there",
       drawn("small", "x y", {"res x m", "res y m", "box1 x z s", "box2 y z t", "box3 m z u"}),
       drawn("big", "x", {"res x m", "res x m", "box1 x z s", "box2 x z t", "box3 m z u", "box4 z w", "box5 w m"}), 4, 8, 4},
      // On its own, the resistor of the small one leads nowhere.
      {"a loose end", drawn("small", "a b", with(ring, {"res a e"})),
       drawn("big", "a b", with(ring, {"res a e", "box4 e d", "box5 d b"})), 4, 7, 4},
      // The switch of the big one is always off. So its last two resistors are in series, and only one of them has a partner.
      // That does not explain the other one. But at e, three devices meet in both circuits.
      {"half of a device", drawn("small", "a g h k", {"res a e", "res e f", "cap e g", "nmos f h k"}),
       drawn("big", "a b g k vss", {"res a e", "res e f", "res f b", "cap e g", "nmos f vss k", "box1 a b u", "box2 b g v"}), 1, 6, 2},
      {"the other half", drawn("small", "a g h k", {"res a e", "res e f", "cap e g", "nmos f h k"}),
       drawn("big", "a b g k vss", {"res a e", "res b f", "res e f", "cap e g", "nmos f vss k", "box1 a b u", "box2 b g v"}), 1, 6, 2},
      // Two transistors with the same gate in a stack are one. The other one is next to ground then, and that is explained:
      // the stack runs to ground in both. But that two pins of the small one are on the supply is not. A supply pin counts
      // for half a connection.
      {"two transistors that are one there",
       drawn("small", "x y k g h i vss", {"nmos x g b", "nmos b h t", "nmos t i vss", "nmos x k y", "box1 x", "box2 y"}),
       drawn("big", "x y h vdd vss", {"nmos x vdd b", "nmos b h t", "nmos t vdd vss", "nmos x vss y", "box1 x", "box2 y"}), 2.5, 3, 2.5},
      // Here it is the other way round. The end of the stack at y is on the net of z there, and that is not explained.
      {"one transistor that is two in the small one", drawn("small", "x y z g", {"nmos x g m", "nmos m g y", "box1 g", "box2 z g t"}),
       drawn("big", "x z g", {"nmos x g z", "box1 g", "box2 z g t", "box3 z"}), 2, 4, 2},
      // Again one gate for two of the small one, g and h. One half of the pin belongs to each of them, however many devices
      // there are: h has one and a half pins then.
      {"a transistor with two fingers", drawn("small", "x y g h", {"nmos x g m", "nmos m h y", "box1 h", "box2 x y"}),
       drawn("big", "x y g", {"nmos x g m", "nmos m g y", "nmos m g y", "box1 g", "box2 x y", "box3 y"}), 2.5, 4, 2.5},
      // An inverter with its output on its input is no ordinary gate, so all 5 connections that it has with the first two
      // boxes and the supplies count. But in the small circuit, it is one, and only the boxes are evidence.
      {"a gate that is none there", drawn("small", "a b vdd vss", {"pmos b a vdd", "nmos b a vss", "box1 a", "box2 b"}),
       drawn("big", "a vdd vss", {"pmos a a vdd", "nmos a a vss", "box1 a", "box2 a", "box3 a"}), 5, 7, 2},
      // Three transistors in series, once the one that is always off is gone. Two of them are there, in another order.
      {"part of a stack in another order", drawn("small", "x y p q", {"box1 x", "nmos x p i", "nmos i q y", "box2 p"}),
       drawn("big", "x z p q r w vss", {"box1 x", "nmos x q j", "nmos j p k", "nmos k r z", "nmos k vss w", "box2 p"}), 3, 4, 3},
  };
  for (const Case& k : cases) {
    const double share = k.kept / k.total, score = std::min(50 * (1 + share), 99.0);
    const Result down = matcher_for({k.small}, options).match(k.big), up = matcher_for({k.big}, options).match(k.small);
    CHECK(down.matches.size() == 1 && up.matches.size() == 1, k.about + ": " + gist(down) + ", " + gist(up));
    if (down.matches.empty() || up.matches.empty()) continue;
    const Match &a = down.matches[0], &b = up.matches[0];
    CHECK(a.verdict == Verdict::contains && b.verdict == Verdict::part_of, k.about + ": " + gist(down) + ", " + gist(up));
    const auto near = [](double x, double y) { return std::abs(x - y) < 1e-9; };
    CHECK(near(a.purity, share) && near(b.coverage, share) && a.coverage == 1 && b.purity == 1,
          k.about + ": " + std::to_string(a.purity * k.total) + " " + std::to_string(b.coverage * k.total));
    CHECK(near(a.score, score) && near(b.score, score), k.about + ": " + std::to_string(a.score) + " " + std::to_string(b.score));
    CHECK(near(a.shared, k.evidence) && near(b.shared, k.evidence),
          k.about + ": " + std::to_string(a.shared) + " " + std::to_string(b.shared));
  }

  // If the example is hardly more than a gate itself (less than 40 % of what makes a match), what counts as evidence is
  // outside the gates of the candidate.
  options.evidence = 6;
  const std::vector<Case> tiny{
      {"the same inverter", drawn("small", "a b vdd vss", {"pmos b a vdd", "nmos b a vss"}),
       drawn("big", "a vdd vss", {"pmos a a vdd", "nmos a a vss", "box3 a"}), 3, 5, 3},
      {"half of a resistor", drawn("small", "g h k", {"res e f", "cap e g", "nmos f h k"}),
       drawn("big", "b g k vss", {"res e f", "res f b", "cap e g", "nmos f vss k", "box1 e b u", "box2 b g v"}), 0, 5, 1},
      {"an inductor that leads nowhere in the example", drawn("small", "a e", {"res a e", "ind a h"}),
       drawn("big", "a e", {"res a e", "ind a h", "box1 h e s", "box2 a e t"}), 1, 5, 1},
  };
  for (const Case& k : tiny) {
    const Result r = matcher_for({k.small}, options).match(k.big);
    CHECK(r.matches.size() == 1 && r.matches[0].verdict == Verdict::contains, k.about + ": " + gist(r));
    if (r.matches.empty()) continue;
    const Match& m = r.matches[0];
    CHECK(std::abs(m.purity - k.kept / k.total) < 1e-9 && std::abs(m.shared - k.evidence) < 1e-9,
          k.about + ": " + std::to_string(m.purity * k.total) + " " + std::to_string(m.shared));
  }
}

TEST("inside: sizes of devices that share a place add up as in parallel") {
  Options options;
  options.min_score = options.evidence = 0;
  const std::vector<std::string> frame{"box1 x z s", "box2 y z t", "box3 m z u"}, tied{"box1 x z s", "box2 x z t", "box3 m z u"};
  struct Case {
    std::vector<std::string> small, big;
    double agreement;
  };
  for (const Case& k : std::vector<Case>{{{"res x m 1000", "res y m 3000"}, {"res x m 1000", "res m x 3000"}, 1},
                                         {{"res x m 1000", "res y m 3000"}, {"res x m 1500", "res x m 500"}, 0.5},
                                         {{"cap x m 1", "cap y m 3"}, {"cap m x 2", "cap x m 2"}, 1},
                                         {{"cap x m 1", "cap y m 3"}, {"cap x m 1", "cap x m 1"}, 0.5},
                                         {{"nmos x z m 1", "nmos y z m 3"}, {"nmos x z m 3", "nmos x z m 1"}, 1},
                                         {{"nmos x z m 1", "nmos y z m 3"}, {"nmos m z x 6", "nmos x z m 2"}, 0.5}}) {
    const Circuit small = drawn("small", "x y", with(frame, k.small));
    const Circuit big = drawn("big", "x", with(with(tied, k.big), {"box4 z w", "box5 w m"}));
    for (const auto& [example, candidate] : {std::pair(small, big), std::pair(big, small)}) {
      const Result r = matcher_for({example}, options).match(candidate);
      CHECK(r.matches.size() == 1 && is_proven(r.matches[0].verdict), k.small[0] + ": " + gist(r));
      if (r.matches.empty()) continue;
      CHECK(std::abs(r.matches[0].size_agreement - k.agreement) < 1e-9,
            k.small[0] + " " + example.name + ": " + std::to_string(r.matches[0].size_agreement));
    }
  }
}
