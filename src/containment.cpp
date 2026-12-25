#include "containment.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <utility>

#include "hash.h"

namespace sgm {
namespace {

using Link = ProofGraph::Link;

/// If stack v is at u, do its transistors form the stack that is there? place(net) is where a net is. `out` tells which
/// transistor is which.
template <class F>
bool find_stack(const ProofGraph& pattern, const ProofGraph& target, Node v, Node u, F&& place, std::vector<Image>& out) {
  const auto gate = [&](std::uint32_t part) { return target.means[place(pattern.gate[part])]; };
  return find_image(*pattern.trees, *pattern.stack(v), gate, *target.trees, *target.stack(u), out);
}

/// What a place of the pattern has to look like.
class Rules {
 public:
  Rules(const ProofGraph& pattern, const ProofGraph& target, const Freedom& freedom)
      : p_(pattern), t_(target), free_(freedom), nodes_(pattern.count) {}

 protected:
  bool is_net(Node v) const { return v < p_.nets; }

  /// Can v be u, for all that these two nodes alone tell?
  bool fits(Node v, Node u) const {
    if (!is_net(v)) {
      if (p_.kind[v] != t_.kind[u] || (!free_.gates && !p_.in_gate[v] && t_.in_gate[u])) return false;
      const std::size_t want = p_.link_count(v), have = t_.link_count(u);
      const Trees::Root *const x = p_.stack(v), *const y = t_.stack(u);
      if (x == nullptr || y == nullptr) return want == have;
      return want == have ? x->shape == y->shape : want > have && free_.ties && y->repeats_gates;
    }
    const Role want = p_.role[v], have = t_.role[u];
    if (want != have) {
      const bool tied = want == Role::signal && may_be_tied(v);
      const bool local = free_.any_supply && have == Role::signal;
      if (!tied && !local) return false;
    }
    const Link *i = p_.links_begin(v), *const i_end = p_.links_end(v);
    const Link *j = t_.links_begin(u), *const j_end = t_.links_end(u);
    if (has_room(u)) return fits_with_room(i, i_end, j, j_end, p_.open[v] || free_.taps);
    if (p_.open[v] || free_.taps ? j_end - j < i_end - i : j_end - j != i_end - i) return false;
    while (i != i_end) {  // enough pins of each kind
      const Link* const i_begin = i;
      while (i != i_end && i->key == i_begin->key) ++i;
      j = std::lower_bound(j, j_end, i_begin->key, [](const Link& x, std::uint64_t key) { return x.key < key; });
      if (j_end - j < i - i_begin || j[i - i_begin - 1].key != i_begin->key) return false;
    }
    return true;
  }

  bool may_be_tied(Node net) const {
    return free_.ties && p_.open[net] && (free_.untied.empty() || !free_.untied[net]);
  }

  /// Is there room for several devices of the pattern at this device, or at one of those of this net?
  bool has_room(Node u) const { return free_.ties && t_.pieces[u] > 1; }

  /// May both nodes be at u? As far as these two are concerned: there may be more devices than u has room for.
  bool may_share(Node v, Node w, Node u) const {
    return is_net(v) ? may_be_tied(v) && may_be_tied(w) : has_room(u);
  }

  /// Pins of device v and of the device in its place that can correspond to each other: p[first] .. p[last - 1] and
  /// t[first] .. t[last_there - 1]. There are equally many, except if gates of a stack are tied together so that some of its
  /// transistors merge. Then the pins share those there, and each of those has to be used.
  struct Pins {
    const Link *p, *t;
    std::size_t first, last, last_there;
    bool merge() const { return last_there < last; }
    std::size_t at(const Link* links, std::size_t end, Node net) const {
      std::size_t n = 0;
      for (std::size_t i = first; i < end; ++i) n += links[i].to == net;
      return n;
    }
    std::size_t here(Node net) const { return at(p, last, net); }         ///< how many of these pins of v are on a net
    std::size_t there(Node net) const { return at(t, last_there, net); }  ///< the same for the other device
  };
  /// True if f(pins) is true for all kinds of pins.
  template <class F>
  bool for_all_pins(Node v, Node u, F&& f) const {
    const std::size_t size = p_.link_count(v), size_there = t_.link_count(u);
    Pins pins{p_.links_begin(v), t_.links_begin(u), 0, 0, 0};
    for (; pins.first < size; pins.first = pins.last) {
      for (pins.last = pins.first + 1; pins.last < size && pins.p[pins.last].key == pins.p[pins.first].key;) ++pins.last;
      pins.last_there = pins.last == size ? size_there : pins.last;
      if (!f(static_cast<const Pins&>(pins))) return false;
    }
    return true;
  }

  /// The same for any device, and place(net) is kNone if it is not known. As long as a pin has no place, the answer is yes.
  template <class F>
  bool has_right_shape(Node v, Node u, F&& place, std::vector<Image>& out) const {
    out.clear();
    const auto has_no_place = [&](const Link& i) { return place(i.to) == kNone; };
    if (p_.stack(v) == nullptr || std::any_of(p_.links_begin(v), p_.links_end(v), has_no_place)) return true;
    return find_stack(p_, t_, v, u, place, out);
  }
  /// Is it a simple question? Then the answer is yes if every pin has its place.
  bool is_plain_stack(Node v, Node u) const {
    if (p_.link_count(v) != t_.link_count(u)) return false;
    const Trees::Root* const stack = p_.stack(v);
    if (stack == nullptr) return true;
    const Tree& t = p_.trees->nodes[stack->node];
    const auto is_part = [&](std::uint32_t member) { return p_.trees->nodes[member].kind == Tree::Kind::part; };
    return std::all_of(t.members.begin(), t.members.end(), is_part);
  }

