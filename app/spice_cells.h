// The circuits in SPICE files, one after the other.
//
// There are two implementations, and CMake chooses one: spice_cells_netlist_db.cpp if netlist-db is there, and
// spice_cells.cpp with the small reader of this project if not.
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "sgm/spice.h"

class SpiceCells {
 public:
  /// `library` holds more files with cells that are called, but not wanted themselves. `threads` is the most to use, 0 =
  /// one per core. Throws std::runtime_error if a file cannot be read.
  SpiceCells(const std::vector<std::string>& files, const std::vector<std::string>& library,
             const sgm::SpiceOptions& options, int threads);
  ~SpiceCells();

  struct Item {
    sgm::SpiceReader::Cell cell;
    /// May run in another thread, but not longer than the SpiceCells live. Throws std::length_error if the circuit is
    /// too large.
    std::function<sgm::Circuit()> load;
  };
  /// Nothing at the end.
  std::optional<Item> next();

  /// Complete once all circuits are loaded.
  std::vector<std::string> notes() const;
  std::vector<std::string> undefined() const;

  /// Tells the user how netlists are read.
  static const char* const kReader;

 private:
  struct State;
  std::unique_ptr<State> state_;
};
