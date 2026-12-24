#include "containment.h"

#include <algorithm>

namespace sgm {
namespace {

using Link = ProofGraph::Link;

class InsideSearch {
 public:
  InsideSearch(const ProofGraph& pattern, const ProofGraph& target, const Freedom& freedom, std::size_t max_work)
      : p_(pattern),
        t_(target),
        free_(freedom),
        nodes_(static_cast<Node>(pattern.graph.size())),
        work_left_(max_work),
        place_(nodes_, kNone),
        level_of_(nodes_, kNone),
        owner_(target.graph.size(), kNone),
        list_(nodes_),
        weight_(nodes_, 1) {}

  Answer run(std::vector<Node>& map) {
    // The start is the device with the fewest places.
    Node start = kNone;
    std::vector<Node> places;
    for (Node v = p_.nets; v < nodes_; ++v) {
      std::vector<Node> now;
      const auto [first, last] = t_.with_label(p_.graph.label[v]);
      for (const Node* u = first; u != last; ++u) {
        if (fits(v, *u) && surroundings_fit(v, *u)) now.push_back(*u);
      }
      if (now.empty()) return Answer::no;
      if (start != kNone && now.size() >= places.size()) continue;
      start = v;
      places = std::move(now);
    }
    // Most places are ruled out within a few steps, but some take long. The rest does not wait for these.
    for (std::size_t limit = 50 * nodes_;; limit *= 8) {
      std::vector<Node> undecided;
      for (const Node u : places) {
        const Answer answer = search(start, u, std::min(limit, work_left_));
        if (answer == Answer::yes) {
          map = place_;
          return is_correct() ? Answer::yes : Answer::unknown;  // it always is
        }
        if (answer == Answer::unknown) undecided.push_back(u);
      }
      if (undecided.empty()) return Answer::no;
      if (work_left_ == 0) return Answer::unknown;
      places = std::move(undecided);
    }
  }

 private:
  /// The places that are left for a node: a range of pool_. Only nodes next to something that is placed have a list.
  struct List {
    std::uint32_t first = 0, size = kNone;
    bool exists() const { return size != kNone; }
  };
  struct Level {
    Node node;
    std::uint32_t next;                // the next entry of its list that will be tried
    std::uint32_t trail, pool;         // sizes before the current entry was placed
    std::vector<std::uint64_t> blame;  // levels that have to do with the failure of the entries so far
  };

  bool is_net(Node v) const { return v < p_.nets; }

  // -- what a single node says ------------------------------------------------------------------------------------------

  bool fits(Node v, Node u) const {
    if (!is_net(v)) {
      if (p_.graph.label[v] != t_.graph.label[u] || p_.link_count(v) != t_.link_count(u)) return false;
      return free_.gates || p_.in_gate[v] || !t_.in_gate[u];
    }
    const Role want = p_.role[v], have = t_.role[u];
    if (want != have) {
      const bool tied = free_.ties && want == Role::signal && p_.open[v];
      const bool local = free_.any_supply && have == Role::signal;
      if (!tied && !local) return false;
    }
    const Link *i = p_.links_begin(v), *const i_end = p_.links_end(v);
    const Link *j = t_.links_begin(u), *const j_end = t_.links_end(u);
    if (p_.open[v] || free_.taps ? j_end - j < i_end - i : j_end - j != i_end - i) return false;
    while (i != i_end) {  // enough pins of each kind
      const Link* const i_begin = i;
      while (i != i_end && i->key == i_begin->key) ++i;
      j = std::lower_bound(j, j_end, i_begin->key, [](const Link& x, std::uint64_t key) { return x.key < key; });
      if (j_end - j < i - i_begin || j[i - i_begin - 1].key != i_begin->key) return false;
    }
    return true;
  }

  /// Is there a partner for each neighbour of this device?
  bool surroundings_fit(Node v, Node u) const {
    const Link *const p = p_.links_begin(v), *const t = t_.links_begin(u);
    const std::size_t size = p_.link_count(v);
    for (std::size_t first = 0, last; first < size; first = last) {
      for (last = first + 1; last < size && p[last].key == p[first].key;) ++last;
      for (std::size_t i = first; i < last; ++i) {
        bool found = false;
        for (std::size_t j = first; j < last && !found; ++j) found = fits(p[i].to, t[j].to);
        if (!found) return false;
      }
    }
    return true;
  }

  // -- how it fits to what is placed ------------------------------------------------------------------------------------

  /// How many of the pins in the range [first, last) of device d are placed on `net`, and how many such pins device x has.
  static std::size_t count(const Link* links, std::size_t first, std::size_t last, Node net) {
    std::size_t n = 0;
    for (std::size_t i = first; i < last; ++i) n += links[i].to == net;
    return n;
  }
  std::size_t count_placed(const Link* links, std::size_t first, std::size_t last, Node net) const {
    std::size_t n = 0;
    for (std::size_t i = first; i < last; ++i) n += place_[links[i].to] == net;
    return n;
  }