  /// Is everything right with device v, as far as it and its nets are placed? Others may be in the same place.
  bool is_in_order(Node v, const std::vector<Node>& place) const {
    const Node u = place[v];
    if (p_.stack(v) == nullptr || (is_plain_stack(v, u) && !has_room(u))) return true;
    const auto place_of = [&](Node net) { return place[net]; };
    std::vector<Image> images;
    if (!has_right_shape(v, u, place_of, images)) return false;
    if (!has_room(u) || images.empty()) return true;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> used;  // part there, and how many in parallel are needed
    const auto add = [&] {
      for (const Image& image : images) used.emplace_back(image.part, image.extent.wide);
    };
    add();
    for (Node w = p_.nets; w < nodes_; ++w) {
      if (w == v || place[w] != u || !has_right_shape(w, u, place_of, images)) continue;
      add();
    }
    std::sort(used.begin(), used.end());
    for (std::size_t i = 0; i < used.size();) {
      const std::uint32_t part = used[i].first;
      std::uint32_t needed = 0;
      for (; i < used.size() && used[i].first == part; ++i) needed += used[i].second;
      if (needed > t_.trees->parts.list[part].extent.wide) return false;
    }
    return true;
  }

  /// If several devices of the pattern are in one place, then something may be left over at an inner net where just the
  /// number of pins is right. Returns such a net, or kNone.
  Node find_leftover(const std::vector<Node>& place) const {
    for (Node v = 0; v < p_.nets && !free_.taps; ++v) {
      if (p_.open[v] || !has_room(place[v])) continue;
      for (const Link* j = t_.links_begin(place[v]); j != t_.links_end(place[v]); ++j) {
        const auto is_there = [&](const Link& i) { return place[i.to] == j->to; };
        if (std::none_of(p_.links_begin(v), p_.links_end(v), is_there)) return v;
      }
    }
    return kNone;
  }

  bool is_correct(const std::vector<Node>& place) const {
    std::vector<Node> user(t_.count, kNone);
    std::vector<std::uint32_t> users(t_.count, 0);
    for (Node v = 0; v < nodes_; ++v) {
      const Node u = place[v];
      if (u == kNone || !fits(v, u)) return false;
      if (user[u] != kNone && !may_share(v, user[u], u)) return false;
      user[u] = v;
      if (is_net(v)) continue;
      if (++users[u] > t_.pieces[u]) return false;
      const bool pins_agree = for_all_pins(v, u, [&](const Pins& pins) {
        std::vector<Node> want, have;
        for (std::size_t i = pins.first; i < pins.last; ++i) want.push_back(place[pins.p[i].to]);
        for (std::size_t j = pins.first; j < pins.last_there; ++j) have.push_back(pins.t[j].to);
        std::sort(want.begin(), want.end());
        std::sort(have.begin(), have.end());
        if (pins.merge()) want.erase(std::unique(want.begin(), want.end()), want.end());
        return want == have;
      });
      if (!pins_agree || !is_in_order(v, place)) return false;
    }
    for (Node v = 0; v < nodes_; ++v) {
      const auto [first, last] = t_.rivals_of(place[v]);
      if (std::any_of(first, last, [&](Node u) { return user[u] != kNone; })) return false;
    }
    return find_leftover(place) == kNone;
  }

  static std::pair<const Link*, const Link*> with_key(const Link* first, const Link* last, std::uint64_t key) {
    struct Less {
      bool operator()(const Link& x, std::uint64_t k) const { return x.key < k; }
      bool operator()(std::uint64_t k, const Link& x) const { return k < x.key; }
    };
    return std::equal_range(first, last, key, Less());
  }

  const ProofGraph& p_;
  const ProofGraph& t_;
  const Freedom free_;
  const Node nodes_;

 private:
  /// The same for the pins of a net if devices may share a place.
  bool fits_with_room(const Link* i, const Link* i_end, const Link* j, const Link* j_end, bool may_have_more) const {
    while (i != i_end) {
      const Link* const i_begin = i;
      while (i != i_end && i->key == i_begin->key) ++i;
      const auto [first, last] = with_key(j, j_end, i_begin->key);
      if (!may_have_more && (first != j || last - first > i - i_begin)) return false;
      std::ptrdiff_t missing = i - i_begin;
      for (const Link* k = first; k != last && missing > 0; ++k) missing -= t_.pieces[k->to];
      if (missing > 0) return false;
      j = last;
    }
    return may_have_more || j == j_end;
  }
};

// -- the quick search -------------------------------------------------------------------------------------------------

class QuickSearch : private Rules {
 public:
  QuickSearch(const ProofGraph& pattern, const ProofGraph& target, const Freedom& freedom, std::size_t max_work)
      : Rules(pattern, target, freedom),
        work_left_(max_work),
        place_(nodes_, kNone),
        level_of_(nodes_, kNone),
        list_(nodes_),
        weight_(nodes_, 1) {}

