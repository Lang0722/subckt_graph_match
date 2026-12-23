#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
disguise.py - rewrites a clean subckt so that it looks like somebody else's netlist.

disguise()  keeps the circuit the same: new names, D/S swaps, fingers, stack order, long-L stacks,
            dummies, decaps, antenna diodes, hierarchy, PDK macros instead of M lines ...
edit()      changes the circuit: adds, removes or rewires a device.

It has its own tiny netlist reader on purpose, so a bug in subckt_match.py cannot hide itself.
"""
import copy
import random
import re


class Ckt(object):
    """devs: list of [kind, name, pins, flavour, value]   kind: n p r c q   MOS pins: d g s b"""

    def __init__(self, name, ports):
        self.name, self.ports, self.devs = name, ports, []

    def copy(self):
        return copy.deepcopy(self)

    def nets(self):
        out = []
        for d in self.devs:
            for n in d[2][:3]:
                if n not in out:
                    out.append(n)
        return out


SUPPLY = {'vdd': 'pwr', 'vddl': 'pwr', 'vddh': 'pwr', 'vpp': 'pwr', 'vss': 'gnd', 'vbb': 'gnd'}


def read_library(path):
    out = {}
    with open(path) as f:
        for line in f:
            w = line.split()
            if not w or w[0][0] == '*':
                continue
            if w[0] == '.subckt':
                cur = Ckt(w[1], w[2:])
            elif w[0] == '.ends':
                out[cur.name] = cur
            elif w[0][0] == 'm':
                size = dict(x.split('=') for x in w[6:])
                cur.devs.append([w[5][0], w[0], w[1:5], '25' if '25' in w[5] else 'core', size])
            elif w[0][0] == 'q':
                cur.devs.append(['q', w[0], w[1:4], w[4], dict(x.split('=') for x in w[5:])])
            else:
                cur.devs.append([w[0][0], w[0], w[1:3], w[3], w[4]])
    return out


# ------------------------------------------------------------------ same circuit, different look

def pin_users(c):
    use = {}
    for i, d in enumerate(c.devs):
        for k, n in enumerate(d[2][:3]):
            use.setdefault(n, []).append((i, k))
    return use


def hidden_stack_nodes(c):
    """Nets that only join the channels of two transistors of the same type."""
    out = []
    for n, u in pin_users(c).items():
        if n in c.ports or n in SUPPLY or len(u) != 2 or u[0][0] == u[1][0]:
            continue
        a, b = c.devs[u[0][0]], c.devs[u[1][0]]
        if a[0] in 'np' and a[0] == b[0] and u[0][1] != 1 and u[1][1] != 1:
            out.append((n, u[0][0], u[1][0]))
    return out


def disguise(c, rng, name, strength=1.0, style=None):
    """Returns HSPICE text for the same circuit under a new name."""
    c = c.copy()
    count = [0]

    def new(prefix):
        count[0] += 1
        return '%s_%d' % (prefix, count[0])

    def chance(p):
        return rng.random() < p * strength

    for d in c.devs:                                   # sizes: scaled, not copied
        if d[0] in 'np':
            w = rng.choice([0.2, 0.4, 0.6, 1, 1.5, 2, 3])
            d[4] = {'w': w, 'l': rng.choice([0.03, 0.03, 0.04, 0.06])}

    for net, i, j in hidden_stack_nodes(c):            # order inside a series stack
        if chance(0.35):
            a, b = c.devs[i][2], c.devs[j][2]
            a[1], b[1] = b[1], a[1]
    split = set()
    for net, i, j in hidden_stack_nodes(c):            # stack laid out as two separate finger pairs
        if chance(0.25):
            twin = new('w')
            split.update((c.devs[i][1], c.devs[j][1]))
            for k in (i, j):
                d = copy.deepcopy(c.devs[k])
                d[1] = new('m')
                split.add(d[1])
                d[2] = [twin if p == net else p for p in d[2]]
                c.devs.append(d)
    for d in list(c.devs):
        if d[0] in 'np':
            if chance(0.25):                           # parallel fingers
                for _ in range(rng.randint(1, 3)):
                    c.devs.append([d[0], new('m'), list(d[2]), d[3], dict(d[4])])
            elif d[1] not in split and d[2][0] != d[2][2] and chance(0.08):   # long L from series units
                last = d[2][2]
                for _ in range(rng.randint(1, 2)):
                    mid = new('u')
                    c.devs.append([d[0], new('m'), [mid, d[2][1], last, d[2][3]], d[3], dict(d[4])])
                    last = mid
                d[2][2] = last
        elif d[0] == 'r' and chance(0.5):              # resistor made of units
            last = d[2][1]
            for _ in range(rng.randint(1, 3)):
                mid = new('u')
                c.devs.append(['r', new('r'), [mid, last], d[3], d[4]])
                last = mid
            d[2][1] = last
        elif d[0] == 'c' and chance(0.5):              # capacitor made of units
            for _ in range(rng.randint(1, 3)):
                c.devs.append(['c', new('c'), list(d[2]), d[3], d[4]])
    pwr = [n for n in SUPPLY if SUPPLY[n] == 'pwr' and n in c.ports]
    gnd = [n for n in SUPPLY if SUPPLY[n] == 'gnd' and n in c.ports]
    inner = [n for n in c.nets() if n not in SUPPLY]
    n_bulk = [d[2][3] for d in c.devs if d[0] == 'n']
    p_bulk = [d[2][3] for d in c.devs if d[0] == 'p']
    if gnd:
        for _ in range(rng.randint(0, 3) if chance(0.6) else 0):
            net, g = rng.choice(inner), rng.choice(gnd)
            size = {'w': 0.2, 'l': 0.03}
            what = rng.randint(0, 4)
            if what == 0 and n_bulk:                   # tied-off dummy finger
                c.devs.append(['n', new('m'), [net, g, g, n_bulk[0]], 'core', size])
            elif what == 1 and p_bulk and pwr:
                c.devs.append(['p', new('m'), [net, pwr[0], pwr[0], p_bulk[0]], 'core', size])
            elif what == 2 and n_bulk:                 # dummy at the edge of the row
                c.devs.append(['n', new('m'), [new('open'), g, net, n_bulk[0]], 'core', size])
            elif what == 3 and n_bulk and pwr:         # decap
                c.devs.append(['n', new('m'), [g, pwr[0], g, n_bulk[0]], 'core', size])
            elif what == 4:                            # antenna diode
                c.devs.append(['d', new('d'), [g, net], 'ndio', '0.1p'])
    if chance(0.2):                                    # net split by a metal resistor
        net = rng.choice(inner)
        half = new('rt')
        users = [u for u in pin_users(c)[net]]
        for i, k in users[:len(users) // 2]:
            c.devs[i][2][k] = half
        c.devs.append(['r', new('r'), [net, half], 'rm1', '0.02'])
    for d in c.devs:                                   # drain and source are interchangeable
        if d[0] in 'np' and rng.random() < 0.5:
            d[2][0], d[2][2] = d[2][2], d[2][0]
        elif d[0] in 'rc' and rng.random() < 0.5:
            d[2].reverse()
    return write(c, rng, name, strength, style)


MODELS = [('nch', 'pch', 'm'), ('nch_svt_mac', 'pch_svt_mac', 'x'), ('nmos_lvt', 'pmos_lvt', 'm'),
          ('nfet_01v8', 'pfet_01v8', 'x'), ('n12_ckt', 'p12_ckt', 'x'), ('nch_ulvt_mac', 'pch_ulvt_mac', 'x')]


def write(c, rng, name, strength, style=None):
    """HSPICE text: random names, device order, hierarchy and formatting."""
    nm, pm, letter = style or rng.choice(MODELS)
    rails = {'vdd': rng.choice(['vdd', 'vddq', 'vcc', 'dvdd', 'vdd_core', 'vperi']),
             'vss': rng.choice(['vss', 'gnd', 'vssq', 'dvss', 'vss']),
             'vpp': 'vpp', 'vbb': 'vbb', 'vddl': rng.choice(['vddl', 'vdd', 'vdd1']),
             'vddh': rng.choice(['vddh', 'vddio', 'vdd2'])}
    if rng.random() < 0.12 * strength:                 # supplies without a telling name
        rails = dict((k, 'pin%d' % (90 + i)) for i, k in enumerate(rails))
    names, pattern = {}, rng.choice(['net%d', 'n%03d', 'x%d_i', 'sig%d', 'net0%d'])
    pool = list(range(1, 400))
    rng.shuffle(pool)

    def net(n):
        if n not in names:
            names[n] = rails[n] if n in rails and n in c.ports else pattern % pool.pop()
        return names[n]

    ports = [net(p) for p in c.ports]
    rng.shuffle(ports)
    rng.shuffle(c.devs)
    lines, blocks, cards = [], [], []

    def card(d, i, net):
        kind, _, pins, flavour, value = d
        p = [net(x) for x in pins]
        if kind in 'np':
            model = nm if kind == 'n' else pm
            if flavour == '25':
                model = {'nch': 'nch_25', 'pch': 'pch_25'}.get(model, model.split('_')[0] + '_25ud18_mac'
                                                               if letter == 'x' else model + '_25')
            w, l = value['w'], value['l']
            size = rng.choice(['w=%gu l=%gu' % (w, l), 'l=%gu w=%gu nf=2 m=1' % (l, w),
                               "w='%g*1u' l=%gn" % (w, l * 1000), 'l=%gu nfin=%d nf=2' % (l, max(2, int(w * 10)))])
            return '%s%d %s %s %s' % ('xm' if letter == 'x' else 'm', i, ' '.join(p), model, size)
        if kind == 'q':
            return 'q%d %s %s %s' % (i, ' '.join(p), flavour, ' '.join('%s=%s' % kv for kv in value.items()))
        if kind == 'd':
            return 'd%d %s %s area=%s' % (i, ' '.join(p), flavour, value)
        if flavour == 'rm1':
            return 'r%d %s %s' % (i, ' '.join(p), value)
        if kind == 'r' and letter == 'x':
            return 'xr%d %s rppolywo l=%gu w=1u' % (i, ' '.join(p), float(re.sub(r'\D', '', value) or 1))
        if kind == 'c' and letter == 'x':
            return 'xc%d %s mimcap_sin c=%s' % (i, ' '.join(p), value)
        return '%s%d %s %s' % (kind, i, ' '.join(p), value)

    todo = list(enumerate(c.devs, 1))
    if rng.random() < 0.5 * strength and len(todo) > 5:     # move random groups of devices into sub-blocks
        for b in range(rng.randint(1, 3)):
            if len(todo) < 5:
                break
            group = rng.sample(todo, rng.randint(2, max(2, len(todo) // 3)))
            todo = [t for t in todo if t not in group]
            local = {}

            def inside(n):
                return local.setdefault(n, 'p%d' % len(local) if n not in rails else rails[n])
            body = [card(d, i, inside) for i, d in group]
            sub = '%s_sub%d' % (name, b)
            blocks.append('.subckt %s %s\n%s\n.ends %s\n' % (sub, ' '.join(local.values()), '\n'.join(body), sub))
            cards.append('xi%d %s %s' % (b, ' '.join(net(n) for n in local), sub))
    cards += [card(d, i, net) for i, d in todo]
    rng.shuffle(cards)
    lines.append('.subckt %s %s' % (name, ' '.join(ports)))
    for text in cards:
        if len(text) > 60 and rng.random() < 0.4:           # continuation line
            cut = text.index(' ', len(text) // 2)
            text = text[:cut] + '\n+' + text[cut:]
        if rng.random() < 0.05:
            text += ' $ checked'
        lines.append(text)
    lines.append('.ends %s' % name)
    out = ''.join(blocks) + '\n'.join(lines) + '\n'
    return out.upper() if rng.random() < 0.25 else out


# ------------------------------------------------------------------ changed circuit

def edit(c, rng, steps):
    """Apply random design changes. Returns (new Ckt, list of what was done)."""
    c, log = c.copy(), []

    def body(kind):
        same = [d[2][3] for d in c.devs if d[0] == kind]
        return same[0] if same else ('vss' if kind == 'n' else 'vdd')

    def size():
        return {'w': 1, 'l': 0.03}

    for step in range(steps):
        mos = [d for d in c.devs if d[0] in 'np']
        sig = [n for n in c.nets() if n not in SUPPLY]
        gnd = [n for n in c.ports if SUPPLY.get(n) == 'gnd']
        pwr = [n for n in c.ports if SUPPLY.get(n) == 'pwr']
        kind = rng.choice(['series', 'pull', 'inverter', 'remove', 'rewire', 'cap', 'res', 'keeper',
                           'parallel', 'series', 'pull', 'inverter'])
        tag = '%s_e%d' % (kind[0], step)
        if kind in ('inverter', 'keeper') and not (gnd and pwr):
            kind = 'series'
        if kind == 'series' and mos:                   # enable / cascode device in series
            d = rng.choice(mos)
            mid, gate = 'w' + tag, 'en' + tag
            c.devs.append([d[0], 'm' + tag, [mid, gate, d[2][2], d[2][3]], d[3], size()])
            d[2][2] = mid
            c.ports.append(gate)
        elif kind == 'pull' and (gnd or pwr):          # reset / power-down device
            t = rng.choice([x for x in 'np' if (gnd if x == 'n' else pwr)])
            rail = (gnd if t == 'n' else pwr)[0]
            c.devs.append([t, 'm' + tag, [rng.choice(sig), 'rst' + tag, rail, body(t)], 'core', size()])
            c.ports.append('rst' + tag)
        elif kind == 'inverter':                       # output buffer
            n, out = rng.choice(sig), 'o' + tag
            c.devs.append(['n', 'mn' + tag, [out, n, gnd[0], body('n')], 'core', size()])
            c.devs.append(['p', 'mp' + tag, [out, n, pwr[0], body('p')], 'core', size()])
            c.ports.append(out)
        elif kind == 'keeper':
            n, out = rng.choice(sig), 'k' + tag
            for a, b in ((n, out), (out, n)):
                c.devs.append(['n', 'mn%s%s' % (tag, a), [b, a, gnd[0], body('n')], 'core', size()])
                c.devs.append(['p', 'mp%s%s' % (tag, a), [b, a, pwr[0], body('p')], 'core', size()])
        elif kind == 'remove' and len(c.devs) > 4:
            c.devs.remove(rng.choice(c.devs))
        elif kind == 'rewire' and mos:                 # one gate moved to another net
            d = rng.choice(mos)
            d[2][1] = rng.choice([n for n in sig if n != d[2][1]] or sig)
        elif kind == 'cap' and len(sig) > 1:
            c.devs.append(['c', 'c' + tag, rng.sample(sig, 2), 'mim', '1p'])
        elif kind == 'res' and mos:                    # degeneration resistor
            d = rng.choice(mos)
            mid = 'w' + tag
            c.devs.append(['r', 'r' + tag, [mid, d[2][2]], 'rpoly', '1k'])
            d[2][2] = mid
        elif kind == 'parallel' and mos:               # second input pair / trim leg
            d = rng.choice(mos)
            c.devs.append([d[0], 'm' + tag, [d[2][0], 'aux' + tag, d[2][2], d[2][3]], d[3], size()])
            c.ports.append('aux' + tag)
        else:
            continue
        log.append(kind)
    return c, log
