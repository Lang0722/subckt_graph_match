// How to use the matcher from your own program, without any netlist file.
// Your parser or database fills in the circuits; here they are written out.
#include <cstdio>
#include <vector>

#include "sgm/matcher.h"

using sgm::Circuit;
using sgm::CircuitBuilder;
using sgm::Role;

/// An amplifier with five transistors. Net and device names are only for the reports, the sizes are W/L.
Circuit amplifier() {
  return CircuitBuilder("ota")
      .port("inp").port("inn").port("out").port("ibias")
      .port("vdd", Role::power).port("vss", Role::ground)  // say so if you know it, otherwise names like vdd tell
      .device("nmos", "m1", {"x", "inp", "tail", "vss"}, 20)  // drain, gate, source, bulk
      .device("nmos", "m2", {"out", "inn", "tail", "vss"}, 20)
      .device("pmos", "m3", {"x", "x", "vdd", "vdd"}, 10)
      .device("pmos", "m4", {"out", "x", "vdd", "vdd"}, 10)
      .device("nmos", "m5", {"tail", "ibias", "vss", "vss"}, 40)
      .build();
}

/// The same with other names, m5 as two fingers, and a transistor that turns it off.
Circuit block_a() {
  return CircuitBuilder("block_a")
      .port("p1").port("p2").port("p3").port("p4").port("p5").port("avdd").port("avss")
      .device("pmos", "q7", {"p3", "n1", "avdd", "avdd"}, 8)
      .device("pmos", "q8", {"n1", "n1", "avdd", "avdd"}, 8)
      .device("nmos", "q1", {"n2", "p4", "avss", "avss"}, 15)
      .device("nmos", "q2", {"avss", "p4", "n2", "avss"}, 15)
      .device("nmos", "q3", {"p3", "p2", "n2", "avss"}, 12)
      .device("nmos", "q4", {"n1", "p1", "n2", "avss"}, 12)
      .device("nmos", "q5", {"p4", "p5", "avss", "avss"}, 5)
      .build();
}

Circuit block_b() {
  return CircuitBuilder("block_b")
      .port("a").port("z").port("vdd").port("vss")
      .device("nmos", "mn", {"z", "a", "vss", "vss"}, 5)
      .device("pmos", "mp", {"z", "a", "vdd", "vdd"}, 10)
      .build();
}

int main() {
  sgm::Matcher matcher;
  matcher.add_example(amplifier());

  // For many candidates: they are loaded and compared on all cores, and never all in memory at once.
  using Load = Circuit (*)();
  const std::vector<Load> candidates = {amplifier, block_a, block_b};
  std::size_t next = 0;
  matcher.match_stream(
      [&]() -> sgm::Matcher::Loader {
        if (next == candidates.size()) return nullptr;  // the end
        return candidates[next++];
      },
      [](sgm::Result&& r) {  // called in the order of the candidates
        std::printf("%s: %s\n", r.candidate.c_str(), to_text(r.status));
        for (const sgm::Match& m : r.matches) {
          std::printf("  %s %s, score %.1f\n", to_text(m.verdict), m.name.c_str(), m.score);
          for (const auto& [theirs, ours] : m.nets) std::printf("    net %s = %s\n", theirs.c_str(), ours.c_str());
          for (const sgm::DeviceGroup& d : m.extra) std::printf("    extra: %s, gate at %s\n", d.label().c_str(), d.gate.c_str());
        }
      });
  return 0;
}
