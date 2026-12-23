#include "sgm/circuit.h"

#include <utility>

namespace sgm {

CircuitBuilder::CircuitBuilder(std::string name, std::string source) {
  circuit_.name = std::move(name);
  circuit_.source = std::move(source);
}

std::uint32_t CircuitBuilder::net(std::string_view name) {
  const auto next = static_cast<std::uint32_t>(circuit_.nets.size());
  const auto [it, added] = index_.try_emplace(std::string(name), next);
  if (added) circuit_.nets.push_back({it->first, Role::automatic, false});
  return it->second;
}

CircuitBuilder& CircuitBuilder::port(std::string_view name, Role role) {
  Net& n = circuit_.nets[net(name)];
  n.port = true;
  if (role != Role::automatic) n.role = role;
  return *this;
}

CircuitBuilder& CircuitBuilder::role(std::string_view name, Role role) {
  circuit_.nets[net(name)].role = role;
  return *this;
}

CircuitBuilder& CircuitBuilder::device(std::string type, std::string name, const std::vector<std::string>& nets,
                                       double size) {
  Device d;
  d.name = std::move(name);
  d.type = std::move(type);
  d.size = size;
  d.pins.reserve(nets.size());
  for (const std::string& n : nets) d.pins.push_back(net(n));
  circuit_.devices.push_back(std::move(d));
  return *this;
}

Circuit CircuitBuilder::build() {
  index_.clear();
  return std::exchange(circuit_, Circuit{});
}

}  // namespace sgm
