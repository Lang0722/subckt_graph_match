// Ordinary CMOS gates: what every logic circuit is made of.
#pragma once

#include <cstdint>
#include <vector>

#include "clean.h"

namespace sgm {

/// For each unit, the number of the ordinary CMOS gate it belongs to, or kNone. In such a gate, a network of NMOS connects
/// the output with ground, a network of PMOS connects it with power, every input drives as many of the one as of the
/// other, and nothing else touches the nets inside. What else is connected with the output does not matter.
std::vector<std::uint32_t> ordinary_gates(const Cleaned& circuit);

}  // namespace sgm
