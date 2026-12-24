// Netlists for the tests of the readers. All readers have to understand them in the same way.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "sgm/circuit.h"
#include "sgm/spice.h"

namespace check {

/// One circuit, the cell "t" or "T", written down in many ways.
struct Spelling {
  std::string about, text;
};
extern const std::string kReference;  // the plainest one
const std::vector<Spelling>& spellings();
/// With a small change that makes it another circuit.
std::vector<Spelling> changed_spellings();

bool is_reference(const sgm::Circuit& circuit);

/// Files, and the cells that a reader has to find in them.
struct FileWithCells {
  std::string about, text, cells;
};
const std::vector<FileWithCells>& files_with_cells();
extern const std::string kIncluded;  // the file "cells.inc" that they include
/// The name of a cell and what is known about it, such as "inv called included".
std::string described(const sgm::SpiceReader::Cell& cell);

/// The text with `from`, which has to be there, replaced once.
std::string replaced(std::string text, const std::string& from, const std::string& to);

/// A new folder, which is removed at the end.
class ScratchFolder {
 public:
  ScratchFolder();
  ~ScratchFolder();
  ScratchFolder(const ScratchFolder&) = delete;
  ScratchFolder& operator=(const ScratchFolder&) = delete;

  std::string path(const std::string& name) const { return (path_ / name).string(); }
  /// Writes a file and returns its path.
  std::string save(const std::string& name, const std::string& text) const;

 private:
  std::filesystem::path path_;
};

}  // namespace check
