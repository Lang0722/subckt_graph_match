#include "assign.h"

#include <algorithm>
#include <limits>

#include "graph.h"

namespace sgm {
namespace {
constexpr double kFar = std::numeric_limits<double>::infinity();
}

void Assignment::clear(std::size_t columns) {
  for (const Entry& e : entries_) {  // only these columns can have been used
    row_of_[e.column] = kNone;
    column_price_[e.column] = 0;
  }
  first_.assign(1, 0);
  entries_.clear();
  if (columns <= row_of_.size()) return;
  row_of_.resize(columns, kNone);
  column_price_.resize(columns, 0);
  distance_.resize(columns, kFar);
  previous_.resize(columns);
}

void Assignment::solve() {
  partner_.assign(rows(), kNone);
  row_price_.assign(rows(), 0);
  for (std::uint32_t r = 0; r < rows(); ++r) add(r);
}

/// Finds the cheapest way to fit in one more row: it takes a column, whose row moves on to another column, and so on,
/// until a free column is reached or a row is better left alone.
void Assignment::add(std::uint32_t start) {
  double best = 0;
  std::uint32_t best_column = kNone;
  for (std::uint32_t k = first_[start]; k < first_[start + 1]; ++k) {
    const double worth = entries_[k].weight - column_price_[entries_[k].column];
    if (worth > best) {
      best = worth;
      best_column = entries_[k].column;
    }
  }
  row_price_[start] = best;
  if (best_column == kNone) return;
  if (row_of_[best_column] == kNone) {
    partner_[start] = best_column;
    row_of_[best_column] = start;
    return;
  }

  heap_.clear();
  visited_.clear();
  reached_.clear();
  double end = best;  // the cost of the best way so far: leave `start` alone
  std::uint32_t end_row = start, end_column = kNone;
  std::uint32_t row = start;
  double at = 0;
  for (;;) {
    for (std::uint32_t k = first_[row]; k < first_[row + 1]; ++k) {
      const std::uint32_t c = entries_[k].column;
      const double distance = at + (row_price_[row] + column_price_[c] - entries_[k].weight);
      if (distance >= distance_[c] || distance >= end) continue;
      if (distance_[c] == kFar) reached_.push_back(c);
      distance_[c] = distance;
      previous_[c] = row;
      if (row_of_[c] == kNone) {
        end = distance;
        end_column = c;
      } else {
        heap_.push_back({distance, c});
        std::push_heap(heap_.begin(), heap_.end());
      }
    }
    Reach next{kFar, kNone};
    while (!heap_.empty()) {
      std::pop_heap(heap_.begin(), heap_.end());
      next = heap_.back();
      heap_.pop_back();
      if (next.distance == distance_[next.column]) break;  // otherwise a shorter way was found since
      next = {kFar, kNone};
    }
    if (next.distance >= end) break;
    visited_.push_back(next);
    distance_[next.column] = -kFar;  // rounding must not lead back here
    row = row_of_[next.column];
    at = next.distance;
    if (at + row_price_[row] < end) {
      end = at + row_price_[row];
      end_row = row;
      end_column = kNone;
    }
  }

  row_price_[start] -= end;
  for (const Reach& v : visited_) {
    column_price_[v.column] += end - v.distance;
    row_price_[row_of_[v.column]] -= end - v.distance;
  }
  for (const std::uint32_t c : reached_) distance_[c] = kFar;
  std::uint32_t column = end_column;
  if (column == kNone) {
    if (end_row == start) return;
    column = partner_[end_row];
    partner_[end_row] = kNone;
  }
  for (std::uint32_t r = kNone; r != start;) {
    r = previous_[column];
    std::swap(partner_[r], column);
    row_of_[partner_[r]] = r;
  }
}

}  // namespace sgm
