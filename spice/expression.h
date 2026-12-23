// Numbers and parameter expressions, as they are written in netlists. All text is in lower case.
#pragma once

#include <optional>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace sgm {

/// A plain number such as 1e-6, 0.5u, 1.5meg or 10kohm.
std::optional<double> spice_number(std::string_view text);

struct Parameter {
  std::string_view name, text;
};

/// Where the names in an expression get their values from. The first place that knows a name wins.
struct Scope {
  std::vector<std::pair<std::string_view, double>> given;  ///< by the call of the cell
  const std::vector<Parameter>* own = nullptr;             ///< of the cell itself
  const std::unordered_map<std::string_view, std::string_view>* global = nullptr;
};

/// A number, or an expression such as 'wn*2'. Nothing if it refers to something unknown.
std::optional<double> spice_value(std::string_view text, const Scope& scope);

}  // namespace sgm
