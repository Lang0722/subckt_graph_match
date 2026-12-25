// The command line of subckt_match.
#pragma once

#include <cstddef>
#include <stdexcept>
#include <string>
#include <vector>

#include "sgm/matcher.h"
#include "sgm/spice.h"

struct Arguments {
  std::vector<std::string> examples, candidates, library;  // files and folders
  bool all_examples = false;
  std::string csv, json, html, truth;  // files, empty = not wanted
  std::string show, export_to;
  std::size_t top = 5;  // candidates listed per example
  std::string types;    // options.only in words
  bool help = false;
  sgm::Options options;
  sgm::SpiceOptions spice;
};

struct UsageError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

extern const char* const kHelp;

/// Throws UsageError. `words` is the command line without the name of the program.
Arguments parse_arguments(const std::vector<std::string>& words);
