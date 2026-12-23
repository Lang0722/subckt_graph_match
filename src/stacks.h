// Transistors in series, seen in two ways.
//
// Chains keep the order and the inner nets and are used for scoring. Trees forget the order, because it does not change
// what a stack does, and are used for proofs.
#pragma once

#include <vector>

#include "clean.h"

namespace sgm {

/// A device as it is compared and reported. Units that turn out to do the same job inside a stack share one part.
struct Part {
  std::uint32_t unit;  ///< one of the units it stands for, see Parts::merged
  NetId gate;          ///< kNone if it has no gate
  double size;
};

struct Parts {
  std::vector<Part> list;
  Groups merged;  ///< over Cleaned::units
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
  };
  std::vector<Tree> nodes;
  std::vector<Root> roots;
  Parts parts;           ///< transistors, followed by all other units. Merged ones are no longer in a tree.
  std::uint32_t others;  ///< first part that is not a transistor
};
Trees find_trees(const Cleaned& circuit);

}  // namespace sgm
