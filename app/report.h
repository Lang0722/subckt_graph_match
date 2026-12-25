// What the tool prints and writes.
#pragma once

#include <array>
#include <cstddef>
#include <fstream>
#include <iosfwd>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "sgm/matcher.h"

inline constexpr std::array kAllStatuses = {sgm::Status::same, sgm::Status::same_function, sgm::Status::likely,
                                            sgm::Status::review, sgm::Status::no_match};

/// Results by example. Holds only what is shown, so it stays small however many candidates there are.
class Summary {
 public:
  /// `types`: the types of matches that were asked for, in words. Empty = all of them.
  Summary(std::size_t top, std::string types) : top_(top), types_(std::move(types)) {}
  void add_example(const sgm::Circuit& circuit, const sgm::DeviceCount& devices);
  void add(const sgm::Result& result);

  /// One of the best candidates of an example.
  struct Hit {
    std::string candidate;
    sgm::Status status;
    std::string best_example;  ///< of this candidate. Empty if it is this one
    sgm::Match match;
  };
  struct Example {
    std::string name;
    std::size_t devices;
    std::vector<std::string> ports;
    std::vector<Hit> hits;  ///< best first
    std::size_t more = 0;   ///< candidates that are not among the hits for lack of room
    std::array<std::size_t, kAllStatuses.size()> count{};  ///< candidates that have it as their best example
  };
  /// One line per candidate.
  struct Row {
    std::string candidate;
    std::size_t devices;
    sgm::Status status;
    std::string example, score, verdict, second;  ///< empty if there is none
  };
  static constexpr std::size_t kMostRows = 5000;

  const std::vector<Example>& examples() const { return examples_; }
  /// Who asks for some types of matches does not want to see the candidates without one. They are only counted.
  bool lists(const sgm::Result& result) const { return types_.empty() || result.status != sgm::Status::no_match; }
  /// The candidates that are to be listed, but only the first kMostRows that match something if there are more.
  const std::vector<Row>& rows() const { return types_.empty() && candidates_ <= kMostRows ? rows_ : matched_; }
  const std::string& types() const { return types_; }
  std::size_t candidates() const { return candidates_; }
  std::size_t count(sgm::Status status) const { return count_[static_cast<std::size_t>(status)]; }

 private:
  std::size_t top_;
  std::string types_;
  std::vector<Example> examples_;
  std::vector<Row> rows_, matched_;
  std::array<std::size_t, kAllStatuses.size()> count_{};
  std::size_t candidates_ = 0;
};

void print(std::ostream& out, const Summary& summary);
void write_html(const std::string& path, const Summary& summary);

/// One line per candidate and match. Candidates without a match get a line, too.
class CsvFile {
 public:
  explicit CsvFile(const std::string& path);
  void add(const sgm::Result& result);

 private:
  std::ofstream out_;
};

/// Compares results with a CSV file of known answers: candidate,example. The example is "none" if nothing should match,
/// and "a|b" if both are right.
class Truth {
 public:
  explicit Truth(const std::string& path);
  void check(const sgm::Result& result);
  void print(std::ostream& out) const;

 private:
  std::map<std::string, std::string> known_;  // in lower case
  std::size_t right_ = 0, related_ = 0, rejected_ = 0, unrelated_ = 0;
  std::vector<std::string> mistakes_;
};

/// Opens a file for writing. Throws std::runtime_error if that fails.
std::ofstream open_output(const std::string& path);

std::string fixed(double value, int digits);
