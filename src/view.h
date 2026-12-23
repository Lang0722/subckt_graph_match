// A circuit as a list of items on nets: the form in which two circuits are aligned and scored.
//
// What is counted are connections. A signal net that joins k pins makes k - 1 of them, so a lone pin proves nothing. A
// pin on a supply counts one half, because every circuit has many of those. An alignment of two circuits is worth as
// many connections as it keeps.
#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

#include "clean.h"
#include "stacks.h"

namespace sgm {

/// Connections made by `pins` pins that sit together on a net with this role in both circuits.
inline double connections(Role a, Role b, double pins) {
  constexpr double kSupplyPin = 0.5;
  const double as_signal = std::max(0.0, pins - 1);
  if (a == b) return a == Role::signal ? as_signal : kSupplyPin * pins;
  if (a == Role::signal || b == Role::signal) return 0.5 * std::min(kSupplyPin * pins, as_signal);
  return 0;  // power on ground
}

/// How series stacks appear in a view.
enum class Stacks : std::uint8_t {
  whole,  ///< a stack is one item, so the order inside does not matter
  split   ///< every transistor is an item, so a tap on an inner net costs little
};

struct View {
  /// Pins of an item on one net that are interchangeable.
  struct Contact {
    std::uint32_t slot;  ///< index into slots
    std::uint32_t net;
    std::uint32_t count;
  };
  /// A transistor, a stack of transistors, or any other device.
  struct Item {
    std::uint32_t kind;                 ///< index into kinds
    std::uint32_t contacts, contacts_end;  ///< range of contacts, sorted by slot
    std::uint32_t parts, parts_end;     ///< range of Chains::parts.list
    std::uint32_t pins;                 ///< number of pins that are compared
    std::uint32_t inside() const { return parts_end - parts - 1; }  ///< connections inside a stack
  };
  struct Slot {
    std::uint32_t kind;   ///< of the item
    std::uint32_t label;  ///< of the pin
  };
  struct User {
    std::uint32_t item;
    std::uint32_t count;  ///< number of its pins in the slot
  };

  std::vector<std::uint64_t> kinds;       ///< device labels, sorted
  std::vector<std::uint32_t> kind_first;  ///< items of kind k are kind_first[k] .. kind_first[k + 1] - 1
  std::vector<Slot> slots;                ///< sorted by kind and label
  std::vector<Item> items;                ///< sorted by kind
  std::vector<Contact> contacts;

  std::vector<NetId> nets;  ///< net of the view -> net of the circuit
  std::vector<Role> role;
  std::vector<char> port;
  std::vector<std::uint32_t> pins_on;     ///< net -> number of pins
  std::vector<std::uint32_t> count;       ///< [net * slots + slot] -> number of pins
  std::vector<std::uint32_t> user_first;  ///< [net * slots + slot] -> its items are users[user_first[..]] ..
  std::vector<User> users;

  double total = 0;            ///< all connections of the circuit
  std::vector<double> wiring;  ///< connections of each net, largest first
  std::vector<double> inside;  ///< connections inside each stack, largest first

  std::size_t net_count() const { return nets.size(); }
  const User* users_begin(std::size_t net, std::size_t slot) const {
    return users.data() + user_first[net * slots.size() + slot];
  }
  const User* users_end(std::size_t net, std::size_t slot) const {
    return users.data() + user_first[net * slots.size() + slot + 1];
  }
};

View make_view(const Cleaned& circuit, const Chains& chains, Stacks stacks);

/// Which kinds and slots of one view are which in the other. kNone if there is no such device.
struct Translation {
  std::vector<std::uint32_t> kind, slot;
};
Translation translate(const View& from, const View& to);

/// No alignment can keep more connections than this. The first is instant, the second closer.
double quick_bound(const View& e, const View& c);
double close_bound(const View& e, const View& c);

}  // namespace sgm
