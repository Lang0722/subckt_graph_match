// Which nets are supplies, judged from their names.
#pragma once

#include <string_view>

#include "sgm/circuit.h"
#include "sgm/matcher.h"

namespace sgm {

/// power or ground if the name says so, otherwise automatic.
Role role_from_name(std::string_view name, const Options& options);

/// True for names that mean a supply even on a net that is not a pin of the circuit: "vdd", "gnd!", "0" ...
bool is_global_supply(std::string_view name, const Options& options);

}  // namespace sgm
