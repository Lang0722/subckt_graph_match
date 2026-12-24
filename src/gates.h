// Ordinary CMOS gates: what every logic circuit is made of.
#pragma once

#include <cstdint>
#include <vector>

#include "clean.h"

namespace sgm {

/// For each unit, the number of the ordinary CMOS gate it belongs to, or kNone. In such a gate, NMOS connect one output
/// with ground and PMOS connect it with power, every input drives as many of the one as of the other, and nothing else
/// touches what is inside.
std::vector<std::uint32_t> ordinary_gates(const Cleaned& circuit);

}  // namespace sgm