  /// If the answer is `unknown`, `start` has one of these places or none.
  Answer run(std::vector<Node>& map, Node& start, std::vector<Node>& places) {
    // The start is the device with the fewest places.
    start = kNone;
    std::size_t fewest = 0;
    std::vector<char> is_good, good_now;  // by type
    for (Node v = p_.nets; v < nodes_; ++v) {
      const std::size_t now = find_types(v, [&](Node u) { return fits(v, u) && surroundings_fit(v, u); }, good_now);
      if (now == 0) return Answer::no;
      if (start != kNone && now >= fewest) continue;
      start = v;
      fewest = now;
      is_good.swap(good_now);
    }
    places.clear();
    add_all(start, is_good, places);
    owner_.assign(t_.count, kNone);
    // Most places are ruled out within a few steps, but some take long. The rest does not wait for these.
    for (std::size_t limit = 50 * nodes_;; limit *= 8) {
      std::vector<Node> undecided;
      for (const Node u : places) {
        const Answer answer = search(start, u, std::min(limit, work_left_));
        if (answer == Answer::yes) {
          map = place_;
          return is_correct(map) ? Answer::yes : Answer::unknown;  // it always is
        }
        if (answer == Answer::unknown) undecided.push_back(u);
      }
      if (undecided.empty()) return Answer::no;
      places = std::move(undecided);
      if (work_left_ == 0) return Answer::unknown;
    }
  }

 private:
  /// The places that are left for a node: a range of pool_. Only nodes next to something that is placed have a list.
  struct List {
    std::uint32_t first = 0, size = kNone;
    bool exists() const { return size != kNone; }
  };
  using Levels = std::vector<std::uint64_t>;  // a set of levels, one bit for each. Empty until something is added
  struct Level {
    Node node;
    std::uint32_t next;         // the next entry of its list that will be tried
    std::uint32_t trail, pool;  // sizes before the current entry was placed
    Levels blame;               // those that have to do with the failure of the entries so far
  };

  /// Is there a partner for each neighbour of this device?
  bool surroundings_fit(Node v, Node u) const {
    return for_all_pins(v, u, [&](const Pins& pins) {
      for (std::size_t i = pins.first; i < pins.last; ++i) {
        bool found = false;
        for (std::size_t j = pins.first; j < pins.last_there && !found; ++j) found = fits(pins.p[i].to, pins.t[j].to);
        if (!found) return false;
      }
      return true;
    });
  }

  /// Asks for one device of each type whether it can be v. Returns for how many devices the answer is yes.
  template <class Test>
  std::size_t find_types(Node v, Test&& test, std::vector<char>& is_good) const {
    std::size_t n = 0;
    is_good.assign(t_.types.size(), 0);
    const auto [first, last] = t_.types_of_kind(p_.kind[v]);
    for (const ProofGraph::Type* type = first; type != last; ++type) {
      if (!test(type->one)) continue;
      is_good[static_cast<std::size_t>(type - t_.types.data())] = 1;
      n += type->size;
    }
    return n;
  }
  /// All devices of these types that are of the same kind as v, in rising order.
  void add_all(Node v, const std::vector<char>& is_good, std::vector<Node>& out) const {
    const auto [first, last] = t_.of_kind(p_.kind[v]);
    std::copy_if(first, last, std::back_inserter(out), [&](Node u) { return is_good[t_.type[u - t_.nets]] != 0; });
  }

  // -- how it fits to what is placed ------------------------------------------------------------------------------------

  /// How many of these pins are placed on this net?
  std::size_t count_placed(const Pins& pins, Node net) const {
    std::size_t n = 0;
    for (std::size_t i = pins.first; i < pins.last; ++i) n += place_[pins.p[i].to] == net;
    return n;
  }
  /// If pins share a net: how many more pins without a place are there than nets that still need one?
  std::ptrdiff_t count_spare(const Pins& pins) const {
    std::ptrdiff_t spare = static_cast<std::ptrdiff_t>(count_placed(pins, kNone));
    for (std::size_t j = pins.first; j < pins.last_there; ++j) spare -= count_placed(pins, pins.t[j].to) == 0;
    return spare;
  }

  /// Could device v be device u, as far as its neighbours are placed?
  bool agrees(Node v, Node u) const {
    return for_all_pins(v, u, [&](const Pins& pins) {
      for (std::size_t i = pins.first; i < pins.last; ++i) {
        const Node net = place_[pins.p[i].to];
        if (net != kNone && pins.there(net) < (pins.merge() ? 1 : count_placed(pins, net))) return false;
      }
      return !pins.merge() || count_spare(pins) >= 0;
    });
  }

  // -- the lists --------------------------------------------------------------------------------------------------------

  /// Replaces the list of v by what add() puts on it. False if nothing is left.
  template <class F>
  bool new_list(Node v, F&& add) {
    const auto first = static_cast<std::uint32_t>(pool_.size());
    add();
    trail_.emplace_back(v, list_[v]);
    list_[v] = {first, static_cast<std::uint32_t>(pool_.size()) - first};
    if (list_[v].size <= 1) ready_.push_back(v);
    return list_[v].size > 0;
  }

  /// Keeps what still agrees with everything that is placed. False if nothing is left.
  template <class F>
  bool narrow(Node v, F&& good) {
    const List old = list_[v];
    spend(old.size);
    std::uint32_t bad = 0;
    while (bad < old.size && good(pool_[old.first + bad])) ++bad;
    if (bad == old.size) return true;
    return new_list(v, [&] {
      for (std::uint32_t k = 0; k < old.size; ++k) {
        const Node u = pool_[old.first + k];
        if (k < bad || (k > bad && good(u))) pool_.push_back(u);
      }
    });
  }

