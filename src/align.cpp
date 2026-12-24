#include "align.h"

#include <algorithm>
#include <iterator>
#include <numeric>

#include "hash.h"

namespace sgm {
namespace {

using Contact = View::Contact;

constexpr std::size_t kSmallTable = 10'000;  // pairs of items of one kind

/// Calls f(x, x_end, y, y_end) for the contacts of both items in each slot they have in common.
template <class F>
void for_each_slot(const View& e, const View& c, const Translation& to_c, const View::Item& a, const View::Item& b,
                   F&& f) {
  const Contact *x = e.contacts.data() + a.contacts, *const x_last = e.contacts.data() + a.contacts_end;
  const Contact *y = c.contacts.data() + b.contacts, *const y_last = c.contacts.data() + b.contacts_end;
  while (x != x_last) {
    const std::uint32_t slot = x->slot, other = to_c.slot[slot];
    const Contact* const x_begin = x;
    while (x != x_last && x->slot == slot) ++x;
    if (other == kNone) continue;
    while (y != y_last && y->slot < other) ++y;
    const Contact* const y_begin = y;
    while (y != y_last && y->slot == other) ++y;
    if (y != y_begin) f(x_begin, x, y_begin, y);
  }
}

/// The best way to pair the contacts of two items within one slot. `value(x, y)` rates a pair, `use(x, y)` is called for
/// the chosen ones. Exact for up to two contacts on each side, otherwise best pair first.
template <class Value, class Use>
double pair_contacts(const Contact* x, const Contact* x_end, const Contact* y, const Contact* y_end, Value&& value,
                     Use&& use) {
  const auto n = x_end - x, m = y_end - y;
  if (n == 1 || m == 1) {
    double best = value(*x, *y);
    const Contact *best_x = x, *best_y = y;
    for (const Contact* i = x; i != x_end; ++i) {
      for (const Contact* j = i == x ? y + 1 : y; j != y_end; ++j) {
        const double now = value(*i, *j);
        if (now <= best) continue;
        best = now;
        best_x = i;
        best_y = j;
      }
    }
    use(*best_x, *best_y);
    return best;
  }
  if (n == 2 && m == 2) {
    const double straight = value(x[0], y[0]) + value(x[1], y[1]), crossed = value(x[0], y[1]) + value(x[1], y[0]);
    const bool cross = crossed > straight;
    use(x[0], y[cross]);
    use(x[1], y[!cross]);
    return cross ? crossed : straight;
  }
  struct Pair {
    double value;
    const Contact *x, *y;
  };
  std::vector<Pair> pairs;
  for (const Contact* i = x; i != x_end; ++i) {
    for (const Contact* j = y; j != y_end; ++j) pairs.push_back({value(*i, *j), i, j});
  }
  std::stable_sort(pairs.begin(), pairs.end(), [](const Pair& p, const Pair& q) { return p.value > q.value; });
  std::vector<const Contact*> done;
  const auto is_done = [&](const Contact* k) { return std::find(done.begin(), done.end(), k) != done.end(); };
  double sum = 0;
  for (const Pair& p : pairs) {
    if (is_done(p.x) || is_done(p.y)) continue;
    done.push_back(p.x);
    done.push_back(p.y);
    use(*p.x, *p.y);
    sum += p.value;
  }
  return sum;
}

}  // namespace

namespace {

std::vector<std::uint32_t> series_of_items(const View& v) {
  std::vector<std::uint32_t> out(v.items.size(), kNone);
  for (std::uint32_t s = 0; s < v.series.size(); ++s) {
    for (const std::uint32_t item : v.series[s].items) out[item] = s;
  }
  return out;
}

}  // namespace

Aligner::Aligner(const View& example, const View& candidate, const Scale& scale)
    : e_(example),
      c_(candidate),
      to_c_(translate(example, candidate)),
      scale_(scale),
      nets_c_(candidate.net_count()),
      items_c_(candidate.items.size()),
      bound_(std::min(quick_bound(example, candidate, scale), close_bound(example, candidate, scale))),
      series_e_(series_of_items(example)),
      series_c_(series_of_items(candidate)),
      as_drawn_(order()),
      best_order_(as_drawn_) {
  best_.net.assign(e_.net_count(), kNone);
  best_.item.assign(e_.items.size(), kNone);
  value_.assign(e_.net_count() * nets_c_, 0);
  best_value_.assign(e_.net_count(), 0);
  votes_.assign(e_.net_count() * nets_c_, {});
  for (std::size_t p = 0; p < e_.net_count(); ++p) {
    for (std::size_t q = 0; q < nets_c_; ++q) {
      if (e_.role[p] != c_.role[q] && e_.role[p] != Role::signal && c_.role[q] != Role::signal) continue;
      const double pins = std::min(e_.weight_on[p], c_.weight_on[q]);
      const auto value = static_cast<float>(std::max(0.01, connections(e_.role[p], c_.role[q], pins) / pins));
      value_[p * nets_c_ + q] = value;
      best_value_[p] = std::max(best_value_[p], value);
    }
  }
  spread_similarity();
  seed_used_.assign(e_.items.size() * items_c_, 0);
  most_ = bound_per_net(example, candidate, scale);
  for (std::size_t p = 0; p < e_.net_count(); ++p) {
    wiring_.push_back(connections(e_.role[p], e_.role[p], e_.weight_on[p]));
  }
  clear();
}

/// What the pins of a contact of the example count for if they correspond to those of a contact or user of the candidate.
template <class A, class B>
Aligner::Worth Aligner::shared(const A& a, const B& b) const {
  const std::uint32_t pins = std::min(a.count, b.count);
  return {pins * scale_(a.weight, b.weight), pins * a.weight};
}

/// The same for the insides of two stacks.
Aligner::Worth Aligner::inside(const View::Item& a, const View::Item& b) const {
  const std::uint32_t pins = std::min(a.inner, b.inner);
  return {pins * scale_(a.inner_weight, b.inner_weight), pins * a.inner_weight};
}

// -- step 1: similarity -----------------------------------------------------------------------------------------------

double Aligner::similarity(const View::Item& a, const View::Item& b) const {
  double sum = 0;
  const auto net_sim = [&](const Contact& x, const Contact& y) {
    return static_cast<double>(net_sim_[x.net * nets_c_ + y.net]) * std::min(x.count, y.count);
  };
  for_each_slot(e_, c_, to_c_, a, b, [&](const Contact* x, const Contact* x_end, const Contact* y, const Contact* y_end) {
    sum += pair_contacts(x, x_end, y, y_end, net_sim, [](const Contact&, const Contact&) {});
  });
  return sum / std::max(a.pins, b.pins);
}

void Aligner::spread_similarity() {
  constexpr int kRounds = 3;
  const std::size_t slots = e_.slots.size(), nets_e = e_.net_count();
  std::vector<float> base(nets_e * nets_c_, 0), all_pins(nets_e * nets_c_, 1);
  for (std::size_t p = 0; p < nets_e; ++p) {
    for (std::size_t q = 0; q < nets_c_; ++q) {
      const std::size_t at = p * nets_c_ + q;
      if (value_[at] == 0) continue;
      std::uint32_t common = 0;
      for (std::size_t s = 0; s < slots; ++s) {
        if (to_c_.slot[s] == kNone) continue;
        common += std::min(e_.count[p * slots + s], c_.count[q * c_.slots.size() + to_c_.slot[s]]);
      }
      const std::uint32_t all = e_.pins_on[p] + c_.pins_on[q] - common;
      const float role = e_.role[p] == c_.role[q] ? 1.0f : 0.5f, port = e_.port[p] == c_.port[q] ? 1.0f : 0.9f;
      all_pins[at] = static_cast<float>(all);
      base[at] = role * port * static_cast<float>(common) / static_cast<float>(all);
    }
  }
  net_sim_ = base;
  item_sim_.assign(e_.items.size() * items_c_, 0);
  std::vector<float> column_best;
  for (int round = 1;; ++round) {
    for (std::size_t k = 0; k < e_.kinds.size(); ++k) {
      const std::uint32_t other = to_c_.kind[k];
      if (other == kNone) continue;
      for (std::size_t i = e_.kind_first[k]; i < e_.kind_first[k + 1]; ++i) {
        for (std::size_t j = c_.kind_first[other]; j < c_.kind_first[other + 1]; ++j) {
          item_sim_[i * items_c_ + j] = static_cast<float>(similarity(e_.items[i], c_.items[j]));
        }
      }
    }
    if (round == kRounds) return;
    for (std::size_t p = 0; p < nets_e; ++p) {
      if (e_.role[p] != Role::signal) continue;
      for (std::size_t q = 0; q < nets_c_; ++q) {
        const std::size_t at = p * nets_c_ + q;
        if (base[at] == 0 || c_.role[q] != Role::signal) continue;
        float sum = 0;  // how well the users of the two nets fit together
        for (std::size_t s = 0; s < slots; ++s) {
          if (to_c_.slot[s] == kNone) continue;
          const View::User *const i_begin = e_.users_begin(p, s), *const i_end = e_.users_end(p, s);
          const View::User *const j_begin = c_.users_begin(q, to_c_.slot[s]),
                           *const j_end = c_.users_end(q, to_c_.slot[s]);
          if (i_begin == i_end || j_begin == j_end) continue;
          float rows = 0;
          column_best.assign(static_cast<std::size_t>(j_end - j_begin), 0);
          for (const View::User* i = i_begin; i != i_end; ++i) {
            const float* const sim = item_sim_.data() + i->item * items_c_;
            float row = 0;
            for (const View::User* j = j_begin; j != j_end; ++j) {
              const float x = sim[j->item] * static_cast<float>(std::min(i->count, j->count));
              row = std::max(row, x);
              float& column = column_best[static_cast<std::size_t>(j - j_begin)];
              column = std::max(column, x);
            }
            rows += row;
          }
          sum += std::min(rows, std::accumulate(column_best.begin(), column_best.end(), 0.0f));
        }
        net_sim_[at] = base[at] * (0.3f + 0.7f * sum / all_pins[at]);
      }
    }
  }
}

// -- step 2: growing --------------------------------------------------------------------------------------------------

/// What the pair of nets adds now: a pin that fits, one that may still fit, or one that is known not to fit.
double Aligner::pin_value(std::uint32_t p, std::uint32_t q) const {
  const std::size_t at = p * nets_c_ + q;
  if (net_[p] == q) return value_[at];
  if (net_[p] == kNone && net_back_[q] == kNone) return 0.4 * static_cast<double>(value_[at] * net_sim_[at]);
  return -0.6;
}

/// How good it looks to pair item i with item j, and which nets that would tie together.
double Aligner::promise(std::uint32_t i, std::uint32_t j, std::vector<Tie>* ties) {
  const View::Item &a = e_.items[i], &b = c_.items[j];
  double sum = 0.3 * static_cast<double>(item_sim_[i * items_c_ + j]) + inside(a, b).all;
  if (ties != nullptr) ties->clear();
  for_each_slot(e_, c_, to_c_, a, b, [&](const Contact* x, const Contact* x_end, const Contact* y, const Contact* y_end) {
    sum += pair_contacts(
        x, x_end, y, y_end,
        [&](const Contact& s, const Contact& t) { return pin_value(s.net, t.net) * shared(s, t).all; },
        [&](const Contact& s, const Contact& t) {
          if (ties != nullptr) ties->push_back({s.net, t.net});
        });
  });
  return sum;
}

void Aligner::offer_neighbours(std::uint32_t p, std::uint32_t q, std::vector<Offer>& heap) {
  if (e_.role[p] != Role::signal || c_.role[q] != Role::signal) return;
  for (std::size_t s = 0; s < e_.slots.size(); ++s) {
    if (to_c_.slot[s] == kNone) continue;
    for (const View::User* i = e_.users_begin(p, s); i != e_.users_end(p, s); ++i) {
      if (item_[i->item] != kNone) continue;
      for (const View::User* j = c_.users_begin(q, to_c_.slot[s]); j != c_.users_end(q, to_c_.slot[s]); ++j) {
        if (item_back_[j->item] != kNone) continue;
        const double value = promise(i->item, j->item, nullptr);
        if (value <= 0) continue;
        heap.push_back({value, i->item, j->item});
        std::push_heap(heap.begin(), heap.end());
      }
    }
  }
}

/// Extends the current maps, best offer first. `heap` holds the first offers. With `jump`, it goes on elsewhere when there
/// is nothing left next to what is paired.
void Aligner::grow(std::vector<Offer>& heap, bool jump) {
  std::vector<Offer> far;  // offers that are not next to anything paired so far
  bool looked_far = false;
  for (;;) {
    std::vector<Offer>* source = &heap;
    if (heap.empty()) {
      if (jump && !looked_far) {
        looked_far = true;
        for (std::uint32_t i = 0; i < e_.items.size(); ++i) {
          const std::uint32_t kind = to_c_.kind[e_.items[i].kind];
          if (item_[i] != kNone || kind == kNone) continue;
          for (std::uint32_t j = c_.kind_first[kind]; j < c_.kind_first[kind + 1]; ++j) {
            if (item_back_[j] != kNone) continue;
            const double value = promise(i, j, nullptr);
            if (value > 0) far.push_back({value, i, j});
          }
        }
        std::make_heap(far.begin(), far.end());
      }
      if (far.empty()) return;
      source = &far;
    }
    std::pop_heap(source->begin(), source->end());
    const Offer offer = source->back();
    source->pop_back();
    if (item_[offer.i] != kNone || item_back_[offer.j] != kNone) continue;
    const double value = promise(offer.i, offer.j, &ties_);
    if (value < offer.value - 1e-9) {  // it got worse since it was made
      if (value > 0) {
        source->push_back({value, offer.i, offer.j});
        std::push_heap(source->begin(), source->end());
      }
      continue;
    }
    item_[offer.i] = offer.j;
    item_back_[offer.j] = offer.i;
    fresh_.clear();
    for (const Tie& t : ties_) {
      if (net_[t.p] != kNone || net_back_[t.q] != kNone || value_[t.p * nets_c_ + t.q] == 0) continue;
      net_[t.p] = t.q;
      net_back_[t.q] = t.p;
      fresh_.push_back(t);
    }
    for (const Tie& t : fresh_) offer_neighbours(t.p, t.q, heap);
  }
}

// -- step 3: polishing ------------------------------------------------------------------------------------------------

/// Value of the pins that would sit on the right nets if item i was paired with item j. The ends are source and drain.
double Aligner::gain(std::uint32_t i, std::uint32_t j, Pins pins) const {
  const View::Item &a = e_.items[i], &b = c_.items[j];
  double sum = inside(a, b).all;
  for_each_slot(e_, c_, to_c_, a, b, [&](const Contact* x, const Contact* x_end, const Contact* y, const Contact* y_end) {
    if (pins != Pins::all && (pins == Pins::ends) != (e_.slots[x->slot].label == kEnd)) return;
    for (; x != x_end; ++x) {
      const std::uint32_t q = net_[x->net];
      const Contact* const same = std::find_if(y, y_end, [&](const Contact& t) { return t.net == q; });
      if (same != y_end) sum += static_cast<double>(value_[x->net * nets_c_ + q]) * shared(*x, *same).all;
    }
  });
  return sum;
}

/// What two items have in common without sharing a signal net: supplies, and the inside of a stack.
double Aligner::background(const View::Item& a, const View::Item& b) const {
  double sum = inside(a, b).all;
  for (std::uint32_t x = a.contacts; x < a.contacts_end; ++x) {
    const Contact& contact = e_.contacts[x];
    const std::uint32_t q = net_[contact.net], slot = to_c_.slot[contact.slot];
    if (e_.role[contact.net] == Role::signal || q == kNone || slot == kNone) continue;
    for (std::uint32_t y = b.contacts; y < b.contacts_end; ++y) {
      const Contact& other = c_.contacts[y];
      if (other.slot != slot || other.net != q) continue;
      sum += static_cast<double>(value_[contact.net * nets_c_ + q]) * shared(contact, other).all;
    }
  }
  return sum;
}

/// The best pairs of items for the current net map.
void Aligner::pair_items() {
  std::fill(item_.begin(), item_.end(), kNone);
  std::fill(item_back_.begin(), item_back_.end(), kNone);
  for (std::size_t k = 0; k < e_.kinds.size(); ++k) {
    if (to_c_.kind[k] == kNone) continue;
    const std::uint32_t first_e = e_.kind_first[k], last_e = e_.kind_first[k + 1];
    const std::uint32_t first_c = c_.kind_first[to_c_.kind[k]], last_c = c_.kind_first[to_c_.kind[k] + 1];
    // In large circuits, only items that share a signal net are looked at here. Every item has a supply pin in common
    // with half of the others, so the rest can take what is left.
    const bool small = std::size_t{last_e - first_e} * (last_c - first_c) <= kSmallTable;
    assignment_.clear(last_c - first_c);
    row_.assign(last_c - first_c, 0);
    for (std::uint32_t i = first_e; i < last_e; ++i) {
      const View::Item& a = e_.items[i];
      columns_.clear();
      const auto add = [&](std::uint32_t j, double value) {
        double& entry = row_[j - first_c];
        if (entry == 0) columns_.push_back(j - first_c);
        entry += value;
      };
      for (std::uint32_t x = a.contacts; x < a.contacts_end; ++x) {
        const Contact& contact = e_.contacts[x];
        const std::uint32_t q = net_[contact.net], slot = to_c_.slot[contact.slot];
        if (q == kNone || slot == kNone || (!small && e_.role[contact.net] != Role::signal)) continue;
        const double value = static_cast<double>(value_[contact.net * nets_c_ + q]);
        if (value == 0) continue;
        for (const View::User* u = c_.users_begin(q, slot); u != c_.users_end(q, slot); ++u) {
          add(u->item, value * shared(contact, *u).all);
        }
      }
      if (!small) {
        for (const std::uint32_t j : columns_) row_[j] += background(a, c_.items[first_c + j]);
      } else if (a.inner > 0) {
        for (std::uint32_t j = first_c; j < last_c; ++j) {
          if (c_.items[j].inner > 0) add(j, inside(a, c_.items[j]).all);
        }
      }
      for (const std::uint32_t j : columns_) {  // similarity breaks ties
        assignment_.entry(j, row_[j] + 1e-3 * static_cast<double>(item_sim_[i * items_c_ + first_c + j]));
        row_[j] = 0;
      }
      assignment_.end_row();
    }
    assignment_.solve();
    for (std::uint32_t i = first_e; i < last_e; ++i) {
      const std::uint32_t j = assignment_.partner()[i - first_e];
      if (j == kNone) continue;
      item_[i] = first_c + j;
      item_back_[first_c + j] = i;
    }
    if (small) continue;
    columns_.clear();
    for (std::uint32_t j = first_c; j < last_c; ++j) {
      if (item_back_[j] == kNone) columns_.push_back(j);
    }
    for (std::uint32_t i = first_e; i < last_e && !columns_.empty(); ++i) {
      if (item_[i] != kNone) continue;
      double most = 0;
      std::size_t best = 0;
      for (std::size_t n = 0; n < std::min<std::size_t>(columns_.size(), 100); ++n) {
        const double value = background(e_.items[i], c_.items[columns_[n]]);
        if (value <= most) continue;
        most = value;
        best = n;
      }
      if (most == 0) continue;
      item_[i] = columns_[best];
      item_back_[columns_[best]] = i;
      columns_[best] = columns_.back();
      columns_.pop_back();
    }
  }
}

Aligner::Order Aligner::order() const {
  Order out;
  for (const View* v : {&e_, &c_}) {
    for (const View::Series& s : v->series) out.push_back(s.items);
  }
  return out;
}

void Aligner::put_in_order(const Order& order) {
  for (std::size_t k = 0; k < order.size(); ++k) {
    View& v = k < e_.series.size() ? e_ : c_;
    const std::size_t s = k < e_.series.size() ? k : k - e_.series.size();
    if (v.series[s].items != order[k]) put_in_series(v, s, order[k]);
  }
}

void Aligner::shuffle(View& v, std::size_t series) {
  std::vector<std::uint32_t> items = v.series[series].items;
  for (std::size_t k = items.size(); k > 1; --k) std::swap(items[k - 1], items[random() % k]);
  put_in_series(v, series, items);
}

/// The best order of each series for the current net map, together with the best way to exchange the partners of its
/// transistors with each other. Whose gate and whose place in the series a partner gets can be decided independently, and
/// each of the two is an assignment problem.
void Aligner::pair_series() {
  constexpr double kRound = 1e-9;
  for (const bool ours : {true, false}) {
    View& v = ours ? e_ : c_;
    std::vector<std::uint32_t>&partner_of = ours ? item_ : item_back_, &back = ours ? item_back_ : item_;
    const auto value = [&](std::uint32_t item, std::uint32_t partner, Pins pins) {
      return ours ? gain(item, partner, pins) : gain(partner, item, pins);
    };
    for (std::size_t s = 0; s < v.series.size(); ++s) {
      const std::vector<std::uint32_t> items = v.series[s].items;
      std::vector<std::uint32_t> partners;
      double better = -kRound;  // than it is now
      for (const std::uint32_t item : items) {
        if (partner_of[item] == kNone) continue;
        partners.push_back(partner_of[item]);
        better -= value(item, partner_of[item], Pins::all);
      }
      if (partners.empty()) continue;

      std::vector<std::uint32_t> chosen[2];  // by partner: whose gate, whose place
      for (const bool place : {false, true}) {
        const Pins pins = place ? Pins::ends : Pins::others;
        assignment_.clear(items.size());
        for (const std::uint32_t partner : partners) {
          for (std::uint32_t k = 0; k < items.size(); ++k) {
            if (const double sum = value(items[k], partner, pins); sum > 0) assignment_.entry(k, sum);
          }
          assignment_.end_row();
        }
        assignment_.solve();
        chosen[place] = assignment_.partner();
        for (std::size_t n = 0; n < partners.size(); ++n) {
          if (chosen[place][n] != kNone) better += value(items[chosen[place][n]], partners[n], pins);
        }
      }
      if (better <= 0) continue;

      for (std::vector<std::uint32_t>& list : chosen) {  // who got nothing takes what is left
        list.resize(items.size(), kNone);
        std::uint32_t next = 0;
        for (std::uint32_t& k : list) {
          if (k != kNone) continue;
          while (std::find(list.begin(), list.end(), next) != list.end()) ++next;
          k = next;
        }
      }
      std::vector<std::uint32_t> order(items.size());
      for (std::size_t n = 0; n < items.size(); ++n) {
        const std::uint32_t item = items[chosen[0][n]];
        order[chosen[1][n]] = item;
        partner_of[item] = n < partners.size() ? partners[n] : kNone;
        if (n < partners.size()) back[partners[n]] = item;
      }
      put_in_series(v, s, order);
    }
  }
}

/// For each pair of nets: how many pins of the current item pairs would sit on it.
void Aligner::count_votes() {
  for (const std::size_t at : voted_) votes_[at] = {};
  voted_.clear();
  for (std::uint32_t i = 0; i < item_.size(); ++i) {
    if (item_[i] == kNone) continue;
    for_each_slot(e_, c_, to_c_, e_.items[i], c_.items[item_[i]],
                  [&](const Contact* x, const Contact* x_end, const Contact* y, const Contact* y_end) {
                    for (; x != x_end; ++x) {
                      for (const Contact* t = y; t != y_end; ++t) {
                        const std::size_t at = x->net * nets_c_ + t->net;
                        if (votes_[at].all == 0) voted_.push_back(at);
                        const Worth worth = shared(*x, *t);
                        votes_[at].all += worth.all;
                        votes_[at].in_e += worth.in_e;
                      }
                    }
                  });
  }
}

/// The best pairs of nets for the votes that were counted.
void Aligner::pair_nets() {
  std::sort(voted_.begin(), voted_.end());
  assignment_.clear(nets_c_);
  rows_.clear();
  for (std::size_t k = 0; k < voted_.size();) {
    const std::size_t p = voted_[k] / nets_c_;
    rows_.push_back(static_cast<std::uint32_t>(p));
    for (; k < voted_.size() && voted_[k] / nets_c_ == p; ++k) {
      const std::size_t at = voted_[k], q = at % nets_c_;
      if (value_[at] == 0) continue;
      const double pins = votes_[at].all;
      assignment_.entry(static_cast<std::uint32_t>(q), connections(e_.role[p], c_.role[q], pins) + 0.01 * pins +
                                                           1e-3 * static_cast<double>(net_sim_[at]));
    }
    assignment_.end_row();
  }
  assignment_.solve();
  std::fill(net_.begin(), net_.end(), kNone);
  for (std::size_t r = 0; r < rows_.size(); ++r) net_[rows_[r]] = assignment_.partner()[r];
}

/// Connections that the current maps keep. The votes have to belong to the current item map.
Aligner::Worth Aligner::kept() const {
  Worth sum;
  for (std::size_t p = 0; p < net_.size(); ++p) {
    if (net_[p] == kNone) continue;
    const Worth& pins = votes_[p * nets_c_ + net_[p]];
    sum.all += connections(e_.role[p], c_.role[net_[p]], pins.all);
    sum.in_e += connections(e_.role[p], c_.role[net_[p]], pins.in_e);
  }
  for (std::size_t i = 0; i < item_.size(); ++i) {
    if (item_[i] == kNone) continue;
    const Worth inner = inside(e_.items[i], c_.items[item_[i]]);
    sum.all += inner.all;
    sum.in_e += inner.in_e;
  }
  return sum;
}

/// Returns the connections that are kept in the end.
Aligner::Worth Aligner::polish() {
  if (best_.kept > 0 && net_ == best_.net) return {best_.kept, best_.kept_e};  // back to where the last polishing ended
  count_votes();
  Worth sum = kept();
  Alignment now{sum.all, sum.in_e, net_, item_};
  Order now_order = order();
  for (bool changed = true; changed;) {
    pair_items();
    pair_series();
    count_votes();
    pair_nets();
    sum = kept();
    if (sum.all <= now.kept + 1e-9) break;
    changed = net_ != now.net;
    now = {sum.all, sum.in_e, net_, item_};
    now_order = order();
  }
  const Worth end{now.kept, now.kept_e};
  if (end.all > best_.kept + 1e-9) {
    best_ = std::move(now);
    best_order_ = std::move(now_order);
  }
  return end;
}

// -- step 4: restarts -------------------------------------------------------------------------------------------------

std::uint64_t Aligner::random() { return mix(random_state_++); }

/// One more start, from the most similar pair of items that no start has used so far. False if there is none.
bool Aligner::start() {
  Offer seed{0, kNone, kNone};
  for (std::uint32_t i = 0; i < e_.items.size(); ++i) {
    const std::uint32_t kind = to_c_.kind[e_.items[i].kind];
    if (kind == kNone) continue;
    for (std::uint32_t j = c_.kind_first[kind]; j < c_.kind_first[kind + 1]; ++j) {
      const double sim = static_cast<double>(item_sim_[i * items_c_ + j]);
      if (sim > seed.value && !seed_used_[i * items_c_ + j]) seed = {sim, i, j};
    }
  }
  if (seed.i == kNone) return false;
  clear();
  if (best_.kept > 0) {  // the first start takes the series as they are drawn, the others try something else
    for (View* v : {&e_, &c_}) {
      for (std::size_t s = 0; s < v->series.size(); ++s) {
        if (chance(0.5)) shuffle(*v, s);
      }
    }
  }
  std::vector<Offer> heap{{promise(seed.i, seed.j, nullptr), seed.i, seed.j}};
  grow(heap, true);
  polish();
  seed_used_[seed.i * items_c_ + seed.j] = 1;
  use_up();
  return true;
}

/// The pairs of the current map are no starts any more, because they would lead to the same place.
void Aligner::use_up() {
  for (std::size_t i = 0; i < item_.size(); ++i) {
    if (item_[i] != kNone) seed_used_[i * items_c_ + item_[i]] = 1;
  }
}

void Aligner::clear() {
  put_in_order(as_drawn_);
  net_.assign(e_.net_count(), kNone);
  net_back_.assign(nets_c_, kNone);
  item_.assign(e_.items.size(), kNone);
  item_back_.assign(items_c_, kNone);
  for (const Role role : {Role::power, Role::ground}) {  // with one supply on each side there is no choice
    if (std::count(e_.role.begin(), e_.role.end(), role) != 1) continue;
    if (std::count(c_.role.begin(), c_.role.end(), role) != 1) continue;
    const auto p = static_cast<std::uint32_t>(std::find(e_.role.begin(), e_.role.end(), role) - e_.role.begin());
    const auto q = static_cast<std::uint32_t>(std::find(c_.role.begin(), c_.role.end(), role) - c_.role.begin());
    net_[p] = q;
    net_back_[q] = p;
  }
}

/// Lets a net of the example take the partner of another one and gives that one its own in return, wherever the two might
/// keep more connections then. Most promising first, until nothing improves.
void Aligner::exchange(int tries) {
  constexpr double kRound = 1e-9;
  struct Swap {
    double hope;
    std::uint32_t p, q;
  };
  const auto most = [&](std::uint32_t p, std::uint32_t q) {
    return p == kNone || q == kNone ? 0 : most_[p * nets_c_ + q];
  };
  for (double before = -1; best_.kept > before + kRound;) {
    before = best_.kept;
    const Alignment from = best_;
    const Order order = best_order_;
    put_in_order(order);
    item_ = from.item;
    count_votes();
    std::vector<std::uint32_t> owner(nets_c_, kNone);
    std::vector<double> now(from.net.size(), 0);  // connections that are kept on each net
    for (std::uint32_t p = 0; p < now.size(); ++p) {
      const std::uint32_t q = from.net[p];
      if (q == kNone) continue;
      owner[q] = p;
      now[p] = connections(e_.role[p], c_.role[q], votes_[p * nets_c_ + q].all);
    }
    std::vector<Swap> swaps;
    for (std::uint32_t p = 0; p < now.size(); ++p) {
      for (std::uint32_t q = 0; q < nets_c_; ++q) {
        const std::uint32_t other = owner[q];
        if (most(p, q) <= now[p] + kRound) continue;
        const double hope = most(p, q) - now[p] + most(other, from.net[p]) - (other == kNone ? 0 : now[other]);
        if (hope > kRound) swaps.push_back({hope, p, q});
      }
    }
    std::stable_sort(swaps.begin(), swaps.end(), [](const Swap& x, const Swap& y) { return x.hope > y.hope; });
    for (const Swap& s : swaps) {
      if (tries-- <= 0 || is_best_possible()) return;
      put_in_order(order);
      net_ = from.net;
      item_ = from.item;
      const std::uint32_t other = owner[s.q], old = net_[s.p];
      if (other != kNone) net_[other] = old != kNone && value_[other * nets_c_ + old] > 0 ? old : kNone;
      net_[s.p] = s.q;
      polish();
      if (best_.kept > before + kRound) break;
    }
  }
}

/// Forgets a part of the best maps, everything around one item, preferably where pins do not line up, and grows it again.
void Aligner::kick() {
  put_in_order(best_order_);
  net_ = best_.net;
  item_ = best_.item;
  rows_.clear();
  for (std::uint32_t i = 0; i < item_.size(); ++i) {
    double most = 0;
    for (std::uint32_t x = e_.items[i].contacts; x < e_.items[i].contacts_end; ++x) {
      most += static_cast<double>(best_value_[e_.contacts[x].net]) * e_.contacts[x].count;
    }
    if (item_[i] == kNone || gain(i, item_[i]) < most - 1e-9) rows_.push_back(i);
  }
  const std::uint32_t centre = !rows_.empty() && chance(0.8)
                                   ? rows_[random() % rows_.size()]
                                   : static_cast<std::uint32_t>(random() % item_.size());
  const auto forget = [&](std::uint32_t i) {
    if (series_e_[i] != kNone && chance(0.5)) shuffle(e_, series_e_[i]);
    if (item_[i] != kNone && series_c_[item_[i]] != kNone && chance(0.5)) shuffle(c_, series_c_[item_[i]]);
    item_[i] = kNone;
    for (std::uint32_t x = e_.items[i].contacts; x < e_.items[i].contacts_end; ++x) {
      const std::uint32_t p = e_.contacts[x].net;
      if (e_.role[p] == Role::signal || chance(0.2)) net_[p] = kNone;
    }
  };
  rows_.clear();
  for (std::uint32_t x = e_.items[centre].contacts; x < e_.items[centre].contacts_end; ++x) {
    const std::uint32_t p = e_.contacts[x].net;
    if (e_.role[p] != Role::signal) continue;
    for (const View::User* u = e_.users_begin(p, 0); u != e_.users_begin(p + 1, 0); ++u) rows_.push_back(u->item);
  }
  std::sort(rows_.begin(), rows_.end());
  rows_.erase(std::unique(rows_.begin(), rows_.end()), rows_.end());
  for (const std::uint32_t i : rows_) {
    if (i != centre && chance(0.7)) forget(i);
  }
  forget(centre);
  net_back_.assign(nets_c_, kNone);
  item_back_.assign(items_c_, kNone);
  for (std::uint32_t p = 0; p < net_.size(); ++p) {
    if (net_[p] != kNone) net_back_[net_[p]] = p;
  }
  for (std::uint32_t i = 0; i < item_.size(); ++i) {
    if (item_[i] != kNone) item_back_[item_[i]] = i;
  }
  std::vector<Offer> heap;
  for (std::uint32_t p = 0; p < net_.size(); ++p) {
    if (net_[p] != kNone) offer_neighbours(p, net_[p], heap);
  }
  grow(heap, true);
  polish();
}

/// If item i is paired with item j, at least this many connections of the example are lost, however the transistors in
/// series are ordered. Each net of item i either lands on a net of item j, and then it keeps no more than these two nets
/// can have in common, or the pin is lost.
double Aligner::certain_loss(std::uint32_t i, std::uint32_t j) {
  const View::Item &a = e_.items[i], &b = c_.items[j];
  const auto is_end = [&](const Contact& x) { return e_.slots[x.slot].label == kEnd; };
  /// Net p can keep so much if this contact lands on a net of item j.
  const auto most_at = [&](const Contact& x) {
    double most = 0;
    if (is_end(x) && series_c_[j] != kNone) {
      for (const std::uint32_t q : c_.series[series_c_[j]].nets) most = std::max(most, most_in_e_[x.net * nets_c_ + q]);
      return most;
    }
    for (std::uint32_t y = b.contacts; y < b.contacts_end; ++y) {
      const Contact& other = c_.contacts[y];
      if (other.slot == to_c_.slot[x.slot]) most = std::max(most, most_in_e_[x.net * nets_c_ + other.net]);
    }
    return most;
  };
  const auto loss = [&] {  // with these pins
    double sum = (a.inner - std::min(a.inner, b.inner)) * a.inner_weight;
    for (std::size_t k = 0; k < pins_.size(); ++k) {
      const std::uint32_t p = pins_[k].net;
      bool seen = false;  // the same net can be at several pins
      double pins = 0, most = 0;
      for (std::size_t n = 0; n < pins_.size(); ++n) {
        if (pins_[n].net != p) continue;
        seen = seen || n < k;
        pins += pins_[n].count * pins_[n].weight;
        most = std::max(most, most_at(pins_[n]));
      }
      if (!seen) sum += wiring_[p] - std::max(most, connections(e_.role[p], e_.role[p], e_.weight_on[p] - pins));
    }
    return sum;
  };
  pins_.assign(e_.contacts.begin() + a.contacts, e_.contacts.begin() + a.contacts_end);
  if (series_e_[i] == kNone) return loss();
  double least = e_.total;
  pins_.erase(std::remove_if(pins_.begin(), pins_.end(), is_end), pins_.end());
  const std::size_t others = pins_.size();
  for (const std::uint32_t item : e_.series[series_e_[i]].items) {  // it can be in the place of each of them
    pins_.resize(others);
    std::copy_if(e_.contacts.begin() + e_.items[item].contacts, e_.contacts.begin() + e_.items[item].contacts_end,
                 std::back_inserter(pins_), is_end);
    least = std::min(least, loss());
  }
  return least;
}

bool Aligner::search_places(double least, std::size_t max_starts) {
  constexpr double kRound = 1e-6;
  constexpr double kReach = 0.3;  // polishing adds more than this share only if it moves to another place
  constexpr std::size_t kBest = 10;
  const double spare = e_.total - least + kRound;
  if (std::min(quick_bound(e_, c_, kAsInE), close_bound(e_, c_, kAsInE)) < least - kRound) return false;
  if (most_in_e_.empty()) most_in_e_ = bound_per_net(e_, c_, kAsInE);
  struct Place {
    double loss;
    std::uint32_t i, j;
  };
  std::vector<std::vector<Place>> places(e_.items.size());  // of each item, most similar surroundings first
  for (std::uint32_t i = 0; i < e_.items.size(); ++i) {
    const std::uint32_t kind = to_c_.kind[e_.items[i].kind];
    if (kind == kNone) continue;
    for (std::uint32_t j = c_.kind_first[kind]; j < c_.kind_first[kind + 1]; ++j) {
      const double loss = certain_loss(i, j);
      if (loss <= spare) places[i].push_back({loss, i, j});
    }
    std::stable_sort(places[i].begin(), places[i].end(), [&](const Place& x, const Place& y) {
      return item_sim_[i * items_c_ + x.j] > item_sim_[i * items_c_ + y.j];
    });
  }

  // Anchors are the items with the fewest places, as many as cannot be missing all at once. A part of a series has its
  // gate on a certain net, but which others it leaves alone depends on the order.
  std::vector<std::uint32_t> order(e_.items.size());
  std::iota(order.begin(), order.end(), 0u);
  std::stable_sort(order.begin(), order.end(),
                   [&](std::uint32_t x, std::uint32_t y) { return places[x].size() < places[y].size(); });
  std::vector<double> left = e_.weight_on;  // on each net, without the pins of the anchors
  std::vector<std::size_t> present;         // items of each series that are not among them
  for (const View::Series& s : e_.series) present.push_back(s.items.size());
  double lost = 0;
  const auto lose = [&](std::uint32_t i, Pins pins) {
    for (std::uint32_t x = e_.items[i].contacts; x < e_.items[i].contacts_end; ++x) {
      const Contact& contact = e_.contacts[x];
      if (pins != Pins::all && (pins == Pins::ends) != (e_.slots[contact.slot].label == kEnd)) continue;
      const Role role = e_.role[contact.net];
      const double before = connections(role, role, left[contact.net]);
      left[contact.net] -= contact.count * contact.weight;
      lost += before - connections(role, role, left[contact.net]);
    }
  };
  std::size_t anchors = 0;
  bool possible = false;
  while (anchors < order.size() && lost <= spare) {
    const std::uint32_t i = order[anchors++], s = series_e_[i];
    possible = possible || !places[i].empty();
    lost += e_.items[i].inner * e_.items[i].inner_weight;
    lose(i, s == kNone ? Pins::all : Pins::others);
    if (s == kNone || --present[s] > 0) continue;
    for (const std::uint32_t item : e_.series[s].items) lose(item, Pins::ends);
  }
  if (!possible) return false;

  // The best places of every item come first, because from some items the way to the rest is easier than from others.
  // After them come all other places of the anchors.
  std::vector<Place> starts;
  for (std::size_t rank = 0, added = 1; added > 0; ++rank) {
    added = 0;
    for (std::size_t k = 0; k < (rank < kBest ? order.size() : anchors); ++k) {
      if (rank >= places[order[k]].size()) continue;
      starts.push_back(places[order[k]][rank]);
      ++added;
    }
  }
  std::vector<Offer> heap, found;
  for (const Place& place : starts) {
    if (max_starts == 0 || is_best_possible()) break;
    if (seed_used_[place.i * items_c_ + place.j]) continue;
    --max_starts;
    seed_used_[place.i * items_c_ + place.j] = 1;
    clear();
    heap.assign(1, {promise(place.i, place.j, nullptr), place.i, place.j});
    grow(heap, false);
    pair_series();
    count_votes();
    found.push_back({kept().in_e, place.i, place.j});
    if (found.back().value >= least - kReach * e_.total && polish().in_e >= least - kRound) use_up();
  }

  // What hangs together only by supplies, or by a net that is cut in the copy, is not reached along the wiring. So grow
  // again from the best places, and then go on elsewhere.
  if (best_.kept_e < least - kRound) {
    std::sort(found.begin(), found.end(), [](const Offer& x, const Offer& y) { return y < x; });
    if (found.size() > kBest) found.erase(found.begin() + kBest, found.end());
    for (const Offer& place : found) {
      clear();
      heap.assign(1, {promise(place.i, place.j, nullptr), place.i, place.j});
      grow(heap, true);
      polish();
    }
  }
  put_in_order(best_order_);
  return true;
}

bool Aligner::has_other_order() {
  clear();
  item_ = best_.item;
  count_votes();
  pair_nets();  // the nets inside a series may have other partners then
  const bool as_good = kept().all > best_.kept - 1e-9;
  put_in_order(best_order_);
  if (as_good) return false;

  // Transistors without a partner can be anywhere in the series. The order of the others is what counts.
  const auto places = [&](const Order& order, bool ours) {
    std::vector<std::size_t> out(ours ? e_.items.size() : items_c_, 0);
    for (std::size_t s = ours ? 0 : e_.series.size(); s < (ours ? e_.series.size() : order.size()); ++s) {
      for (std::size_t k = 0; k < order[s].size(); ++k) out[order[s][k]] = k;
    }
    return out;
  };
  const std::vector<std::size_t> drawn_e = places(as_drawn_, true), best_e = places(best_order_, true),
                                 drawn_c = places(as_drawn_, false), best_c = places(best_order_, false);
  const auto turned = [](const std::vector<std::size_t>& drawn, const std::vector<std::size_t>& best, std::uint32_t x,
                         std::uint32_t y) { return (drawn[x] < drawn[y]) != (best[x] < best[y]); };
  const auto together = [](const std::vector<std::uint32_t>& series, std::uint32_t x, std::uint32_t y) {
    return series[x] != kNone && series[x] == series[y];
  };
  for (std::uint32_t i = 0; i < best_.item.size(); ++i) {
    for (std::uint32_t k = 0; k < i; ++k) {
      const std::uint32_t j = best_.item[i], l = best_.item[k];
      if (j == kNone || l == kNone) continue;
      const bool in_e = together(series_e_, i, k) && turned(drawn_e, best_e, i, k);
      const bool in_c = together(series_c_, j, l) && turned(drawn_c, best_c, j, l);
      if (in_e != in_c) return true;
    }
  }
  return false;
}

void Aligner::search(int starts, int kicks) {
  while (starts-- > 0 && !is_best_possible() && start()) {
  }
  if (kicks > 0) exchange(kicks);
  while (kicks-- > 0 && !is_best_possible()) kick();
  put_in_order(best_order_);
}

}  // namespace sgm
