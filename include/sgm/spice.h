// Reads SPICE netlists (HSPICE, CDL and similar), so that the matcher can be used without another tool.
//
// This is an aid, kept apart from the matcher in a library of its own: all it does is to fill in Circuit objects. It
// reads devices, subcircuits, parameters and include files. Analyses, options and model libraries are skipped.
#pragma once

#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "sgm/circuit.h"

namespace sgm {

struct SpiceOptions {
  /// The device type of models and cells that the reader would judge wrongly: {"my_macro", "nmos"}. With the type "block"
  /// a cell is not looked into. It is a closed box, see box_type().
  std::map<std::string, std::string> models;

  /// Nets that are the same in every cell, besides those in .global and the usual names of supplies. '*' stands for any
  /// characters.
  std::vector<std::string> global_nets;

  double short_ohms = 1;                ///< resistors up to this value are wires
  std::size_t max_devices = 1'000'000;  ///< in one circuit, after all calls have been replaced by what they call
};

/// The device type of a cell that is a closed box: the name of the cell in lower case, with "x:" in front if that is
/// also the name of a standard type. Tell DeviceTypes which of its pins are interchangeable.
std::string box_type(std::string_view cell);

class SpiceReader {
 public:
  explicit SpiceReader(const SpiceOptions& options = {});
  ~SpiceReader();
  SpiceReader(SpiceReader&&) noexcept;
  SpiceReader& operator=(SpiceReader&&) noexcept;

  /// Adds the cells of a file and of the files that it includes. Throws std::runtime_error if it cannot be read.
  void read_file(const std::string& path);
  /// The same for a text in memory. `path` is its name in reports, and where include files are looked for.
  void read_text(std::string_view text, const std::string& path);

  struct Cell {
    std::string name;
    std::string source;     ///< file and line
    bool called = false;    ///< another cell contains it
    bool wrapper = false;   ///< the model of one transistor in a PDK, no circuit of its own
    bool included = false;  ///< from an include file, while the file that includes it has circuits of its own
  };
  /// All cells so far, in the order in which they were read. The lines outside of any .subckt are a cell with the name of
  /// the file, unless they only call one of the others.
  std::vector<Cell> cells() const;

  /// The devices of a cell, with every call replaced by what it calls. A cell is looked for in the same file first, and
  /// then in all others. May be called from several threads. Throws std::length_error beyond SpiceOptions::max_devices.
  Circuit flatten(std::size_t cell) const;

  /// What looked suspicious, while reading and while flattening.
  std::vector<std::string> notes() const;
  /// Cells that are called but defined nowhere. They become closed boxes. Known after flattening.
  std::vector<std::string> undefined() const;

 private:
  class Library;
  std::unique_ptr<Library> library_;
};

}  // namespace sgm
