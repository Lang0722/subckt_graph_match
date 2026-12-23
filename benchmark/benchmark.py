#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
benchmark.py - measures how often the matcher is right when the answer is known.

    python3 benchmark.py              about 3 minutes on 2 cores
    python3 benchmark.py --rounds 1   quick run

Each circuit is disguised first (new names, fingers, stack order, dummies, hierarchy, macros ...), then the
matcher has to say which example it is. Two simpler methods get the same cleaned-up circuits to compare with:
  device counts   how similar the numbers of NMOS, PMOS, R, C ... are
  graph kernel    Weisfeiler-Lehman: how many local neighbourhoods the two graphs have in common
"""
import argparse
import os
import random
import sys
import time
from collections import Counter, OrderedDict

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import disguise as dz
import subckt_match as sm


# circuits first written as "unrelated" that turned out to be variants of an example added later
ALSO = {'other__cml_latch': 'cml_dlatch', 'other__charge_pump_pll': 'pll_cp'}


def plain_text(c):
    """The undisguised circuit as HSPICE text."""
    lines = ['.subckt %s %s' % (c.name, ' '.join(c.ports))]
    for kind, name, pins, flavour, value in c.devs:
        if kind in 'np':
            lines.append('%s %s %sch%s' % (name, ' '.join(pins), kind, '' if flavour == 'core' else '_25'))
        elif kind == 'q':
            lines.append('%s %s %s' % (name, ' '.join(pins), flavour))
        else:
            lines.append('%s %s %s %s' % (name, ' '.join(pins), flavour, value))
    return '\n'.join(lines + ['.ends', ''])


def build(texts, cfg):
    """One Circuit per text: the last subckt in it; earlier ones are its sub-blocks."""
    out = []
    for i, text in enumerate(texts):
        lib = sm.Netlist(cfg)
        lib.read_text(text, 'c%d.sp' % i)
        out.append(sm.build_circuit(lib.subckts[-1], lib))
    return out


# ------------------------------------------------------------------ the two simpler methods

def overlap(a, b):
    total = sum(a.values()) + sum(b.values())
    return 2.0 * sum(min(n, b[k]) for k, n in a.items()) / total if total else 0.0


def device_counts(c):
    return Counter(d.kind for e in c.reduced(1)[0] for d in [e] for _ in getattr(e.body, 'leaves', [0])) + \
        Counter(k for k, _, _ in c.reduced(1)[1])


def neighbourhoods(c, rounds=3, table={}):
    g = c.graph(2)
    color = [table.setdefault(x, len(table)) for x in g.lab]
    bag = Counter(color)
    for _ in range(rounds):
        color = [table.setdefault((color[v], tuple(sorted((l, color[u]) for u, l in g.adj[v].items()))), len(table))
                 for v in range(len(color))]
        bag.update(color)
    return bag


def simple_ranking(feature, examples, c):
    f = feature(c)
    score = [max(overlap(feature(x), f), 0.9 * overlap(feature(x.flipped()), f)) for x in examples]
    top = max(score)
    return [x.name for x, s in zip(examples, score) if s >= top - 1e-12]


# ------------------------------------------------------------------ the test itself

def main():
    a = argparse.ArgumentParser()
    a.add_argument('--rounds', type=int, default=3)
    a.add_argument('--seed', type=int, default=2026)
    a.add_argument('--jobs', type=int, default=min(8, os.cpu_count() or 1))
    o = a.parse_args()
    files = [dz.read_library(os.path.join(HERE, 'circuits_%s.sp' % n))
             for n in ('examples', 'variants', 'others', 'heldout')]
    every = OrderedDict((k, v) for f in files for k, v in f.items())
    base = OrderedDict((k, v) for k, v in every.items() if '__' not in k)
    variants = [k for k in every if k.split('__')[0] in base and '__' in k]
    unrelated = [k for k in every if k.split('__')[0] in ('other', 'none') and k not in ALSO]
    same_job = [k for k in every if k.startswith('samefunc__') and not k.endswith('telescopic')]
    new = set(files[3])

    rng, tests = random.Random(o.seed), []
    for r in range(o.rounds):
        tests += [('exact copy', k, k, every[k]) for k in base for _ in range(2)]
        tests += [('hand-made variant', k, k.split('__')[0], every[k]) for k in variants]
        tests += [('hand-made variant', k, v, every[k]) for k, v in ALSO.items()]
        tests += [('unrelated circuit', k, None, every[k]) for k in unrelated]
        tests += [('same job, new design', k, k.split('__')[1], every[k]) for k in same_job]
        for steps in (1, 2, 3, 4):
            for k in base:
                changed, log = dz.edit(every[k], rng, steps)
                tests.append(('%d random change%s' % (steps, 's' if steps > 1 else ''), k, k, changed))

    cfg = sm.Config()
    examples = build([plain_text(c) for c in base.values()], cfg)
    candidates = build([dz.disguise(t[3], rng, 'blk%d' % i) for i, t in enumerate(tests)], cfg)
    for i, c in enumerate(candidates):
        c.name = 'blk%d' % i
    print('%d candidates x %d examples' % (len(candidates), len(examples)))
    start = time.time()
    table = sm.match_all(examples, candidates, cfg, o.jobs)
    decisions, _ = sm.decide(table, len(examples), len(candidates), cfg)
    print('matcher finished in %.0f s\n' % (time.time() - start))

    rows, missed = OrderedDict(), []
    for (group, name, want, _), c, d in zip(tests, candidates, decisions):
        row = rows.setdefault(group, Counter())
        row['n'] += 1
        row[d.status] += 1
        if want is None:
            row['wrong'] += d.status in ('SAME', 'LIKELY')
            continue
        right = d.best.example == want
        row['top'] += right
        row['wrong'] += not right and d.status in ('SAME', 'LIKELY')
        row['new n'] += name in new
        row['new top'] += right and name in new
        for key, feature in (('count', device_counts), ('kernel', neighbourhoods)):
            first = simple_ranking(feature, examples, c)
            row[key] += (want in first) / float(len(first))        # a tie counts as a share
        if not right:
            missed.append((group, name, d))
    print('%-20s %5s | %-28s | %-29s | %s' % ('', '', 'right example ranked first', 'status given by the matcher',
                                             'accepted'))
    print('%-20s %5s | %8s %8s %10s | %5s %7s %7s %7s | %s' % (
        'candidate is ...', 'cases', 'matcher', 'kernel', 'counts', 'SAME', 'LIKELY', 'REVIEW', 'NO', 'wrongly'))
    for group, r in rows.items():
        share = (lambda k: '%.1f%%' % (100.0 * r[k] / r['n'])) if group != 'unrelated circuit' else (lambda k: '-')
        print('%-20s %5d | %8s %8s %10s | %5d %7d %7d %7d | %d' % (
            group, r['n'], share('top'), share('kernel'), share('count'), r['SAME'], r['LIKELY'], r['REVIEW'],
            r['NO MATCH'], r['wrong']))
    n, top = sum(r['new n'] for r in rows.values()), sum(r['new top'] for r in rows.values())
    print('\ncircuits written after the method was fixed: %d of %d right (%.1f%%)' % (top, n, 100.0 * top / n))
    print('\nmissed:')
    for (group, name, _), k in Counter((g, n, d.best.example) for g, n, d in missed).most_common():
        print('  %d x  %-20s %s -> %s' % (k, group, name, _))


if __name__ == '__main__':
    main()
