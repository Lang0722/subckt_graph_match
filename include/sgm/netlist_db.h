// Circuits from netlist-db (https://github.com/Lang0722/netlist-db), a front end for HSPICE netlists.
//
// netlist-db reads the netlists and computes every value. This turns its result into the input of the matcher:
//
//     const spice::Deck deck = spice::parse_deck({"opamps.sp"});
//     const spice::Netlist netlist = spice::build_netlist(deck, 0);
//     const sgm::NetlistDbReader reader;
//     for (const auto& cell : reader.cells(deck, 0)) matcher.add_example(reader.flatten(netlist, cell));
//
// The types and sizes of the devices follow the same rules as with SpiceReader (spice.h). All functions may be called
// from several threads.
#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "sgm/circuit.h"
#include "sgm/spice.h"
#include "spice/design.h"

namespace sgm {

class NetlistDbReader {
 public:
  /// `library` holds files with cells for netlists that call them without defining them. Throws std::runtime_error if
  /// one of the files cannot be read.
  explicit NetlistDbReader(const SpiceOptions& options = {}, const std::vector<std::string>& library = {});
  ~NetlistDbReader();
  NetlistDbReader(NetlistDbReader&&) noexcept;
  NetlistDbReader& operator=(NetlistDbReader&&) noexcept;

  struct Cell : SpiceReader::Cell {
    bool top_level = false;  ///< it stands for the lines outside of any .subckt
  };

  /// The circuits in a top file of the deck and in the files that it includes, but not in the sections of a .lib. A
  /// definition inside of another .subckt is a part of that one. Lines outside of any .subckt count as well, unless
  /// they only call one of the cells. `wanted` can leave out the cells of an included file, for example because they
  /// are known from another netlist. Throws std::runtime_error if the top file could not be read.
  std::vector<Cell> cells(const spice::Deck& deck, std::size_t top,
                          const std::function<bool(const std::string& file)>& wanted = {}) const;

  /// The devices of a cell, with every call replaced by what it calls and the parameters at their defaults. `netlist` is
  /// the one of the same top file. Throws std::length_error beyond SpiceOptions::max_devices.
  Circuit flatten(const spice::Netlist& netlist, const Cell& cell) const;

  /// The same for a circuit that you have elaborated yourself, from its root on. The circuit has no name if the root is
  /// the top level.
  Circuit flatten(const spice::Circuit& circuit) const;

  /// What looked suspicious so far.
  std::vector<std::string> notes() const;
  /// Cells that are called but defined nowhere. They become closed boxes.
  std::vector<std::string> undefined() const;

 private:
  struct State;
  std::unique_ptr<State> state_;
};

}  // namespace sgm