  /// Puts v on u and tells the neighbours. On failure, `stuck` is the one that has no place left.
  bool put(Node v, Node u, Node& stuck) {
    place_[v] = u;
    if (owner_[u] == kNone) owner_[u] = v;
    if (is_net(v)) {
      const Link *const p = p_.links_begin(v), *const t = t_.links_begin(u), *const t_end = t_.links_end(u);
      for (std::size_t i = 0; i < p_.link_count(v); ++i) {
        const Node d = p[i].to;
        if (i > 0 && p[i - 1].to == d && p[i - 1].key == p[i].key) continue;
        stuck = d;
        if (place_[d] != kNone) {
          if (!is_in_order(d, place_) || !narrow_pins(d, stuck)) return false;
        } else if (list_[d].exists()) {
          if (!narrow(d, [&](Node x) { return agrees(d, x); })) return false;
        } else {
          const auto pins = with_key(t, t_end, p[i].key);
          const auto add_all = [&] { add_devices(d, pins.first, pins.second); };
          if (pins.second - pins.first <= kFew && !new_list(d, add_all)) return false;
        }
      }
      return true;
    }
    stuck = v;
    return is_in_order(v, place_) && narrow_pins(v, stuck);
  }

  /// The nets at the pins of a device that is placed: what is left for those that are not?
  bool narrow_pins(Node v, Node& stuck) {
    return for_all_pins(v, place_[v], [&](const Pins& pins) {
      const std::ptrdiff_t spare = pins.merge() ? count_spare(pins) : 0;
      if (spare < 0) {
        stuck = v;
        return false;
      }
      for (std::size_t i = pins.first; i < pins.last; ++i) {
        const Node y = pins.p[i].to;
        if (place_[y] != kNone || (i > pins.first && pins.p[i - 1].to == y)) continue;
        const std::size_t needed = pins.here(y);
        const auto is_left = [&](Node z) {
          const std::size_t taken = count_placed(pins, z);
          return pins.there(z) >= (pins.merge() ? 1 : needed + taken) && (!pins.merge() || spare > 0 || taken == 0);
        };
        stuck = y;
        if (list_[y].exists()) {
          if (!narrow(y, is_left)) return false;
          continue;
        }
        spend(pins.last_there - pins.first);
        const bool good = new_list(y, [&] {
          for (std::size_t j = pins.first; j < pins.last_there; ++j) {
            const Node z = pins.t[j].to;
            if ((j == pins.first || pins.t[j - 1].to != z) && is_left(z) && fits(y, z)) pool_.push_back(z);
          }
        });
        if (!good) return false;
      }
      return true;
    });
  }

  void add_devices(Node d, const Link* first, const Link* last) {
    spend(static_cast<std::size_t>(last - first));
    for (const Link* x = first; x != last; ++x) {
      if (x > first && x[-1].to == x->to) continue;
      if (fits(d, x->to) && agrees(d, x->to)) pool_.push_back(x->to);
    }
  }

  // -- the search -------------------------------------------------------------------------------------------------------

  void spend(std::size_t work) {
    limit_ -= std::min(limit_, work + 1);
  }

  /// The next node: one that has only one place left, or the most difficult one.
  Node choose() {
    while (!ready_.empty()) {
      const Node v = ready_.back();
      ready_.pop_back();
      if (place_[v] == kNone && list_[v].exists() && list_[v].size <= 1) return v;
    }
    Node best = kNone;
    double least = 0;
    for (Node v = 0; v < nodes_; ++v) {
      if (place_[v] != kNone || !list_[v].exists()) continue;
      const double now = list_[v].size / weight_[v];
      if (best != kNone && now >= least) continue;
      best = v;
      least = now;
      if (list_[v].size <= 1) break;
    }
    if (best != kNone) return best;

    // Nothing is next to what is placed, except across nets with very many pins.
    const Link *from = nullptr, *to = nullptr;
    for (Node v = p_.nets; v < nodes_; ++v) {
      if (place_[v] != kNone) continue;
      const auto consider = [&](const Link* first, const Link* last) {
        if (best != kNone && last - first >= to - from) return;
        best = v;
        from = first;
        to = last;
      };
      for (const Link* i = p_.links_begin(v); i != p_.links_end(v); ++i) {
        if (place_[i->to] == kNone) continue;
        const Node net = place_[i->to];
        const std::uint64_t key = key_at_net(i->key, p_.kind[v]);
        const auto [first, last] = with_key(t_.links_begin(net), t_.links_end(net), key);
        consider(first, last);
      }
    }
    if (best != kNone) {
      new_list(best, [&] { add_devices(best, from, to); });
      return best;
    }
    for (Node v = p_.nets; v < nodes_ && best == kNone; ++v) {  // a part of the pattern that is not connected with the rest
      if (place_[v] == kNone) best = v;
    }
    new_list(best, [&] {
      const auto [first, last] = t_.of_kind(p_.kind[best]);
      spend(static_cast<std::size_t>(last - first));
      std::vector<char> is_good;
      find_types(best, [&](Node u) { return fits(best, u); }, is_good);
      add_all(best, is_good, pool_);
    });
    return best;
  }

