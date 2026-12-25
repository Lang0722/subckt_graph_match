// Transistors in series, seen in two ways.
//
// Chains keep the order and the inner nets and are used for scoring. Trees forget the order, because it does not change
// what a stack does, and are used for proofs.
#pragma once

#include <functional>
#include <vector>

#include "clean.h"

namespace sgm {

/// A device as it is compared and reported. Units that turn out to do the same job inside a stack share one part.
struct Part {
  std::uint32_t unit;  ///< one of the units it stands for, see Parts::for_each_unit()
  NetId gate;          ///< kNone if it has no gate
  double size;
  Extent extent;       ///< how many devices it stands for
};

struct Parts {
  std::vector<Part> list;
  Groups merged;  ///< over Cleaned::units
  std::vector<std::vector<std::uint32_t>> shared;  ///< the units of the last parts. Other parts can have some of them, too

  std::size_t first_shared() const { return list.size() - shared.size(); }
  /// Calls f(unit) for every unit that a part stands for.
  template <class F>
  void for_each_unit(std::uint32_t number, F&& f) const {
    if (number < first_shared()) return merged.for_each(list[number].unit, f);
    for (const std::uint32_t unit : shared[number - first_shared()]) f(unit);
  }
};

/// Every unit is a part of its own.
Parts single_parts(const Cleaned& circuit);

/// The numbers of the original devices that a part stands for, in ascending order.
std::vector<std::uint32_t> devices_of(const Cleaned& circuit, const Parts& parts, std::uint32_t number);
/// A part with the names of the original devices, for reports.
DeviceGroup describe(const Cleaned& circuit, const Parts& parts, std::uint32_t number);

/// Transistors in series from net a to net b, with the nets between them.
struct Chain {
  std::uint64_t label;
  NetId a, b;
  std::uint32_t first;       ///< its transistors are parts.list[first], first + 1 ...
  std::vector<NetId> inner;  ///< one net less than it has transistors
};

struct Chains {
  std::vector<Chain> list;
  Parts parts;             ///< the transistors of all chains, followed by all other units
  std::uint32_t others;    ///< first part that is not in a chain
};
Chains find_chains(const Cleaned& circuit);

/// A series/parallel network between two nets. The members of a group have no order.
struct Tree {
  enum class Kind : std::uint8_t { part, series, parallel };
  Kind kind;
  std::uint64_t key;                   ///< equal for equal trees of the same circuit
  std::uint32_t part;                  ///< if kind == part: index into parts.list
  std::vector<std::uint32_t> members;  ///< otherwise: indices into Trees::nodes, sorted by key
};

struct Trees {
  struct Root {
    std::uint64_t label;
    NetId a, b;
    std::uint32_t node;
    std::uint64_t shape;  ///< equal for trees that only differ in their gates
    std::uint32_t wide;   ///< how many equal stacks side by side it stands for
    bool repeats_gates;   ///< a gate is there more than once: at two transistors, or at one that stands for several
  };
  struct Alternative {
    std::vector<NetId> inner;           ///< the nets inside of it
    std::vector<std::uint32_t> rivals;  ///< alternatives that it excludes: they have a device or an inner net in common
  };
  std::vector<Tree> nodes;
  std::vector<Root> roots;
  Parts parts;           ///< transistors, all other units, and the parts of the alternatives. Merged ones are in no tree
  std::uint32_t others;  ///< first part that is not a transistor
  std::vector<Alternative> alternatives;  ///< these are the last roots, see add_alternatives()

  std::size_t first_alternative() const { return roots.size() - alternatives.size(); }  ///< among the roots
};
Trees find_trees(const Cleaned& circuit);

/// Something that does nothing splits a stack if it is connected to one of the nets inside. It can be a dummy, or belong to
/// a part of the circuit that is switched off because its pins are tied. Nobody can tell. So this adds every stack that
/// there would be without some of these devices. If there are very many of them in one place, not every choice is tried.
///
/// Stacks that share an inner net exclude each other, except if they are there side by side, as in (a + b)(a + b). And equal
/// stacks side by side are one in the usual drawing. Where it matters, the single ones are among the alternatives, too.
///
/// A resistor or a capacitor in series is such an alternative, too: a stack of one part without a gate.
void add_alternatives(const Cleaned& circuit, Trees& trees);

/// Calls f(part) for every transistor of a tree.
template <class F>
void for_each_part(const Trees& trees, std::uint32_t node, F&& f) {
  const Tree& t = trees.nodes[node];
  if (t.kind == Tree::Kind::part) return f(t.part);
  for (const std::uint32_t member : t.members) for_each_part(trees, member, f);
}

/// A transistor of a stack, and those that it is made of if one stack is the image of another one.
struct Image {
  std::uint32_t part;
  Extent extent;                    ///< of these
  std::vector<std::uint32_t> from;  ///< parts of the other one
};
/// If the gates of a stack are connected to other nets, some of them may be the same net. Then transistors merge, and what
/// is left is a stack again, or a single transistor. Is it that other stack? Then `out` tells which transistor is which.
/// `gate` gives the new net for each part.
bool find_image(const Trees& from, const Trees::Root& stack, const std::function<NetId(std::uint32_t)>& gate,
                const Trees& to, const Trees::Root& other, std::vector<Image>& out);

}  // namespace sgm
