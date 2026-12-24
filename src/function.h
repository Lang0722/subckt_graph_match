// What a logic circuit does, whatever it is made of.
//
// The circuit is simulated with transistors as switches. That gives its behaviour as an automaton: for every reachable
// state, which outputs are low, high or floating, and which state follows when one input changes. The smallest automaton
// with this behaviour is unique, so two circuits do the same exactly if these are equal up to the names of the pins.
//
// A flip-flop, latch or level shifter stays what it is when its output is inverted, so for those the polarity of the
// outputs does not count. For gates it does: a NAND is no AND. Delays are not looked at: a pulse generator does nothing
// in this view.
//
// Some circuits need two inputs that are always opposite, such as clk and clkb. If the wiring says so, they are taken to be.
#pragma once

#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "clean.h"
#include "graph.h"

namespace sgm {

struct Function {
  /// An input or output, and the pin that always has the opposite value, such as clk and clkb or q and qb.
  struct Pin {
    NetId net = kNone, opposite = kNone;
    Node low = kNone;  ///< outputs whose polarity does not count: the node for "net is low"
  };
  /// The behaviour as a graph of pins, states and steps between states. Of a complementary pair of pins only `net` is
  /// included, so there is one form for every choice.
  struct Form {
    std::uint64_t key;  ///< equal for equal behaviour
    Graph graph;
    std::vector<Pin> pins;  ///< nodes 0 .. pins.size()-1 stand for these
  };
  std::vector<Form> forms;
  std::size_t inputs = 0;  ///< the first pins of each form are inputs, the others outputs
  bool memory = false;     ///< the outputs depend on what happened before

  /// The pairs of inputs that have to be opposite at all times. Otherwise the circuit does something else.
  std::vector<std::pair<NetId, NetId>> opposites() const;
};

struct FunctionResult {
  std::optional<Function> function;  ///< not set if it is no logic circuit, too large, or merely a buffer
  bool uses_sizes = false;           ///< other sizes could change it, because high and low met somewhere
};
FunctionResult find_function(const Cleaned& circuit);

/// Two pins that do the same.
struct PinPair {
  NetId a, b;
  bool inverted;  ///< up to their polarity
};
/// Fills in the pins that correspond to each other if both do the same.
bool same_function(const Function& a, const Function& b, std::vector<PinPair>& pins);

}  // namespace sgm