  bool is_full(Node u) const { return std::count(place_.begin() + p_.nets, place_.end(), u) >= t_.pieces[u]; }

  void blame(Levels& set, Node v) const {
    const std::uint32_t level = level_of_[v];
    if (level == kNone) return;
    if (set.empty()) set.assign((nodes_ + 63) / 64, 0);
    set[level / 64] |= std::uint64_t{1} << (level % 64);
  }
  static void forgive(Levels& set, std::size_t level) {
    if (!set.empty()) set[level / 64] &= ~(std::uint64_t{1} << (level % 64));
  }

  /// Adds the levels that made the list of v as short as it is.
  void blame_neighbours(Levels& set, Node v) const {
    for (const Link* i = p_.links_begin(v); i != p_.links_end(v); ++i) {
      blame(set, i->to);
      if (is_net(i->to) || level_of_[i->to] == kNone) continue;
      // The other nets of this device can have taken the places that v would need.
      for (const Link* k = p_.links_begin(i->to); k != p_.links_end(i->to); ++k) blame(set, k->to);
    }
  }
  /// Adds everything that has to do with the failure of v. If it is a device, others can have taken the room that it needs.
  void blame_all(Levels& set, Node v) const {
    blame(set, v);
    blame_neighbours(set, v);
    if (is_net(v) || place_[v] == kNone || !has_room(place_[v])) return;
    for (Node w = p_.nets; w < nodes_; ++w) {
      if (place_[w] != place_[v]) continue;
      blame(set, w);
      blame_neighbours(set, w);
    }
  }

  void take_back(Level& level) {
    for (; trail_.size() > level.trail; trail_.pop_back()) list_[trail_.back().first] = trail_.back().second;
    pool_.resize(level.pool);
    const Node v = level.node;
    if (owner_[place_[v]] == v) owner_[place_[v]] = kNone;
    place_[v] = level_of_[v] = kNone;
  }

  /// Tries the given place for the first node.
  Answer search(Node start, Node there, std::size_t limit) {
    const std::size_t given = limit;
    limit_ = limit;
    const auto finish = [&](Answer answer) {
      work_left_ -= std::min(work_left_, given - limit_);
      if (answer != Answer::yes) {
        while (depth_ > 0) take_back(levels_[--depth_]);
      }
      trail_.clear();
      pool_.clear();
      ready_.clear();
      std::fill(list_.begin(), list_.end(), List());
      return answer;
    };
    levels_.resize(nodes_);
    const auto open_level = [&](Node v) {
      Level& level = levels_[depth_];
      level.node = v;
      level.next = 0;
      level.blame.clear();
    };
    depth_ = 0;
    pool_.push_back(there);
    list_[start] = {0, 1};
    open_level(start);
    for (;;) {
      Level& level = levels_[depth_];
      const Node v = level.node;
      if (level.next < list_[v].size) {
        if (limit_ == 0) return finish(Answer::unknown);
        spend(1);
        const Node u = pool_[list_[v].first + level.next++];
        const Node other = owner_[u];
        if (other != kNone && !may_share(v, other, u)) {
          blame(level.blame, other);
          continue;
        }
        if (other != kNone && !is_net(v) && is_full(u)) {
          for (Node w = p_.nets; w < nodes_; ++w) {
            if (place_[w] == u) blame(level.blame, w);
          }
          continue;
        }
        const auto [first, last] = t_.rivals_of(u);
        const Node* const rival = std::find_if(first, last, [&](Node x) { return owner_[x] != kNone; });
        if (rival != last) {
          blame(level.blame, owner_[*rival]);
          continue;
        }
        level.trail = static_cast<std::uint32_t>(trail_.size());
        level.pool = static_cast<std::uint32_t>(pool_.size());
        level_of_[v] = static_cast<std::uint32_t>(depth_);
        Node stuck = kNone;
        if (put(v, u, stuck) && (depth_ + 1 < nodes_ || (stuck = find_leftover(place_)) == kNone)) {
          if (++depth_ == nodes_) return finish(Answer::yes);
          open_level(choose());
          continue;
        }
        ++weight_[stuck];
        blame_all(level.blame, stuck);
        forgive(level.blame, depth_);
        take_back(level);
        ready_.clear();
        continue;
      }

      // Nothing is left to try here. Back to the last decision that has to do with it.
      blame_neighbours(level.blame, v);
      std::size_t back = level.blame.empty() ? 0 : depth_;
      while (back > 0 && (level.blame[(back - 1) / 64] >> ((back - 1) % 64) & 1) == 0) --back;
      if (back == 0) return finish(Answer::no);
      --back;
      Levels& set = levels_[back].blame;
      if (set.empty()) set.assign(level.blame.size(), 0);
      for (std::size_t w = 0; w < set.size(); ++w) set[w] |= level.blame[w];
      forgive(set, back);
      while (depth_ > back) take_back(levels_[--depth_]);
      ready_.clear();
    }
  }

  static constexpr std::ptrdiff_t kFew = 64;

  std::size_t work_left_, limit_ = 0;

