// Circuits and results as JSON, so that any tool that can read a netlist can feed the matcher.
//
// One object per circuit. Everything but "devices" is optional:
//
//     {"name": "inv", "ports": ["a", "z", "vdd", "vss"], "power": ["vdd"], "ground": ["vss"],
//      "devices": [{"name": "mn", "type": "nmos", "pins": ["z", "a", "vss", "vss"], "size": 10},
//                  {"name": "mp", "type": "pmos", "pins": ["z", "a", "vdd", "vdd"], "size": 20}]}
//
// "pins" are net names in the pin order of the type (device_types.h), "size" is W/L, ohms or farads. "power", "ground"
// and "signal" list nets whose role is known; the others are judged by their names. "global" lists nets that are the same
// in every circuit, for supplies that are no ports. Without "ports", nets with a loose end are taken for ports. "source"
// is a text for reports that says where the circuit comes from. Unknown keys are ignored.
#pragma once

#include <iosfwd>
#include <string>
#include <string_view>

#include "sgm/circuit.h"
#include "sgm/matcher.h"

namespace sgm {

/// Cuts a stream into circuits. They may stand on lines of their own (JSON lines), follow each other in any other way, or
/// be the elements of one big array.
class JsonStream {
 public:
  explicit JsonStream(std::istream& in) : in_(in) {}
  /// Fetches the text of the next circuit, to be handed to circuit_from_json(). False at the end of the stream.
  bool next(std::string& text);

 private:
  std::istream& in_;
};

/// Throws std::runtime_error if the text is not a circuit.
Circuit circuit_from_json(std::string_view text);

/// One line without a line break. Nets that share their name with another one, or have none, get a new name.
std::string to_json(const Circuit& circuit);

/// One line without a line break. "matches" are ordered from the best to the worst:
///
///     {"candidate": "x", "file": "x.sp:12", "status": "LIKELY", "devices": 12, "matches": [
///         {"example": "ota", "verdict": "SIMILAR", "same_function": false, "np_swapped": false, "score": 91.2,
///          "example_found": 0.95, "candidate_explained": 0.874, "size_match": 0.41,
///          "pin_map": {}, "net_map": {"inp": "a"}, "device_map": [[["m1"], ["xm3", "xm4"]]],
///          "extra": [{"type": "nmos", "devices": ["xm9"], "gate": "en"}], "missing": [], "rewired": [], "notes": []}],
///      "notes": []}
std::string to_json(const Result& result);
/// A quoted JSON string.
std::string json_quoted(std::string_view text);

}  // namespace sgm
