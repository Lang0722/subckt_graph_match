// A circuit as a list of items on nets: the form in which two circuits are aligned and scored.
//
// What is counted are connections. A signal net that joins k pins makes k - 1 of them, so a lone pin proves nothing. A
// pin on a supply counts one half, because every circuit has many of those. If the net is a supply in one circuit and a
// signal in the other, say behind a power switch, its pins still sit together. All that is lost is that it is the supply.
//
// Connections inside an ordinary CMOS gate count half as well: that the two transistors of an input share a net, and that
// the output is where N meets P, is true for every inverter, NAND and AOI in the world. What tells logic circuits apart
// is how their gates are connected with each other, and that counts in full. When it comes to whether two circuits have
// anything to do with each other at all, the insides of ordinary gates do not count: see Kept::outside.
//
// How good an alignment is, is measured in both circuits: by the share of the connections that it keeps, each of them
// counted as it counts there. A gate that lacks a transistor in one of them is no gate there, so what is left of it counts
// in full. If the smaller of the two weights was taken instead, one missing transistor would spoil all pins of the gate.
#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

#include "clean.h"
#include "gates.h"
#include "stacks.h"

namespace sgm {

/// Connections made by `pins` pins that sit together on a net with this role in both circuits. With weights: by pins
/// whose weights add up to this. As each pin weighs at least one half, this is linear in the weights from two pins on, and 0
/// for a lone pin on a signal net. So it does not matter whether weights are mixed before or after: see Scale.
inline double connections(Role a, Role b, double pins) {
  constexpr double kSupplyPin = 0.5;
  const double as_signal = std::max(0.0, pins - 1);
  if (a == b) return a == Role::signal ? as_signal : kSupplyPin * pins;
  if (a == Role::signal || b == Role::signal) return kSupplyPin * as_signal;  // in one of them it is no supply
  return 0;                                                                  // power on ground
}

/// A pin that two circuits have in common has a weight in each of them. This is what it counts for.
struct Scale {
  double e, c;
  double operator()(double in_e, double in_c) const { return e * in_e + c * in_c; }
};
inline constexpr Scale kAsInE{1, 0};

/// What each of the pins weighs that an ordinary gate has on a signal net. So k pins make (k - 1) / 2 connections, but with
/// another pin, they make one more.
inline double weight_in_gate(double pins) { return 0.5 + 0.5 / pins; }

/// How series stacks appear in a view.
enum class Stacks : std::uint8_t {
  whole,  ///< a stack is one item, so the order inside does not matter
  split   ///< every transistor is an item, so a tap on an inner net costs little. The order can be changed: View::series
};

struct View {
  /// Pins of an item on one net that are interchangeable.
  struct Contact {
    std::uint32_t slot;  ///< index into slots
    std::uint32_t net;
    std::uint32_t count;
    double weight;  ///< of each of these pins, 0.5 .. 1
  };
  /// A transistor, a stack of transistors, or any other device.
  struct Item {
    std::uint32_t kind;                 ///< index into kinds
    std::uint32_t contacts, contacts_end;  ///< range of contacts, sorted by slot
    std::uint32_t parts, parts_end;     ///< range of Chains::parts.list
    std::uint32_t pins;                 ///< number of pins that are compared
    std::uint32_t gate;                 ///< number of the ordinary gate it belongs to, or kNone
    std::uint32_t inner;                ///< connections inside a stack
    double inner_weight;                ///< of each of them
  };
  struct Slot {
    std::uint32_t kind;   ///< of the item
    std::uint32_t label;  ///< of the pin
  };
  struct User {
    std::uint32_t item;
    std::uint32_t count;  ///< number of its pins in the slot
    double weight;        ///< of each of them
  };
  /// Nets with the same role and the same pins. What is the most that one of them can have in common with another net,
  /// is so for all of them.
  struct Profile {
    std::uint32_t net;    ///< one of them
    std::uint32_t count;  ///< how many there are
  };
  /// Two or more transistors in series, and the nets before, between and behind them.
  struct Series {
    std::vector<std::uint32_t> items, nets;
  };
  /// Connections of each net and inside each stack, largest first.
  struct Sizes {
    std::vector<double> nets, stacks;
    double sum() const;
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
  std::vector<double> weight_on;          ///< net -> their weights added up
  std::vector<std::uint32_t> count;       ///< [net * slots + slot] -> number of pins
  std::vector<double> weight;             ///< [net * slots + slot] -> their weights added up
  std::vector<double> most_weight;        ///< [net * slots + slot] -> the largest of them
  std::vector<std::uint32_t> user_first;  ///< [net * slots + slot] -> its items are users[user_first[..]] ..
  std::vector<User> users;
  std::vector<Series> series;             ///< of split stacks
  std::vector<Profile> profiles;          ///< every net is in one of them