  std::vector<Node> place_;               // node of the pattern -> node of the target
  std::vector<std::uint32_t> level_of_;   // node of the pattern -> when it was placed
  std::vector<Node> owner_;               // node of the target -> the first node that was placed there
  std::vector<List> list_;
  std::vector<Node> pool_;                           // all lists, the newest last
  std::vector<std::pair<Node, List>> trail_;         // lists as they were before
  std::vector<Node> ready_;                          // nodes whose list became very short
  std::vector<double> weight_;                       // how often this node was the one that got stuck
  std::vector<Level> levels_;
  std::size_t depth_ = 0;
};

// -- the thorough search ----------------------------------------------------------------------------------------------

class ThoroughSearch : private Rules {
 public:
  ThoroughSearch(const ProofGraph& pattern, const ProofGraph& target, const Freedom& freedom, std::size_t max_work)
      : Rules(pattern, target, freedom),
        words_((target.count + 63) / 64),
        work_left_(max_work),
        size_(nodes_, 0),
        weight_(nodes_, 1),
        is_late_(nodes_, 0) {}

  /// It is known that `start` has one of the given places, if there is an answer at all.
  Answer run(Node start, const std::vector<Node>& places, std::vector<Node>& map) {
    if (nodes_ * words_ > kMostMemory) return Answer::unknown;
    possible_.assign(nodes_ * words_, 0);
    for (Node v = 0; v < nodes_; ++v) {
      const auto [first, last] = t_.of_kind(p_.kind[v]);
      if (v == start) {
        for (const Node u : places) allow(v, u);
      } else if (is_net(v)) {
        for (Node u = 0; u < t_.nets; ++u) allow(v, u);
      } else {
        for (const Node* u = first; u != last; ++u) allow(v, *u);
      }
      if (size_[v] == 0) return Answer::no;
      if (size_[v] == 1) single_.push_back(v);
    }
    std::size_t most = 0;
    for (Node u = 0; u < t_.count; ++u) most = std::max(most, t_.link_count(u));
    taken_by_.assign(most, kNone);
    seen_.assign(most, 0);
    for (Node v = 0; v < nodes_; ++v) look_around(v);

    struct Level {
      Node node, place;
      std::size_t trail;
    };
    std::vector<Level> levels;
    bool good = propagate();
    for (;;) {
      if (work_left_ == 0) return Answer::unknown;
      const Node v = good ? choose() : kNone;
      if (good && v == kNone) {
        map.resize(nodes_);
        for (Node w = 0; w < nodes_; ++w) map[w] = first_place(w);
        if (is_correct(map)) return Answer::yes;
        good = false;  // too many devices share a place, or something is left over
      }
      if (!good) {  // the latest decision was wrong, and it would be for every node that looks the same
        if (levels.empty()) return Answer::no;
        const Level wrong = levels.back();
        levels.pop_back();
        undo(wrong.trail);
        for (const Node w : interchangeable_with(wrong.node)) {
          if (has(w, wrong.place)) remove(w, wrong.place);
        }
      } else {
        const Node u = first_place(v);
        levels.push_back({v, u, trail_.size()});
        for_each_place(v, [&](Node x) {
          if (x != u) remove(v, x);
        });
      }
      good = propagate();
    }
  }

 private:
  using Word = std::uint64_t;

  // -- the sets of possible places --------------------------------------------------------------------------------------

  bool has(Node v, Node u) const { return (possible_[v * words_ + u / 64] >> (u % 64) & 1) != 0; }
  void allow(Node v, Node u) {
    if (!fits(v, u)) return;
    possible_[v * words_ + u / 64] |= Word{1} << (u % 64);
    ++size_[v];
  }
  void remove(Node v, Node u) {
    possible_[v * words_ + u / 64] &= ~(Word{1} << (u % 64));
    trail_.emplace_back(v, u);
    if (--size_[v] == 1) single_.push_back(v);
    if (size_[v] > 0) return;
    stuck_ = true;
    ++weight_[v];
  }
  void undo(std::size_t trail) {
    for (; trail_.size() > trail; trail_.pop_back()) {
      const auto [v, u] = trail_.back();
      possible_[v * words_ + u / 64] |= Word{1} << (u % 64);
      ++size_[v];
    }
    news_ = trail;
  }
  /// f may remove places.
  template <class F>
  void for_each_place(Node v, F&& f) const {
    for (std::size_t w = 0; w < words_; ++w) {
      const auto first = static_cast<Node>(w * 64);
      Word left = possible_[v * words_ + w];
      for (Node u = first; left != 0; ++u, left >>= 1) {
        if ((left & 0xff) == 0) {
          left >>= 7;
          u += 7;
        } else if ((left & 1) != 0) {
          f(u);
        }
      }
    }
  }
  Node first_place(Node v) const {
    std::size_t w = 0;
    while (possible_[v * words_ + w] == 0) ++w;
    auto u = static_cast<Node>(w * 64);
    while (!has(v, u)) ++u;
    return u;
  }

  // -- what follows from them -------------------------------------------------------------------------------------------

  void spend(std::size_t work) { work_left_ -= std::min(work_left_, work); }

  /// Can all pins of v be matched with pins of u, each with one of its own, so that the neighbours are possible?
  bool is_supported(Node v, Node u) {
    const Link *i = p_.links_begin(v), *const i_end = p_.links_end(v);
    const Link *j = t_.links_begin(u), *const j_end = t_.links_end(u);
    while (i != i_end) {
      const Link* const first = i;
      while (i != i_end && i->key == first->key) ++i;
      const auto [from, to] = with_key(j, j_end, first->key);
      const bool merge = !is_net(v) && to - from < i - first;  // see Pins
      if (!can_match(first, i, from, to, merge || (is_net(v) && has_room(u)))) return false;
      for (const Link* there = from; merge && there != to; ++there) {
        if (std::none_of(first, i, [&](const Link& x) { return has(x.to, there->to); })) return false;
      }
      j = to;
    }
    if (is_net(v) || is_plain_stack(v, u)) return true;
    spend(kStackWork);
    std::vector<Image> images;
    return has_right_shape(v, u, [&](Node net) { return size_[net] == 1 ? first_place(net) : kNone; }, images);
  }

