// Judges a match by looking at the two original circuits only, without any of the matcher's own structures.
#pragma once

#include <string>

#include "circuits.h"
#include "sgm/matcher.h"

namespace check {

/// Empty if everything that a match with a proof claims is true, otherwise what is wrong with it.
///
/// Transistors are switched on and off at random, by their gates and then by the pairs of devices in the match. Nets that
/// correspond to each other must be connected with each other in the same cases. That covers fingers, stacks in another
/// order, stacks side by side and series units without knowing about any of them.
std::string objection(const sgm::Circuit& example, const sgm::Circuit& candidate, const sgm::Match& match, Random& random);

}  // namespace check
