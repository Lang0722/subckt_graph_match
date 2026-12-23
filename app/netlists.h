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

class Netlists {
 public:
  /// Reads all SPICE files, because cells can call each other across files. JSON files are read one circuit at a time.
  /// `library` holds more SPICE files with cells that are called, but not wanted themselves. With `top_only`, cells that
  /// another one calls are not wanted either. Throws std::runtime_error if a file cannot be read.
  Netlists(const std::vector<std::string>& paths, const std::vector<std::string>& library,
           const sgm::SpiceOptions& options, bool top_only);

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

  std::unique_ptr<sgm::SpiceReader> spice_;
  std::vector<sgm::SpiceReader::Cell> cells_;
  std::size_t wanted_ = 0, next_cell_ = 0;
  std::vector<std::string> json_files_;
  std::size_t next_file_ = 0, number_ = 0;  // of the circuit in its file
  std::ifstream json_;
  std::unique_ptr<sgm::JsonStream> stream_;
  bool top_only_;
  std::vector<std::string> only_called_;
  mutable std::mutex mutex_;
  std::vector<std::string> problems_;
};
