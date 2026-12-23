#include "sgm/device_types.h"

#include <initializer_list>
#include <stdexcept>
#include <utility>

#include "text.h"

namespace sgm {

void DeviceTypes::add(DeviceType type) {
  type.name = lower(type.name);
  type.mirror = lower(type.mirror);
  aliases_.erase(type.name);
  std::string key = type.name;
  types_.insert_or_assign(std::move(key), std::move(type));
}

void DeviceTypes::alias(std::string_view name, std::string_view existing) {
  const DeviceType* type = find(existing);
  if (type == nullptr) throw std::invalid_argument("unknown device type: " + std::string(existing));
  std::string key = lower(name);
  if (key != type->name) aliases_.insert_or_assign(std::move(key), type->name);
}

const DeviceType* DeviceTypes::find(std::string_view name) const {
  std::string key = lower(name);
  if (const auto other = aliases_.find(key); other != aliases_.end()) key = other->second;
  const auto it = types_.find(key);
  return it == types_.end() ? nullptr : &it->second;
}

DeviceTypes DeviceTypes::standard() {
  DeviceTypes t;
  const auto define = [&t](DeviceType type, std::initializer_list<const char*> aliases) {
    const std::string name = type.name;
    t.add(std::move(type));
    for (const char* a : aliases) t.alias(a, name);
  };
  define({"nmos", Behaviour::transistor, "", +1, "pmos"}, {"n", "nch", "nfet"});
  define({"pmos", Behaviour::transistor, "", -1, "nmos"}, {"p", "pch", "pfet"});
  define({"mos", Behaviour::transistor, "", 0, ""}, {"m"});
  define({"res", Behaviour::resistor, "", 0, ""}, {"r", "resistor"});
  define({"ind", Behaviour::resistor, "", 0, ""}, {"l", "inductor"});
  define({"cap", Behaviour::capacitor, "", 0, ""}, {"c", "capacitor"});
  define({"diode", Behaviour::diode, "", 0, ""}, {"d", "dio"});
  define({"npn", Behaviour::block, "cbe-", 0, "pnp"}, {});
  define({"pnp", Behaviour::block, "cbe-", 0, "npn"}, {});
  define({"wire", Behaviour::wire, "", 0, ""}, {"short", "jumper"});
  return t;
}

}  // namespace sgm