  bool can_match(const Link* first, const Link* last, const Link* from, const Link* to, bool can_share) {
    const auto size = can_share ? 1 : static_cast<std::size_t>(last - first), all = static_cast<std::size_t>(to - from);
    if (all < size) return false;
    // Who has at least as many choices as there are pins finds one in any case. Only the others can get into each
    // other's way.
    choices_.clear();
    rows_.clear();
    for (const Link* i = first; i != last; ++i) {
      const std::size_t begin = choices_.size();
      const auto add = [&](const Link* j) { choices_.push_back(static_cast<std::uint32_t>(j - from)); };
      if (all <= words_) {
        const Link* j = from;
        for (; j != to && choices_.size() < begin + size; ++j) {
          if (has(i->to, j->to)) add(j);
        }
        spend(static_cast<std::size_t>(j - from));
      } else {
        spend(words_ + size_[i->to]);
        for_each_place(i->to, [&](Node u) {
          if (choices_.size() >= begin + size) return;
          const Link* j = std::lower_bound(from, to, u, [](const Link& x, Node node) { return x.to < node; });
          for (; j != to && j->to == u; ++j) add(j);
        });
      }
      const std::size_t found = choices_.size() - begin;
      if (found == 0) return false;
      if (found >= size) {
        choices_.resize(begin);
      } else {
        rows_.emplace_back(static_cast<std::uint32_t>(begin), static_cast<std::uint32_t>(choices_.size()));
      }
    }
    bool good = true;
    for (std::uint32_t row = 0; good && row < rows_.size(); ++row) {
      ++round_;
      good = settle(row);
    }
    for (const std::uint32_t c : choices_) taken_by_[c] = kNone;
    return good;
  }

  /// Finds a pin for this row. Rows that have one already may have to move to another one.
  bool settle(std::uint32_t row) {
    for (std::uint32_t k = rows_[row].first; k < rows_[row].second; ++k) {
      const std::uint32_t c = choices_[k];
      spend(1);
      if (seen_[c] == round_) continue;
      seen_[c] = round_;
      if (taken_by_[c] != kNone && !settle(taken_by_[c])) continue;
      taken_by_[c] = row;
      return true;
    }
    return false;
  }

  void look_around(Node v) {
    for_each_place(v, [&](Node u) {
      if (!is_supported(v, u)) remove(v, u);
    });
  }

  /// Takes away what has become impossible, until nothing changes. False if a node has no place left.
  bool propagate() {
    while (!stuck_ && work_left_ > 0) {
      if (!single_.empty()) {
        const Node v = single_.back();
        single_.pop_back();
        if (size_[v] != 1) continue;
        const Node u = first_place(v);
        spend(nodes_);
        for (Node w = is_net(v) ? 0 : p_.nets; w < (is_net(v) ? p_.nets : nodes_); ++w) {
          if (w != v && has(w, u) && !may_share(v, w, u)) remove(w, u);
        }
        for (auto [x, last] = t_.rivals_of(u); x != last; ++x) {
          for (Node w = 0; w < nodes_; ++w) {
            if (has(w, *x)) remove(w, *x);
          }
        }
        for (const Link* i = p_.links_begin(v); is_net(v) && i != p_.links_end(v); ++i) {
          if (p_.stack(i->to) != nullptr) wait(i->to);  // its transistors can be looked at when all its gates are known
        }
      } else if (news_ < trail_.size()) {
        const auto [v, u] = trail_[news_++];
        ask_neighbours(v, u);
      } else if (!late_.empty()) {
        const Node v = late_.back();
        late_.pop_back();
        is_late_[v] = 0;
        look_around(v);
      } else {
        return true;
      }
    }
    const bool good = !stuck_;
    stuck_ = false;
    single_.clear();
    for (const Node v : late_) is_late_[v] = 0;
    late_.clear();
    return good;
  }

  /// v will look around when there is nothing else to do.
  void wait(Node v) {
    if (!is_late_[v]) late_.push_back(v);
    is_late_[v] = 1;
  }

  /// v cannot be u any more. Who relied on that?
  void ask_neighbours(Node v, Node u) {
    const Link* const begin = p_.links_begin(v);
    for (const Link* i = begin; i != p_.links_end(v); ++i) {
      const Node w = i->to;
      if (i != begin && i[-1].to == w && i[-1].key == i->key) continue;
      if (is_net(w) && p_.link_count(w) > kMany) {  // so many neighbours that it is better to wait for all the news
        wait(w);
        continue;
      }
      const auto [from, to] = with_key(t_.links_begin(u), t_.links_end(u), i->key);
      spend(static_cast<std::size_t>(to - from));
      for (const Link* j = from; j != to; ++j) {
        if (has(w, j->to) && !is_supported(w, j->to)) remove(w, j->to);
      }
    }
  }

  // -- decisions --------------------------------------------------------------------------------------------------------