  Sizes sizes;           ///< with their weights
  Sizes sizes_full;      ///< if every connection counted in full
  Sizes sizes_outside;   ///< of the connections that do not lie inside an ordinary gate
  double total = 0;      ///< all connections of the circuit
  double outside = 0;    ///< those that do not lie inside an ordinary gate

  std::size_t net_count() const { return nets.size(); }
  const User* users_begin(std::size_t net, std::size_t slot) const {
    return users.data() + user_first[net * slots.size() + slot];
  }
  const User* users_end(std::size_t net, std::size_t slot) const {
    return users.data() + user_first[net * slots.size() + slot + 1];
  }
};

View make_view(const Cleaned& circuit, const Chains& chains, Stacks stacks);

/// Gives the transistors of a series another order. What the circuit does and how many connections it has stay the same.
void put_in_series(View& v, std::size_t number, const std::vector<std::uint32_t>& items);

/// Which kinds and slots of one view are which in the other. kNone if there is no such device.
struct Translation {
  std::vector<std::uint32_t> kind, slot;
};
Translation translate(const View& from, const View& to);

/// The score of an alignment is the mean of two shares: what it keeps of the connections of e, as they count in e, and of
/// those of c, as they count in c. On this scale both are one sum: score = (kept / e.total + kept / c.total) / 2.
Scale fair_scale(const View& e, const View& c);

/// No alignment can keep more connections than this. The first is instant, the second closer. Even large circuits have only
/// few different nets, so that one does not take long either.
double quick_bound(const View& e, const View& c, const Scale& scale);
double close_bound(const View& e, const View& c, const Scale& scale);
/// The same for Kept::outside.
double quick_outside_bound(const View& e, const View& c);
double close_outside_bound(const View& e, const View& c);

/// A map from one circuit into another.
struct Alignment {
  double kept = 0;                  ///< connections that exist on both sides, on some scale
  double kept_e = 0;                ///< the same, as they count in the example
  std::vector<std::uint32_t> net;   ///< net of the example -> net of the candidate, or kNone
  std::vector<std::uint32_t> item;  ///< item of the example -> item of the candidate, or kNone
};

/// Connections that exist on both sides.
struct Kept {
  double all_e = 0;      ///< as they count in e
  double all_c = 0;      ///< as they count in c
  double outside = 0;    ///< those that do not lie inside an ordinary gate, on either side
  double outside_e = 0;  ///< those that do not lie inside an ordinary gate of e
  double outside_c = 0;  ///< and of c

  /// Pins that sit together on a net on both sides, with their weights in e and in c. Inside an ordinary gate, half of the
  /// weight is always there.
  void add_pins(double pins, double in_e, double in_c) {
    all_e += pins * in_e;
    all_c += pins * in_c;
    outside += pins * (2 * std::min(in_e, in_c) - 1);
    outside_e += pins * (2 * in_e - 1);
    outside_c += pins * (2 * in_c - 1);
  }
  /// The connections that these pins make on a net with these roles.
  void add_connections(Role in_e, Role in_c, const Kept& pins) {
    all_e += connections(in_e, in_c, pins.all_e);
    all_c += connections(in_e, in_c, pins.all_c);
    outside += connections(in_e, in_c, pins.outside);
    outside_e += connections(in_e, in_c, pins.outside_e);
    outside_c += connections(in_e, in_c, pins.outside_c);
  }
};
/// Counted one by one. Several nets of e may have the same partner here.
Kept count_kept(const View& e, const View& c, const Alignment& map);

/// The closed loops that exist on both sides: how many connections between signal nets and devices could be cut without
/// taking what is in common apart. An ordinary gate, as far as it is in common, counts as one device. Inverters can also
/// count as wires, so that a loop stays the same loop with a longer or shorter chain of them in it.
///
/// This is what tells a find from a coincidence. A common part without loops, a tree, turns up somewhere in every large
/// circuit. In a random one with n devices, each loop makes it about n times rarer.
std::size_t count_loops(const View& e, const View& c, const Alignment& map);
/// Those of a circuit on its own.
std::size_t count_loops(const View& v);

/// [p * nets of c + q] = no alignment can keep more connections than this on net p of e and net q of c.
std::vector<double> bound_per_net(const View& e, const View& c, const Scale& scale);

}  // namespace sgm
