// The input of the matcher: a flat circuit, as nets and devices.
//
// Nothing here knows about a netlist format. Fill a Circuit from your own parser or database, directly or with
// CircuitBuilder, and hand it to a Matcher (matcher.h).
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace sgm {

/// What a net is for. With `automatic` the matcher decides from the net name and from the wells tied to it.
enum class Role : std::uint8_t { automatic, signal, power, ground };

struct Net {
  std::string name;
  Role role = Role::automatic;
  bool port = false;    ///< a pin of the circuit. If no net is one, those with a loose end are taken for pins
  bool global = false;  ///< the same net in every circuit, such as the supplies in .global
};

struct Device {
  std::string name;
  std::string type;                 ///< "nmos", "res" ... (device_types.h). Unknown types are compared as closed boxes.
  std::vector<std::uint32_t> pins;  ///< indices into Circuit::nets, in the pin order of the type
  double size = 0;                  ///< one number to compare: W/L, ohms, farads ... 0 = not known
};

struct Circuit {
  std::string name;
  std::string source;  ///< where it came from, only shown in reports
  std::vector<Net> nets;
  std::vector<Device> devices;
};

/// Builds a Circuit from names.
///
///     Circuit inv = CircuitBuilder("inv")
///                       .port("a").port("z").port("vdd", Role::power).port("vss", Role::ground)
///                       .device("nmos", "mn", {"z", "a", "vss", "vss"}, 10)
///                       .device("pmos", "mp", {"z", "a", "vdd", "vdd"}, 20)
///                       .build();
class CircuitBuilder {
 public:
  explicit CircuitBuilder(std::string name, std::string source = {});

  /// Declares a pin of the circuit.
  CircuitBuilder& port(std::string_view net, Role role = Role::automatic);
  /// Says what an internal net is for. Nets that need no role do not have to be declared.
  CircuitBuilder& role(std::string_view net, Role role);
  /// Adds a device. Nets are created when they are first used.
  CircuitBuilder& device(std::string type, std::string name, const std::vector<std::string>& nets, double size = 0);

  /// Hands over the finished circuit and leaves the builder empty.
  Circuit build();

 private:
  std::uint32_t net(std::string_view name);

  Circuit circuit_;
  std::unordered_map<std::string, std::uint32_t> index_;
};

}  // namespace sgm
