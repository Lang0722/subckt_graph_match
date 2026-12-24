// Files and folders as one sequence of circuits.
#pragma once

#include <cstddef>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "sgm/json.h"
#include "sgm/spice.h"
#include "spice_cells.h"

class Netlists {
 public:
  /// `library` holds more SPICE files with cells that are called, but not wanted themselves. With `top_only`, cells that
  /// another one calls are not wanted either, nor those from include files. Throws std::runtime_error if a file cannot
  /// be read.
  Netlists(const std::vector<std::string>& paths, const std::vector<std::string>& library,
           const sgm::SpiceOptions& options, int threads, bool top_only);

  /// Returns a function that loads the next circuit, or an empty one at the end. The loaders may run in other threads,
  /// but not longer than this object lives. They return a circuit without devices if something is wrong with it.
  std::function<sgm::Circuit()> next();

  /// What was wrong, and what looked suspicious. Complete once all circuits are loaded.
  std::vector<std::string> problems() const;
  std::vector<std::string> notes() const;
  /// Cells that are called but defined nowhere.
  std::vector<std::string> undefined() const;

 private:
  void problem(const std::string& circuit, const char* what);

  std::unique_ptr<SpiceCells> spice_;  // if there are SPICE files
  std::vector<std::string> json_files_;
  std::size_t next_file_ = 0, number_ = 0;  // of the circuit in its file
  std::ifstream json_;
  std::unique_ptr<sgm::JsonStream> stream_;
  bool top_only_;
  std::vector<std::string> only_used_;  // by the others
  mutable std::mutex mutex_;
  std::vector<std::string> problems_;
};
