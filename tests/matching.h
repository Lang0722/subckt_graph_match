// What the tests of the matcher as a whole have in common.
#pragma once

#include <string>
#include <vector>

#include "sgm/matcher.h"

namespace check {

/// A matcher that knows these examples.
sgm::Matcher matcher_for(const std::vector<sgm::Circuit>& examples, const sgm::Options& options = {});

/// What a result says, apart from names. It must not depend on the order of nets and devices. (Names may: in a symmetric
/// circuit, there are several right answers.)
std::string gist(const sgm::Result& result);

}  // namespace check
