#include "spice_cells.h"

#include <cstddef>

const char* const SpiceCells::kReader =
    "SPICE files are read by the small reader of this project. It knows devices, cells and parameters. For everything\n"
    "else that HSPICE can do, build this program with netlist-db (see the README).\n";

struct SpiceCells::State {
  sgm::SpiceReader reader;
  std::vector<sgm::SpiceReader::Cell> cells;
  std::size_t wanted = 0, next = 0;
};

// All files are read at once, because cells can call each other across files.
SpiceCells::SpiceCells(const std::vector<std::string>& files, const std::vector<std::string>& library,
                       const sgm::SpiceOptions& options, int)
    : state_(new State{sgm::SpiceReader(options), {}}) {
  for (const std::string& file : files) state_->reader.read_file(file);
  state_->wanted = state_->reader.cells().size();
  for (const std::string& file : library) state_->reader.read_file(file);
  state_->cells = state_->reader.cells();
}

SpiceCells::~SpiceCells() = default;

std::optional<SpiceCells::Item> SpiceCells::next() {
  if (state_->next == state_->wanted) return {};
  const std::size_t number = state_->next++;
  return Item{state_->cells[number], [this, number] { return state_->reader.flatten(number); }};
}

std::vector<std::string> SpiceCells::notes() const { return state_->reader.notes(); }
std::vector<std::string> SpiceCells::undefined() const { return state_->reader.undefined(); }
