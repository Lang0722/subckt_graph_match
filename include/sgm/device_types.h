// What the matcher knows about each device type.
//
// The matcher itself has no built-in notion of "NMOS": everything it does to a device follows from the entry of its type
// here. Add your own types to compare gates, macros or anything else that has pins.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>

namespace sgm {

/// Which simplifications keep the circuit the same.
enum class Behaviour : std::uint8_t {
  block,       ///< a closed box: only exact copies in parallel are merged
  transistor,  ///< pins: channel, gate, channel, [bulk]. Fingers are merged and series stacks recognised.
  resistor,    ///< two equal pins, sizes add in series (also fits inductors)
  capacitor,   ///< two equal pins, sizes add in parallel
  diode,       ///< pins: anode, cathode. Antenna and clamp diodes are dropped.
  wire,        ///< joins its two nets and disappears
};

struct DeviceType {
  std::string name;
  Behaviour behaviour = Behaviour::block;

  /// Blocks only: one letter per pin. Pins with the same letter are interchangeable and '-' is not compared.
  /// "aab" is a gate with two equal inputs and an output. Empty: every pin is different.
  std::string pins = {};

  /// Transistors only: +1 conducts while its gate is high, -1 while it is low, 0 = decide from the bulk net.
  int polarity = 0;

  /// What the type turns into when N and P are exchanged. Empty: it stays what it is.
  std::string mirror = {};
};

/// The table of types. Names are not case sensitive.
class DeviceTypes {
 public:
  /// nmos pmos mos res ind cap diode npn pnp wire, with their usual short names.
  static DeviceTypes standard();

  /// Adds a type, or replaces the one with the same name.
  void add(DeviceType type);
  /// Makes `name` another spelling of an existing type: alias("nch_svt_mac", "nmos").
  /// Throws std::invalid_argument if there is no such type.
  void alias(std::string_view name, std::string_view existing);

  /// nullptr if the type is not known. The pointer stays valid until that type is replaced.
  const DeviceType* find(std::string_view name) const;

 private:
  std::unordered_map<std::string, DeviceType> types_;
  std::unordered_map<std::string, std::string> aliases_;
};

}  // namespace sgm