  Node choose() const {
    Node best = kNone;
    double least = 0;
    for (Node v = 0; v < nodes_; ++v) {
      if (size_[v] < 2) continue;
      const double now = size_[v] / weight_[v];
      if (best != kNone && now >= least) continue;
      best = v;
      least = now;
    }
    return best;
  }

  /// The nodes that a symmetry of the pattern exchanges for v, among them v. Only a symmetry that also keeps the possible
  /// places of every node counts, what may be tied together, and what may have other connections. It turns every place of
  /// the pattern into another one, so if v cannot be u, then neither can any of these.
  std::vector<Node> interchangeable_with(Node v) {
    std::vector<Node> out{v};
    const auto same_places = [&](Node w) {
      const auto at = [&](Node x) { return possible_.begin() + static_cast<std::ptrdiff_t>(x * words_); };
      return size_[v] == size_[w] && std::equal(at(v), at(v + 1), at(w));
    };
    bool alone = true;
    for (Node w = 0; w < nodes_ && alone; ++w) alone = w == v || p_.kind[w] != p_.kind[v] || !same_places(w);
    spend(nodes_);
    if (alone) return out;
    Graph graph = p_.graph;
    for (Node w = 0; w < nodes_; ++w) {
      std::uint64_t h = graph.label[w];
      if (is_net(w)) h = combine(combine(h, may_be_tied(w)), p_.open[w] != 0);
      for (std::size_t k = 0; k < words_; ++k) h = combine(h, possible_[w * words_ + k]);
      graph.label[w] = h;
    }
    spend(nodes_ * words_ + graph.arcs.size());
    const CanonicalOrder found = canonical_order(graph, {}, 100 * (graph.arcs.size() + nodes_));
    for (Node w = 0; found.hash && w < nodes_; ++w) {
      if (w != v && found.orbit[w] == found.orbit[v]) out.push_back(w);
    }
    return out;
  }

  static constexpr std::size_t kMostMemory = std::size_t{1} << 23;  // words
  static constexpr std::size_t kMany = 12;
  static constexpr std::size_t kStackWork = 100;  // to look at one

  const std::size_t words_;
  std::size_t work_left_;
  std::vector<Word> possible_;               // [v * words_ ...] a bit for each node of the target
  std::vector<std::uint32_t> size_;          // of each of these sets
  std::vector<std::pair<Node, Node>> trail_;  // what was removed, in this order
  std::size_t news_ = 0;                     // the first entry of trail_ that nobody has looked at
  std::vector<Node> single_, late_;          // nodes that have one place left, and nodes that have to look around
  std::vector<double> weight_;               // how often this node was the one without a place
  std::vector<char> is_late_;
  bool stuck_ = false;
  // scratch for the matching
  std::vector<std::uint32_t> choices_, taken_by_;
  std::vector<std::pair<std::uint32_t, std::uint32_t>> rows_;  // of choices_
  std::vector<std::size_t> seen_;
  std::size_t round_ = 0;
};

/// Are there as many devices of each kind as the pattern has?
bool has_enough_devices(const ProofGraph& pattern, const ProofGraph& target, const Freedom& freedom) {
  const std::vector<Node>& all = pattern.by_kind;
  for (std::size_t i = 0; i < all.size();) {
    const std::size_t first = i;
    while (i < all.size() && pattern.kind[all[i]] == pattern.kind[all[first]]) ++i;
    std::size_t missing = i - first;
    const auto [from, to] = target.of_kind(pattern.kind[all[first]]);
    for (const Node* u = from; u != to && missing > 0; ++u) {
      missing -= std::min<std::size_t>(missing, freedom.ties ? target.pieces[*u] : 1);
    }
    if (missing > 0) return false;
  }
  return true;
}

}  // namespace

InsideEffort InsideEffort::usual(const ProofGraph& target, double factor) {
  const double once = 20.0 * static_cast<double>(target.links.size());  // it takes this much to look at every place at all
  return {static_cast<std::size_t>(factor * (4e6 + once)), static_cast<std::size_t>(factor * (2e8 + once))};
}

Answer find_inside(const ProofGraph& pattern, const ProofGraph& target, const Freedom& freedom, std::vector<Node>& map,
                   const InsideEffort& effort) {
  if (!has_enough_devices(pattern, target, freedom)) return Answer::no;
  if (pattern.count == 0) {
    map.clear();
    return Answer::yes;
  }
  Node start = kNone;
  std::vector<Node> places;
  const Answer answer = QuickSearch(pattern, target, freedom, effort.quick).run(map, start, places);
  if (answer != Answer::unknown) return answer;
  return ThoroughSearch(pattern, target, freedom, effort.thorough).run(start, places, map);
}

std::vector<std::pair<std::uint32_t, std::uint32_t>> paired_parts(const ProofGraph& pattern, const ProofGraph& target,
                                                                  const std::vector<Node>& map) {
  std::vector<std::pair<std::uint32_t, std::uint32_t>> out;
  std::vector<Image> images;
  for (Node v = pattern.nets; v < pattern.count; ++v) {
    if (pattern.stack(v) == nullptr) {
      out.emplace_back(pattern.means[v], target.means[map[v]]);
      continue;
    }
    find_stack(pattern, target, v, map[v], [&](Node net) { return map[net]; }, images);
    for (const Image& image : images) {
      for (const std::uint32_t part : image.from) out.emplace_back(part, image.part);
    }
  }
  return out;
}

}  // namespace sgm
