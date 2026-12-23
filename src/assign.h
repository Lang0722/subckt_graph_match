// The assignment problem: pair rows with columns so that the chosen entries add up to the largest total.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace sgm {

/// An exact solver for sparse tables, by shortest augmenting paths with prices. Rows and columns may stay alone.
class Assignment {
 public:
  /// Starts a new table.
  void clear(std::size_t columns);
  /// Adds an entry to the last row. The weight has to be positive. At most one entry per row and column.
  void entry(std::uint32_t column, double weight) { entries_.push_back({column, weight}); }
  void end_row() { first_.push_back(static_cast<std::uint32_t>(entries_.size())); }
  std::size_t rows() const { return first_.size() - 1; }

  void solve();
  /// The column of each row, or kNone.
  const std::vector<std::uint32_t>& partner() const { return partner_; }

 private:
  struct Entry {
    std::uint32_t column;
    double weight;
  };
  struct Reach {
    double distance;
    std::uint32_t column;
    bool operator<(const Reach& other) const {  // for a heap with the nearest column on top
      return distance != other.distance ? distance > other.distance : column > other.column;
    }
  };
  void add(std::uint32_t row);

  std::vector<std::uint32_t> first_{0};
  std::vector<Entry> entries_;
  std::vector<std::uint32_t> partner_, row_of_;
  // No entry is worth more than the prices of its row and its column together, and chosen ones are worth exactly that.
  std::vector<double> row_price_, column_price_;
  // scratch
  std::vector<double> distance_;
  std::vector<std::uint32_t> previous_, reached_;
  std::vector<Reach> heap_, visited_;
};

}  // namespace sgm