  /// Could device v be device u, as far as its neighbours are placed?
  bool agrees(Node v, Node u) const {
    const Link *const p = p_.links_begin(v), *const t = t_.links_begin(u);
    const std::size_t size = p_.link_count(v);
    for (std::size_t first = 0, last; first < size; first = last) {  // interchangeable pins are next to each other
      for (last = first + 1; last < size && p[last].key == p[first].key;) ++last;
      for (std::size_t i = first; i < last; ++i) {
        const Node there = place_[p[i].to];
        if (there != kNone && count_placed(p, first, last, there) > count(t, first, last, there)) return false;
      }
    }
    return true;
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
    const Link *const p = p_.links_begin(v), *const t = t_.links_begin(u);
    const std::size_t size = p_.link_count(v);
    if (is_net(v)) {
      const Link* const t_end = t_.links_end(u);
      for (std::size_t i = 0; i < size; ++i) {
        const Node d = p[i].to;
        if (i > 0 && p[i - 1].to == d && p[i - 1].key == p[i].key) continue;
        stuck = d;
        if (place_[d] != kNone) {
          if (!narrow_pins(d, stuck)) return false;
        } else if (list_[d].exists()) {
          if (!narrow(d, [&](Node x) { return agrees(d, x); })) return false;
        } else {
          const auto [first, last] = with_key(t, t_end, p[i].key);
          if (last - first <= kFew && !new_list(d, [&] { add_devices(d, first, last); })) return false;
        }
      }
      return true;
    }
    return narrow_pins(v, stuck);
  }

  /// The nets (or parts) at the pins of a device that is placed: what is left for those that are not?
  bool narrow_pins(Node v, Node& stuck) {
    const Link *const p = p_.links_begin(v), *const t = t_.links_begin(place_[v]);
    const std::size_t size = p_.link_count(v);
    for (std::size_t first = 0, last; first < size; first = last) {
      for (last = first + 1; last < size && p[last].key == p[first].key;) ++last;
      for (std::size_t i = first; i < last; ++i) {
        const Node y = p[i].to;
        if (place_[y] != kNone || (i > first && p[i - 1].to == y)) continue;
        const std::size_t needed = count(p, first, last, y);
        const auto left = [&](Node z) {
          return count(t, first, last, z) >= needed + count_placed(p, first, last, z);
        };
        stuck = y;
        if (list_[y].exists()) {
          if (!narrow(y, left)) return false;
          continue;
        }
        spend(last - first);
        const bool good = new_list(y, [&] {
          for (std::size_t j = first; j < last; ++j) {
            const Node z = t[j].to;
            if (j > first && t[j - 1].to == z) continue;
            if (left(z) && fits(y, z) && (is_net(y) || agrees(y, z))) pool_.push_back(z);
          }
        });
        if (!good) return false;
      }
    }
    return true;
  }

  static std::pair<const Link*, const Link*> with_key(const Link* first, const Link* last, std::uint64_t key) {
    struct Less {
      bool operator()(const Link& x, std::uint64_t k) const { return x.key < k; }
      bool operator()(std::uint64_t k, const Link& x) const { return k < x.key; }
    };
    return std::equal_range(first, last, key, Less());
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
        if (!is_net(i->to) || place_[i->to] == kNone) continue;
        const Node net = place_[i->to];
        const std::uint64_t key = key_at_net(i->key, p_.graph.label[v]);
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
      const auto [first, last] = t_.with_label(p_.graph.label[best]);
      spend(static_cast<std::size_t>(last - first));
      for (const Node* u = first; u != last; ++u) {
        if (fits(best, *u)) pool_.push_back(*u);
      }
    });
    return best;
  }

  using Levels = std::vector<std::uint64_t>;  // a set of levels, one bit for each. Empty until something is added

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
      if (!is_net(v) || level_of_[i->to] == kNone) continue;
      for (const Link* k = p_.links_begin(i->to); k != p_.links_end(i->to); ++k) blame(set, k->to);  // used the same pins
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
        if (other != kNone && !(free_.ties && is_net(v) && p_.open[v] && p_.open[other])) {
          blame(level.blame, other);
          continue;
        }
        level.trail = static_cast<std::uint32_t>(trail_.size());
        level.pool = static_cast<std::uint32_t>(pool_.size());
        level_of_[v] = static_cast<std::uint32_t>(depth_);
        Node stuck = kNone;
        if (put(v, u, stuck)) {
          if (++depth_ == nodes_) return finish(Answer::yes);
          open_level(choose());
          continue;
        }
        ++weight_[stuck];
        blame_neighbours(level.blame, stuck);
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

  bool is_correct() const {
    std::vector<Node> user(t_.graph.size(), kNone);
    for (Node v = 0; v < nodes_; ++v) {
      const Node u = place_[v];
      if (u == kNone || !fits(v, u)) return false;
      const bool shared = free_.ties && is_net(v) && p_.open[v];
      if (user[u] != kNone && !(shared && p_.open[user[u]])) return false;
      user[u] = v;
      if (is_net(v)) continue;
      const Link *const p = p_.links_begin(v), *const t = t_.links_begin(u);
      std::vector<std::pair<std::uint64_t, Node>> want, have;
      for (std::size_t i = 0; i < p_.link_count(v); ++i) {
        want.emplace_back(p[i].key, place_[p[i].to]);
        have.emplace_back(t[i].key, t[i].to);
      }
      std::sort(want.begin(), want.end());
      std::sort(have.begin(), have.end());
      if (want != have) return false;
    }
    return true;
  }

  static constexpr std::ptrdiff_t kFew = 64;

  const ProofGraph& p_;
  const ProofGraph& t_;
  const Freedom free_;
  const Node nodes_;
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

}  // namespace

Answer find_inside(const ProofGraph& pattern, const ProofGraph& target, const Freedom& freedom, std::vector<Node>& map,
                   std::size_t max_work) {
  if (pattern.graph.size() - pattern.nets > target.graph.size() - target.nets ||
      !std::includes(target.labels.begin(), target.labels.end(), pattern.labels.begin(), pattern.labels.end())) {
    return Answer::no;
  }
  if (pattern.graph.size() == 0) {
    map.clear();
    return Answer::yes;
  }
  return InsideSearch(pattern, target, freedom, max_work).run(map);
}

}  // namespace sgm
